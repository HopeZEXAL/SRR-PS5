/* SRR-PS5: the DualSense light bar colour (ps5_lightbar.c) */
#pragma once
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum { LB_CHARACTER, LB_BLUE, LB_YELLOW, LB_RED, LB_GREEN, LB_PURPLE, LB_PINK, LB_ORANGE, LB_CYAN, LB_WHITE, LB_OFF,
       LB_CUSTOM, LB_MODES };
extern const char* const k_lightbar_names[LB_MODES];

/* the colour for the controller on port (0-3) when ports controllers are connected */
void ps5_lightbar(int port, int ports, uint8_t rgb[3]);

#ifdef __cplusplus
}
#endif
