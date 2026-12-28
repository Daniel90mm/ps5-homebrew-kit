// Runs the Bonsai model with the lists of a bundle (model/bonsai_bundle.py): what begin, generate, send and receive do
// in model/bonsai_engine.py, without the laptop. The place in the text and the choice of each token are in graphics
// memory, so the same lists serve every token. Always the likeliest token: the lists cannot do anything else.
// One thread uses an Engine; only stopping, loaded and speed figures may be touched from another.
#pragma once
#include <algorithm>
#include <atomic>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <string>
#include <time.h>
#include <vector>

#include "checksum.h"
#include "machine.h"

namespace engine {

struct Mark {                               // keep what is read up to here, or up to 2 tokens before it
    int length;
    bool person;                            // for long, with its keys and values; else until another text is read
};

struct Options {
    int words = 1024;                       // the most tokens to write
    std::vector<Mark> marks;                // from the shortest to the longest
    bool narrow = false;                    // do not use mind.wide: to compare
};

struct Piece {                              // what one step did
    std::vector<int> tokens;                // new ones, without the one that ends an answer
    double seconds = 0;                     // of the graphics chip
    int counted = 0;                        // tokens for a speed figure; with the one that ends an answer
    bool reading = false;                   // it read the text, up to here:
    int read = 0, toRead = 0;               // tokens of this text that had to be read
};

class Engine {
public:
    std::string error;                      // why the last call failed; "" after an end as planned
    std::atomic<bool> stopping{false};      // true: end soon. Whoever starts the next answer sets it back.
    std::atomic<float> loaded{0};           // 0 to 1, while open runs

    // Reads folder/mind.bundle and the two model files it names. Takes seconds.
    bool open(const Machine &with, const char *folder)
    {
        error.clear();
        opened = running = broken = false;
        reached = 0;
        loaded = 0;
        machine = with;
        FILE *file = fopen((std::string(folder) + "/mind.bundle").c_str(), "rb");
        if (!file) return fail("cannot open mind.bundle");
        opened = install(file, folder);
        fclose(file);
        return opened;
    }

    // The bytes of the two pools that the bundle in a folder needs. False: there is none.
    // With mind.keep there (model/bonsai_keep.py), also the memory to keep the starts of so many people's texts: see cost.
    static bool needs(const char *folder, size_t bytes[2], int people = 0)
    {
        Header h;
        FILE *file = fopen((std::string(folder) + "/mind.bundle").c_str(), "rb");
        const bool found = file && fread(&h, sizeof h, 1, file) == 1 && !memcmp(h.magic, "MINDBND1", 8);
        if (file) fclose(file);
        if (found) bytes[CACHED] = h.shared, bytes[GPU] = h.graphics;
        Wide w;
        if (found && w.read(folder, h.check)) bytes[CACHED] = w.head.list + w.head.bytes, bytes[GPU] = w.head.graphics;
        Keeper k;
        if (found && people > 0 && k.read(folder, h.check)) {
            bytes[CACHED] = std::max(bytes[CACHED], (size_t)whole(h.shared) + LIST_ROOM);
            bytes[GPU] = whole(bytes[GPU]) + PAGE + TALKS * k.state + people * (k.state + k.places(PERSON));
        }
        return found;
    }

    int people() const { return std::max(0, (int)kept.size() - TALKS); }     // whose starts it can keep
    int start() const { return from; }              // tokens of the last text that did not have to be read
    bool reading() const { return running && position < last; }

    int context() const { return head.context; }
    int lanes() const { return head.lanes; }        // an answer needs lanes - 1 places after its last token
    int widest() const { return wide.head.lanes; }  // tokens a pass can read with mind.wide, 0: it is not in use
    bool dead() const { return broken; }            // a list did not end: nothing works until the program starts again

