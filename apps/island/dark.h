// What the island does not talk about: the hours from midnight to four, while the lighthouse is dark.
// Only words and places here; the rules are in game.h, the pictures in view.h, the sounds in sound.h.
#pragma once
#include "world.h"

namespace isle {

static const int PAGES = 5, ENDINGS = 6;  // torn pages of a keeper's log, and the pictures of the ending

struct Page { Spot at; const char *date, *text, *last; };
static const Page LOG[PAGES] = {
    {{31, 10}, "12 October",
     "The lamp must never go out, and that is the whole of the work. I asked the old keeper what happens to the ships if it does, and he "
     "looked at me for a long time.", "\"Ships,\" he said."},
    {{54, 24}, "19 October",
     "Lamp failed for an hour in the night. This morning there were footprints on the sand, bare ones, very long, coming up out of the "
     "water.", "I have looked all day for the ones going back."},
    {{34, 22}, "2 November",
     "It knocked last night and asked to be let in, in my wife's voice, and it had every word of her right, even the way she says my "
     "name.", "She has been in the ground nine years."},
    {{49, 34}, "3 November",
     "I know how it learns now. It stands just outside the light and listens to us talk, and whatever you say out here, it keeps. So I've "
     "stopped talking.", "It says my prayers with me."},
    {{31, 38}, "No date",
     "There were six houses when I came to this island. Count them. Then ask the others who lived in the sixth, and watch their faces "
     "while they try to remember.", "It was a family. They had a little girl."},
};

// The one on the square has the voice of whoever you spoke to last. NULL: your own words come here.
static const char *const FALSE_LINES[] = {
    "You came outside! Nobody ever does that. Come a bit closer, I can't see your face.",
    NULL,
    "I've been practising. I can do almost all of their voices now, but I can't do yours yet.",
    "They locked their doors, didn't they? Did they tell you why? No, they never do.",
    "Please don't look at my hands. Can you say something else? Can you say your name?",
};
static const int FALSE_COUNT = sizeof FALSE_LINES / sizeof FALSE_LINES[0];

static const char *const KIKO_DARK[] = {
    "Don't turn around! Keep looking at it. It only moves when you're not looking.",
    "You know I can copy voices, right? That thing is better at it than I am.",
    "I counted everybody on the square tonight, and there was one too many.",
};

}  // namespace isle
