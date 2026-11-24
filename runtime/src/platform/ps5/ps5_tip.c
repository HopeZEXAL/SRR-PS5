/* SRR-PS5: when the settings-menu tip ("hold the touchpad", menu.cpp) shows, as FRR-PS5 shows its own. Once per
 * start: from the first main menu after the title screen (the menu task's screen was 0x0D, the title and save
 * screens, and is now 0x0F or later, normally Mode Select: the player pressed START and went on) for 20 seconds.
 * Never again after the settings menu was opened or a race began. Build 7 started it on screen 0x02 (an opening
 * screen), so the title must be seen first. The menu task and its screen byte: netplay.c menu_screen,
 * docs/notes/game-addresses.md (RAM dumps, 2026-11-14). */
#include <stdint.h>

#include "game_addrs.h"
#include "runtime.h"

#define MENU_TASK_FN 0x819130B8u
#define TASK_LIST_HEAD 0x8021C30Cu
#define SCREEN_TITLE_SAVE 0x0D  /* the title screen and the save screens */
#define SCREEN_MAIN_MENU 0x0F   /* Mode Select; the later menus are higher */
#define TIP_NS 20000000000ull

static int menu_screen(void) {
    uint32_t head = ld32(TASK_LIST_HEAD);
    if (head < 0x80000000u || head >= 0x81C00000u) return -1;
    uint32_t n = ld32(head + 8);
    for (int i = 0; i < 2048 && n != head && n >= 0x80000000u && n < 0x81C00000u; i++, n = ld32(n + 8))
        if (ld32(n) == MENU_TASK_FN) return (int)(ld32(n + 0x14) >> 24);
    return -1;
}

int ps5_title_tip(int menu_opened) {
    static uint64_t since;
    static int done, seen_title;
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
    if (!since) {
        int screen = menu_screen();
        if (mode != GAME_TOP_MODE_MENUS || screen < 0) return 0;
        if (screen == SCREEN_TITLE_SAVE) seen_title = 1;
        if (!seen_title || screen < SCREEN_MAIN_MENU) return 0;
        since = platform_now_ns();
        rt_log("[ps5] past the title screen (menu screen %02X): settings tip shown", screen);
    }
    if (platform_now_ns() - since > TIP_NS) {
        done = 1;
        return 0;
    }
    return 1;
}
