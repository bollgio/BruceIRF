#include "OthersMenu.h"

#include "core/display.h"
#include "core/utils.h"
#include "modules/badusb_ble/ducky_typer.h"
#include "modules/bjs_interpreter/interpreter.h"
#include "modules/others/clicker.h"
#include "modules/others/ibutton.h"
#include "modules/others/mic.h"
#include "modules/others/qrcode_menu.h"
#include "modules/others/tururururu.h"
#include "modules/others/u2f.h"
#include "core/pablo_mode.h"
#include "modules/rf/fox_hunt.h"
#include <globals.h>

static void showSystemHud() {
    while (true) {
        tft.fillScreen(bruceConfig.bgColor);
        drawMainBorderWithTitle("System HUD");

        tft.setTextFont(FP);
        tft.setTextDatum(TL_DATUM);
        int y = 30;

        tft.setTextColor(bruceConfig.priColor, bruceConfig.bgColor);
        tft.drawString("BruceIRF v" + String(BRUCE_VERSION) + "  (" + String(ESP.getChipModel()) + ")", 12, y);
        y += 14;

        tft.setTextColor(TFT_WHITE, bruceConfig.bgColor);
        uint32_t freeHeap = ESP.getFreeHeap() / 1024;
        uint32_t totalHeap = ESP.getHeapSize() / 1024;
        tft.drawString("Heap: " + String(freeHeap) + " / " + String(totalHeap) + " KB", 12, y);
        y += 13;

        if (psramFound()) {
            tft.drawString("PSRAM: " + String(ESP.getFreePsram() / 1024) + " / " + String(ESP.getPsramSize() / 1024) + " KB", 12, y);
            y += 13;
        }

        unsigned long up = millis() / 1000;
        tft.drawString("Uptime: " + String(up / 60) + "m " + String(up % 60) + "s   CPU: " + String(ESP.getCpuFreqMHz()) + "MHz", 12, y);
        y += 13;

        tft.setTextColor(bruceConfig.secColor, bruceConfig.bgColor);
        tft.drawString("IR TX:" + String(bruceConfigPins.irTx) + " RX:" + String(bruceConfigPins.irRx) +
                       " | RF:" + (bruceConfigPins.rfModule == CC1101_SPI_MODULE ? "CC1101" : "Pin"), 12, y);
        y += 13;

        tft.drawString("SD: " + String(sdcardMounted ? "Mounted" : "None"), 12, y);

        tft.setTextDatum(TC_DATUM);
        tft.setTextColor(TFT_DARKGREY, bruceConfig.bgColor);
        tft.drawString("ESC to exit", tftWidth / 2, tftHeight - 14);

        for (int i = 0; i < 20; i++) {
            if (check(EscPress)) { returnToMenu = true; return; }
            vTaskDelay(pdMS_TO_TICKS(50));
        }
    }
}

void OthersMenu::optionsMenu() {
    options = {
        {"QRCodes",      qrcode_menu                  },
        {"Megalodon",    shark_setup                  },

#if defined(MIC_SPM1423) || defined(MIC_INMP441)
        {"Microphone",   [this]() { micMenu(); }      }, //@deveclipse
#endif

// New consolidated BadUSB & HID submenu
#if !defined(LITE_VERSION)
        {"BadUSB & HID", [this]() { badUsbHidMenu(); }},
#endif

#ifndef LITE_VERSION
        {"iButton",      setup_ibutton                },
#endif

        {"Fox Hunt",     fox_hunt_menu                },
        {"Pablo Mode",   pabloMode                    },
        {"System HUD",   showSystemHud                },

        // Timer removed - moved to another "Clock"
    };

    addOptionToMainMenu();
    loopOptions(options, MENU_TYPE_SUBMENU, "Others");
}

void OthersMenu::badUsbHidMenu() {
    options = {
#ifndef LITE_VERSION
        {"BadUSB",       [=]() { ducky_setup(hid_usb, false); }   },
        {"USB Keyboard", [=]() { ducky_keyboard(hid_usb, false); }},
#endif

#ifdef USB_as_HID
        {"USB Clicker",  clicker_setup                            },
        {"USB U2F",      u2f_setup                                },
#endif

        {"Back",         [this]() { optionsMenu(); }              },
    };

    loopOptions(options, MENU_TYPE_SUBMENU, "BadUSB & HID");
}

void OthersMenu::micMenu() {
    options = {
#if defined(MIC_SPM1423) || defined(MIC_INMP441)
        {"Spectrum", mic_test                   },
        {"Record",   mic_record_app             },
#endif
        {"Back",     [this]() { optionsMenu(); }},
    };

    loopOptions(options, MENU_TYPE_SUBMENU, "Microphone");
}

void OthersMenu::drawIcon(float scale) {
    clearIconArea();

    // Dynamic radius calculation based on scale for responsive rendering
    int radius = scale * 7;

    // Center circle
    tft.fillCircle(iconCenterX, iconCenterY, radius, bruceConfig.priColor);

    // Concentric arcs - dynamically scaled for different screen sizes
    tft.drawArc(
        iconCenterX, iconCenterY, 2.5 * radius, 2 * radius, 0, 340, bruceConfig.priColor, bruceConfig.bgColor
    );

    tft.drawArc(
        iconCenterX, iconCenterY, 3.5 * radius, 3 * radius, 20, 360, bruceConfig.priColor, bruceConfig.bgColor
    );

    tft.drawArc(
        iconCenterX, iconCenterY, 4.5 * radius, 4 * radius, 0, 200, bruceConfig.priColor, bruceConfig.bgColor
    );

    tft.drawArc(
        iconCenterX,
        iconCenterY,
        4.5 * radius,
        4 * radius,
        240,
        360,
        bruceConfig.priColor,
        bruceConfig.bgColor
    );
}
