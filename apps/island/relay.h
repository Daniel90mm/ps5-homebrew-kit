// The game's side of the relay (protocol 1; the server's side is scripts/minds.py). Everything that comes back is untrusted.
// Parser is plain logic; Relay adds the socket, served by a thread of its own so that no frame ever waits.
#pragma once
#include <arpa/inet.h>
#include <netinet/in.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
#include <string>
#include <vector>

namespace isle {

static const int RELAY_PORT = 9060;
static const size_t MOST_MESSAGE = 16 * 1024, MOST_WORDS = 300;

enum Feel { CALM, HAPPY, ANGRY, SAD, AFRAID, SURPRISED, FEELS };  // the look on a face
static const char *const FEEL[FEELS] = {"calm", "happy", "angry", "sad", "afraid", "surprised"};

struct Request {
    int talk = 0;
    std::string who, save, said;
    int mood = 0;
    std::vector<std::string> knows, may;  // may: "id meaning"
    std::vector<std::string> about, claims;  // what the player's words can claim, about whom: "id meaning" too
    bool aloud = false;      // said came through the microphone: whoever answers may keep it in memory, never in a file
};
struct Piece {
    int talk = 0;
    std::string text, act, heard;            // heard: "otto drowned"
    int mood = 0, face = -1;                 // face: a Feel, -1 when nothing was said about it
    bool end = false, model = false;
};
// Additive Protocol v1 ambient village banter (overhear). Never blocks player talk.
struct BanterRequest {
    int id = 0;
    std::string a, b, save, topic;
    int moodA = 0, moodB = 0;
    bool secret = false;
};
struct Banter {
    int id = 0;
    std::string lineA, lineB;
    bool end = false, model = false;
};
static const size_t BANTER_LINE_LIMIT = 72;

static std::string escape(const std::string &s)
{
    std::string out;
    for (char c : s) {
        if (c == '\\') out += "\\\\";
        else if (c == '\n') out += "\\n";
        else if (c != '\r' && c != 0) out += c;
    }
    return out;
}

static std::string encode(const Request &r)
{
    std::string m = "talk " + std::to_string(r.talk) + "\nwho " + r.who + "\nsave " + r.save + "\n";
    for (const std::string &k : r.knows) m += "knows " + escape(k) + "\n";
    m += "mood " + std::to_string(r.mood) + "\n";
    for (const std::string &a : r.may) m += "may " + escape(a) + "\n";
    for (const std::string &a : r.about) m += "about " + escape(a) + "\n";
    for (const std::string &a : r.claims) m += "claim " + escape(a) + "\n";
    m += "said " + escape(r.said) + "\n\n";
    return m;
}

static std::string encodeBanter(const BanterRequest &r)
{
    std::string m = "overhear " + std::to_string(r.id) + "\na " + r.a + "\nb " + r.b + "\nsave " + r.save + "\n";
    m += "mood_a " + std::to_string(r.moodA) + "\nmood_b " + std::to_string(r.moodB) + "\n";
    if (r.secret) m += "secret 1\n";
    if (!r.topic.empty()) m += "topic " + escape(r.topic) + "\n";
    m += "\n";
    return m;
}

// UTF-8 to the letters the game can draw. Broken bytes, control codes and unknown letters fall away or become '?'.
static std::string plain(const std::string &from)
{
    static const struct { uint32_t code; const char *as; } AS[] = {
        {0xE6, "ae"}, {0xF8, "oe"}, {0xE5, "aa"}, {0xC6, "Ae"}, {0xD8, "Oe"}, {0xC5, "Aa"}, {0xE9, "e"}, {0xE8, "e"},
        {0xE1, "a"}, {0xE4, "a"}, {0xF6, "o"}, {0xFC, "u"}, {0x2018, "'"}, {0x2019, "'"}, {0x201C, "\""},
        {0x201D, "\""}, {0x2013, "-"}, {0x2014, ", "}, {0x2026, "..."},
    };
    std::string out;
    const uint8_t *s = (const uint8_t *)from.data(), *end = s + from.size();
    while (s < end) {
        const uint8_t first = *s++;
        uint32_t code = first;
        if (first >= 0x80) {
            const int more = first >= 0xF5 ? -1 : first >= 0xF0 ? 3 : first >= 0xE0 ? 2 : first >= 0xC2 ? 1 : -1;
            if (more < 0) { out += '?'; continue; }
            code = first & (0x3F >> more);
            int i = 0;
            for (; i < more && s < end && (*s & 0xC0) == 0x80; i++) code = code << 6 | (*s++ & 0x3F);
            if (i < more) { out += '?'; continue; }
        }
        if (code == '\n' || code == '\t') out += ' ';
        else if (code >= 32 && code < 127) out += (char)code;
        else if (code >= 160) {
            const char *as = "?";
            for (const auto &a : AS) if (a.code == code) as = a.as;
            out += as;
        }
    }
    return out;
}

static std::string unescape(const std::string &s)
{
    std::string out;
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] == '\\' && i + 1 < s.size()) {
            const char next = s[++i];
            out += next == 'n' ? '\n' : next;
        } else out += s[i];
    }
    return out;
}