    // Starts an answer to the text. Reads on from the text read last if that is a start of this one, or from the longest
    // start of it that a mark kept. The model's memory cannot go back, so nothing between those helps.
    bool begin(const std::vector<int> &text, const Options &options)
    {
        running = false;
        if (!opened || broken) return fail(broken ? "the graphics chip did not finish a job, start the program again" : "not open");
        error.clear();
        const int length = text.size(), words = options.words, room = head.context, lanes = head.lanes;
        if (length < 1 || words < 1) return fail("no text or no words");
        if (length > room || words > room - length) return fail("the text is too long");
        for (const int one : text) if (one < 0 || (uint32_t)one >= head.vocab) return fail("the text has a wrong token");
        // The guesses' head looks three tokens back, and a guess needs a place after the last token.
        guess = length >= lanes && length + words + lanes - 1 <= room;
        last = length - 1;
        end = last + words;
        position = reached > 0 && reached < length && std::equal(text.begin(), text.begin() + reached, history.begin()) ? reached : 0;
        reached = 0;
        bool back = false;
        if (!restore(text, back)) return false;
        from = position;
        history = text;
        marks = options.marks;
        most = options.narrow ? 0 : wide.head.lanes;
        passes = made = 0;

        const uint32_t at = position, zeros[8] = {}, written = back ? 0 : at, lane[] = {at, at + 1, at + 2}, limit[] = {(uint32_t)end, head.stops[0], head.stops[1], 0}, after[MOST_WIDE] = {};
        // After going back, the tokens before the place may be another text's.
        const bool fine = put(head.tokens + 4ull * written, &text[written], 4 * (length - written)) && put(head.best, zeros, 8 * head.lanes)
                          && put(head.limit, zeros, 8 * head.lanes) && put(head.position, lane, 4 * head.lanes)
                          && put(head.position + 64, limit, sizeof limit) && put(head.position + 128, zeros, 4)
                          && (at || put(head.position + 192, zeros, 4))
                          // A wide pass also looks at up to 16 tokens behind the text: they must be tokens.
                          && put(head.tokens + 4ull * length, after, 4 * std::min<int>(MOST_WIDE, room + 4 - length));
        if (!fine) return fail("cannot write to graphics memory");
        if (!run(lists[at ? RESUME : BEGIN], 0)) return false;
        reached = position;
        return running = save();
    }

