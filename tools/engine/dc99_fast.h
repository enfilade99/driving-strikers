/* DC99 fast path: interface between the engine and the patched GLdc. */
#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct { uint32_t start, count, clip; } DC99Run;   /* clip: may cross the near plane */
/* Queue a baked mesh (32-byte chip-format vertices, model space) with the current
 * GL state and matrices, in order with normal GL draws. Vertices must stay valid
 * until the next buffer swap. Returns 0 if it can't (caller draws normally). */
int dc99GLDrawBaked(const void* verts, const DC99Run* runs, uint32_t nruns, float du, float dv);
#ifdef __cplusplus
}
#endif