// Cuts the byte stream into messages and keeps what belongs to one request.
struct Parser {
    int talk = 0;
    std::vector<std::string> may;  // action ids the request offered
    std::vector<std::string> heard;  // and every claim it can have heard
    std::string buffer;
    size_t words = 0;
    bool acted = false, moved = false, done = false;

    void begin(const Request &r)
    {
        talk = r.talk;
        may.clear();
        for (const std::string &a : r.may) may.push_back(a.substr(0, a.find(' ')));
        heard.clear();
        for (const std::string &a : r.about)
            for (const std::string &b : r.claims) heard.push_back(a.substr(0, a.find(' ')) + " " + b.substr(0, b.find(' ')));
        buffer.clear();
        words = 0;
        acted = moved = done = false;
    }

    // False: the stream cannot be trusted any more (a message over 16 KB).
    bool feed(const char *bytes, size_t n, std::vector<Piece> &out)
    {
        for (size_t i = 0; i < n; i++) {
            if (bytes[i] == '\r') continue;
            buffer += bytes[i];
            const size_t size = buffer.size();
            if (buffer == "\n") buffer.clear();
            else if (size >= 2 && buffer[size - 1] == '\n' && buffer[size - 2] == '\n') {
                message(out);
                buffer.clear();
            } else if (size > MOST_MESSAGE) return false;
        }
        return true;
    }

    void message(std::vector<Piece> &out)
    {
        Piece p;
        bool ours = false;
        for (size_t at = 0, next; at < buffer.size(); at = next + 1) {
            next = buffer.find('\n', at);
            const std::string line = buffer.substr(at, next - at);
            const size_t space = line.find(' ');
            const std::string key = line.substr(0, space), value = space == std::string::npos ? "" : line.substr(space + 1);
            if (key == "talk") ours = value == std::to_string(talk);
            else if (!ours || done) continue;  // talk comes first; what is not ours is dropped
            else if (key == "text") {
                std::string t = plain(unescape(value));
                if (words + t.size() > MOST_WORDS) t.resize(MOST_WORDS - words);
                words += t.size();
                p.text += t;
            } else if (key == "act" && !acted) {
                for (const std::string &a : may)
                    if (a == value) p.act = a, acted = true;
            } else if (key == "heard") {
                for (const std::string &a : heard)
                    if (a == value) p.heard = a;
            } else if (key == "mood" && !moved) {
                const long m = strtol(value.c_str(), NULL, 10);
                p.mood = m > 0 ? 1 : m < 0 ? -1 : 0;
                moved = true;
            } else if (key == "face") {
                for (int i = 0; i < FEELS; i++)
                    if (value == FEEL[i]) p.face = i;
            } else if (key == "end") p.end = done = true, p.model = value == "model";
        }
        if (p.text.empty() && p.act.empty() && p.heard.empty() && !p.mood && p.face < 0 && !p.end) return;
        p.talk = talk;
        out.push_back(p);
    }
};

// Cuts the byte stream into atomic overhear banter replies.
struct BanterParser {
    int id = 0;
    std::string buffer;
    bool done = false;

    void begin(const BanterRequest &r) { id = r.id; buffer.clear(); done = false; }

