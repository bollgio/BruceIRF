#include "universal_rf.h"
#include "core/display.h"
#include "core/mykeyboard.h"
#include "core/sd_functions.h"
#include "core/settings.h"
#include "modules/rf/rf_send.h"
#include "modules/rf/rf_utils.h"
#include "modules/rf/rf_bruteforce.h"
#include "universal_history.h"

#include <algorithm>
#include <functional>

#define UNIVERSAL_RF_ROOT "/UniversalRF"
#define UNIVERSAL_RF_ASSETS "/UniversalRF/assets"

// Upper bound for a single signal file the browser will buffer before sending.
// readSubFile itself caps the collected RAW bytes, so this only skips the
// multi-MB "chaos"/recording files that are useless from a browser.
#define MAX_SUB_FILE_BYTES (256 * 1024)
#define LONG_PRESS_MS 750

#define HIST_RECENT_CAP 24
#define HIST_FAV_CAP 64

// Resolved DB root for the running FS (see find_db_root). Mirrors the IR
// module: some zip extractors wrap the DB in a folder named after the .zip.
static String g_rf_root = UNIVERSAL_RF_ROOT;

// Collect every .sub file path under `dir` (recursive), sorted.
static void collect_sub_files(FS &fs, const String &dir, std::vector<String> &files) {
    File root = fs.open(dir);
    if (!root || !root.isDirectory()) return;
    std::vector<String> subdirs;
    while (true) {
        bool isDir;
        String fullPath = root.getNextFileName(&isDir);
        if (fullPath == "") break;
        if (isDir) {
            subdirs.push_back(fullPath);
        } else if (fullPath.endsWith(".sub") || fullPath.endsWith(".SUB")) {
            files.push_back(fullPath);
        }
    }
    root.close();
    std::sort(subdirs.begin(), subdirs.end());
    for (auto &d : subdirs) collect_sub_files(fs, d, files);
    std::sort(files.begin(), files.end());
}

static void list_subdirs(FS &fs, const String &dir, std::vector<String> &out) {
    File root = fs.open(dir);
    if (!root || !root.isDirectory()) return;
    while (true) {
        bool isDir;
        String fullPath = root.getNextFileName(&isDir);
        if (fullPath == "") break;
        if (isDir) out.push_back(fullPath);
    }
    root.close();
    std::sort(out.begin(), out.end());
}

// Recursively search `dir` (up to `depth` levels) for a folder named `name`.
// Some zip extractors wrap the archive content in a folder named after the
// .zip (e.g. `BruceIR3.0-UniversalIR-RF-Full/UniversalIR/...`); this lets the
// DB be found even when it is nested inside such a wrapper. Returns the full
// path of the folder, or "" when not found. Hidden/system folders are skipped.
static String find_named_dir(FS &fs, const String &dir, const String &name, int depth) {
    File d = fs.open(dir);
    if (!d || !d.isDirectory()) return "";
    std::vector<String> subdirs;
    while (true) {
        bool isDir;
        String p = d.getNextFileName(&isDir);
        if (p == "") break;
        if (!isDir) continue;
        String n = p.substring(p.lastIndexOf("/") + 1);
        if (n.equalsIgnoreCase(name)) {
            d.close();
            return p;
        }
        subdirs.push_back(p);
    }
    d.close();
    if (depth <= 0) return "";
    for (auto &sd : subdirs) {
        String n = sd.substring(sd.lastIndexOf("/") + 1);
        if (n.startsWith(".")) continue;
        String r = find_named_dir(fs, sd, name, depth - 1);
        if (r != "") return r;
    }
    return "";
}

// DB root for the module. Uses /UniversalRF directly when present, otherwise
// scans for a folder with that name nested under the FS root (wrapper folder
// created by the extractor). Falls back to /UniversalRF when not found.
static String find_db_root(FS &fs, const String &name) {
    String direct = "/" + name;
    if (fs.exists(direct)) return direct;
    String found = find_named_dir(fs, "/", name, 4);
    return (found != "") ? found : direct;
}

static int g_rf_repeat = 1;

// Send a .sub file. Returns true when the file carried a sendable signal.
// Reuses Bruce's standard read/transmit pipeline.
static bool send_sub_file(FS &fs, const String &path, int &status) {
    // Bruteforce-style RAW files (1-2 MB "chaos"/recording files in the Full
    // DB) can exhaust the heap when fully buffered by readSubFile. Skip them.
    File f = fs.open(path);
    if (!f) {
        status = 0;
        return false;
    }
    size_t sz = f.size();
    f.close();
    if (sz > MAX_SUB_FILE_BYTES) {
        status = -1;
        return false;
    }
    RfCodes data;
    if (!readSubFile(&fs, path, data)) return false;
    if (data.frequency == 0 || data.protocol.length() == 0) return false;
    bool ok = false;
    for (int r = 0; r < g_rf_repeat; r++) {
        ok = txSubFile(data, true);
        if (r < g_rf_repeat - 1) delay(120);
        if (check(EscPress)) break;
    }
    return ok;
}

