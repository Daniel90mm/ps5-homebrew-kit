// Doors and objects: what X does at each, and the words for it. The rules are in game.h.
#pragma once
#include "world.h"

namespace isle {

enum Touch { T_NONE, T_DOOR, T_TOWER, T_FISH, T_BOAT, T_WINDOW, T_WELL, T_LAMP, T_CRACKER, T_BIG_TREE, T_TREE, T_ROCK, T_STALL, T_ANVIL, T_HULL, T_PLOT, T_SITE, T_SIXTH, TOUCHES };
struct Thing_ { const char *verb, *day, *night; };  // night: from midnight to four while the lighthouse is dark
static const Thing_ THINGS[TOUCHES] = {
    {"", "", ""},
    {"knock", "", ""},
    {"look", "", ""},
    {"fish", "", ""},
    {"look", "This is Mira's boat. Somebody has used the oars, because they're still wet.", "The boat is full of water, and it was dry this morning."},
    {"look", "Through the window you see a table, a lamp and one cup.", "The curtain moves, as if somebody had just let go of it."},
    {"look", "You can hear water a long way down, and it smells like the sea. You could throw a shell in.", "You can see your face in the water. It isn't looking at you. It's looking at something behind you."},
    {"look", "These lamps are lit every evening at half past six. You've never seen who does it.", "The glass is still warm."},
    {"look", "A cracker is stuck in the branches, too high for you, but not for Kiko.", "A cracker is stuck in the branches, but Kiko won't fly up there now."},
    {"look", "This is the oldest tree on the island. People have carved their names in it, and one name is scratched out.", "There's a new name in the bark. You're too scared to read it."},
    {"look", "It's a nice tree. Kiko likes it.", "The leaves are moving, but there's no wind."},
    {"look", "It's a big rock. The sun has made it warm.", "The rock is wet, but it hasn't rained."},
    {"look", "This is Bea's stall. She has bread, candles and a few apples left.", "The scales are moving, but there's nothing on them."},
    {"look", "This is Otto's anvil. It's still warm, and he has forgotten his tea here.", "The iron is cold. Holding on to it makes you feel a little calmer."},
    {"sleep", "", ""},                                            // the old boat: story_play.h has what happens at the four from here on
    {"look", "", ""},                                             // where the house of somebody vanished stood
    {"look", "There's a row of flat stones in the grass. It looks like there was a house here once.",
     "The grass is warm here, but only right in front of the stones."},
    {"go in", "", ""},
};

static const char *const AT_WORK[FOLK] = {"out on the quay", "at the anvil", "at the stall", "on the road to the lighthouse", "on patrol in the south"};

}  // namespace isle
