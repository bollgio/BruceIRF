#include "ir_tools_extra.h"
#include "TV-B-Gone.h"
#include "custom_ir.h"
#include "core/display.h"
#include "core/mykeyboard.h"
#include "ir_utils.h"
#include <IRrecv.h>
#include <IRremoteESP8266.h>
#include <IRsend.h>
#include <IRutils.h>
#include <globals.h>

static bool check_ir_pin_valid(int pin, const char *label) {
    if (pin < 0) {
        displayError(String("No IR ") + label + " pin");
        delay(1200);
        return false;
    }
    return true;
}

static String decode_proto_label(const decode_results &r) {
    switch (r.decode_type) {
        case decode_type_t::RC5:     return (r.command > 0x3F) ? "RC5X" : "RC5";
        case decode_type_t::RC6:     return "RC6";
        case decode_type_t::SAMSUNG: return "Samsung32";
        case decode_type_t::SONY:
            if (r.address > 0xFF) return "SIRC20";
            if (r.address > 0x1F) return "SIRC15";
            return "SIRC";
        case decode_type_t::NEC:     return (r.address > 0xFF) ? "NECext" : "NEC";
        case decode_type_t::UNKNOWN: return "RAW/Unknown";
        default: return typeToString(r.decode_type, r.repeat);
    }
}

void ir_signal_inspector() {
    if (!check_ir_pin_valid(bruceConfigPins.irRx, "RX")) return;

    IRrecv irrecv(bruceConfigPins.irRx, SAFE_STACK_BUFFER_SIZE / 2, 50);
    irrecv.enableIRIn();

    tft.fillScreen(bruceConfig.bgColor);
    drawMainBorderWithTitle("IR Signal Inspector");

    tft.setTextColor(bruceConfig.priColor, bruceConfig.bgColor);
    tft.setTextFont(FM);
    tft.setTextDatum(TC_DATUM);
    tft.drawString("Point remote & press", tftWidth / 2, 34);
    tft.setTextColor(bruceConfig.secColor, bruceConfig.bgColor);
    tft.setTextFont(FP);
    tft.drawString("Waiting on GPIO " + String(bruceConfigPins.irRx), tftWidth / 2, 58);
    tft.drawString("ESC to exit", tftWidth / 2, tftHeight - 16);

    int capCount = 0;

    while (true) {
        decode_results results;
        if (irrecv.decode(&results)) {
            capCount++;
            String proto = decode_proto_label(results);

            tft.fillRect(8, 28, tftWidth - 16, tftHeight - 36, bruceConfig.bgColor);
            tft.setTextDatum(TL_DATUM);
            tft.setTextFont(FM);
            tft.setTextColor(TFT_GREEN, bruceConfig.bgColor);
            tft.drawString(proto + (results.repeat ? " (R)" : ""), 12, 30);

            tft.setTextFont(FP);
            tft.setTextColor(TFT_WHITE, bruceConfig.bgColor);
            int y = 50;
            if (results.decode_type != decode_type_t::UNKNOWN) {
                tft.drawString("Addr: 0x" + uint64ToString(results.address, 16) +
                               "  Cmd: 0x" + uint64ToString(results.command, 16), 12, y);
                y += 12;
                tft.drawString("Bits: " + String(results.bits) +
                               "  Val: 0x" + uint64ToString(results.value, 16), 12, y);
                y += 14;
            } else {
                tft.drawString("Raw pulses: " + String(results.rawlen), 12, y);
                y += 14;
            }

            // Visual pulse timing bar graph (first 24 intervals)
            if (results.rawbuf && results.rawlen > 1) {
                int bars = min((int)results.rawlen - 1, 24);
                uint32_t maxUs = 1;
                for (int i = 1; i <= bars; i++) {
                    uint32_t us = results.rawbuf[i] * kRawTick;
                    if (us > maxUs) maxUs = us;
                }
                int graphW = tftWidth - 24;
                int graphH = tftHeight - y - 24;
                if (graphH > 14) {
                    int barW = max(2, graphW / bars - 1);
                    for (int i = 1; i <= bars; i++) {
                        uint32_t us = results.rawbuf[i] * kRawTick;
                        int h = max(2, (int)((uint64_t)us * graphH / maxUs));
                        int bx = 12 + (i - 1) * (barW + 1);
                        int by = y + graphH - h;
                        uint16_t col = (i % 2 == 1) ? bruceConfig.priColor : bruceConfig.secColor;
                        tft.fillRect(bx, by, barW, h, col);
                    }
                }
            }

            tft.setTextColor(TFT_DARKGREY, bruceConfig.bgColor);
            tft.setTextDatum(BL_DATUM);
            tft.drawString("ESC=exit", 12, tftHeight - 8);
            tft.setTextDatum(BR_DATUM);
            tft.drawString("#" + String(capCount), tftWidth - 12, tftHeight - 8);
            tft.setTextDatum(TL_DATUM);

            irrecv.resume();
        }
        if (check(EscPress)) break;
        vTaskDelay(pdMS_TO_TICKS(10));
    }

    irrecv.disableIRIn();
    returnToMenu = true;
}

