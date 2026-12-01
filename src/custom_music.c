/*
 * Evertopia — Custom Soundtrack Replacement System
 *
 * Features:
 *   - Drop-in soundtracks/ folder + named subfolder packs (live switching & rescan)
 *   - Flexible filename matching: decimal ID, hex ID (0xNN), canonical track title,
 *     or MSU-1 trailing -NN suffix
 *   - Priority resolution: FLAC > OGG > WAV > PCM (MSU-1) > MP3
 *   - Zero external library dependencies (vendored dr_flac, stb_vorbis, dr_wav, dr_mp3 + MSU-1 .pcm)
 *   - Seamless looping via Vorbis/FLAC LOOPSTART/LOOPLENGTH/LOOPEND tags, MSU-1 header,
 *     optional pack.json overrides (loop, loop_start, loop_end, gain_db), or full-track loop
 *   - SPC700 BGM-only voice isolation (patches ARAM $09E6 mov a,$5B -> mov a,#$00 so all
 *     gameplay SFX on $5C keep playing untouched while ARAM $5B still reports live game BGM
 *     fades, room transitions, and menu dims!)
 *   - Background streaming decoder thread + lock-free SPSC ring buffer (zero disk I/O or
 *     mutex blocking inside the real-time audio callback)
 */

#include "custom_music.h"

#include "host_paths.h"
#include "snes/snes.h"
#include "snes/apu.h"
#include "snes/dsp.h"
#include "common_rtl.h"
#include "desktop/sdl_compat.h"

#define STB_VORBIS_HEADER_ONLY
#include "third_party/stb_vorbis.c"
#include "third_party/dr_flac.h"
#include "third_party/dr_mp3.h"
#include "third_party/dr_wav.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <direct.h>
#include <windows.h>
#else
#include <dirent.h>
#include <sys/stat.h>
#endif

/* External SNES state from snesrecomp runner */
extern Snes *g_snes;
extern uint8_t g_ram[0x20000];
extern void RtlApuLock(void);
extern void RtlApuUnlock(void);

/* ── Portable Atomics & SDL2/SDL3 Condition Helpers ─────────────────────────── */

static inline uint32_t CmAtomicLoadU32(const volatile uint32_t *p)
{
#if defined(_MSC_VER) && !defined(__clang__)
    return (uint32_t)InterlockedCompareExchange((volatile LONG *)p, 0, 0);
#else
    return __atomic_load_n(p, __ATOMIC_ACQUIRE);
#endif
}

static inline void CmAtomicStoreU32(volatile uint32_t *p, uint32_t v)
{
#if defined(_MSC_VER) && !defined(__clang__)
    InterlockedExchange((volatile LONG *)p, (LONG)v);
#else
    __atomic_store_n(p, v, __ATOMIC_RELEASE);
#endif
}

static inline int32_t CmAtomicLoadI32(const volatile int32_t *p)
{
#if defined(_MSC_VER) && !defined(__clang__)
    return (int32_t)InterlockedCompareExchange((volatile LONG *)p, 0, 0);
#else
    return __atomic_load_n(p, __ATOMIC_ACQUIRE);
#endif
}

static inline void CmAtomicStoreI32(volatile int32_t *p, int32_t v)
{
#if defined(_MSC_VER) && !defined(__clang__)
    InterlockedExchange((volatile LONG *)p, (LONG)v);
#else
    __atomic_store_n(p, v, __ATOMIC_RELEASE);
#endif
}

#if SNESRECOMP_SDL3
typedef SDL_Condition CmCond;
static inline CmCond *CmCreateCond(void) { return SDL_CreateCondition(); }
static inline void CmDestroyCond(CmCond *c) { SDL_DestroyCondition(c); }
static inline void CmSignalCond(CmCond *c) { SDL_SignalCondition(c); }
static inline void CmWaitCondTimeout(CmCond *c, SDL_Mutex *m, int ms) {
    SDL_WaitConditionTimeout(c, m, (Sint32)ms);
}
#else
typedef SDL_cond CmCond;
static inline CmCond *CmCreateCond(void) { return SDL_CreateCond(); }
static inline void CmDestroyCond(CmCond *c) { SDL_DestroyCond(c); }
static inline void CmSignalCond(CmCond *c) { SDL_CondSignal(c); }
static inline void CmWaitCondTimeout(CmCond *c, SDL_mutex *m, int ms) {
    SDL_CondWaitTimeout(c, m, (Uint32)ms);
}
#endif

static void CmMkdir(const char *path)
{
#ifdef _WIN32
    _mkdir(path);
#else
    mkdir(path, 0755);
#endif
}

/* ── Canonical Track Table (All 69 Playable ROM Song IDs, Verified) ─────────── */
/* Community track titles via SNESmusic.org (SquareTex & YK); original score by Jeremy Soule.
 * Mapped 1:1 to Secret of Evermore (USA) internal ROM song IDs ($00..$45, excluding unused $27). */
static const SoeTrackInfo kSoeTracks[] = {
    { 0x00, "Machinery",                   "Opening - Machine",                       NULL,          true  },
    { 0x01, "Battle with Thraxx",          "Prehistoria - Thraxx Boss",               NULL,          true  },
    { 0x02, "In the Arena",                "Antiqua - Colosseum / Aegis",             NULL,          true  },
    { 0x03, "Escape from Evermore",        "Ending - Evermore Collapsing",            NULL,          true  },
    { 0x04, "Return to Podunk",            "Ending - Podunk 1995",                    NULL,          true  },
    { 0x05, "Village on the Plateau",      "Prehistoria - Fire Eyes' Village",        NULL,          true  },
    { 0x06, "Within the Volcano",          "Prehistoria - Volcano Interior",          NULL,          true  },
    { 0x07, "Swamplands",                  "Prehistoria - Swamp",                     NULL,          true  },
    { 0x08, "Southern Jungle",             "Prehistoria - Southern Jungle",           NULL,          true  },
    { 0x09, "Bugmuck Tar Pits",            "Prehistoria - Bugmuck",                   NULL,          true  },
    { 0x0A, "Desert of Doom",              "Antiqua - Desert of Doom",                NULL,          true  },
    { 0x0B, "Queen Bluegarden",            "Gothica - Queen's Room",                  NULL,          true  },
    { 0x0C, "High in the Sky",             "Windwalker Flight",                       NULL,          true  },
    { 0x0D, "Omnitopia Reactor",           "Omnitopia - Reactor / Heat Coil Room",    NULL,          true  },
    { 0x0E, "Hall of Collosia",            "Antiqua - Hall of Collosia",              NULL,          true  },
    { 0x0F, "Horace Highwater",            "Antiqua - Horace's Camp",                 NULL,          true  },
    { 0x10, "Major Enemy",                 "Boss Battle Theme",                       NULL,          true  },
    { 0x11, "Windy Cave",                  "Prehistoria / Antiqua - Caves & Huts",    NULL,          true  },
    { 0x12, "Elephant Graveyard",          "Prehistoria - Mammoth Graveyard",         NULL,          true  },
    { 0x13, "Pirates of Crustacia",        "Antiqua - Crustacia",                     NULL,          true  },
    { 0x14, "Lively Nobilia Marketplace",  "Antiqua - Nobilia Market",                NULL,          true  },
    { 0x15, "Main Title",                  "File Select Menu & Name Entry",           "Menu",        true  },
    { 0x16, "The Professor's Room",        "Omnitopia - Professor Ruffleberg's Lab",  NULL,          true  },
    { 0x17, "Game Over",                   "Game Over Jingle",                        NULL,          false },
    { 0x18, "Raptor Attack!",              "Prehistoria - Raptor Ambush",             NULL,          true  },
    { 0x19, "Victory Fanfare",             "Boss Victory Fanfare",                    NULL,          false },
    { 0x1A, "Good Night",                  "Inn Rest Jingle",                         NULL,          false },
    { 0x1B, "The Seashore",                "Antiqua - Crustacia Coast",               NULL,          true  },
    { 0x1C, "Many Years Ago...",           "Intro - Podunk 1965",                     NULL,          true  },
    { 0x1D, "Control Room",                "Omnitopia - Control Room",                NULL,          true  },
    { 0x1E, "Distant Wind",                "Antiqua - Overworld / Fire Pits",         NULL,          true  },
    { 0x1F, "Omnitopia Surface",           "Omnitopia - Exterior / Tunnels",          NULL,          true  },
    { 0x20, "Storekeepers",                "Nobilia Inn & Shops",                     NULL,          true  },
    { 0x21, "Great Pyramid",               "Antiqua - Great Pyramid",                 NULL,          true  },
    { 0x22, "Underground Path",            "Antiqua - Oglin Cave",                    NULL,          true  },
    { 0x23, "Hidden River",                "Prehistoria / Antiqua / Gothica - Waterfalls", NULL,     true  },
    { 0x24, "Staff Roll",                  "Ending Credits",                          NULL,          true  },
    { 0x25, "A Boy and His Dog",           "Podunk 1995 Intro / Nobilia Quiet Plaza", "Quiet Plaza", true  },
    { 0x26, "Engine Rumble",               "Rocket / Windwalker Engine",              NULL,          true  },
    { 0x28, "Vigor the Indestructible!",   "Antiqua - Vigor Boss",                    NULL,          true  },
    { 0x29, "Palace Fountains",            "Antiqua - Nobilia Fountains",             NULL,          true  },
    { 0x2A, "Fire Eyes",                   "Prehistoria - Fire Eyes' Hut",            NULL,          true  },
    { 0x2B, "Puppet Show",                 "Gothica - Mungola Boss",                  NULL,          true  },
    { 0x2C, "Minor Minion",                "Mini-Boss Battle Theme",                  NULL,          true  },
    { 0x2D, "Merchant in the Cave",        "Alchemy Caves & Merchants",               NULL,          true  },
    { 0x2E, "Death of a Minotaur",         "Antiqua - Hall of Collosia SW",           NULL,          true  },
    { 0x2F, "Fields of Gothica",           "Gothica - Overworld / Chessboard",        NULL,          true  },
    { 0x30, "City of Ebony",               "Gothica - Ebon Keep Town",                NULL,          true  },
    { 0x31, "Over the Waterfall",          "Antiqua - Act 2 Intro Cutscene",          NULL,          true  },
    { 0x32, "Darkness of the Temple",      "Antiqua - Collosia / Ebon Keep Front",    NULL,          true  },
    { 0x33, "Dark Forest",                 "Gothica - Dark Forest",                   NULL,          true  },
    { 0x34, "City of Ivory",               "Gothica - Ivor Tower Town",               NULL,          true  },
    { 0x35, "Omnitopia Hallways",          "Omnitopia - Interior Rooms & Shops",      NULL,          true  },
    { 0x36, "Quicksand Fields",            "Prehistoria - Quicksand / Junkyard",      NULL,          true  },
    { 0x37, "Tinker Tinderbox",            "Gothica - Tinker's Lab",                  NULL,          true  },
    { 0x38, "Deserted Castle",             "Gothica - Ebon Keep Interior",            NULL,          true  },
    { 0x39, "Dank Dungeon",                "Gothica - Castle Dungeons",               NULL,          true  },
    { 0x3A, "Regal Castle",                "Gothica - Ivor Tower Interior",           NULL,          true  },
    { 0x3B, "Freak Show!!!",               "Gothica - Ivor Tower Carnival",           NULL,          true  },
    { 0x3C, "Item Fanfare",                "Item / Alchemy Acquisition Fanfare",      NULL,          false },
    { 0x3D, "Northern Jungle",             "Prehistoria - Northern Jungle",           NULL,          true  },
    { 0x3E, "Lonely Halls",                "Gothica - Ivor Tower Dog Maze & Kitchen", NULL,          true  },
    { 0x3F, "Dark Greenhouse",             "Omnitopia - Greenhouse / Dark Storage",   NULL,          true  },
    { 0x40, "Applause",                    "Arena & Carnival Crowd",                  NULL,          true  },
    { 0x41, "Racing Pigs!",                "Gothica - Pig Race / Kitchen Chase",      NULL,          true  },
    { 0x42, "Collapse of Ivor Tower",      "Gothica - Tower Collapse & Outro",        NULL,          true  },
    { 0x43, "Volcano Pipes",               "Prehistoria - Volcano Pipe Maze",         NULL,          true  },
    { 0x44, "Final Battle ~ Carltron",     "Omnitopia - Final Boss",                  NULL,          true  },
    { 0x45, "Intruder Alarm",              "Omnitopia - Guardbot Alarm Room",         NULL,          true  }
};