    // One job of the graphics chip, a few milliseconds. False: the answer is complete, or stopped, or error is set.
    bool step(Piece &piece)
    {
        piece.tokens.clear();
        piece.seconds = piece.counted = 0;
        piece.reading = position < last;
        if (!running) return false;
        const int done = history.size() - 1;
        if (stopping || (!piece.reading && done >= end)) return running = false;

        int kind, count, window = 0, wanted;
        if (piece.reading) {
            int until = last;
            for (const Mark &m : marks) if (m.length - position >= (int)head.lanes) until = std::min(until, m.length);
            // Not at the very start: the guesses' head looks three places back.
            const int threes = (until - position) / head.lanes;
            if (most && position >= (int)head.lanes && until - position > (int)head.lanes && position + most < (int)head.context) {
                kind = WIDE;
                count = 1;
                wanted = std::min(until, position + most);
                const uint32_t stop = wanted;
                if (!put(wide.head.until, &stop, 4)) return halt("cannot write to graphics memory");
            } else {
                kind = (threes ? PROMPT_PAIR : PROMPT) + (guess ? GUESSING : 0);
                count = threes ? std::min<int>(head.batch, threes) : 1;
                wanted = position + count * (threes ? head.lanes : 1);
            }
        } else {
            const double rate = passes ? (double)made / passes : 1;
            const int need = (end - done) / rate + 0.999999;
            kind = PICK + (guess ? GUESSING : 0);
            count = std::max(1, std::min<int>(head.batch, need));
            window = std::min<int>(head.batch * head.lanes, head.context - done - 1);
            wanted = done + 1;
        }
        const uint32_t skip = kind == WIDE ? 0 : head.batch - count;
        if (!run(kind == WIDE ? List{wide.head.list, 0, wide.head.bytes} : lists[kind], skip)) return running = false;

        uint32_t tokens[MOST_BATCH * MOST_LANES], now;
        uint64_t times[2 * MOST_BATCH];
        const int before = reached;
        reached = 0;                        // if what follows fails, the next answer reads its text from the start
        if ((window && !get(GPU, head.tokens + 4ull * (done + 1), tokens, 4 * window)) || !get(GPU, head.position, &now, 4)
            || !get(CACHED, head.times + 16 * skip, times, 16 * count)) return halt("cannot read from graphics memory");
        const bool sane = piece.reading ? now == (uint32_t)wanted : now >= (uint32_t)wanted && now <= (uint32_t)std::min(end, done + window);
        if (!sane) return halt("the graphics chip went from token " + std::to_string(before) + " to " + std::to_string(now));
        piece.seconds = (times[2 * count - 1] - times[0]) / 1e8;
        if (piece.reading) {
            position = now;
            piece.counted = count;
        } else {
            for (int i = 0; i < (int)now - done; i++) {
                if (tokens[i] >= head.vocab) return halt("the graphics chip wrote a wrong token");
                history.push_back(tokens[i]);
                piece.counted++;
                if (!running) continue;
                if (tokens[i] == head.stops[0] || tokens[i] == head.stops[1]) running = false;
                else piece.tokens.push_back(tokens[i]);
            }
            passes += count;
            made += piece.counted;
        }
        piece.read = position - from;
        piece.toRead = last - from;
        reached = now;
        return !piece.reading || save() || (running = false);
    }

private:
    enum { BEGIN, RESUME, PROMPT, PROMPT_PAIR, PICK, LISTS = 8, GUESSING = 3, WIDE = 8 };     // the order of LISTS in bonsai_bundle.py
    enum { FILES = 2, MOST_BATCH = 8, MOST_LANES = 3, MOST_WIDE = 16, SAMPLE = 1 << 20, PART = 32 << 20, JOB_MS = 5000 };
    struct Header {
        char magic[8];
        uint64_t bytes;
        uint32_t check, context, vocab, lanes, batch, times, stops[2], tokens, position, best, limit, blocks, places;
        uint64_t shared, graphics;
    };
    struct List { uint32_t at, each, whole; };
    struct ModelFile { char name[104]; uint32_t sums[3], unused; uint64_t at, bytes; };
    struct Block { uint32_t pool, unused; uint64_t at, bytes, from; };          // from 0: zeros
    struct Area { uint64_t at, bytes; };
    struct Place { uint32_t at, how; uint64_t offset; };                        // how: the pool, and 8 << 8 for an address / 256
    enum { PAGE = 65536, LIST_ROOM = 65536, TALKS = 2, PERSON = 1024, UNIT = 4096 };

    struct Keeper {                         // mind.keep: where the model's memory of a text lies
        struct Kept { char magic[8]; uint32_t bundle, check, areas, caches, heads, stride, block, code; } head;
        std::vector<Area> areas;
        std::vector<uint64_t> caches;
        std::vector<uint8_t> code;
        uint64_t state = 0;                 // bytes of the areas

        uint64_t blocks(int length) const { return (uint64_t)(length + 63) / 64 * head.block; }     // of a head in a cache
        uint64_t places(int length) const { return blocks(length) * head.heads * head.caches; }

