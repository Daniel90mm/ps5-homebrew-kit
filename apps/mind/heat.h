// Decides whether the graphics chip may work: stop at 85 C and go on below 80 C.
#pragma once
#include <stdbool.h>

enum { STOP_AT = 85, GO_UNDER = 80 };       // degrees C
#ifndef BLIND_SECONDS
#define BLIND_SECONDS 20                    // of work in all, if no sensor answers
#endif

struct Heat { bool cooling; double worked; };

// celsius: 0 for no reading. Milliseconds to rest, 0: work. Under 0: no more work.
static inline int heat_rest(struct Heat *heat, int celsius)
{
    if (celsius <= 0) return heat->cooling ? 200 : heat->worked < BLIND_SECONDS ? 0 : -1;
    if (celsius >= STOP_AT) heat->cooling = true;
    if (celsius < GO_UNDER) heat->cooling = false;
    return heat->cooling ? 200 : 0;
}