static const int kSoeTrackCount = (int)(sizeof(kSoeTracks) / sizeof(kSoeTracks[0]));

const SoeTrackInfo *SoeGetTrackInfo(uint8_t song_id)
{
    for (int i = 0; i < kSoeTrackCount; i++) {
        if (kSoeTracks[i].song_id == song_id) {
            return &kSoeTracks[i];
        }
    }
    return NULL;
}

const char *SoeGetTrackTitle(uint8_t song_id)
{
    const SoeTrackInfo *info = SoeGetTrackInfo(song_id);
    return info ? info->title : "Unknown Track";
}

int SoeGetTrackCount(void)
{
    return kSoeTrackCount;
}

const SoeTrackInfo *SoeGetTrackByIndex(int index)
{
    if (index < 0 || index >= kSoeTrackCount) return NULL;
    return &kSoeTracks[index];
}

void SoeSanitizeFilename(const char *src, char *dst, size_t dst_sz)
{
    if (!dst || dst_sz == 0) return;
    if (!src) { dst[0] = '\0'; return; }
    size_t out = 0;
    for (size_t i = 0; src[i] && out + 1 < dst_sz; i++) {
        unsigned char c = (unsigned char)src[i];
        if (c == '/' || c == '\\' || c == ':' || c == '*' ||
            c == '?' || c == '"' || c == '<' || c == '>' || c == '|') {
            continue;
        }
        dst[out++] = (char)c;
    }
    /* Trim trailing dots/spaces (Windows compatibility) */
    while (out > 0 && (dst[out - 1] == ' ' || dst[out - 1] == '.')) {
        out--;
    }
    dst[out] = '\0';
}

/* ── Pack & Track Metadata Structures ───────────────────────────────────────── */

#define SOE_CM_MAX_SONGS       128
#define SOE_CM_MAX_PACKS       64
#define SOE_CM_PATH_MAX        1024
#define SOE_CM_NAME_MAX        256
#define SOE_CM_RING_FRAMES     32768u /* power of 2 (~680 ms at 48 kHz) */
#define SOE_CM_RING_MASK       (SOE_CM_RING_FRAMES - 1u)

typedef struct {
    bool has_loop_override;
    bool loop;
    bool has_loop_start;
    bool loop_start_is_float;
    double loop_start_val;
    bool has_loop_end;
    bool loop_end_is_float;
    double loop_end_val;
    bool has_gain_db;
    float gain_db;
} SoeJsonTrackOverride;

typedef struct {
    SoeCustomAudioFmt fmt;
    char path[SOE_CM_PATH_MAX];
    SoeJsonTrackOverride json_ovr;
    bool failed;
} SoePackTrackSlot;

typedef struct {
    char id_name[SOE_CM_NAME_MAX];      /* "Default", "Original", or folder name */
    char display_name[SOE_CM_NAME_MAX]; /* Shown in UI */
    char dir_path[SOE_CM_PATH_MAX];     /* "" for Original, resolved soundtracks dir or "<root>/<Name>" */
    char extra_dir_path[SOE_CM_PATH_MAX]; /* Optional secondary build/soundtracks dir when both exist */
    int track_count;
    SoePackTrackSlot slots[SOE_CM_MAX_SONGS];
} SoeSoundtrackPack;

static char s_project_root_dir[SOE_CM_PATH_MAX] = "";
static char s_primary_soundtracks_dir[SOE_CM_PATH_MAX] = "soundtracks";
static char s_secondary_soundtracks_dir[SOE_CM_PATH_MAX] = "";

static SoeSoundtrackPack s_packs[SOE_CM_MAX_PACKS];
static int s_pack_count = 0;
static int s_active_pack_idx = 0; /* 0 = Default (soundtracks/), 1 = Original (SPC), 2+ = subfolders */
static char s_saved_pack_name[SOE_CM_NAME_MAX] = "Default";
static int s_custom_vol_pct = 70; /* 70% default to compensate for modern mastering loudness */
static uint32_t s_pack_revision = 1;
static bool s_initialized = false;
static bool s_export_bypass = false;

/* Live engine sync state */
static bool s_spc_bgm_muted = false;
static bool s_prev_spc_bgm_active = false;
static int s_playing_song_id = -1;
static uint32_t s_playing_pack_rev = 0;
static uint32_t s_jukebox_restart_seq = 0;
static uint32_t s_applied_jukebox_seq = 0;

/* ── Lock-Free SPSC Ring Buffer & Background Decoder State ──────────────────── */

static int16_t s_ring[SOE_CM_RING_FRAMES * 2u];
static volatile uint32_t s_ring_read = 0;
static volatile uint32_t s_ring_write = 0;
static volatile uint32_t s_ring_flush_pos = 0; /* New track start offset for lock-free consumer jump */
static volatile uint32_t s_ring_gen = 0;       /* Bumped on track switch / stop */
static volatile int32_t s_audio_rate = 48000;  /* Updated by audio callback */
static volatile int32_t s_target_gain_q16 = 0; /* 16.16 fixed-point linear gain */
static volatile int32_t s_stream_active = 0;   /* 1 when custom audio should be mixed */
static volatile int32_t s_decoder_failed_song = -1;
static volatile uint32_t s_decoder_failed_rev = 0;

/* Audio callback private state (touched ONLY on audio thread) */
static uint32_t s_cb_seen_gen = 0;
static float s_cb_cur_gain = 0.0f;

/* Decoder thread command state (protected by s_dec_mutex — NEVER touched by audio callback!) */
static SDL_Mutex *s_dec_mutex = NULL;
static CmCond *s_dec_cond = NULL;
static SDL_Thread *s_dec_thread = NULL;
static bool s_dec_quit = false;

typedef struct {
    bool active;
    uint32_t cmd_seq;
    uint32_t pack_rev;
    uint8_t song_id;
    SoeCustomAudioFmt fmt;
    char path[SOE_CM_PATH_MAX];
    SoeJsonTrackOverride ovr;
    bool default_loop;
} SoeDecoderRequest;

static SoeDecoderRequest s_dec_req;
static uint32_t s_dec_cmd_seq = 0;

/* ── String & Filename Matching Helpers ─────────────────────────────────────── */

static int CmStrCaseCmp(const char *a, const char *b)
{
    while (*a && *b) {
        int ca = tolower((unsigned char)*a);
        int cb = tolower((unsigned char)*b);
        if (ca != cb) return ca - cb;
        a++;
        b++;
    }
    return tolower((unsigned char)*a) - tolower((unsigned char)*b);
}

static int CmStrNCaseCmp(const char *a, const char *b, size_t n)
{
    for (size_t i = 0; i < n; i++) {
        int ca = tolower((unsigned char)a[i]);
        int cb = tolower((unsigned char)b[i]);
        if (ca != cb) return ca - cb;
        if (ca == 0) return 0;
    }
    return 0;
}

static void CmNormalizeTitle(const char *src, char *dst, size_t dst_sz)
{
    size_t o = 0;
    for (size_t i = 0; src[i] && o + 1 < dst_sz; i++) {
        unsigned char c = (unsigned char)src[i];
        if (isalnum(c)) {
            dst[o++] = (char)tolower(c);
        }
    }
    dst[o] = '\0';
}

static SoeCustomAudioFmt CmDetectExtension(const char *filename, size_t *out_stem_len)
{
    const char *dot = strrchr(filename, '.');
    if (!dot || dot == filename) return SOE_AUDIO_FMT_NONE;
    if (out_stem_len) *out_stem_len = (size_t)(dot - filename);
    if (CmStrCaseCmp(dot, ".flac") == 0) return SOE_AUDIO_FMT_FLAC;
    if (CmStrCaseCmp(dot, ".ogg")  == 0) return SOE_AUDIO_FMT_OGG;
    if (CmStrCaseCmp(dot, ".wav")  == 0) return SOE_AUDIO_FMT_WAV;
    if (CmStrCaseCmp(dot, ".pcm")  == 0) return SOE_AUDIO_FMT_PCM;
    if (CmStrCaseCmp(dot, ".mp3")  == 0) return SOE_AUDIO_FMT_MP3;
    return SOE_AUDIO_FMT_NONE;
}

static bool CmIsDelimiter(char c)
{
    return c == '\0' || c == ' ' || c == '_' || c == '-' || c == '.' || c == '(' || c == '[';
}

/* Parse a track ID from a key or filename stem. Returns 0..0x45 on match, or -1. */
static int CmMatchTrackKey(const char *stem, size_t stem_len, SoeCustomAudioFmt fmt)
{
    if (!stem || stem_len == 0) return -1;

    char buf[256];
    if (stem_len >= sizeof(buf)) stem_len = sizeof(buf) - 1;
    memcpy(buf, stem, stem_len);
    buf[stem_len] = '\0';

    /* 1. Hex prefix: 0x04, 0X15_Main_Title, $15 */
    if (stem_len >= 3 && buf[0] == '0' && (buf[1] == 'x' || buf[1] == 'X') &&
        isxdigit((unsigned char)buf[2])) {
        char *endp = NULL;
        unsigned long val = strtoul(buf + 2, &endp, 16);
        if (endp && endp > buf + 2 && CmIsDelimiter(*endp) && val < SOE_CM_MAX_SONGS) {
            if (SoeGetTrackInfo((uint8_t)val)) return (int)val;
        }
    }
    if (stem_len >= 2 && buf[0] == '$' && isxdigit((unsigned char)buf[1])) {
        char *endp = NULL;
        unsigned long val = strtoul(buf + 1, &endp, 16);
        if (endp && endp > buf + 1 && CmIsDelimiter(*endp) && val < SOE_CM_MAX_SONGS) {
            if (SoeGetTrackInfo((uint8_t)val)) return (int)val;
        }
    }

    /* 2. Decimal prefix: 04, 4, 21 - Main Title, 08_Southern_Jungle */
    if (isdigit((unsigned char)buf[0])) {
        char *endp = NULL;
        unsigned long val = strtoul(buf, &endp, 10);
        if (endp && endp > buf && CmIsDelimiter(*endp) && val < SOE_CM_MAX_SONGS) {
            if (SoeGetTrackInfo((uint8_t)val)) return (int)val;
        }
    }

    /* 3. Case-insensitive normalized match against canonical track title or alias */
    char norm_stem[256];
    CmNormalizeTitle(buf, norm_stem, sizeof(norm_stem));
    if (norm_stem[0] != '\0') {
        for (int i = 0; i < kSoeTrackCount; i++) {
            char norm_title[128];
            CmNormalizeTitle(kSoeTracks[i].title, norm_title, sizeof(norm_title));
            if (norm_title[0] != '\0' && strcmp(norm_stem, norm_title) == 0) {
                return (int)kSoeTracks[i].song_id;
            }
            if (kSoeTracks[i].alias) {
                CmNormalizeTitle(kSoeTracks[i].alias, norm_title, sizeof(norm_title));
                if (norm_title[0] != '\0' && strcmp(norm_stem, norm_title) == 0) {
                    return (int)kSoeTracks[i].song_id;
                }
            }
        }
        /* Additional file-name aliases for shared Title / File Select slot 0x15 */
        if (strcmp(norm_stem, "fileselectmenu") == 0 ||
            strcmp(norm_stem, "fileselect") == 0) {
            return 0x15;
        }
    }

    /* 4. Trailing -NN or _NN (standard SNES MSU-1 pack naming like soe_msu-21.pcm) */
    if (fmt == SOE_AUDIO_FMT_PCM || strrchr(buf, '-') != NULL) {
        const char *sep = strrchr(buf, '-');
        if (!sep) sep = strrchr(buf, '_');
        if (sep && isdigit((unsigned char)sep[1])) {
            char *endp = NULL;
            unsigned long val = strtoul(sep + 1, &endp, 10);
            if (endp && *endp == '\0' && val < SOE_CM_MAX_SONGS) {
                if (SoeGetTrackInfo((uint8_t)val)) return (int)val;
            }
        }
    }

    return -1;
}

/* ── Minimal Zero-Dependency pack.json Parser ───────────────────────────────── */

static const char *JsonSkipWs(const char *p)
{
    while (*p) {
        if (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') {
            p++;
        } else if (p[0] == '/' && p[1] == '/') {
            while (*p && *p != '\n') p++;
        } else {
            break;
        }
    }
    return p;
}