        bool read(const char *folder, uint32_t bundle)
        {
            FILE *file = fopen((std::string(folder) + "/mind.keep").c_str(), "rb");
            if (!file) return false;
            bool fine = fread(&head, sizeof head, 1, file) == 1 && !memcmp(head.magic, "MINDKEP1", 8) && head.bundle == bundle
                        && head.areas > 0 && head.areas < 1000 && head.caches > 0 && head.caches < 1000
                        && head.code > 0 && head.code < PAGE && head.heads > 0 && head.heads <= 64
                        && head.block > 0 && head.block % UNIT == 0 && head.stride >= head.block && head.stride % UNIT == 0;
            fine = fine && take(file, areas, head.areas) && take(file, caches, head.caches) && take(file, code, head.code);
            fclose(file);
            if (!fine) return false;
            uint32_t sum = checksum(areas.data(), sizeof(Area) * areas.size());
            sum = checksum(caches.data(), 8 * caches.size(), sum);
            state = 0;
            for (const Area &a : areas) {
                if (!a.bytes || a.bytes % UNIT || a.bytes > UINT64_MAX - state) return false;
                state += a.bytes;
            }
            const uint64_t most_block = blocks(PERSON);
            if (!state || most_block / head.block != (uint64_t)(PERSON + 63) / 64 || head.stride < most_block) return false;
            if (most_block > UINT64_MAX / head.heads || most_block * head.heads > UINT64_MAX / head.caches) return false;
            return checksum(code.data(), code.size(), sum) == head.check;
        }
    };
    struct Wide {                           // mind.wide (bonsai_prompt.py): a list that reads 1 to lanes tokens a pass
        struct Head {
            char magic[8];
            uint32_t bundle, check, lanes, until, list, bytes, places, code;    // until: the word with the place to stop at
            uint64_t at, graphics;          // where the shaders go, and the end of all it needs
        } head = {};
        std::vector<Place> places;
        std::vector<uint8_t> words, code;

        // Without the file, or with one of another bundle, lanes stays 0: then nothing is read wide.
        bool read(const char *folder, uint32_t bundle)
        {
            FILE *file = fopen((std::string(folder) + "/mind.wide").c_str(), "rb");
            if (!file) return false;
            bool fine = fread(&head, sizeof head, 1, file) == 1 && !memcmp(head.magic, "MINDWID1", 8) && head.bundle == bundle
                        && head.lanes <= MOST_WIDE && head.bytes < 4 << 20 && head.places < 100000 && head.code < 4 << 20;
            fine = fine && take(file, places, head.places) && take(file, words, head.bytes) && take(file, code, head.code);
            fclose(file);
            if (fine) {
                const uint32_t sum = checksum(words.data(), words.size(), checksum(places.data(), sizeof(Place) * places.size()));
                fine = checksum(code.data(), code.size(), sum) == head.check;
            }
            if (!fine) head = {};
            return fine;
        }
    };
    struct Slot {                           // what was kept: the first TALKS without keys and values
        uint64_t at;
        std::vector<int> text;
        uint32_t used;
    };
    struct Copy { uint64_t from, to, bytes; };

    Header head = {};
    Machine machine = {};
    std::vector<List> lists;
    bool opened = false, running = false, broken = false, guess = false;
    Wide wide;
    Keeper keeper;
    std::vector<Slot> kept;
    std::vector<Mark> marks;
    uint64_t copier = 0;                    // where copy.s is
    uint32_t uses = 0;
    std::vector<int> history;               // the text and the answer, as far as it is known
    int position = 0, from = 0, last = 0, end = 0;
    int reached = 0;                        // tokens of history that the model's memory in the graphics chip holds
    int passes = 0, made = 0;
    int most = 0;                           // tokens a wide pass reads, 0: none in this answer

    bool fail(const std::string &what) { error = what; return false; }
    bool halt(const std::string &what) { running = false; return fail(what); }
    bool put(uint64_t at, const void *data, size_t bytes) { return machine.write(machine.self, GPU, at, data, bytes); }
    bool get(Pool pool, uint64_t at, void *data, size_t bytes) { return machine.read(machine.self, pool, at, data, bytes); }

    // Runs a list from one of its passes on.
    bool run(const List &list, uint32_t skip)
    {
        for (int ms; (ms = machine.rest(machine.self)) != 0;) {
            if (ms < 0) return halt("the console must not work any more");
            const timespec some = {0, std::min(ms, 50) * 1000000};
            nanosleep(&some, NULL);
            if (stopping) return running = false;
        }
        if (machine.submit(machine.self, list.at + skip * list.each, list.whole - skip * list.each, JOB_MS)) return true;
        broken = true;
        reached = 0;
        return halt("the graphics chip refused a job or did not finish it");
    }

    static uint64_t whole(uint64_t bytes) { return (bytes + PAGE - 1) / PAGE * PAGE; }

