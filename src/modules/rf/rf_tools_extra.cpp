#include "rf_tools_extra.h"
#include "rf_send.h"
#include "rf_utils.h"
#include "core/display.h"
#include "core/mykeyboard.h"
#include "core/sd_functions.h"
#include <ELECHOUSE_CC1101_SRC_DRV.h>
#include <driver/rmt_rx.h>
#include <globals.h>

void rf_weather_station_rx() {
    if (bruceConfigPins.rfModule != CC1101_SPI_MODULE) {
        displayError("Needs CC1101");
        delay(1200);
        return;
    }

    if (!initRfModule("rx", 433.92)) {
        displayError("RF init failed");
        delay(1200);
        return;
    }

    rmt_channel_handle_t rx_ch = setup_rf_rx();
    if (rx_ch == NULL) {
        deinitRfModule();
        return;
    }

    QueueHandle_t receive_queue = xQueueCreate(1, sizeof(rmt_rx_done_event_data_t));
    if (receive_queue == NULL) {
        rmt_del_channel(rx_ch);
        deinitRfModule();
        return;
    }

    rmt_rx_event_callbacks_t cbs = {
        .on_recv_done = [](rmt_channel_t *ch, const rmt_rx_done_event_data_t *edata, void *user_data) -> bool {
            BaseType_t wake = pdFALSE;
            xQueueSendFromISR((QueueHandle_t)user_data, edata, &wake);
            return wake == pdTRUE;
        },
    };
    rmt_rx_register_event_callbacks(rx_ch, &cbs, receive_queue);
    rmt_enable(rx_ch);

    rmt_receive_config_t recv_cfg = {
        .signal_range_min_ns = 200,
        .signal_range_max_ns = 12000000,
    };
    static rmt_symbol_word_t w_buf[256];
    rmt_receive(rx_ch, w_buf, sizeof(w_buf), &recv_cfg);

    tft.fillScreen(bruceConfig.bgColor);
    drawMainBorderWithTitle("Weather 433MHz RX");

    tft.setTextColor(bruceConfig.priColor, bruceConfig.bgColor);
    tft.setTextFont(FM);
    tft.setTextDatum(TC_DATUM);
    tft.drawString("Listening 433.92 MHz", tftWidth / 2, 34);
    tft.setTextColor(bruceConfig.secColor, bruceConfig.bgColor);
    tft.setTextFont(FP);
    tft.drawString("Waiting for outdoor sensor...", tftWidth / 2, 56);
    tft.drawString("ESC to exit", tftWidth / 2, tftHeight - 16);

    int packetCount = 0;

    while (true) {
        rmt_rx_done_event_data_t rx_data;
        if (xQueueReceive(receive_queue, &rx_data, 0) == pdPASS) {
            rmt_symbol_word_t *items = rx_data.received_symbols;
            int count = rx_data.num_symbols;

            if (count >= 36) {
                int lastRssi = ELECHOUSE_cc1101.getRssi();
                uint64_t bits = 0;
                int bitCount = 0;
                for (int i = 0; i < count && bitCount < 40; i++) {
                    uint32_t dur0 = (uint32_t)items[i].duration0 * 10;
                    uint32_t dur1 = (uint32_t)items[i].duration1 * 10;
                    if (dur0 > 250 && dur0 < 800) {
                        if (dur1 > 700 && dur1 < 1500) {
                            bits = (bits << 1);
                            bitCount++;
                        } else if (dur1 >= 1500 && dur1 < 3000) {
                            bits = (bits << 1) | 1;
                            bitCount++;
                        }
                    }
                }

                if (bitCount >= 36) {
                    uint8_t sid = (bits >> (bitCount - 8)) & 0xFF;
                    uint8_t ch = ((bits >> (bitCount - 12)) & 0x03) + 1;
                    int16_t rawTemp = (bits >> (bitCount - 24)) & 0xFFF;
                    if (rawTemp & 0x800) rawTemp |= 0xF000;
                    float temp = rawTemp / 10.0f;
                    uint8_t hum = (bits >> (bitCount - 32)) & 0xFF;

                    if (temp >= -40.0f && temp <= 60.0f && hum <= 100) {
                        packetCount++;
                        tft.fillRect(8, 28, tftWidth - 16, tftHeight - 36, bruceConfig.bgColor);
                        tft.setTextColor(TFT_GREEN, bruceConfig.bgColor);
                        tft.setTextFont(FM);
                        tft.setTextDatum(TL_DATUM);
                        tft.drawString("SENSOR DETECTED", 12, 30);

                        tft.setTextColor(TFT_WHITE, bruceConfig.bgColor);
                        tft.setTextFont(FP);
                        int y = 50;
                        tft.drawString("ID: 0x" + String(sid, HEX) + "  Ch: " + String(ch), 12, y); y += 16;

                        tft.setTextFont(FM);
                        tft.setTextColor(bruceConfig.priColor, bruceConfig.bgColor);
                        float tempF = temp * 1.8f + 32.0f;
                        tft.drawString(String(temp, 1) + " C / " + String(tempF, 1) + " F", 12, y); y += 18;

                        tft.setTextColor(bruceConfig.secColor, bruceConfig.bgColor);
                        tft.drawString("Humidity: " + String(hum) + " %", 12, y); y += 18;

                        tft.setTextFont(FP);
                        tft.setTextColor(TFT_DARKGREY, bruceConfig.bgColor);
                        tft.drawString("RSSI: " + String(lastRssi) + " dBm  #" + String(packetCount), 12, y);
                        tft.setTextDatum(TC_DATUM);
                        tft.setTextColor(bruceConfig.secColor, bruceConfig.bgColor);
                        tft.drawString("ESC to exit", tftWidth / 2, tftHeight - 16);
                    }
                }
            }
            rmt_receive(rx_ch, w_buf, sizeof(w_buf), &recv_cfg);
        }

        if (check(EscPress)) break;
        vTaskDelay(pdMS_TO_TICKS(10));
    }

    rmt_disable(rx_ch);
    rmt_del_channel(rx_ch);
    vQueueDelete(receive_queue);
    deinitRfModule();
    returnToMenu = true;
}