static const char *JsonParseString(const char *p, char *out, size_t out_sz)
{
    p = JsonSkipWs(p);
    if (*p != '"') return NULL;
    p++;
    size_t o = 0;
    while (*p && *p != '"') {
        if (*p == '\\' && p[1]) {
            p++;
            char c = *p++;
            if (c == 'n') c = '\n';
            else if (c == 't') c = '\t';
            else if (c == 'r') c = '\r';
            if (out && o + 1 < out_sz) out[o++] = c;
        } else {
            if (out && o + 1 < out_sz) out[o++] = *p;
            p++;
        }
    }
    if (*p != '"') return NULL;
    if (out && out_sz > 0) out[o] = '\0';
    return p + 1;
}

static const char *JsonSkipValue(const char *p);

static const char *JsonSkipCompound(const char *p, char open_ch, char close_ch)
{
    if (*p != open_ch) return p;
    p++;
    int depth = 1;
    while (*p && depth > 0) {
        if (*p == '"') {
            const char *np = JsonParseString(p, NULL, 0);
            if (!np) return p;
            p = np;
        } else {
            if (*p == open_ch) depth++;
            else if (*p == close_ch) depth--;
            p++;
        }
    }
    return p;
}

static const char *JsonSkipValue(const char *p)
{
    p = JsonSkipWs(p);
    if (*p == '"') {
        const char *np = JsonParseString(p, NULL, 0);
        return np ? np : p;
    }
    if (*p == '{') return JsonSkipCompound(p, '{', '}');
    if (*p == '[') return JsonSkipCompound(p, '[', ']');
    while (*p && *p != ',' && *p != '}' && *p != ']' && !isspace((unsigned char)*p)) {
        p++;
    }
    return p;
}

static const char *JsonParseNumber(const char *p, double *out_val, bool *out_is_float)
{
    p = JsonSkipWs(p);
    const char *start = p;
    if (*p == '-' || *p == '+') p++;
    bool has_digit = false;
    bool is_flt = false;
    while (isdigit((unsigned char)*p)) { has_digit = true; p++; }
    if (*p == '.') {
        is_flt = true;
        p++;
        while (isdigit((unsigned char)*p)) { has_digit = true; p++; }
    }
    if (*p == 'e' || *p == 'E') {
        is_flt = true;
        p++;
        if (*p == '+' || *p == '-') p++;
        while (isdigit((unsigned char)*p)) p++;
    }
    if (!has_digit) return NULL;
    char tmp[64];
    size_t len = (size_t)(p - start);
    if (len >= sizeof(tmp)) len = sizeof(tmp) - 1;
    memcpy(tmp, start, len);
    tmp[len] = '\0';
    if (out_val) *out_val = strtod(tmp, NULL);
    if (out_is_float) *out_is_float = is_flt;
    return p;
}

/* ── Path, Layout & Setup Pack Resolution Helpers ───────────────────────────── */

static bool CmIsDirSep(char c)
{
    return c == '/' || c == '\\';
}

static void CmNormalizeSeparators(char *path)
{
    if (!path) return;
    for (size_t i = 0; path[i]; i++) {
#ifdef _WIN32
        if (path[i] == '/') path[i] = '\\';
#else
        if (path[i] == '\\') path[i] = '/';
#endif
    }
}

static void CmStripTrailingSeps(char *path)
{
    if (!path) return;
    size_t len = strlen(path);
    while (len > 1 && CmIsDirSep(path[len - 1])) {
        if (len == 3 && path[1] == ':') break;
        path[--len] = '\0';
    }
}

static bool CmJoinPath(char *dst, size_t dst_sz, const char *base, const char *leaf)
{
    if (!dst || dst_sz == 0) return false;
    dst[0] = '\0';
    if (!base || !base[0]) {
        if (!leaf || !leaf[0]) return false;
        size_t llen = strlen(leaf);
        if (llen >= dst_sz) return false;
        memcpy(dst, leaf, llen + 1);
        CmNormalizeSeparators(dst);
        return true;
    }
    if (!leaf || !leaf[0]) {
        size_t blen = strlen(base);
        if (blen >= dst_sz) return false;
        memcpy(dst, base, blen + 1);
        CmNormalizeSeparators(dst);
        return true;
    }
    size_t blen = strlen(base);
    while (blen > 0 && CmIsDirSep(base[blen - 1])) {
        if (blen == 1 || (blen == 3 && base[1] == ':')) break;
        blen--;
    }
    while (*leaf && CmIsDirSep(*leaf)) leaf++;
    size_t llen = strlen(leaf);
    bool need_sep = (blen > 0 && !CmIsDirSep(base[blen - 1]) && llen > 0);
    size_t total = blen + (need_sep ? 1u : 0u) + llen;
    if (total >= dst_sz) return false;
    memcpy(dst, base, blen);
    size_t pos = blen;
    if (need_sep) dst[pos++] = '/';
    memcpy(dst + pos, leaf, llen);
    dst[pos + llen] = '\0';
    CmNormalizeSeparators(dst);
    return true;
}

static bool CmParentDir(const char *path, char *out, size_t out_sz)
{
    if (!path || !path[0] || !out || out_sz == 0) return false;
    char tmp[SOE_CM_PATH_MAX];
    snprintf(tmp, sizeof(tmp), "%s", path);
    CmStripTrailingSeps(tmp);
    char *last = NULL;
    for (char *p = tmp; *p; p++) {
        if (CmIsDirSep(*p)) last = p;
    }
    if (!last) return false;
    if (last == tmp) {
        last[1] = '\0';
    } else if (last == tmp + 2 && tmp[1] == ':') {
        last[1] = '\0';
    } else {
        *last = '\0';
    }
    if (strlen(tmp) >= out_sz) return false;
    snprintf(out, out_sz, "%s", tmp);
    CmNormalizeSeparators(out);
    return true;
}

static bool CmFileExists(const char *path)
{
    if (!path || !path[0]) return false;
#ifdef _WIN32
    DWORD attr = GetFileAttributesA(path);
    return attr != INVALID_FILE_ATTRIBUTES && !(attr & FILE_ATTRIBUTE_DIRECTORY);
#else
    struct stat st;
    return stat(path, &st) == 0 && S_ISREG(st.st_mode);
#endif
}

static bool CmDirExists(const char *path)
{
    if (!path || !path[0]) return false;
#ifdef _WIN32
    DWORD attr = GetFileAttributesA(path);
    return attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY);
#else
    struct stat st;
    return stat(path, &st) == 0 && S_ISDIR(st.st_mode);
#endif
}

static bool CmIsProjectRoot(const char *dir)
{
    char cmake_path[SOE_CM_PATH_MAX];
    char cfg_path[SOE_CM_PATH_MAX];
    if (!CmJoinPath(cmake_path, sizeof(cmake_path), dir, "CMakeLists.txt")) return false;
    if (!CmJoinPath(cfg_path, sizeof(cfg_path), dir, "recomp/bank00.cfg")) return false;
    return CmFileExists(cmake_path) && CmFileExists(cfg_path);
}

static void CmResolveLayout(void)
{
    s_project_root_dir[0] = '\0';
    snprintf(s_primary_soundtracks_dir, sizeof(s_primary_soundtracks_dir), "soundtracks");
    s_secondary_soundtracks_dir[0] = '\0';

#ifdef __ANDROID__
    return;
#else
    /* When launched from <ProjectRoot>/build/ (e.g., Windows/Linux Setup Pack after
     * Generate & Rebuild) or <ProjectRoot>/build/<Config>/, soundtracks/ lives at
     * <ProjectRoot>/soundtracks/ alongside the launcher and README. Also scan local
     * soundtracks/ in the build directory if it already exists. */
    if (!CmIsProjectRoot(".")) {
        const char *candidates[2] = { "..", "../.." };
        for (int i = 0; i < 2; i++) {
            if (CmIsProjectRoot(candidates[i])) {
                snprintf(s_project_root_dir, sizeof(s_project_root_dir), "%s", candidates[i]);
                CmNormalizeSeparators(s_project_root_dir);
                CmJoinPath(s_primary_soundtracks_dir, sizeof(s_primary_soundtracks_dir),
                           s_project_root_dir, "soundtracks");
                if (CmDirExists("soundtracks")) {
                    snprintf(s_secondary_soundtracks_dir, sizeof(s_secondary_soundtracks_dir),
                             "soundtracks");
                }
                return;
            }
        }
    } else {
        snprintf(s_project_root_dir, sizeof(s_project_root_dir), ".");
        return;
    }

    /* Fallback if CWD was not anchored to the executable directory (e.g. --config). */
    char exe_dir[SOE_CM_PATH_MAX];
    if (snesrecomp_exe_dir_path("", exe_dir, sizeof(exe_dir))) {
        CmStripTrailingSeps(exe_dir);
        CmNormalizeSeparators(exe_dir);
        if (!CmIsProjectRoot(exe_dir)) {
            char parent1[SOE_CM_PATH_MAX];
            char parent2[SOE_CM_PATH_MAX];
            const char *found_root = NULL;
            if (CmParentDir(exe_dir, parent1, sizeof(parent1))) {
                if (CmIsProjectRoot(parent1)) {
                    found_root = parent1;
                } else if (CmParentDir(parent1, parent2, sizeof(parent2)) &&
                           CmIsProjectRoot(parent2)) {
                    found_root = parent2;
                }
            }
            if (found_root) {
                snprintf(s_project_root_dir, sizeof(s_project_root_dir), "%s", found_root);
                CmNormalizeSeparators(s_project_root_dir);
                CmJoinPath(s_primary_soundtracks_dir, sizeof(s_primary_soundtracks_dir),
                           s_project_root_dir, "soundtracks");
                char exe_st[SOE_CM_PATH_MAX];
                if (CmJoinPath(exe_st, sizeof(exe_st), exe_dir, "soundtracks") &&
                    CmDirExists(exe_st)) {
                    snprintf(s_secondary_soundtracks_dir, sizeof(s_secondary_soundtracks_dir),
                             "%s", exe_st);
                }
                return;
            }
        }
        if (!CmDirExists("soundtracks")) {
            char exe_st[SOE_CM_PATH_MAX];
            if (CmJoinPath(exe_st, sizeof(exe_st), exe_dir, "soundtracks") &&
                CmDirExists(exe_st)) {
                snprintf(s_primary_soundtracks_dir, sizeof(s_primary_soundtracks_dir),
                         "%s", exe_st);
            }
        }
    }
#endif
}

static void CmLoadPackJsonDir(SoeSoundtrackPack *pack, const char *dir_path)
{
    if (!pack || !dir_path || !dir_path[0]) return;
    char json_path[SOE_CM_PATH_MAX];
    if (!CmJoinPath(json_path, sizeof(json_path), dir_path, "pack.json")) return;

    FILE *f = fopen(json_path, "rb");
    if (!f) return;

    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz <= 0 || sz > 2 * 1024 * 1024) {
        fclose(f);
        return;
    }

    char *buf = (char *)malloc((size_t)sz + 1u);
    if (!buf) {
        fclose(f);
        return;
    }
    size_t rd = fread(buf, 1, (size_t)sz, f);
    fclose(f);
    buf[rd] = '\0';

    const char *p = JsonSkipWs(buf);
    if (*p != '{') {
        fprintf(stderr, "[CustomMusic] Warning: %s does not start with '{'\n", json_path);
        free(buf);
        return;
    }
    p++;

    while (*p) {
        p = JsonSkipWs(p);
        if (*p == '}' || *p == '\0') break;
        if (*p == ',') { p++; continue; }

        char track_key[128];
        p = JsonParseString(p, track_key, sizeof(track_key));
        if (!p) break;
        p = JsonSkipWs(p);
        if (*p != ':') break;
        p = JsonSkipWs(p + 1);

        int sid = CmMatchTrackKey(track_key, strlen(track_key), SOE_AUDIO_FMT_NONE);
        if (*p != '{') {
            p = JsonSkipValue(p);
            continue;
        }
        p++; /* enter track object */

        SoeJsonTrackOverride ovr;
        memset(&ovr, 0, sizeof(ovr));

        while (*p) {
            p = JsonSkipWs(p);
            if (*p == '}' || *p == '\0') { if (*p == '}') p++; break; }
            if (*p == ',') { p++; continue; }

            char field[64];
            p = JsonParseString(p, field, sizeof(field));
            if (!p) break;
            p = JsonSkipWs(p);
            if (*p != ':') break;
            p = JsonSkipWs(p + 1);

            if (CmStrCaseCmp(field, "loop") == 0) {
                if (strncmp(p, "true", 4) == 0) {
                    ovr.has_loop_override = true;
                    ovr.loop = true;
                    p += 4;
                } else if (strncmp(p, "false", 5) == 0) {
                    ovr.has_loop_override = true;
                    ovr.loop = false;
                    p += 5;
                } else {
                    p = JsonSkipValue(p);
                }
            } else if (CmStrCaseCmp(field, "loop_start") == 0 ||
                       CmStrCaseCmp(field, "loop_start_sec") == 0 ||
                       CmStrCaseCmp(field, "loop_start_samples") == 0) {
                double v = 0.0;
                bool is_flt = false;
                const char *np = JsonParseNumber(p, &v, &is_flt);
                if (np) {
                    ovr.has_loop_start = true;
                    ovr.loop_start_val = v;
                    if (CmStrCaseCmp(field, "loop_start_sec") == 0) ovr.loop_start_is_float = true;
                    else if (CmStrCaseCmp(field, "loop_start_samples") == 0) ovr.loop_start_is_float = false;
                    else ovr.loop_start_is_float = is_flt;
                    p = np;
                } else {
                    p = JsonSkipValue(p);
                }
            } else if (CmStrCaseCmp(field, "loop_end") == 0 ||
                       CmStrCaseCmp(field, "loop_end_sec") == 0 ||
                       CmStrCaseCmp(field, "loop_end_samples") == 0) {
                double v = 0.0;
                bool is_flt = false;
                const char *np = JsonParseNumber(p, &v, &is_flt);
                if (np) {
                    ovr.has_loop_end = true;
                    ovr.loop_end_val = v;
                    if (CmStrCaseCmp(field, "loop_end_sec") == 0) ovr.loop_end_is_float = true;
                    else if (CmStrCaseCmp(field, "loop_end_samples") == 0) ovr.loop_end_is_float = false;
                    else ovr.loop_end_is_float = is_flt;
                    p = np;
                } else {
                    p = JsonSkipValue(p);
                }
            } else if (CmStrCaseCmp(field, "gain_db") == 0) {
                double v = 0.0;
                bool is_flt = false;
                const char *np = JsonParseNumber(p, &v, &is_flt);
                if (np) {
                    if (v < -48.0) v = -48.0;
                    if (v > 18.0) v = 18.0;
                    ovr.has_gain_db = true;
                    ovr.gain_db = (float)v;
                    p = np;
                } else {
                    p = JsonSkipValue(p);
                }
            } else {
                p = JsonSkipValue(p);
            }
        }

        if (sid >= 0 && sid < SOE_CM_MAX_SONGS) {
            pack->slots[sid].json_ovr = ovr;
        }
    }

    free(buf);
}

