#include "fox_hunt.h"
#include "core/display.h"
#include "core/utils.h"
#include "modules/others/audio.h"
#include "modules/rf/rf_utils.h"
#include <ELECHOUSE_CC1101_SRC_DRV.h>
#include <globals.h>
#include <WiFi.h>

static void foxTone(int rssi, bool enabled) {
    if (!enabled) return;
    // stronger signal -> higher pitch (Geiger-like)
    int f = constrain(map(rssi, -100, -35, 300, 1800), 300, 1800);
    _tone(f, 40);
}

static void foxDrawBar(int rssi, const String &label, const String &sub, bool sound, int fIdx) {
    tft.fillRect(0, 26, tftWidth, tftHeight - 26, bruceConfig.bgColor);
    tft.setTextDatum(TL_DATUM);
    tft.setTextColor(bruceConfig.priColor, bruceConfig.bgColor);
    tft.setTextSize(FM);
    tft.drawString(label, 12, 30);
    tft.setTextSize(FP);
    tft.setTextColor(TFT_DARKGREY, bruceConfig.bgColor);
    tft.drawString(sub, 12, 46);

    tft.setTextColor(TFT_WHITE, bruceConfig.bgColor);
    tft.setTextSize(FM);
    tft.drawString(String(rssi) + " dBm", 12, 64);

    int bx = 12, by = tftHeight / 2 + 6, bw = tftWidth - 24, bh = 22;
    int fw = constrain(map(rssi, -105, -30, 0, bw - 4), 0, bw - 4);
    uint16_t col = rssi > -50 ? TFT_RED : rssi > -70 ? TFT_YELLOW : TFT_GREEN;
    tft.drawRect(bx, by, bw, bh, bruceConfig.secColor);
    tft.fillRect(bx + 2, by + 2, fw, bh - 4, col);

    tft.setTextSize(FP);
    tft.setTextDatum(TC_DATUM);
    tft.setTextColor(bruceConfig.secColor, bruceConfig.bgColor);
    tft.drawString(String("Band ") + fIdx + "  OK=sound " + (sound ? "ON" : "OFF") + "  ESC=exit", tftWidth / 2, tftHeight - 14);
}

static void foxHuntRf() {
    const float freqs[] = {315.00f, 433.92f, 868.35f, 915.00f};
    const char *names[] = {"315 MHz", "433.92 MHz", "868.35 MHz", "915 MHz"};
    int fIdx = 1;
    bool sound = true;
    if (!initRfModule("rx", freqs[fIdx])) {
        displayError("RF init failed");
        delay(1200);
        return;
    }
    int smooth = -110;
    while (true) {
        int rssi = ELECHOUSE_cc1101.getRssi();
        smooth = (smooth * 3 + rssi) / 4;
        foxDrawBar(smooth, names[fIdx], "Sub-GHz RSSI hunter", sound, fIdx + 1);
        if (smooth > -75) foxTone(smooth, sound);

        if (check(EscPress)) break;
        if (check(SelPress)) sound = !sound;
        if (check(PrevPress)) { fIdx = (fIdx + 3) % 4; setMHZ(freqs[fIdx]); }
        if (check(NextPress)) { fIdx = (fIdx + 1) % 4; setMHZ(freqs[fIdx]); }
        vTaskDelay(pdMS_TO_TICKS(50));
    }
    deinitRfModule();
}

static void foxHuntWifi() {
    WiFi.mode(WIFI_STA);
    WiFi.disconnect();
    delay(100);
    int smooth = -100;
    bool sound = true;
    while (true) {
        tft.fillScreen(bruceConfig.bgColor);
        tft.setTextDatum(TL_DATUM);
        tft.setTextColor(bruceConfig.priColor, bruceConfig.bgColor);
        tft.setTextSize(FP);
        tft.drawString("Scanning WiFi...", 12, 30);
        int n = WiFi.scanNetworks(false, false);
        int best = -120;
        String bestName = "-";
        for (int i = 0; i < n; i++) {
            int r = WiFi.RSSI(i);
            if (r > best) { best = r; bestName = WiFi.SSID(i); }
        }
        if (n > 0) {
            smooth = (smooth * 2 + best) / 3;
            foxDrawBar(smooth, bestName.length() ? bestName : "(hidden)", String(n) + " APs  WiFi RSSI hunter", sound, 0);
            if (smooth > -75) foxTone(smooth, sound);
        }
        if (check(EscPress)) break;
        if (check(SelPress)) sound = !sound;
        vTaskDelay(pdMS_TO_TICKS(60));
    }
    WiFi.scanDelete();
}

void fox_hunt_menu() {
    std::vector<Option> opts = {
        {"Sub-GHz RSSI",  foxHuntRf},
        {"WiFi RSSI",     foxHuntWifi},
        {"Back",          []() {}},
    };
    loopOptions(opts, MENU_TYPE_SUBMENU, "Fox Hunt");
    returnToMenu = true;
}
