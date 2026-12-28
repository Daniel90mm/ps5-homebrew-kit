// Island's art, all ours, as text pixel maps: the palette, a 5x7 letter font, tiles, people and the parrot.
#pragma once
#include <stdint.h>

namespace isle {

// A colour is one index. Indices from LAMP on shine at night; the ones before take the colour of the hour.
struct Ink { char letter; uint32_t rgb; };
static const Ink INKS[] = {
    {'.', 0},        {'n', 0x0E1F1B}, {'l', 0x17322B}, {'m', 0x1F4339}, {'c', 0xF4ECD9}, {'s', 0x8FAE9F},
    {'o', 0xFF8B3D}, {'b', 0x7A5236}, {'d', 0x573822}, {'g', 0x3FA66B}, {'R', 0xE23D38}, {'r', 0xA82A30},
    {'y', 0xFFC53A}, {'u', 0x2F78C8}, {'w', 0xD8CDB4}, {'q', 0xC95F1E}, {'F', 0x5B6B66}, {'G', 0x5AA053},
    {'H', 0x74B355}, {'D', 0x2C6A50}, {'a', 0x235B7A}, {'A', 0x2F7491}, {'f', 0xBFE3DA}, {'S', 0xE5C98B},
    {'T', 0xCBAA6C}, {'t', 0x9AA39C}, {'v', 0x68726F}, {'k', 0xE8B48A}, {'j', 0xB57A52}, {'i', 0x3B6E93},
    {'p', 0x8C5A9E},
    // Steps between and beyond those, shadows cooler and lights warmer: grass and leaves, water, sand, roofs, walls.
    {'1', 0x93C75C}, {'2', 0x438D59}, {'3', 0x1D4B47}, {'4', 0xB4DC6C}, {'5', 0x1B4A6C}, {'6', 0x3C97AA}, {'7', 0x78CDC3},
    {'8', 0xC9A46C}, {'9', 0xF3E0AC}, {'0', 0xA48257}, {'I', 0x6599BD}, {'J', 0xEE9B4A}, {'K', 0xD45A4C}, {'O', 0x8C9C97},
    {'P', 0x7CCB80}, {'Q', 0x27506F}, {'U', 0x67437F}, {'V', 0xB2A48F}, {'X', 0xEEE5CE}, {'Z', 0x8C4B20}, {'e', 0xEB93A6},
    // Shining: lit windows and everything of the interface.
    {'Y', 0xFFD76A}, {'N', 0x0E1F1B}, {'C', 0xF4ECD9}, {'M', 0x8FAE9F}, {'B', 0xFF8B3D}, {'L', 0x17322B},
    {'E', 0x1F4339}, {'W', 0xFFFFFF},
};
static const int INK_COUNT = sizeof INKS / sizeof INKS[0];

static inline uint8_t ink(char letter)
{
    static uint8_t of[128];
    static bool made;
    if (!made) {
        for (int i = 0; i < INK_COUNT; i++) of[(int)INKS[i].letter] = i;
        made = true;
    }
    return of[letter & 127];
}

// ---- Letters: 7 rows of 5, ASCII 32 to 126. A small letter with a tail is drawn 2 rows lower. ----
static const char *const FONT[95] = {
    "..... ..... ..... ..... ..... ..... .....", "..#.. ..#.. ..#.. ..#.. ..#.. ..... ..#..",
    ".#.#. .#.#. ..... ..... ..... ..... .....", ".#.#. ##### .#.#. .#.#. .#.#. ##### .#.#.",
    "..#.. .#### #.#.. .###. ..#.# ####. ..#..", "##..# ##.#. ...#. ..#.. .#... .#.## #..##",
    ".##.. #..#. #.#.. .#... #.#.# #..#. .##.#", "..#.. ..#.. ..... ..... ..... ..... .....",
    "...#. ..#.. .#... .#... .#... ..#.. ...#.", ".#... ..#.. ...#. ...#. ...#. ..#.. .#...",
    "..... ..#.. #.#.# .###. #.#.# ..#.. .....", "..... ..#.. ..#.. ##### ..#.. ..#.. .....",
    "..... ..... ..... ..... ..#.. ..#.. .#...", "..... ..... ..... .###. ..... ..... .....",
    "..... ..... ..... ..... ..... ..... ..#..", "....# ...#. ...#. ..#.. .#... .#... #....",
    ".###. #...# #..## #.#.# ##..# #...# .###.", "..#.. .##.. ..#.. ..#.. ..#.. ..#.. .###.",
    ".###. #...# ....# ..##. .#... #.... #####", "####. ....# ....# .###. ....# ....# ####.",
    "...#. ..##. .#.#. #..#. ##### ...#. ...#.", "##### #.... ####. ....# ....# #...# .###.",
    ".###. #.... #.... ####. #...# #...# .###.", "##### ....# ...#. ..#.. .#... .#... .#...",
    ".###. #...# #...# .###. #...# #...# .###.", ".###. #...# #...# .#### ....# ....# .###.",
    "..... ..#.. ..... ..... ..... ..#.. .....", "..... ..#.. ..... ..... ..#.. ..#.. .#...",
    "...#. ..#.. .#... #.... .#... ..#.. ...#.", "..... ..... ##### ..... ##### ..... .....",
    ".#... ..#.. ...#. ....# ...#. ..#.. .#...", ".###. #...# ....# ..##. ..#.. ..... ..#..",
    ".###. #...# #.### #.#.# #.### #.... .###.",
    ".###. #...# #...# ##### #...# #...# #...#", "####. #...# #...# ####. #...# #...# ####.",
    ".###. #...# #.... #.... #.... #...# .###.", "####. #...# #...# #...# #...# #...# ####.",
    "##### #.... #.... ####. #.... #.... #####", "##### #.... #.... ####. #.... #.... #....",
    ".###. #...# #.... #.### #...# #...# .####", "#...# #...# #...# ##### #...# #...# #...#",
    ".###. ..#.. ..#.. ..#.. ..#.. ..#.. .###.", "..### ...#. ...#. ...#. ...#. #..#. .##..",
    "#...# #..#. #.#.. ##... #.#.. #..#. #...#", "#.... #.... #.... #.... #.... #.... #####",
    "#...# ##.## #.#.# #.#.# #...# #...# #...#", "#...# ##..# ##..# #.#.# #..## #..## #...#",
    ".###. #...# #...# #...# #...# #...# .###.", "####. #...# #...# ####. #.... #.... #....",
    ".###. #...# #...# #...# #.#.# #..#. .##.#", "####. #...# #...# ####. #.#.. #..#. #...#",
    ".#### #.... #.... .###. ....# ....# ####.", "##### ..#.. ..#.. ..#.. ..#.. ..#.. ..#..",
    "#...# #...# #...# #...# #...# #...# .###.", "#...# #...# #...# #...# #...# .#.#. ..#..",
    "#...# #...# #...# #.#.# #.#.# #.#.# .#.#.", "#...# #...# .#.#. ..#.. .#.#. #...# #...#",
    "#...# #...# .#.#. ..#.. ..#.. ..#.. ..#..", "##### ....# ...#. ..#.. .#... #.... #####",
    ".###. .#... .#... .#... .#... .#... .###.", "#.... .#... .#... ..#.. ...#. ...#. ....#",
    ".###. ...#. ...#. ...#. ...#. ...#. .###.", "..#.. .#.#. #...# ..... ..... ..... .....",
    "..... ..... ..... ..... ..... ..... #####", ".#... ..#.. ..... ..... ..... ..... .....",
    "..... ..... .###. ....# .#### #...# .####", "#.... #.... ####. #...# #...# #...# ####.",
    "..... ..... .###. #.... #.... #...# .###.", "....# ....# .#### #...# #...# #...# .####",
    "..... ..... .###. #...# ##### #.... .###.", "..##. .#... .#... ###.. .#... .#... .#...",
    ".#### #...# #...# .#### ....# #...# .###.", "#.... #.... ####. #...# #...# #...# #...#",
    "..#.. ..... .##.. ..#.. ..#.. ..#.. .###.", "...#. ..... ...#. ...#. ...#. #..#. .##..",
    "#.... #.... #..#. #.#.. ##... #.#.. #..#.", ".##.. ..#.. ..#.. ..#.. ..#.. ..#.. .###.",
    "..... ..... ##.#. #.#.# #.#.# #.#.# #.#.#", "..... ..... ####. #...# #...# #...# #...#",
    "..... ..... .###. #...# #...# #...# .###.", "####. #...# #...# #...# ####. #.... #....",
    ".#### #...# #...# #...# .#### ....# ....#", "..... ..... #.##. ##... #.... #.... #....",
    "..... ..... .#### #.... .###. ....# ####.", ".#... .#... ###.. .#... .#... .#... ..##.",
    "..... ..... #...# #...# #...# #..## .##.#", "..... ..... #...# #...# #...# .#.#. ..#..",
    "..... ..... #...# #.#.# #.#.# #.#.# .#.#.", "..... ..... #...# .#.#. ..#.. .#.#. #...#",
    "#...# #...# #...# .#### ....# #...# .###.", "..... ..... ##### ...#. ..#.. .#... #####",
    "...#. ..#.. ..#.. .#... ..#.. ..#.. ...#.", "..#.. ..#.. ..#.. ..#.. ..#.. ..#.. ..#..",
    ".#... ..#.. ..#.. ...#. ..#.. ..#.. .#...", "..... ..... .#... #.#.# ...#. ..... .....",
};

// ---- Ground, 16 x 16 each ----
static const char *const PLANKS[] = {
    "bbbbbbbbbbbbbbbb", "bbbbbbbbbbbbbbbb", "bbbbbbbbbbbbbbbb", "dddddddddddddddd", "bbbbbbbbbbbbbbbb",
    "bbbbbbbbbbbbbbbb", "bbbbbbbbbbbbbbbb", "dddddddddddddddd", "bbbbbbbbbbbbbbbb", "bbbbbbbbbbbbbbbb",
    "bbbbbbbbbbbbbbbb", "dddddddddddddddd", "bbbbbbbbbbbbbbbb", "bbbbbbbbbbbbbbbb", "bbbbbbbbbbbbbbbb",
    "dddddddddddddddd",
};

// ---- Things, drawn over the ground; the bottom row stands on the tile ----
static const char *const ROCK[] = {
    "................", "................", "................", "................", "......tttt......",
    "....tttttttt....", "...ttccttttvv...", "..ttctttttttvv..", "..tttttttttvvv..", ".tttttttvvtvvvv.",
    ".vttttttttvvvvv.", ".vvvttttvvvvvvv.", "..vvvvvvvvvvvv..", "................",
};
static const char *const WELL[] = {
    "..rrrrrrrrrrrr..", ".rrrrrrrrrrrrrr.", "rrRRRRRRRRRRRRrr", "...b........b...", "...b...dd...b...",
    "...b...dd...b...", "...b...tt...b...", "..tttttttttttt..", ".ttaaaaaaaaaatt.", ".tttttttttttttt.",
    ".vtvttvttvttvtv.", ".vttvttvttvttvv.", "..vvvvvvvvvvvv..",
};
static const char *const LAMPPOST[] = {
    "..dddd..", ".dYYYYd.", ".dYYYYd.", ".dYYYYd.", "..dddd..", "...dd...", "...dd...", "...dd...", "...dd...",
    "...dd...", "...dd...", "...dd...", "...dd...", "..dddd..",
};
static const char *const ANVIL[] = {
    "vvvvvvvvvvv.", ".vtttttttvvv", "..vvvvvvvv..", "....vvvv....", "...vvvvvv...", "..bbbbbbbb..", "..bddddddb..",
};
static const char *const STALL[] = {
    "oocccooocccooo", "oocccooocccooo", "o.c.c.o.c.c.o.", "b............b", "b.uu.ff.pp...b", "bbbbbbbbbbbbbb",
    "bddddddddddddb", "b............b",
};
static const char *const BOAT[] = {
    "........dd..............", "........dcc.............", "........dcccc...........", "........dcccccc.........",
    "........dd..............", "bbbbbbbbbbbbbbbbbbbbbbbb", ".bddddddddddddddddddddb.", "..bbbbbbbbbbbbbbbbbbbb..",
    "....ffffffffffffffff....",
};

// ---- The three parts, for the corner of the screen ----
static const char *const PARTS[3][10] = {
    {"...tttt...", ".tfffffft.", ".tffWffft.", "tffWWffffa", "tffWfffffa", "tffffffffa", "tffffffffa", ".tffffffa.",
     ".tfffffaa.", "...aaaa..."},
    {"....yy....", ".yy.yy.yy.", ".yyyyyyyy.", "..yyddyy..", "yyyd..dyyy", "yyyd..dyyy", "..yyddyy..", ".yyyyyyyy.",
     ".yy.yy.yy.", "....yy...."},
    {"....tt....", "...dddd...", "....vv....", "..vvvvvv..", "..vooooov.", "..vooooov.", "..vooooov.", "..voooooov",
     "..vooooov.", "..vvvvvv.."},
};

// ---- Finds ----
static const char *const SEAGLASS[] = {"..ff..", ".fggf.", "fggggf", "fggDg.", ".gDD.."};
static const char *const BISCUIT[] = {"...JJJJ...", ".JJyyyyJJ.", ".JyyZyyyJ.", "JyyyyyZyyq", "JyZyyyyyyq", "JyyyyZyyyq", "JyyyyyyyJq", ".JyyZyyJq.", ".qJJJJJqq.", "...qqqq..."};
static const char *const SHELL[] = {"..cc..", ".cwcw.", "cwcwcw", "cwcwcw", ".oooo."};
static const char *const HAMMER[] = {"vvvvvv..", "vttttv..", "vvbbvv..", "...bb...", "....bb..", ".....bb."};
static const char *const BOBBER[] = {"..d...", ".RRR..", "RRRRR.", "cccccc", ".ccc..", "..c..."};
static const char *const LOAF[] = {"..qqqq..", ".qyqqyq.", "qqqyqqqq", "qqqqqqqq", ".dddddd."};

// ---- People, 12 x 17. h hair, x shirt, z trousers: each person's own colours. ----
static const char *const FRONT[] = {
    "....hhhh....", "..hhhhhhhh..", "..hhhhhhhh..", "..hkkkkkkh..", "..hknkknkh..", "..kkkkkkkk..", "...kkjjkk...",
    "....kkkk....", "..xxxxxxxx..", ".xxxxxxxxxx.", ".kxxxxxxxxk.", ".kxxxxxxxxk.", "..xxxxxxxx..", "..zzzzzzzz..",
    "..zzz..zzz..", "..zz....zz..", "..dd....dd..",
};
static const char *const BACK[] = {
    "....hhhh....", "..hhhhhhhh..", "..hhhhhhhh..", "..hhhhhhhh..", "..hhhhhhhh..", "..khhhhhhk..", "...hhhhhh...",
    "....kkkk....", "..xxxxxxxx..", ".xxxxxxxxxx.", ".kxxxxxxxxk.", ".kxxxxxxxxk.", "..xxxxxxxx..", "..zzzzzzzz..",
    "..zzz..zzz..", "..zz....zz..", "..dd....dd..",
};
static const char *const SIDE_VIEW[] = {
    "....hhhh....", "...hhhhhhh..", "..hhhhhhhh..", "..kkkhhhhh..", "..knkkhhhh..", ".kkkkkkhhh..", "..jkkkkhh...",
    "....kkkk....", "...xxxxxx...", "...xxxxxxx..", "...xxkxxxx..", "...xxkxxxx..", "...xxxxxxx..", "...zzzzzz...",
    "...zzzzzz...", "...zz..zz...", "..ddd..dd...",
};
// The last 3 rows, walking: a step out, feet together, the other step out, feet together.
static const char *const FRONT_LEGS[4][3] = {
    {"..zzz..zzz..", "..zz....dd..", "..dd........"}, {"..zzz..zzz..", "..zzz..zzz..", "...dd..dd..."},
    {"..zzz..zzz..", "..dd....zz..", "........dd.."}, {"..zzz..zzz..", "..zzz..zzz..", "...dd..dd..."},
};
static const char *const SIDE_LEGS[4][3] = {
    {"...zzzzzz...", "..zzz..zzz..", ".dddd...dd.."}, {"...zzzzz....", "....zzzz....", "...dddd....."},
    {"...zzzzz....", "..zz..zzz...", ".ddd...ddd.."}, {"...zzzz.....", "...zzz......", "..dddd......"},
};

// What tells each of them apart, drawn over the head from 2 rows above it.
struct Look { char hair, shirt, legs, skin; const char *const *hat; int rows; };
static const char *const SCARF[] = {"............", "....RRRR....", "..RRRRRRRR..", "..RRccRRRR..", "..R......R.."};  // Mira
static const char *const GOGGLES[] = {"............", "............", "............", "..yyy..yyy..", "..yfyyyyfy.."};  // Otto
static const char *const BUN[] = {"....hhhh....", "....hhhh...."};                                                  // Bea
static const char *const BEA_GLASSES_FRONT[] = {"............", "...ncnncn...", "............"};                  // rows 3-5
static const char *const BEA_GLASSES_SIDE[] = {"............", "..ncnn......", "............"};                   // rows 3-5
static const char *const KEEPER[] = {"............", "....iiii....", "...iiyyii...", ".iiiiiiiiii.", "............",
                                     "............", "............", "............", "..h.hhhh.h..", "..hhhhhhhh..",
                                     "...hhhhhh..."};                                                               // Sten
static const char *const POLICE[] = {"............", "....uuuu....", "..uuuyyuuu..", "..uuuuuuuu..", ".nnnnnnnnnn."};  // Pip
static const char *const HOOD[] = {"............", "....oooo....", "..oooooooo.."};                                  // you
static const Look LOOKS[] = {
    {'d', 'i', 'F', 'k', SCARF, 5}, {'q', 'b', 'd', 'j', GOGGLES, 5}, {'F', 'p', 'n', 'k', BUN, 2},
    {'w', 'F', 'd', 'k', KEEPER, 11}, {'b', 'y', 'u', 'j', POLICE, 5}, {'d', 'g', 'b', 'k', HOOD, 3},
};

// ---- Faces for talking, 22 x 22 ----
static const char *const FACE[] = {
    "......................", ".......hhhhhhhh.......", ".....hhhhhhhhhhhh.....", "....hhhhhhhhhhhhhh....",
    "....hhhkkkkkkkkhhh....", "...hhkkkkkkkkkkkkhh...", "...hkkkkkkkkkkkkkkh...", "...hkkddkkkkkkddkkh...",
    "...hkkccnkkkkccnkkh...", "....kkccnkkkkccnkk....", "....kkkkkkjjkkkkkk....", "....kjjkkkjjkkkjjk....",
    "....kkkkkkkkkkkkkk....", ".....kkkkrrrrkkkk.....", ".....kkkkkkkkkkkk.....", "......kkkkkkkkkk......",
    "........jkkkkj........", ".....xxxxkkkkxxxx.....", "...xxxxxxxxxxxxxxxx...", "..xxxxxxxxxxxxxxxxxx..",
    ".xxxxxxxxxxxxxxxxxxxx.", ".xxxxxxxxxxxxxxxxxxxx.",
};
static const char *const F_MIRA[] = {
    ".......RRRRRRRR.......", ".....RRRRRRRRRRRR.....", "....RRRRccRRRRRRRR....", "....RRRRRRRRRRccRR....",
    "...RRRRRRRRRRRRRRRR...", "...RR............RR...", "...R..............R...", "......................",
    "......................", "......................", "......................", "......j........j......",
};
static const char *const F_OTTO[] = {
    "......................", "......................", "....h..h...h..h.......", "......................",
    "......................", "....yyyyyy..yyyyyy....", "....yffffyyyyffffy....", "....yffffy..yffffy....",
    "....yyyyyy..yyyyyy....",
};
static const char *const F_BEA[] = {
    ".........hhhh.........", "........hhhhhh........", "......................", "......................",
    "......................", "......................", "......................", ".....nnnnn..nnnnn.....",
    ".....n...nnnn...n.....", ".....n...n..n...n.....", ".....nnnnn..nnnnn.....",
};
static const char *const F_STEN[] = {
    "......................", ".......iiiiiiii.......", ".....iiiiiyyiiiii.....", "....iiiiiiyyiiiiii....",
    "..nnnnnnnnnnnnnnnnnn..", "......................", "......hhh....hhh......", "......................",
    "......................", "......................", "......................", "....h.hhhhhhhhhh.h....",
    "....hhhh......hhhh....", "....hhhh.rrrr.hhhh....", "....hhhhh....hhhhh....", ".....hhhhhhhhhhhh.....",
    "......hhhhhhhhhh......", "........hhhhhh........",
};
static const char *const F_PIP[] = {
    ".......uuuuuuuu.......", ".....uuuuuuuuuuuu.....", "....uuuuuyyyyuuuuu....", "....uuuuuyyyyuuuuu....",
    "...uuuuuuuuuuuuuuuu...", "..nnnnnnnnnnnnnnnnnn..", "......................", "......................",
    "......................", "......................", "......................", ".....j.j.......j.j....",
};
struct Portrait { const char *const *over; int rows; };
static const Portrait FACES[] = {{F_MIRA, 12}, {F_OTTO, 9}, {F_BEA, 11}, {F_STEN, 18}, {F_PIP, 12}};

// ---- The parrot: small on the island, big (Beak Lab's) when it speaks ----
static const char *const KIWI[][9] = {
    {"...RRR....", "..RRRRR...", ".ocnRRR...", "ooccRRR...", "..RRRGGG..", "..RRGGGUU.", "...RRyyUUU", "....F.F.UU",
     "..........."},
    {"...RRR....", "..RRRRR.UU", ".ocnRRRUUU", "ooccRRGGU.", "..RRRGG...", "..RRRRR...", "...RRyyUU.", "........UU",
     "..........."},
};
static const char *const PARROT[] = {
    "........RRRRRRR.........", "......RRRRRRRRRRR.......", ".....RRRRRRRRRRRRR......", "....cccccRRRRRRRRRR.....",
    "..ooccccccRRRRRRRRR.....", ".oooccnnccRRRRRRRRRR....", "ooooccnnccRRRRRRRRRR....", "ooooocccccRRRRRRRRRR....",
    "oooooccccRRRRRRRRRRRR...", "oo.qqwccRRRRRRRRRRRRR...", "o..qqqRRRRRRRRRRyyyyRR..", ".......RRRRRRRRyyyyyyR..",
    ".......RRRRRRRyyyyyyyy..", ".......RRRRRRRyyyyyyyy..", ".......rRRRRRRgggggggg..", "........rRRRRRuuuuuuuuu.",
    "........rRRRRRuuuuuuuuu.", ".........rRRRRRuuuuuuuu.", "..........rRRRRRuuuuuuu.", "...........FF.FFruuuuuu.",
    "...........FF.FF.ruuuuu.", ".................ruuuuu.", ".................rruuuu.", "..................rruuu.",
    "...................rruu.", "....................rru.",
};

}  // namespace isle