/* ── Auto-Generated TRACKLIST.txt and README.txt ────────────────────────────── */

static void CmWriteGuideFilesToDir(const char *dir)
{
    if (!dir || !dir[0]) return;
    CmMkdir(dir);

    char tracklist_path[SOE_CM_PATH_MAX];
    char readme_path[SOE_CM_PATH_MAX];

    /* 1. Always keep TRACKLIST.txt fresh */
    if (CmJoinPath(tracklist_path, sizeof(tracklist_path), dir, "TRACKLIST.txt")) {
        FILE *tf = fopen(tracklist_path, "w");
        if (tf) {
            fprintf(tf,
                "========================================================================\n"
                "  EVERTOPIA - COMPLETE TRACKLIST (69 Playable SNES Tracks)\n"
                "========================================================================\n"
                "\n"
                "How to use:\n"
                "  Rename any audio file (.flac, .ogg, .wav, .pcm, or .mp3) so it starts\n"
                "  with the Dec ID (e.g. \"21.mp3\" or \"21 - Main Title.flac\") or Hex ID\n"
                "  (e.g. \"0x15.ogg\"), and drop it into soundtracks/ or a subfolder pack!\n"
                "\n"
                "Community track titles via SNESmusic.org (SquareTex & YK);\n"
                "original score by Jeremy Soule. IDs match Secret of Evermore (USA) ROM.\n"
                "\n"
                "Dec | Hex  | Loop     | Track Title                  | Example Filename\n"
                "----+------+----------+------------------------------+-----------------------------\n");
            for (int i = 0; i < kSoeTrackCount; i++) {
                const SoeTrackInfo *t = &kSoeTracks[i];
                char safe[96];
                SoeSanitizeFilename(t->title, safe, sizeof(safe));
                fprintf(tf, "%02u  | 0x%02X | %-8s | %-28s | %02u - %s.flac\n",
                        (unsigned)t->song_id,
                        (unsigned)t->song_id,
                        t->default_loop ? "Loop" : "One-Shot",
                        t->title,
                        (unsigned)t->song_id,
                        safe);
            }
            fprintf(tf,
                "\n"
                "Note: Track ID 39 (0x27) is an unused silent slot in the original ROM.\n"
                "Note: The Title Screen plays Track 00 (0x00, Machinery) and Track 36 (0x24,\n"
                "      Staff Roll) during the attract demo; the File Select Menu & Name Entry\n"
                "      plays Track 21 (0x15). SNESmusic.org lists a separate \"02 Menu\" track,\n"
                "      but the retail ROM uses one song slot (21 / 0x15) for File Select.\n"
                "Note: Track 37 (0x25) is used for both A Boy and His Dog (Podunk 1995) and\n"
                "      Nobilia's Quiet Plaza.\n");
            fclose(tf);
        }
    }

    /* 2. Auto-generate README.txt */
    if (CmJoinPath(readme_path, sizeof(readme_path), dir, "README.txt")) {
        FILE *rf = fopen(readme_path, "w");
        if (rf) {
            fprintf(rf,
                "====================================================\n"
                "  EVERTOPIA - CUSTOM SOUNDTRACK GUIDE\n"
                "====================================================\n"
                "\n"
                "Want to replace one song, a few songs, or the whole\n"
                "soundtrack? You don't need to convert files or edit\n"
                "configs. Just drop your audio files in this folder\n"
                "(located in the main Evertopia folder alongside\n"
                "Configs/ and the launcher/README).\n"
                "\n"
                "--- QUICK START (THE 30-SECOND VERSION) ------------\n"
                "\n"
                "1. Open TRACKLIST.txt in this folder to find the\n"
                "   number of the song you want to replace.\n"
                "   (Example: 21 = Main Title, 08 = Southern Jungle)\n"
                "\n"
                "2. Rename your audio file so it starts with that\n"
                "   number. Anything after the number is optional:\n"
                "     - 21.mp3                  (works!)\n"
                "     - 21_Main_Title.flac      (works!)\n"
                "     - 21 - Cool Remix.ogg     (works!)\n"
                "     - 0x15.wav                (works!)\n"
                "     - Main Title.mp3          (works!)\n"
                "\n"
                "3. Drop the file into this folder and launch the\n"
                "   game. Any song you don't replace will keep\n"
                "   playing the original SNES music automatically,\n"
                "   and all SNES sound effects stay intact!\n"
                "\n"
                "Supported formats: .flac, .ogg, .wav, .pcm, .mp3\n"
                "(If you put two formats of the same track number in\n"
                "here, the game picks the highest quality:\n"
                "FLAC -> OGG -> WAV -> PCM (MSU-1) -> MP3.)\n"
                "\n"
                "Tip: Custom songs are often louder than SNES audio.\n"
                "If a track is too loud or too quiet, adjust the\n"
                "\"Custom Music Volume\" slider in the in-game menu:\n"
                "  Audio Options -> Custom Music Volume\n"
                "\n"
                "--- MULTIPLE SOUNDTRACK PACKS (OPTIONAL) -----------\n"
                "\n"
                "Want to keep more than one soundtrack installed and\n"
                "switch between them in-game?\n"
                "\n"
                "Just put each soundtrack in its own subfolder:\n"
                "  soundtracks/\n"
                "    Orchestral/\n"
                "      21 - Main Title.flac\n"
                "      08 - Southern Jungle.flac\n"
                "    Chiptune_Remix/\n"
                "      08.ogg\n"
                "\n"
                "Then pick your active pack under:\n"
                "  In-Game Menu -> Audio Options -> Soundtrack Pack\n"
                "\n"
                "You can switch packs, click Rescan Packs, or go back\n"
                "to Original (SPC) live without restarting the game.\n"
                "\n"
                "--- ADVANCED: CUSTOM LOOP POINTS (OPTIONAL) --------\n"
                "\n"
                "By default, custom songs loop cleanly from the end\n"
                "back to the beginning (short fanfares play once).\n"
                "If your track has an intro you only want to play\n"
                "once, you have three options:\n"
                "\n"
                "1. Audio Tags (OGG / FLAC):\n"
                "   The game automatically reads standard LOOPSTART\n"
                "   and LOOPLENGTH (or LOOPEND) metadata tags in\n"
                "   PCM sample frames.\n"
                "\n"
                "2. SNES MSU-1 (.pcm):\n"
                "   Standard MSU-1 .pcm files (44.1 kHz stereo PCM\n"
                "   with the 8-byte MSU1 loop header) work natively!\n"
                "\n"
                "3. pack.json (Any Format):\n"
                "   Drop an optional pack.json file into your pack\n"
                "   folder to set loop points or per-track volume:\n"
                "\n"
                "   {\n"
                "     \"08\": {\n"
                "       \"loop\": true,\n"
                "       \"loop_start\": 4.25,\n"
                "       \"loop_end\": 128.5,\n"
                "       \"gain_db\": -3.0\n"
                "     }\n"
                "   }\n"
                "\n"
                "   (loop_start / loop_end accept seconds like 4.25\n"
                "   or exact PCM sample frame counts.)\n"
                "\n"
                "That's it! If a file is broken or unreadable, the\n"
                "game won't crash -- it logs a warning and falls\n"
                "back to the original SNES track automatically.\n");
            fclose(rf);
        }
    }
}

static void CmWriteGuideFiles(void)
{
    CmWriteGuideFilesToDir(s_primary_soundtracks_dir);
    if (s_secondary_soundtracks_dir[0] &&
        strcmp(s_secondary_soundtracks_dir, s_primary_soundtracks_dir) != 0 &&
        CmDirExists(s_secondary_soundtracks_dir)) {
        CmWriteGuideFilesToDir(s_secondary_soundtracks_dir);
    }
}

/* ── Directory & Pack Scanner ───────────────────────────────────────────────── */

static void CmScanAudioDirIntoPack(SoeSoundtrackPack *pack, const char *dir_path)
{
    if (!pack || !dir_path || !dir_path[0]) return;

#ifdef _WIN32
    char pattern[SOE_CM_PATH_MAX];
    if (!CmJoinPath(pattern, sizeof(pattern), dir_path, "*")) return;
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(pattern, &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
            size_t stem_len = 0;
            SoeCustomAudioFmt fmt = CmDetectExtension(fd.cFileName, &stem_len);
            if (fmt == SOE_AUDIO_FMT_NONE) continue;
            int sid = CmMatchTrackKey(fd.cFileName, stem_len, fmt);
            if (sid < 0 || sid >= SOE_CM_MAX_SONGS) continue;

            char full[SOE_CM_PATH_MAX];
            if (!CmJoinPath(full, sizeof(full), dir_path, fd.cFileName)) continue;

            SoePackTrackSlot *slot = &pack->slots[sid];
            if (slot->fmt == SOE_AUDIO_FMT_NONE) {
                pack->track_count++;
            }
            if ((int)fmt > (int)slot->fmt) {
                slot->fmt = fmt;
                slot->failed = false;
                snprintf(slot->path, sizeof(slot->path), "%s", full);
            }
        } while (FindNextFileA(h, &fd));
        FindClose(h);
    }
#else
    DIR *d = opendir(dir_path);
    if (d) {
        struct dirent *ent;
        while ((ent = readdir(d)) != NULL) {
            if (ent->d_name[0] == '.') continue;
            char full[SOE_CM_PATH_MAX];
            if (!CmJoinPath(full, sizeof(full), dir_path, ent->d_name)) continue;
            struct stat st;
            if (stat(full, &st) != 0 || S_ISDIR(st.st_mode)) continue;

            size_t stem_len = 0;
            SoeCustomAudioFmt fmt = CmDetectExtension(ent->d_name, &stem_len);
            if (fmt == SOE_AUDIO_FMT_NONE) continue;
            int sid = CmMatchTrackKey(ent->d_name, stem_len, fmt);
            if (sid < 0 || sid >= SOE_CM_MAX_SONGS) continue;

            SoePackTrackSlot *slot = &pack->slots[sid];
            if (slot->fmt == SOE_AUDIO_FMT_NONE) {
                pack->track_count++;
            }
            if ((int)fmt > (int)slot->fmt) {
                slot->fmt = fmt;
                slot->failed = false;
                snprintf(slot->path, sizeof(slot->path), "%s", full);
            }
        }
        closedir(d);
    }
#endif
}

