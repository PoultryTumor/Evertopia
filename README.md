# Secret of Evermore PC — Native Recompilation (`Evertopia`)

A native PC static recompilation port of **Secret of Evermore** (SNES, USA), built on [snesrecomp](https://github.com/RetroPortingToolKit/snesrecomp) and [recomp-ui](https://github.com/RetroPortingToolKit/recomp-ui).

> **Legal Notice:** You must legally own a copy of *Secret of Evermore* (USA). **No ROM data, copyrighted game code, or assets are distributed** in this repository or in any release package. Recompiled game C sources are generated locally on your machine from your own verified ROM dump.
<p align="center">
  <img width="220" alt="Screenshot 2026-12-21 22-37-39 000" src="https://github.com/user-attachments/assets/38f5f0e4-b4c7-4ca6-b86f-840cc3b9c773" />
  <img width="220" alt="Screenshot from 2026-12-12 15-15-27" src="https://github.com/user-attachments/assets/6fb6b782-e98c-4c0a-b84d-f88227556920" />
  <img width="220" alt="Screenshot from 2026-12-11 21-54-08" src="https://github.com/user-attachments/assets/8aaa8bb1-090f-4bc1-9b85-5935a36b1e83" />
  <img width="220" alt="Screenshot 2026-12-21 22-51-21 750" src="https://github.com/user-attachments/assets/ac8d3c34-d0f8-4f02-9eb0-0c71a6e70b5f" />
  <img width="220" alt="Screenshot 2026-12-21 22-46-18 902" src="https://github.com/user-attachments/assets/8dd4ad8f-ac42-4b9d-aa09-2129f7bae310" />
  <img width="220" alt="Screenshot 2026-12-21 22-33-10 905" src="https://github.com/user-attachments/assets/06e4359b-3c1c-4ca5-82fe-3cf802fd30b1" />
  <img width="220" alt="Screenshot 2026-12-21 22-43-50 184" src="https://github.com/user-attachments/assets/0b0045aa-64f0-400b-95f9-c590399ac4d6" />
  <img width="220" alt="Screenshot 2026-12-21 22-36-20 838" src="https://github.com/user-attachments/assets/c83326b5-4f12-404e-bf72-de079aeb079f" />
</p>


---

## What's New

> **QuiverLauncher & Linux First-Run Tips:** On first launch (manually or via **QuiverLauncher**), Evertopia runs a one-time **Generate & rebuild** step using your legally owned *Secret of Evermore* (USA) ROM to generate and compile the game locally. Most regular Linux desktop installs ship runtime graphics/audio libraries without the `-dev` headers needed to build SDL3 from source—if CMake reports missing X11/Wayland libraries, install them once and retry:
> - **Ubuntu / Linux Mint / Debian:** `sudo apt install libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxfixes-dev libxi-dev libxss-dev libxtst-dev libgl-dev libasound2-dev libpulse-dev` *(or `sudo apt install libsdl3-dev` if available)*
> - **Fedora:** `sudo dnf install libX11-devel libXext-devel libXrandr-devel libXcursor-devel libXfixes-devel libXi-devel libXScrnSaver-devel libXtst-devel mesa-libGL-devel alsa-lib-devel pulseaudio-libs-devel` *(or `SDL3-devel`)*
> - **Arch / SteamOS:** `sudo pacman -S libx11 libxext libxrandr libxcursor libxfixes libxi libxss libxtst mesa alsa-lib libpulse` *(or `sdl3`)*
>
> If a previous configure failed before installing those packages, delete the stale `build/` folder inside your Evertopia/QuiverLauncher app directory (e.g. `rm -rf ~/.local/share/com.quiverlauncher.app/apps/SecretOfEvermore-Evertopia/build`) and click **Generate & rebuild...** again.

### v1.3.5
- **NPC, Monster & Boss Spawn Sprites in the Map Viewer (`soe_map_viewer.hpp`):**
  - The launcher **Map Viewer** now renders NPCs, monsters, and bosses directly on every map at their exact spawn coordinates and **1:1 map pixel scale**, pulled straight from the verified *Secret of Evermore* ROM without modifying any extracted map PNGs.
  - Decodes each entity's real-hardware spawn animation frame (`$8E:B55A` -> `$CE:` entity definitions, `$90:` dual 15-color palettes, `$C4:` / `$90:80E2` Animation VM with real-hardware initial South facing, `$CC:`/`$CF:` primary + shadow metasprites, and 4bpp 8×8 `$D8:0000` / 16×16 `$EC:0000` tiles) across both map enter scripts (`$92:801B`) and trigger-spawned boss encounters.
  - Added an **NPCs & Enemies** checkbox in **DISPLAY OVERLAYS** to toggle sprite visibility on/off, hover outlines and tooltips displaying each entity's ROM name, ID, and spawn tile, and a grouped **NPCs & Enemies** count summary in the sidebar.

### v1.3.4
- **Interactive Centered Dialog Theme & Frame Picker (`Settings → Game → Dialog Box Theme`):**
  - Clicking or pressing **A** on **Dialog Box Theme** now opens a centered, full-screen dimmed modal dialog box styled with your active ornate ROM border frame and live-previewing all 13 themes (`Omnitopia (Blue)` through `Original (SNES)`) as you navigate with D-Pad / Left Stick / Arrow keys / Mouse hover.
  - Pressing **Left / Right** inside the Theme Picker cycles through all 11 in-game ornate dialog frames (`1/11`–`11/11`), updating `$7E:0B17` and uploading border tiles/palettes live just like the in-game Ring Menu's Window Prefs so your chosen frame persists naturally in saves and save states.
  - Fixed load-state thumbnail overlay z-order so thumbnails stay cleanly underneath the dimmed backdrop and modal picker windows in both standard and HD UI modes.
- **Unified Centered Option Picker for All Multi-Choice Settings:**
  - Replaced inline cycling on all 3+ option settings across **Video** (*Widescreen Aspect Ratio*, *Display Aspect Mode*, *Window Scaling*, *VSync*, *CRT Emulation Preset*), **Audio** (*Soundtrack Pack* when 3+ packs exist, *Audio Sample Rate*, *Audio Buffer Size*), **CRT** (*Preset*, *Scanline Density*, *Scanline Opacity*, *Phosphor Shadow Mask*, *Luminance Boost*, *CRT Tube Vignette*), and **Bloom** (*Preset*, *Glow Intensity*, *Luminance Glow Cutoff*, *Blur Radius*, *Blending Mode*, *Color Tint*) with a centered modal picker styled with your active dialog theme and ornate frame, while keeping all 2-option settings as quick inline **A**-button toggles.
- **UI Polish & Background Dimming:**
  - Simplified **Status Bar HUD Position** values to **`Widescreen`** and **`Original`**.
  - Added a smooth full-screen background dim behind the **Debug Menu** stack (fading in/out with the slide animation).
  - Fixed the **Help** tab bottom border overlap in compact menu font by replacing the dashed text rule with a 1px themed divider and aligning the box cleanly above the footer separator.
- **Desktop Platforms Updated (`v1.3.4`):** Rebuilt and published Linux x64 and Windows x64 Setup Packs.

### v1.3.3
- Fixes

### v1.3.2
- **Issues with QuiverLauncher & Linux Setup Pack Fixed (Issue #11):**
  - Rebuilt the Linux x64 Setup Pack with **both OpenGL GLX and EGL** enabled in SDL3 and added an automatic `SDL_HINT_VIDEO_FORCE_EGL` fallback in `recomp-ui/src/common/launcher_platform_sdl3.c`, fixing the bug where the launcher failed to open on Linux X11/XWayland and fell through to the *"This is a setup build with no recompiled game code"* popup.
  - Verified and fixed Setup Pack packaging so `src/soe_cyrillic_font.h`, `Languages/`, and `mods/` are cleanly included in the release archives, resolving the `'soe_cyrillic_font.h' file not found` compile error during **Generate & rebuild** in QuiverLauncher and standalone Linux installs.
- **4 New Glass Dialog & Menu Color Themes (with Dark Inverted Font for White Glass):**
  - Added **Blossom (Pink)** (vibrant rose-pink), **Glacier (Cyan)** (bright icy cyan), **Obsidian (Black)** (smoked black glass), and **Pearl (White)** (frosted white glass) immediately after `Ivor Tower (Slate)` and before the legacy SNES patterns across **Settings → Game → Dialog Box Theme**, in-game **Window Prefs**, and all 8 `Languages/*.txt` localization files.
  - Added dynamic **dark/inverted ROM font rendering** for `Pearl (White)` across in-game Mode-1 BG3 dialog boxes (`SoeRenderProgrammaticDialogs`), the slide-out Settings menu, startup hint tabs, Debug Tools, confirmation modals, and toasts (`DrawSmallText` + light-glass UI palette), rendering crisp dark charcoal ink with a subtle white bevel highlight while keeping ornate ROM frame borders untouched.
- **Desktop Platforms Updated (`v1.3.2`):** Rebuilt and published Linux x64 and Windows x64 Setup Packs (ready for both QuiverLauncher and standalone installs).

### v1.3.1
- **4 New Glass Dialog & Menu Color Themes (with Dark Inverted Font for White Glass):**
  - Added **Blossom (Pink)** (vibrant rose-pink), **Glacier (Cyan)** (bright icy cyan), **Obsidian (Black)** (smoked black glass), and **Pearl (White)** (frosted white glass) immediately after `Ivor Tower (Slate)` and before the legacy SNES patterns across **Settings → Game → Dialog Box Theme**, in-game **Window Prefs**, and all 8 `Languages/*.txt` localization files.
  - Added dynamic **dark/inverted ROM font rendering** for `Pearl (White)` across both in-game Mode-1 BG3 dialog boxes (`SoeRenderProgrammaticDialogs`) and the slide-out Settings menu, startup hint tabs, Debug Tools, confirmation modals, and toasts (`DrawSmallText` + light-glass UI palette), rendering crisp dark charcoal ink with a subtle white bevel highlight while keeping ornate ROM frame borders untouched.
- **Linux Setup Pack Packaging Fix (Issue #11):**
  - Rebuilt the Linux x64 Setup Pack from a clean committed source tree so `src/soe_cyrillic_font.h` (and `Languages/`) are properly included in the release archive, fixing the `'soe_cyrillic_font.h' file not found` compile error during "Generate & rebuild" (including via QuiverLauncher).
- **Desktop Platforms Updated (`v1.3.1`):** Rebuilt and published Linux x64 Setup Pack.

### v1.3.0
- **Multi-Language Support (8 Languages) & Launcher Language Selector:**
  - Added a **Language** dropdown button directly under (and aligned with) **SPC Jukebox** in the launcher top bar (`launcher_imgui.cpp`), immediately switching all launcher and in-game UI text on click and saving the selection to `Configs/language.cfg` for startup loading.
  - Externalized all 638 launcher and in-game slide-out menu strings into human-editable UTF-8 language files inside the `Languages/` folder (staged automatically beside the executable): **English** (default), **Русский (Russian)**, **Español (Spanish)**, **Deutsch (German)**, **Français (French)**, **Português (Portuguese)**, **Italiano (Italian)**, and **Polski (Polish)**.
- **Full Cyrillic & European Diacritic Font Support (Launcher & In-Game Menu):**
  - Bundled `NotoSans-Regular.ttf` in the launcher (`recomp-ui`) with merged Cyrillic and Latin Extended-A/B glyph ranges, fixed UTF-8 codepoint stepping in tracked section headers (`eyebrow_tracked`), and made ROM metadata & Save row columns auto-size to translated labels.
  - Added UTF-8 decoding and a matching proportional 6×8 bitmap font (`soe_cyrillic_font.h`) with 1px drop shadows and HD UI mirroring to the in-game slide-out menu (`slide_menu.c`), rendering Cyrillic and European accented characters crisply across all menu tabs, presets, descriptions, debug tools, jukebox, warp, and help screens.
- **Desktop Platforms Updated (`v1.3.0`):** Rebuilt and published Linux x64 and Windows x64 Setup Packs (including `Languages/`).
<img width="550" height="542" alt="languages" src="https://github.com/user-attachments/assets/f8474529-557a-413c-ac83-357524e2c1fc" />

If anyone wants another language added for Evertopia, add it as an Issue and I'll see if I can get it in for you.



### v1.2.4
- **Standalone Pop-Out Map Viewer Window:**
  - Upgraded the launcher **Map Viewer** (`soe_map_viewer.hpp`) from an in-launcher modal into its own dedicated, resizable native OS window with an independent OpenGL/ImGui context (`"Evertopia Map Viewer"`), opening at double the launcher size (automatically clamped to fit your monitor) so maps have full breathing room while leaving the launcher independent.
  - Polished the Map Viewer sidebar (`345px` wide): fixed `Fit` / `1:1` / `-` / `+` button sizing and alignment, centered the keyboard/mouse hint above `Close`, and removed the redundant outer sidebar scrollbar so only the inner exits/sniff/gourds list scrolls when needed.
- **Locked Default Launcher Window Geometry:**
  - Locked the launcher window to its clean `918 × 876` default geometry (non-resizable) across SDL3 and SDL2.
- **Desktop Platforms Updated (`v1.2.4`):** Rebuilt and published Linux x64 and Windows x64 Setup Packs.

### v1.2.3
- **Interactive Launcher Map Viewer (`Extract/MAPS/*.png`):**
  - Added a **Map Viewer** icon button right beside the folder icon next to **Extract Maps to (.PNG)** in the launcher (`soe_map_viewer.hpp`). Opens a dedicated Map Viewer window (prompting to extract maps first if `Extract/MAPS/` is empty).
  - Browse all extracted maps (plus the Mode 7 overworld) with `< Back` / `Next >` buttons, **Left / Right arrow keys**, or the quick-jump map selector, with zoom (`Fit`, `1:1`, scroll wheel) and click-drag panning.
  - Displays Map `#` (dec/hex), Map Name (with `Configs/map_names.txt` support), Region/Era, Map Size (in 16×16 tiles and pixels), live cursor tile coordinates, and a sidebar summary of exits, sniff targets, and gourds.
  - Includes display-only colored transparent overlay checkboxes (never modifying the extracted `.png` files): **Exit Tiles** (cyan, parsed from ROM `Opcode 0x22` step-on & door triggers), **Sniff Targets** (gold, all 592 dog sniffing spots parsed from ROM `A3 39` triggers with exact ingredient names), **Gourds & Chests** (emerald, `A3 3A` treasures & currency), and an optional **16×16 Tile Grid**.
  - Hovering any colored overlay square pops up the destination room/spawn tile (clicking an exit jumps directly to that map) or the buried sniff ingredient / gourd treasure.
- **Launcher SFX Jukebox (`Extract/SFX/*.wav`):**
  - Added an **SFX Jukebox** button immediately to the right of **SPC Jukebox** in the launcher top bar, backed by an independent SDL3/SDL2 WAV player (`RecompLauncherSfxPlayer` in `spc_jukebox.c`) so sound effects can be previewed cleanly alongside or independently of SPC music.
  - Matches the **SPC Jukebox** layout and controls: status header (`Playing` / `Paused` / `Stopped`), `|<` / `Play` (`Pause` / `Resume`) / `Stop` / `>|` transport buttons, `0–100%` volume slider, scrollable SFX list (`sfx_00`..`sfx_45`), smooth fadeout on game launch, and clean shutdown on exit.
- **Empty-Folder Extraction Prompts for SFX & SPC Jukeboxes:**
  - Clicking **SFX Jukebox** or **SPC Jukebox** now re-scans `Extract/SFX/` or `Extract/SPC/` live. If the folder is empty, a modal dialog informs the user that files must be extracted first before playback, with **Extract** highlighted and focused on the left and **Cancel** on the right, automatically opening the jukebox once extraction completes.
- **Visible App Version in Help Tab & Launcher Titlebar:**
  - Added dynamic `Evertopia - v<VERSION>` (`SNES_GAME_VERSION`) display to the in-game **Help** tab (both compact and full-size menu fonts in `slide_menu.c`) and the launcher window titlebar (`main.c`).
- **All Platforms Updated (`v1.2.3`):** Rebuilt and published Linux x64 Setup Pack, Android arm64 APK (`versionCode 10203`), and Windows x64 Setup Pack.

### v1.2.2
- **Fixed Black Screen After Mode 7 Debug Flight Landing & Cutscenes:**
  - Appended native room-reload (`Opcode 0x22`) + fade-in (`Opcode 0x26`) to the Mode 7 Scenes debug launcher (`LaunchMode7Scene()` in `slide_menu.c`) inside `$81:98E8..$81:98FF`, and added a post-`$80:BC00` hook (`SoeMode7SceneReturnHook()` at `$8C:E6B4`) with `[Warp Monitor]` armed.
  - **Windwalker Flight (`$01`) & Windwalker First Fly (`$05`)** now dynamically read your chosen landing zone (`$7E:237D`) and warp cleanly to the matching Fire Pit (`0x36` Prehistoria Fire Pit, `0x04` Bugmuck, `0x3A` Nobilia Fire Pit, or `0x39` Tinker's Fire Pit) with full VRAM/palette reload and fade-in.
  - **Non-interactive Mode 7 cutscenes** (`Escape Pod / Volcano`, `Intro Pod Crash`, and all four `Rocket -> ...` scenes) now cleanly reload and return you to the exact map and tile position you launched them from instead of stranding you on a black screen with music.
- **Ring Menu Windwalker Lands at Chosen Fire Pit:**
  - Added `SoeRingWindwalkerReturnHook()` at `$8E:98BC` so landing from the **Unlock Windwalker** Ring Menu command warps directly to the Fire Pit you landed on (`$7E:237D`) instead of dumping you back in the departure room.
- **Removed Mode 7 Debug Warning Modal:**
  - Removed the one-time "Testing Only" warning dialog from `Unlock Windwalker` and `Mode 7 Scenes` now that Mode 7 launches and landings transition cleanly.
- **All Platforms Updated (`v1.2.2`):** Rebuilt and published Linux x64 Setup Pack, Android arm64 APK (`versionCode 10202`), and Windows x64 Setup Pack.

### v1.2.1
- **Mode 7 Overworld PNG Map Exporter (Clean & Landing Zones Overlay):**
  - Extended `SoeExportCurrentMap()` and `SoeExportAllMaps()` (`--export-maps`) to render the flat 1024×1024 Mode 7 Windwalker overworld directly from VRAM (`$0000..$3FFF` low-byte 128×128 tilemap + high-byte 8bpp tile graphics) using the active 256-color CGRAM palette.
  - Extracting maps now exports **both** the clean overworld (`Extract/MAPS/overworld.png`) and an annotated landing-zone map (`Extract/MAPS/overworld_landing_zones.png`) reading the ROM landing table (`$80:E061`) and Windwalker landing script (`0x12DB82..0x12DBFC`), with semi-transparent yellow circles for active landing zones, orange for the duplicate/unused Volcano zone, and crisp `ID: 0xXX (X, Y)` spawn labels.
  - Added `--export-overworld` CLI flag to export both `overworld.png` and `overworld_landing_zones.png` directly.
- **Debug Tools → Mode 7 Scenes Pop-Out Launcher & One-Time Testing Warning:**
  - Added a **Mode 7 Scenes [A] >** pop-out window (to the left of Debug Tools, matching the Jukebox layout) allowing one-click / gamepad / keyboard launch of all 8 ROM Mode 7 scenes (`$0E70 = 01, 02, 04, 05, 14, 15, 16, 17`: Windwalker Flight, Escape Pod / Volcano, Intro Pod Crash, Windwalker First Fly, and Rocket Prehistoria / Antiqua / Gothica / Ending cutscenes).
  - Added a one-time **"Testing Only"** warning modal before using Mode 7 debug options (`Unlock Windwalker` and `Mode 7 Scenes`) advising against use during normal gameplay; accepting `[ Continue ]` persists `mode7_debug_warn_accepted` in `Configs/soe_debug.cfg` so it is only shown once.
- **Automatic Widescreen for All Mode 7 Scenes:**
  - Mode 7 frames (`is_mode7`) now automatically render in widescreen with horizon extension whenever Original (SNES) mode is off, even when triggered from a pillarboxed host map.

### v1.2.0
- **HD Mode 7 Supersampled Affine Renderer & Settings Toggle:**
  - Added an **HD Mode 7** toggle in **Settings → Video** (`On` by default, persisted in `Configs/video_config.json`), rendering Mode 7 ground/world-map planes at native HD resolution (`Mode7Scale = 16`) with per-scanline HDMA interpolation and crisp texel sampling, while **Original (SNES)** mode forces `HD Mode 7` off (`Off (Orig)`) for authentic 256×224 output.
  - Fixed frosted-glass UI overlay compositing (`SoeComposeHdOverlay`) and 4:3 pillarbox bounds when GPU HD Mode 7 is active, as well as `menu_paused` 1:1 presentation pacing.
- **Mode 7 Flight Stability, Widescreen Horizon & Mode 2 Cloud Fixes:**
  - **Vertical Flight Jitter Fix:** Separated pre-HDMA vs. post-HDMA raster replay ordering in `ppu.c` and `beam_frame_driver.c` so 16-bit `$210E` writes across scanline boundaries no longer collide with Mode 7 HDMA channels, eliminating vertical jumping during Windwalker flight.
  - **Smooth Widescreen Horizon Extension (`Map 53` / `54`):** Added `SoeBuildMode7HorizonExtras()` and `PpuGetLastM7StartLine()` to fit and extend the curved 4-row horizon-haze OAM strip (`slots 56..119`) smoothly into widescreen margins across banking/turning angles, with `0x7E91` sky-cap fill preventing exposed Mode 7 seams below the sky split.
  - **Mode 2 OPT Cloud-Strip & Widescreen Edge Fix:** Fixed `PpuDrawBackground_4bpp_opt()` (`opt_vscroll = ppu->vScroll[2]`) so `BG3VOFS = 0` no longer underflows into garbage VRAM row 31 (eliminating scrambled vertical cloud strips while turning), and clamped widescreen OPT column lookups to prevent side-margin cloud cliffs.
  - **Widescreen Map Defaults (`Configs/map_pillarbox.json`):** Enabled widescreen (`1`) for Mode 7 flight maps `53` and `70`.
- **Debug Windwalker Unlock & Save-State Confirmation Dialog:**
  - Added **`Unlock Windwalker`** to **Settings → Debug Tools** to toggle the Action/Command Ring Windwalker icon on demand.
  - Added a **Yes/No confirmation dialog** (`SAVE STATE?` — defaulting to **NO**) for menu-initiated save-state actions across both the **SAVE STATE** (`Save State Slot 1`–`3`) rows and the 3 **LOAD STATE** preview cards (with clickable **`[ Save ]`** buttons), while preserving instant loading and instant keyboard/gamepad hotkeys (`F5`–`F7`), plus fixed `Esc` modal dismissal in `SlideMenuEventFilter()`.

### v1.1.7
- **Customizable Menu & Debug Overlay Hotkeys (Issue #9):**
  - Added full gamepad and keyboard hotkey customization in **Settings → Input** (`Menu Hotkey (Pad)`, `Debug Hotkey (Pad)`, `Menu Hotkey (Key)`, `Debug Hotkey (Key)`, and `[ Reset Hotkeys to Default ]`), persisted in `Configs/input_config.json` (`SoeLoadInputConfig()` / `SoeSaveInputConfig()` / `SoeResetInputHotkeysToDefault()`).
  - Supports cycling presets (`LT`, `RT`, `LB`, `RB`, `L3`, `R3`, `Share`, `Touch`, paddles `L4`/`R4`/`L5`/`R5`, 2-button combos such as `LB+RB`, `LT+RT`, `L3+R3`, `Back+LB`, `Back+RB`, `Back+Start`, `Back`, `Start`, `None`, plus keyboard presets) and interactive press-to-capture (`Y` on pad / `C` on key) so triggers (`LT`/`RT`) stay completely free for SNES `L`/`R` gameplay bindings.
  - **Automatic Pager Conflict Avoidance:** When `LB` or `RB` is bound to Menu or Debug, `GetActivePadPagerMode()` automatically shifts in-menu tab switching and Warp/Jukebox/KeyTrade `+/-10` stepping from `LB/RB` to `LT/RT` (or `[`/`]`).
- **Dynamic Startup Hint Tabs & UI Prompts:**
  - Updated the startup Menu/Debug hint tabs (`GetStartupHintTabsLayout()`) and all menu headers, footers, **Input** summary box, **Help** tab, and Warp footer text to read and display the currently configured bindings dynamically and resize click hit-tests cleanly across compact (`6px`) and full (`8px`) menu fonts.
- **All Platforms Updated (`v1.1.7`):** Rebuilt and published Linux x64 Setup Pack, Android arm64 APK (`versionCode 10107`), and Windows x64 Setup Pack.

### v1.1.6
- **Fixed Glass Dialog Icon / Currency Glyph Glitch:**
  - Fixed the original blue SNES window pattern leaking behind currency and icon glyphs (such as `Talons`, `Jewels`, `Gold Coins`, and `Credits` in shop and ingredient dialogs) instead of continuing the active colored Glass dialog background.
  - Added border-enclosed BG3 `0x23FF` hole flood-fill (`SoePromoteEnclosedDialogHoles()`) inside `SoeRenderProgrammaticDialogs()` so Glass bounds and translucent gradients extend seamlessly across transparent icon cutouts all the way to the right frame border.
  - Added priority-3 dialog-hole OAM classification (`SoeScanDialogHoleSprites()`, `DrawDialogHoleForegroundSprites()`) in `SoeCapturePostSimState()`: suppresses 2bpp OAM window-pattern background sprites matching BG3 `cgram[1..3]` and renders foreground OAM glyphs crisply above Glass and below BG3 borders/text across both 60 Hz PPU rendering and high-refresh `RenderInterpolatedSprites()` (while leaving `Original (SNES)` mode untouched).
- **Shared Sprite & BG3 Coordinate Helpers:** Unified OAM slot/tile/palette decoders (`SoeBuildObjPalette()`, `SoeGetDecodedSpriteTex()`, `SoeReadOamSlot()`, `SoeBg3MapRowOffset()`, `SoeBg3MapEntry()`, `SoeSpriteTileRow()`) across dialog rendering and sprite interpolation, and cleared dialog OAM masks on save-state load (`SoeLoadStateSlot()`).
- **All Platforms Updated (`v1.1.6`):** Rebuilt and published Linux x64 Setup Pack, Android arm64 APK (`versionCode 10106`), and Windows x64 Setup Pack.

### v1.1.5
- **Save-State Preview Screenshots & Load State Card Grid:**
  - Saving a state (via `F5`–`F7` hotkeys or **Settings → Game → SAVE STATE**) now automatically saves a clean, scanline-free `.png` screenshot beside the save file (`saves/evermore.state1.png`–`.state3.png`) immediately after gameplay/widescreen rendering — even when CRT/Bloom shaders or the slide-out Settings menu are open.
  - Replaced the **Settings → Game → LOAD STATE** rows with **3 side-by-side preview cards** showing each saved slot's screenshot at crisp native display resolution via an expanded 4-slot scissored native overlay pipeline across SDL3 and OpenGL (`SnesNativeOverlay` / `get_native_overlays`, with an area-averaged CPU thumbnail fallback).
  - Supports proper aspect-ratio fitting (`4:3`, `16:9`, `21:9`), theme-tinted selection borders, Left/Right D-pad/keyboard and mouse card navigation, seamless top-edge scroll clipping, `[Ready]` / `[Empty]` status badges, `Empty Slot` / `No Preview` states, and tuned card layouts across both Compact (`6px`) and Full Size (`8px`) menu fonts.
- **More Translucent Menus & Darker Blue Debug Checkboxes:**
  - Lowered the slide-out Settings frosted glass background opacity by 15% and increased **Debug Tools** transparency so more of the game stays visible behind open menus.
  - Updated **Debug Tools** checkbox outlines and checkmarks (`[ ]` / `X`) to a darker, deeper blue while keeping label text bright and readable.
- **All Platforms Updated (`v1.1.5`):** Rebuilt and published Linux x64 Setup Pack, Android arm64 APK (`versionCode 10105`), and Windows x64 Setup Pack.

### v1.1.4
- **Double EXP (2x) Cheat Added to Debug/Cheat Menu:**
  - Added a toggleable **Double EXP (2x)** checkbox to the in-game **Debug Tools** cheat menu (`F2` / `RT`), awarding 2x experience to both the Boy and the Dog while enabled and cleanly reverting to normal 1x EXP when unchecked (persisted in `Configs/soe_debug.cfg`).
- **Menu & Launcher Polish:**
  - Refined the Debug Tools and Launcher UI, including blue-green checkboxes in Debug Tools, a cleaner debug header without the redundant in-window map ID line, user-friendly disconnected controller text (`No controller connected`) instead of raw GUID hex, and consistent parenthesized extractor labels (`(.PNG)`, `(.MP3)`, `(.WAV)`).
- **All Platforms Updated (`v1.1.4`):** Rebuilt and published Linux x64 Setup Pack, Android arm64 APK (`versionCode 10104`), and Windows x64 Setup Pack.

### v1.1.3
- **Custom Soundtrack Setup Pack Detection & Subfolder Auto-Selection Fix (Issues #8 & #5):**
  - Fixed rebuilt Setup Pack executables running out of `<ProjectRoot>/build/` (or multi-config `<ProjectRoot>/build/<Config>/`) ignoring `<ProjectRoot>/soundtracks/` and `<ProjectRoot>/Configs/soe_audio.cfg` after CWD anchoring, which previously created a stray empty `build/soundtracks/` folder and reported `0 packs, 0 active tracks`.
  - Automatically resolves and merges both `<ProjectRoot>/soundtracks/` and optional `build/soundtracks/`, auto-activates the first populated subfolder pack on startup/rescan when `Default` has `0` loose tracks (while preserving explicit `Original (SPC)` or user-chosen packs), rescans newly added packs when entering the game after the launcher, and counts non-empty `Default` packs accurately in **Rescan Soundtrack Packs**.
  - Raised internal path/pack name limits (`SOE_CM_PATH_MAX=1024`, `SOE_CM_NAME_MAX=256`), removed truncating path joins, and normalized Windows `FindFirstFileA` / POSIX directory separators cleanly.
- **Updated Custom Soundtrack Docs, Aliases & Tracklist Notes:**
  - Clarified `TRACKLIST.txt` and `README.md` so Title Screen (`00 / 0x00 Machinery`), attract gameplay (`36 / 0x24 Staff Roll`), and File Select Menu & Name Entry (`21 / 0x15`, single retail ROM slot also listed as `Menu` on SNESmusic.org) are crystal clear, and added `File Select Menu` / `File Select` filename matching aliases.
- **All Platforms Updated (`v1.1.3`):** Rebuilt and published Linux x64 Setup Pack, Android arm64 APK (`versionCode 10103`), and Windows x64 Setup Pack.

### v1.1.2
- **macOS Auto Renderer Startup Fix (PR #4 by [@Morales5T](https://github.com/Morales5T)):**
  - Fixed startup failure on macOS SDL3 builds (such as Apple Silicon) when `[Graphics] Renderer = auto` is active and no Vulkan portability library is installed (`Failed to load Vulkan Portability library`), even though SDL lists Vulkan as an available driver.
  - On macOS (`__APPLE__`) SDL3 builds, `Auto` now passes `"vulkan,metal,opengl"` to `SDL_HINT_RENDER_DRIVER` so SDL3 automatically falls back to Metal (or OpenGL) when Vulkan fails to initialize, while explicit renderer choices retain their existing behavior.
- **All Platforms Updated (`v1.1.2`):** Rebuilt and published Linux x64 Setup Pack, Android arm64 APK (`versionCode 10102`), and Windows x64 Setup Pack.

### v1.1.1
- **Launcher Dashboard Non-Scrolling Auto-Fit & Unlocked Window Resizing:**
  - Adjusted the launcher's default and fallback geometry to `1080×850` logical UI units so both the **ROM Info / Save** card (left) and **Player / Controller / Extractors** panels (right) fit completely on boot with zero vertical scrollbars.
  - Restored live desktop window resizing (`SDL_WINDOW_RESIZABLE`, minimum `480×400` logical UI units) across SDL3 and SDL2 backends, fixed fractional HiDPI rounding (`+0.5f`) to eliminate 1 px per-launch shrinkage, preserved non-maximized custom sizes across restarts, and automatically migrated legacy locked `~1076×717` launcher window configs (`format_version=2`).
- **All Platforms Updated (`v1.1.1`):** Rebuilt and published Linux x64 Setup Pack, Android arm64 APK (`versionCode 10101`), and Windows x64 Setup Pack.

### v1.1.0
- **Custom Soundtrack System (`soundtracks/` — FLAC, OGG, WAV, MP3 & MSU-1 `.pcm`):**
  - Drop audio files directly into `soundtracks/` (or organize multiple packs into `soundtracks/<PackName>/` subfolders) using flexible numeric ID, hex ID (`0x15`), canonical title, or MSU-1 (`-21.pcm`) matching with automatic quality priority (`FLAC → OGG → WAV → PCM → MP3`) and seamless partial-pack fallback to original SNES audio.
  - **SPC700 BGM-Only Voice Isolation:** Silences only SPC700 background music voices while preserving 100% of native SNES gameplay sound effects, and tracks the game's live BGM volume register so room fades, cutscenes, and pauses drive custom tracks smoothly.
  - **Zero-Dependency Background Streaming & Seamless Looping:** Vendored single-header public-domain/MIT decoders (`dr_flac`, `stb_vorbis`, `dr_wav`, `dr_mp3`, plus native MSU-1 `.pcm`) stream from disk on a background thread into a lock-free SPSC ring buffer with embedded `LOOPSTART`/`LOOPLENGTH`/`LOOPEND` tag support and optional per-track `pack.json` overrides (`loop`, `loop_start`, `loop_end`, `gain_db`).
  - **In-Game Audio Controls & Auto-Generated Guides:** Added **Soundtrack Pack** (live switching), **Custom Music Volume** (0–150%, default 70%), and **Rescan Soundtrack Packs** to **Audio Options**, plus auto-generated `soundtracks/README.txt` and `soundtracks/TRACKLIST.txt` on launch.
- **Complete 69-Track Canonical Song Names Everywhere:**
  - Audited all 69 playable internal ROM song IDs directly against Secret of Evermore's scripts and updated the **In-Game Jukebox** (now showing `[Original SPC]` / `[Custom: <EXT>]` status), **Debug HUD music badge**, **Launcher SPC Jukebox** (automatically upgrading legacy `Track XX (ID $YY).spc` filenames), and both **SPC** and **MP3** exporters (`00 - Machinery` through `69 - Intruder Alarm`).
- **All Platforms Updated (`v1.1.0`):** Rebuilt and published Linux x64 Setup Pack, Android arm64 APK (`versionCode 10100`), and Windows x64 Setup Pack.

### v1.0.0
- **Smooth Frame Pacing & High-Refresh VSync Lock:**
  - Fixed an audio buffer watermark collision (`HOST_AUDIO_HIGH_WATER == RTL_AUDIO_TARGET_NATIVES = 1600`) that stalled `RtlRunFrame()` for 4–12 ms every frame waiting on audio callbacks; raised `HOST_AUDIO_HIGH_WATER` to `4096` for stutter-free audio and simulation.
  - Hardened decoupled high-refresh (100 Hz+) VSync pacing with dynamic sim/draw work prediction, instant VSync lock after boot/loadstate/menu close, precision low-CPU `SDL_DelayNS` hybrid deadline sleeps, unconditional 3-PBO OpenGL uploads, and continuous subpixel camera residuals across `alpha == 1.0` VBlanks (eliminating 20 Hz scroll hitches).
  - Added Linux X11 compositor bypass (`SDL_HINT_VIDEO_X11_NET_WM_BYPASS_COMPOSITOR=1`) for Cinnamon/Muffin fullscreen and default `__GL_YIELD=USLEEP` to eliminate NVIDIA GLX VSync busy-spin.
- **CPU & Render Performance Overhaul (~48% Lower CPU Usage):**
  - Declared Secret of Evermore's `$80:858F` VBlank wait loop as an interrupt-only idle poll (cutting interpreted instructions in half), enabled bit-exact fast runtime defaults (`SLICE8` CRC32, `FUSED` ROM reads, `NATIVE` APU timing & DSP mixing, `HLE` frame staging & 8bpp PPU), pre-allocated rewind ring buffers to eliminate demand-paging spikes, and added Bloom empty-row skipping + static-frame post-FX caching.
- **All Platforms Updated (`v1.0.0`):** Rebuilt and published Linux x64 Setup Pack, Android arm64 APK (`versionCode 10000`), and Windows x64 Setup Pack.

### v0.9.14
- **What's Fixed — Subpixel Sprite Interpolation Glitching & Horizontal Teleporting:**
  - **Fixed Widescreen Edge Sprite Teleporting (+81 px / −81 px):** Fixed `RenderInterpolatedSprites()` reading the live `ppu->extraFrameLeft` (which `host_main` resets to the symmetric widescreen budget before the next frame begins) on `alpha == 1.0` presentations and unmatched/newly-spawned sprites. It now always uses the captured `s_frame_left_curr` from `SoeCapturePostSimState()`, eliminating the violent horizontal jumping to/from the right (or left) near view-anchored map edges. Also resets interpolation state cleanly on save-state load (`SoeLoadStateSlot()`).
  - **Two-Pass 1-to-1 World-Space OAM Correspondence Matching:** Replaced greedy per-slot matching (and stopped applying the 28 px Enhanced Ring Menu opening radius during normal gameplay) with a global 1-to-1 minimum world-space distance matcher across camera scroll and `extraFrameLeft` deltas. Pass 1 matches identical `(size, tile + palette + flip)` sprites globally so multi-segment enemies sharing tiles (such as Bugmuck vines/tentacles) never cross-match or snap across OAM slot shuffles; Pass 2 tracks animated tile changes 1-to-1 within a tight 4 px world radius; newly spawned sprites lock cleanly to the subpixel background.
  - **Fixed High-Hz Presentation Rate Clobbering:** `SoePresentationHz()` no longer overwrites `s_active_pres_hz` to 60.1 Hz when probed with `display_refresh <= 0` by `PresentationDecoupled()`, keeping high-refresh sprite interpolation reliably active on 100 Hz+ displays.
  - **Matching PPU Widescreen OAM X-Decoding:** Added `SoeDecodeOamX()` + left-hint visibility checks matching `PpuDecodeOamX()` so margin sprites never wrap by 512 px.
- **Enhanced & Optimized Subpixel Sprite Renderer (Off by Default):**
  - Unconditionally enabled the per-frame `s_sprite_tex_cache` with tight opaque bounding-box tracking (`min_row..max_row`, `min_col..max_col`) and fast-skip for empty 8 px tile slivers and fully transparent sprites (removing the 16 KB per-call stack buffer).
  - Replaced 3 integer divisions per edge pixel in bilinear sprite compositing with exact rounded premultiplied blending (`(sum + bg * inv + 32768) >> 16`), removing edge darkening and speeding up high-Hz composition.
  - Aligned world Z-buffer (`wsMainPrioHi`) lookups with the subpixel camera shift (`z_bias_x`, `z_bias_y`) on scanlines `0..191` for crisp foreground occlusion while scrolling.
  - **Default:** *Subpixel Sprite Interpolation* remains **Off** (`OFF (60 Hz Snap)`) by default out of the box and after resetting defaults.
- **All Platforms Updated (`v0.9.14`):** Rebuilt and updated Linux x64, Android arm64 APK (`versionCode 914`), and Windows x64 Setup Pack releases.

### v0.9.13
- **New `MENU SETTINGS` Section & Full-Size Native SNES Menu Font:** Added a **MENU SETTINGS** section under the **Game** tab (grouping **Menu Font** and **Dialog Box Theme**).
  - **Menu Font (`Compact (6px)` / `Full Size (8px)`):** Toggle the slide-out menu between the compact 6px HUD font (`$C4:0C82`) and Secret of Evermore's native full-size 8px in-game dialog/menu font (`$C4:0000`) with matching 1px drop shadows — saved in `Configs/video_config.json`.
  - **Responsive Full-Size Layout:** Added smooth vertical scrolling with `^`/`v` indicators and hit-testing to the **Game** tab, scaled the **Video** tab window, tab bar, highlight bars, confirmation modal, **Help** tab, and footer hints so everything fits cleanly at 4:3, 16:9, and 21:9.
- **What's Fixed — 1-Pixel 4:3 Pillarbox Alignment:** Removed the 1-pixel inward over-clamp (`extra + 1` / `extra + 255`) on pillarboxed screens and extended the Original Mode pillarbox clamp through the full `224px` height so the world (`y = 0..191`) and HUD (`y = 192..223`) edges are completely flush with zero step at row 192.
- **All Platforms Updated (`v0.9.13`):** Rebuilt and updated Linux x64, Android arm64 APK (`versionCode 913`), and Windows x64 Setup Pack releases.

### v0.9.12
- **What's Fixed — Original Mode 4:3 HUD Positioning:** Fixed the status bar HUD (portraits, HP, and stamina bars) remaining split to the outer widescreen margins when **Original Mode** (`On (4:3)`) is enabled.
  - While **Original Mode** is active, the two-character (Boy + Dog) HUD is now anchored inside the centered 4:3 pillarboxes just like the original 1995 SNES release, while the single-character HUD stays centered.
  - Turning **Original Mode** off immediately restores your saved **Status Bar HUD Position** (`Move Left Margin` / `Original 4:3 Center`) without overwriting it; **Video Options → Status Bar HUD Position** also displays `Original 4:3 (Orig)` while Original Mode is active.
- **All Platforms Updated (`v0.9.12`):** Rebuilt and updated Linux x64, Android arm64 APK (`versionCode 912`), and Windows x64 Setup Pack releases.

### v0.9.11
- **Original Mode (Game Options Toggle):** Added an **Original Mode** (`On (4:3)` / `Off`) toggle under **Game Options → GAME SETTINGS** so you can flick classic 1995 SNES presentation on and off anytime without disturbing your saved preferences.
  - **4:3 Pillarboxing Across All Maps:** Forces centered 4:3 pillarboxing on every map and menu screen (and disables Mode 4 side-margin mosaic) without reading or writing `map_pillarbox.json`.
  - **Classic SNES Ring Menu:** Switches to the original SNES ring menu while Original Mode is active without modifying your saved `enhanced_ring_menu` preference.
  - **Original Blue Checkerboard Windows:** Bypasses custom Glass dialog themes, defaults the window background to the authentic 1995 blue checkerboard (`0x1944`), and keeps in-game Window Prefs strictly on classic SNES patterns without overwriting `dialog_config.json`.
  - **Instant Preference Restore:** Turning Original Mode off immediately restores your preferred widescreen/pillarbox, ring menu, and Glass dialog theme settings.
- **All Platforms Updated (`v0.9.11`):** Rebuilt and updated Linux x64, Android arm64 APK (`versionCode 911`), and Windows x64 Setup Pack releases.

### v0.9.10
- **Swamp / Dark-Surface Widescreen Snap Fix (Map 103 & Ultrawide):** Fixed horizontal screen snapping when standing still or walking near dark playable surfaces such as the Prehistoria Swamp tar pits (Map 103, `$0067`) in 21:9 ultrawide.
  - Tightened the uniform-void RGB555 color threshold in `SoeIsTileUniformVoid()` and `SoeRoomColHasContent()` from `<= 4` to `<= 2`, so true near-black multi-chamber void walls still clamp cleanly while dark surfaces like Swamp tar (`R=3, G=3, B=4`) are never mistaken for void or toggled back and forth by animated tar bubbles.
- **All Platforms Updated (`v0.9.10`):** Rebuilt and updated Linux x64, Android arm64 APK (`versionCode 910`), and Windows x64 Setup Pack releases.

### v0.9.9
- **Parallax Map Edge Widescreen Clamping Fix (Map 56 & All Parallax Maps):** Fixed a bug where walking all the way to the left edge (`X = 0`) or top edge (`Y = 0`) of parallax-scrolling maps (such as Map 56 — Prehistoria Jungle) caused the screen to suddenly snap into a 4:3 pillarbox until walking back away from the edge.
  - When BG1 and BG2 share the same scroll (`0`) on one axis at a map boundary while diverging via parallax on the perpendicular axis, `SoeGetWorldCamScrollLayer()` now falls back to checking the perpendicular axis instead of defaulting to BG1 (the sparse canopy layer), keeping BG2 (the playable ground) selected so the viewport anchors seamlessly in full widescreen.
- **Game Tab Description Cleanup:** Fixed a misaligned footer description array (`kGameDescs`) on the **Game** tab after moving **Ring Menu** to the **Fixes** tab.
- **All Platforms Updated (`v0.9.9`):** Rebuilt and updated Linux x64, Android arm64 APK (`versionCode 909`), and Windows x64 Setup Pack releases.

### v0.9.8
- **Brighter Selected Menu Text Highlight:** Brightened the theme-tinted highlight text color (`sel_text_col`) on the currently selected menu item across all glass themes and the classic blue theme so active selections stand out more clearly and are easier to read.
- **Consistent `On` / `Off` Setting Labels:** Standardized all settings and toggles across the menus from `"ON"` / `"OFF"` to `"On"` / `"Off"`.
- **Moved Ring Menu Setting to Fixes Tab:** Moved the **Ring Menu** (`Enhanced` / `Original`) toggle from the **Game** tab to the **Fixes** tab alongside the other gameplay fixes.
- **Android Touch Overlay Default Opacity (`20%`):** Confirmed `20%` as the default and first-boot opacity for the Android touch controller overlay.
- **All Platforms Updated (`v0.9.8`):** Rebuilt and updated Linux x64, Android arm64 APK (`versionCode 908`), and Windows x64 Setup Pack releases.

### v0.9.7
- **Android Joypad-Only Menu Navigation:** Menus, tabs, Debug Tools, and `"ARE YOU SURE?"` confirmation dialogs on Android are now controlled strictly via joypad input — either a plugged-in/Bluetooth physical controller (matching the Linux/desktop controls) or the on-screen touch controller overlay (`Thumbstick` to move, **`A`** to activate/confirm, **`B`** to close/cancel, **`L`/`R`** to switch tabs, **`LT`** for Slide-Out Menu, **`RT`** for Debug Tools). Direct screen-tap clicking on menu items is disabled on Android to prevent accidental taps.
- **Swipe-to-Restore Overlay Failsafe:** When the touch overlay is turned **Off** and no physical controller is connected, sliding a finger across the screen re-enables the touch overlay and opens the Settings menu so you immediately have joypad navigation back.

### v0.9.6
- **Android Touch Overlay Refinements (`LT`/`RT` Triggers, Opacity Setting & Swipe Failsafe):**
  - Added onscreen **`LT`** (Slide-Out Settings Menu) and **`RT`** (Debug Overlay) back triggers beside `L` and `R` using **Kenney's Input Prompts** (CC0 1.0 Public Domain, [kenney.nl](https://kenney.nl)).
  - Lowered default touch overlay opacity by 50% (to **`20%`** idle opacity) for an even cleaner ghostly float, and added an **`Overlay Opacity`** (`10%`–`100%`) setting in the Android **Game** menu tab (saved to `video_config.json`).
  - Fixed **"ARE YOU SURE?"** `YES` / `NO` confirmation dialogs so they respond directly to touchscreen taps (and mouse clicks), and ensured touches on the slide-out menu drawer pass cleanly through the overlay.
  - Added a **swipe-to-open-menu failsafe**: if the touch overlay is turned **Off** and no physical controller is connected, sliding a finger across the screen opens the Settings menu so you can easily re-enable the overlay.

### v0.9.5
- **Android Translucent Touch Controller Overlay (Android-Only):** Added a built-in SDL3 on-screen touch controller for Android using crisp transparent icons from **Kenney's Input Prompts** (CC0 1.0 Public Domain, [kenney.nl](https://kenney.nl)): 8-way virtual thumbstick (bottom-left), SNES `X / Y / A / B` diamond (bottom-right), `L` / `R` shoulders (upper corners), `Select` / `Start` (bottom-center), and a subtle `Home` menu toggle (top-center) with ghostly float opacity and pressed highlight feedback.
  - Enabled (**On**) by default on first boot, and toggleable anytime in the Android **Game** menu tab (**Touch Overlay: On / Off**, saved to `video_config.json`).
- **Default Glass Theme — Omnitopia Blue:** Updated the default / first-boot dialog box & UI glass theme across all platforms (Linux, Windows, Android) and *Reset All Settings to Default* to **Omnitopia Blue** (the first glass theme).

### v0.9.4
- **Infinite Stamina Fix (Clean Bar & No Sword-Slash Lockout):** Fixed the Infinite Stamina debug toggle so the stamina bar stays completely blank with zero flickering/glitching while running or attacking, and fixed the bug where slashing a sword caused nonstop slashing and locked out player control.
  - Clamped Boy (`$4EB7`) and Dog (`$4F65`) stamina to exact `0x0400` (100% neutral/ready) instead of `0x0404` (which crossed the `>= 0x0401` weapon-charge threshold at `$8F:CE66` and triggered infinite attacks), while still preserving values `> 0x0400` so holding Attack for Level 1–3 weapon charges continues to work.
  - Cleared the `"100%"` HUD linger timers (`$0B4D` / `$0B4F`) at `0x0400` and relocated the runtime running-stamina ROM patch from the mistaken `$8F:BA71` address to the real running-drain routine at `$90:82B2` (with `$90:82A8` forced to LLE in `symbols.toml`).

### v0.9.3
- **Windows x64 Setup Pack Fix (Still Experimental):** Fixed the `ninja: error: unknown target 'Evertopia'` build failure during first-run setup by aligning the desktop CMake target name with the `Evertopia` executable (also shortening Windows `.obj` paths by 17 characters to help avoid `PATH_MAX` warnings). *Tip: on Windows, extract the zip into a short folder path like `C:\Games\Evertopia` to stay well under Windows' 260-character path limit.*
- **Clean Windows Zip Packaging & Rebuild Script:** Removed the accidentally embedded `evertopia-0.1.0-linux-x64.zip` from the repository/Windows pack, fixed the Windows deferred rebuild script (`recomp_deferred_rebuild.cmd`) so `cmake --build` exit codes are no longer masked by PowerShell piping and paths use clean Windows backslashes, enabled `SLICE8` CRC32 by default for all player builds, and defaulted Windows SDL3 renderer selection to `Auto` (prefers Vulkan when available with clean Direct3D/OpenGL fallback).
- **Automated Windows Smoke Test:** GitHub Actions now unpacks the freshly built Windows Setup Pack into a path containing spaces/parentheses and verifies a full configure + `--target Evertopia` build using only the embedded toolchain before publishing. *(Windows remains marked **Experimental** until tested on a physical Windows PC.)*

### v0.9.2
- **Clean Debug Map Warp (Sprites, Palettes & Full BG Load):** Relocated the injected debug warp script out of Secret of Evermore's live `$80:9479..$80:94D8` sprite/OAM attribute table into unused `$81:98E8..$81:98EE` padding, eliminating permanent post-warp sprite/palette corruption across all maps.
- **Uninterrupted Post-Warp Tilemap Upload:** Fixed `[Warp Monitor]` prematurely clearing SNES Forced Blank (`$0106` bit 7) on the first frame after a map ID change; rooms now finish draining VRAM/CGRAM/tilemap/sprite DMA queues and fade in cleanly via `Opcode 0x26` + `SoeRoomTransitionDrainIfReady()` with no black initial viewport.

### v0.9.1
- **Parallax Camera & Foliage Scrolling Fix (Map 65 & All Parallax Maps):** Fixed widescreen margin jumps and overhead foliage judder on parallax-scrolling maps (e.g. Map 65 — Prehistoria Jungle) by locking world-camera layer detection directly to Secret of Evermore's true WRAM camera (`$7E:0059` / `$7E:005B`).
- **Android One-Time Asset Extraction & UI Polish:** On Android, first launch now automatically extracts sprites, tilesets, and all 127 maps with a live **"One-Time Asset Extraction"** progress bar and percentage screen before starting the game, and replaces desktop exit options with **Exit to Android Launcher**.

### v0.9.0
- **Android APK Release (`arm64-v8a`):** Added an Android `.apk` installer (`Evertopia-0.9.0-android-arm64.apk`) with full SDL3 built-in, Bluetooth, and USB game controller support (tested for handhelds like the Mangmi Air X and Android tablets with USB controllers), immersive landscape display, first-boot Android file picker for selecting your legally owned ROM, and the full Evertopia Launcher as the opening screen.
- **Updated Out-of-the-Box Defaults:** All cheats (*Infinite HP*, *Infinite Stamina*, *One-Hit KO*, *Walk Through Walls*) now default to **Off** out of the box (vanilla bug fixes remain **On**); default dialog theme updated to **Ivor Tower**, sprite interpolation defaults to **Off**, desktop defaults to windowed mode (native fullscreen on Android), and Player 1 Gamepad / Player 2 Disabled match standard single-player setup.
- **Map 49 (Podunk 1965 Intro) Parallax Scrolling Fix:** Disabled horizontal widescreen clamping on Map 49 (`$0031`) so both the Podunk street layer and the foreground foliage parallax layer scroll smoothly without stuttering.

### v0.8.0
- **Windows x64 Release (Experimental):** Added an automated Windows x64 Setup Pack (`evertopia-0.8.0-windows-x64.zip`) built natively via GitHub Actions with the portable toolchain embedded — unzip, run `Evertopia.exe`, and select your ROM to build and play locally (if Windows SmartScreen prompts on first run, click *More info → Run anyway*).
- **Map Exporter Fix (Large & Complex Maps):** Fixed garbled PNG exports on large/complex maps (including Great Pyramid Exterior, Gomi's Tower, Jungle South of Fire Eyes' Village, Oglin Caves, Swamp Maze, and Map 113) by waiting for `$7F` decompression, VRAM tileset streaming, CGRAM BG palettes, and screen unblanking to settle before capture, plus SNES-accurate 10-bit tile / 32K-word VRAM wrapping.
- **Multi-Chamber Widescreen Clamping:** Fixed widescreen and ultrawide room-edge clamping on multi-chamber maps that separate rooms with solid flat dark-void BG2 tiles (e.g. Map 60 — Volcano Two Pots Room), eliminating dark void strips past chamber walls.
- **Parallax Layer Widescreen Clamping:** Fixed widescreen and ultrawide boundary clamping on parallax-scrolling maps (e.g. Map 56 — Prehistoria Jungle South of Fire Eyes' Village) by probing the active world-camera layer so overhead BG1 foliage/vines no longer expose black void underneath.

### v0.6.1
- **Launcher SPC Ripper & Jukebox:** Added an SPC ripper and interactive Jukebox player directly in the Evertopia launcher alongside bug fixes.

### v0.6.0
- **Initial Linux Setup Pack Release:** Native `snesrecomp` PC port with true 16:9 / 21:9 widescreen, extended Mode 4 stone-mosaic menus, CRT/Bloom shaders, custom glass dialog themes, save-state & rewind browsers, and per-map pillarbox editor.

---

## Custom Soundtracks (FLAC / OGG / WAV / MP3 / MSU-1)

Want to swap in one favorite remix, replace a few boss themes, or play the entire game with an orchestral or MSU-1 soundtrack? **No converters, no patching, and no config files required** — just drop your audio files into the `soundtracks/` folder and hit Play.

Evertopia automatically isolates background music from the SNES SPC700 sound chip, so **every gameplay sound effect** (sword swings, dog barks, alchemy casts, menu beeps) stays 100% intact while your custom tracks fade in, fade out, and pause right alongside the game.

### Quick Start (30-Second Setup)

When you launch Evertopia, it automatically creates a `soundtracks/` folder (inside your main extracted Evertopia folder on Setup Packs, or right beside the `Evertopia` binary on standalone builds) with **`README.txt`** and **`TRACKLIST.txt`** inside:

1. **Find the song number** in `soundtracks/TRACKLIST.txt` (common examples: **`00`** = *Machinery* / opening scroll & lightning Title Screen, **`36`** = *Staff Roll* / attract demo & credits, **`21`** = *Main Title* / File Select & Name Entry, **`08`** = *Southern Jungle*, **`16`** = *Major Enemy*).
2. **Rename your audio file so it starts with that number** — anything after the number is optional:
   - `00.mp3` *(replaces the opening mechanical/Title Screen track!)*
   - `21 - Main Title.flac` *(or `File Select Menu.wav` — replaces File Select & Name Entry!)*
   - `08_Southern_Jungle.ogg` *(works!)*
   - `0x15.wav` *(hex IDs work too!)*
   - `Main Title.flac` *(exact song titles work too!)*
   - `soe_msu-21.pcm` *(SNES MSU-1 `.pcm` files work natively!)*
3. **Drop the file into `soundtracks/` (or a pack subfolder like `soundtracks/MyPack/`) and play!**
   - Any track you don't replace automatically keeps playing the original SNES music — partial packs work out of the box.
   - If you place tracks inside a subfolder pack without loose files in `soundtracks/`, Evertopia **automatically activates the first populated subfolder pack** on launch.
   - If a file is ever corrupt or unreadable, Evertopia won't crash; it simply logs a warning and falls back to the original SNES track.

**Supported formats:** `.flac`, `.ogg`, `.wav`, `.pcm` (SNES MSU-1), and `.mp3`.
If you put multiple formats of the same track in the same folder, Evertopia automatically picks the highest quality: **`FLAC → OGG → WAV → PCM (MSU-1) → MP3`**.

> **Volume Tip:** Modern mastered FLACs and MP3s are often louder than raw 1995 SNES audio. Evertopia defaults **Custom Music Volume** to **70%** to balance the mix, and you can dial it anywhere from `0%` to `150%` live in **Settings → Audio Options → Custom Music Volume**.

### Multiple Soundtrack Packs & Live Switching (Optional)

Want to keep several soundtracks installed and flip between them mid-game? Just give each soundtrack its own subfolder inside `soundtracks/`:

```text
soundtracks/
├── Orchestral/
│   ├── 00 - Machinery.flac
│   ├── 21 - Main Title.flac
│   └── 08 - Southern Jungle.flac
└── Chiptune_Remix/
    └── 08.ogg
```

Open the in-game menu (`F1` / `Esc` / `LT`) → **Audio Options**:
- **Soundtrack Pack:** Switch live between **`Default (soundtracks/)`**, **`Original (SPC)`**, and any subfolder pack — no restart needed!
- **Custom Music Volume:** Independently adjust custom soundtrack loudness without changing SFX volume.
- **Rescan Soundtrack Packs:** Pick up newly added songs or folders while the game is still running (and refresh `TRACKLIST.txt` + `README.txt`).

You can also preview any original or custom track right inside the **In-Game Jukebox** (Debug Overlay `F2` / `RT` → **Jukebox**), which shows all **69 named tracks** along with whether each track is playing **`[Original SPC]`** or **`[Custom: FLAC/OGG/WAV/PCM/MP3]`**. When a custom track is active, the Debug HUD song readout displays its decimal ID in green with the format tag (for example, **`00 Machinery [MP3]`**).

### Where Is `soundtracks/` Located?
- **Linux & Windows (Setup Pack):** Inside your main extracted Evertopia folder alongside `Configs/`, `README.md`, and the launcher (e.g. `SecretOfEvermore-Evertopia/soundtracks/`). *(Standalone builds and `build/soundtracks/` also work automatically.)*
- **Android:** Inside Evertopia's accessible app folder: `Android/data/com.evertopia.app/files/soundtracks/` (accessible via USB or Android file managers — no root or extra permissions required).

### Advanced: Custom Loop Points & Per-Track Volume (Optional)

By default, custom songs loop seamlessly from end to start (and short fanfares like *Item Fanfare*, *Victory Fanfare*, *Good Night*, and *Game Over* play once). If your track has an intro you only want to hear once, Evertopia supports three seamless looping methods:

1. **Embedded Audio Tags (OGG / FLAC):** Automatically reads standard `LOOPSTART` and `LOOPLENGTH` (or `LOOPEND`) tags in PCM sample frames (the same standard used across RPG Maker, Godot, and MSU-1 communities).
2. **SNES MSU-1 (`.pcm`):** Automatically reads the standard 8-byte `MSU1` header and sample-accurate 32-bit loop point (44.1 kHz 16-bit stereo PCM).
3. **Optional `pack.json` (Any Format):** Drop a small `pack.json` file into `soundtracks/` or your pack subfolder to set loop points (in seconds like `4.25` or exact PCM sample frames), one-shot playback (`"loop": false`), or per-track volume trim (`"gain_db"`):

```json
{
  "08": {
    "loop": true,
    "loop_start": 4.25,
    "loop_end": 128.5,
    "gain_db": -3.0
  }
}
```

---

## What This Is

Instead of running inside a traditional emulator loop, **Evertopia** statically recompiles the USA SNES ROM into native C compiled directly against the `snesrecomp` beam-aligned PPU/APU runtime and SDL3/OpenGL presenter. This allows native enhancements like true 16:9 / 21:9 widescreen rendering, zero sprite flicker limits, custom glass dialog themes, CRT/Bloom post-processing, save-state/rewind browsers, and live debug utilities while preserving authentic SNES gameplay logic and SPC700 audio.

---

## Verified ROM Identity

Only the standard **USA** release of *Secret of Evermore* is accepted (verified automatically by CRC32 / SHA-256 at build time and in the launcher):

| Property | Value |
|---|---|
| File | `evermore.smc` |
| Region | USA (NTSC) |
| Mapping | HiROM (`3,145,728` bytes unheadered; 512-byte SMC header stripped automatically if present) |
| CRC32 | `a5c0045e` |
| SHA-256 | `17c864a76d498feb6479eee8e7d6807b951c66225033228622bb66754baab1db` |

---

## What's Added Over Vanilla SNES

### Widescreen & Visual Upgrades
- **True Widescreen (`16:9` & `21:9` Ultrawide, plus `4:3`):**
  - Streams BG1/BG2 room tilemaps directly from WRAM `$7F` for native `342×224` (`16:9`) and `426×224` (`21:9`) output.
  - Expands enemy/object culling and alchemy targeting bounds across the widened view.
  - Dynamically clamps room borders cleanly and wraps horizontal 48-tile intro/title backdrops (`Map 17` & `Map 97`) seamlessly without right-edge black bars.
- **Smart HUD Repositioning:**
  - Shifts the bottom Boy/Dog status bars and portraits cleanly into the widescreen margins (`Move Left Margin`) or keeps `Original 4:3 Center`.
  - Automatically detects single-character segments (e.g., Nobilia splits and solo areas) so lone HUD bars and portraits remain cleanly centered.
- **Extended Mode 4 Stone-Mosaic Menus:**
  - Widens **Save Select / Load / Name Entry** and all six Ring Menu submenus (**Level**, **Stat.**, **Act.**, **Edit.**, **Edit.**, **Alchemy**) with seamless stone tiling and a subtle black-to-transparent outer edge vignette, decoupled from `Map 97`'s Title Screen pillarbox setting.
- **Per-Map Pillarbox Editor (`Pillarbox Edit Mode`):**
  - Off by default at launch so gameplay stays clean. Enable **`Pillarbox Edit Mode`** in the **Debug Tools** overlay (`RT` / `F2` / `` ` ``) to unhide the upper-right **`Map X: [0/1]`** badge, dropdown picker (`[0] 4:3 Pillar` / `[1] Widescreen`), and `0`/`1` quick-toggle keys. Your toggle state saves to `video_config.json`, and per-map changes persist to `map_pillarbox.json`.
- **Per-Line Sprite Limits Removed:**
  - Removes the SNES 32-sprite-per-scanline flicker cap by default (toggleable back to `Standard SNES (32)`).
- **Lock Framerate to 60 FPS:**
  - Enabled by default under **Video** settings (locks real-time pacing to the SNES NTSC rate; toggleable to `Unlocked`).

### Programmatic Glass Themes & Post-Processing
- **Dialog & Menu Glass Themes (`dialog_config.json`):**
  - Choose between **8 translucent Glass themes** (*Omnitopia Blue*, *Volcano Orange*, *Swamp Green*, *Nobilia Gold*, *Ebon Keep Purple*, *Crustacea Teal*, *Colosseum Red*, *Ivor Tower Slate*) or **Original (SNES)**.
  - Includes configurable drop shadows (`Subtle`, `Medium`, `Off`). Both the slide-out **Settings** drawer and floating **Debug** window follow the active theme, and in-game **Window Prefs** previews themes live.
- **CRT Emulation (`crt_config.json`):**
  - Dedicated **CRT** tab with presets (*Off*, *Just Scanlines*, *Fine 1px*, *Deep*, *Subtle*, *Classic*, *Solid Retro*, *Trinitron*, *Custom*) plus individual controls for scanline density, opacity, beam thickness, phosphor masks, luminance boost, and vignette.
- **Bloom / Glow (`bloom_config.json`):**
  - Dedicated **Bloom** tab with curated presets (*Default*, *Subtle*, *Soft Focus*, *Warm Sun*, *Mystic Cyan*, *Neon*, *Intense*, *Off*) plus intensity, threshold, spread radius, blend mode (*Screen*, *Additive*, *Soft Light*), and color tint.

### Vanilla Bug Fixes & Quality of Life (Enabled by Default)
Toggleable individually in the **Game** tab:
- **Silver Sheath Attack Boost Fix**
- **Atlas / Defend Stat Underflow Fix**
- **Dog Level 39+ Progression Fix** (fixes Dog EXP curve past Lv 39 up to 99)
- **Boundary Softlock Prevention**
- **Toaster Dog Audio Loop Guard:** Prevents infinite/stuck `SFX $0048` sound loops when using the Toaster Dog form.
- **Exit to Desktop:** At the bottom of the **Game** tab (highlighted in red) to explicitly flush all config files and battery SRAM before exiting.

### Launcher & Tools
- **ROM Details Panel:** Displays ROM Title, Header status (`Headered 512B SMC` vs `Unheadered`), Country/Region, ROM Mapping (`HiROM`/`LoROM`, `FastROM`/`SlowROM`), ROM/SRAM size, and Revision/Checksum right below **Browse For ROM**.
- **Startup Checkboxes:** **Skip launcher on boot** and **Start Full Screen** (persists borderless fullscreen immediately to `config.ini`).
- **Save Manager:** Import or clear battery SRAM (`saves/save.srm`).
- **All-Map Exporter:** Export all 127 maps cleanly as PNGs into `./MAPS/` via **Export All Maps to MAPS/** in the launcher (or `--export-maps` on the CLI).
- **Floating Debug Overlay (`RT` / `F2` / `` ` ``):** **Give Everything** (with irreversible confirmation warning: maxes all 4 era currencies, Lv99/EXP/HP/combat stats, all 13 weapons + Lv3 skill + Bazooka ammo, all body armors/helmets/bracers/rings/collars, all 35 alchemy spells + 99 ingredients, consumables/Call Beads, all 14 charms, and all 13 trade goods), Infinite HP, Infinite Stamina, One-Hit KO (999), Walk Through Walls, Dog Form switcher (*Wolf*, *Greyhound*, *Poodle*, *Toaster*, *Spot*), Map Warp (`0..255`), **Pillarbox Edit Mode**, and **Jukebox** (sub-window to the left of Debug Tools to cycle and play all 69 valid soundtrack tracks with `A` / close with `B`).

---

## Controls, Hotkeys & Reopening the Launcher

### Default Gameplay Controls
Keyboard bindings can be edited in `keybinds.ini` or configured in the launcher.

| Action | Keyboard Default (`keybinds.ini`) | Gamepad |
|---|---|---|
| D-Pad / Move | `Arrow Keys` | D-Pad / Left Stick |
| Talk / Action (`A`) | `X` | `A` (South) |
| Run / Attack (`B`) | `Z` | `B` (East) |
| Menu / Swap Character (`X`) | `S` | `X` (North) |
| Ring Menu (`Y`) | `A` | `Y` (West) |
| `L` / `R` | `C` / `V` | `LB` / `RB` |
| `Start` / `Select` | `Enter` / `Right Shift` | `Start` / `Back` |

### Settings, Debug & Host Shortcuts
Both the **Settings Menu** and **Debug Overlay** hotkeys (gamepad and keyboard) can be customized in **Settings → Input** (cycle presets with Left/Right or press `Y` on pad / `C` on key to capture any button, combo, or key — saved to `Configs/input_config.json`). The startup hint tabs and menu footers update automatically to match your configured bindings, and menu tab switching (`LB`/`RB`) shifts to `LT`/`RT` (or `[`/`]`) if `LB`/`RB` is bound to a hotkey.

| Shortcut | Action |
|---|---|
| `F1` / `Esc` / `LT` (Pad) *(default)* | Toggle **Settings Slide-Out Menu** (`LB`/`RB` or `LT`/`RT` or `[`/`]` switches tabs; `B` on pad or `Z`/`Backspace`/`Esc` closes; mouse supported) |
| `F2` / `` ` `` (Grave) / `RT` (Pad) *(default)* | Toggle **Debug Tools Overlay** (`B` on pad or `Esc` closes) |
| `Alt + Enter` | Toggle **Borderless Fullscreen** |
| `Tab` | Hold **Turbo** (Fast-Forward) |
| `F11` / `Select + R` (Pad) | Open **Save-State Browser** (`F2`–`F10` quick load, `Shift+F1`–`F10` quick save) |
| `F12` / `Select + R3` (Pad) | Open **Rewind Filmstrip** |
| `Ctrl + Up` / `Ctrl + Down` | Increase / decrease window scale |
| `Ctrl + R` | Reset game |
| `Ctrl + S` | Capture full-frame `.png` screenshot to `./Screenshots/` (3s cooldown) |
| `P` / `Shift + P` | Pause (dimmed) / Pause |
| `Keypad +` / `Keypad -` | Master volume up / down |
| `F` / `R` | Toggle FPS readout / toggle renderer |

### Reopening the Launcher If "Skip launcher on boot" Is Enabled
Once **Skip launcher on boot** is checked, future launches boot straight into the game. To open the launcher again:
1. Run from a terminal or shortcut with **`--launcher`**:
   ```sh
   ./Evertopia --launcher
   ```
   (or `./build/Evertopia --launcher`), then uncheck **Skip launcher on boot**; **OR**
2. Open `config.ini` next to the executable and set `SkipLauncher = 0` under `[General]`.

### Command-Line Flags & Saved Files
- **CLI Flags:** `--launcher`, `--no-launcher`, `--rom <path>`, `--config <path>`, `--export-maps`, `--paused`, `--script <path>`, `--framedump <dir>`, `--help`
- **Generated Config / Save Files:** `config.ini`, `keybinds.ini`, `rom.cfg`, `saves/save.srm`, `input_config.json`, `video_config.json`, `crt_config.json`, `bloom_config.json`, `dialog_config.json`, `map_pillarbox.json`

---

## Building from Source

Install OpenGL development headers if not already present (e.g. `sudo dnf install libglvnd-devel mesa-libGL-devel` on Fedora/Nobara, or `sudo apt install libgl-dev` on Debian/Ubuntu), then:

```sh
git submodule update --init --recursive
bash tools/regen.sh --rom /path/to/evermore.smc
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
```

Run `./build/Evertopia` (or copy it beside your `evermore.smc`).

---

## Special Thanks & Acknowledgements

- **EddieEddie90** — Special thanks for coming up with the name **Evertopia**!
- **Square Soft / Square USA (Redmond, WA) & Nintendo** — Special thanks to everyone involved in creating **Secret of Evermore** (1995): the designers, programmers, artists, writers, localization team, and **Jeremy Soule** for the unforgettable soundtrack.
- **Matthew Stanley & Contributors** — Creators of [snesrecomp](https://github.com/RetroPortingToolKit/snesrecomp) and [recomp-ui](https://github.com/RetroPortingToolKit/recomp-ui), which power the static recompiler, beam-aligned PPU/runtime, and launcher.
- **Kenney** ([www.kenney.nl](https://kenney.nl)) — Creator of **Kenney's Input Prompts** (CC0 1.0 Public Domain), used for the crisp translucent on-screen controller buttons and thumbstick graphics in the Android touch overlay.
- **SNESmusic.org (SquareTex & YK, androl)** — Community track title list used for Evertopia's 69-track Jukebox, exporters, and `TRACKLIST.txt` (original score by **Jeremy Soule**).
- **David Reid (`dr_libs`) & Sean Barrett (`stb`)** — Public-domain / MIT single-header `dr_flac`, `dr_mp3`, `dr_wav`, and `stb_vorbis` audio decoders powering zero-dependency custom soundtrack streaming.
- **snesrev** (`zelda3` / `smw`), **LakeSnes** (`elzo_d` 65816 CPU core), **xander-haj/Z3R**, **SDL3**, **Dear ImGui**, and the SNES preservation and reverse-engineering community.

---

## License

- **Project Source (`SecretOfEvermoreSNESRecomp` & `snesrecomp`):** Licensed under the **PolyForm Noncommercial License 1.0.0** — see [`LICENSE`](LICENSE) and [`snesrecomp/PERMISSIONS.md`](snesrecomp/PERMISSIONS.md). *(Note: Because the underlying `snesrecomp` framework uses PolyForm Noncommercial 1.0.0 rather than GPL, this project keeps PolyForm Noncommercial 1.0.0 alongside its upstream MIT notices.)*
- **Third-Party MIT Components:** `recomp-ui` ([`recomp-ui/LICENSE`](recomp-ui/LICENSE)) and retained upstream `snesrev` / `LakeSnes` SNES hardware core files are licensed under the **MIT License** — see [`snesrecomp/THIRD_PARTY_ATTRIBUTION.md`](snesrecomp/THIRD_PARTY_ATTRIBUTION.md).
- **Game Data:** Not covered by any license above; **no ROM or copyrighted Square / Nintendo assets are included**.
