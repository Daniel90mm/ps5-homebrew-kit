// Text to tokens and back, as model/bonsai_tokens.py does with the tokenizers library, without any library.
// The vocabulary file comes from model/bonsai_vocab.py; its layout is described there.
// Nothing is normalized, as in the model's own tokenizer: a letter with a loose accent stays two characters.
// Broken UTF-8 becomes U+FFFD, one for each broken piece, as Python's decode("utf-8", "replace") does.
#pragma once
#include <algorithm>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>

#include "checksum.h"

namespace tokens {

class Tokens {
public:
    std::string error;

    bool open(const char *path)                                     // about 15 MB of memory
    {
        count = 0;
        error.clear();
        std::vector<uint8_t> file;
        FILE *f = fopen(path, "rb");
        if (!f) return fail("cannot open the vocabulary");
        fseek(f, 0, SEEK_END);
        const long size = ftell(f);
        rewind(f);
        const bool sane = size >= HEADER && size < 64 << 20;
        if (sane) file.resize(size);
        const bool whole = sane && fread(file.data(), 1, size, f) == (size_t)size;
        fclose(f);
        if (!whole || memcmp(file.data(), "BEAKVOC1", 8)) return fail("not a whole vocabulary file");
        uint64_t wanted;
        memcpy(&wanted, &file[8], 8);
        if (checksum(&file[16], size - 16) != wanted) return fail("the vocabulary file is damaged");

        uint32_t head[4];                                           // tokens, merges, ranges, bytes of text
        memcpy(head, &file[16], sizeof head);
        const uint64_t need = HEADER + 12ull * head[1] + 12ull * head[2] + 3ull * head[0] + head[3];
        if (need != (uint64_t)size || head[0] > MOST || head[1] > MOST) return fail("the vocabulary's sizes are wrong");
        const uint8_t *at = &file[32];
        memcpy(single, at, sizeof single);
        at += sizeof single;
        for (uint32_t one : single) if (one >= head[0]) return fail("the vocabulary has a wrong byte");

        pairs.assign(SLOTS, Pair{NO_PAIR, 0, 0});
        for (uint32_t rank = 0; rank < head[1]; rank++, at += 12) {
            uint32_t m[3];
            memcpy(m, at, 12);
            if (m[0] >= head[0] || m[1] >= head[0] || m[2] >= head[0]) return fail("the vocabulary has a wrong merge");
            const uint64_t key = (uint64_t)m[0] << 32 | m[1];
            uint32_t slot = place(key);
            while (pairs[slot].key != NO_PAIR && pairs[slot].key != key) slot = (slot + 1) % SLOTS;
            pairs[slot] = {key, m[2], rank};
        }
        kinds.assign(0x110000, OTHER);
        for (uint32_t i = 0; i < head[2]; i++, at += 12) {
            uint32_t r[3];
            memcpy(r, at, 12);
            if (r[0] > r[1] || r[1] >= kinds.size() || r[2] > LINE) return fail("the vocabulary has a wrong range");
            memset(&kinds[r[0]], r[2], r[1] - r[0] + 1);
        }
        const uint8_t *lengths = at, *marks = at + 2 * head[0], *text = marks + head[0];
        starts.assign(1, 0);
        starts.reserve(head[0] + 1);
        special.clear();
        for (uint32_t i = 0; i < head[0]; i++) {
            const uint32_t length = lengths[2 * i] | lengths[2 * i + 1] << 8;
            if (length > head[3] - starts[i]) return fail("the vocabulary has a wrong text");
            starts.push_back(starts[i] + length);
            if (marks[i] && length) special.push_back(i);
        }
        texts.assign((const char *)text, head[3]);
        count = head[0];
        // The longest one that fits wins, so they are tried in that order.
        std::stable_sort(special.begin(), special.end(), [this](int a, int b) { return length(a) > length(b); });
        return true;
    }