void rf_noise_meter() {
    if (bruceConfigPins.rfModule != CC1101_SPI_MODULE) {
        displayError("Needs CC1101");
        delay(1200);
        return;
    }

    const float freqs[] = {315.00f, 433.92f, 868.35f, 915.00f};
    int fIdx = 1;
    if (!initRfModule("rx", freqs[fIdx])) {
        displayError("RF init failed");
        delay(1200);
        return;
    }

    int peakRssi = -120;
    int minRssi = 0;

    tft.fillScreen(bruceConfig.bgColor);
    drawMainBorderWithTitle("RF Noise Meter");

    while (true) {
        int rssi = ELECHOUSE_cc1101.getRssi();
        if (rssi > peakRssi) peakRssi = rssi;
        if (rssi < minRssi) minRssi = rssi;

        tft.fillRect(10, 28, tftWidth - 20, tftHeight - 36, bruceConfig.bgColor);
        tft.setTextDatum(TL_DATUM);
        tft.setTextFont(FM);
        tft.setTextColor(bruceConfig.priColor, bruceConfig.bgColor);
        tft.drawString(String(freqs[fIdx], 2) + " MHz", 14, 30);

        tft.setTextFont(FP);
        tft.setTextColor(TFT_WHITE, bruceConfig.bgColor);
        tft.drawString("Live: " + String(rssi) + " dBm   Peak: " + String(peakRssi) + " dBm", 14, 52);
        tft.setTextColor(TFT_DARKGREY, bruceConfig.bgColor);
        tft.drawString("Floor: " + String(minRssi) + " dBm", 14, 66);

        // Bar graph
        int barX = 14;
        int barY = 84;
        int barW = tftWidth - 28;
        int barH = 18;
        int fillW = constrain(map(rssi, -115, -20, 0, barW - 4), 0, barW - 4);
        int peakX = constrain(map(peakRssi, -115, -20, barX + 2, barX + barW - 3), barX + 2, barX + barW - 3);
        uint16_t col = (rssi > -45) ? TFT_RED : (rssi > -70) ? TFT_YELLOW : TFT_GREEN;

        tft.drawRoundRect(barX, barY, barW, barH, 3, bruceConfig.secColor);
        tft.fillRect(barX + 2, barY + 2, fillW, barH - 4, col);
        tft.fillRect(peakX, barY + 2, 2, barH - 4, TFT_WHITE);

        tft.setTextColor(bruceConfig.secColor, bruceConfig.bgColor);
        tft.setTextDatum(TC_DATUM);
        tft.drawString("Prev/Next=Band  SEL=Reset  ESC=Exit", tftWidth / 2, tftHeight - 14);

        if (check(EscPress)) break;
        if (check(SelPress)) { peakRssi = -120; minRssi = 0; }
        if (check(PrevPress)) {
            fIdx = (fIdx + 3) % 4;
            setMHZ(freqs[fIdx]);
            peakRssi = -120;
            minRssi = 0;
        }
        if (check(NextPress)) {
            fIdx = (fIdx + 1) % 4;
            setMHZ(freqs[fIdx]);
            peakRssi = -120;
            minRssi = 0;
        }
        vTaskDelay(pdMS_TO_TICKS(60));
    }

    deinitRfModule();
    returnToMenu = true;
}