// ---- Grid metrics / rendering (mirrors UniversalIR) ----------------------

struct GridMetrics {
    int cols, rows, cellW, cellH, gridX, gridY, pad, perPage;
};

static GridMetrics compute_grid_metrics() {
    GridMetrics m;
    const int HEADER = 46;
    int availW = tftWidth - 8;
    int availH = tftHeight - HEADER - 26;
    m.pad = 5;
    m.cols = (tftWidth > tftHeight) ? 4 : 2;
    int targetH = (tftWidth > tftHeight) ? 34 : 48;
    int rows = 2;
    int rowH = (availH - m.pad * (rows + 1)) / rows;
    while (rows < 6 && rowH >= targetH) {
        rows++;
        rowH = (availH - m.pad * (rows + 1)) / rows;
    }
    while (rows > 2 && rowH < 26) {
        rows--;
        rowH = (availH - m.pad * (rows + 1)) / rows;
    }
    m.rows = rows;
    m.cellH = rowH;
    m.cellW = (availW - m.pad * (m.cols + 1)) / m.cols;
    m.gridX = (tftWidth - (m.cols * m.cellW + (m.cols + 1) * m.pad)) / 2;
    m.gridY = HEADER;
    m.perPage = m.cols * m.rows;
    return m;
}

static void render_page(
    const GridMetrics &m, const std::vector<String> &labels, int total, int page, int sel
) {
    int pages = (total + m.perPage - 1) / m.perPage;
    int areaW = m.cols * m.cellW + (m.cols + 1) * m.pad;
    int areaH = m.rows * m.cellH + (m.rows + 1) * m.pad;
    tft.fillRect(m.gridX, m.gridY, areaW, areaH, bruceConfig.bgColor);

    for (int i = 0; i < m.perPage; i++) {
        int bi = page * m.perPage + i;
        if (bi >= total) continue;
        int col = i % m.cols;
        int row = i / m.cols;
        int x = m.gridX + m.pad + col * (m.cellW + m.pad);
        int y = m.gridY + m.pad + row * (m.cellH + m.pad);
        bool selc = (bi == sel);
        bool isFav = labels[bi].startsWith("★");
        uint16_t fg = selc ? bruceConfig.bgColor : (isFav ? bruceConfig.secColor : bruceConfig.priColor);
        uint16_t bg = selc ? bruceConfig.priColor : bruceConfig.bgColor;
        uint16_t border = selc ? TFT_WHITE : (isFav ? bruceConfig.priColor : bruceConfig.secColor);
        tft.fillRoundRect(x, y, m.cellW, m.cellH, 4, bg);
        tft.drawRoundRect(x, y, m.cellW, m.cellH, 4, border);
        if (selc) {
            tft.fillRect(x + 2, y + 3, 3, m.cellH - 6, bruceConfig.secColor);
        } else if (isFav) {
            tft.fillRect(x + 2, y + 4, 2, m.cellH - 8, bruceConfig.priColor);
        }
        String label = labels[bi];
        tft.setTextColor(fg, bg);
        tft.setTextDatum(MC_DATUM);
        tft.setTextFont(FP);
        tft.setTextSize(1);
        while (label.length() > 0 && tft.textWidth(label) > m.cellW - 10) label.remove(label.length() - 1);
        if (label.length() != labels[bi].length()) label += "~";
        tft.drawString(label, x + m.cellW / 2, y + m.cellH / 2);
    }

    tft.drawFastHLine(8, tftHeight - 21, tftWidth - 16, TFT_DARKGREY);
    tft.setTextColor(bruceConfig.secColor, bruceConfig.bgColor);
    tft.setTextFont(FP);
    tft.setTextSize(1);
    tft.setTextDatum(MC_DATUM);
    tft.drawString("OK=send  Hold=fav  ESC=back", tftWidth / 2, tftHeight - 13);

    tft.setTextColor(bruceConfig.priColor, bruceConfig.bgColor);
    tft.setTextFont(FP);
    tft.setTextSize(1);
    tft.setTextDatum(BR_DATUM);
    String pg = String(page + 1) + "/" + String(pages);
    tft.drawString(pg, tftWidth - 8, tftHeight - 4);
    String seld = labels[sel];
    while (seld.length() > 0 && tft.textWidth(seld) > tftWidth / 2 - 8) seld.remove(seld.length() - 1);
    if (seld.length() != labels[sel].length()) seld += "~";
    tft.setTextDatum(BL_DATUM);
    tft.drawString(seld, 8, tftHeight - 4);
}