    bool feed(const char *bytes, size_t n, std::vector<Banter> &out)
    {
        for (size_t i = 0; i < n; i++) {
            if (bytes[i] == '\r') continue;
            buffer += bytes[i];
            const size_t size = buffer.size();
            if (buffer == "\n") buffer.clear();
            else if (size >= 2 && buffer[size - 1] == '\n' && buffer[size - 2] == '\n') {
                message(out);
                buffer.clear();
            } else if (size > MOST_MESSAGE) return false;
        }
        return true;
    }

    void message(std::vector<Banter> &out)
    {
        Banter b;
        bool ours = false;
        for (size_t at = 0, next; at < buffer.size(); at = next + 1) {
            next = buffer.find('\n', at);
            const std::string line = buffer.substr(at, next - at);
            const size_t space = line.find(' ');
            const std::string key = line.substr(0, space), value = space == std::string::npos ? "" : line.substr(space + 1);
            if (key == "overhear") ours = value == std::to_string(id);
            else if (!ours || done) continue;
            else if (key == "a") b.lineA = plain(unescape(value)).substr(0, BANTER_LINE_LIMIT);
            else if (key == "b") b.lineB = plain(unescape(value)).substr(0, BANTER_LINE_LIMIT);
            else if (key == "end") b.end = done = true, b.model = value == "model";
        }
        if (b.lineA.empty() && b.lineB.empty() && !b.end) return;
        b.id = id;
        out.push_back(b);
    }
};

// What the game asks of whoever speaks for the characters. No call waits.
struct Voice {
    virtual void send(const Request &) = 0;
    virtual void forget(const std::string &save) = 0;
    virtual void take(std::vector<Piece> &out) = 0;
    virtual void drop() = 0;  // the request is given up
    virtual void expect(const Request &) {}  // most likely sent soon, with other words: a mind can read ahead
    virtual void near(const std::string &who, const std::string &save) { (void)who, (void)save; }  // the player walks up to them
    virtual void sendBanter(const BanterRequest &) {}
    virtual void takeBanter(std::vector<Banter> &out) { out.clear(); }
    virtual ~Voice() {}
};

struct Relay : Voice {
    char host[64] = "";
    int port = RELAY_PORT;
    char locked = 0;
    bool stop = false;                      // read with __atomic
    bool waiting = false, dropped = false;  // behind the lock, as are the next five
    Request request;
    std::string gone;                       // a save to forget
    std::vector<Piece> pieces;
    bool banterWaiting = false;
    BanterRequest banterRequest;
    std::vector<Banter> banters;

    void lock() { while (__atomic_test_and_set(&locked, __ATOMIC_ACQUIRE)) usleep(20); }
    void unlock() { __atomic_clear(&locked, __ATOMIC_RELEASE); }
    void quit() { __atomic_store_n(&stop, true, __ATOMIC_RELEASE); }

    // "a.b.c.d" or "a.b.c.d:port". No names: the PS4 is offline.
    bool address(const std::string &line)
    {
        int a, b, c, d, p = RELAY_PORT, at = 0, more = 0;
        const char *text = line.c_str();
        if (sscanf(text, "%3d.%3d.%3d.%3d%n", &a, &b, &c, &d, &at) != 4) return false;
        if (text[at] == ':' && sscanf(text + at, ":%5d%n", &p, &more) != 1) return false;
        at += more;
        if (text[at + strspn(text + at, " \t\r\n")]) return false;  // anything after the address
        if (a < 0 || b < 0 || c < 0 || d < 0 || a > 255 || b > 255 || c > 255 || d > 255 || p < 1 || p > 65535) return false;
        snprintf(host, sizeof host, "%d.%d.%d.%d", a, b, c, d);
        port = p;
        return true;
    }

    void send(const Request &r) override
    {
        lock();
        request = r, waiting = true, dropped = false, pieces.clear();
        banterWaiting = false, banters.clear();  // player talk always preempts banter
        unlock();
    }
    void forget(const std::string &save) override { lock(); gone = save; unlock(); }
    void drop() override { lock(); waiting = false, dropped = true, pieces.clear(); unlock(); }
    void take(std::vector<Piece> &out) override { lock(); out.clear(), out.swap(pieces); unlock(); }
    void sendBanter(const BanterRequest &r) override
    {
        lock();
        if (!waiting) banterRequest = r, banterWaiting = true, banters.clear();
        unlock();
    }
    void takeBanter(std::vector<Banter> &out) override { lock(); out.clear(), out.swap(banters); unlock(); }