void rf_raw_cleaner() {
    FS *fsPtr = nullptr;
    if (setupSdCard()) fsPtr = &SD;
    else if (setupLittleFS()) fsPtr = &LittleFS;

    if (!fsPtr) {
        displayError("No storage found");
        delay(1200);
        return;
    }

    String path = loopSD(*fsPtr, true, "sub", "/");
    if (path.length() == 0) return;

    File f = fsPtr->open(path, FILE_READ);
    if (!f) {
        displayError("Cannot open file");
        delay(1200);
        return;
    }

    String outPath = path;
    if (outPath.endsWith(".sub")) outPath = outPath.substring(0, outPath.length() - 4) + "_clean.sub";
    else outPath += "_clean.sub";

    File out = fsPtr->open(outPath, FILE_WRITE);
    if (!out) {
        f.close();
        displayError("Cannot create file");
        delay(1200);
        return;
    }

    displayInfo("Cleaning RAW...");
    int pulsesTrimmed = 0;

    while (f.available()) {
        String line = f.readStringUntil('\n');
        if (line.endsWith("\r")) line.remove(line.length() - 1);

        if (line.startsWith("RAW_Data:")) {
            String data = line.substring(9);
            data.trim();
            std::vector<long> tokens;
            int start = 0;
            while (start < (int)data.length()) {
                int nextSpace = data.indexOf(' ', start);
                String tok = (nextSpace >= 0) ? data.substring(start, nextSpace) : data.substring(start);
                tok.trim();
                if (tok.length() > 0) tokens.push_back(tok.toInt());
                if (nextSpace < 0) break;
                start = nextSpace + 1;
            }
            while (!tokens.empty() && abs(tokens.front()) > 15000) {
                tokens.erase(tokens.begin());
                pulsesTrimmed++;
            }
            while (!tokens.empty() && abs(tokens.back()) > 15000) {
                tokens.pop_back();
                pulsesTrimmed++;
            }
            out.print("RAW_Data:");
            for (size_t i = 0; i < tokens.size(); i++) {
                out.print(" " + String(tokens[i]));
            }
            out.println();
        } else {
            out.println(line);
        }
    }

    f.close();
    out.close();

    displaySuccess("Trimmed " + String(pulsesTrimmed) + " gaps");
    delay(1500);
    returnToMenu = true;
}

