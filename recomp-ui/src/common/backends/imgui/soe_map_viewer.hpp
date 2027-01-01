// soe_map_viewer.hpp — Interactive Map Viewer window for the Evertopia launcher.
//
// Displays extracted map PNGs from Extract/MAPS/ alongside non-destructive
// translucent overlays parsed directly from the Secret of Evermore ROM:
//   - Exit tiles / room transitions (Step-On & Door Opcode 0x22)
//   - Dog sniffing targets (B-Triggers calling A3 39)
//   - Gourds & treasure chests (B-Triggers calling A3 3A)
//   - NPCs, monsters & bosses (spawned at their real-hardware spawn frame & 1:1 scale)
//   - Optional 16x16 tile grid
//
// Overlays are drawn purely on screen via ImGui's ImDrawList and NEVER modify
// the extracted PNG files on disk.
#pragma once

#include "imgui.h"
#include "launcher_gl.h"
#include "launcher_model.h"
#include "launcher_platform.h"
#include "launcher_sdlcompat.h"
#include "launcher_theme.h"
#if defined(LNG_SDL3)
  #include "imgui_impl_sdl3.h"
#else
  #include "imgui_impl_sdl2.h"
#endif
#include "imgui_impl_opengl3.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#if defined(_WIN32)
#include <windows.h>
#else
#include <dirent.h>
#endif

namespace soe_map_viewer {

struct ExitDest {
    int target_map = -1;
    int spawn_tx = 0;
    int spawn_ty = 0;
};

struct MapExit {
    int x1 = 0, y1 = 0, x2 = 0, y2 = 0; // 16x16 tile rect [x1,x2) x [y1,y2)
    bool is_b_trigger = false;
    std::vector<ExitDest> dests;
};

struct MapSniffSpot {
    int x1 = 0, y1 = 0, x2 = 0, y2 = 0;
    uint16_t item_id = 0;
    std::string item_name;
};

struct MapGourd {
    int x1 = 0, y1 = 0, x2 = 0, y2 = 0;
    uint16_t item_id = 0;
    int money_amount = 0;
    std::string contents;
};

struct MapSpriteSpawn {
    uint16_t entity_id = 0;
    int x_px = 0;
    int y_px = 0;
    std::string name;
};

struct EntitySpriteGraphic {
    bool decoded = false;
    bool valid = false;
    int w = 0;
    int h = 0;
    int off_x = 0;
    int off_y = 0;
    std::vector<uint8_t> rgba;
    unsigned int gl_tex = 0;
};

struct MapMeta {
    bool valid = false;
    int map_id = -1;
    int width_tiles = 0;
    int height_tiles = 0;
    std::vector<MapExit> exits;
    std::vector<MapSniffSpot> sniffs;
    std::vector<MapGourd> gourds;
    std::vector<MapSpriteSpawn> sprites;
};

struct MapFileEntry {
    int map_id = -1; // 0..126 for normal maps, -1 for Mode 7 overworld.png
    std::string filename;
    std::string full_path;
};

struct ViewerState {
    bool open = false;
    bool open_req = false;
    bool close_requested = false;
    bool prompt_extract_open = false;
    bool open_after_extract = false;

    // Dedicated native OS window + OpenGL + ImGui context (separate from launcher)
    SDL_Window* win = nullptr;
    SDL_GLContext gl = nullptr;
    SDL_WindowID win_id = 0;
    ImGuiContext* ctx = nullptr;

    std::vector<MapFileEntry> entries;
    bool entries_scanned = false;
    int cur_idx = 0;

    // Currently loaded map texture (only one in VRAM at a time)
    LauncherTexture tex{};
    int loaded_idx = -1;

    // Parsed ROM metadata (indexed 0..126) & decoded spawn sprites (indexed by entity_id 0..255)
    MapMeta meta[127];
    EntitySpriteGraphic entity_sprites[256];
    std::string parsed_rom_path;
    bool rom_parsed = false;

    // Custom map names from Configs/map_names.txt
    char custom_names[256][64]{};
    bool custom_names_loaded = false;

    // Overlay checkboxes (display-only, never written to PNG)
    bool show_exits = true;
    bool show_sniffs = true;
    bool show_gourds = true;
    bool show_sprites = true;
    bool show_grid = false;