static void CmScanPackDir(SoeSoundtrackPack *pack)
{
    if (!pack || !pack->dir_path[0]) return;
    memset(pack->slots, 0, sizeof(pack->slots));
    pack->track_count = 0;

    /* Load optional pack.json first so overrides attach cleanly */
    CmLoadPackJsonDir(pack, pack->dir_path);
    if (pack->extra_dir_path[0]) {
        CmLoadPackJsonDir(pack, pack->extra_dir_path);
    }

    CmScanAudioDirIntoPack(pack, pack->dir_path);
    if (pack->extra_dir_path[0]) {
        CmScanAudioDirIntoPack(pack, pack->extra_dir_path);
    }
}

typedef struct {
    char name[SOE_CM_NAME_MAX];
    char primary_dir[SOE_CM_PATH_MAX];
    char extra_dir[SOE_CM_PATH_MAX];
} CmSubdirEntry;

static int CmCompareSubdirNames(const void *a, const void *b)
{
    const CmSubdirEntry *ea = (const CmSubdirEntry *)a;
    const CmSubdirEntry *eb = (const CmSubdirEntry *)b;
    return CmStrCaseCmp(ea->name, eb->name);
}

/* ── Config Persistence (Configs/soe_audio.cfg) ─────────────────────────────── */

static void CmGetConfigDirs(char *out_dir, size_t dir_sz, char *out_file, size_t file_sz)
{
    if (s_project_root_dir[0] != '\0' && strcmp(s_project_root_dir, ".") != 0) {
        char local_cfg[SOE_CM_PATH_MAX];
        if (CmJoinPath(local_cfg, sizeof(local_cfg), "Configs", "soe_audio.cfg") &&
            CmFileExists(local_cfg)) {
            snprintf(out_dir, dir_sz, "Configs");
            snprintf(out_file, file_sz, "%s", local_cfg);
            return;
        }
        char root_cfg_dir[SOE_CM_PATH_MAX];
        if (CmJoinPath(root_cfg_dir, sizeof(root_cfg_dir), s_project_root_dir, "Configs") &&
            CmJoinPath(out_file, file_sz, root_cfg_dir, "soe_audio.cfg")) {
            snprintf(out_dir, dir_sz, "%s", root_cfg_dir);
            return;
        }
    }
    snprintf(out_dir, dir_sz, "Configs");
    CmJoinPath(out_file, file_sz, "Configs", "soe_audio.cfg");
}

static void CmSaveConfig(void)
{
    CmResolveLayout();
    char cfg_dir[SOE_CM_PATH_MAX];
    char cfg_file[SOE_CM_PATH_MAX];
    CmGetConfigDirs(cfg_dir, sizeof(cfg_dir), cfg_file, sizeof(cfg_file));

    CmMkdir(cfg_dir);
    FILE *f = fopen(cfg_file, "w");
    if (!f) return;
    const char *pack_name = "Default";
    if (s_active_pack_idx >= 0 && s_active_pack_idx < s_pack_count) {
        pack_name = s_packs[s_active_pack_idx].id_name;
    }
    fprintf(f, "{\n");
    fprintf(f, "  \"soundtrack_pack\": \"%s\",\n", pack_name);
    fprintf(f, "  \"custom_music_volume\": %d\n", s_custom_vol_pct);
    fprintf(f, "}\n");
    fclose(f);
}

static void CmLoadConfig(void)
{
    CmResolveLayout();
    char cfg_dir[SOE_CM_PATH_MAX];
    char cfg_file[SOE_CM_PATH_MAX];
    CmGetConfigDirs(cfg_dir, sizeof(cfg_dir), cfg_file, sizeof(cfg_file));

    FILE *f = fopen(cfg_file, "r");
    if (!f) {
        CmSaveConfig();
        return;
    }
    char line[256];
    while (fgets(line, sizeof(line), f)) {
        int vol = 70;
        if (sscanf(line, " \"custom_music_volume\": %d", &vol) == 1) {
            if (vol < 0) vol = 0;
            if (vol > 150) vol = 150;
            s_custom_vol_pct = vol;
        } else {
            const char *k = strstr(line, "\"soundtrack_pack\"");
            if (k) {
                const char *colon = strchr(k, ':');
                if (colon) {
                    char name[SOE_CM_NAME_MAX];
                    if (JsonParseString(colon + 1, name, sizeof(name)) && name[0]) {
                        snprintf(s_saved_pack_name, sizeof(s_saved_pack_name), "%s", name);
                    }
                }
            }
        }
    }
    fclose(f);
}

/* ── Streaming Decoder Abstraction (Background Thread Only) ─────────────────── */

typedef struct {
    SoeCustomAudioFmt fmt;
    uint32_t sample_rate;
    uint32_t channels;
    uint64_t total_frames;
    uint64_t cur_frame;
    bool loop_enabled;
    uint64_t loop_start;
    uint64_t loop_end; /* 0 means loop at EOF */
    float track_gain;  /* linear gain from pack.json gain_db */

    /* Embedded Vorbis/FLAC metadata parsed during open */
    bool tag_has_start;
    uint64_t tag_start;
    bool tag_has_length;
    uint64_t tag_length;
    bool tag_has_end;
    uint64_t tag_end;

    /* Format-specific handles */
    drflac *flac;
    stb_vorbis *ogg;
    drwav wav;
    bool wav_open;
    drmp3 mp3;
    bool mp3_open;
    FILE *pcm_file;
} SoeAudioStream;

static bool CmParseU64Tag(const char *val, uint64_t *out)
{
    if (!val || !isdigit((unsigned char)*val)) return false;
    char *endp = NULL;
    unsigned long long v = strtoull(val, &endp, 10);
    if (!endp || endp == val) return false;
    *out = (uint64_t)v;
    return true;
}

static void CmCheckVorbisComment(SoeAudioStream *st, const char *entry, size_t len)
{
    if (!st || !entry || len == 0) return;
    const char *eq = (const char *)memchr(entry, '=', len);
    if (!eq) return;
    size_t klen = (size_t)(eq - entry);
    size_t vlen = len - klen - 1u;
    if (vlen == 0 || vlen >= 64) return;

    char val[64];
    memcpy(val, eq + 1, vlen);
    val[vlen] = '\0';

    uint64_t parsed = 0;
    if (klen == 9 && CmStrNCaseCmp(entry, "LOOPSTART", 9) == 0) {
        if (CmParseU64Tag(val, &parsed)) { st->tag_has_start = true; st->tag_start = parsed; }
    } else if (klen == 10 && CmStrNCaseCmp(entry, "LOOPLENGTH", 10) == 0) {
        if (CmParseU64Tag(val, &parsed)) { st->tag_has_length = true; st->tag_length = parsed; }
    } else if (klen == 7 && CmStrNCaseCmp(entry, "LOOPEND", 7) == 0) {
        if (CmParseU64Tag(val, &parsed)) { st->tag_has_end = true; st->tag_end = parsed; }
    }
}

static void CmFlacMetadataCb(void *pUserData, drflac_metadata *pMetadata)
{
    SoeAudioStream *st = (SoeAudioStream *)pUserData;
    if (!st || !pMetadata) return;
    if (pMetadata->type == DRFLAC_METADATA_BLOCK_TYPE_VORBIS_COMMENT) {
        drflac_vorbis_comment_iterator it;
        drflac_init_vorbis_comment_iterator(&it,
            pMetadata->data.vorbis_comment.commentCount,
            pMetadata->data.vorbis_comment.pComments);
        drflac_uint32 clen = 0;
        const char *comment = NULL;
        while ((comment = drflac_next_vorbis_comment(&it, &clen)) != NULL) {
            CmCheckVorbisComment(st, comment, (size_t)clen);
        }
    }
}

static void CmStreamClose(SoeAudioStream *st)
{
    if (!st) return;
    if (st->flac) { drflac_close(st->flac); st->flac = NULL; }
    if (st->ogg)  { stb_vorbis_close(st->ogg); st->ogg = NULL; }
    if (st->wav_open) { drwav_uninit(&st->wav); st->wav_open = false; }
    if (st->mp3_open) { drmp3_uninit(&st->mp3); st->mp3_open = false; }
    if (st->pcm_file) { fclose(st->pcm_file); st->pcm_file = NULL; }
    memset(st, 0, sizeof(*st));
}

static uint64_t CmResolveJsonLoopValue(double val, bool is_float, uint32_t sample_rate, uint64_t total_frames)
{
    if (val <= 0.0 || sample_rate == 0) return 0;
    if (is_float) {
        return (uint64_t)(val * (double)sample_rate + 0.5);
    }
    /* Integer heuristic: if total_frames is known and val <= duration_sec + 2, treat as seconds;
     * otherwise treat as exact PCM sample frames. */
    double dur_sec = (total_frames > 0) ? ((double)total_frames / (double)sample_rate) : 600.0;
    if (val <= dur_sec + 2.0) {
        return (uint64_t)(val * (double)sample_rate + 0.5);
    }
    return (uint64_t)(val + 0.5);
}

static bool CmStreamOpen(SoeAudioStream *st, const SoeDecoderRequest *req)
{
    CmStreamClose(st);
    if (!req || !req->path[0]) return false;

    st->fmt = req->fmt;
    st->loop_enabled = req->default_loop;
    st->track_gain = 1.0f;

    switch (req->fmt) {
    case SOE_AUDIO_FMT_FLAC:
        st->flac = drflac_open_file_with_metadata(req->path, CmFlacMetadataCb, st, NULL);
        if (!st->flac) return false;
        st->sample_rate = st->flac->sampleRate;
        st->channels = st->flac->channels;
        st->total_frames = st->flac->totalPCMFrameCount;
        break;

    case SOE_AUDIO_FMT_OGG: {
        int err = 0;
        st->ogg = stb_vorbis_open_filename(req->path, &err, NULL);
        if (!st->ogg) return false;
        stb_vorbis_info info = stb_vorbis_get_info(st->ogg);
        st->sample_rate = info.sample_rate;
        st->channels = (uint32_t)info.channels;
        st->total_frames = (uint64_t)stb_vorbis_stream_length_in_samples(st->ogg);
        stb_vorbis_comment cmt = stb_vorbis_get_comment(st->ogg);
        for (int i = 0; i < cmt.comment_list_length; i++) {
            if (cmt.comment_list[i]) {
                CmCheckVorbisComment(st, cmt.comment_list[i], strlen(cmt.comment_list[i]));
            }
        }
        break;
    }

    case SOE_AUDIO_FMT_WAV:
        if (!drwav_init_file(&st->wav, req->path, NULL)) return false;
        st->wav_open = true;
        st->sample_rate = st->wav.sampleRate;
        st->channels = st->wav.channels;
        st->total_frames = st->wav.totalPCMFrameCount;
        break;

    case SOE_AUDIO_FMT_MP3:
        if (!drmp3_init_file(&st->mp3, req->path, NULL)) return false;
        st->mp3_open = true;
        st->sample_rate = st->mp3.sampleRate;
        st->channels = st->mp3.channels;
        st->total_frames = drmp3_get_pcm_frame_count(&st->mp3);
        break;

    case SOE_AUDIO_FMT_PCM: {
        FILE *f = fopen(req->path, "rb");
        if (!f) return false;
        uint8_t hdr[8];
        if (fread(hdr, 1, 8, f) != 8 || memcmp(hdr, "MSU1", 4) != 0) {
            fclose(f);
            return false;
        }
        fseek(f, 0, SEEK_END);
        long sz = ftell(f);
        if (sz <= 8) {
            fclose(f);
            return false;
        }
        fseek(f, 8, SEEK_SET);
        uint32_t msu_loop = (uint32_t)hdr[4] |
                            ((uint32_t)hdr[5] << 8) |
                            ((uint32_t)hdr[6] << 16) |
                            ((uint32_t)hdr[7] << 24);
        st->pcm_file = f;
        st->sample_rate = 44100u;
        st->channels = 2u;
        st->total_frames = (uint64_t)(sz - 8L) / 4u;
        if (msu_loop > 0 && msu_loop < st->total_frames) {
            st->tag_has_start = true;
            st->tag_start = (uint64_t)msu_loop;
        }
        break;
    }

    default:
        return false;
    }

    if (st->sample_rate < 4000u || st->sample_rate > 384000u ||
        st->channels == 0u || st->channels > 8u) {
        CmStreamClose(st);
        return false;
    }

    /* Tier 1: Apply embedded Vorbis/FLAC/MSU-1 loop tags */
    if (st->tag_has_start) {
        st->loop_start = st->tag_start;
        if (st->tag_has_length && st->tag_length > 0) {
            st->loop_end = st->tag_start + st->tag_length;
        } else if (st->tag_has_end && st->tag_end > st->tag_start) {
            st->loop_end = st->tag_end;
        }
    }

    /* Tier 2: Apply optional pack.json overrides (take precedence over embedded tags) */
    if (req->ovr.has_loop_override) {
        st->loop_enabled = req->ovr.loop;
    }
    if (req->ovr.has_loop_start) {
        st->loop_start = CmResolveJsonLoopValue(req->ovr.loop_start_val,
                                                req->ovr.loop_start_is_float,
                                                st->sample_rate, st->total_frames);
    }
    if (req->ovr.has_loop_end) {
        st->loop_end = CmResolveJsonLoopValue(req->ovr.loop_end_val,
                                              req->ovr.loop_end_is_float,
                                              st->sample_rate, st->total_frames);
    }
    if (req->ovr.has_gain_db) {
        st->track_gain = powf(10.0f, req->ovr.gain_db / 20.0f);
    }

    /* Clamp / sanity-check loop points */
    if (st->total_frames > 0 && st->loop_start >= st->total_frames) {
        st->loop_start = 0;
    }
    if (st->loop_end > 0 && st->loop_end <= st->loop_start) {
        st->loop_end = 0;
    }
    if (st->total_frames > 0 && st->loop_end > st->total_frames) {
        st->loop_end = st->total_frames;
    }

    st->cur_frame = 0;
    return true;
}