    // Uses what the machine has more than the bundle needs. Without mind.keep or room for it nothing is kept.
    bool prepareKeeping(const char *folder)
    {
        kept.clear();
        keeper = Keeper();
        const uint64_t first = whole(wide.head.lanes ? wide.head.graphics : head.graphics) + PAGE;
        if (machine.size[CACHED] < whole(head.shared) + LIST_ROOM || !keeper.read(folder, head.check)
            || machine.size[GPU] < first + TALKS * keeper.state) return true;
        copier = first - PAGE;
        if (!put(copier, keeper.code.data(), keeper.code.size())) return fail("cannot write to graphics memory");
        for (uint64_t at = first; machine.size[GPU] - at >= keeper.state + (kept.size() < TALKS ? 0 : keeper.places(PERSON));) {
            const uint64_t step = keeper.state + (kept.size() < TALKS ? 0 : keeper.places(PERSON));
            if (!step) break;
            kept.push_back({at, {}, 0});
            at += step;
        }
        return true;
    }

    // Everything a slot holds, between it and the place where the model works.
    void parts(const Slot &slot, bool keys, bool out, std::vector<Copy> &to) const
    {
        uint64_t at = slot.at;
        const auto part = [&](uint64_t live, uint64_t bytes) {
            to.push_back(out ? Copy{live, at, bytes} : Copy{at, live, bytes});
            at += bytes;
        };
        for (const Area &a : keeper.areas) part(a.at, a.bytes);
        if (keys)
            for (const uint64_t cache : keeper.caches)
                for (uint32_t h = 0; h < keeper.head.heads; h++) part(cache + (uint64_t)h * keeper.head.stride, keeper.blocks(slot.text.size()));
    }

    // One list: every copy at once, then the marker. The packets are those of add_job and when_done in gpu.h.
    bool copy(const std::vector<Copy> &all)
    {
        std::vector<uint32_t> w;
        const auto set = [&](uint32_t address, const std::vector<uint32_t> &values) {
            w.push_back(0xC0007600 | (uint32_t)values.size() << 16);
            w.push_back((address - 0xB000) / 4);
            w.insert(w.end(), values.begin(), values.end());
        };
        const uint64_t code = machine.address[GPU] + copier, base = machine.address[GPU], marker = machine.address[CACHED];
        set(0xB810, {0, 0, 0});
        set(0xB81C, {64, 1, 1});
        set(0xB830, {(uint32_t)(code >> 8), (uint32_t)(code >> 40)});
        set(0xB848, {0x602C0000 | (20 - 1) / 4, 6 << 1 | 3 << 7});
        set(0xB854, {0});
        set(0xB858, {0xFFFFFFFF, 0xFFFFFFFF});
        set(0xB864, {0, 0});
        set(0xB890, {0, 0, 0, 0});
        set(0xB8A0, {0});
        for (const Copy &c : all) {
            if (c.bytes < UNIT || c.bytes % UNIT || !fits(GPU, c.from, c.bytes) || !fits(GPU, c.to, c.bytes)) return fail("mind.keep has a wrong place");
            set(0xB900, {(uint32_t)base, (uint32_t)(base >> 32), (uint32_t)std::min<uint64_t>(machine.size[GPU], 0xFFFFF000), 0x31016FAC,
                         (uint32_t)c.from, (uint32_t)c.to});
            w.insert(w.end(), {0xC0031500, (uint32_t)(c.bytes / UNIT), 1, 1, 0x41});
        }
        w.insert(w.end(), {0xC0004600, 0x407, 0xC0064900, 0x0030C528, 0x20000000, (uint32_t)marker, (uint32_t)(marker >> 32), 1, 0, 0});
        const List list = {(uint32_t)whole(head.shared), 0, (uint32_t)(4 * w.size())};
        if (list.whole > LIST_ROOM) return fail("too much to keep for one list");
        return (machine.write(machine.self, CACHED, list.at, w.data(), list.whole) || fail("cannot write to the memory")) && run(list, 0);
    }

    static bool starts(const std::vector<int> &text, const std::vector<int> &with)
    {
        return !with.empty() && with.size() < text.size() && std::equal(with.begin(), with.end(), text.begin());
    }

