// The one thing worth saying about the buttons right now. No lesson: it follows from where you are, and once you
// have done it, it goes away.
#pragma once
#include "game.h"

namespace isle {

// A button has the name of the key when somebody plays with a keyboard.
static std::string buttons(const Game &g, std::string s)
{
    if (!g.keyboard) return s;
    static const char *const KEY[][2] = {{"SQUARE", "C"}, {"TRIANGLE", "J"}, {"OPTIONS", "Esc"}, {"L1", "K"}, {"R2", "Shift"}, {"R3", "Tab"}, {"O back", "Esc back"}, {"O leave", "Esc leave"}, {"X  ", "Enter  "}, {"or the stick ", ""}};
    for (const auto &k : KEY)
        for (size_t at; (at = s.find(k[0])) != std::string::npos;) s.replace(at, strlen(k[0]), k[1]);
    return s;
}

static std::string hint(const Game &g)
{
    const Saved &s = g.s;
    const int who = g.nearest();
    if (g.dead()) {
        if (g.pageNear() >= 0) return "X  read it";
        if (g.thing.on && !g.fools && g.slips() && s.nights <= 2) return "SQUARE  send Kiko out to distract it";
        return "";
    }
    if (g.guide >= 0) {
        if (!g.view3d) return "Follow Kiko";
        const float turn = remainderf(atan2f(g.kiko.y + 18 - g.s.y, g.kiko.x - g.s.x) - g.yaw, 6.2831853f);     // he may not be in the picture
        return fabsf(turn) < 0.4f ? "Follow Kiko, ahead of you" : fabsf(turn) > 2.4f ? "Follow Kiko, behind you" : turn < 0 ? "Follow Kiko, to your left" : "Follow Kiko, to your right";
    }
    if (g.fishing > 0) return g.fishing >= g.biteAt ? "X  now!" : "Wait for the float to go under";
    if (!s.days && !g.metAnybody()) {
        if (g.stride < 4) return "Arrows or the stick  walk";
        return who >= 0 ? "X  talk to " + g.called(who) : "Follow Kiko up the road";
    }
    if (who >= 0 && !(s.facts & F_MET << who)) return "X  talk to " + g.called(who);
    if (g.near_(TOWER_DOOR, 30) && s.parts == ALL_PARTS && !s.won) return "X  mend the light";
    if (g.near_(FISHING, 26)) return "X  cast a line";
    if (g.kiko.pointing && !g.kiko.mode && s.found < 1 << COG && s.shells + s.cog < 2) return "SQUARE  send Kiko for it";
    if (!s.days && !(s.facts & F_MET << PARROT_ID)) return "L1  talk with Kiko";
    if (!g.opened && s.days < 2) return "TRIANGLE  journal and map";
    if (s.days < 2 && g.metAnybody() && !g.everRan) return "R2  run";
    if (s.days < 2 && g.metAnybody() && s.mode != MODE_IRONMAN3D && !g.ever3d) return "R3  3D";
    return "";
}

}  // namespace isle
