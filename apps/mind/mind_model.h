// The real mind: a Bonsai model on the graphics chip, driven by a thread of its own. What a game calls is in mind.h.
//
//   mind::Model m(machine);              machine.h; on the PS5 from machine_ps5.h
//
// It holds one conversation, as the tokens that were really written. If the turns given
// to ask are that conversation and more, only the new part is read; else what follows the longest start that was kept: the
// first SYSTEM turn, or all before a later SYSTEM turn (engine.h, Mark). prepare reads and keeps before anybody asks.
#pragma once
#include <pthread.h>

#include "engine.h"
#include "mind.h"
#include "tokens.h"

namespace mind {

class Model : public Mind {
public:
    explicit Model(const Machine &with) : machine(with) {}
    ~Model() override
    {
        if (!started) return;
        {
            Hold hold(lock);
            leaving = true;
            brain.stopping = true;
            pthread_cond_signal(&wake);
        }
        pthread_join(thread, NULL);         // at most until the job that runs now has ended
    }

    bool open(const char *folder) override
    {
        if (started) return refuse("the mind is open already");
        if (!folder) return refuse("no folder");
        place = folder;
        text.reserve(32 << 10);
        problem = "";
        status = LOADING;
        pthread_attr_t how;
        pthread_attr_init(&how);
        started = !pthread_attr_setstacksize(&how, 512 << 10) && !pthread_create(&thread, &how, enter, this);
        pthread_attr_destroy(&how);
        if (!started) status = CLOSED;
        return started || refuse("cannot start a thread");
    }

    bool ask(const Turn *turns, int count, int most) override
    {
        Hold hold(lock);                    // the thread waits for a question, so all it uses is free
        if (status != READY || asked) return refuse("the mind is not ready");
        if (count < 1 || !turns || turns[count - 1].role != USER) return refuse("the last turn must be the user's");
        if (most < 1) return refuse("an answer needs at least one token");
        for (int i = 0; i < count; i++) if (!turns[i].text) return refuse("a turn has no text");
        size_t known = 0;
        while (known < said.size() && known < (size_t)count && said[known].role == turns[known].role
               && said[known].text == strip(turns[known].text)) known++;
        const bool more = known == said.size() && known < (size_t)count;
        std::vector<int> all;
        std::vector<engine::Mark> places;
        if (more) all = ids;
        write(all, places, turns, more ? known : 0, count);
        all.push_back(start);
        plain(all, "assistant\n");          // and an empty thought: an answer without thinking
        all.push_back(think);
        plain(all, "\n\n");
        all.push_back(thought);
        plain(all, "\n\n");
        const int room = brain.context() - (int)all.size() - brain.lanes() + 1;
        if (most > room) return refuse("the text is too long");
        ids.swap(all);
        marks.swap(places);
        early.clear();
        if (reading) brain.stopping = true;
        halted = false;
        if (!more) said.clear();
        for (int i = said.size(); i < count; i++) said.push_back({turns[i].role, strip(turns[i].text)});
        said.push_back({ASSISTANT, ""});
        words = most;
        problem = "";
        text.clear();
        taken = 0;
        rate = 0;
        asked = true;
        over = false;
        status = READING;
        pthread_cond_signal(&wake);
        return true;
    }

    bool prepare(const Turn *turns, int count, int room = 0) override
    {
        Hold hold(lock);
        if (status != READY || asked || count < 1 || !turns) return false;
        for (int i = 0; i < count; i++) if (!turns[i].text) return false;
        std::vector<int> all;
        std::vector<engine::Mark> places;
        write(all, places, turns, 0, count);
        all.push_back(start);               // every turn begins with it, and the last token is not read yet
        if ((int)all.size() + brain.lanes() + room > brain.context()) return false;
        early.swap(all);
        earlyMarks.swap(places);
        if (reading) brain.stopping = true;
        pthread_cond_signal(&wake);
        return true;
    }