    // Zoom & pan state
    bool fit_mode = true;
    float zoom = 1.0f;
    ImVec2 pan = ImVec2(0.0f, 0.0f);
    bool dragging = false;
    bool dragged_since_press = false;
    ImVec2 drag_start_mouse = ImVec2(0.0f, 0.0f);
    ImVec2 drag_start_pan = ImVec2(0.0f, 0.0f);
};

inline ViewerState& state() {
    static ViewerState s;
    return s;
}

inline void load_custom_map_names(ViewerState& st) {
    if (st.custom_names_loaded) return;
    st.custom_names_loaded = true;
    std::memset(st.custom_names, 0, sizeof(st.custom_names));
    FILE* f = std::fopen("Configs/map_names.txt", "r");
    if (!f) return;
    char line[128];
    while (std::fgets(line, sizeof(line), f)) {
        char* eq = std::strchr(line, '=');
        if (!eq) continue;
        *eq = '\0';
        int id = std::atoi(line);
        if (id < 0 || id >= 256) continue;
        char* val = eq + 1;
        size_t len = std::strlen(val);
        while (len > 0 && (val[len - 1] == '\n' || val[len - 1] == '\r')) {
            val[--len] = '\0';
        }
        std::snprintf(st.custom_names[id], sizeof(st.custom_names[id]), "%s", val);
    }
    std::fclose(f);
}

inline const char* get_map_name(int map_id) {
    if (map_id < 0) return "Overworld (Windwalker Mode 7)";
    ViewerState& st = state();
    load_custom_map_names(st);
    if (map_id < 256 && st.custom_names[map_id][0] != '\0') {
        return st.custom_names[map_id];
    }
    switch (map_id) {
    case 0x00: return "Omnitopia - Guardbot Gauntlet";
    case 0x01: return "Crustacia - Outside Blimp's Hut";
    case 0x02: return "Podunk - The Mansion (1965)";
    case 0x03: return "Podunk - The Mansion (1995)";
    case 0x04: return "Prehistoria - Jungle East of Fire Eyes' Village";
    case 0x05: return "Antiqua - Crossroads (Horace's Camp / Collossia / Pyramid)";
    case 0x06: return "Antiqua - Great Pyramid (Exterior)";
    case 0x07: return "Antiqua - River (Dog Jump Bridge)";
    case 0x08: return "Antiqua - Sacred Dog Statue (A)";
    case 0x09: return "Podunk - The Mansion (1995 Intro)";
    case 0x0A: return "Antiqua - Nobilia Market";
    case 0x0B: return "Antiqua - Nobilia Fountain";
    case 0x0C: return "Antiqua - Nobilia Inn";
    case 0x0D: return "Antiqua - Sacred Dog Statue (B)";
    case 0x0E: return "Gothica - Ebon Keep Dining Hall";
    case 0x0F: return "Gothica - Ebon Keep (Naris's Room)";
    case 0x10: return "Prehistoria - Inside Big Bug - 3";
    case 0x11: return "Podunk - Intro Rooftop (Cutscene)";
    case 0x12: return "Gothica - Ebon Keep Great Hall";
    case 0x13: return "Gothica - Ebon Keep Hall (Alt)";
    case 0x14: return "Gothica - Tinker's Lab";
    case 0x15: return "Evermore Room";
    case 0x16: return "Prehistoria - Graveyard / Bone Dragon";
    case 0x17: return "Evermore Room";
    case 0x18: return "Prehistoria - Inside Big Bug - 1";
    case 0x19: return "Antiqua - Great Pyramid (Lower Floor)";
    case 0x1A: return "Evermore Room";
    case 0x1B: return "Gothica - Ebon Keep Sewers";
    case 0x1C: return "Evermore Room";
    case 0x1D: return "Evermore Room";
    case 0x1E: return "Antiqua - Nobilia Colosseum Plaza";
    case 0x1F: return "Evermore Room";
    case 0x20: return "Gothica - Dark Forest (Timberdrake Boss)";
    case 0x21: return "Gothica - Waterfall Before Dark Forest";
    case 0x22: return "Cutscene / Black Screen (Birds Audio)";
    case 0x23: return "Antiqua - Hall of Collosia (Three Pressure Plates)";
    case 0x24: return "Antiqua - Hall of Collosia (Timed Bridge Switch)";
    case 0x25: return "Prehistoria - Fire Eyes' Village";
    case 0x26: return "Prehistoria - Fire Eyes' Village (Secret Area)";
    case 0x27: return "Prehistoria - Mammoth Graveyard";
    case 0x28: return "Antiqua - Hall of Collosia (Collapsing Bridge)";
    case 0x29: return "Antiqua - Hall of Collosia (Entrance)";
    case 0x2A: return "Antiqua - Hall of Collosia (Megataur Boss)";
    case 0x2B: return "Antiqua - Hall of Collosia (Exterior)";
    case 0x2C: return "Antiqua - Hall of Collosia (Minitaur Boss)";
    case 0x2D: return "Antiqua - Hall of Collosia (Mad Monk Room)";
    case 0x2E: return "Antiqua - Blimp's Cave (Crustacia)";
    case 0x2F: return "Antiqua - Horace's Camp";
    case 0x30: return "Antiqua - Crustacia Item Shop";
    case 0x31: return "Podunk, USA (Title Card)";
    case 0x32: return "Podunk - Bijou Theater (1995)";
    case 0x33: return "Prehistoria - Strongheart's Hut (Exterior)";
    case 0x34: return "Prehistoria - Strongheart's Hut (Interior)";
    case 0x35: return "Prehistoria - Jaguar Ring Shop";
    case 0x36: return "Prehistoria - Windwalker Fire Pit (Flight BG)";
    case 0x37: return "Gothica - Gomi's Tower";
    case 0x38: return "Prehistoria - Jungle South of Fire Eyes' Village";
    case 0x39: return "Gothica - Tinker's Fire Pit";
    case 0x3A: return "Antiqua - Nobilia Fire Pit";
    case 0x3B: return "Prehistoria - Volcano (Levitate Room)";
    case 0x3C: return "Prehistoria - Volcano (Two Pots Room)";
    case 0x3D: return "Prehistoria - Volcano Pipe Maze";
    case 0x3E: return "Prehistoria - Volcano (Pre-Maze Pipes)";
    case 0x3F: return "Prehistoria - Volcano (Magmar Boss)";
    case 0x40: return "Gothica - Path Before Gomi's Tower";
    case 0x41: return "Prehistoria - Jungle North of Fire Eyes' Village";
    case 0x42: return "Omnitopia - Heat Coil Room";
    case 0x43: return "Omnitopia - Access Code Computer Room";
    case 0x44: return "Omnitopia - Greenhouse";
    case 0x45: return "Omnitopia - Faces Boss Room";
    case 0x46: return "Omnitopia - Professor Ruffleberg's Lab";
    case 0x47: return "Omnitopia - Supply Room";
    case 0x48: return "Omnitopia - Exterior / Overworld";
    case 0x49: return "Omnitopia - Landing Bay (First Room)";
    case 0x4A: return "Omnitopia - Carltron's Robot (Final Boss)";
    case 0x4B: return "Antiqua - Oglin Caves";
    case 0x4C: return "Antiqua - Nobilia Palace (Outside Front Gate)";
    case 0x4D: return "Antiqua - Sacred Dog Cutscene (Pompolonius)";
    case 0x4E: return "Gothica - Ivor Tower Market";
    case 0x4F: return "Antiqua - Outside Blimp's Cave (Crustacia)";
    case 0x50: return "Prehistoria - Volcano Crater Top (A)";
    case 0x51: return "Prehistoria - Fire Eyes' Village (Alchemist)";
    case 0x52: return "Prehistoria - Volcano Crater Top (B)";
    case 0x53: return "Antiqua - Blimp's Boat River Ride";
    case 0x54: return "Omnitopia - Inn / Rest Quarters";
    case 0x55: return "Antiqua - Great Pyramid (Ground Floor)";
    case 0x56: return "Antiqua - Great Pyramid (Middle Floor)";
    case 0x57: return "Antiqua - Tiny Boss Fight";
    case 0x58: return "Antiqua - Great Pyramid (Rimsala Boss)";
    case 0x59: return "Prehistoria - Quicksand Field";
    case 0x5A: return "Prehistoria - Acid Rain Alchemist";
    case 0x5B: return "Prehistoria - Jungle East of Fire Eyes' Village (B)";
    case 0x5C: return "Prehistoria - Raptor Attack";
    case 0x5D: return "Gothica - Ebon Keep Courtyard";
    case 0x5E: return "Gothica - Ebon Keep (Verminator Boss)";
    case 0x5F: return "Gothica - Ebon Keep Maze (Near Verminator)";
    case 0x60: return "Gothica - Treasure Room Below Verminator";
    case 0x61: return "Title Screen";
    case 0x62: return "Gothica - Perceval Plank's Exhibition (Exterior)";
    case 0x63: return "Gothica - Perceval Plank's Exhibition (Side Trailer)";
    case 0x64: return "Antiqua - Tiny's Oglin Maze (Entrance)";
    case 0x65: return "Prehistoria - Swamp Maze Before Salabog";
    case 0x66: return "Prehistoria - Room Before Swamp Maze";
    case 0x67: return "Prehistoria - Bugmuck (Outside Hard Ball Cave)";
    case 0x68: return "Antiqua - Crustacia Town Map";
    case 0x69: return "Prehistoria - Cliffside Before Volcano Crater";
    case 0x6A: return "Antiqua - Waterfall Drop to Oglin Cave";
    case 0x6B: return "Antiqua - Rainbow Waterfall (North of Pyramid)";
    case 0x6C: return "Gothica - Well South of Ivor Tower";
    case 0x6D: return "Antiqua - Aquagoth Boss";
    case 0x6E: return "Gothica - Ivor Tower (Stairway to Throne Room)";
    case 0x6F: return "Gothica - Ivor Tower Dining Hall";
    case 0x70: return "Evermore Room";
    case 0x71: return "Antiqua - Horace's Camp (No Water)";
    case 0x72: return "Gothica - Ivor Tower Dungeon";
    case 0x73: return "Evermore Room";
    case 0x74: return "Evermore Room";
    case 0x75: return "Evermore Room";
    case 0x76: return "Evermore Room";
    case 0x77: return "Evermore Room";
    case 0x78: return "Evermore Room";
    case 0x79: return "Evermore Room";
    case 0x7A: return "Evermore Room";
    case 0x7B: return "Evermore Room";
    case 0x7C: return "Evermore Room";
    case 0x7D: return "Antiqua - Colosseum";
    case 0x7E: return "Omnitopia - Interior Corridor / Guardbot Room";
    default:   return "Evermore Room";
    }
}

inline const char* get_map_region(int map_id) {
    if (map_id < 0) return "Overworld";
    const char* name = get_map_name(map_id);
    if (std::strncmp(name, "Prehistoria", 11) == 0) return "Prehistoria";
    if (std::strncmp(name, "Antiqua", 7) == 0 || std::strncmp(name, "Crustacia", 9) == 0) return "Antiqua";
    if (std::strncmp(name, "Gothica", 7) == 0) return "Gothica";
    if (std::strncmp(name, "Omnitopia", 9) == 0) return "Omnitopia";
    if (std::strncmp(name, "Podunk", 6) == 0) return "Podunk";
    return "Evermore";
}

inline const char* get_currency_name(int map_id) {
    const char* reg = get_map_region(map_id);
    if (std::strcmp(reg, "Prehistoria") == 0) return "Talons";
    if (std::strcmp(reg, "Antiqua") == 0) return "Jewels";
    if (std::strcmp(reg, "Gothica") == 0) return "Gold Coins";
    if (std::strcmp(reg, "Omnitopia") == 0) return "Credits";
    return "Currency";
}

inline std::string get_item_name(uint16_t item_id) {
    // Verified directly from ROM tables at 0x045FF3 & 0x0E837C..0x0E8454
    static const char* kIngredients[22] = {
        "Wax",          // 0x0200
        "Water",        // 0x0201
        "Vinegar",      // 0x0202
        "Root",         // 0x0203
        "Oil",          // 0x0204
        "Mushroom",     // 0x0205
        "Mud Pepper",   // 0x0206
        "Meteorite",    // 0x0207
        "Limestone",    // 0x0208
        "Iron",         // 0x0209
        "Gunpowder",    // 0x020A
        "Grease",       // 0x020B
        "Feather",      // 0x020C
        "Ethanol",      // 0x020D
        "Dry Ice",      // 0x020E
        "Crystal",      // 0x020F
        "Clay",         // 0x0210
        "Brimstone",    // 0x0211
        "Bone",         // 0x0212
        "Atlas Amulet", // 0x0213
        "Ash",          // 0x0214
        "Acorn"         // 0x0215
    };
    static const char* kConsumables[8] = {
        "Petals",       // 0x0800
        "Nectar",       // 0x0801
        "Honey",        // 0x0802
        "Dog Biscuit",  // 0x0803
        "Wings",        // 0x0804
        "Essence",      // 0x0805
        "Pixie Dust",   // 0x0806
        "Call Bead"     // 0x0807
    };
    if (item_id >= 0x0200u && item_id <= 0x0215u) {
        return kIngredients[item_id - 0x0200u];
    }
    if (item_id >= 0x0800u && item_id <= 0x0807u) {
        return kConsumables[item_id - 0x0800u];
    }
    if (item_id == 0x040Eu) return "Chocobo Egg";
    if (item_id == 0x041Au) return "Special Charm";
    char buf[32];
    std::snprintf(buf, sizeof(buf), "Item 0x%04X", (unsigned)item_id);
    return buf;
}

// ── ROM Sprite Decoding (4bpp 8x8/16x16 tiles, Animation VM, Metasprites) ────

inline uint32_t snes_to_rom_off(uint32_t addr24, size_t rom_size) {
    uint8_t bank = (uint8_t)((addr24 >> 16) & 0xFFu);
    uint16_t off = (uint16_t)(addr24 & 0xFFFFu);
    uint32_t res = 0xFFFFFFFFu;
    if (bank >= 0xC0u) {
        res = ((uint32_t)(bank - 0xC0u) << 16) | off;
    } else if (bank >= 0x80u && off >= 0x8000u) {
        res = ((uint32_t)(bank - 0x80u) << 16) | off;
    } else if (bank < 0x40u && off >= 0x8000u) {
        res = ((uint32_t)bank << 16) | off;
    } else if (bank >= 0x40u && bank < 0x7Eu) {
        res = ((uint32_t)(bank - 0x40u) << 16) | off;
    }
    return (res < rom_size) ? res : 0xFFFFFFFFu;
}

inline bool unpack_zero_word_rle_half(const uint8_t* rom, size_t rom_size,
                                      uint32_t& pos, uint8_t* dst16) {
    if (pos >= rom_size) return false;
    uint8_t mask = rom[pos++];
    for (int w = 0; w < 8; ++w) {
        if (mask & (1u << w)) {
            dst16[w * 2] = 0;
            dst16[w * 2 + 1] = 0;
        } else {
            if (pos + 2u > rom_size) return false;
            dst16[w * 2] = rom[pos];
            dst16[w * 2 + 1] = rom[pos + 1];
            pos += 2u;
        }
    }
    return true;
}

inline bool unpack_sprite_tile(const uint8_t* rom, size_t rom_size,
                               bool is_16x16, uint16_t entry_idx, uint8_t* dst) {
    const uint32_t table_off = is_16x16 ? 0x2C0000u : 0x180000u;
    const uint8_t bank_comp  = is_16x16 ? 0x59u : 0x51u;
    const uint8_t bank_raw   = is_16x16 ? 0xD9u : 0xD1u;
    const uint32_t tile_bytes = is_16x16 ? 128u : 32u;
    const uint32_t p = table_off + (uint32_t)entry_idx * 3u;
    if (p + 3u > rom_size) return false;

    const uint16_t addr16 = (uint16_t)(rom[p] | (rom[p + 1] << 8));
    const uint16_t w1     = (uint16_t)(rom[p + 1] | (rom[p + 2] << 8));
    const bool is_comp    = (w1 & 0x8000u) != 0;
    const uint8_t bank    = (uint8_t)(((w1 + ((uint16_t)(is_comp ? bank_comp : bank_raw) << 8)) >> 8) & 0xFFu);
    const uint32_t off    = snes_to_rom_off(((uint32_t)bank << 16) | addr16, rom_size);
    if (off == 0xFFFFFFFFu) return false;

    if (!is_comp) {
        if (off + tile_bytes > rom_size) return false;
        std::memcpy(dst, rom + off, tile_bytes);
        return true;
    }

    uint32_t pos = off;
    const uint32_t halves = tile_bytes / 16u;
    for (uint32_t h = 0; h < halves; ++h) {
        if (!unpack_zero_word_rle_half(rom, rom_size, pos, dst + h * 16u)) return false;
    }
    return true;
}

inline void decode_4bpp_8x8(const uint8_t* data32, uint8_t out_px[8][8]) {
    for (int y = 0; y < 8; ++y) {
        const uint8_t b0 = data32[y * 2];
        const uint8_t b1 = data32[y * 2 + 1];
        const uint8_t b2 = data32[16 + y * 2];
        const uint8_t b3 = data32[16 + y * 2 + 1];
        for (int x = 0; x < 8; ++x) {
            const int bit = 7 - x;
            out_px[y][x] = (uint8_t)(
                ((b0 >> bit) & 1u) |
                (((b1 >> bit) & 1u) << 1) |
                (((b2 >> bit) & 1u) << 2) |
                (((b3 >> bit) & 1u) << 3));
        }
    }
}

inline void decode_sprite_palette(const uint8_t* rom, size_t rom_size,
                                  uint16_t pal_ptr, uint8_t pal_rgba[16][4]) {
    pal_rgba[0][0] = pal_rgba[0][1] = pal_rgba[0][2] = pal_rgba[0][3] = 0;
    const uint32_t off = 0x100000u + (uint32_t)pal_ptr + 2u;
    if (pal_ptr == 0 || off + 30u > rom_size) {
        for (int i = 1; i < 16; ++i) {
            uint8_t v = (uint8_t)(i * 17);
            pal_rgba[i][0] = v; pal_rgba[i][1] = v; pal_rgba[i][2] = v; pal_rgba[i][3] = 255;
        }
        return;
    }
    for (int i = 0; i < 15; ++i) {
        uint16_t c = (uint16_t)(rom[off + (uint32_t)i * 2u] | (rom[off + (uint32_t)i * 2u + 1u] << 8));
        pal_rgba[i + 1][0] = (uint8_t)(((c & 0x1Fu) * 255u) / 31u);
        pal_rgba[i + 1][1] = (uint8_t)((((c >> 5) & 0x1Fu) * 255u) / 31u);
        pal_rgba[i + 1][2] = (uint8_t)((((c >> 10) & 0x1Fu) * 255u) / 31u);
        pal_rgba[i + 1][3] = 255;
    }
}

// Step the Secret of Evermore Animation VM ($90:80E2) for an entity's spawn animation
// (real-hardware initial facing direction dir = 8, South) to retrieve its spawn frame metasprites.
inline void step_spawn_animation(const uint8_t* rom, size_t rom_size,
                                 uint16_t anim_id, uint32_t& out_primary, uint32_t& out_secondary) {
    out_primary = 0xFFFFFFFFu;
    out_secondary = 0xFFFFFFFFu;

    const uint32_t dir_val = 8u; // Real hardware $8F:B0CA initializes entity+$22 = 0x0008 (South)
    uint32_t aoff = 0x040000u + (uint32_t)anim_id;
    if (aoff + 4u > rom_size) return;

    const uint8_t b3 = rom[aoff + 3];
    if (b3 & 0x80u) {
        if (0x10816Bu + dir_val + 2u <= rom_size) {
            uint16_t doff = (uint16_t)(rom[0x10816Bu + dir_val] | (rom[0x10816Bu + dir_val + 1u] << 8));
            anim_id = (uint16_t)(anim_id + doff);
        }
    } else if (b3 & 0x40u) {
        if (0x10815Bu + dir_val + 2u <= rom_size) {
            uint16_t doff = (uint16_t)(rom[0x10815Bu + dir_val] | (rom[0x10815Bu + dir_val + 1u] << 8));
            anim_id = (uint16_t)(anim_id + doff);
        }
    }

    aoff = 0x040000u + (uint32_t)anim_id;
    if (aoff + 3u > rom_size) return;
    const uint16_t lo = (uint16_t)(rom[aoff] | (rom[aoff + 1] << 8));
    const uint8_t bank = rom[aoff + 2];
    uint32_t pc = snes_to_rom_off(((uint32_t)bank << 16) | lo, rom_size);
    if (pc == 0xFFFFFFFFu) return;

    auto arg_len = [](uint8_t op) -> int {
        if (op >= 0x01u && op <= 0x1Eu) return 0;
        if (op >= 0x22u && op <= 0x2Bu) return 2;
        switch (op) {
        case 0x00: case 0x21: case 0x2D: case 0x30:
        case 0x41: case 0x43: case 0x44: case 0x46: case 0x48:
        case 0x4E: case 0x4F: case 0x51: case 0x52: case 0x53:
        case 0x54: case 0x55: case 0x58: case 0x5B: case 0x5C: case 0x5D:
            return 0;
        case 0x1F: case 0x20: case 0x2E: case 0x2F: case 0x37: case 0x38:
        case 0x3F: case 0x40: case 0x42: case 0x59: case 0x5A:
            return 1;
        case 0x31: case 0x35: case 0x3B: case 0x45: case 0x47: case 0x49:
        case 0x4A: case 0x4B: case 0x4D: case 0x56: case 0x57:
            return 2;
        case 0x2C: case 0x32: case 0x33: case 0x36: case 0x39: case 0x3A:
        case 0x4C: case 0x5E: case 0x5F: case 0x61:
            return 3;
        case 0x3D: case 0x3E: case 0x50:
            return 4;
        case 0x34:
            return 5;
        case 0x3C:
            return 6;
        default:
            return -1;
        }
    };

    for (int step = 0; step < 64 && pc < rom_size; ++step) {
        const uint8_t raw_op = rom[pc++];
        const bool yield = (raw_op & 0x80u) != 0;
        const uint8_t op = raw_op & 0x7Fu;

        if (op >= 0x22u && op <= 0x2Bu) {
            if (pc + 2u > rom_size) break;
            uint16_t addr = (uint16_t)(rom[pc] | (rom[pc + 1] << 8));
            pc += 2u;
            uint8_t ms_bank = (uint8_t)((op + 0xA8u) & 0xFFu);
            out_primary = snes_to_rom_off(((uint32_t)ms_bank << 16) | addr, rom_size);
        } else if (op == 0x2Cu) {
            if (pc + 3u > rom_size) break;
            uint16_t addr = (uint16_t)(rom[pc] | (rom[pc + 1] << 8));
            uint8_t ms_bank = rom[pc + 2];
            pc += 3u;
            out_secondary = snes_to_rom_off(((uint32_t)ms_bank << 16) | addr, rom_size);
        } else if (op == 0x3Bu) {
            if (pc + 2u > rom_size) break;
            uint16_t addr = (uint16_t)(rom[pc] | (rom[pc + 1] << 8));
            pc = snes_to_rom_off(((uint32_t)bank << 16) | addr, rom_size);
            if (pc == 0xFFFFFFFFu) break;
        } else if (op == 0x00u || op == 0x2Du) {
            break;
        } else {
            int alen = arg_len(op);
            if (alen < 0 || pc + (uint32_t)alen > rom_size) break;
            pc += (uint32_t)alen;
        }

        if ((yield || (op >= 0x01u && op <= 0x20u)) &&
            (out_primary != 0xFFFFFFFFu || out_secondary != 0xFFFFFFFFu)) {
            break;
        }
    }
}

inline void decode_entity_sprite(const uint8_t* rom, size_t rom_size,
                                 uint16_t eid, EntitySpriteGraphic& out) {
    if (out.decoded) return;
    out.decoded = true;
    out.valid = false;
    if (eid < 2u || eid >= 217u) return;

    const uint32_t ent_tbl = 0x0EB55Au;
    if (ent_tbl + (uint32_t)eid * 2u + 2u > rom_size) return;
    const uint16_t ptr = (uint16_t)(rom[ent_tbl + (uint32_t)eid * 2u] |
                                    (rom[ent_tbl + (uint32_t)eid * 2u + 1u] << 8));
    if (ptr < 0xB70Cu) return;
    const uint32_t def_off = 0x0E0000u + (uint32_t)ptr;
    if (def_off + 0x4Au > rom_size) return;

    const uint16_t pal0_ptr = (uint16_t)(rom[def_off + 0x09] | (rom[def_off + 0x0A] << 8));
    const uint16_t pal1_ptr = (uint16_t)(rom[def_off + 0x0B] | (rom[def_off + 0x0C] << 8));
    const uint16_t anim_id  = (uint16_t)(rom[def_off + 0x32] | (rom[def_off + 0x33] << 8));
    if (anim_id == 0x3E7Eu || anim_id == 0x3E82u) return;

    uint32_t primary_ms = 0xFFFFFFFFu, secondary_ms = 0xFFFFFFFFu;
    step_spawn_animation(rom, rom_size, anim_id, primary_ms, secondary_ms);
    if (primary_ms == 0xFFFFFFFFu && secondary_ms == 0xFFFFFFFFu) return;

    struct OamPiece {
        bool is16;
        int dx, dy;
        uint16_t tid;
        bool hf, vf;
        uint8_t pal_sel;
    };
    std::vector<OamPiece> pieces;
    uint32_t ms_list[2] = { secondary_ms, primary_ms };
    for (int mli = 0; mli < 2; ++mli) {
        uint32_t ms_off = ms_list[mli];
        if (ms_off == 0xFFFFFFFFu || ms_off + 2u > rom_size) continue;
        uint8_t count = rom[ms_off];
        uint8_t hdr_sz = rom[ms_off + 1];
        if (count == 0 || count > 64 || (hdr_sz != 2 && hdr_sz != 6)) continue;
        uint32_t pos = ms_off + hdr_sz;
        for (uint8_t k = 0; k < count; ++k) {
            if (pos + 5u > rom_size) break;
            uint8_t attr = rom[pos];
            int dx = (int)(int8_t)rom[pos + 1];
            int dy = (int)(int8_t)rom[pos + 2];
            uint16_t tid = (uint16_t)(rom[pos + 3] | (rom[pos + 4] << 8));
            pos += 5u;
            pieces.push_back(OamPiece{
                (attr & 1u) != 0,
                dx, dy, tid,
                (attr & 0x40u) != 0,
                (attr & 0x80u) != 0,
                (uint8_t)((attr >> 1) & 7u)
            });
        }
    }
    if (pieces.empty()) return;

    int min_x = pieces[0].dx, min_y = pieces[0].dy;
    int max_x = pieces[0].dx + (pieces[0].is16 ? 16 : 8);
    int max_y = pieces[0].dy + (pieces[0].is16 ? 16 : 8);
    for (const auto& pc : pieces) {
        int sz = pc.is16 ? 16 : 8;
        if (pc.dx < min_x) min_x = pc.dx;
        if (pc.dy < min_y) min_y = pc.dy;
        if (pc.dx + sz > max_x) max_x = pc.dx + sz;
        if (pc.dy + sz > max_y) max_y = pc.dy + sz;
    }
    const int w = max_x - min_x;
    const int h = max_y - min_y;
    if (w <= 0 || h <= 0 || w > 256 || h > 256) return;

    uint8_t pal0[16][4], pal1[16][4];
    decode_sprite_palette(rom, rom_size, pal0_ptr, pal0);
    if (pal1_ptr != 0) {
        decode_sprite_palette(rom, rom_size, pal1_ptr, pal1);
    } else {
        std::memcpy(pal1, pal0, sizeof(pal1));
    }

    out.w = w;
    out.h = h;
    out.off_x = min_x;
    out.off_y = min_y;
    out.rgba.assign((size_t)w * (size_t)h * 4u, 0);

    // Draw in reverse OAM order so earlier OAM entries (higher SNES priority) appear on top
    uint8_t tile_raw[128];
    uint8_t q_px[4][8][8];
    for (int pi = (int)pieces.size() - 1; pi >= 0; --pi) {
        const auto& pc = pieces[pi];
        if (!unpack_sprite_tile(rom, rom_size, pc.is16, pc.tid, tile_raw)) continue;
        const uint8_t (*pal)[4] = (pc.pal_sel & 1u) ? pal1 : pal0;
        if (!pc.is16) {
            decode_4bpp_8x8(tile_raw, q_px[0]);
            for (int y = 0; y < 8; ++y) {
                int sy = pc.vf ? (7 - y) : y;
                int oy = pc.dy - min_y + y;
                for (int x = 0; x < 8; ++x) {
                    int sx = pc.hf ? (7 - x) : x;
                    uint8_t c = q_px[0][sy][sx];
                    if (c == 0) continue;
                    int ox = pc.dx - min_x + x;
                    size_t idx = ((size_t)oy * (size_t)w + (size_t)ox) * 4u;
                    out.rgba[idx + 0] = pal[c][0];
                    out.rgba[idx + 1] = pal[c][1];
                    out.rgba[idx + 2] = pal[c][2];
                    out.rgba[idx + 3] = pal[c][3];
                }
            }
        } else {
            for (int q = 0; q < 4; ++q) {
                decode_4bpp_8x8(tile_raw + q * 32, q_px[q]);
            }
            for (int y = 0; y < 16; ++y) {
                int sy = pc.vf ? (15 - y) : y;
                int oy = pc.dy - min_y + y;
                for (int x = 0; x < 16; ++x) {
                    int sx = pc.hf ? (15 - x) : x;
                    int tq = (sy / 8) * 2 + (sx / 8);
                    uint8_t c = q_px[tq][sy & 7][sx & 7];
                    if (c == 0) continue;
                    int ox = pc.dx - min_x + x;
                    size_t idx = ((size_t)oy * (size_t)w + (size_t)ox) * 4u;
                    out.rgba[idx + 0] = pal[c][0];
                    out.rgba[idx + 1] = pal[c][1];
                    out.rgba[idx + 2] = pal[c][2];
                    out.rgba[idx + 3] = pal[c][3];
                }
            }
        }
    }
    out.valid = true;
}

inline void free_all_sprite_textures() {
    ViewerState& st = state();
    bool made_current = false;
    for (int i = 0; i < 256; ++i) {
        if (st.entity_sprites[i].gl_tex != 0) {
            if (!made_current && st.win && st.gl) {
                SDL_GL_MakeCurrent(st.win, st.gl);
                made_current = true;
            }
            GLuint tid = (GLuint)st.entity_sprites[i].gl_tex;
            glDeleteTextures(1, &tid);
            st.entity_sprites[i].gl_tex = 0;
        }
    }
}

inline GLuint ensure_entity_sprite_texture(EntitySpriteGraphic& g) {
    if (!g.valid || g.w <= 0 || g.h <= 0 || g.rgba.empty()) return 0;
    if (g.gl_tex != 0) return (GLuint)g.gl_tex;

    GLuint tid = 0;
    glGenTextures(1, &tid);
    if (tid == 0) return 0;
    glBindTexture(GL_TEXTURE_2D, tid);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
#ifndef GL_CLAMP_TO_EDGE
#define GL_CLAMP_TO_EDGE 0x812F
#endif
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, g.w, g.h, 0,
                 GL_RGBA, GL_UNSIGNED_BYTE, g.rgba.data());
    g.gl_tex = (unsigned int)tid;
    return tid;
}