// Human-readable label from a file/folder name: strip the .sub extension, drop
// recording prefixes, turn separators into spaces.
static String pretty_name(String s) {
    if (s.endsWith(".sub")) s.remove(s.length() - 4);
    else if (s.endsWith(".SUB")) s.remove(s.length() - 4);
    if (s.startsWith("RAW-RECORDING")) s = "Recording " + s.substring(13);
    else if (s.startsWith("RAW_RECORDING")) s = "Recording " + s.substring(13);
    else if (s.startsWith("RAW-")) s.remove(0, 4);
    else if (s.startsWith("RAW_")) s.remove(0, 4);
    s.replace('_', ' ');
    s.replace('-', ' ');
    while (s.indexOf("  ") >= 0) s.replace("  ", " ");
    s.trim();
    if (s.length() == 0) s = "?";
    return s;
}

static std::vector<String> labels_for(const std::vector<String> &files) {
    std::vector<String> labels;
    for (auto &fp : files) {
        String name = fp.substring(fp.lastIndexOf("/") + 1);
        labels.push_back(pretty_name(name));
    }
    return labels;
}

// Vertical navigation across pages: Up/Down move by column and stay on the
// same page unless at an edge, where they flow to the adjacent page. Wrap to
// the other end only at the very first/last cell, like the rest of Bruce.
static int grid_move_up(int sel, int total, const GridMetrics &m) {
    int col = sel % m.cols;
    int row = sel / m.cols;
    if (row > 0) return sel - m.cols;
    int page = sel / m.perPage;
    if (page > 0) {
        int prevLast = page * m.perPage - 1;
        int t = prevLast - (prevLast % m.cols) + col;
        return (t < total) ? t : total - 1;
    }
    if (col == 0) return total - 1;
    int lastRowFirst = (total - 1) - ((total - 1) % m.cols);
    int t = lastRowFirst + col;
    return (t < total) ? t : total - 1;
}

static int grid_move_down(int sel, int total, const GridMetrics &m) {
    int row = sel / m.cols;
    int nsel = sel + m.cols;
    if (row < m.rows - 1) return (nsel < total) ? nsel : total - 1;
    if (sel == total - 1) return 0;
    return (nsel < total) ? nsel : total - 1;
}

// Render + navigate a paged grid of labels. `on_select(sel)` runs on a short SEL
// press; return true from it to exit the grid (ESC also exits). When `on_long`
// is provided, HOLDING SEL (~750ms) runs it instead (used to toggle favorites /
// remove history entries).
static void grid_navigate(
    const std::vector<String> &labels, const String &title,
    const std::function<bool(int)> &on_select, const std::function<void(int)> &on_long = nullptr
) {
    if (labels.empty()) return;
    int total = labels.size();
    GridMetrics m = compute_grid_metrics();
    int sel = 0;
    int page = 0;
    unsigned long openTs = millis();

    drawMainBorderWithTitle(title);
    render_page(m, labels, total, page, sel);

    while (true) {
#ifdef HAS_3_BUTTONS
        if (EscPress && PrevPress) EscPress = false;
#endif
        if (check(EscPress)) break;

        bool moved = false;
#ifdef HAS_ENCODER
        int32_t rot = drainRotarySteps();
        if (rot != 0) {
            check(PrevPress);
            check(NextPress);
            check(UpPress);
            check(DownPress);
            int dir = (rot > 0) ? -1 : 1;
            int steps = (rot > 0) ? (int)rot : (int)-rot;
            for (int i = 0; i < steps; i++) sel = (sel + dir + total) % total;
            moved = true;
            vTaskDelay(4 / portTICK_PERIOD_MS);
        } else
#endif
        {
            if (check(PrevPress)) {
                sel = (sel - 1 + total) % total;
                moved = true;
            }
            if (check(NextPress)) {
                sel = (sel + 1) % total;
                moved = true;
            }
            if (check(UpPress)) {
                sel = grid_move_up(sel, total, m);
                moved = true;
            }
            if (check(DownPress)) {
                sel = grid_move_down(sel, total, m);
                moved = true;
            }
            if (check(NextPagePress)) {
                sel = (sel + m.perPage) % total;
                moved = true;
            }
            if (check(PrevPagePress)) {
                int np = (sel - m.perPage) % total;
                if (np < 0) np += total;
                sel = np;
                moved = true;
            }
            vTaskDelay(10 / portTICK_PERIOD_MS);
        }

        int newPage = sel / m.perPage;
        if (newPage != page) {
            page = newPage;
            moved = true;
        }
        if (moved) render_page(m, labels, total, page, sel);

        // Short tap = select, hold ~750ms = long press (on_long). Some boards
        // re-set SelPress every ~200ms while the button is held, so the press is
        // considered released once SelPress stays clear for 60ms.
        if (millis() - openTs > 600 && SelPress) {
            unsigned long firstSeen = millis();
            unsigned long lastSeen = firstSeen;
            bool escaped = false;
            while (millis() - lastSeen < 60) {
                if (SelPress) {
                    lastSeen = millis();
                    SelPress = false;
                    AnyKeyPress = false;
                    SerialCmdPress = false;
                }
                if (EscPress) {
                    escaped = true;
                    break;
                }
                vTaskDelay(pdMS_TO_TICKS(10));
            }
            if (escaped) {
                EscPress = false;
                break;
            }
            bool isLong = (lastSeen - firstSeen >= LONG_PRESS_MS);
            if (isLong) {
                if (on_long != nullptr) on_long(sel);
                drawMainBorderWithTitle(title);
                render_page(m, labels, total, page, sel);
                openTs = millis();
            } else {
                if (on_select(sel)) break;
                returnToMenu = false;
                m = compute_grid_metrics();
                page = sel / m.perPage;
                drawMainBorderWithTitle(title, true);
                render_page(m, labels, total, page, sel);
                openTs = millis();
            }
        }
    }
}

