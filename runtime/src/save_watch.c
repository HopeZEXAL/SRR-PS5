/* Save watcher (research for the achievements, SRR-PS5 2026-11-24): every change to the game's save data in RAM
 * (0x81AAD000, 0x6F0 bytes = card file offset 0x1460) goes to the log with the game's mode, menu screen and race
 * phase at that moment, so playing normally maps which bytes are story progress, mission emblems and records.
 * Known so far: +0x348 gear status (one byte per gear), +0x3A0 characters, +0x3BA per-track records (u32 time in
 * hundredths, u32 info, u32 best lap, u32 info), +0x6CC rule settings. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "game_addrs.h"
#include "runtime.h"
#include "settings.h"

#define SAVE_ADDR 0x81AAD000u
#define SAVE_SIZE 0x6F0u
#define TASK_LIST_HEAD 0x8021C30Cu
#define MENU_TASK_FN 0x819130B8u

static int screen_now(void) {
    uint32_t head = ld32(TASK_LIST_HEAD);
    if (head < 0x80000000u || head >= 0x81C00000u) return -1;
    uint32_t n = ld32(head + 8);
    for (int i = 0; i < 2048 && n != head && n >= 0x80000000u && n < 0x81C00000u; i++, n = ld32(n + 8))
        if (ld32(n) == MENU_TASK_FN) return (int)(ld32(n + 0x14) >> 24);
    return -1;
}

/* once a presented frame, after _Main.rel is linked (game_mods.c); only while the menu's switch is on
 * (g_settings.save_watch, off at every launch and never saved). Turning it on starts from what the save holds then. */
void save_watch_frame(void) {
    static uint8_t prev[SAVE_SIZE];
    static int have, logged;
    uint8_t now[SAVE_SIZE];
    if (!g_settings.save_watch) {
        if (have) rt_log("[save] watcher off");
        have = 0;
        return;
    }
    for (uint32_t i = 0; i < SAVE_SIZE; i++) now[i] = ld8(SAVE_ADDR + i);
    if (!have) {
        memcpy(prev, now, SAVE_SIZE);
        have = 1;
        rt_log("[save] watcher on");
        return;
    }
    if (!memcmp(prev, now, SAVE_SIZE) || logged > 4000) return;
    char line[600];
    int n = snprintf(line, sizeof line, "[save] mode %u screen %02X phase %X:", ld32(GAME_TOP_MODE), screen_now() & 0xFF,
                     ld32(GAME_RACE_PHASE));
    int shown = 0;
    for (uint32_t i = 0; i < SAVE_SIZE && n < (int)sizeof line - 24; i++)
        if (now[i] != prev[i]) {
            if (shown++ < 40) n += snprintf(line + n, sizeof line - n, " +%03X %02X>%02X", i, prev[i], now[i]);
        }
    if (shown > 40) snprintf(line + n, sizeof line - n, " (+%d more)", shown - 40);
    rt_log("%s", line);
    logged++;
    memcpy(prev, now, SAVE_SIZE);
}