void rf_auto_gates() {
    struct GateWave {
        const char *label;
        uint32_t freq_hz;
        uint64_t key;
        int bits;
        int te;
    };
    const GateWave waves[] = {
        {"433.92 Princeton A", 433920000, 0x5A5A5A, 24, 333},
        {"433.92 Princeton B", 433920000, 0xABCDEF, 24, 350},
        {"433.92 Fixed 12b",   433920000, 0x0555,   12, 320},
        {"868.35 Fixed 24b",   868350000, 0x5A5A5A, 24, 333},
        {"315.00 Fixed 24b",   315000000, 0x5A5A5A, 24, 333},
        {"433.92 Doorbell",    433920000, 0x123456, 24, 400},
    };
    const int total = sizeof(waves) / sizeof(waves[0]);

    tft.fillScreen(bruceConfig.bgColor);
    drawMainBorderWithTitle("AUTO-GATES RF");

    bool aborted = false;
    for (int i = 0; i < total; i++) {
        if (check(EscPress)) { aborted = true; break; }

        tft.fillRect(10, 28, tftWidth - 20, tftHeight - 38, bruceConfig.bgColor);
        tft.setTextDatum(TL_DATUM);
        tft.setTextFont(FM);
        tft.setTextColor(TFT_GREEN, bruceConfig.bgColor);
        tft.drawString("LOCK: " + String(waves[i].freq_hz / 1000000.0, 2) + " MHz", 14, 32);

        tft.setTextFont(FP);
        tft.setTextColor(bruceConfig.secColor, bruceConfig.bgColor);
        tft.drawString("PAYLOAD: " + String(waves[i].label), 14, 54);
        tft.setTextColor(TFT_WHITE, bruceConfig.bgColor);
        tft.drawString("KEY: 0x" + String((uint32_t)waves[i].key, HEX) + "  [" + String(waves[i].bits) + "b]", 14, 68);

        // Animated TX bars
        for (int b = 0; b < 14; b++) {
            int bh = 8 + ((i * 7 + b * 11) % 24);
            tft.fillRect(14 + b * 14, 114 - bh, 10, bh, (b % 2 == 0) ? bruceConfig.priColor : bruceConfig.secColor);
        }

        int barW = tftWidth - 28;
        int fillW = (barW - 4) * (i + 1) / total;
        tft.drawRoundRect(14, tftHeight - 32, barW, 10, 3, bruceConfig.priColor);
        tft.fillRect(16, tftHeight - 30, fillW, 6, bruceConfig.priColor);
        tft.setTextDatum(TC_DATUM);
        tft.drawString("WAVE " + String(i + 1) + "/" + String(total) + " [ESC=STOP]", tftWidth / 2, tftHeight - 16);

        RfCodes c;
        c.frequency = waves[i].freq_hz;
        c.protocol = "Princeton";
        c.preset = "Ook650Async";
        c.key = waves[i].key;
        c.Bit = waves[i].bits;
        c.te = waves[i].te;
        sendRfCommand(c, true);
        delay(120);
    }

    if (!aborted) {
        displaySuccess("RF SWEEP DONE");
        delay(900);
    }
    returnToMenu = true;
}