// Grid screen for the .sub files inside one device folder. Short SEL sends the
// signal (and records it in Recent); HOLDING SEL toggles Favorites.
static void sub_grid(FS &fs, const std::vector<String> &files, const String &title) {
    if (files.empty()) {
        displayError("No .sub files found");
        delay(1200);
        return;
    }

    String favFile = g_rf_root + "/favorites.txt";
    String recFile = g_rf_root + "/recent.txt";

    std::vector<String> labels = labels_for(files);
    std::vector<HistEntry> favs = hist_load(fs, favFile);
    for (size_t i = 0; i < labels.size(); i++) {
        if (hist_has(favs, files[i], labels[i])) labels[i] = "★ " + labels[i];
    }
    labels.push_back("Back");

    grid_navigate(
        labels,
        title,
        [&fs, &files, &labels, &recFile](int sel) {
            if (sel >= (int)files.size()) return true;
            String clean = labels[sel];
            if (clean.startsWith("★ ")) clean.remove(0, 2);
            int status = 0;
            if (send_sub_file(fs, files[sel], status)) {
                displaySuccess("Sent " + clean);
                delay(600);
                std::vector<HistEntry> rec = hist_load(fs, recFile);
                hist_add(rec, files[sel], clean, false, HIST_RECENT_CAP);
                hist_save(fs, recFile, rec);
            } else if (status == -1) {
                displayError("File too big to send");
                delay(900);
            } else {
                displayError("Failed to send");
                delay(600);
            }
            return false;
        },
        [&fs, &files, &labels, &favFile](int sel) {
            if (sel >= (int)files.size()) return;
            String clean = labels[sel];
            if (clean.startsWith("★ ")) clean.remove(0, 2);
            std::vector<HistEntry> favs = hist_load(fs, favFile);
            if (hist_has(favs, files[sel], clean)) {
                hist_remove(favs, files[sel], clean);
                displayWarning("Removed from Favorites");
            } else {
                hist_add(favs, files[sel], clean, false, HIST_FAV_CAP);
                displaySuccess("Added to Favorites");
            }
            hist_save(fs, favFile, favs);
            delay(600);
        }
    );
}

// Grid over a persisted history list (Favorites/Recent). Short SEL replays the
// signal; HOLDING SEL removes the entry.
static void rf_history_grid(FS &fs, const String &file, const String &title, bool favMode) {
    std::vector<HistEntry> list = hist_load(fs, file);
    if (list.empty()) {
        displayError("List is empty");
        delay(1200);
        return;
    }

    std::vector<String> labels;
    for (const auto &e : list) labels.push_back((favMode ? "★ " : "") + e.name);
    labels.push_back("Back");

    grid_navigate(
        labels,
        title,
        [&fs, &list, &labels](int sel) {
            if (sel >= (int)list.size()) return true;
            int status = 0;
            if (send_sub_file(fs, list[sel].path, status)) {
                displaySuccess("Sent " + labels[sel]);
                delay(600);
            } else if (status == -1) {
                displayError("File too big to send");
                delay(900);
            } else {
                displayError("Failed to send");
                delay(600);
            }
            return false;
        },
        [&fs, &list, &file](int sel) {
            if (sel >= (int)list.size()) return;
            std::vector<HistEntry> cur = hist_load(fs, file);
            hist_remove(cur, list[sel].path, list[sel].name);
            hist_save(fs, file, cur);
            displayWarning("Entry removed");
            delay(600);
        }
    );
}

