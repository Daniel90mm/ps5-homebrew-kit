// A made-up graphics chip for tests of what lies on top of apps/mind/engine.h. It does not run the lists. It knows from
// the bundle which list lies where, and changes the memory as test_mind_engine.py saw the real lists do it: the place in
// the text moves on, and tokens of a script are written, one or two a pass, up to the end or a stop token.
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>

struct Chip {
    std::vector<int> script;                // the answer it writes
    std::string kinds;                      // the lists it ran: B begin, R resume, p and P prompt, w write, k keep or go back
    int failAt = -1;                        // the job with this number does not end

    bool open(const std::string &folder)
    {
        FILE *f = fopen((folder + "/mind.bundle").c_str(), "rb");
        const bool fine = f && fread(head, 4, 22, f) == 22 && fread(lists, 12, 8, f) == 8;
        if (f) fclose(f);
        return fine;
    }

    bool run(uint8_t *cached, uint8_t *gpu, uint64_t at, uint32_t bytes)
    {
        if ((int)kinds.size() == failAt) return false;
        int kind = 0;
        while (kind < 8 && !(at >= lists[kind][0] && at < lists[kind][0] + lists[kind][2])) kind++;
        if (at == (head[18] + 65535) / 65536 * 65536) {               // the list of engine.h's copy(): do what it says
            const uint32_t *w = (const uint32_t *)(cached + at);
            for (uint32_t i = 0; i + 7 < bytes / 4; i++)
                if (w[i] == 0xC0067600 && w[i + 1] == 0x240 && w[i + 8] == 0xC0031500) memcpy(gpu + w[i + 7], gpu + w[i + 6], 4096ull * w[i + 9]);
            kinds += 'k';
            *(uint64_t *)cached = 1;
            return true;
        }
        if (kind == 8 || at + bytes != lists[kind][0] + lists[kind][2]) return false;
        kinds += "BRpPwpPw"[kind];
        uint32_t *const tokens = (uint32_t *)(gpu + head[12]), *const place = (uint32_t *)(gpu + head[13]), *const limit = place + 16;
        uint64_t *const times = (uint64_t *)(cached + head[9]);
        const uint32_t batch = head[8], first = kind < 2 ? batch - 1 : (at - lists[kind][0]) / lists[kind][1];
        for (uint32_t pass = first; pass < batch; pass++) {
            times[2 * pass] = clock += 1000;
            uint32_t p = place[0];
            if (kind == 2 || kind == 5) p += 1;
            if (kind == 3 || kind == 6) p += 3;
            if (kind == 4 || kind == 7) {
                if (fresh) start = p;
                fresh = false;
                for (int n = kind == 7 && passes++ % 2 ? 2 : 1; n && p < limit[0] && !(p > start && (tokens[p] == limit[1] || tokens[p] == limit[2])); n--, p++)
                    tokens[p + 1] = p - start < script.size() ? script[p - start] : limit[1];
            }
            for (int i = 0; i < 3; i++) place[i] = p + i;
            times[2 * pass + 1] = clock += 500000;              // 5 ms
        }
        if (kind < 2) fresh = true;
        *(uint64_t *)cached = 1;
        return true;
    }

private:
    uint32_t head[22], lists[8][3];         // the bundle's header in words: 8 batch, 9 times, 12 tokens, 13 position
    uint64_t clock = 0;
    uint32_t start = 0, passes = 0;
    bool fresh = true;
};