    News poll(char *to, size_t room) override
    {
        News news;
        if (to && room) to[0] = 0;
        Hold hold(lock);                    // the thread holds it only to add a piece of text
        if (to && room >= 8) {
            size_t n = std::min(room - 1, text.size() - taken);
            while (n && taken + n < text.size() && (text[taken + n] & 0xC0) == 0x80) n--;
            memcpy(to, text.data() + taken, n);
            to[n] = 0;
            taken += n;
            news.bytes = n;
        }
        if (over && taken == text.size()) {
            news.finished = true;
            over = asked = false;
            status = brain.dead() ? FAILED : READY;
        }
        news.status = status;
        news.ahead = reading || !early.empty();
        news.tokens = asks, news.read = asks - begun, news.chip = chip;
        news.loaded = status == LOADING ? brain.loaded.load() : status == CLOSED || status == FAILED ? 0 : 1;
        return news;
    }

    void stop() override
    {
        Hold hold(lock);
        if (status == READING || status == WRITING) halted = true, brain.stopping = true;
        else if (reading || !early.empty()) early.clear(), earlyMarks.clear(), brain.stopping = true;
    }
    float speed() const override { return rate; }
    const char *error() const override { return problem; }
    // Tokens of the conversation, with the last answer; for a log. Not while an answer is written.
    int length() const { return ids.size(); }
    // Of those, how many did not have to be read for the last answer.
    int known() const { return begun; }
    int people() const override { return status == READY ? brain.people() : 0; }

private:
    struct Said { Role role; std::string text; };
    struct Hold {
        pthread_mutex_t &lock;
        explicit Hold(pthread_mutex_t &l) : lock(l) { pthread_mutex_lock(&lock); }
        ~Hold() { pthread_mutex_unlock(&lock); }
    };

    Machine machine;
    engine::Engine brain;
    tokens::Tokens vocabulary;
    pthread_t thread;
    pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
    pthread_cond_t wake = PTHREAD_COND_INITIALIZER;
    std::string place, text;                // text: the answer, of which poll has taken a part
    size_t taken = 0;
    std::atomic<Status> status{CLOSED};
    std::atomic<const char *> problem{""};
    std::atomic<float> rate{0};
    std::atomic<bool> halted{false};        // stop was called for this answer
    bool started = false, leaving = false, asked = false, over = false;
    bool reading = false;                   // the thread reads ahead; what it reads next is in early
    std::vector<int> early;
    std::vector<engine::Mark> marks, earlyMarks;    // of ids and of early
    std::atomic<int> begun{0};
    int asks = 0;                           // tokens of the question, once text has come
    float chip = 0;                         // seconds of the graphics chip to read them
    std::string trouble;                    // what problem points to after an answer
    std::vector<Said> said;                 // the conversation, and as tokens:
    std::vector<int> ids;
    int words = 0, start = 0, finish = 0, think = 0, thought = 0;

    bool refuse(const char *why) { problem = why; return false; }

    static std::string strip(const char *text)
    {
        const char *const spaces = " \t\r\n";
        std::string s = text;
        s.erase(0, s.find_first_not_of(spaces));
        s.erase(s.find_last_not_of(spaces) + 1);
        return s;
    }

    void plain(std::vector<int> &to, const std::string &what) const
    {
        const std::vector<int> more = vocabulary.encode(what, false);
        to.insert(to.end(), more.begin(), more.end());
    }

    // As bonsai_tokens.py's message, but marks typed by a player stay letters.
    void message(std::vector<int> &to, Role role, const std::string &what) const
    {
        to.push_back(start);
        plain(to, (role == SYSTEM ? "system\n" : role == USER ? "user\n" : "assistant\n") + what);
        to.push_back(finish);
        plain(to, "\n");
    }