static bool CmStreamSeek(SoeAudioStream *st, uint64_t frame)
{
    bool ok = false;
    switch (st->fmt) {
    case SOE_AUDIO_FMT_FLAC:
        ok = drflac_seek_to_pcm_frame(st->flac, (drflac_uint64)frame) == DRFLAC_TRUE;
        break;
    case SOE_AUDIO_FMT_OGG:
        ok = stb_vorbis_seek_frame(st->ogg, (unsigned int)frame) != 0;
        break;
    case SOE_AUDIO_FMT_WAV:
        ok = drwav_seek_to_pcm_frame(&st->wav, (drwav_uint64)frame) == DRWAV_TRUE;
        break;
    case SOE_AUDIO_FMT_MP3:
        ok = drmp3_seek_to_pcm_frame(&st->mp3, (drmp3_uint64)frame) == DRMP3_TRUE;
        break;
    case SOE_AUDIO_FMT_PCM:
        ok = (fseek(st->pcm_file, (long)(8u + frame * 4u), SEEK_SET) == 0);
        break;
    default:
        break;
    }
    if (ok) st->cur_frame = frame;
    return ok;
}

/* Read up to max_frames decoded stereo float frames into out_lr[max_frames * 2]. */
static uint32_t CmStreamReadStereoF32(SoeAudioStream *st, float *out_lr, uint32_t max_frames)
{
    if (!st || max_frames == 0) return 0;

    /* Respect exact loop_end boundary before reading */
    if (st->loop_enabled && st->loop_end > 0 && st->cur_frame >= st->loop_end) {
        return 0;
    }
    if (st->loop_enabled && st->loop_end > 0) {
        uint64_t rem = st->loop_end - st->cur_frame;
        if ((uint64_t)max_frames > rem) {
            max_frames = (uint32_t)rem;
        }
    }

    float scratch[1024 * 8];
    if (max_frames > 1024u) max_frames = 1024u;
    uint32_t got = 0;

    switch (st->fmt) {
    case SOE_AUDIO_FMT_FLAC:
        got = (uint32_t)drflac_read_pcm_frames_f32(st->flac, max_frames, scratch);
        break;
    case SOE_AUDIO_FMT_OGG:
        got = (uint32_t)stb_vorbis_get_samples_float_interleaved(
            st->ogg, (int)st->channels, scratch, (int)(max_frames * st->channels));
        break;
    case SOE_AUDIO_FMT_WAV:
        got = (uint32_t)drwav_read_pcm_frames_f32(&st->wav, max_frames, scratch);
        break;
    case SOE_AUDIO_FMT_MP3:
        got = (uint32_t)drmp3_read_pcm_frames_f32(&st->mp3, max_frames, scratch);
        break;
    case SOE_AUDIO_FMT_PCM: {
        int16_t raw[1024 * 2];
        size_t n = fread(raw, 4, max_frames, st->pcm_file);
        got = (uint32_t)n;
        for (uint32_t i = 0; i < got; i++) {
            out_lr[i * 2u]      = (float)raw[i * 2u] / 32768.0f;
            out_lr[i * 2u + 1u] = (float)raw[i * 2u + 1u] / 32768.0f;
        }
        st->cur_frame += got;
        return got;
    }
    default:
        return 0;
    }

    uint32_t ch = st->channels;
    if (ch == 1u) {
        for (uint32_t i = 0; i < got; i++) {
            out_lr[i * 2u] = out_lr[i * 2u + 1u] = scratch[i];
        }
    } else if (ch == 2u) {
        memcpy(out_lr, scratch, (size_t)got * 2u * sizeof(float));
    } else {
        for (uint32_t i = 0; i < got; i++) {
            out_lr[i * 2u]      = scratch[i * ch];
            out_lr[i * 2u + 1u] = scratch[i * ch + 1u];
        }
    }

    st->cur_frame += got;
    return got;
}

/* ── Background Streaming Decoder Thread ────────────────────────────────────── */

static int SDLCALL CmDecoderThreadMain(void *userdata)
{
    (void)userdata;
    SoeAudioStream stream;
    memset(&stream, 0, sizeof(stream));

    uint32_t cur_cmd_seq = 0;
    bool stream_open = false;
    bool eof_done = false;

    /* Streaming resampler state */
    float src_buf[1024 * 2];
    uint32_t src_count = 0;
    uint32_t src_idx = 0;
    float prev_l = 0.0f, prev_r = 0.0f;
    float curr_l = 0.0f, curr_r = 0.0f;
    double resamp_phase = 1.0;

    for (;;) {
        SoeDecoderRequest local_req;
        bool has_new_cmd = false;

        SDL_LockMutex(s_dec_mutex);
        if (s_dec_quit) {
            SDL_UnlockMutex(s_dec_mutex);
            break;
        }
        if (s_dec_req.cmd_seq != cur_cmd_seq) {
            local_req = s_dec_req;
            cur_cmd_seq = local_req.cmd_seq;
            has_new_cmd = true;
        } else if (!stream_open || eof_done) {
            CmWaitCondTimeout(s_dec_cond, s_dec_mutex, 25);
            SDL_UnlockMutex(s_dec_mutex);
            continue;
        }
        SDL_UnlockMutex(s_dec_mutex);

        if (has_new_cmd) {
            CmStreamClose(&stream);
            stream_open = false;
            eof_done = false;
            src_count = 0;
            src_idx = 0;
            prev_l = prev_r = curr_l = curr_r = 0.0f;
            resamp_phase = 1.0;

            /* Publish lock-free flush marker at current monotonic write cursor (never rewind write!) */
            uint32_t wr = CmAtomicLoadU32(&s_ring_write);
            CmAtomicStoreU32(&s_ring_flush_pos, wr);
            CmAtomicStoreU32(&s_ring_gen, CmAtomicLoadU32(&s_ring_gen) + 1u);

            if (!local_req.active) {
                CmAtomicStoreI32(&s_stream_active, 0);
                continue;
            }

            if (CmStreamOpen(&stream, &local_req)) {
                stream_open = true;
                CmAtomicStoreI32(&s_stream_active, 1);
                fprintf(stderr,
                        "[CustomMusic] Streaming track %02u (0x%02X %s) from '%s' (%u Hz, %uch, loop=%s, loop_start=%llu, loop_end=%llu)\n",
                        (unsigned)local_req.song_id, (unsigned)local_req.song_id,
                        SoeGetTrackTitle(local_req.song_id), local_req.path,
                        (unsigned)stream.sample_rate, (unsigned)stream.channels,
                        stream.loop_enabled ? "on" : "off",
                        (unsigned long long)stream.loop_start,
                        (unsigned long long)stream.loop_end);
            } else {
                fprintf(stderr,
                        "[CustomMusic] Warning: Failed to open/decode '%s' — falling back to native SPC700.\n",
                        local_req.path);
                CmAtomicStoreI32(&s_stream_active, 0);
                CmAtomicStoreU32(&s_decoder_failed_rev, local_req.pack_rev);
                CmAtomicStoreI32(&s_decoder_failed_song, (int32_t)local_req.song_id);
            }
        }

        if (!stream_open || eof_done) continue;

        /* Keep up to half the ring buffer (~340 ms) filled ahead of the audio callback */
        uint32_t rd = CmAtomicLoadU32(&s_ring_read);
        uint32_t wr = CmAtomicLoadU32(&s_ring_write);
        uint32_t queued = wr - rd;
        if (queued >= (SOE_CM_RING_FRAMES / 2u)) {
            SDL_LockMutex(s_dec_mutex);
            if (!s_dec_quit && s_dec_req.cmd_seq == cur_cmd_seq) {
                CmWaitCondTimeout(s_dec_cond, s_dec_mutex, 8);
            }
            SDL_UnlockMutex(s_dec_mutex);
            continue;
        }

        int32_t out_rate = CmAtomicLoadI32(&s_audio_rate);
        if (out_rate < 8000 || out_rate > 192000) out_rate = 48000;
        double step = (double)stream.sample_rate / (double)out_rate;
        float gain = stream.track_gain;

        uint32_t to_produce = (SOE_CM_RING_FRAMES / 2u) - queued;
        if (to_produce > 2048u) to_produce = 2048u;

        uint32_t produced = 0;
        int consecutive_empty = 0;

        while (produced < to_produce) {
            while (resamp_phase >= 1.0) {
                if (src_idx >= src_count) {
                    src_idx = 0;
                    src_count = CmStreamReadStereoF32(&stream, src_buf, 1024u);
                    if (src_count == 0) {
                        if (stream.loop_enabled) {
                            consecutive_empty++;
                            if (consecutive_empty > 2 || !CmStreamSeek(&stream, stream.loop_start)) {
                                eof_done = true;
                                break;
                            }
                            src_count = CmStreamReadStereoF32(&stream, src_buf, 1024u);
                            if (src_count == 0) {
                                eof_done = true;
                                break;
                            }
                        } else {
                            eof_done = true;
                            break;
                        }
                    } else {
                        consecutive_empty = 0;
                    }
                }
                prev_l = curr_l;
                prev_r = curr_r;
                curr_l = src_buf[src_idx * 2u];
                curr_r = src_buf[src_idx * 2u + 1u];
                src_idx++;
                resamp_phase -= 1.0;
            }

            if (eof_done) break;

            float frac = (float)resamp_phase;
            float fl = (prev_l + (curr_l - prev_l) * frac) * gain;
            float fr = (prev_r + (curr_r - prev_r) * frac) * gain;
            resamp_phase += step;

            int32_t il = (int32_t)(fl * 32767.0f);
            int32_t ir = (int32_t)(fr * 32767.0f);
            if (il > 32767) il = 32767;
            else if (il < -32768) il = -32768;
            if (ir > 32767) ir = 32767;
            else if (ir < -32768) ir = -32768;

            uint32_t wi = ((wr + produced) & SOE_CM_RING_MASK) * 2u;
            s_ring[wi]      = (int16_t)il;
            s_ring[wi + 1u] = (int16_t)ir;
            produced++;
        }

        if (produced > 0) {
            CmAtomicStoreU32(&s_ring_write, wr + produced);
        }
    }

    CmStreamClose(&stream);
    return 0;
}

static void CmSendDecoderStop(void)
{
    if (!s_dec_mutex) return;
    SDL_LockMutex(s_dec_mutex);
    s_dec_cmd_seq++;
    memset(&s_dec_req, 0, sizeof(s_dec_req));
    s_dec_req.active = false;
    s_dec_req.cmd_seq = s_dec_cmd_seq;
    CmSignalCond(s_dec_cond);
    SDL_UnlockMutex(s_dec_mutex);
    CmAtomicStoreI32(&s_stream_active, 0);
}

static void CmSendDecoderPlay(uint8_t song_id, uint32_t pack_rev, const SoePackTrackSlot *slot)
{
    if (!s_dec_mutex || !slot) return;
    const SoeTrackInfo *info = SoeGetTrackInfo(song_id);
    SDL_LockMutex(s_dec_mutex);
    s_dec_cmd_seq++;
    memset(&s_dec_req, 0, sizeof(s_dec_req));
    s_dec_req.active = true;
    s_dec_req.cmd_seq = s_dec_cmd_seq;
    s_dec_req.pack_rev = pack_rev;
    s_dec_req.song_id = song_id;
    s_dec_req.fmt = slot->fmt;
    snprintf(s_dec_req.path, sizeof(s_dec_req.path), "%s", slot->path);
    s_dec_req.ovr = slot->json_ovr;
    s_dec_req.default_loop = info ? info->default_loop : true;
    CmSignalCond(s_dec_cond);
    SDL_UnlockMutex(s_dec_mutex);
}