// Parse all 127 map headers, step-on triggers, B-triggers, exits, sniff targets, gourds,
// and spawned NPC/monster/boss sprites directly from the Secret of Evermore HiROM (read-only).
inline void parse_rom_maps(const char* rom_path) {
    ViewerState& st = state();
    std::string path_str = (rom_path && rom_path[0]) ? std::string(rom_path) : std::string("evermore.smc");
    if (st.rom_parsed && st.parsed_rom_path == path_str) return;

    free_all_sprite_textures();
    for (int i = 0; i < 127; ++i) {
        st.meta[i] = MapMeta{};
        st.meta[i].map_id = i;
    }
    for (int i = 0; i < 256; ++i) {
        st.entity_sprites[i] = EntitySpriteGraphic{};
    }
    st.parsed_rom_path = path_str;
    st.rom_parsed = true;

    FILE* f = std::fopen(path_str.c_str(), "rb");
    if (!f && path_str != "evermore.smc") {
        f = std::fopen("evermore.smc", "rb");
    }
    if (!f) return;

    std::fseek(f, 0, SEEK_END);
    long fsz = std::ftell(f);
    std::fseek(f, 0, SEEK_SET);
    if (fsz < 0x200000L || fsz > 0x600000L) {
        std::fclose(f);
        return;
    }
    std::vector<uint8_t> raw((size_t)fsz);
    if (std::fread(raw.data(), 1, raw.size(), f) != raw.size()) {
        std::fclose(f);
        return;
    }
    std::fclose(f);

    // Strip optional 512-byte SMC copier header
    const size_t hdr_skip = ((raw.size() % 1024u) == 512u) ? 512u : 0u;
    const uint8_t* rom = raw.data() + hdr_skip;
    const size_t rom_size = raw.size() - hdr_skip;
    if (rom_size < 0x200000u) return;

    // Script pointer table at $92:8000 (file 0x128000)
    const uint32_t base92 = 0x128000u;
    if (base92 + 2u > rom_size) return;
    const uint32_t tbl_off = (uint32_t)rom[base92] | ((uint32_t)rom[base92 + 1] << 8);

    auto get_rel_script_off = [&](uint32_t r) -> uint32_t {
        if (r >= 0x080000u) return 0;
        uint32_t bank = 0x92u + (r >> 15);
        uint32_t addr = 0x8000u | (r & 0x7FFFu);
        uint32_t off = ((bank - 0x80u) << 16) | addr;
        return (off < rom_size) ? off : 0;
    };

    auto get_script_off = [&](uint16_t sid) -> uint32_t {
        uint32_t p = base92 + tbl_off + (uint32_t)sid;
        if (p + 3u > rom_size) return 0;
        uint32_t r = (uint32_t)rom[p] | ((uint32_t)rom[p + 1] << 8) | ((uint32_t)rom[p + 2] << 16);
        return get_rel_script_off(r);
    };

    auto get_map_enter_off = [&](int m) -> uint32_t {
        uint32_t p = base92 + 0x1Bu + (uint32_t)m * 5u;
        if (p + 3u > rom_size) return 0;
        uint32_t r = (uint32_t)rom[p] | ((uint32_t)rom[p + 1] << 8) | ((uint32_t)rom[p + 2] << 16);
        return get_rel_script_off(r);
    };

    // First pass: find max script ID across all maps so we can build sorted script boundaries
    uint16_t max_sid = 0x1674u;
    const uint32_t map_tbl = 0x1FFDE7u;
    for (int m = 0; m < 127; ++m) {
        uint32_t mp = map_tbl + (uint32_t)m * 4u;
        if (mp + 4u > rom_size) continue;
        uint32_t maddr = (uint32_t)rom[mp] | ((uint32_t)rom[mp + 1] << 8) | ((uint32_t)rom[mp + 2] << 16);
        if (maddr < 0x800000u || maddr >= 0xC00000u) continue;
        uint32_t moff = maddr - 0x800000u;
        if (moff + 17u > rom_size) continue;
        uint16_t l1_len = (uint16_t)(rom[moff + 13] | (rom[moff + 14] << 8));
        uint32_t l1_off = moff + 15u;
        if (l1_off + l1_len + 2u > rom_size) continue;
        uint16_t l2_len = (uint16_t)(rom[l1_off + l1_len] | (rom[l1_off + l1_len + 1] << 8));
        uint32_t l2_off = l1_off + l1_len + 2u;
        if (l2_off + l2_len > rom_size) continue;

        for (uint32_t i = 0; i + 6u <= l1_len; i += 6u) {
            uint16_t sid = (uint16_t)(rom[l1_off + i + 4] | (rom[l1_off + i + 5] << 8));
            if (sid > max_sid && sid < 0x3000u) max_sid = sid;
        }
        for (uint32_t i = 0; i + 6u <= l2_len; i += 6u) {
            uint16_t sid = (uint16_t)(rom[l2_off + i + 4] | (rom[l2_off + i + 5] << 8));
            if (sid > max_sid && sid < 0x3000u) max_sid = sid;
        }
    }

    std::vector<uint32_t> sorted_offs;
    sorted_offs.reserve((max_sid / 3u) + 256u);
    for (int m = 0; m < 127; ++m) {
        uint32_t off = get_map_enter_off(m);
        if (off >= base92) sorted_offs.push_back(off);
    }
    for (uint32_t sid = 0; sid <= (uint32_t)max_sid; sid += 3u) {
        uint32_t off = get_script_off((uint16_t)sid);
        if (off >= base92) sorted_offs.push_back(off);
    }
    std::sort(sorted_offs.begin(), sorted_offs.end());
    sorted_offs.erase(std::unique(sorted_offs.begin(), sorted_offs.end()), sorted_offs.end());

    auto get_off_bounds = [&](uint32_t soff, uint32_t max_len, uint32_t& out_start, uint32_t& out_len) -> bool {
        if (soff < base92 || soff >= rom_size) return false;
        auto it = std::upper_bound(sorted_offs.begin(), sorted_offs.end(), soff);
        uint32_t end = (it != sorted_offs.end()) ? *it : (soff + max_len);
        if (end > soff + max_len) end = soff + max_len;
        if (end > rom_size) end = (uint32_t)rom_size;
        out_start = soff;
        out_len = (end > soff) ? (end - soff) : 0u;
        return out_len > 0u;
    };

    auto get_script_bounds = [&](uint16_t sid, uint32_t& out_start, uint32_t& out_len) -> bool {
        return get_off_bounds(get_script_off(sid), 160u, out_start, out_len);
    };

    // Entity name lookup from $8E:B55A -> $CE:entity_def (+0..2 = 24-bit name pointer)
    auto get_entity_name = [&](uint16_t eid) -> std::string {
        const uint32_t ent_tbl = 0x0EB55Au;
        if (eid < 2u || eid >= 217u || ent_tbl + (uint32_t)eid * 2u + 2u > rom_size) return "";
        uint16_t ptr = (uint16_t)(rom[ent_tbl + (uint32_t)eid * 2u] |
                                  (rom[ent_tbl + (uint32_t)eid * 2u + 1u] << 8));
        if (ptr < 0xB70Cu) return "";
        uint32_t off = 0x0E0000u + (uint32_t)ptr;
        if (off + 3u > rom_size) return "";
        uint32_t np = (uint32_t)rom[off] | ((uint32_t)rom[off + 1] << 8) | ((uint32_t)rom[off + 2] << 16);
        if (np < 0xC00000u || np >= 0xF00000u) return "";
        uint32_t no = np - 0xC00000u;
        std::string s;
        for (uint32_t k = 0; k < 32u && no + k < rom_size; ++k) {
            uint8_t c = rom[no + k];
            if (c == 0) break;
            if (c >= 32 && c < 127) s.push_back((char)c);
        }
        return s;
    };

    auto is_operand_ctx = [](const uint8_t* sb, uint32_t j) -> bool {
        if (j >= 1u) {
            uint8_t p1 = sb[j - 1];
            if (p1 == 0x82u || p1 == 0x84u || p1 == 0xA3u || p1 == 0xA7u ||
                p1 == 0x20u || p1 == 0x22u || p1 == 0x5Cu || p1 == 0x5Du) {
                return true;
            }
        }
        if (j >= 2u) {
            uint8_t p2 = sb[j - 2];
            if (p2 == 0x84u || p2 == 0x22u || p2 == 0x5Du) return true;
        }
        if (j >= 3u) {
            uint8_t p3 = sb[j - 3];
            if ((p3 == 0x0Cu || p3 == 0x14u || p3 == 0x18u || p3 == 0x19u) && sb[j - 1] <= 0x06u) {
                return true;
            }
        }
        return false;
    };

    auto scan_entity_spawns = [&](const uint8_t* sb, uint32_t slen, int map_w, int map_h,
                                  std::vector<MapSpriteSpawn>& out_spawns) {
        auto try_add = [&](uint16_t eid, int x8, int y8) {
            if (eid < 2u || eid >= 217u) return;
            if (x8 <= 0 || y8 <= 0 || x8 >= map_w * 2 || y8 >= map_h * 2) return;
            decode_entity_sprite(rom, rom_size, eid, st.entity_sprites[eid]);
            if (!st.entity_sprites[eid].valid) return;
            int x_px = x8 * 8;
            int y_px = y8 * 8;
            for (const auto& ex : out_spawns) {
                if (ex.entity_id == eid && ex.x_px == x_px && ex.y_px == y_px) return;
            }
            MapSpriteSpawn sp;
            sp.entity_id = eid;
            sp.x_px = x_px;
            sp.y_px = y_px;
            sp.name = get_entity_name(eid);
            if (sp.name.empty()) {
                char nb[24];
                std::snprintf(nb, sizeof(nb), "Entity 0x%02X", (unsigned)eid);
                sp.name = nb;
            }
            out_spawns.push_back(std::move(sp));
        };

        for (uint32_t j = 0; j < slen; ) {
            const uint8_t op = sb[j];
            if ((op == 0xBAu || op == 0xC2u) && j + 4u <= slen && !is_operand_ctx(sb, j)) {
                uint16_t eid = sb[j + 1];
                int x8 = (int)sb[j + 2];
                int y8 = (int)sb[j + 3];
                if (eid >= 2u && eid < 217u && x8 > 0 && y8 > 0 && x8 < map_w * 2 && y8 < map_h * 2) {
                    try_add(eid, x8, y8);
                    j += 4u;
                    continue;
                }
            } else if (op == 0x3Cu && j + 7u <= slen && !is_operand_ctx(sb, j)) {
                uint16_t id_x2 = (uint16_t)(sb[j + 1] | (sb[j + 2] << 8));
                uint16_t flags = (uint16_t)(sb[j + 3] | (sb[j + 4] << 8));
                int x8 = (int)sb[j + 5];
                int y8 = (int)sb[j + 6];
                if ((id_x2 & 1u) == 0 && (flags & 0x7F00u) == 0 &&
                    id_x2 >= 4u && id_x2 < 434u &&
                    x8 > 0 && y8 > 0 && x8 < map_w * 2 && y8 < map_h * 2) {
                    try_add((uint16_t)(id_x2 >> 1), x8, y8);
                    j += 7u;
                    continue;
                }
            }
            ++j;
        }
    };

    auto scan_exits = [&](const uint8_t* sb, uint32_t slen, std::vector<ExitDest>& dests) {
        for (uint32_t j = 0; j + 5u <= slen; ++j) {
            if (sb[j] == 0x22u && sb[j + 4] == 0x00u && sb[j + 3] <= 126u) {
                bool plausible = (j + 5u == slen) ||
                                 (j + 5u < slen && sb[j + 5] == 0x00u) ||
                                 (j >= 2u && sb[j - 2] == 0xA3u);
                if (!plausible) continue;
                ExitDest d;
                d.target_map = (int)sb[j + 3];
                d.spawn_tx = (int)sb[j + 1] / 2;
                d.spawn_ty = (int)sb[j + 2] / 2;
                bool dup = false;
                for (const auto& ex : dests) {
                    if (ex.target_map == d.target_map && ex.spawn_tx == d.spawn_tx && ex.spawn_ty == d.spawn_ty) {
                        dup = true;
                        break;
                    }
                }
                if (!dup) dests.push_back(d);
            }
        }
    };

    auto find_seq = [](const uint8_t* buf, uint32_t len, const uint8_t* pat, uint32_t plen) -> int {
        if (plen == 0 || len < plen) return -1;
        for (uint32_t i = 0; i + plen <= len; ++i) {
            if (std::memcmp(buf + i, pat, plen) == 0) return (int)i;
        }
        return -1;
    };

    // Second pass: parse each map's header & triggers
    for (int m = 0; m < 127; ++m) {
        uint32_t mp = map_tbl + (uint32_t)m * 4u;
        if (mp + 4u > rom_size) continue;
        uint32_t maddr = (uint32_t)rom[mp] | ((uint32_t)rom[mp + 1] << 8) | ((uint32_t)rom[mp + 2] << 16);
        if (maddr < 0x800000u || maddr >= 0xC00000u) continue;
        uint32_t moff = maddr - 0x800000u;
        if (moff + 17u > rom_size) continue;

        const int ox = (int)rom[moff + 0];
        const int oy = (int)rom[moff + 1];
        const int w  = (int)rom[moff + 2];
        const int h  = (int)rom[moff + 3];
        if (w <= 0 || h <= 0 || w > 160 || h > 160) continue;

        MapMeta& mm = st.meta[m];
        mm.valid = true;
        mm.map_id = m;
        mm.width_tiles = w;
        mm.height_tiles = h;

        uint16_t l1_len = (uint16_t)(rom[moff + 13] | (rom[moff + 14] << 8));
        uint32_t l1_off = moff + 15u;
        if (l1_off + l1_len + 2u > rom_size) continue;
        uint16_t l2_len = (uint16_t)(rom[l1_off + l1_len] | (rom[l1_off + l1_len + 1] << 8));
        uint32_t l2_off = l1_off + l1_len + 2u;
        if (l2_off + l2_len > rom_size) continue;

        auto clamp_rect = [&](int raw_y1, int raw_x1, int raw_y2, int raw_x2,
                              int& x1, int& y1, int& x2, int& y2) -> bool {
            x1 = std::max(0, std::min(w, raw_x1 - ox));
            y1 = std::max(0, std::min(h, raw_y1 - oy));
            x2 = std::max(0, std::min(w, raw_x2 - ox));
            y2 = std::max(0, std::min(h, raw_y2 - oy));
            return (x2 > x1 && y2 > y1);
        };

        // List 1: Step-On Triggers -> check for exits (Opcode 0x22)
        for (uint32_t i = 0; i + 6u <= l1_len; i += 6u) {
            int x1, y1, x2, y2;
            if (!clamp_rect(rom[l1_off + i + 0], rom[l1_off + i + 1],
                            rom[l1_off + i + 2], rom[l1_off + i + 3],
                            x1, y1, x2, y2)) {
                continue;
            }
            uint16_t sid = (uint16_t)(rom[l1_off + i + 4] | (rom[l1_off + i + 5] << 8));
            uint32_t sstart = 0, slen = 0;
            if (!get_script_bounds(sid, sstart, slen)) continue;
            std::vector<ExitDest> dests;
            scan_exits(rom + sstart, slen, dests);
            if (!dests.empty()) {
                MapExit ex;
                ex.x1 = x1; ex.y1 = y1; ex.x2 = x2; ex.y2 = y2;
                ex.is_b_trigger = false;
                ex.dests = std::move(dests);
                mm.exits.push_back(std::move(ex));
            }
        }

        // List 2: B-Triggers -> check for Sniff Targets (A3 39), Gourds (A3 3A), and Door Exits (0x22)
        const uint8_t pat_sniff[2] = { 0xA3u, 0x39u };
        const uint8_t pat_gourd[2] = { 0xA3u, 0x3Au };
        const uint8_t pat_item[4]  = { 0x18u, 0x39u, 0x01u, 0x84u };
        const uint8_t pat_money[7] = { 0x18u, 0x39u, 0x01u, 0xB1u, 0x18u, 0x3Bu, 0x01u };

        for (uint32_t i = 0; i + 6u <= l2_len; i += 6u) {
            int x1, y1, x2, y2;
            if (!clamp_rect(rom[l2_off + i + 0], rom[l2_off + i + 1],
                            rom[l2_off + i + 2], rom[l2_off + i + 3],
                            x1, y1, x2, y2)) {
                continue;
            }
            uint16_t sid = (uint16_t)(rom[l2_off + i + 4] | (rom[l2_off + i + 5] << 8));
            uint32_t sstart = 0, slen = 0;
            if (!get_script_bounds(sid, sstart, slen)) continue;
            const uint8_t* sb = rom + sstart;
            const uint32_t check_len = std::min<uint32_t>(slen, 48u);

            if (find_seq(sb, check_len, pat_sniff, 2u) >= 0) {
                MapSniffSpot sp;
                sp.x1 = x1; sp.y1 = y1; sp.x2 = x2; sp.y2 = y2;
                int ipos = find_seq(sb, check_len, pat_item, 4u);
                if (ipos >= 0 && (uint32_t)ipos + 6u <= check_len) {
                    sp.item_id = (uint16_t)(sb[ipos + 4] | (sb[ipos + 5] << 8));
                    sp.item_name = get_item_name(sp.item_id);
                } else {
                    sp.item_name = "Hidden Ingredient";
                }
                mm.sniffs.push_back(std::move(sp));
            } else if (find_seq(sb, check_len, pat_gourd, 2u) >= 0) {
                MapGourd g;
                g.x1 = x1; g.y1 = y1; g.x2 = x2; g.y2 = y2;
                int ipos = find_seq(sb, check_len, pat_item, 4u);
                int mpos = find_seq(sb, check_len, pat_money, 7u);
                if (ipos >= 0 && (uint32_t)ipos + 6u <= check_len) {
                    g.item_id = (uint16_t)(sb[ipos + 4] | (sb[ipos + 5] << 8));
                    g.contents = get_item_name(g.item_id);
                } else if (mpos >= 0 && (uint32_t)mpos + 8u <= check_len) {
                    uint8_t tag = sb[mpos + 7];
                    if (tag >= 0xB0u) {
                        g.money_amount = (int)(tag - 0xB0u);
                    } else if (tag == 0x82u && (uint32_t)mpos + 9u <= check_len) {
                        g.money_amount = (int)sb[mpos + 8];
                    } else if (tag == 0x84u && (uint32_t)mpos + 10u <= check_len) {
                        g.money_amount = (int)(sb[mpos + 8] | (sb[mpos + 9] << 8));
                    }
                    char mbuf[64];
                    std::snprintf(mbuf, sizeof(mbuf), "%d %s", g.money_amount, get_currency_name(m));
                    g.contents = mbuf;
                } else {
                    g.contents = "Treasure";
                }
                mm.gourds.push_back(std::move(g));
            } else {
                std::vector<ExitDest> dests;
                scan_exits(sb, slen, dests);
                if (!dests.empty()) {
                    MapExit ex;
                    ex.x1 = x1; ex.y1 = y1; ex.x2 = x2; ex.y2 = y2;
                    ex.is_b_trigger = true;
                    ex.dests = std::move(dests);
                    mm.exits.push_back(std::move(ex));
                }
            }
        }

        // Map Enter Script ($92:801B + m*5) + Step-On Triggers -> NPC, Monster & Boss Spawns
        {
            uint32_t es = 0, elen = 0;
            if (get_off_bounds(get_map_enter_off(m), 2048u, es, elen)) {
                scan_entity_spawns(rom + es, elen, w, h, mm.sprites);
            }
            std::vector<uint16_t> seen_l1_sids;
            for (uint32_t i = 0; i + 6u <= l1_len; i += 6u) {
                uint16_t sid = (uint16_t)(rom[l1_off + i + 4] | (rom[l1_off + i + 5] << 8));
                if (std::find(seen_l1_sids.begin(), seen_l1_sids.end(), sid) != seen_l1_sids.end()) continue;
                seen_l1_sids.push_back(sid);
                uint32_t ts = 0, tlen = 0;
                if (get_off_bounds(get_script_off(sid), 512u, ts, tlen)) {
                    scan_entity_spawns(rom + ts, tlen, w, h, mm.sprites);
                }
            }
            std::stable_sort(mm.sprites.begin(), mm.sprites.end(),
                             [](const MapSpriteSpawn& a, const MapSpriteSpawn& b) {
                                 return a.y_px < b.y_px;
                             });
        }
    }
}