void ir_carrier_tester() {
    if (!check_ir_pin_valid(bruceConfigPins.irTx, "TX")) return;

    const uint32_t freqs[] = {36000, 38000, 40000, 56000};
    const char *labels[] = {"36 kHz (RC5/6)", "38 kHz (NEC/Std)", "40 kHz (Sony)", "56 kHz (High)"};
    int idx = 1; // default 38 kHz

    while (true) {
        tft.fillScreen(bruceConfig.bgColor);
        drawMainBorderWithTitle("IR Carrier Tester");

        tft.setTextFont(FP);
        tft.setTextDatum(TC_DATUM);
        tft.setTextColor(bruceConfig.secColor, bruceConfig.bgColor);
        tft.drawString("TX Pin: GPIO " + String(bruceConfigPins.irTx), tftWidth / 2, 32);

        for (int i = 0; i < 4; i++) {
            int y = 50 + i * 20;
            bool sel = (i == idx);
            if (sel) {
                tft.fillRoundRect(16, y - 2, tftWidth - 32, 18, 4, bruceConfig.priColor);
                tft.setTextColor(bruceConfig.bgColor, bruceConfig.priColor);
            } else {
                tft.setTextColor(TFT_WHITE, bruceConfig.bgColor);
            }
            tft.drawString(labels[i], tftWidth / 2, y + 2);
        }

        tft.setTextColor(bruceConfig.secColor, bruceConfig.bgColor);
        tft.drawString("SEL=Send burst  ESC=back", tftWidth / 2, tftHeight - 14);

        while (true) {
            if (check(EscPress)) { returnToMenu = true; return; }
            if (check(PrevPress) || check(UpPress)) { idx = (idx + 3) % 4; break; }
            if (check(NextPress) || check(DownPress)) { idx = (idx + 1) % 4; break; }
            if (check(SelPress)) {
                uint16_t raw[16];
                for (int k = 0; k < 16; k++) raw[k] = 500;
                IRsend irsend(bruceConfigPins.irTx);
                irsend.begin();
                lock_ir_tx();
                irsend.sendRaw(raw, 16, freqs[idx]);
                unlock_ir_tx();
                displaySuccess("Burst @ " + String(freqs[idx] / 1000) + "kHz");
                delay(500);
                break;
            }
            vTaskDelay(pdMS_TO_TICKS(10));
        }
    }
}

void ir_auto_pwn() {
    if (!check_ir_pin_valid(bruceConfigPins.irTx, "TX")) return;

    struct PwnTarget {
        const char *tag;
        const char *proto;
        const char *addr;
        const char *cmd;
        uint8_t bits;
    };
    const PwnTarget targets[] = {
        {"LG TV PWR",      "NEC",       "04 00 00 00", "08 00 00 00", 32},
        {"Samsung PWR",    "Samsung32", "07 00 00 00", "02 00 00 00", 32},
        {"Samsung OFF",    "Samsung32", "07 00 00 00", "98 00 00 00", 32},
        {"Sony TV PWR",    "SIRC",      "01 00 00 00", "15 00 00 00", 12},
        {"Sony TV MUTE",   "SIRC",      "01 00 00 00", "14 00 00 00", 12},
        {"TCL/RCA PWR",    "RCA",       "0F 00 00 00", "54 00 00 00", 24},
        {"Hisense/NEC",    "NECext",    "04 FB 00 00", "08 F7 00 00", 32},
        {"Philips RC5",    "RC5",       "00 00 00 00", "0C 00 00 00", 12},
        {"Philips RC6",    "RC6",       "00 00 00 00", "0C 00 00 00", 20},
        {"Epson Proj",     "NECext",    "83 55 00 00", "90 6F 00 00", 32},
        {"BenQ Proj",      "NEC",       "00 00 00 00", "02 00 00 00", 32},
        {"LED Strip OFF",  "NEC",       "00 00 00 00", "40 00 00 00", 32},
        {"LED Strip PWR",  "NEC",       "00 00 00 00", "03 00 00 00", 32},
        {"Audio/AVR PWR",  "NEC",       "10 00 00 00", "0C 00 00 00", 32},
    };
    const int total = sizeof(targets) / sizeof(targets[0]);

    tft.fillScreen(bruceConfig.bgColor);
    drawMainBorderWithTitle("AUTO-PWN IR");

    String logs[4] = {"", "", "", ""};
    bool aborted = false;

    for (int i = 0; i < total; i++) {
        if (check(EscPress)) { aborted = true; break; }

        IRCode c;
        c.type = "parsed";
        c.protocol = targets[i].proto;
        c.address = targets[i].addr;
        c.command = targets[i].cmd;
        c.bits = targets[i].bits;
        sendIRCommand(&c, true);

        // Shift terminal log
        for (int k = 0; k < 3; k++) logs[k] = logs[k + 1];
        logs[3] = "[TX] " + String(targets[i].tag) + " (" + String(targets[i].proto) + ") -> OK";

        tft.fillRect(10, 28, tftWidth - 20, tftHeight - 38, bruceConfig.bgColor);
        tft.setTextFont(FP);
        tft.setTextDatum(TL_DATUM);
        for (int k = 0; k < 4; k++) {
            tft.setTextColor(k == 3 ? TFT_GREEN : bruceConfig.secColor, bruceConfig.bgColor);
            tft.drawString(logs[k], 12, 32 + k * 14);
        }

        // Progress bar
        int barW = tftWidth - 28;
        int fillW = (barW - 4) * (i + 1) / total;
        int barY = tftHeight - 36;
        tft.drawRoundRect(14, barY, barW, 12, 3, bruceConfig.priColor);
        tft.fillRect(16, barY + 2, fillW, 8, bruceConfig.priColor);

        tft.setTextDatum(TC_DATUM);
        tft.setTextColor(TFT_WHITE, bruceConfig.bgColor);
        tft.drawString("SWEEP " + String(i + 1) + "/" + String(total) + "  [ESC=ABORT]", tftWidth / 2, tftHeight - 18);

        delay(180);
    }

    if (!aborted) {
        displaySuccess("AUTO-PWN COMPLETE");
        delay(1000);
    }
    returnToMenu = true;
}
