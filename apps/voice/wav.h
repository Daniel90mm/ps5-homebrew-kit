// Reads a recording: 16 kHz, 16 bits, one channel. Returns "" or what is wrong with the file.
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <algorithm>
#include <vector>

static const char *read_wav(const char *path, std::vector<int16_t> &sound)
{
    FILE *f = fopen(path, "rb");
    if (!f) return "cannot open it";
    std::vector<uint8_t> all;
    uint8_t some[4096];
    for (size_t n; (n = fread(some, 1, sizeof some, f)) > 0;) all.insert(all.end(), some, some + n);
    fclose(f);
    if (all.size() < 12 || memcmp(&all[0], "RIFF", 4)) return "it is no WAV file";
    uint16_t channels = 0, bits = 0;
    uint32_t rate = 0, size = 0;
    for (size_t at = 12; at + 8 <= all.size(); at += 8 + (size_t)size + (size & 1)) {
        memcpy(&size, &all[at + 4], 4);
        if (!memcmp(&all[at], "fmt ", 4)) {
            if (size < 16 || at + 24 > all.size()) return "it has a damaged WAV header";
            memcpy(&channels, &all[at + 10], 2), memcpy(&rate, &all[at + 12], 4), memcpy(&bits, &all[at + 22], 2);
        }
        if (memcmp(&all[at], "data", 4)) continue;
        if (channels != 1 || rate != 16000 || bits != 16) return "it is not 16 kHz, 16 bits, one channel";
        sound.resize(std::min<size_t>(size, all.size() - at - 8) / 2);
        if (!sound.empty()) memcpy(sound.data(), &all[at + 8], sound.size() * 2);
        return "";
    }
    return "it has no sound";
}