    // Goes back to the longest kept start of the text, if that is more than position. False: a job failed.
    bool restore(const std::vector<int> &text, bool &back)
    {
        // Keys and values lie by place. A talk's stay right only while every text read since begins like it.
        for (size_t i = 0; i < kept.size() && i < TALKS; i++) if (!starts(text, kept[i].text)) kept[i].text.clear();
        Slot *best = nullptr;
        for (Slot &one : kept) if (starts(text, one.text) && (int)one.text.size() > position) best = &one, position = one.text.size();
        if (!best) return true;
        back = true;
        best->used = ++uses;
        std::vector<Copy> all;
        parts(*best, best - kept.data() >= TALKS, false, all);
        return copy(all);
    }

    // Keeps the text up to position for each mark that is due. False: a job failed.
    bool save()
    {
        for (const Mark &mark : marks) {
            if (kept.empty() || position < 1 || mark.length < position || mark.length - position >= (int)head.lanes || (mark.person && position > PERSON)) continue;
            const size_t first = mark.person ? TALKS : 0, end = mark.person ? kept.size() : (size_t)TALKS;
            Slot *slot = nullptr;
            bool have = false;
            for (size_t i = first; i < end; i++) {
                have |= kept[i].text.size() + head.lanes > (size_t)mark.length && kept[i].text.size() <= (size_t)mark.length
                        && std::equal(kept[i].text.begin(), kept[i].text.end(), history.begin());  // one of the passes near the mark is enough
                if (!slot || (!slot->text.empty() && (kept[i].text.empty() || kept[i].used < slot->used))) slot = &kept[i];
            }
            if (have || !slot) continue;
            slot->text.assign(history.begin(), history.begin() + position);
            slot->used = ++uses;
            std::vector<Copy> all;
            parts(*slot, mark.person, true, all);
            if (!copy(all)) { slot->text.clear(); return false; }
        }
        return true;
    }

    template <class T> static bool take(FILE *file, std::vector<T> &to, size_t count)
    {
        to.resize(count);
        return fread(to.data(), sizeof(T), count, file) == count;
    }

    bool fits(uint32_t pool, uint64_t at, uint64_t bytes) const
    {
        return pool <= GPU && at <= machine.size[pool] && bytes <= machine.size[pool] - at;
    }