    // special: <|im_start|> and so on count as tokens. Without it they are only letters.
    std::vector<int> encode(const std::string &utf8, bool specials) const
    {
        std::vector<int> out;
        if (!count) return out;
        const std::string text = repaired(utf8);
        size_t from = 0;
        for (size_t i = 0; specials && i < text.size();) {
            const int found = text[i] == '<' || text[i] == '[' ? specialAt(text, i) : -1;
            if (found < 0) { i++; continue; }
            plain(text, from, i, out);
            out.push_back(found);
            from = i += length(found);
        }
        plain(text, from, text.size(), out);
        return out;
    }

    // The bytes of the tokens. The last letter may be incomplete; numbers that are no token give nothing.
    std::string decode(const std::vector<int> &ids) const
    {
        std::string out;
        for (int id : ids) if (id >= 0 && id < count) out.append(texts, starts[id], length(id));
        return out;
    }

    int id(const char *name) const                                  // of a special token; -1: no such token
    {
        for (int one : special) if (!texts.compare(starts[one], length(one), name)) return one;
        return -1;
    }

    // The text with U+FFFD for each broken piece.
    static std::string repaired(const std::string &text)
    {
        std::string out;
        out.reserve(text.size());
        uint32_t code;
        for (size_t i = 0; i < text.size();) {
            const int n = character((const uint8_t *)&text[i], text.size() - i, code);
            if (n > 0) out.append(text, i, n);
            else out += "\xEF\xBF\xBD";
            i += n > 0 ? n : -n;
        }
        return out;
    }

    bool isSpecial(int id) const { return std::find(special.begin(), special.end(), id) != special.end(); }

private:
    enum Kind : uint8_t { OTHER, WORD, NUMBER, SPACE, LINE };       // bonsai_vocab.py: CLASSES
    static const uint32_t SLOTS = 1 << 19, MOST = SLOTS / 2;        // merges: at most half full
    static const uint64_t NO_PAIR = ~0ull;
    static const long HEADER = 32 + 256 * 4;
    struct Pair { uint64_t key; uint32_t token, rank; };
    struct Part { int token, before, after; };                      // of a word; token -1: joined to the one before
    struct Join { uint32_t rank; int at, token; };

    int count = 0;
    uint32_t single[256];
    std::vector<Pair> pairs;
    std::vector<uint8_t> kinds;
    std::vector<uint32_t> starts;
    std::vector<int> special;
    std::string texts;

    bool fail(const char *what) { error = what; return false; }
    size_t length(int id) const { return starts[id + 1] - starts[id]; }
    static uint32_t place(uint64_t key) { return key * 0x9E3779B97F4A7C15ull >> 45; }

    const Pair *merge(int left, int right) const
    {
        const uint64_t key = (uint64_t)left << 32 | (uint32_t)right;
        for (uint32_t slot = place(key);; slot = (slot + 1) % SLOTS) {
            if (pairs[slot].key == key) return &pairs[slot];
            if (pairs[slot].key == NO_PAIR) return NULL;
        }
    }

    int specialAt(const std::string &text, size_t at) const
    {
        for (int one : special) if (!text.compare(at, length(one), texts, starts[one], length(one))) return one;
        return -1;
    }

    // The bytes of the character at s, or minus the bytes of a broken piece.
    static int character(const uint8_t *s, size_t left, uint32_t &code)
    {
        code = s[0];
        if (code < 0x80) return 1;
        const int more = code >= 0xF5 ? 0 : code >= 0xF0 ? 3 : code >= 0xE0 ? 2 : code >= 0xC2 ? 1 : 0;
        if (!more) return -1;
        // The second byte's limits keep out long forms, surrogates and codes past the last one.
        const uint8_t low = code == 0xE0 ? 0xA0 : code == 0xF0 ? 0x90 : 0x80;
        const uint8_t high = code == 0xED ? 0x9F : code == 0xF4 ? 0x8F : 0xBF;
        code &= 0x3F >> more;
        for (int i = 1; i <= more; i++) {
            if ((size_t)i >= left || s[i] < (i == 1 ? low : 0x80) || s[i] > (i == 1 ? high : 0xBF)) return -i;
            code = code << 6 | (s[i] & 0x3F);
        }
        return more + 1;
    }