    // The turns from one on, and what of them is worth keeping.
    void write(std::vector<int> &to, std::vector<engine::Mark> &places, const Turn *turns, int from, int count) const
    {
        for (int i = from; i < count; i++) {
            if (i && turns[i].role == SYSTEM) places.push_back({(int)to.size(), false});
            message(to, turns[i].role, strip(turns[i].text));
            if (!i && turns[i].role == SYSTEM) places.push_back({(int)to.size(), true});
        }
    }

    static void *enter(void *self) { ((Model *)self)->work(); return NULL; }

    void work()
    {
        const char *why = load();
        {
            Hold hold(lock);
            if (why) problem = why;
            status = why ? FAILED : READY;
        }
        while (!why) {
            std::vector<int> text_ahead;
            engine::Options options;
            {
                Hold hold(lock);
                reading = false;
                while (!leaving && (!asked || over) && early.empty()) pthread_cond_wait(&wake, &lock);
                if (leaving) return;
                reading = !asked || over;
                brain.stopping = !reading && halted;
                if (reading) text_ahead.swap(early), options.marks.swap(earlyMarks), early.clear();
            }
            if (reading) {
                options.words = 1;
                engine::Piece piece;
                if (brain.begin(text_ahead, options)) while (brain.reading() && brain.step(piece)) {}
                Hold hold(lock);
                if (brain.dead() && !asked) trouble = brain.error, problem = trouble.c_str(), status = FAILED;
                continue;
            }
            answer();
            Hold hold(lock);
            over = true;
        }
    }

    const char *load()
    {
        if (!vocabulary.open((place + "/mind.vocab").c_str())) return vocabulary.error.c_str();
        start = vocabulary.id("<|im_start|>");
        finish = vocabulary.id("<|im_end|>");
        think = vocabulary.id("<think>");
        thought = vocabulary.id("</think>");
        if (start < 0 || finish < 0 || think < 0 || thought < 0) return "the vocabulary lacks the marks of a conversation";
        return brain.open(machine, place.c_str()) ? NULL : brain.error.c_str();
    }

    // Writes one answer. Until over is set, ids and said belong to this thread.
    void answer()
    {
        engine::Options options;
        options.words = words;
        options.marks = marks;
        engine::Piece piece;
        std::string letters;                // written, but its last letter is not complete
        double seconds = 0, readFor = 0;
        const int length = ids.size();
        int counted = 0;
        std::string whole;
        if (brain.begin(ids, options))
            while (brain.step(piece)) {
                begun = brain.start();
                if (piece.reading) { readFor += piece.seconds; continue; }
                seconds += piece.seconds;
                counted += piece.counted;
                if (seconds > 0) rate = counted / seconds;
                ids.insert(ids.end(), piece.tokens.begin(), piece.tokens.end());
                piece.tokens.erase(std::remove_if(piece.tokens.begin(), piece.tokens.end(),
                                                  [this](int id) { return vocabulary.isSpecial(id); }), piece.tokens.end());
                letters += vocabulary.decode(piece.tokens);
                if (whole.empty()) letters.erase(0, letters.find_first_not_of(" \t\r\n"));
                const size_t n = complete(letters);
                const std::string part = tokens::Tokens::repaired(letters.substr(0, n));
                letters.erase(0, n);
                whole += part;
                Hold hold(lock);
                status = WRITING;
                text += part;
                asks = length, chip = readFor;
            }
        trouble = brain.error;
        if (!trouble.empty()) problem = trouble.c_str();
        said.back().text = strip(whole.c_str());
        ids.push_back(finish);
        plain(ids, "\n");
    }

    // Bytes of s without a letter at its end that has not arrived whole.
    static size_t complete(const std::string &s)
    {
        for (size_t back = 1; back <= 3 && back <= s.size(); back++) {
            const uint8_t c = s[s.size() - back];
            if (c < 0x80) break;
            if (c >= 0xC0) return (c >= 0xF0 ? 4u : c >= 0xE0 ? 3u : 2u) > back ? s.size() - back : s.size();
        }
        return s.size();
    }
};

}  // namespace mind