/* ── Public API: Lifecycle, Rescan & Settings ───────────────────────────────── */

static void CmCollectSubdirs(const char *root_dir,
                             CmSubdirEntry *entries,
                             int *inout_count,
                             int max_entries)
{
    if (!root_dir || !root_dir[0] || !entries || !inout_count || max_entries <= 0) return;

#ifdef _WIN32
    char pattern[SOE_CM_PATH_MAX];
    if (!CmJoinPath(pattern, sizeof(pattern), root_dir, "*")) return;
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(pattern, &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) continue;
            if (fd.cFileName[0] == '.') continue;

            char full[SOE_CM_PATH_MAX];
            if (!CmJoinPath(full, sizeof(full), root_dir, fd.cFileName)) continue;

            int match = -1;
            for (int k = 0; k < *inout_count; k++) {
                if (CmStrCaseCmp(entries[k].name, fd.cFileName) == 0) {
                    match = k;
                    break;
                }
            }
            if (match >= 0) {
                if (!entries[match].extra_dir[0] &&
                    strcmp(entries[match].primary_dir, full) != 0) {
                    snprintf(entries[match].extra_dir, sizeof(entries[match].extra_dir), "%s", full);
                }
            } else if (*inout_count < max_entries) {
                CmSubdirEntry *e = &entries[(*inout_count)++];
                memset(e, 0, sizeof(*e));
                snprintf(e->name, sizeof(e->name), "%s", fd.cFileName);
                snprintf(e->primary_dir, sizeof(e->primary_dir), "%s", full);
            }
        } while (FindNextFileA(h, &fd));
        FindClose(h);
    }
#else
    DIR *d = opendir(root_dir);
    if (d) {
        struct dirent *ent;
        while ((ent = readdir(d)) != NULL) {
            if (ent->d_name[0] == '.') continue;
            char full[SOE_CM_PATH_MAX];
            if (!CmJoinPath(full, sizeof(full), root_dir, ent->d_name)) continue;
            struct stat st;
            if (stat(full, &st) == 0 && S_ISDIR(st.st_mode)) {
                int match = -1;
                for (int k = 0; k < *inout_count; k++) {
                    if (CmStrCaseCmp(entries[k].name, ent->d_name) == 0) {
                        match = k;
                        break;
                    }
                }
                if (match >= 0) {
                    if (!entries[match].extra_dir[0] &&
                        strcmp(entries[match].primary_dir, full) != 0) {
                        snprintf(entries[match].extra_dir, sizeof(entries[match].extra_dir), "%s", full);
                    }
                } else if (*inout_count < max_entries) {
                    CmSubdirEntry *e = &entries[(*inout_count)++];
                    memset(e, 0, sizeof(*e));
                    snprintf(e->name, sizeof(e->name), "%s", ent->d_name);
                    snprintf(e->primary_dir, sizeof(e->primary_dir), "%s", full);
                }
            }
        }
        closedir(d);
    }
#endif
}

int SoeCustomMusicRescan(void)
{
    CmResolveLayout();
    CmWriteGuideFiles();

    char prev_name[SOE_CM_NAME_MAX];
    if (s_pack_count > 0 && s_active_pack_idx >= 0 && s_active_pack_idx < s_pack_count) {
        snprintf(prev_name, sizeof(prev_name), "%s", s_packs[s_active_pack_idx].id_name);
    } else {
        snprintf(prev_name, sizeof(prev_name), "%s", s_saved_pack_name);
    }

    s_pack_count = 0;

    /* Index 0: Default loose files in soundtracks/ */
    {
        SoeSoundtrackPack *p = &s_packs[s_pack_count++];
        memset(p, 0, sizeof(*p));
        snprintf(p->id_name, sizeof(p->id_name), "Default");
        snprintf(p->display_name, sizeof(p->display_name), "Default (soundtracks/)");
        snprintf(p->dir_path, sizeof(p->dir_path), "%s", s_primary_soundtracks_dir);
        if (s_secondary_soundtracks_dir[0] &&
            strcmp(s_secondary_soundtracks_dir, s_primary_soundtracks_dir) != 0) {
            snprintf(p->extra_dir_path, sizeof(p->extra_dir_path), "%s",
                     s_secondary_soundtracks_dir);
        }
        CmScanPackDir(p);
    }

    /* Index 1: Original SNES SPC700 */
    {
        SoeSoundtrackPack *p = &s_packs[s_pack_count++];
        memset(p, 0, sizeof(*p));
        snprintf(p->id_name, sizeof(p->id_name), "Original");
        snprintf(p->display_name, sizeof(p->display_name), "Original (SPC)");
        p->dir_path[0] = '\0';
        p->track_count = 0;
    }

    /* Index 2+: Subfolder packs inside soundtracks/<PackName>/ (root & optional build dir) */
    CmSubdirEntry *entries = (CmSubdirEntry *)calloc((size_t)SOE_CM_MAX_PACKS, sizeof(CmSubdirEntry));
    int subdir_count = 0;
    if (entries) {
        CmCollectSubdirs(s_primary_soundtracks_dir, entries, &subdir_count, SOE_CM_MAX_PACKS - 2);
        if (s_secondary_soundtracks_dir[0] &&
            strcmp(s_secondary_soundtracks_dir, s_primary_soundtracks_dir) != 0) {
            CmCollectSubdirs(s_secondary_soundtracks_dir, entries, &subdir_count,
                             SOE_CM_MAX_PACKS - 2);
        }

        if (subdir_count > 1) {
            qsort(entries, (size_t)subdir_count, sizeof(entries[0]), CmCompareSubdirNames);
        }

        for (int i = 0; i < subdir_count && s_pack_count < SOE_CM_MAX_PACKS; i++) {
            SoeSoundtrackPack *p = &s_packs[s_pack_count++];
            memset(p, 0, sizeof(*p));
            snprintf(p->id_name, sizeof(p->id_name), "%s", entries[i].name);
            snprintf(p->display_name, sizeof(p->display_name), "%s", entries[i].name);
            snprintf(p->dir_path, sizeof(p->dir_path), "%s", entries[i].primary_dir);
            if (entries[i].extra_dir[0]) {
                snprintf(p->extra_dir_path, sizeof(p->extra_dir_path), "%s", entries[i].extra_dir);
            }
            CmScanPackDir(p);
        }
        free(entries);
    }

    /* Restore previously selected pack by name if still present */
    s_active_pack_idx = 0;
    for (int i = 0; i < s_pack_count; i++) {
        if (CmStrCaseCmp(s_packs[i].id_name, prev_name) == 0) {
            s_active_pack_idx = i;
            break;
        }
    }

    /* If Default is selected and has 0 loose tracks, auto-select the first populated
     * subfolder pack so drop-in soundtracks/<PackName>/ packs work immediately. */
    if (s_active_pack_idx == 0 && s_packs[0].track_count == 0) {
        for (int i = 2; i < s_pack_count; i++) {
            if (s_packs[i].track_count > 0) {
                s_active_pack_idx = i;
                break;
            }
        }
    }

    s_pack_revision++;
    CmAtomicStoreI32(&s_decoder_failed_song, -1);

    int active_tracks = (s_active_pack_idx >= 0 && s_active_pack_idx < s_pack_count)
                        ? s_packs[s_active_pack_idx].track_count : 0;
    fprintf(stderr, "[CustomMusic] Scanned '%s': %d pack(s) available, active='%s' (%d custom tracks)\n",
            s_primary_soundtracks_dir, s_pack_count,
            s_packs[s_active_pack_idx].display_name, active_tracks);
    return active_tracks;
}

static void CmUpgradeLegacySpcFilenames(void)
{
    for (int i = 0; i < kSoeTrackCount; i++) {
        uint8_t sid = kSoeTracks[i].song_id;
        char old_path[128];
        snprintf(old_path, sizeof(old_path), "Extract/SPC/Track %02d (ID $%02X).spc",
                 i + 1, (unsigned)sid);
        FILE *probe = fopen(old_path, "rb");
        if (!probe) continue;
        fclose(probe);

        char safe_title[96];
        SoeSanitizeFilename(kSoeTracks[i].title, safe_title, sizeof(safe_title));
        char new_path[160];
        snprintf(new_path, sizeof(new_path), "Extract/SPC/%02u - %s.spc",
                 (unsigned)sid, safe_title[0] ? safe_title : "Track");
        (void)rename(old_path, new_path);
    }
}

static void CmEnsureDecoderThread(void)
{
    if (s_dec_thread) return;
    if (!s_dec_mutex) s_dec_mutex = SDL_CreateMutex();
    if (!s_dec_cond)  s_dec_cond  = CmCreateCond();
    if (s_dec_mutex && s_dec_cond) {
        s_dec_quit = false;
        s_dec_thread = SDL_CreateThread(CmDecoderThreadMain, "SoeCustomMusic", NULL);
    }
}

void SoeCustomMusicInit(void)
{
    if (s_initialized) {
        CmEnsureDecoderThread();
        return;
    }
    s_initialized = true;

    CmUpgradeLegacySpcFilenames();
    CmLoadConfig();
    SoeCustomMusicRescan();

    memset(&s_dec_req, 0, sizeof(s_dec_req));
    if (SDL_WasInit(SDL_INIT_AUDIO) || SDL_WasInit(SDL_INIT_VIDEO)) {
        CmEnsureDecoderThread();
    }
}

void SoeCustomMusicShutdown(void)
{
    if (!s_initialized) return;

    if (s_dec_mutex) {
        SDL_LockMutex(s_dec_mutex);
        s_dec_quit = true;
        CmSignalCond(s_dec_cond);
        SDL_UnlockMutex(s_dec_mutex);
    }
    if (s_dec_thread) {
        SDL_WaitThread(s_dec_thread, NULL);
        s_dec_thread = NULL;
    }
    if (s_dec_cond) {
        CmDestroyCond(s_dec_cond);
        s_dec_cond = NULL;
    }
    if (s_dec_mutex) {
        SDL_DestroyMutex(s_dec_mutex);
        s_dec_mutex = NULL;
    }
    CmAtomicStoreI32(&s_stream_active, 0);
    s_initialized = false;
}

int SoeCustomMusicGetPackCount(void) { return s_pack_count; }
int SoeCustomMusicGetActivePackIndex(void) { return s_active_pack_idx; }

const char *SoeCustomMusicGetPackDisplayName(int index)
{
    if (index < 0 || index >= s_pack_count) return "Original (SPC)";
    return s_packs[index].display_name;
}

const char *SoeCustomMusicGetActivePackDisplayName(void)
{
    return SoeCustomMusicGetPackDisplayName(s_active_pack_idx);
}

int SoeCustomMusicGetPackTrackCount(int index)
{
    if (index < 0 || index >= s_pack_count) return 0;
    return s_packs[index].track_count;
}

void SoeCustomMusicSetPackIndex(int index)
{
    if (s_pack_count <= 0) return;
    if (index < 0) index = 0;
    if (index >= s_pack_count) index = s_pack_count - 1;
    if (index != s_active_pack_idx) {
        s_active_pack_idx = index;
        snprintf(s_saved_pack_name, sizeof(s_saved_pack_name), "%s", s_packs[index].id_name);
        s_pack_revision++;
        CmAtomicStoreI32(&s_decoder_failed_song, -1);
        CmSaveConfig();
    }
}

void SoeCustomMusicCyclePack(int direction)
{
    if (s_pack_count <= 1) return;
    int next = (s_active_pack_idx + (direction >= 0 ? 1 : s_pack_count - 1)) % s_pack_count;
    SoeCustomMusicSetPackIndex(next);
}

int SoeCustomMusicGetVolumePercent(void) { return s_custom_vol_pct; }

void SoeCustomMusicSetVolumePercent(int pct)
{
    if (pct < 0) pct = 0;
    if (pct > 150) pct = 150;
    if (pct != s_custom_vol_pct) {
        s_custom_vol_pct = pct;
        CmSaveConfig();
    }
}

