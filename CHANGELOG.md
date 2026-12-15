# CHANGELOG — Bruce IRF fork (Universal IR / RF)

> Documento unico di tutte le modifiche dalla versione **5.0** alla **6.0**
> (firmware fork Bruce per ESP32, board di riferimento `lilygo-t-embed-cc1101`).

---

## Version 6.0 (15/12/2026)

### Versioning / build
- `build.py`: `FIRMWARE_VERSION = "6.0"` → binario `BruceIRF6.0-<board>.bin`.
- `platformio.ini`: `-DBRUCE_VERSION='"6.0"'`.
- `patch_library_conflicts.py`: patch SmartRC-CC1101 (`_spi_started`, rimozione `endTransaction()` spurio in `SpiStart`) per evitare assert/deadlock sul bus SPI condiviso con il display.
- Build: `pio run -e lilygo-t-embed-cc1101 -t build-firmware -j 2` → OK.
- Binario: `BruceIRF6.0-lilygo-t-embed-cc1101.bin` (4.647.072 byte, 15/12/2026 14:00:13).

### UI / UX rework (globale, `src/core/display.cpp` + `src/core/main_menu.cpp`)
- **Status bar** ridisegnata: cornice "tactical" con parentesi angolari, linea accento, pill orologio/batteria con versione (`xeNIT <ver>`), icone di stato compatte.
- **Banner/insegne shell**: fascia alta a 2px + hairline a y=24, nessuna cornice esterna stile Bruce.
- **Titoli pagina** (`printTitle`) come banda invertita full-width con blocco accento (sostituisce il titolo centrato).
- **Menu** (`drawSubmenu`, `drawOptions`, `deckMenu`): lista full-bleed scrollabile a righe ad altezza fissa, colonna numerata, gutter verticale, selezione = blocco invertito + tacca laterale, rail di progresso, footer `SEL open` / `ESC back`, breadcrumb in testa (`IR > BRANDS > NICE` + contatore `i/N`).
- **Main menu** trasformato in lista moduli con rail laterale (tick per modulo, riga selezionata piena, contatore) al posto della griglia icone/card.
- **Tastiera** (`src/core/mykeyboard.cpp`): layout responsive (dimensione tasti/font adattivi), evidenziazione tasto invertita.
- **Temi** — nuova `cyberThemeMenu()` (`display.cpp`, `display.h`): 5 preset (Matrix Neon, Cyberpunk, Blood Crimson, Arctic Ice, Stealth Amber) salvati in `bruceConfig`; voce in Config → **Cyber Themes**.
- **Boot** (`src/main.cpp`): schermata con titolo `xeNIT`, `v<versione>  IR + SUB-GHZ`, `by bollgio`.
- **Splash Universal IR/RF**: `xeNIT firmware  by bollgio`.

### Nuove funzionalità
- **Fox Hunt** (`src/modules/rf/fox_hunt.cpp/.h`, menu Others → Fox Hunt):
  - `Sub-GHz RSSI`: caccia al segnale CC1101 su 315 / 433.92 / 868.35 / 915 MHz, barra RSSI + tono acuto crescente (SEL toggle suono, Prev/Next banda, ESC).
  - `WiFi RSSI`: scansione AP, mostra l'AP più forte con barra + tono, SEL toggle suono, ESC.
- **IR tools** (`src/modules/ir/ir_tools_extra.cpp/.h`, menu IR):
  - **IR Inspector**: decodifica segnale + grafico barre dei tempi RAW.
  - **IR Tester**: test carrier 36/38/40/56 kHz (sendRaw, lock_ir_tx).
  - **AUTO-PWN IR**: sweep su 14 target IRCode hardcoded, ESC per abort.
- **RF tools** (`src/modules/rf/rf_tools_extra.cpp/.h`, menu RF):
  - **Weather RX** (433.92 MHz, decodifica 36+ bit, CC1101).
  - **Noise Meter** (barra RSSI 4 bande, SEL reset, Prev/Next banda).
  - **RAW Cleaner** (pulisce gap RAW_Data iniziali/finali > 15000 in `*_clean.sub`).
  - **AUTO-GATES RF** (6 onde Princeton).
  - **GHOST HUNTER** (cattura RMT + replay RAW).
