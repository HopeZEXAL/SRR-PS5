/* SRR-PS5: the DualSense light bar (the user, 2026-11-24).
 *  - Two or more controllers: player 1 blue, player 2 yellow, player 3 red, player 4 green.
 *  - One controller: the player's choice (Display/Controls menu): the colour of the character they ride
 *    (Sonic blue, Tails yellow ...), a fixed colour, off, or their own red/green/blue.
 * The character is read from the racer driven by controller 1 (racer +0xBA, game_addrs.h). Player Entry edits
 * that byte while the cursor moves, so the light follows the character under the cursor; Super Sonic (id 11)
 * turns it gold. Read only, from the render thread: a torn read only gives one frame of the wrong colour. */
#include <stdint.h>
#include "game_addrs.h"
#include "runtime.h"
#include "settings.h"
#include "ps5_lightbar.h"

#define PAD_STRUCTS   0x801AF9F0u  /* the game's controller structs, one per port (auto_spin.c) */
#define PAD_STRUCT_SZ 0x30u

typedef struct { uint8_t r, g, b; } Rgb;

static const Rgb k_players[4] = {{0, 64, 255}, {255, 190, 0}, {255, 0, 0}, {0, 220, 40}};

/* by character id (docs/notes/roster.md) */
static const Rgb k_chars[17] = {
    {0, 64, 255},     /* 0 Sonic */
    {255, 170, 0},    /* 1 Tails */
    {255, 0, 0},      /* 2 Knuckles */
    {255, 60, 150},   /* 3 Amy */
    {0, 230, 60},     /* 4 Jet */
    {170, 170, 190},  /* 5 Storm */
    {150, 0, 255},    /* 6 Wave */
    {255, 70, 0},     /* 7 Eggman */
    {255, 150, 60},   /* 8 Cream */
    {220, 110, 255},  /* 9 Rouge */
    {220, 0, 20},     /* 10 Shadow */
    {255, 210, 0},    /* 11 Super Sonic */
    {120, 40, 255},   /* 12 NiGHTS */
    {255, 200, 40},   /* 13 AiAi */
    {255, 70, 130},   /* 14 Ulala */
    {0, 200, 90},     /* 15 E-10000G */
    {230, 0, 0},      /* 16 E-10000R */
};

/* LB_BLUE .. LB_OFF */
static const Rgb k_fixed[] = {{0, 64, 255}, {255, 190, 0}, {255, 0, 0}, {0, 220, 40}, {150, 0, 255},
                              {255, 60, 150}, {255, 100, 0}, {0, 220, 255}, {255, 255, 255}, {0, 0, 0}};

const char* const k_lightbar_names[LB_MODES] = {"Your character", "Blue", "Yellow", "Red", "Green", "Purple",
                                                 "Pink", "Orange", "Cyan", "White", "Off", "Your own"};

/* the character of the racer that controller 1 drives (Sonic before any race) */
static int player1_character(void) {
    if (!ppc_mem_base_var) return 0;
    for (uint32_t i = 0; i < 8; i++) {
        uint32_t racer = GAME_PLAYERS + i * GAME_PLAYER_SIZE;
        if (ld32r(racer) == PAD_STRUCTS && ld8r(racer + 0xBCu) == 0) {
            int c = (int8_t)ld8r(racer + GAME_RACER_CHARACTER);
            return c >= 0 && c < 17 ? c : 0;
        }
    }
    int c = (int8_t)ld8r(GAME_PLAYERS + GAME_RACER_CHARACTER);
    return c >= 0 && c < 17 ? c : 0;
}

void ps5_lightbar(int port, int ports, uint8_t rgb[3]) {
    Rgb c;
    if (ports > 1) c = k_players[port & 3];
    else {
        int m = g_settings.lightbar;
        if (m == LB_CUSTOM) c = (Rgb){(uint8_t)g_settings.light_r, (uint8_t)g_settings.light_g, (uint8_t)g_settings.light_b};
        else if (m > LB_CHARACTER && m < LB_CUSTOM) c = k_fixed[m - LB_BLUE];
        else c = k_chars[player1_character()];
    }
    rgb[0] = c.r; rgb[1] = c.g; rgb[2] = c.b;
}