void SoeCustomMusicResetSettings(void)
{
    s_custom_vol_pct = 70;
    if (s_pack_count > 0) {
        s_active_pack_idx = 0; /* Default (soundtracks/) */
        snprintf(s_saved_pack_name, sizeof(s_saved_pack_name), "%s", s_packs[0].id_name);
    }
    s_pack_revision++;
    CmSaveConfig();
}

void SoeCustomMusicNotifyJukeboxPlay(uint8_t song_id)
{
    (void)song_id;
    s_jukebox_restart_seq++;
}

void SoeCustomMusicSetExportBypass(bool bypass)
{
    s_export_bypass = bypass;
    if (bypass && s_playing_song_id >= 0) {
        CmSendDecoderStop();
        s_playing_song_id = -1;
    }
}

SoeCustomAudioFmt SoeCustomMusicGetTrackFormat(uint8_t song_id)
{
    if (song_id >= SOE_CM_MAX_SONGS) return SOE_AUDIO_FMT_NONE;
    if (s_active_pack_idx < 0 || s_active_pack_idx >= s_pack_count) return SOE_AUDIO_FMT_NONE;
    if (s_active_pack_idx == 1) return SOE_AUDIO_FMT_NONE; /* Original (SPC) */
    const SoePackTrackSlot *slot = &s_packs[s_active_pack_idx].slots[song_id];
    if (slot->failed) return SOE_AUDIO_FMT_NONE;
    return slot->fmt;
}

const char *SoeCustomMusicFormatTag(SoeCustomAudioFmt fmt)
{
    switch (fmt) {
    case SOE_AUDIO_FMT_FLAC: return "FLAC";
    case SOE_AUDIO_FMT_OGG:  return "OGG";
    case SOE_AUDIO_FMT_WAV:  return "WAV";
    case SOE_AUDIO_FMT_PCM:  return "PCM";
    case SOE_AUDIO_FMT_MP3:  return "MP3";
    default:                 return "SPC";
    }
}

bool SoeCustomMusicIsCurrentlyPlayingCustom(uint8_t *out_song_id, SoeCustomAudioFmt *out_fmt)
{
    if (s_playing_song_id < 0 || !s_spc_bgm_muted) return false;
    SoeCustomAudioFmt fmt = SoeCustomMusicGetTrackFormat((uint8_t)s_playing_song_id);
    if (fmt == SOE_AUDIO_FMT_NONE) return false;
    if (out_song_id) *out_song_id = (uint8_t)s_playing_song_id;
    if (out_fmt) *out_fmt = fmt;
    return true;
}

/* ── SPC700 BGM Voice Isolation & Per-Frame Engine Sync ─────────────────────── */

/* Secret of Evermore resident SPC700 voice volume code at ARAM $09DD..$09E8:
 *   09DD: E8 80       mov a, #$80
 *   09DF: DE 6C 04    cbne $6C+X, $09E6   ; SFX voice ($80) vs BGM voice
 *   09E2: E4 5C       mov a, $5C          ; SFX master volume
 *   09E4: 2F 02       bra $09E8
 *   09E6: E4 5B       mov a, $5B          ; BGM master volume  <-- patched to E8 00!
 *   09E8: CF          mul ya
 */
static bool CmIsSoeSpcDriverLoaded(const Apu *apu)
{
    static const uint8_t kSig[9] = {
        0xE8u, 0x80u, 0xDEu, 0x6Cu, 0x04u, 0xE4u, 0x5Cu, 0x2Fu, 0x02u
    };
    if (!apu) return false;
    return memcmp(&apu->ram[0x09DD], kSig, sizeof(kSig)) == 0 && apu->ram[0x09E8] == 0xCFu;
}

static void CmSetSpcBgmMutedLocked(Apu *apu, bool mute)
{
    if (!apu || !CmIsSoeSpcDriverLoaded(apu)) return;
    if (mute) {
        bool was_unmuted = (apu->ram[0x09E6] != 0xE8u || apu->ram[0x09E7] != 0x00u);
        apu->ram[0x09E6] = 0xE8u; /* mov a, #$00 */
        apu->ram[0x09E7] = 0x00u;
        if (was_unmuted && apu->dsp) {
            /* Immediately zero currently ringing BGM voices (leaving SFX voices $6C+v == $80 intact) */
            for (int v = 0; v < 8; v++) {
                if (apu->ram[0x6C + v] != 0x80u) {
                    dsp_write(apu->dsp, (uint8_t)(v * 16 + 0), 0);
                    dsp_write(apu->dsp, (uint8_t)(v * 16 + 1), 0);
                }
            }
        }
    } else {
        if (apu->ram[0x09E6] == 0xE8u && apu->ram[0x09E7] == 0x00u) {
            apu->ram[0x09E6] = 0xE4u; /* mov a, $5B */
            apu->ram[0x09E7] = 0x5Bu;
        }
    }
}

void SoeCustomMusicSyncFrame(void)
{
    if (!s_initialized) return;
    if (!g_snes || !g_snes->apu || !g_snes->apu->dsp) return;
    CmEnsureDecoderThread();

    /* Check if background decoder reported an open/decode failure for a track */
    int32_t failed_sid = CmAtomicLoadI32(&s_decoder_failed_song);
    if (failed_sid >= 0 && failed_sid < SOE_CM_MAX_SONGS &&
        CmAtomicLoadU32(&s_decoder_failed_rev) == s_pack_revision) {
        if (s_active_pack_idx >= 0 && s_active_pack_idx < s_pack_count) {
            s_packs[s_active_pack_idx].slots[failed_sid].failed = true;
        }
        CmAtomicStoreI32(&s_decoder_failed_song, -1);
    }

    bool driver_ready = (g_ram[0x0E4B] != 0);
    uint8_t song_id = (uint8_t)((uint16_t)g_ram[0x0E4D] | ((uint16_t)g_ram[0x0E4E] << 8));

    RtlApuLock();
    Apu *apu = g_snes->apu;
    bool spc_sig_ok = driver_ready && CmIsSoeSpcDriverLoaded(apu);
    bool spc_bgm_active = spc_sig_ok && ((apu->ram[0x07] & 0x10u) == 0) &&
                          (apu->ram[0x85] != 0 || apu->ram[0x5B] != 0);
    uint8_t spc_bgm_vol = spc_sig_ok ? apu->ram[0x5B] : 0u;

    SoePackTrackSlot *slot = NULL;
    bool want_custom = false;
    if (!s_export_bypass && spc_bgm_active && song_id < SOE_CM_MAX_SONGS &&
        s_active_pack_idx >= 0 && s_active_pack_idx < s_pack_count &&
        s_active_pack_idx != 1) {
        slot = &s_packs[s_active_pack_idx].slots[song_id];
        if (slot->fmt != SOE_AUDIO_FMT_NONE && !slot->failed) {
            want_custom = true;
        }
    }

    if (spc_sig_ok) {
        CmSetSpcBgmMutedLocked(apu, want_custom);
    }
    RtlApuUnlock();

    {
        static int s_dbg_env = -1;
        static int s_dbg_cnt = 0;
        if (s_dbg_env < 0) s_dbg_env = (getenv("SOE_CM_DEBUG") != NULL) ? 1 : 0;
        if (s_dbg_env && (s_dbg_cnt++ % 30 == 0)) {
            fprintf(stderr,
                    "[CustomMusic DBG] drv=%d sig=%d act=%d sid=0x%02X vol=%u pack=%d fmt=%d want=%d\n",
                    driver_ready ? 1 : 0, spc_sig_ok ? 1 : 0, spc_bgm_active ? 1 : 0,
                    (unsigned)song_id, (unsigned)spc_bgm_vol, s_active_pack_idx,
                    slot ? (int)slot->fmt : -1, want_custom ? 1 : 0);
        }
    }

    s_spc_bgm_muted = want_custom;

    if (want_custom) {
        bool restart_edge = (!s_prev_spc_bgm_active) ||
                            (s_playing_song_id != (int)song_id) ||
                            (s_playing_pack_rev != s_pack_revision) ||
                            (s_applied_jukebox_seq != s_jukebox_restart_seq);
        if (restart_edge) {
            s_playing_song_id = (int)song_id;
            s_playing_pack_rev = s_pack_revision;
            s_applied_jukebox_seq = s_jukebox_restart_seq;
            CmSendDecoderPlay(song_id, s_pack_revision, slot);
        }

        /* Drive custom gain from real-time SNES BGM volume ($5B) * Custom Music Volume slider */
        float game_gain = (float)spc_bgm_vol / 255.0f;
        float user_gain = (float)s_custom_vol_pct / 100.0f;
        float total_gain = game_gain * user_gain;
        if (total_gain < 0.0f) total_gain = 0.0f;
        if (total_gain > 2.5f) total_gain = 2.5f;
        CmAtomicStoreI32(&s_target_gain_q16, (int32_t)(total_gain * 65536.0f + 0.5f));
    } else {
        CmAtomicStoreI32(&s_target_gain_q16, 0);
        if (s_playing_song_id >= 0) {
            CmSendDecoderStop();
            s_playing_song_id = -1;
        }
    }

    s_prev_spc_bgm_active = spc_bgm_active;
}

/* ── Lock-Free Real-Time Audio Mixer Callback ───────────────────────────────── */

bool SoeCustomMusicMix(int16_t *pcm, int frames, int channels, int sample_rate)
{
    if (!pcm || frames <= 0 || channels <= 0 || sample_rate <= 0) return false;

    if (CmAtomicLoadI32(&s_audio_rate) != sample_rate) {
        CmAtomicStoreI32(&s_audio_rate, sample_rate);
    }

    uint32_t rd = CmAtomicLoadU32(&s_ring_read);
    uint32_t gen = CmAtomicLoadU32(&s_ring_gen);
    if (gen != s_cb_seen_gen) {
        s_cb_seen_gen = gen;
        s_cb_cur_gain = 0.0f; /* Smooth ramp-in on new track to prevent clicks */
        rd = CmAtomicLoadU32(&s_ring_flush_pos);
        CmAtomicStoreU32(&s_ring_read, rd);
    }

    bool active = (CmAtomicLoadI32(&s_stream_active) != 0);
    float target_gain = active ? ((float)CmAtomicLoadI32(&s_target_gain_q16) / 65536.0f) : 0.0f;

    if (!active && s_cb_cur_gain <= 0.0001f) {
        s_cb_cur_gain = 0.0f;
        return false;
    }

    uint32_t wr = CmAtomicLoadU32(&s_ring_write);
    uint32_t avail = wr - rd;
    if (avail == 0) {
        if (!active) s_cb_cur_gain = 0.0f;
        return false;
    }

    /* ~5 ms exponential de-zipper slew to eliminate volume/fade clicks */
    float slew = 1.0f / ((float)sample_rate * 0.005f);
    if (slew > 1.0f) slew = 1.0f;

    uint32_t take = ((uint32_t)frames < avail) ? (uint32_t)frames : avail;
    float cur_gain = s_cb_cur_gain;

    for (uint32_t f = 0; f < take; f++) {
        cur_gain += (target_gain - cur_gain) * slew;
        uint32_t ri = ((rd + f) & SOE_CM_RING_MASK) * 2u;
        int32_t cl = (int32_t)((float)s_ring[ri]      * cur_gain);
        int32_t cr = (int32_t)((float)s_ring[ri + 1u] * cur_gain);

        int32_t ml = (int32_t)pcm[f * (uint32_t)channels] + cl;
        int32_t mr = (channels >= 2) ? ((int32_t)pcm[f * (uint32_t)channels + 1u] + cr) : ml;

        /* Transparent 0 dBFS soft-clip limiter */
        if (ml > 28000) { int32_t d = ml - 28000; ml = 28000 + (int32_t)((4767LL * d) / (d + 4767LL)); }
        else if (ml < -28000) { int32_t d = (-ml) - 28000; ml = -(28000 + (int32_t)((4767LL * d) / (d + 4767LL))); }
        if (mr > 28000) { int32_t d = mr - 28000; mr = 28000 + (int32_t)((4767LL * d) / (d + 4767LL)); }
        else if (mr < -28000) { int32_t d = (-mr) - 28000; mr = -(28000 + (int32_t)((4767LL * d) / (d + 4767LL))); }

        if (ml > 32767) ml = 32767;
        else if (ml < -32768) ml = -32768;
        if (mr > 32767) mr = 32767;
        else if (mr < -32768) mr = -32768;

        pcm[f * (uint32_t)channels] = (int16_t)ml;
        if (channels >= 2) {
            pcm[f * (uint32_t)channels + 1u] = (int16_t)mr;
        }
    }

    s_cb_cur_gain = cur_gain;
    CmAtomicStoreU32(&s_ring_read, rd + take);
    return true;
}