inline void free_texture() {
    ViewerState& st = state();
    if (st.tex.id != 0) {
        if (st.win && st.gl) {
            SDL_GL_MakeCurrent(st.win, st.gl);
        }
        launcher_texture_free(&st.tex);
    }
    st.loaded_idx = -1;
}

inline void scan_dir_into(const char* dir_path, std::vector<MapFileEntry>& out) {
#if defined(_WIN32)
    WIN32_FIND_DATAA fd;
    std::string pat = std::string(dir_path) + "\\*.png";
    HANDLE h = FindFirstFileA(pat.c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
                int mid = -1;
                if (std::sscanf(fd.cFileName, "map_%d.png", &mid) == 1 && mid >= 0 && mid < 127) {
                    MapFileEntry e;
                    e.map_id = mid;
                    e.filename = fd.cFileName;
                    e.full_path = std::string(dir_path) + "/" + e.filename;
                    out.push_back(std::move(e));
                } else if (std::strcmp(fd.cFileName, "overworld.png") == 0) {
                    MapFileEntry e;
                    e.map_id = -1;
                    e.filename = fd.cFileName;
                    e.full_path = std::string(dir_path) + "/" + e.filename;
                    out.push_back(std::move(e));
                }
            }
        } while (FindNextFileA(h, &fd));
        FindClose(h);
    }
