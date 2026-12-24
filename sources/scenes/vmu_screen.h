#pragma once
#include <cstdint>

/* DC99: what the VMU shows during a match: score, clock and boost, big enough to read.
 * mine: 0 = left score is our team's, 1 = right, -1 = nobody's (underlined on screen) */
void draw_match_vmu(uint8_t out[192], int left, int right, int seconds, float boost, bool boosting, int mine);