// ---- Built-in generic test signals ---------------------------------------
//
// A "Generic" category that always exists, independent of the DB files on the
// storage, so any board with a working RF module can be tested. Signals go
// through the standard sendRfCommand pipeline (same init/deinit path as the DB
// files).

static void generic_send_raw(uint32_t freq_hz, const std::vector<int> &timings) {
    RfCodes c;
    c.frequency = freq_hz;
    c.protocol = "RAW";
    c.preset = "Ook650Async";
    String data;
    for (size_t i = 0; i < timings.size(); i++) {
        if (i) data += " ";
        data += String(timings[i]);
    }
    c.data = data;
    sendRfCommand(c, true);
}

static void generic_send_keyfob(uint32_t freq_hz, uint64_t key, int bits, int te) {
    RfCodes c;
    c.frequency = freq_hz;
    c.protocol = "Princeton";
    c.preset = "Ook650Async";
    c.key = key;
    c.Bit = bits;
    c.te = te;
    sendRfCommand(c, true);
}

// A ~0.5 s square-wave burst on the given band: checks the TX module and lets a
// receiver / keyfob verify the frequency.
static std::vector<int> carrier_burst(int half_us, int cycles) {
    std::vector<int> t;
    t.reserve((size_t)cycles * 2);
    for (int i = 0; i < cycles; i++) {
        t.push_back(half_us);
        t.push_back(-half_us);
    }
    return t;
}

static void generic_menu() {
    std::vector<String> labels = {
        "Carrier 433 MHz",
        "Carrier 315 MHz",
        "Carrier 868 MHz",
        "OOK Keyfob 433 MHz",
        "OOK Keyfob 315 MHz",
        "Doorbell 433 MHz",
        "Back",
    };
    grid_navigate(labels, "Generic", [](int sel) {
        const char *what = nullptr;
        switch (sel) {
            case 0: generic_send_raw(433920000, carrier_burst(350, 700)); what = "Carrier 433 MHz"; break;
            case 1: generic_send_raw(315000000, carrier_burst(350, 700)); what = "Carrier 315 MHz"; break;
            case 2: generic_send_raw(868000000, carrier_burst(350, 700)); what = "Carrier 868 MHz"; break;
            case 3: generic_send_keyfob(433920000, 0x5A5A5A, 24, 333); what = "OOK Keyfob 433 MHz"; break;
            case 4: generic_send_keyfob(315000000, 0x5A5A5A, 24, 333); what = "OOK Keyfob 315 MHz"; break;
            case 5:
                generic_send_raw(433920000, {900, -300, 900, -300, 900, -300, 900, -1200,
                                             900, -300, 900, -300, 900, -300, 900, -300});
                what = "Doorbell 433 MHz";
                break;
            default: return true;
        }
        displaySuccess("Sent " + String(what));
        delay(600);
        return false;
    });
}

// Browse the devices (subfolders) of a category. Subfolders that contain
// .sub files directly are listed as grid entries; any deeper nesting is
// flattened by collecting .sub files recursively.
//
// cat_path/title are taken BY VALUE: they alias captured String members of the
// caller's std::function closure (which lives in the shared global `options`
// vector). This function calls options.clear() (see below), which destroys that
// closure, so any reference into it would dangle. Owning a copy here survives
// the clear.
static void browse_devices(FS &fs, String cat_path, String title) {
    std::vector<String> subdirs;
    list_subdirs(fs, cat_path, subdirs);

    // Collect only direct .sub files at the category level (flat categories).
    std::vector<String> direct;
    {
        File root = fs.open(cat_path);
        if (root && root.isDirectory()) {
            while (true) {
                bool isDir;
                String fullPath = root.getNextFileName(&isDir);
                if (fullPath == "") break;
                if (!isDir && (fullPath.endsWith(".sub") || fullPath.endsWith(".SUB"))) {
                    direct.push_back(fullPath);
                }
            }
        }
        root.close();
        std::sort(direct.begin(), direct.end());
    }

    // Custom folders with only direct .sub files open immediately
    if (subdirs.empty()) {
        if (!direct.empty()) {
            sub_grid(fs, direct, title);
        } else {
            displayError("No .sub files found");
            delay(1200);
        }
        return;
    }

    int lastIdx = 0;
    while (true) {
        std::vector<Option> localOpts;
        int chosen = -1;
        int brandsBtn = -1, directBtn = -1;
        if (!subdirs.empty()) {
            brandsBtn = localOpts.size();
            localOpts.push_back({"Brands (" + String(subdirs.size()) + ")", [&chosen, brandsBtn]() { chosen = brandsBtn; }});
        }
        if (!direct.empty()) {
            directBtn = localOpts.size();
            localOpts.push_back({"Direct signals (" + String(direct.size()) + ")", [&chosen, directBtn]() { chosen = directBtn; }});
        }
        int backBtn = localOpts.size();
        localOpts.push_back({"Back", [&chosen, backBtn]() { chosen = backBtn; }});

        lastIdx = loopOptions(localOpts, MENU_TYPE_SUBMENU, title.c_str(), lastIdx);
        if (lastIdx < 0 || chosen < 0 || chosen == backBtn) break;

        if (chosen == brandsBtn) {
            std::vector<String> paths;
            std::vector<String> labels;
            for (auto &d : subdirs) {
                paths.push_back(d);
                labels.push_back(pretty_name(d.substring(d.lastIndexOf("/") + 1)));
            }
            labels.push_back("Back");
            grid_navigate(labels, title, [&fs, &paths](int sel) {
                if (sel >= (int)paths.size()) return true;
                std::vector<String> files;
                collect_sub_files(fs, paths[sel], files);
                if (files.empty()) {
                    displayError("No .sub files found");
                    delay(1200);
                    return false;
                }
                sub_grid(fs, files, pretty_name(paths[sel].substring(paths[sel].lastIndexOf("/") + 1)));
                return false;
            });
        } else if (chosen == directBtn) {
            sub_grid(fs, direct, title);
        }
    }
}

