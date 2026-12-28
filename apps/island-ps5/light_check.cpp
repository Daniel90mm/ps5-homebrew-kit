// Laptop only: a controller for ../light/laptop.c, so that main.cpp with LIGHT runs whole, played from a list. light_check.sh builds it.
// PLAY="FROM:BUTTONS:LEFT_X:LEFT_Y:RIGHT_X:RIGHT_Y ..." : from that picture on this is held (buttons as a hexadecimal number).
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../dualsense/pad.h"
extern "C" void *fake_dlsym(void *library, const char *name);

static int32_t user(int32_t *u) { *u = 0x1234; return 0; }
static int32_t fine() { return 0; }
static int32_t open_pad(int32_t, int32_t, int32_t, const void *) { return 7; }
static int32_t read_pad(int32_t, void *to)
{
    static int reads;
    PadState s;
    memset(&s, 0, sizeof s);
    s.connected = 1, s.left[0] = s.left[1] = s.right[0] = s.right[1] = 128;
    for (const char *p = getenv("PLAY"); p && *p; p = strchr(p, ' ') ? strchr(p, ' ') + 1 : nullptr) {
        int from, lx, ly, rx, ry;
        unsigned buttons;
        if (sscanf(p, "%d:%x:%d:%d:%d:%d", &from, &buttons, &lx, &ly, &rx, &ry) != 6) { fprintf(stderr, "LAPTOP CHECK FAILED: PLAY\n"); _Exit(99); }
        if (reads >= from) s.buttons = buttons, s.left[0] = lx, s.left[1] = ly, s.right[0] = rx, s.right[1] = ry;
    }
    reads++;
    memcpy(to, &s, sizeof s);
    return 0;
}
// The island closes the TV without taking its picture away first; laptop.c saves the last picture when it goes.
static int32_t close_tv(int32_t handle)
{
    ((int32_t (*)(int32_t, int32_t, uint32_t, int64_t))fake_dlsym(nullptr, "sceVideoOutSubmitFlip"))(handle, -1, 1, 0);
    return ((int32_t (*)(int32_t))fake_dlsym(nullptr, "sceVideoOutClose"))(handle);
}
extern "C" void *play_dlsym(void *library, const char *name)
{
    static const struct { const char *name; void *call; } calls[] = {{"sceUserServiceInitialize", (void *)fine}, {"scePadInit", (void *)fine},
        {"sceUserServiceGetForegroundUser", (void *)user}, {"scePadOpen", (void *)open_pad}, {"scePadClose", (void *)fine}, {"scePadReadState", (void *)read_pad}, {"sceVideoOutClose", (void *)close_tv}};
    for (const auto &c : calls) if (!strcmp(c.name, name)) return c.call;
    return fake_dlsym(library, name);
}
