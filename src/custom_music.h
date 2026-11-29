#ifndef SOE_CUSTOM_MUSIC_H
#define SOE_CUSTOM_MUSIC_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    SOE_AUDIO_FMT_NONE = 0,
    SOE_AUDIO_FMT_MP3  = 1,
    SOE_AUDIO_FMT_PCM  = 2, /* SNES MSU-1 raw PCM ("MSU1" + u32 loop + 44100 Hz S16 stereo) */
    SOE_AUDIO_FMT_WAV  = 3,
    SOE_AUDIO_FMT_OGG  = 4,
    SOE_AUDIO_FMT_FLAC = 5
} SoeCustomAudioFmt;

typedef struct {
    uint8_t song_id;
    const char *title;
    const char *area;
    const char *alias;      /* Optional secondary canonical title (e.g. "Menu", "Quiet Plaza") */
    bool default_loop;
} SoeTrackInfo;

/* Canonical ROM song ID <-> title lookup (verified against Secret of Evermore USA ROM) */
const SoeTrackInfo *SoeGetTrackInfo(uint8_t song_id);
const char *SoeGetTrackTitle(uint8_t song_id);
int SoeGetTrackCount(void);
const SoeTrackInfo *SoeGetTrackByIndex(int index);
void SoeSanitizeFilename(const char *src, char *dst, size_t dst_sz);

/* Lifecycle */
void SoeCustomMusicInit(void);
void SoeCustomMusicShutdown(void);

/* Ensure soundtracks/, TRACKLIST.txt, and README.txt exist and rescan all packs.
 * Returns total number of custom track overrides found in the active pack. */
int SoeCustomMusicRescan(void);

/* Pack selection (index 0 = "Default (soundtracks/)", 1 = "Original (SPC)", 2+ = subfolders) */
int SoeCustomMusicGetPackCount(void);
int SoeCustomMusicGetActivePackIndex(void);
const char *SoeCustomMusicGetPackDisplayName(int index);
const char *SoeCustomMusicGetActivePackDisplayName(void);
int SoeCustomMusicGetPackTrackCount(int index);
void SoeCustomMusicSetPackIndex(int index);
void SoeCustomMusicCyclePack(int direction);

/* Custom Music Volume (0..150 %, default 70% to balance modern mastering vs raw SPC700) */
int SoeCustomMusicGetVolumePercent(void);
void SoeCustomMusicSetVolumePercent(int pct);
void SoeCustomMusicResetSettings(void);

/* Per-frame engine sync (called from GameRunOneFrame and SoeMenuPausedTick).
 * Observes live SPC700 BGM state & volume ($0E4D, ARAM $07, ARAM $5B), silences
 * ONLY SPC700 BGM voices when a custom override is active (preserving all SFX),
 * and drives the background streaming decoder. */
void SoeCustomMusicSyncFrame(void);

/* Force a restart of the current track (used when the in-game Jukebox explicitly plays a song). */
void SoeCustomMusicNotifyJukeboxPlay(uint8_t song_id);

/* Temporarily bypass custom music while exporting original SPC/MP3/SFX from the ROM. */
void SoeCustomMusicSetExportBypass(bool bypass);

/* Query status of a specific track ID in the currently active pack (for Jukebox & HUD).
 * Returns format (SOE_AUDIO_FMT_NONE if native SPC700 will play). */
SoeCustomAudioFmt SoeCustomMusicGetTrackFormat(uint8_t song_id);
const char *SoeCustomMusicFormatTag(SoeCustomAudioFmt fmt);
bool SoeCustomMusicIsCurrentlyPlayingCustom(uint8_t *out_song_id, SoeCustomAudioFmt *out_fmt);

/* Lock-free real-time audio mixer hook (called from SoeMixUiAudio on the audio thread).
 * Returns true if any custom audio samples were mixed into pcm. */
bool SoeCustomMusicMix(int16_t *pcm, int frames, int channels, int sample_rate);

#ifdef __cplusplus
}
#endif

#endif /* SOE_CUSTOM_MUSIC_H */