void rf_ghost_hunter() {
    if (bruceConfigPins.rfModule != CC1101_SPI_MODULE) {
        displayError("Needs CC1101");
        delay(1200);
        return;
    }

    float freq = bruceConfigPins.rfFreq;
    if (!initRfModule("rx", freq)) {
        displayError("RF init failed");
        delay(1200);
        return;
    }

    rmt_channel_handle_t rx_ch = setup_rf_rx();
    if (rx_ch == NULL) { deinitRfModule(); return; }

    QueueHandle_t receive_queue = xQueueCreate(1, sizeof(rmt_rx_done_event_data_t));
    if (receive_queue == NULL) {
        rmt_del_channel(rx_ch);
        deinitRfModule();
        return;
    }

    rmt_rx_event_callbacks_t cbs = {
        .on_recv_done = [](rmt_channel_t *ch, const rmt_rx_done_event_data_t *edata, void *user_data) -> bool {
            BaseType_t wake = pdFALSE;
            xQueueSendFromISR((QueueHandle_t)user_data, edata, &wake);
            return wake == pdTRUE;
        },
    };
    rmt_rx_register_event_callbacks(rx_ch, &cbs, receive_queue);
    rmt_enable(rx_ch);

    rmt_receive_config_t recv_cfg = {
        .signal_range_min_ns = 150,
        .signal_range_max_ns = 12000000,
    };
    static rmt_symbol_word_t g_buf[256];
    rmt_receive(rx_ch, g_buf, sizeof(g_buf), &recv_cfg);

    std::vector<int> capturedPulses;
    int capRssi = -120;
    bool hasLock = false;

    tft.fillScreen(bruceConfig.bgColor);
    drawMainBorderWithTitle("GHOST HUNTER");
    tft.setTextDatum(TC_DATUM);
    tft.setTextFont(FM);
    tft.setTextColor(bruceConfig.priColor, bruceConfig.bgColor);
    tft.drawString("HUNTING " + String(freq, 2) + " MHz", tftWidth / 2, 36);
    tft.setTextFont(FP);
    tft.setTextColor(bruceConfig.secColor, bruceConfig.bgColor);
    tft.drawString("Waiting for RF target...", tftWidth / 2, 60);
    tft.drawString("ESC=Exit", tftWidth / 2, tftHeight - 14);

    while (true) {
        rmt_rx_done_event_data_t rx_data;
        if (xQueueReceive(receive_queue, &rx_data, 0) == pdPASS) {
            rmt_symbol_word_t *items = rx_data.received_symbols;
            int count = rx_data.num_symbols;
            if (count >= 12) {
                capRssi = ELECHOUSE_cc1101.getRssi();
                capturedPulses.clear();
                for (int i = 0; i < count && i < 128; i++) {
                    int d0 = (int)(items[i].duration0 * 10);
                    int d1 = (int)(items[i].duration1 * 10);
                    if (d0 > 0) capturedPulses.push_back(d0);
                    if (d1 > 0) capturedPulses.push_back(-d1);
                }
                hasLock = !capturedPulses.empty();

                tft.fillRect(10, 28, tftWidth - 20, tftHeight - 36, bruceConfig.bgColor);
                tft.setTextDatum(TL_DATUM);
                tft.setTextFont(FM);
                tft.setTextColor(TFT_GREEN, bruceConfig.bgColor);
                tft.drawString("TARGET LOCKED!", 14, 32);

                tft.setTextFont(FP);
                tft.setTextColor(TFT_WHITE, bruceConfig.bgColor);
                tft.drawString("Freq: " + String(freq, 2) + " MHz   RSSI: " + String(capRssi) + " dBm", 14, 54);
                tft.drawString("Pulses: " + String(capturedPulses.size()), 14, 68);

                // Hex-like pulse preview
                String dump = "RAW: ";
                for (size_t i = 0; i < min((size_t)8, capturedPulses.size()); i++) {
                    dump += String(capturedPulses[i]) + " ";
                }
                tft.setTextColor(bruceConfig.secColor, bruceConfig.bgColor);
                tft.drawString(dump, 14, 84);

                tft.setTextDatum(TC_DATUM);
                tft.setTextColor(bruceConfig.priColor, bruceConfig.bgColor);
                tft.drawString("[SEL]=REPLAY   [ESC]=EXIT", tftWidth / 2, tftHeight - 16);
            }
            rmt_receive(rx_ch, g_buf, sizeof(g_buf), &recv_cfg);
        }

        if (hasLock && check(SelPress)) {
            rmt_disable(rx_ch);
            deinitRfModule();

            displayInfo("Replaying target...");
            RfCodes c;
            c.frequency = (uint32_t)(freq * 1000000.0f);
            c.protocol = "RAW";
            c.preset = "Ook650Async";
            String data;
            for (size_t i = 0; i < capturedPulses.size(); i++) {
                if (i) data += " ";
                data += String(capturedPulses[i]);
            }
            c.data = data;
            sendRfCommand(c, true);
            displaySuccess("REPLAYED!");
            delay(600);

            if (!initRfModule("rx", freq)) break;
            rmt_enable(rx_ch);
            rmt_receive(rx_ch, g_buf, sizeof(g_buf), &recv_cfg);
        }

        if (check(EscPress)) break;
        vTaskDelay(pdMS_TO_TICKS(10));
    }

    rmt_disable(rx_ch);
    rmt_del_channel(rx_ch);
    vQueueDelete(receive_queue);
    deinitRfModule();
    returnToMenu = true;
}