#else
    DIR* d = opendir(dir_path);
    if (!d) return;
    struct dirent* ent;
    while ((ent = readdir(d)) != nullptr) {
        int mid = -1;
        if (std::sscanf(ent->d_name, "map_%d.png", &mid) == 1 && mid >= 0 && mid < 127) {
            MapFileEntry e;
            e.map_id = mid;
            e.filename = ent->d_name;
            e.full_path = std::string(dir_path) + "/" + e.filename;
            out.push_back(std::move(e));
        } else if (std::strcmp(ent->d_name, "overworld.png") == 0) {
            MapFileEntry e;
            e.map_id = -1;
            e.filename = ent->d_name;
            e.full_path = std::string(dir_path) + "/" + e.filename;
            out.push_back(std::move(e));
        }
    }
    closedir(d);
#endif
}

inline void refresh_entries() {
    ViewerState& st = state();
    st.entries.clear();
    scan_dir_into("Extract/MAPS", st.entries);
    if (st.entries.empty()) {
        scan_dir_into("extract/MAPS", st.entries);
    }
    std::sort(st.entries.begin(), st.entries.end(),
              [](const MapFileEntry& a, const MapFileEntry& b) {
                  // Put normal maps 0..126 first, overworld (-1) at the end
                  int ka = (a.map_id < 0) ? 1000 : a.map_id;
                  int kb = (b.map_id < 0) ? 1000 : b.map_id;
                  return ka < kb;
              });
    if (st.cur_idx >= (int)st.entries.size()) {
        st.cur_idx = 0;
    }
    st.entries_scanned = true;
    free_texture();
}

inline void select_index(int new_idx) {
    ViewerState& st = state();
    if (st.entries.empty()) return;
    int n = (int)st.entries.size();
    st.cur_idx = ((new_idx % n) + n) % n;
    st.fit_mode = true;
    st.pan = ImVec2(0.0f, 0.0f);
}

inline bool jump_to_map_id(int target_map_id) {
    ViewerState& st = state();
    for (int i = 0; i < (int)st.entries.size(); ++i) {
        if (st.entries[i].map_id == target_map_id) {
            select_index(i);
            return true;
        }
    }
    return false;
}

inline void ensure_current_texture() {
    ViewerState& st = state();
    if (st.entries.empty()) return;
    if (st.cur_idx < 0 || st.cur_idx >= (int)st.entries.size()) st.cur_idx = 0;
    if (st.loaded_idx == st.cur_idx && st.tex.id != 0) return;

    launcher_texture_free(&st.tex);
    st.tex = launcher_texture_load(st.entries[st.cur_idx].full_path.c_str());
    st.loaded_idx = st.cur_idx;
}

inline void request_open(LauncherModel* m) {
    ViewerState& st = state();
    if (st.win) {
        SDL_RaiseWindow(st.win);
        return;
    }
    refresh_entries();
    const char* eff_rom = m ? launcher_model_effective_rom_path(m) : nullptr;
    parse_rom_maps(eff_rom);
    if (st.entries.empty()) {
        st.prompt_extract_open = true;
    } else {
        st.open = true;
        st.open_req = true;
        st.close_requested = false;
    }
}

inline bool is_window_open() {
    return state().win != nullptr;
}

inline SDL_WindowID get_event_window_id(const SDL_Event& ev) {
#if defined(LNG_SDL3)
    if (ev.type >= SDL_EVENT_WINDOW_FIRST && ev.type <= SDL_EVENT_WINDOW_LAST) {
        return ev.window.windowID;
    }
    switch (ev.type) {
    case SDL_EVENT_KEY_DOWN:
    case SDL_EVENT_KEY_UP:          return ev.key.windowID;
    case SDL_EVENT_TEXT_INPUT:
    case SDL_EVENT_TEXT_EDITING:    return ev.text.windowID;
    case SDL_EVENT_MOUSE_MOTION:    return ev.motion.windowID;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP: return ev.button.windowID;
    case SDL_EVENT_MOUSE_WHEEL:     return ev.wheel.windowID;
    default:                        return 0;
    }
#else
    switch (ev.type) {
    case SDL_WINDOWEVENT:           return ev.window.windowID;
    case SDL_KEYDOWN:
    case SDL_KEYUP:                 return ev.key.windowID;
    case SDL_TEXTINPUT:
    case SDL_TEXTEDITING:           return ev.text.windowID;
    case SDL_MOUSEMOTION:           return ev.motion.windowID;
    case SDL_MOUSEBUTTONDOWN:
    case SDL_MOUSEBUTTONUP:         return ev.button.windowID;
    case SDL_MOUSEWHEEL:            return ev.wheel.windowID;
    default:                        return 0;
    }
#endif
}

inline bool handle_sdl_event(const SDL_Event& ev) {
    ViewerState& st = state();
    if (!st.win || !st.ctx) return false;
    const SDL_WindowID wid = get_event_window_id(ev);
    if (wid == 0 || wid != st.win_id) return false;

#if defined(LNG_SDL3)
    if (ev.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) {
        st.close_requested = true;
        return true;
    }
#else
    if (ev.type == SDL_WINDOWEVENT && ev.window.event == SDL_WINDOWEVENT_CLOSE) {
        st.close_requested = true;
        return true;
    }
#endif

    ImGuiContext* prev_ctx = ImGui::GetCurrentContext();
    ImGui::SetCurrentContext(st.ctx);
#if defined(LNG_SDL3)
    ImGui_ImplSDL3_ProcessEvent(&ev);
#else
    ImGui_ImplSDL2_ProcessEvent(&ev);
#endif
    ImGui::SetCurrentContext(prev_ctx);
    return true;
}

inline void close_native_window(LauncherPlatform* p) {
    ViewerState& st = state();
    if (!st.win && !st.gl && !st.ctx) {
        st.open = false;
        st.open_req = false;
        st.close_requested = false;
        return;
    }

    ImGuiContext* prev_ctx = ImGui::GetCurrentContext();
    if (st.win && st.gl) {
        SDL_GL_MakeCurrent(st.win, st.gl);
    }
    if (st.ctx) {
        ImGui::SetCurrentContext(st.ctx);
        launcher_texture_free(&st.tex);
        free_all_sprite_textures();
        st.loaded_idx = -1;
        ImGui_ImplOpenGL3_Shutdown();
#if defined(LNG_SDL3)
        ImGui_ImplSDL3_Shutdown();
#else
        ImGui_ImplSDL2_Shutdown();
#endif
        ImGui::DestroyContext(st.ctx);
        st.ctx = nullptr;
    }
    if (st.gl) {
#if defined(LNG_SDL3)
        SDL_GL_DestroyContext(st.gl);
#else
        SDL_GL_DeleteContext(st.gl);
#endif
        st.gl = nullptr;
    }
    if (st.win) {
        SDL_DestroyWindow(st.win);
        st.win = nullptr;
    }
    st.win_id = 0;
    st.open = false;
    st.open_req = false;
    st.close_requested = false;

    ImGui::SetCurrentContext(prev_ctx);
    if (p && p->window && p->gl) {
        SDL_GL_MakeCurrent(p->window, p->gl);
    }
}

