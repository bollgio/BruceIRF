# BruceIRF changelog

## v6.1

### Devices
- `BruceIRF6.1-lilygo-t-embed-cc1101.bin` — LILYGO T-Embed CC1101 (ESP32-S3)
- `BruceIRF6.1-m5stack-sticks3.bin` — M5Stack StickS3 (ESP32-S3)
- `BruceIRF6.1-m5stack-cardputer.bin` — M5Stack Cardputer (v1 + ADV, ESP32-S3)

### Database packages
- `BruceIRF6.1-UniversalRF-Lite.zip` — RF Lite DB (Garages / Gates / Vehicles) for LittleFS boards.
- `BruceIRF6.1-UniversalIR-RF-Full.zip` — UniversalIR + UniversalRF Full (Garages / Gates / Vehicles) for SD users.

### Changes
- Branding restored to `BRUCEIRF` / `by bollgio` (boot screen, status bar, Universal IR/RF splash).
- Version bumped to 6.1.
- All fixes and features from 6.0 included.

## v6.0

### UI / UX rework
- Tactical status bar with corner brackets, clock pill and version tag.
- Full-screen shell without the original Bruce border.
- `printTitle` inverted full-width title band.
- New list renderer (`deckMenu` / `drawSubmenu` / `drawOptions`): numbered rows, selection block with accent tick, right progress rail, footer key hints, breadcrumb (`IR > BRANDS > NICE`), continuous scrolling.
- Main menu turned into a module list with side rail and `i/N` counter.
- Responsive on-screen keyboard with clearer key highlight.
- `Cyber Themes` menu with 5 presets (Matrix Neon, Cyberpunk, Blood Crimson, Arctic Ice, Stealth Amber).
- Universal IR/RF hub: General / Brands-DB / Settings, brand search, mixed folder/file handling.
- Boot screen and Universal IR/RF splash restyled.

### New features
- **Fox Hunt** (Others): Sub-GHz RSSI hunter (315 / 433.92 / 868.35 / 915 MHz, CC1101) with signal bar and variable-pitch tone; WiFi RSSI hunter showing the strongest AP.
- **IR tools**: IR Inspector (decode + raw timing bar graph), IR Tester (36/38/40/56 kHz carrier test), AUTO-PWN IR (hardcoded IR target sweep).
- **RF tools**: Weather RX (433.92 MHz), Noise Meter (RSSI bar graph, 4 bands), RAW Cleaner (trim raw gaps > 15000), AUTO-GATES RF, GHOST HUNTER (capture + replay).
- **System HUD** (Others): heap, PSRAM, uptime, CPU, IR/RF pins, SD status.
- RF TX repeat setting (1 / 3 / 5 / 10).
- SubGHz Music RX, Pablo Mode easter egg, IR/RF Favorites & Recents, RF Frequency Scanner, IR Clone into DB, RF bruteforce infinite loop.

### Fixes
- Universal IR orientation restored on exit (global rotation no longer changes permanently).
- Invisible/misplaced menu text fixed (explicit text datum + font on every row renderer).
- Crash in `Cyber Themes` fixed (local option vector instead of the global menu vector).
- Weather RX pulse duration overflow (`uint16_t` → `uint32_t`).
- RCA IR protocol support (`sendRCACommand`).
- RF+IR dual detector task cleanup and shared-SPI mutex fix (`_spi_started` patch for the SmartRC CC1101 driver).
- RF heap exhaustion in `readSubFile` (collection caps, clear vectors per file).
- Dangling String references in Universal IR/RF flows (pass by value).
- DB root discovery for nested extraction folders (`find_db_root`).
- Built-in IR categories always visible in the IR menu.

### Database packages
- `BruceIRF6.0-UniversalRF-Lite.zip` and `BruceIRF6.0-UniversalIR-RF-Full.zip`.