    bool install(FILE *file, const char *folder)
    {
        static_assert(sizeof(Header) == 88 && sizeof(List) == 12 && sizeof(ModelFile) == 136 && sizeof(Block) == 32
                      && sizeof(Place) == 16, "bonsai_bundle.py writes these");
        std::vector<uint8_t> some(SAMPLE);
        if (fread(&head, sizeof head, 1, file) != 1 || memcmp(head.magic, "MINDBND1", 8)) return fail("mind.bundle is no bundle of this version");
        uint32_t sum = checksum(&head.context, sizeof head - offsetof(Header, context));
        uint64_t bytes = sizeof head;
        for (size_t n; (n = fread(some.data(), 1, some.size(), file)) > 0; bytes += n) sum = checksum(some.data(), n, sum);
        if (bytes != head.bytes || sum != head.check) return fail("mind.bundle is damaged");
        if (head.lanes != MOST_LANES || head.batch < 1 || head.batch > MOST_BATCH || head.blocks > 100000 || head.places > 10000000
            || head.context > 1 << 20) return fail("mind.bundle has sizes this program does not know");
        if (machine.size[CACHED] < head.shared || machine.size[GPU] < head.graphics)
            return fail("needs " + std::to_string((head.shared >> 20) + 1) + " MB of shared and "
                        + std::to_string((head.graphics >> 20) + 1) + " MB of graphics memory");
        if (machine.address[CACHED] % 65536 || machine.address[GPU] % 65536) return fail("the memory does not start on a line of 64 KB");

        std::vector<ModelFile> files;
        std::vector<Block> blocks;
        std::vector<Place> places;
        fseek(file, sizeof head, SEEK_SET);
        if (!take(file, lists, LISTS) || !take(file, files, FILES) || !take(file, blocks, head.blocks) || !take(file, places, head.places))
            return fail("cannot read mind.bundle");
        uint64_t all = 0, ready = 0;
        for (ModelFile &one : files) {
            one.name[sizeof one.name - 1] = 0;
            if (!belongs(one, folder, some)) return false;
            if (!fits(GPU, one.at, one.bytes)) return fail("mind.bundle puts a file outside the memory");
            all += one.bytes;
        }
        for (const ModelFile &one : files)
            for (uint64_t at = 0, n; at < one.bytes; at += n) {
                n = std::min<uint64_t>(PART, one.bytes - at);
                if (stopping) return fail("stopped while loading");
                if (!machine.load(machine.self, GPU, one.at + at, (std::string(folder) + "/" + one.name).c_str(), at, n))
                    return fail(std::string("cannot load ") + one.name);
                loaded = (float)(ready += n) / all;
            }
        for (const Block &one : blocks) {
            if (!fits(one.pool, one.at, one.bytes)) return fail("mind.bundle writes outside the memory");
            if (one.from) fseek(file, one.from, SEEK_SET);
            else std::fill(some.begin(), some.end(), 0);
            for (uint64_t at = 0, n; at < one.bytes; at += n) {
                n = std::min<uint64_t>(some.size(), one.bytes - at);
                if (one.from && fread(some.data(), 1, n, file) != n) return fail("cannot read mind.bundle");
                if (!machine.write(machine.self, (Pool)one.pool, one.at + at, some.data(), n)) return fail("cannot write to the memory");
            }
        }
        history.reserve(head.context + MOST_BATCH * MOST_LANES);
        return setPlaces(places) && prepareWide(folder) && prepareKeeping(folder);
    }

    // Uses mind.wide if it is there and the machine has the memory it needs.
    bool prepareWide(const char *folder)
    {
        wide = Wide();
        if (!wide.read(folder, head.check)) return true;
        const Wide::Head &h = wide.head;
        if (!fits(CACHED, h.list, h.bytes) || !fits(GPU, 0, h.graphics) || !fits(GPU, h.at, h.code) || !fits(GPU, h.until, 4)) {
            wide = Wide();
            return true;
        }
        return ((machine.write(machine.self, CACHED, h.list, wide.words.data(), h.bytes) && put(h.at, wide.code.data(), h.code))
                || fail("cannot write to the memory")) && setPlaces(wide.places);
    }

    // The addresses in lists that lie in memory already.
    bool setPlaces(const std::vector<Place> &places)
    {
        for (const Place &one : places) {
            const uint32_t pool = one.how & 255, shift = one.how >> 8;
            if (pool > GPU || shift > 8 || !fits(CACHED, one.at, 8) || !fits(pool, one.offset, 0)) return fail("mind.bundle has a wrong address");
            const uint64_t address = (machine.address[pool] + one.offset) >> shift;
            if (!machine.write(machine.self, CACHED, one.at, &address, 8)) return fail("cannot write to the memory");
        }
        return true;
    }

    // The file the bundle was made for: its size, and a megabyte at its start, middle and end.
    bool belongs(const ModelFile &one, const char *folder, std::vector<uint8_t> &some)
    {
        FILE *file = fopen((std::string(folder) + "/" + one.name).c_str(), "rb");
        if (!file) return fail(std::string("cannot open ") + one.name);
        fseeko(file, 0, SEEK_END);
        bool same = (uint64_t)ftello(file) == one.bytes;
        const int64_t starts[] = {0, (int64_t)one.bytes / 2 - SAMPLE / 2, (int64_t)one.bytes - SAMPLE};
        for (int i = 0; i < 3 && same; i++) {
            fseeko(file, std::max<int64_t>(0, starts[i]), SEEK_SET);
            same = checksum(some.data(), fread(some.data(), 1, SAMPLE, file)) == one.sums[i];
        }
        fclose(file);
        return same || fail(std::string(one.name) + " is not the file mind.bundle was made for");
    }
};

}  // namespace engine