inline bool open_native_window(LauncherPlatform* p, const LauncherTheme& th, const char* font_path) {
    ViewerState& st = state();
    if (st.win) {
        SDL_RaiseWindow(st.win);
        return true;
    }
    if (!p || !p->window || !p->gl) return false;

    ImGuiContext* prev_ctx = ImGui::GetCurrentContext();
    const ImGuiStyle launcher_style = ImGui::GetStyle();

    // Double the current launcher geometry, clamped to 92% of the usable display bounds
    int base_w = (p->logical_w > 0) ? p->logical_w : 918;
    int base_h = (p->logical_h > 0) ? p->logical_h : 876;
    int want_w = base_w * 2;
    int want_h = base_h * 2;

    SDL_Rect usable{};
#if defined(LNG_SDL3)
    SDL_DisplayID did = SDL_GetDisplayForWindow(p->window);
    if (!did) did = SDL_GetPrimaryDisplay();
    if (did && SDL_GetDisplayUsableBounds(did, &usable) && usable.w > 320 && usable.h > 240) {
        int max_w = (int)(usable.w * 0.92f);
        int max_h = (int)(usable.h * 0.90f);
        if (want_w > max_w) want_w = max_w;
        if (want_h > max_h) want_h = max_h;
    }
    SDL_WindowFlags flags = SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;
    if (std::getenv("LNG_SCRIPT") && std::getenv("LNG_TEST_HIDDEN")) {
        flags |= SDL_WINDOW_HIDDEN;
    }
    st.win = SDL_CreateWindow("Evertopia Map Viewer", want_w, want_h, flags);
    if (st.win) {
        SDL_SetWindowPosition(st.win, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
        SDL_SetWindowMinimumSize(st.win, 680, 460);
    }
#else
    int di = SDL_GetWindowDisplayIndex(p->window);
    if (di < 0) di = 0;
    if (SDL_GetDisplayUsableBounds(di, &usable) == 0 && usable.w > 320 && usable.h > 240) {
        int max_w = (int)(usable.w * 0.92f);
        int max_h = (int)(usable.h * 0.90f);
        if (want_w > max_w) want_w = max_w;
        if (want_h > max_h) want_h = max_h;
    }
    Uint32 flags = SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI;
    if (std::getenv("LNG_SCRIPT") && std::getenv("LNG_TEST_HIDDEN")) {
        flags |= SDL_WINDOW_HIDDEN;
    }
    st.win = SDL_CreateWindow("Evertopia Map Viewer",
                              SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                              want_w, want_h, flags);
    if (st.win) {
        SDL_SetWindowMinimumSize(st.win, 680, 460);
    }
#endif

    if (!st.win) {
        st.open = false;
        st.open_req = false;
        return false;
    }

    st.gl = SDL_GL_CreateContext(st.win);
    if (!st.gl) {
        SDL_DestroyWindow(st.win);
        st.win = nullptr;
        st.open = false;
        st.open_req = false;
        return false;
    }
    st.win_id = SDL_GetWindowID(st.win);

    SDL_GL_MakeCurrent(st.win, st.gl);
    // Do not block on vsync in the secondary window — the launcher window already paces the loop.
    SDL_GL_SetSwapInterval(0);

    st.ctx = ImGui::CreateContext();
    ImGui::SetCurrentContext(st.ctx);
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    ImGui::GetStyle() = launcher_style;

    if (font_path && font_path[0]) {
        io.Fonts->AddFontFromFileTTF(font_path, 16.0f);
    }
    io.Fonts->Build();

#if defined(LNG_SDL3)
    ImGui_ImplSDL3_InitForOpenGL(st.win, st.gl);
#else
    ImGui_ImplSDL2_InitForOpenGL(st.win, st.gl);
#endif
    ImGui_ImplOpenGL3_Init("#version 150");

    // Restore launcher ImGui + GL context
    ImGui::SetCurrentContext(prev_ctx);
    SDL_GL_MakeCurrent(p->window, p->gl);
    (void)th;
    return true;
}

inline void on_map_export_finished(LauncherModel* m) {
    ViewerState& st = state();
    refresh_entries();
    if (st.open_after_extract) {
        st.open_after_extract = false;
        const char* eff_rom = m ? launcher_model_effective_rom_path(m) : nullptr;
        parse_rom_maps(eff_rom);
        if (!st.entries.empty()) {
            st.open = true;
            st.open_req = true;
        }
    }
}

// Vector map icon button matching draw_folder_button's crisp style
inline bool draw_map_viewer_button(const char* id, const char* tooltip,
                                   const LauncherTheme& th, float h,
                                   float scale) {
    auto px_s = [&](float v) { return std::round(v * scale); };
    const float w = h;
    bool clicked = ImGui::Button(id, ImVec2(w, h));
    ImVec2 mn = ImGui::GetItemRectMin();
    ImVec2 mx = ImGui::GetItemRectMax();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float cx = (mn.x + mx.x) * 0.5f;
    const float cy = (mn.y + mx.y) * 0.5f;
    const float mw = px_s(15.0f);
    const float mh = px_s(12.0f);
    const float x0 = cx - mw * 0.5f;
    const float y0 = cy - mh * 0.5f;
    const float p3 = mw / 3.0f;
    const float fold = px_s(2.0f);
    const LngColor c = ImGui::IsItemHovered() ? th.accent2 : th.text;
    const ImU32 col_line = ImGui::GetColorU32(ImVec4(c.r, c.g, c.b, c.a));
    const ImU32 col_fill = ImGui::GetColorU32(ImVec4(c.r, c.g, c.b, c.a * 0.22f));

    // Three folded map panels
    ImVec2 pts0[4] = {
        ImVec2(x0,          y0 + fold),
        ImVec2(x0 + p3,     y0),
        ImVec2(x0 + p3,     y0 + mh - fold),
        ImVec2(x0,          y0 + mh)
    };
    ImVec2 pts1[4] = {
        ImVec2(x0 + p3,     y0),
        ImVec2(x0 + p3 * 2, y0 + fold),
        ImVec2(x0 + p3 * 2, y0 + mh),
        ImVec2(x0 + p3,     y0 + mh - fold)
    };
    ImVec2 pts2[4] = {
        ImVec2(x0 + p3 * 2, y0 + fold),
        ImVec2(x0 + mw,     y0),
        ImVec2(x0 + mw,     y0 + mh - fold),
        ImVec2(x0 + p3 * 2, y0 + mh)
    };
    dl->AddConvexPolyFilled(pts0, 4, col_fill);
    dl->AddConvexPolyFilled(pts2, 4, col_fill);
    dl->AddPolyline(pts0, 4, col_line, ImDrawFlags_Closed, px_s(1.3f));
    dl->AddPolyline(pts1, 4, col_line, ImDrawFlags_Closed, px_s(1.3f));
    dl->AddPolyline(pts2, 4, col_line, ImDrawFlags_Closed, px_s(1.3f));

    if (ImGui::IsItemHovered() && tooltip) {
        ImGui::SetTooltip("%s", tooltip);
    }
    return clicked;
}

inline void draw_extract_prompt_modal(LauncherModel* m, const LauncherTheme& th,
                                      float scale, void (*start_export_fn)(LauncherModel*)) {
    ViewerState& st = state();
    if (!st.prompt_extract_open) return;

    auto px_s = [&](float v) { return std::round(v * scale); };
    auto col_v = [](const LngColor& c) { return ImVec4(c.r, c.g, c.b, c.a); };

    static const char* kPromptPopup = "Map Viewer##extract_prompt";
    if (!ImGui::IsPopupOpen(kPromptPopup)) {
        ImGui::OpenPopup(kPromptPopup);
    }

    ImVec2 center = ImGui::GetMainViewport()->GetCenter();
    ImGui::SetNextWindowPos(center, ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(px_s(380.0f), 0.0f), ImGuiCond_Always);

    const ImGuiWindowFlags flags =
        ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_AlwaysAutoResize;

    if (!ImGui::BeginPopupModal(kPromptPopup, nullptr, flags)) return;

    ImGui::TextColored(col_v(th.accent), "Extract Maps to (.PNG)");
    ImGui::Spacing();
    ImGui::TextWrapped("Map (.PNG) files must be extracted first before viewing in the Map Viewer. Extract them now?");
    ImGui::Spacing();

    const float gap = px_s(10.0f);
    const float btn_w = (ImGui::GetContentRegionAvail().x - gap) * 0.5f;
    const float btn_h = px_s(32.0f);

    if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
    ImGui::PushStyleColor(ImGuiCol_Button, col_v(th.accent));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, col_v(th.accent));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, col_v(th.accent));
    ImGui::PushStyleColor(ImGuiCol_Text, col_v(th.accent_text));
    const bool do_extract = ImGui::Button("Extract", ImVec2(btn_w, btn_h));
    ImGui::PopStyleColor(4);
    ImGui::SetItemDefaultFocus();

    if (do_extract) {
        st.prompt_extract_open = false;
        st.open_after_extract = true;
        ImGui::CloseCurrentPopup();
        if (start_export_fn) start_export_fn(m);
    }
    ImGui::SameLine(0.0f, gap);
    if (ImGui::Button("Cancel", ImVec2(btn_w, btn_h)) || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
        st.prompt_extract_open = false;
        st.open_after_extract = false;
        ImGui::CloseCurrentPopup();
    }

    ImGui::EndPopup();
}