// Sweep the configured CC1101 band, aggregate the best RSSI per known
// frequency, and show the strong ones as a selectable list. Sets rfFreq on pick.
static void rf_freq_scanner() {
    if (bruceConfigPins.rfModule != CC1101_SPI_MODULE) {
        displayError("Scanner needs CC1101");
        delay(1500);
        return;
    }
    if (!initRfModule("rx")) {
        displayError("RF init failed");
        delay(1500);
        return;
    }
    int arraySize = sizeof(subghz_frequency_list) / sizeof(subghz_frequency_list[0]);
    int lo = range_limits[bruceConfigPins.rfScanRange][0];
    int hi = range_limits[bruceConfigPins.rfScanRange][1];
    if (lo < 0) lo = 0;
    if (hi >= arraySize) hi = arraySize - 1;

    std::vector<float> bestRssi(arraySize, -100);
    const int passes = 3;

    drawMainBorderWithTitle("Freq Scanner");
    tft.setTextColor(bruceConfig.priColor, bruceConfig.bgColor);
    tft.setTextFont(FP);
    tft.setTextSize(1);

    for (int p = 0; p < passes; p++) {
        for (int i = lo; i <= hi; i++) {
            if (check(EscPress)) {
                deinitRfModule();
                return;
            }
            setMHZ(subghz_frequency_list[i]);
            vTaskDelay(5 / portTICK_PERIOD_MS);
            int rssi = ELECHOUSE_cc1101.getRssi();
            if (rssi > (int)bestRssi[i]) bestRssi[i] = rssi;
        }
        // Progress bar.
        int totalSteps = (hi - lo + 1) * passes;
        int done = (p + 1) * (hi - lo + 1);
        tft.fillRect(18, tftHeight - 34, tftWidth - 36, 10, bruceConfig.bgColor);
        tft.fillRect(18, tftHeight - 34, (int)((long)(tftWidth - 36) * done / totalSteps), 10, bruceConfig.priColor);
        tft.drawString("Scanning " + String(p + 1) + "/" + String(passes), 4, tftHeight - 22);
    }
    deinitRfModule();

    std::vector<String> labels;
    std::vector<float> freqs;
    for (int i = lo; i <= hi; i++) {
        if (bestRssi[i] > -75) {
            freqs.push_back(subghz_frequency_list[i]);
            labels.push_back(String(subghz_frequency_list[i], 2) + " MHz (" + String((int)bestRssi[i]) + "dBm)");
        }
    }
    if (freqs.empty()) {
        displayError("No signal found");
        delay(1500);
        return;
    }
    labels.push_back("Back");
    grid_navigate(labels, "Frequencies found", [freqs](int sel) {
        if (sel >= (int)freqs.size()) return true;
        bruceConfigPins.rfFreq = freqs[sel];
        bruceConfigPins.saveFile();
        displaySuccess("RX set to " + String(freqs[sel], 2) + " MHz");
        delay(900);
        return false;
    });
}

