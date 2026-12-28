// 480 x 270 dots, 0xRRGGBB, which video.h shows four times as large: boxes, capitals, numbers and your own pictures. Everything is cut off at the edges.
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "assets.h"                  // your files in assets/, put in by scripts/assets.py

struct Canvas {
    enum { W = 480, H = 270 };
    uint32_t dot[W * H];

    void box(int x, int y, int w, int h, uint32_t color)
    {
        const int right = x + w < W ? x + w : W, bottom = y + h < H ? y + h : H;
        for (int j = y < 0 ? 0 : y; j < bottom; j++) for (int i = x < 0 ? 0 : x; i < right; i++) dot[j * W + i] = color;
    }

    static uint32_t mix(uint32_t a, uint32_t b, float t)     // t: 0 is a, 1 is b
    {
        uint32_t out = 0;
        for (int k = 0; k < 24; k += 8) out |= (uint32_t)((float)(a >> k & 255) * (1 - t) + (float)(b >> k & 255) * t) << k;
        return out;
    }

    // A picture from assets/, its left upper corner at x, y. One dot of it is one dot here. mirrored: left and right change places.
    void picture(int x, int y, const Picture &p, bool mirrored = false)
    {
        for (int j = y < 0 ? -y : 0; j < p.h && y + j < H; j++)
            for (int i = x < 0 ? -x : 0; i < p.w && x + i < W; i++) {
                const uint32_t from = p.dot[j * p.w + (mirrored ? p.w - 1 - i : i)], solid = from >> 24;
                uint32_t &to = dot[(y + j) * W + x + i];
                if (solid) to = solid == 255 ? from & 0xffffff : mix(to, from, (float)solid / 255);
            }
    }

    // A letter is 3 x 5 boxes of SIZE dots. Small letters become capitals, unknown signs spaces. x below 0: in the middle.
    void text(int x, int y, int size, uint32_t color, const char *words)
    {
        static const char SIGNS[] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ:.!-";
        static const char ROWS[][6] = {     // each digit is a row, its bits are the three boxes
            "75557", "26227", "71747", "71717", "55711", "74717", "74757", "71122", "75757", "75717", "25755", "65656", "34443", "65556",
            "74647", "74644", "34553", "55755", "72227", "11152", "55655", "44447", "57755", "65555", "25552", "65644", "25561", "65655",
            "34216", "72222", "55557", "55552", "55775", "55255", "55222", "71247", "02020", "00002", "22202", "00700"};
        if (x < 0) x = (W - ((int)strlen(words) * 4 - 1) * size) / 2;
        for (; *words; words++, x += 4 * size) {
            const char *at = strchr(SIGNS, *words >= 'a' && *words <= 'z' ? *words - 32 : *words);
            for (int i = 0; at && i < 15; i++)
                if ((ROWS[at - SIGNS][i / 3] - '0') >> (2 - i % 3) & 1) box(x + i % 3 * size, y + i / 3 * size, size, size, color);
        }
    }

    void number(int x, int y, int size, uint32_t color, int value)
    {
        char words[12];
        snprintf(words, sizeof words, "%d", value);
        text(x, y, size, color, words);
    }
};