inline void draw_viewer_contents(LauncherModel* m, const LauncherTheme& th, float scale) {
    ViewerState& st = state();
    auto px_s = [&](float v) { return std::round(v * scale); };
    auto col_v = [](const LngColor& c) { return ImVec4(c.r, c.g, c.b, c.a); };

    const ImVec2 disp = ImGui::GetIO().DisplaySize;
    ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f), ImGuiCond_Always);
    ImGui::SetNextWindowSize(disp, ImGuiCond_Always);

    const ImGuiWindowFlags flags =
        ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
        ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse |
        ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoScrollbar |
        ImGuiWindowFlags_NoSavedSettings;

    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(px_s(12.0f), px_s(12.0f)));
    ImGui::Begin("##evertopia_map_viewer_root", nullptr, flags);
    ImGui::PopStyleVar(3);

    if (ImGui::IsKeyPressed(ImGuiKey_Escape)) {
        st.close_requested = true;
        ImGui::End();
        return;
    }

    if (st.entries.empty()) {
        ImGui::TextDisabled("No extracted map PNGs found in Extract/MAPS/.");
        if (ImGui::Button("Close")) {
            st.close_requested = true;
        }
        ImGui::End();
        return;
    }

    // Keyboard navigation: Left / Right arrows for Back / Next
    if (!ImGui::IsAnyItemActive()) {
        if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow, false)) {
            select_index(st.cur_idx - 1);
        } else if (ImGui::IsKeyPressed(ImGuiKey_RightArrow, false)) {
            select_index(st.cur_idx + 1);
        } else if (ImGui::IsKeyPressed(ImGuiKey_Equal, false) || ImGui::IsKeyPressed(ImGuiKey_KeypadAdd, false)) {
            st.fit_mode = false;
            st.zoom = std::min(8.0f, st.zoom * 1.25f);
        } else if (ImGui::IsKeyPressed(ImGuiKey_Minus, false) || ImGui::IsKeyPressed(ImGuiKey_KeypadSubtract, false)) {
            st.fit_mode = false;
            st.zoom = std::max(0.2f, st.zoom / 1.25f);
        } else if (ImGui::IsKeyPressed(ImGuiKey_0, false) || ImGui::IsKeyPressed(ImGuiKey_Keypad0, false)) {
            st.fit_mode = true;
            st.pan = ImVec2(0.0f, 0.0f);
        }
    }

    ensure_current_texture();

    const MapFileEntry& entry = st.entries[st.cur_idx];
    const MapMeta* meta = (entry.map_id >= 0 && entry.map_id < 127 && st.meta[entry.map_id].valid)
                              ? &st.meta[entry.map_id]
                              : nullptr;

    const float avail_w = ImGui::GetContentRegionAvail().x;
    const float avail_h = ImGui::GetContentRegionAvail().y;
    const float sidebar_w = std::min(px_s(345.0f), std::max(px_s(290.0f), avail_w * 0.28f));
    const float gap = px_s(10.0f);
    const float canvas_w = std::max(px_s(200.0f), avail_w - sidebar_w - gap);

    // Track hovered tile for sidebar readout
    bool cursor_on_map = false;
    int hover_tx = -1, hover_ty = -1;
    int jump_target_map = -1;

    // ── LEFT: Map Display Canvas ──────────────────────────────────────────────
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.05f, 0.06f, 0.09f, 1.0f));
    ImGui::BeginChild("##map_viewer_canvas", ImVec2(canvas_w, avail_h),
                      ImGuiChildFlags_Borders,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);

    const ImVec2 c_pos = ImGui::GetCursorScreenPos();
    const ImVec2 c_avail = ImGui::GetContentRegionAvail();
    const ImVec2 c_max(c_pos.x + c_avail.x, c_pos.y + c_avail.y);

    // Interactive invisible button covering the canvas for pan/zoom/hover/click
    ImGui::InvisibleButton("##map_canvas_interact", c_avail,
                           ImGuiButtonFlags_MouseButtonLeft);
    const bool canvas_hovered = ImGui::IsItemHovered();
    const bool canvas_active = ImGui::IsItemActive();

    if (st.tex.id != 0 && st.tex.w > 0 && st.tex.h > 0) {
        const float pad = px_s(10.0f);
        const float fit_scale = std::min(
            std::max(0.05f, (c_avail.x - pad * 2.0f) / (float)st.tex.w),
            std::max(0.05f, (c_avail.y - pad * 2.0f) / (float)st.tex.h));
        if (st.fit_mode) {
            st.zoom = fit_scale;
            st.pan = ImVec2(0.0f, 0.0f);
        }

        // Mouse wheel zoom centered on cursor
        if (canvas_hovered) {
            float wheel = ImGui::GetIO().MouseWheel;
            if (wheel != 0.0f) {
                const float old_zoom = st.zoom;
                const float factor = (wheel > 0.0f) ? 1.18f : (1.0f / 1.18f);
                const float new_zoom = std::max(0.15f, std::min(8.0f, old_zoom * factor));
                const ImVec2 mouse = ImGui::GetIO().MousePos;
                const ImVec2 center(c_pos.x + c_avail.x * 0.5f, c_pos.y + c_avail.y * 0.5f);
                const ImVec2 rel(mouse.x - (center.x + st.pan.x), mouse.y - (center.y + st.pan.y));
                st.pan.x -= rel.x * (new_zoom / old_zoom - 1.0f);
                st.pan.y -= rel.y * (new_zoom / old_zoom - 1.0f);
                st.zoom = new_zoom;
                st.fit_mode = false;
            }
        }

        // Click-and-drag panning
        if (canvas_hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
            st.dragging = true;
            st.dragged_since_press = false;
            st.drag_start_mouse = ImGui::GetIO().MousePos;
            st.drag_start_pan = st.pan;
        }
        if (st.dragging && ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
            ImVec2 delta(ImGui::GetIO().MousePos.x - st.drag_start_mouse.x,
                         ImGui::GetIO().MousePos.y - st.drag_start_mouse.y);
            if (std::fabs(delta.x) > 3.0f || std::fabs(delta.y) > 3.0f) {
                st.dragged_since_press = true;
                st.fit_mode = false;
                st.pan = ImVec2(st.drag_start_pan.x + delta.x, st.drag_start_pan.y + delta.y);
            }
        }
        const bool clicked_no_drag = st.dragging && ImGui::IsMouseReleased(ImGuiMouseButton_Left) && !st.dragged_since_press;
        if (ImGui::IsMouseReleased(ImGuiMouseButton_Left)) {
            st.dragging = false;
        }
        (void)canvas_active;

        const float draw_w = (float)st.tex.w * st.zoom;
        const float draw_h = (float)st.tex.h * st.zoom;
        const float img_x0 = std::floor(c_pos.x + (c_avail.x - draw_w) * 0.5f + st.pan.x);
        const float img_y0 = std::floor(c_pos.y + (c_avail.y - draw_h) * 0.5f + st.pan.y);
        const float img_x1 = img_x0 + draw_w;
        const float img_y1 = img_y0 + draw_h;

        // Crisp pixel-art filtering when zoomed in, smooth when zoomed out
        glBindTexture(GL_TEXTURE_2D, (GLuint)st.tex.id);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, st.zoom >= 1.0f ? GL_NEAREST : GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);

        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->PushClipRect(c_pos, c_max, true);

        // Map image + subtle border
        dl->AddImage((ImTextureID)(uintptr_t)st.tex.id, ImVec2(img_x0, img_y0), ImVec2(img_x1, img_y1));
        dl->AddRect(ImVec2(img_x0, img_y0), ImVec2(img_x1, img_y1), IM_COL32(255, 255, 255, 45), 0.0f, 0, 1.0f);

        const float tile_px = 16.0f * st.zoom;
        const ImVec2 mouse = ImGui::GetIO().MousePos;
        if (canvas_hovered && mouse.x >= img_x0 && mouse.x < img_x1 && mouse.y >= img_y0 && mouse.y < img_y1) {
            cursor_on_map = true;
            hover_tx = (int)std::floor((mouse.x - img_x0) / tile_px);
            hover_ty = (int)std::floor((mouse.y - img_y0) / tile_px);
        }

        // Optional 16x16 tile grid
        if (st.show_grid && tile_px >= 4.0f) {
            const int tw = st.tex.w / 16;
            const int th_t = st.tex.h / 16;
            const ImU32 grid_col = IM_COL32(255, 255, 255, 42);
            for (int x = 1; x < tw; ++x) {
                float gx = img_x0 + (float)x * tile_px;
                dl->AddLine(ImVec2(gx, img_y0), ImVec2(gx, img_y1), grid_col, 1.0f);
            }
            for (int y = 1; y < th_t; ++y) {
                float gy = img_y0 + (float)y * tile_px;
                dl->AddLine(ImVec2(img_x0, gy), ImVec2(img_x1, gy), grid_col, 1.0f);
            }
        }

        // Draw non-destructive colored transparent overlay squares & collect hovered items
        std::vector<const MapExit*> hovered_exits;
        std::vector<const MapSniffSpot*> hovered_sniffs;
        std::vector<const MapGourd*> hovered_gourds;
        std::vector<const MapSpriteSpawn*> hovered_sprites;

        if (meta) {
            // 0. Spawned NPCs, Monsters & Bosses (real-hardware spawn frame, exact 1:1 map scale)
            if (st.show_sprites && !meta->sprites.empty()) {
                for (const auto& sp : meta->sprites) {
                    if (sp.entity_id >= 256u) continue;
                    EntitySpriteGraphic& g = st.entity_sprites[sp.entity_id];
                    GLuint spr_tex = ensure_entity_sprite_texture(g);
                    if (spr_tex == 0) continue;

                    glBindTexture(GL_TEXTURE_2D, spr_tex);
                    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, st.zoom >= 1.0f ? GL_NEAREST : GL_LINEAR);
                    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);

                    const float sx0 = img_x0 + (float)(sp.x_px + g.off_x) * st.zoom;
                    const float sy0 = img_y0 + (float)(sp.y_px + g.off_y) * st.zoom;
                    const float sx1 = sx0 + (float)g.w * st.zoom;
                    const float sy1 = sy0 + (float)g.h * st.zoom;

                    dl->AddImage((ImTextureID)(uintptr_t)spr_tex, ImVec2(sx0, sy0), ImVec2(sx1, sy1));

                    const bool is_hov = cursor_on_map &&
                                        mouse.x >= sx0 && mouse.x < sx1 &&
                                        mouse.y >= sy0 && mouse.y < sy1;
                    if (is_hov) {
                        hovered_sprites.push_back(&sp);
                        dl->AddRect(ImVec2(sx0 - 1.0f, sy0 - 1.0f), ImVec2(sx1 + 1.0f, sy1 + 1.0f),
                                    IM_COL32(255, 165, 195, 235), 2.0f, 0, 1.5f);
                    }
                }
            }

            // 1. Exit Tiles (Cyan-Blue transparent squares)
            if (st.show_exits) {
                for (const auto& ex : meta->exits) {
                    ImVec2 r0(img_x0 + (float)ex.x1 * tile_px, img_y0 + (float)ex.y1 * tile_px);
                    ImVec2 r1(img_x0 + (float)ex.x2 * tile_px, img_y0 + (float)ex.y2 * tile_px);
                    const bool is_hov = cursor_on_map &&
                                        mouse.x >= r0.x && mouse.x < r1.x &&
                                        mouse.y >= r0.y && mouse.y < r1.y;
                    if (is_hov) hovered_exits.push_back(&ex);

                    const ImU32 fill = is_hov ? IM_COL32(55, 210, 255, 165) : IM_COL32(40, 190, 255, 100);
                    const ImU32 bord = is_hov ? IM_COL32(190, 245, 255, 255) : IM_COL32(85, 220, 255, 220);
                    dl->AddRectFilled(r0, r1, fill, 2.0f);
                    dl->AddRect(r0, r1, bord, 2.0f, 0, is_hov ? 2.5f : 1.5f);
                }
            }

            // 2. Dog Sniffing Targets (Amber-Gold transparent squares)
            if (st.show_sniffs) {
                for (const auto& sp : meta->sniffs) {
                    ImVec2 r0(img_x0 + (float)sp.x1 * tile_px, img_y0 + (float)sp.y1 * tile_px);
                    ImVec2 r1(img_x0 + (float)sp.x2 * tile_px, img_y0 + (float)sp.y2 * tile_px);
                    const bool is_hov = cursor_on_map &&
                                        mouse.x >= r0.x && mouse.x < r1.x &&
                                        mouse.y >= r0.y && mouse.y < r1.y;
                    if (is_hov) hovered_sniffs.push_back(&sp);

                    const ImU32 fill = is_hov ? IM_COL32(255, 215, 65, 180) : IM_COL32(255, 195, 35, 115);
                    const ImU32 bord = is_hov ? IM_COL32(255, 250, 180, 255) : IM_COL32(255, 225, 85, 235);
                    dl->AddRectFilled(r0, r1, fill, 2.0f);
                    dl->AddRect(r0, r1, bord, 2.0f, 0, is_hov ? 2.5f : 1.5f);
                }
            }

            // 3. Gourds & Chests (Emerald Green transparent squares)
            if (st.show_gourds) {
                for (const auto& g : meta->gourds) {
                    ImVec2 r0(img_x0 + (float)g.x1 * tile_px, img_y0 + (float)g.y1 * tile_px);
                    ImVec2 r1(img_x0 + (float)g.x2 * tile_px, img_y0 + (float)g.y2 * tile_px);
                    const bool is_hov = cursor_on_map &&
                                        mouse.x >= r0.x && mouse.x < r1.x &&
                                        mouse.y >= r0.y && mouse.y < r1.y;
                    if (is_hov) hovered_gourds.push_back(&g);

                    const ImU32 fill = is_hov ? IM_COL32(85, 245, 145, 175) : IM_COL32(60, 220, 115, 110);
                    const ImU32 bord = is_hov ? IM_COL32(190, 255, 215, 255) : IM_COL32(105, 250, 155, 230);
                    dl->AddRectFilled(r0, r1, fill, 2.0f);
                    dl->AddRect(r0, r1, bord, 2.0f, 0, is_hov ? 2.5f : 1.5f);
                }
            }
        }

        dl->PopClipRect();

        // Click on an exit square to jump directly to its destination map
        if (clicked_no_drag && !hovered_exits.empty() && !hovered_exits[0]->dests.empty()) {
            jump_target_map = hovered_exits[0]->dests[0].target_map;
        }

        // Hover Popup Tooltip for Exits, Sniff Targets, Gourds, and Sprites
        if (!hovered_exits.empty() || !hovered_sniffs.empty() || !hovered_gourds.empty() || !hovered_sprites.empty()) {
            ImGui::BeginTooltip();
            bool need_sep = false;

            for (const MapSpriteSpawn* sp : hovered_sprites) {
                if (need_sep) ImGui::Separator();
                need_sep = true;
                ImGui::TextColored(ImVec4(1.0f, 0.58f, 0.72f, 1.0f), "NPC / Enemy / Boss");
                ImGui::Text("%s  (ID 0x%02X)", sp->name.c_str(), (unsigned)sp->entity_id);
                ImGui::TextDisabled("Spawn tile: (%.1f, %.1f)", sp->x_px / 16.0f, sp->y_px / 16.0f);
            }

            for (const MapExit* ex : hovered_exits) {
                if (need_sep) ImGui::Separator();
                need_sep = true;
                ImGui::TextColored(ImVec4(0.35f, 0.85f, 1.0f, 1.0f), "%s",
                                   ex->is_b_trigger ? "Door / Interact Exit" : "Exit / Room Transition");
                for (const auto& d : ex->dests) {
                    ImGui::Text("-> Map #%d (0x%02X): %s",
                                d.target_map, d.target_map, get_map_name(d.target_map));
                    ImGui::TextDisabled("   Spawn tile: (%d, %d)", d.spawn_tx, d.spawn_ty);
                }
                if (ex->x2 - ex->x1 == 1 && ex->y2 - ex->y1 == 1) {
                    ImGui::TextDisabled("Tile: (%d, %d)  |  Click to jump", ex->x1, ex->y1);
                } else {
                    ImGui::TextDisabled("Tiles: (%d, %d) - (%d, %d)  |  Click to jump",
                                        ex->x1, ex->y1, ex->x2 - 1, ex->y2 - 1);
                }
            }

            for (const MapSniffSpot* sp : hovered_sniffs) {
                if (need_sep) ImGui::Separator();
                need_sep = true;
                ImGui::TextColored(ImVec4(1.0f, 0.84f, 0.25f, 1.0f), "Dog Sniff Target");
                ImGui::Text("Treasure: %s", sp->item_name.c_str());
                ImGui::TextDisabled("Tile: (%d, %d)", sp->x1, sp->y1);
            }

            for (const MapGourd* g : hovered_gourds) {
                if (need_sep) ImGui::Separator();
                need_sep = true;
                ImGui::TextColored(ImVec4(0.40f, 0.95f, 0.58f, 1.0f), "Gourd / Treasure");
                ImGui::Text("Contents: %s", g->contents.c_str());
                ImGui::TextDisabled("Tile: (%d, %d)", g->x1, g->y1);
            }

            ImGui::EndTooltip();
        }
    } else {
        ImGui::SetCursorPos(ImVec2(px_s(16.0f), px_s(16.0f)));
        ImGui::TextDisabled("Unable to load %s", entry.full_path.c_str());
    }

    ImGui::EndChild();
    ImGui::PopStyleColor();

    // ── RIGHT: Controls, Map Info & Overlay Checkboxes ────────────────────────
    ImGui::SameLine(0.0f, gap);
    ImGui::BeginChild("##map_viewer_sidebar", ImVec2(sidebar_w, avail_h),
                      ImGuiChildFlags_Borders,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);

    // 1. Navigation: < Back | Next >
    const float nav_gap = px_s(6.0f);
    const float nav_w = (ImGui::GetContentRegionAvail().x - nav_gap) * 0.5f;
    const float nav_h = px_s(30.0f);
    if (ImGui::Button("<  Back", ImVec2(nav_w, nav_h))) {
        select_index(st.cur_idx - 1);
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Previous map (Left Arrow)");
    ImGui::SameLine(0.0f, nav_gap);
    if (ImGui::Button("Next  >", ImVec2(nav_w, nav_h))) {
        select_index(st.cur_idx + 1);
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Next map (Right Arrow)");

    // Quick Map Selector Combo
    ImGui::Spacing();
    char cur_preview[160];
    if (entry.map_id >= 0) {
        std::snprintf(cur_preview, sizeof(cur_preview), "#%03d - %s", entry.map_id, get_map_name(entry.map_id));
    } else {
        std::snprintf(cur_preview, sizeof(cur_preview), "Overworld (Mode 7)");
    }
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
    if (ImGui::BeginCombo("##map_jump_combo", cur_preview, ImGuiComboFlags_HeightLarge)) {
        for (int i = 0; i < (int)st.entries.size(); ++i) {
            const auto& e = st.entries[i];
            char item_lbl[180];
            if (e.map_id >= 0) {
                std::snprintf(item_lbl, sizeof(item_lbl), "#%03d (0x%02X) - %s",
                              e.map_id, e.map_id, get_map_name(e.map_id));
            } else {
                std::snprintf(item_lbl, sizeof(item_lbl), "Overworld (Mode 7)");
            }
            const bool sel = (i == st.cur_idx);
            if (ImGui::Selectable(item_lbl, sel)) {
                select_index(i);
            }
            if (sel) ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
    }

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    // 2. Map Info
    ImGui::TextColored(col_v(th.accent), "MAP INFO");
    ImGui::Spacing();
    if (entry.map_id >= 0) {
        ImGui::Text("Map #:  %d  (0x%02X)   [%d / %d]",
                    entry.map_id, entry.map_id, st.cur_idx + 1, (int)st.entries.size());
    } else {
        ImGui::Text("Map #:  Overworld   [%d / %d]", st.cur_idx + 1, (int)st.entries.size());
    }
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextColored(col_v(th.accent2), "%s", get_map_name(entry.map_id));
    ImGui::PopTextWrapPos();
    ImGui::TextDisabled("Region: %s", get_map_region(entry.map_id));
    if (st.tex.w > 0 && st.tex.h > 0) {
        ImGui::Text("Size:   %d x %d tiles", st.tex.w / 16, st.tex.h / 16);
        ImGui::TextDisabled("Pixels: %d x %d px  (%s)", st.tex.w, st.tex.h, entry.filename.c_str());
    }
    if (cursor_on_map) {
        ImGui::TextDisabled("Cursor: Tile (%d, %d)", hover_tx, hover_ty);
    } else {
        ImGui::TextDisabled("Cursor: --");
    }

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    // 3. Display Overlays (Checkboxes with color swatches)
    ImGui::TextColored(col_v(th.accent), "DISPLAY OVERLAYS");
    ImGui::TextDisabled("Visual only (PNGs are not modified)");
    ImGui::Spacing();

    auto overlay_checkbox = [&](const char* label, bool* val, ImU32 swatch_fill, ImU32 swatch_bord, int count) {
        const float sq = px_s(13.0f);
        ImGui::Checkbox(label, val);
        ImGui::SameLine();
        ImVec2 p = ImGui::GetCursorScreenPos();
        p.y += (ImGui::GetFrameHeight() - sq) * 0.5f;
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled(p, ImVec2(p.x + sq, p.y + sq), swatch_fill, 2.0f);
        dl->AddRect(p, ImVec2(p.x + sq, p.y + sq), swatch_bord, 2.0f, 0, 1.5f);
        ImGui::Dummy(ImVec2(sq, sq));
        if (count >= 0) {
            ImGui::SameLine();
            ImGui::TextDisabled("(%d)", count);
        }
    };

    const int n_exits   = meta ? (int)meta->exits.size()   : 0;
    const int n_sniffs  = meta ? (int)meta->sniffs.size()  : 0;
    const int n_gourds  = meta ? (int)meta->gourds.size()  : 0;
    const int n_sprites = meta ? (int)meta->sprites.size() : 0;

    overlay_checkbox("Exit Tiles", &st.show_exits,
                     IM_COL32(40, 190, 255, 130), IM_COL32(85, 220, 255, 255), n_exits);
    overlay_checkbox("Sniff Targets", &st.show_sniffs,
                     IM_COL32(255, 195, 35, 140), IM_COL32(255, 225, 85, 255), n_sniffs);
    overlay_checkbox("Gourds & Chests", &st.show_gourds,
                     IM_COL32(60, 220, 115, 135), IM_COL32(105, 250, 155, 255), n_gourds);
    overlay_checkbox("NPCs & Enemies", &st.show_sprites,
                     IM_COL32(255, 110, 145, 150), IM_COL32(255, 165, 195, 255), n_sprites);
    overlay_checkbox("Tile Grid (16x16)", &st.show_grid,
                     IM_COL32(255, 255, 255, 45), IM_COL32(255, 255, 255, 140), -1);

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    // 4. Zoom Controls
    ImGui::TextColored(col_v(th.accent), "VIEW  (%.0f%%)", st.zoom * 100.0f);
    ImGui::Spacing();
    const float zgap = px_s(6.0f);
    const float zw = std::floor((ImGui::GetContentRegionAvail().x - zgap * 3.0f) * 0.25f);
    const float zh = std::max(px_s(30.0f), ImGui::GetFrameHeight() + px_s(4.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(px_s(2.0f), px_s(4.0f)));
    ImGui::PushStyleVar(ImGuiStyleVar_ButtonTextAlign, ImVec2(0.5f, 0.5f));
    if (ImGui::Button("Fit", ImVec2(zw, zh))) {
        st.fit_mode = true;
        st.pan = ImVec2(0.0f, 0.0f);
    }
    ImGui::SameLine(0.0f, zgap);
    if (ImGui::Button("1:1", ImVec2(zw, zh))) {
        st.fit_mode = false;
        st.zoom = 1.0f;
        st.pan = ImVec2(0.0f, 0.0f);
    }
    ImGui::SameLine(0.0f, zgap);
    if (ImGui::Button("-", ImVec2(zw, zh))) {
        st.fit_mode = false;
        st.zoom = std::max(0.15f, st.zoom / 1.25f);
    }
    ImGui::SameLine(0.0f, zgap);
    if (ImGui::Button("+", ImVec2(zw, zh))) {
        st.fit_mode = false;
        st.zoom = std::min(8.0f, st.zoom * 1.25f);
    }
    ImGui::PopStyleVar(2);

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    // 5. Scrollable Exits & Sniff Summary for the current map
    const float close_h = px_s(30.0f);
    const float hint_h = ImGui::GetTextLineHeightWithSpacing();
    const float footer_h = hint_h + close_h + ImGui::GetStyle().ItemSpacing.y * 3.0f + px_s(4.0f);
    const float list_h = std::max(px_s(48.0f), ImGui::GetContentRegionAvail().y - footer_h);
    ImGui::BeginChild("##map_items_summary", ImVec2(0.0f, list_h), ImGuiChildFlags_None);
    if (meta && (!meta->exits.empty() || !meta->sniffs.empty() || !meta->gourds.empty() || !meta->sprites.empty())) {
        if (!meta->exits.empty()) {
            ImGui::TextColored(ImVec4(0.35f, 0.85f, 1.0f, 1.0f), "Exits (%d)", (int)meta->exits.size());
            // Deduplicate destination maps in the quick-jump list
            std::vector<int> seen_dests;
            for (const auto& ex : meta->exits) {
                for (const auto& d : ex.dests) {
                    if (std::find(seen_dests.begin(), seen_dests.end(), d.target_map) != seen_dests.end()) continue;
                    seen_dests.push_back(d.target_map);
                    char lbl[160];
                    std::snprintf(lbl, sizeof(lbl), "-> #%03d %s##ex_%d",
                                  d.target_map, get_map_name(d.target_map), d.target_map);
                    if (ImGui::Selectable(lbl)) {
                        jump_target_map = d.target_map;
                    }
                }
            }
            ImGui::Spacing();
        }
        if (!meta->sniffs.empty()) {
            ImGui::TextColored(ImVec4(1.0f, 0.84f, 0.25f, 1.0f), "Sniff Targets (%d)", (int)meta->sniffs.size());
            // Group identical ingredients with counts for a clean overview
            std::vector<std::pair<std::string, int>> grouped;
            for (const auto& sp : meta->sniffs) {
                bool found = false;
                for (auto& kv : grouped) {
                    if (kv.first == sp.item_name) { kv.second++; found = true; break; }
                }
                if (!found) grouped.push_back({sp.item_name, 1});
            }
            for (const auto& kv : grouped) {
                if (kv.second > 1) {
                    ImGui::BulletText("%s x%d", kv.first.c_str(), kv.second);
                } else {
                    ImGui::BulletText("%s", kv.first.c_str());
                }
            }
            ImGui::Spacing();
        }
        if (!meta->gourds.empty()) {
            ImGui::TextColored(ImVec4(0.40f, 0.95f, 0.58f, 1.0f), "Gourds & Chests (%d)", (int)meta->gourds.size());
            for (const auto& g : meta->gourds) {
                ImGui::BulletText("%s", g.contents.c_str());
            }
            ImGui::Spacing();
        }
        if (!meta->sprites.empty()) {
            ImGui::TextColored(ImVec4(1.0f, 0.58f, 0.72f, 1.0f), "NPCs & Enemies (%d)", (int)meta->sprites.size());
            std::vector<std::pair<std::string, int>> grouped;
            for (const auto& sp : meta->sprites) {
                bool found = false;
                for (auto& kv : grouped) {
                    if (kv.first == sp.name) { kv.second++; found = true; break; }
                }
                if (!found) grouped.push_back({sp.name, 1});
            }
            for (const auto& kv : grouped) {
                if (kv.second > 1) {
                    ImGui::BulletText("%s x%d", kv.first.c_str(), kv.second);
                } else {
                    ImGui::BulletText("%s", kv.first.c_str());
                }
            }
        }
    } else if (entry.map_id < 0) {
        ImGui::TextDisabled("Mode 7 Windwalker Overworld map.");
    } else {
        ImGui::TextDisabled("No exits, sniff targets, gourds, or sprites on this map.");
    }
    ImGui::EndChild();

    // Footer controls hint & Close button
    ImGui::Separator();
    {
        const char* hint = "Arrows: Prev/Next  |  Wheel: Zoom  |  Drag: Pan";
        float hw = ImGui::CalcTextSize(hint).x;
        float aw = ImGui::GetContentRegionAvail().x;
        if (hw < aw) {
            ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (aw - hw) * 0.5f);
        }
        ImGui::TextDisabled("%s", hint);
    }
    if (ImGui::Button("Close", ImVec2(ImGui::GetContentRegionAvail().x, close_h))) {
        st.close_requested = true;
    }

    ImGui::EndChild();

    // Handle exit click jump after drawing this frame
    if (jump_target_map >= 0) {
        jump_to_map_id(jump_target_map);
    }

    ImGui::End();
    (void)m;
}

inline void render_native_window(LauncherPlatform* p, LauncherModel* m,
                                 const LauncherTheme& th, const char* font_path) {
    ViewerState& st = state();
    if (st.open_req) {
        st.open_req = false;
        if (!open_native_window(p, th, font_path)) {
            return;
        }
    }
    if (st.close_requested) {
        close_native_window(p);
        return;
    }
    if (!st.win || !st.gl || !st.ctx) return;

    ImGuiContext* prev_ctx = ImGui::GetCurrentContext();
    SDL_GL_MakeCurrent(st.win, st.gl);
    ImGui::SetCurrentContext(st.ctx);

    ImGui_ImplOpenGL3_NewFrame();
#if defined(LNG_SDL3)
    ImGui_ImplSDL3_NewFrame();
#else
    ImGui_ImplSDL2_NewFrame();
#endif
    ImGui::NewFrame();

    draw_viewer_contents(m, th, 1.0f);

    ImGui::Render();
    int fb_w = 0, fb_h = 0;
#if defined(LNG_SDL3)
    SDL_GetWindowSizeInPixels(st.win, &fb_w, &fb_h);
#else
    SDL_GL_GetDrawableSize(st.win, &fb_w, &fb_h);
#endif
    glViewport(0, 0, fb_w, fb_h);
    glClearColor(th.background.r, th.background.g, th.background.b, th.background.a);
    glClear(GL_COLOR_BUFFER_BIT);
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    SDL_GL_SwapWindow(st.win);

    ImGui::SetCurrentContext(prev_ctx);
    if (p && p->window && p->gl) {
        SDL_GL_MakeCurrent(p->window, p->gl);
    }

    if (st.close_requested) {
        close_native_window(p);
    }
}

inline void shutdown(LauncherPlatform* p = nullptr) {
    close_native_window(p);
}

} // namespace soe_map_viewer
