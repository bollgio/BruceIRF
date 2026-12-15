#include "main_menu.h"
#include "display.h"
#include "utils.h"
#include <globals.h>

MainMenu::MainMenu() {
    _menuItems = {
        &wifiMenu,
        &bleMenu,
        &rfMenu,
        &nrf24Menu,
#if !defined(LITE_VERSION)
        &loraMenu,
#endif
#if defined(FM_SI4713) && !defined(LITE_VERSION)
        &fmMenu,
#endif
        &irMenu,
        &rfIrMenu,
#if !defined(LITE_VERSION)
        &ethernetMenu,
#endif
        &gpsMenu,
        &rfidMenu,
        &fileMenu,
#if !defined(LITE_VERSION) && !defined(DISABLE_INTERPRETER)
        &scriptsMenu,
#endif
        &clockMenu,
        &othersMenu,
        &configMenu,
    };

    _totalItems = _menuItems.size();
}

MainMenu::~MainMenu() {}

void MainMenu::begin(void) {
    returnToMenu = false;
    options = {};

    std::vector<String> l = bruceConfig.disabledMenus;
    for (int i = 0; i < _totalItems; i++) {
        String itemName = _menuItems[i]->getName();
        if (find(l.begin(), l.end(), itemName) == l.end()) { // If menu item is not disabled
            options.push_back(
                {// selected lambda
                 itemName,
                 [this, i]() { _menuItems[i]->optionsMenu(); },
                 false,                                  // selected = false
                 [](void *menuItem, bool shouldRender) { // render lambda (stateless for fn ptr)
                     if (!shouldRender) return false;
                     drawMainBorder(false);

                     int curIdx = 0;
                     for (size_t k = 0; k < options.size(); k++) {
                         if (options[k].hoverPointer == menuItem) { curIdx = k; break; }
                     }
                     int n = (int)options.size();

                     // Clear center area cleanly
                     tft.fillRect(8, 27, tftWidth - 16, tftHeight - 35, bruceConfig.bgColor);

                     // Draw Hero Module Card with Vector Icon
                     MenuItemInterface *obj = static_cast<MenuItemInterface *>(menuItem);
                     float scale = float((float)tftWidth / (float)240) * 0.85f;
                     if (bruceConfigPins.rotation & 0b01) scale = float((float)tftHeight / (float)135) * 0.75f;
                     obj->draw(scale);

                     int cardX = (tftWidth >= 220) ? 54 : 18;
                     int cardY = 28;
                     int cardW = tftWidth - cardX * 2;
                     int cardH = tftHeight - 62;
                     if (cardW > 40 && cardH > 40) {
                         tft.drawRoundRect(cardX, cardY, cardW, cardH, 6, bruceConfig.priColor);
                         tft.fillRect(cardX + 10, cardY, cardW - 20, 2, bruceConfig.secColor);
                         tft.fillRect(cardX + 10, cardY + cardH - 2, cardW - 20, 2, bruceConfig.secColor);

                         String badge = String(curIdx + 1) + "/" + String(n);
                         tft.setTextFont(FP);
                         tft.setTextSize(1);
                         tft.setTextDatum(TR_DATUM);
                         tft.setTextColor(bruceConfig.secColor, bruceConfig.bgColor);
                         tft.drawString(badge, cardX + cardW - 6, cardY + 5);
                     }

                     // Left & Right Neighbor Peeks (landscape) or chevrons (portrait)
                     int midY = tftHeight / 2 - 4;
                     tft.setTextFont(FP);
                     tft.setTextSize(1);
                     if (tftWidth >= 220 && n > 1) {
                         int prevIdx = (curIdx - 1 + n) % n;
                         int nextIdx = (curIdx + 1) % n;
                         String pLbl = options[prevIdx].label.substring(0, 6);
                         String nLbl = options[nextIdx].label.substring(0, 6);
                         tft.setTextColor(TFT_DARKGREY, bruceConfig.bgColor);
                         tft.setTextDatum(ML_DATUM);
                         tft.drawString("<" + pLbl, 9, midY);
                         tft.setTextDatum(MR_DATUM);
                         tft.drawString(nLbl + ">", tftWidth - 9, midY);
                     } else {
                         tft.setTextDatum(ML_DATUM);
                         tft.setTextColor(bruceConfig.secColor, bruceConfig.bgColor);
                         tft.drawString("<", 8, midY);
                         tft.setTextDatum(MR_DATUM);
                         tft.drawString(">", tftWidth - 8, midY);
                     }

                     // Bottom segmented progress bar
                     int barTotalW = tftWidth - 32;
                     int segW = max(3, barTotalW / max(1, n) - 2);
                     int startX = (tftWidth - (n * (segW + 2))) / 2;
                     int dotY = tftHeight - 13;
                     for (int k = 0; k < n; k++) {
                         int dx = startX + k * (segW + 2);
                         tft.fillRect(dx, dotY, segW, 3, (k == curIdx) ? bruceConfig.secColor : TFT_DARKGREY);
                     }
                     tft.setTextDatum(TL_DATUM);
#if defined(HAS_TOUCH)
                     TouchFooter();
#endif
                     return true;
                 },
                 _menuItems[i]
                }
            );
        }
    }
    _currentIndex = loopOptions(options, MENU_TYPE_MAIN, "Main Menu", _currentIndex);
};

/*********************************************************************
**  Function: hideAppsMenu
**  Menu to Hide or show menus
**********************************************************************/

void MainMenu::hideAppsMenu() {
    auto items = this->getItems();
    int index = 0;
RESTART: // using gotos to avoid stackoverflow after many choices
    options.clear();
    for (auto item : items) {
        String label = item->getName();
        std::vector<String> l = bruceConfig.disabledMenus;
        bool enabled = find(l.begin(), l.end(), label) == l.end();
        options.push_back(
            {label,
             [this, label, enabled]() {
                 if (enabled) bruceConfig.addDisabledMenu(label);
                 else bruceConfig.removeDisabledMenu(label);
             },
             enabled}
        );
    }
    options.push_back({"Show All", [=]() { bruceConfig.disabledMenus.clear(); }, true});
    addOptionToMainMenu();
    index = loopOptions(options, index);
    bruceConfig.saveFile();
    if (!returnToMenu) goto RESTART;
}