    // Cuts text without special tokens into words, as the pattern in bonsai_tokens.py does, and each word into tokens.
    void plain(const std::string &text, size_t from, size_t to, std::vector<int> &out) const
    {
        std::vector<uint8_t> kind;
        std::vector<uint32_t> at;                                   // where each character starts, and the end
        kind.reserve(to - from + 1);
        at.reserve(to - from + 1);
        for (size_t i = from; i < to;) {
            uint32_t code;
            const int n = character((const uint8_t *)&text[i], to - i, code);
            kind.push_back(kinds[code]);
            at.push_back(i);
            i += n;
        }
        const size_t end = kind.size();
        kind.push_back(OTHER);
        at.push_back(to);
        std::vector<Part> parts;
        std::vector<Join> joins;
        for (size_t i = 0, next; i < end; i = next) {
            next = wordEnd(text, kind, at, i, end);
            word((const uint8_t *)&text[at[i]], at[next] - at[i], parts, joins, out);
        }
    }

    static size_t wordEnd(const std::string &text, const std::vector<uint8_t> &kind, const std::vector<uint32_t> &at,
                          size_t i, size_t end)
    {
        const auto run = [&](size_t from, Kind wanted) {
            while (from < end && kind[from] == wanted) from++;
            return from;
        };
        if (text[at[i]] == '\'' && i + 1 < end) {                   // 's 't 'm 'd 're 've 'll
            const char a = text[at[i + 1]] | 32, b = i + 2 < end ? text[at[i + 2]] | 32 : 0;
            if (a == 's' || a == 't' || a == 'm' || a == 'd') return i + 2;
            if ((a == 'r' && b == 'e') || (a == 'v' && b == 'e') || (a == 'l' && b == 'l')) return i + 3;
        }
        if (kind[i] == NUMBER) return i + 1;
        if (kind[i] == WORD) return run(i, WORD);
        if (kind[i] != LINE && i + 1 < end && kind[i + 1] == WORD) return run(i + 1, WORD);
        const size_t signs = i + (text[at[i]] == ' ');
        if (signs < end && kind[signs] == OTHER) return run(run(signs, OTHER), LINE);
        if (kind[i] == OTHER) return i + 1;
        size_t stop = i, line = i;                                  // spaces: up to the last line end among them,
        for (; stop < end && (kind[stop] == SPACE || kind[stop] == LINE); stop++) if (kind[stop] == LINE) line = stop + 1;
        if (line > i) return line;
        return stop == end || stop == i + 1 ? stop : stop - 1;      // or all but the one before the next word
    }

    // Joins the pair with the lowest rank, the first one of equals, until no pair is left to join.
    void word(const uint8_t *s, int size, std::vector<Part> &parts, std::vector<Join> &joins, std::vector<int> &out) const
    {
        const auto later = [](const Join &a, const Join &b) { return a.rank != b.rank ? a.rank > b.rank : a.at > b.at; };
        const auto offer = [&](int at) {
            if (at < 0 || parts[at].after < 0) return;
            if (const Pair *p = merge(parts[at].token, parts[parts[at].after].token)) {
                joins.push_back({p->rank, at, (int)p->token});
                std::push_heap(joins.begin(), joins.end(), later);
            }
        };
        parts.resize(size);
        joins.clear();
        for (int i = 0; i < size; i++) parts[i] = {(int)single[s[i]], i - 1, i + 1 < size ? i + 1 : -1};
        for (int i = 0; i < size; i++) offer(i);
        while (!joins.empty()) {
            const Join join = joins[0];
            std::pop_heap(joins.begin(), joins.end(), later);
            joins.pop_back();
            Part &left = parts[join.at];
            if (left.token < 0 || left.after < 0) continue;
            Part &right = parts[left.after];
            const Pair *p = merge(left.token, right.token);
            if (!p || p->rank != join.rank) continue;               // one of the two was joined to another meanwhile
            left.token = join.token;
            left.after = right.after;
            right.token = -1;
            if (left.after >= 0) parts[left.after].before = join.at;
            offer(left.before);
            offer(join.at);
        }
        for (int i = 0; i >= 0 && i < size; i = parts[i].after) out.push_back(parts[i].token);
    }
};

}  // namespace tokens