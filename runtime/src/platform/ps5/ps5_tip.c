/* SRR-PS5: when the title-screen tip ("L3 + R3 or hold the touchpad: settings menu", menu.cpp) shows, as
 * FRR-PS5 shows its own on Free Riders' title screen. Once per start: from the first menus (the title screen
 * among them) for 20 seconds, and never again after the settings menu was opened or a race began. */
#include <stdint.h>

#include "game_addrs.h"
#include "runtime.h"

#define TIP_NS 20000000000ull

int ps5_title_tip(int menu_opened) {
    static uint64_t since;
    static int done;
    if (done) return 0;
    if (menu_opened) {
        done = 1;
        return 0;
    }
    uint32_t mode = ld32(GAME_TOP_MODE);
    if (mode == GAME_TOP_MODE_RACE || mode == GAME_TOP_MODE_MULTIPLAYER) {
        done = 1;
        return 0;
    }
    if (mode != GAME_TOP_MODE_MENUS) return 0;
    uint64_t now = platform_now_ns();
    if (!since) since = now;
    if (now - since > TIP_NS) {
        done = 1;
        return 0;
    }
    return 1;
}