    int dial()
    {
        const int s = socket(AF_INET, SOCK_STREAM, 0);
        if (s < 0) return -1;
        sockaddr_in to;
        memset(&to, 0, sizeof to);
        to.sin_family = AF_INET;
        to.sin_addr.s_addr = inet_addr(host);
        to.sin_port = htons(port);
        if (connect(s, (sockaddr *)&to, sizeof to) == 0) return s;
        close(s);
        return -1;
    }

    static bool put(int s, const std::string &m)
    {
        for (size_t done = 0; done < m.size();) {
            const ssize_t n = write(s, m.data() + done, m.size() - done);
            if (n <= 0) return false;
            done += n;
        }
        return true;
    }

    // Hands over words of the running request, unless a newer one waits or it was given up.
    void give(const std::vector<Piece> &found)
    {
        lock();
        if (!waiting && !dropped) pieces.insert(pieces.end(), found.begin(), found.end());
        unlock();
    }

    void giveBanter(const std::vector<Banter> &found)
    {
        lock();
        if (!waiting && !banterWaiting) banters.insert(banters.end(), found.begin(), found.end());
        unlock();
    }

    // Nobody answered: the game writes the line itself.
    void fail(int talk)
    {
        Piece p;
        p.talk = talk, p.end = true;
        give({p});
    }

    void failBanter(int id)
    {
        Banter b;
        b.id = id, b.end = true;
        giveBanter({b});
    }

    // The thread's whole life. One connection, kept while requests end well.
    void run()
    {
        int s = -1;
        bool busy = false, banterBusy = false;
        Parser parser;
        BanterParser banterParser;
        while (!__atomic_load_n(&stop, __ATOMIC_ACQUIRE)) {
            lock();
            const bool fresh = waiting, left = dropped;
            const bool banterFresh = !fresh && !left && !busy && !banterBusy && banterWaiting;  // else it waits its turn
            const Request r = fresh ? request : Request();
            const BanterRequest br = banterFresh ? banterRequest : BanterRequest();
            const std::string old = gone;
            waiting = false, dropped = false;
            if (banterFresh || fresh) banterWaiting = false;
            gone.clear();
            unlock();
            if ((busy || banterBusy) && (fresh || left) && s >= 0) close(s), s = -1;  // player talk preempts any in-flight work
            if (fresh || left) {
                if (banterBusy) failBanter(banterParser.id);
                busy = banterBusy = false;
            }
            if (!old.empty()) {
                if (s < 0) s = dial();
                if (s >= 0 && !put(s, "forget " + old + "\n\n")) close(s), s = -1;
            }
            if (fresh) {
                parser.begin(r);
                const std::string m = encode(r);
                if (s >= 0 && !(busy = put(s, m))) close(s), s = -1;
                if (s < 0 && (s = dial()) >= 0) busy = put(s, m);
                if (!busy) fail(r.talk);
            } else if (banterFresh) {
                banterParser.begin(br);
                const std::string m = encodeBanter(br);
                if (s >= 0 && !(banterBusy = put(s, m))) close(s), s = -1;
                if (s < 0 && (s = dial()) >= 0) banterBusy = put(s, m);
                if (!banterBusy) failBanter(br.id);
            }
            if (s < 0) { usleep(20000); continue; }
            pollfd p = {s, POLLIN, 0};
            if (poll(&p, 1, 30) <= 0) continue;
            char bytes[1024];
            const ssize_t n = read(s, bytes, sizeof bytes);
            if (busy) {
                std::vector<Piece> found;
                const bool good = n > 0 && parser.feed(bytes, n, found);
                if (!found.empty()) give(found);
                if (parser.done) busy = false;
                if (!good) {
                    close(s), s = -1;
                    fail(parser.talk);
                    busy = false;
                }
            } else if (banterBusy) {
                std::vector<Banter> found;
                const bool good = n > 0 && banterParser.feed(bytes, n, found);
                if (!found.empty()) giveBanter(found);
                if (banterParser.done) banterBusy = false;
                if (!good) {
                    close(s), s = -1;
                    failBanter(banterParser.id);
                    banterBusy = false;
                }
            } else if (n <= 0) {
                close(s), s = -1;
            }
        }
        if (s >= 0) close(s);
    }
};

}  // namespace isle