- **System HUD** (menu Others): heap/PSRAM/uptime/CPU/pin IR-RF/SD con refresh 1 s.
- **SubGHz Music RX** (`src/modules/rf/rf_audio.cpp/.h`, menu SubGHz).
- **Pablo Mode** easter egg (`src/core/pablo_mode.cpp/.h`, menu Others).
- **Preferiti / Recenti** (`include/universal_history.h`, `src/core/universal_history.cpp`): SEL-hold per preferito, replay recenti in IR e RF.
- **RF Frequency Scanner** (Univ. RF Remote).
- **IR Clone → DB** (Univ. IR Remote).
- **Bruteforce loop infinito** (RF Bruteforce: toggle Loop ON/OFF).
- **Repeat RF** (`g_rf_repeat` 1/3/5/10) in `send_sub_file`, con pausa 120 ms e ESC.
- **Hub Universal IR** (`show_categories`): General (Favorites/Recent + built-in TV/AC/Audio/Fans/LED/Projectors), Brands / DB (Clone IR→DB + categorie + Direct Files), Settings (IR TX/RX Pin, TX Repeats, Orientation, Cyber Themes), Main Menu.
- **Hub Universal RF** (`show_categories`): General (Favorites/Recent/Generic/Repeat), Brands / DB (categorie + Direct Files + Bruteforce + Freq Scanner), Settings (RF TX/RX Pin, Module, Frequency, TX Repeats, Repeat, Orientation, Cyber Themes).
- Ricerca brand (filtro tastiera) in Universal IR; gestione cartelle miste (subdir + `.ir` diretti) in `open_category`.
- Reset filtro/ritorno menu nella grid dopo selezione; metriche pagina ricalcolate.

### Fix bug
- **Orientamento/rotazione**: rimossa `tft.setRotation()` duplicata in `apply_display_orientation` (`universal_ir.cpp`); all'uscita di Universal IR la rotazione globale originale viene ripristinata (`apply_display_orientation(globalRot)`).
- **Testi invisibili nei menu**: `drawSubmenu` e `drawOptions` riscritti con `setTextDatum(TL_DATUM)` / `setTextFont(1)` espliciti e `drawString` per riga (immuni a datum/font residui lasciati dalle griglie); `drawOptions` non usa più l'output a cursore con `println`.
- **Crash Cyber Themes**: `cyberThemeMenu()` usa un vettore locale `opts` (non tocca più il vettore globale `options` del main menu).
- **Meteo RF**: `dur0/dur1` in `rf_weather_station_rx` portati a `uint32_t` (overflow `uint16_t * 10`).
- **RCA IR protocol**: aggiunto `sendRCACommand()` (`src/modules/ir/custom_ir.cpp/.h`).
- **RF+IR Dual**: `vTaskDelete(NULL)` nei task, RAII `IrRead`, patch SPI SmartRC, `_dualListen` con stop alla prima banda catturata, polling 10 ms, selettori modulo/pin, risoluzione conflitto stesso-pin, auto-save immediato, noise rejection, fallback RAW IR.
- **Universal RF heap**: `readSubFile()` pulisce i vettori globali, cap 24 segnali / 64 KB RAW; blocco file > 256 KB.
- **Dangling reference**: parametri `String` by-value nei flussi Universal IR/RF.
- **DB root**: `find_db_root()` per estrazioni con cartella wrapper.
- **Grid UX**: legenda, page-up/down, tasti pagina, long-press preferiti.
- **Built-in IR sempre visibile** con pulsanti funzionali generici (Power, Vol+/- , Mute, Ch+/-).

### File aggiunti / modificati
- Modificati: `build.py`, `platformio.ini`, `patch_library_conflicts.py`, `src/main.cpp`, `src/core/display.cpp`, `display.h`, `main_menu.cpp`, `mykeyboard.cpp`, `settings.cpp`, `menu_items/{ConfigMenu,IRMenu,OthersMenu,RFMenu}.cpp`, `modules/ir/universal_ir.cpp`, `modules/rf/universal_rf.cpp`.
- Aggiunti: `src/modules/ir/ir_tools_extra.{cpp,h}`, `src/modules/rf/rf_tools_extra.{cpp,h}`, `src/modules/rf/fox_hunt.{cpp,h}`, `tools/{embed_ir_files,filter_ac_brands,strip_ir_files}.py`, `CHANGELOG.md`.
- Rimossi dalle voci menu RF: RSSI Spectrum, SquareWave Spec, Spectogram (funzioni ancora nel codice); `2.0_road_path.md` rimosso.

---

## Versioni 3.5 / 3.6 / 4.0 (storia consolidata)
- v3.5: grid UX, Universal IR/RF remote, DB packaging (`UniversalRF-Lite.zip`, `UniversalIR-RF-Full.zip`).
- v3.6: bruteforce loop, freq scanner, IR clone, preferiti/recenti, SubGHz Music RX, Pablo Mode, English localization, built-in IR, dual detector fixes, RF heap fix, dangling reference fix, RCA.
- v4.0: embedded IR database (LZ4), built-in Brands+Orient in grid (HEAD `b3d2746d`).
