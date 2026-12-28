// The weather of an island: always the same for the same save, day and hour, so nothing about it is saved.
// The first morning begins in fog that lifts while you learn to walk. At midnight all weather stops.
#pragma once
#include "game.h"

namespace isle {

static const float WORK_BEAT[FOLK] = {1.6f, 0.55f, 0.6f, 2.8f, 1.1f};  // seconds a movement of their work takes

struct Weather { float fog = 0, rain = 0, wind = 0.15f; };  // 0 to 1

static float during(double hour, double from, double to, double soft)  // 1 between the two, with soft ends
{
    return (float)std::max(0.0, std::min(1.0, std::min(hour - from, to - hour) / soft));
}

static Weather weather(const Game &g)
{
    Weather w;
    if (g.screen == TITLE) return w;
    const double h = g.hour();
    if (g.dead()) { w.wind = 0; return w; }
    if (g.screen == ENDING) return w;
    const uint32_t luck = Game::sum(g.s.id) / 7 + g.s.days * 2654435761u;
    const int kind = g.s.days < 3 ? g.s.days : luck / 97 % 4;    // 0 fog, 1 rain, 2 wind, 3 fair
    if (kind == 0) w.fog = during(h, 5, 11.2, 2.4);
    if (kind == 1) w.rain = during(h, 13, 18, 1), w.fog = 0.25f * w.rain;
    if (kind == 2) w.wind = std::max(w.wind, during(h, 15, 24, 2.5));
    if (w.rain > 0) w.wind = std::max(w.wind, 0.5f * w.rain);
    return w;
}

}  // namespace isle
