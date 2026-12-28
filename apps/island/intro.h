// How you come to the island: eight scenes before the first morning. The words are COMING in story.h, the pictures opening.h.
// The view keeps the text in its own colours; wherever it leaves a dot empty, develop() shows the painted picture.
#pragma once
#include "opening.h"
#include "view.h"

namespace isle {

static_assert((int)AT_BOAT == (int)paint::S_BOAT && (int)AT_DECK == (int)paint::S_DECK && (int)AT_BRIDGE == (int)paint::S_BRIDGE, "the scenes of story.h and opening.h are the same");
static_assert(LIGHT_DIES == paint::DIES, "the light and the music go out together");

struct Arrival {
    paint::Painter painter;
    paint::Stage stage, next;                     // this scene, and the one after it, made while you read
    int page = -1, scene = -1;
    float pageAt = 0, sceneAt = 0, shownAt = 0;
    bool shown = false;
    uint32_t picture[LOW_W * LOW_H];

    void draw(const Game &g)
    {
        static const long SOME = 500000, MUCH = 4000000;                   // solids measured: about 5 and 40 ms on the laptop
        const int now = std::min(g.page, INTROS - 1), want = COMING[now].scene;
        if (now != page || g.time < pageAt) page = now, pageAt = g.time;
        if (want != scene || g.time < sceneAt) {
            scene = want, sceneAt = g.time, shown = false;
            if (next.scene == want) std::swap(stage, next), next.clear();
            else if (stage.scene != want) paint::stage(stage, want, 1);
        }
        if (!stage.ready()) {
            stage.work(MUCH);
            if (!stage.ready()) { memset(picture, 0, sizeof picture); return; }
        }
        if (!shown) shown = true, shownAt = g.time, sceneAt = g.time;      // the scene begins when it can be seen
        const Coming &c = COMING[now];
        const float s = g.time - pageAt, last = (strlen(c.one) + strlen(c.two)) / 15.0f;
        int part = 0;
        for (int i = now; i > 0 && COMING[i - 1].scene == want; i--) part++;
        painter.draw(stage, {s, g.time - sceneAt, g.time, part, c.voice != TELLS && s < last}, picture, std::min(1.0f, 0.05f + (g.time - shownAt) * 1.8f));
        for (int i = now; i < INTROS; i++)
            if (COMING[i].scene != want) {
                if (next.scene != COMING[i].scene) paint::stage(next, COMING[i].scene, 1);
                if (!next.ready()) next.work(SOME);
                break;
            }
    }
};
static Arrival &arrival() { static Arrival a; return a; }

static void coming(View &v, const Game &g)
{
    if (!v.empty) arrival().draw(g);
    memset(v.px, 0, sizeof v.px);
    const Coming &c = COMING[std::min(g.page, INTROS - 1)];
    const int top = LOW_H - v.safeY() - 58, left = v.safeX() + 8;
    v.panel(left, top, LOW_W - 2 * left, 54);
    // A teller has no name above the words. The parrot has none either until he has said it.
    if (c.voice != TELLS) v.text(c.voice == SKIPPER ? "The skipper" : c.scene == AT_KIKO ? "The parrot" : "Kiko", left + 12, top + 7, 'B');
    v.text(c.one, left + 12, top + 19, 'C'), v.text(c.two, left + 12, top + 31, 'C');
    const std::string keys = g.keyboard ? "Enter  go on    Esc  skip" : "X  go on    O  skip";
    v.text(keys, LOW_W - left - 12 - (int)keys.size() * 6, top + 43, 'M');
}
static void develop(const View &v, uint32_t *out)
{
    const uint8_t *p = &v.px[0][0];
    for (int i = 0; i < LOW_W * LOW_H; i++) if (!p[i]) out[i] = arrival().picture[i];
}

}  // namespace isle