static void show_categories() {
    FS *fsPtr = nullptr;
#if defined(UNIVERSAL_RF_LITTLEFS_ONLY)
    if (setupLittleFS()) {
        fsPtr = &LittleFS;
    }
#else
    if (setupSdCard()) {
        fsPtr = &SD;
    } else if (setupLittleFS()) {
        fsPtr = &LittleFS;
    }
#endif
    if (fsPtr == nullptr) {
        displayError("No storage found");
        delay(1500);
        return;
    }

    FS &fs = *fsPtr;

    // Title splash — sleek & skippable
    tft.fillRect(0, 0, tftWidth, tftHeight, bruceConfig.bgColor);
    tft.drawRoundRect(14, tftHeight / 2 - 36, tftWidth - 28, 72, 6, bruceConfig.priColor);
    tft.fillRect(16, tftHeight / 2 - 32, 4, 64, bruceConfig.secColor);
    tft.setTextColor(bruceConfig.priColor, bruceConfig.bgColor);
    tft.setTextFont(FM);
    tft.setTextSize(2);
    tft.setTextDatum(MC_DATUM);
    tft.drawString("Universal RF", tftWidth / 2, tftHeight / 2 - 12);
    tft.setTextColor(bruceConfig.secColor, bruceConfig.bgColor);
    tft.setTextFont(FP);
    tft.setTextSize(1);
    tft.drawString("xeNIT firmware  by bollgio", tftWidth / 2, tftHeight / 2 + 16);
    uint32_t splash_t0 = millis();
    while (millis() - splash_t0 < 650) {
        if (check(AnyKeyPress)) break;
        vTaskDelay(pdMS_TO_TICKS(15));
    }

    g_rf_root = find_db_root(fs, "UniversalRF");
    String dbRoot = g_rf_root;
    String assetsRoot = g_rf_root + "/assets";
    bool hasDB = fs.exists(dbRoot);

    std::vector<String> cats;
    if (hasDB) {
        String roots[2] = {assetsRoot, dbRoot};
        for (int r = 0; r < 2; r++) {
            File root = fs.open(roots[r]);
            if (!root || !root.isDirectory()) continue;
            while (true) {
                bool isDir;
                String fullPath = root.getNextFileName(&isDir);
                if (fullPath == "") break;
                if (isDir) {
                    String name = fullPath.substring(fullPath.lastIndexOf("/") + 1);
                    if (name.equalsIgnoreCase("assets")) continue; // skip meta-folder
                    bool dup = false;
                    for (auto &c : cats) {
                        if (c.equalsIgnoreCase(name)) {
                            dup = true;
                            break;
                        }
                    }
                    if (!dup) cats.push_back(fullPath);
                }
            }
            root.close();
        }
    }

    auto open_general_rf = [&]() {
        int lastIdx = 0;
        while (true) {
            std::vector<Option> localOpts;
            int chosen = -1;
            int favIdx = -1, recIdx = -1;
            String favFile = g_rf_root + "/favorites.txt";
            String recFile = g_rf_root + "/recent.txt";
            if (hasDB) {
                std::vector<HistEntry> favs = hist_load(fs, favFile);
                std::vector<HistEntry> recs = hist_load(fs, recFile);
                favIdx = localOpts.size();
                localOpts.push_back({"★ Favorites (" + String(favs.size()) + ")", [&chosen, favIdx]() { chosen = favIdx; }});
                recIdx = localOpts.size();
                localOpts.push_back({"Recent (" + String(recs.size()) + ")", [&chosen, recIdx]() { chosen = recIdx; }});
            }
            int genIdx = localOpts.size();
            localOpts.push_back({"Generic", [&chosen, genIdx]() { chosen = genIdx; }});
            int repIdx = localOpts.size();
            localOpts.push_back({"Repeat: " + String(g_rf_repeat) + "x", [&chosen, repIdx]() { chosen = repIdx; }});
            int backIdx = localOpts.size();
            localOpts.push_back({"Back", [&chosen, backIdx]() { chosen = backIdx; }});

            lastIdx = loopOptions(localOpts, MENU_TYPE_SUBMENU, "General RF", lastIdx);
            if (lastIdx < 0 || chosen < 0 || chosen == backIdx) break;

            if (chosen == favIdx) rf_history_grid(fs, favFile, "Favorites", true);
            else if (chosen == recIdx) rf_history_grid(fs, recFile, "Recent", false);
            else if (chosen == genIdx) generic_menu();
            else if (chosen == repIdx) {
                if (g_rf_repeat == 1) g_rf_repeat = 3;
                else if (g_rf_repeat == 3) g_rf_repeat = 5;
                else if (g_rf_repeat == 5) g_rf_repeat = 10;
                else g_rf_repeat = 1;
            }
        }
        returnToMenu = false;
    };

    auto open_brands_rf = [&]() {
        int lastIdx = 0;
        while (true) {
            std::vector<Option> localOpts;
            int chosen = -1;
            std::vector<String> catPaths;
            std::vector<String> catNames;
            std::vector<String> root_sub;
            int directIdx = -1;

            if (hasDB) {
                for (auto &cat : cats) {
                    String name = cat.substring(cat.lastIndexOf("/") + 1);
                    if (name.equalsIgnoreCase("Generic")) continue;
                    int myIdx = localOpts.size();
                    catPaths.push_back(cat);
                    catNames.push_back(pretty_name(name));
                    localOpts.push_back({pretty_name(name).c_str(), [&chosen, myIdx]() { chosen = myIdx; }});
                }

                File rdir = fs.open(g_rf_root);
                if (rdir && rdir.isDirectory()) {
                    while (true) {
                        bool isDir;
                        String fp = rdir.getNextFileName(&isDir);
                        if (fp == "") break;
                        if (!isDir && (fp.endsWith(".sub") || fp.endsWith(".SUB"))) root_sub.push_back(fp);
                    }
                    rdir.close();
                }
                if (!root_sub.empty()) {
                    directIdx = localOpts.size();
                    localOpts.push_back({"Direct Files (" + String(root_sub.size()) + ")", [&chosen, directIdx]() { chosen = directIdx; }});
                }
            }
            int bruteIdx = localOpts.size();
            localOpts.push_back({"Bruteforce", [&chosen, bruteIdx]() { chosen = bruteIdx; }});
            int scanIdx = localOpts.size();
            localOpts.push_back({"Freq Scanner", [&chosen, scanIdx]() { chosen = scanIdx; }});
            int backIdx = localOpts.size();
            localOpts.push_back({"Back", [&chosen, backIdx]() { chosen = backIdx; }});

            lastIdx = loopOptions(localOpts, MENU_TYPE_SUBMENU, "Brands & DB", lastIdx);
            if (lastIdx < 0 || chosen < 0 || chosen == backIdx) break;

            if (chosen == bruteIdx) rf_bruteforce();
            else if (chosen == scanIdx) rf_freq_scanner();
            else if (chosen == directIdx) sub_grid(fs, root_sub, "Direct Files");
            else if (chosen < (int)catPaths.size()) {
                browse_devices(fs, catPaths[chosen], catNames[chosen]);
            }
        }
        returnToMenu = false;
    };

    auto open_settings_rf = [&]() {
        int lastIdx = 0;
        while (true) {
            std::vector<Option> localOpts;
            int chosen = -1;
            localOpts.push_back({"RF TX Pin",     [&chosen]() { chosen = 0; }});
            localOpts.push_back({"RF RX Pin",     [&chosen]() { chosen = 1; }});
            localOpts.push_back({"RF Module",     [&chosen]() { chosen = 2; }});
            localOpts.push_back({"RF Frequency",  [&chosen]() { chosen = 3; }});
            localOpts.push_back({"RF TX Repeats", [&chosen]() { chosen = 4; }});
            localOpts.push_back({"Repeat: " + String(g_rf_repeat) + "x", [&chosen]() { chosen = 5; }});
            localOpts.push_back({"Orientation",   [&chosen]() { chosen = 6; }});
            localOpts.push_back({"Cyber Themes",  [&chosen]() { chosen = 7; }});
            localOpts.push_back({"Back",          [&chosen]() { chosen = 8; }});

            lastIdx = loopOptions(localOpts, MENU_TYPE_SUBMENU, "RF Settings", lastIdx);
            if (lastIdx < 0 || chosen < 0 || chosen == 8) break;

            if (chosen == 0) gsetRfTxPin(true);
            else if (chosen == 1) gsetRfRxPin(true);
            else if (chosen == 2) setRFModuleMenu();
            else if (chosen == 3) setRFFreqMenu();
            else if (chosen == 4) setRfTxRepeats();
            else if (chosen == 5) {
                if (g_rf_repeat == 1) g_rf_repeat = 3;
                else if (g_rf_repeat == 3) g_rf_repeat = 5;
                else if (g_rf_repeat == 5) g_rf_repeat = 10;
                else g_rf_repeat = 1;
            }
            else if (chosen == 6) gsetRotation(true);
            else if (chosen == 7) cyberThemeMenu();
            returnToMenu = false;
        }
        returnToMenu = false;
    };

    int hubIdx = 0;
    returnToMenu = false;
    while (!returnToMenu) {
        std::vector<Option> hubOpts;
        int chosen = -1;
        hubOpts.push_back({"General",     [&chosen]() { chosen = 0; }});
        hubOpts.push_back({"Brands / DB", [&chosen]() { chosen = 1; }});
        hubOpts.push_back({"Settings",    [&chosen]() { chosen = 2; }});
        hubOpts.push_back({"Main Menu",   [&chosen]() { chosen = 3; }});
        hubIdx = loopOptions(hubOpts, MENU_TYPE_SUBMENU, "Universal RF", hubIdx);
        if (hubIdx < 0 || chosen < 0 || chosen == 3) {
            returnToMenu = true;
            break;
        }
        if (chosen == 0) open_general_rf();
        else if (chosen == 1) open_brands_rf();
        else if (chosen == 2) open_settings_rf();
    }
}

void universalRFcodes() {
    show_categories();
}
