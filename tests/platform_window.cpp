// apps/island/window.cc with the same play as platform_ps4.cpp. The clock stands still, because the Glass Box shows a frame's time.
#include <chrono>
#include <condition_variable>
#include <stdlib.h>
#include <thread>
namespace std::chrono {
struct still_clock : steady_clock { static time_point now() { return {}; } };
}
#define steady_clock still_clock
#include "window.cc"
#include "platform_script.h"

int main(int count, char **word)
{
    if (count < 3) return 2;
    static const int BIT[] = {4, 6, 7, 5, 14, 13, 15, 12, 3, 9};          // of platform.h's buttons, for the bits 0 to 9 of island_step
    island_open(word[2], "");
    island_inspect(count > 3);
    static int16_t samples[1500 * 2];
    for (long frame = 0; frame < atol(word[1]); frame++) {
        const Held held = heldAt(frame, false);
        const bool strafe = game->secrets.radioOpen, l1 = held.buttons >> 10 & 1;
        int buttons = 0;
        for (int i = 0; i < 10; i++) buttons |= (held.buttons >> BIT[i] & 1) << i;
        buttons |= (l1 && !strafe) << 10 | (held.buttons >> 2 & 1) << 11 | (l1 && strafe) << 12 | (held.buttons >> 8 & 1 ? 6 : 0) << 14;
        const auto axis = [](uint8_t raw) { return raw == 128 ? 0 : (raw - 128) / 128.0f; };
        island_look(axis(held.rightX));
        addPicture(island_step(buttons, axis(held.leftX), axis(held.leftY), frame ? 1 / 32.0f : 0), 1, 480);
        if (count > 3) {
            island_sound(samples, 1500);
            for (int16_t one : samples) hash = (hash ^ (uint16_t)one) * 1099511628211u;
        }
    }
    printf("%016lx\n", (unsigned long)hash);
    if (count > 3) game->save(), printf("%s\n", game->dir.c_str());
}
