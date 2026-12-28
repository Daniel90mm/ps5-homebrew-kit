// whisper.h. Every heavy step is one function, dots: many rows times many rows. The model's matrices are 8-bit numbers, turned
// into floats a few rows at a time just before use. Text: greedy, the likeliest token each time, without time marks.
#include "whisper.h"

#include <immintrin.h>
#include <math.h>
#include <pthread.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <algorithm>
#include <atomic>
#include <vector>

namespace {

typedef __m256 F8;

inline float sum(F8 v)
{
    __m128 s = _mm_add_ps(_mm256_castps256_ps128(v), _mm256_extractf128_ps(v, 1));
    s = _mm_add_ps(s, _mm_movehl_ps(s, s));
    return _mm_cvtss_f32(_mm_add_ss(s, _mm_movehdup_ps(s)));
}

template <int A, int B> inline void few_dots(const float *a, size_t as, const float *b, size_t bs, size_t length, float *out, size_t os)
{
    F8 s[A][B];
    for (int i = 0; i < A; i++) for (int j = 0; j < B; j++) s[i][j] = _mm256_setzero_ps();
    for (size_t k = 0; k < length; k += 8)
        for (int i = 0; i < A; i++) {
            const F8 one = _mm256_loadu_ps(a + i * as + k);
            for (int j = 0; j < B; j++) s[i][j] = _mm256_fmadd_ps(one, _mm256_loadu_ps(b + j * bs + k), s[i][j]);
        }
    for (int i = 0; i < A; i++) for (int j = 0; j < B; j++) out[i * os + j] = sum(s[i][j]);
}

// out[i][j] = a[i] . b[j]. length: a multiple of 8.
void dots(const float *a, size_t as, size_t an, const float *b, size_t bs, size_t bn, size_t length, float *out, size_t os)
{
    size_t i = 0;
    for (; i + 4 <= an; i += 4) {
        size_t j = 0;
        for (; j + 3 <= bn; j += 3) few_dots<4, 3>(a + i * as, as, b + j * bs, bs, length, out + i * os + j, os);
        for (; j < bn; j++) few_dots<4, 1>(a + i * as, as, b + j * bs, bs, length, out + i * os + j, os);
    }
    for (; i < an; i++) {
        size_t j = 0;
        for (; j + 4 <= bn; j += 4) few_dots<1, 4>(a + i * as, as, b + j * bs, bs, length, out + i * os + j, os);
        for (; j < bn; j++) few_dots<1, 1>(a + i * as, as, b + j * bs, bs, length, out + i * os + j, os);
    }
}

inline F8 to_floats(const int8_t *p) { return _mm256_cvtepi32_ps(_mm256_cvtepi8_epi32(_mm_loadl_epi64((const __m128i *)p))); }

inline F8 exp8(F8 x)
{
    x = _mm256_max_ps(_mm256_min_ps(x, _mm256_set1_ps(88)), _mm256_set1_ps(-87));
    const F8 n = _mm256_round_ps(_mm256_mul_ps(x, _mm256_set1_ps(1.44269504f)), _MM_FROUND_TO_NEAREST_INT | _MM_FROUND_NO_EXC);
    x = _mm256_fnmadd_ps(n, _mm256_set1_ps(0.693359375f), x);
    x = _mm256_fnmadd_ps(n, _mm256_set1_ps(-2.12194440e-4f), x);
    F8 y = _mm256_set1_ps(1.9875691500e-4f);
    for (const float c : {1.3981999507e-3f, 8.3334519073e-3f, 4.1665795894e-2f, 1.6666665459e-1f, 5.0000001201e-1f, 1.0f, 1.0f})
        y = _mm256_fmadd_ps(y, x, _mm256_set1_ps(c));
    return _mm256_castsi256_ps(_mm256_add_epi32(_mm256_castps_si256(y), _mm256_slli_epi32(_mm256_cvtps_epi32(n), 23)));
}

// x times the share of the bell curve below x. The error function is formula 7.1.26 of Abramowitz and Stegun.
void gelu(float *v, size_t n)
{
    const F8 sign = _mm256_set1_ps(-0.0f), one = _mm256_set1_ps(1), half = _mm256_set1_ps(0.5f);
    for (size_t i = 0; i < n; i += 8) {
        const F8 x = _mm256_loadu_ps(v + i), z = _mm256_mul_ps(_mm256_andnot_ps(sign, x), _mm256_set1_ps(0.70710678f));
        const F8 t = _mm256_div_ps(one, _mm256_fmadd_ps(z, _mm256_set1_ps(0.3275911f), one));
        F8 y = _mm256_set1_ps(1.061405429f);
        for (const float c : {-1.453152027f, 1.421413741f, -0.284496736f, 0.254829592f}) y = _mm256_fmadd_ps(y, t, _mm256_set1_ps(c));
        const F8 tail = _mm256_mul_ps(_mm256_mul_ps(y, t), exp8(_mm256_xor_ps(sign, _mm256_mul_ps(z, z))));   // 1 - erf(z)
        const F8 below = _mm256_mul_ps(half, tail);
        const F8 share = _mm256_blendv_ps(_mm256_sub_ps(one, below), below, x);
        _mm256_storeu_ps(v + i, _mm256_mul_ps(x, share));
    }
}

// n: how many count; the rest up to a multiple of 8 becomes 0.
void softmax(float *v, size_t n)
{
    const size_t whole = (n + 7) / 8 * 8;
    for (size_t i = n; i < whole; i++) v[i] = -1e30f;
    F8 most = _mm256_set1_ps(-1e30f), all = _mm256_setzero_ps();
    for (size_t i = 0; i < whole; i += 8) most = _mm256_max_ps(most, _mm256_loadu_ps(v + i));
    alignas(32) float eight[8];
    _mm256_store_ps(eight, most);
    const F8 top = _mm256_set1_ps(*std::max_element(eight, eight + 8));
    for (size_t i = 0; i < whole; i += 8) {
        const F8 x = exp8(_mm256_sub_ps(_mm256_loadu_ps(v + i), top));
        _mm256_storeu_ps(v + i, x);
        all = _mm256_add_ps(all, x);
    }
    const F8 part = _mm256_set1_ps(1 / sum(all));
    for (size_t i = 0; i < whole; i += 8) _mm256_storeu_ps(v + i, _mm256_mul_ps(part, _mm256_loadu_ps(v + i)));
    for (size_t i = n; i < whole; i++) v[i] = 0;
}

enum { BLOCK = 48 };                        // numbers of a row with one scale
struct Matrix { size_t out, in; const float *scale; const int8_t *rows; const float *bias; };
struct Norm { const float *scale, *shift; };
struct Attention { Matrix q, k, v, o; };
struct Layer { Norm before, cross, wide; Attention self, other; Matrix up, down; };

// Runs fn(0) to fn(count - 1) on all threads. Between two calls of hear the others sleep.
struct Crew {
    std::vector<pthread_t> threads;
    pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
    pthread_cond_t wake = PTHREAD_COND_INITIALIZER;
    std::atomic<bool> awake{false}, leaving{false};
    std::atomic<uint32_t> job{0}, busy{0};
    std::atomic<int> next{0};
    int count = 0;
    void (*call)(void *, int) = nullptr;
    void *what = nullptr;
    void (*start)(int) = nullptr;
    std::atomic<int> numbers{0};

    template <class F> void run(int n, F &&fn)
    {
        call = [](void *f, int i) { (*(typename std::remove_reference<F>::type *)f)(i); };
        what = (void *)&fn, count = n;
        if (threads.empty() || n < 2) { for (int i = 0; i < n; i++) fn(i); return; }
        next = 0;
        busy = threads.size();
        job++;
        work();
        while (busy) _mm_pause();
    }
    void work() { for (int i; (i = next++) < count;) call(what, i); }
    static void *enter(void *self) { ((Crew *)self)->live(); return nullptr; }
    void live()
    {
        const int number = ++numbers;
        if (start) start(number);
        uint32_t done = 0;
        while (true) {
            for (int spins = 0; job == done; spins++) {
                if (leaving) return;
                if (!awake) {
                    pthread_mutex_lock(&lock);
                    while (!awake && !leaving) pthread_cond_wait(&wake, &lock);
                    pthread_mutex_unlock(&lock);
                } else if (spins > 2000) sched_yield();
                else _mm_pause();
            }
            done = job;
            work();
            busy--;
        }
    }
    void set(bool on)
    {
        pthread_mutex_lock(&lock);
        awake = on;
        pthread_cond_broadcast(&wake);
        pthread_mutex_unlock(&lock);
    }
    bool open(int all, void (*first)(int))
    {
        start = first;
        pthread_attr_t how;
        pthread_attr_init(&how);
        bool fine = !pthread_attr_setstacksize(&how, 1 << 20);   // times has 300 KB on the stack
        for (int i = 1; i < all && fine; i++) {
            pthread_t one;
            fine = !pthread_create(&one, &how, enter, this);
            if (fine) threads.push_back(one);
        }
        pthread_attr_destroy(&how);
        return fine;
    }
    ~Crew()
    {
        leaving = true;
        set(false);
        for (pthread_t one : threads) pthread_join(one, nullptr);
    }
};

}  // namespace

struct Whisper::Model {
    enum { MOST_WIDTH = 768 };               // whisper-small; tiny has 384
    enum { PANEL = 24, WINDOW = 400, HOP = 160, MOST_WORDS = 96, START = 50258, END = 50257, WRITE = 50359, BEFORE = 50361, SILENCE = 50362, NO_TIMES = 50363, SPACE = 220 };
    struct Header { char magic[8]; uint32_t width, heads, wide, layers, vocab, places, words, bands, bins, never, letters, unused; } head = {};
    std::vector<uint8_t> file;
    size_t at = 0;
    std::vector<uint32_t> never;
    std::vector<const uint8_t *> letters;   // of each token: a length, then the bytes
    const float *bands = nullptr, *audio_place = nullptr, *text_place = nullptr;
    Matrix slide1 = {}, slide2 = {}, embed = {};
    std::vector<Layer> listen, write;
    Norm listened = {}, written = {};
    std::vector<float> wave[2], bell;       // cosine and sine of each bin, times the window
    Crew crew;

    // Kept for one call: keys by row, values by column, for each layer and head.
    std::vector<float> heard_keys, heard_values, keys, values;
    size_t heard = 0, room = 0;             // places of sound, and the same up to a multiple of 8

    size_t head_width() const { return head.width / head.heads; }

    template <class T> const T *take(size_t count)
    {
        if (at > file.size() || count > (file.size() - at) / sizeof(T)) { at = file.size() + 1; return nullptr; }
        const size_t bytes = (count * sizeof(T) + 63) / 64 * 64;
        if (bytes > file.size() - at) { at = file.size() + 1; return nullptr; }
        const T *p = (const T *)(file.data() + at);
        at += bytes;
        return p;
    }
    Matrix matrix(size_t out, size_t in, bool bias = true)
    {
        Matrix m = {out, in, nullptr, nullptr, nullptr};
        if (at <= file.size()) m.scale = take<float>(out * ((in + BLOCK - 1) / BLOCK));
        if (at <= file.size()) m.rows = take<int8_t>(out * in);
        if (bias && at <= file.size()) m.bias = take<float>(out);
        return m;
    }
    const float *floats(size_t n) { return at <= file.size() ? take<float>(n) : nullptr; }
    Norm norm() { Norm n; n.scale = floats(head.width), n.shift = floats(head.width); return n; }
    Attention attention()
    {
        const size_t w = head.width;
        Attention a;
        a.q = matrix(w, w), a.k = matrix(w, w, false), a.v = matrix(w, w), a.o = matrix(w, w);
        return a;
    }

    const char *open(const char *path)
    {
        FILE *f = fopen(path, "rb");
        if (!f) return "cannot open the hearing model";
        fseek(f, 0, SEEK_END);
        const long size = ftell(f);
        fseek(f, 0, SEEK_SET);
        file.resize(size > 0 ? size : 0);
        const bool fine = file.size() > sizeof head && fread(file.data(), 1, file.size(), f) == file.size();
        fclose(f);
        if (!fine) return "cannot read the hearing model";
        const uint8_t *raw_head = take<uint8_t>(sizeof head);
        if (!raw_head) return "the hearing model is cut short";
        memcpy(&head, raw_head, sizeof head);
        if (memcmp(head.magic, "HEARING2", 8) || head.width < 384 || head.width > MOST_WIDTH || head.width % 192 || head.heads * 64 != head.width || head.wide != 4 * head.width || !head.layers || head.layers > 12 || head.vocab != 51865
            || head.places != 1500 || head.words != 448 || head.bands != 80 || head.bins != WINDOW / 2 + 1 || head.never > 1000) return "the hearing model is of another kind";
        const uint32_t *no = take<uint32_t>(head.never);
        const uint8_t *text = at <= file.size() ? take<uint8_t>(head.letters) : nullptr;
        if (!no || !text) return "the hearing model is cut short";
        const uint8_t *const end = text + head.letters;
        never.assign(no, no + head.never);
        for (uint32_t i = 0; i < head.vocab; i++, text += 1 + *text) {
            if (text >= end || text + 1 + *text > end) return "the hearing model is damaged";
            letters.push_back(text);
        }
        for (const uint32_t one : never) if (one >= head.vocab) return "the hearing model is damaged";
        bands = floats((size_t)head.bands * head.bins);
        slide1 = matrix(head.width, 3 * head.bands), slide2 = matrix(head.width, 3 * head.width);
        audio_place = floats((size_t)head.places * head.width);
        for (uint32_t i = 0; i < head.layers; i++) {
            Layer l = {};
            l.before = norm(), l.self = attention(), l.wide = norm(), l.up = matrix(head.wide, head.width), l.down = matrix(head.width, head.wide);
            listen.push_back(l);
        }
        listened = norm();
        embed = matrix(head.vocab, head.width, false);
        text_place = floats((size_t)head.words * head.width);
        for (uint32_t i = 0; i < head.layers; i++) {
            Layer l = {};
            l.before = norm(), l.self = attention(), l.cross = norm(), l.other = attention(), l.wide = norm();
            l.up = matrix(head.wide, head.width), l.down = matrix(head.width, head.wide);
            write.push_back(l);
        }
        written = norm();
        if (at != file.size()) return "the hearing model has another size";
        for (int part = 0; part < 2; part++) {
            wave[part].resize(head.bins * WINDOW);
            for (size_t k = 0; k < head.bins; k++) for (size_t n = 0; n < WINDOW; n++) {
                const double turn = 2 * M_PI * (double)(k * n % WINDOW) / WINDOW, window = 0.5 - 0.5 * cos(2 * M_PI * n / WINDOW);
                wave[part][k * WINDOW + n] = (float)(window * (part ? sin(turn) : cos(turn)));
            }
        }
        return nullptr;
    }

    // to[t] = m * from[t] + bias. from has rows of stride floats, which may overlap.
    void times(const Matrix &m, const float *from, size_t stride, size_t n, float *to)
    {
        const size_t panel = n < 4 ? 64 : (size_t)PANEL, tasks = (m.out + panel - 1) / panel;
        crew.run((int)tasks, [&](int task) {
            const size_t first = task * panel, rows = std::min(panel, m.out - first);
            if (n < 4) {                    // too few to make up for unpacking
                for (size_t t = 0; t < n; t++) for (size_t r = first; r < first + rows; r++) to[t * m.out + r] = dot(m, r, from + t * stride) + (m.bias ? m.bias[r] : 0);
                return;
            }
            alignas(32) float open[PANEL * 4 * MOST_WIDTH];
            for (size_t r = 0; r < rows; r++) {
                const float *scale = m.scale + (first + r) * ((m.in + BLOCK - 1) / BLOCK);
                for (size_t k = 0; k < m.in; k += 8)
                    _mm256_store_ps(open + r * m.in + k, _mm256_mul_ps(_mm256_set1_ps(scale[k / BLOCK]), to_floats(m.rows + (first + r) * m.in + k)));
            }
            dots(from, stride, n, open, m.in, rows, m.in, to + first, m.out);
            if (m.bias) for (size_t t = 0; t < n; t++) for (size_t r = 0; r < rows; r++) to[t * m.out + first + r] += m.bias[first + r];
        });
    }

    static float dot(const Matrix &m, size_t row, const float *x)
    {
        const int8_t *w = m.rows + row * m.in;
        const float *scale = m.scale + row * ((m.in + BLOCK - 1) / BLOCK);
        F8 all = _mm256_setzero_ps();
        for (size_t from = 0; from < m.in; from += BLOCK) {
            F8 a = _mm256_setzero_ps(), b = a;
            size_t k = from;
            for (const size_t end = std::min(m.in, from + BLOCK); k + 16 <= end; k += 16) {
                a = _mm256_fmadd_ps(to_floats(w + k), _mm256_loadu_ps(x + k), a);
                b = _mm256_fmadd_ps(to_floats(w + k + 8), _mm256_loadu_ps(x + k + 8), b);
            }
            if (k < std::min(m.in, from + BLOCK)) a = _mm256_fmadd_ps(to_floats(w + k), _mm256_loadu_ps(x + k), a);
            all = _mm256_fmadd_ps(_mm256_set1_ps(*scale++), _mm256_add_ps(a, b), all);
        }
        return sum(all);
    }

    void normed(const Norm &norm, const float *from, size_t n, float *to)
    {
        const size_t w = head.width;
        crew.run((int)((n + 63) / 64), [&](int task) {
            for (size_t t = task * 64; t < std::min(n, (size_t)task * 64 + 64); t++) {
                const float *x = from + t * w;
                F8 all = _mm256_setzero_ps(), squares = all;
                for (size_t k = 0; k < w; k += 8) all = _mm256_add_ps(all, _mm256_loadu_ps(x + k));
                const F8 mean = _mm256_set1_ps(sum(all) / w);
                for (size_t k = 0; k < w; k += 8) { const F8 d = _mm256_sub_ps(_mm256_loadu_ps(x + k), mean); squares = _mm256_fmadd_ps(d, d, squares); }
                const F8 scale = _mm256_set1_ps(1 / sqrtf(sum(squares) / w + 1e-5f));
                for (size_t k = 0; k < w; k += 8)
                    _mm256_storeu_ps(to + t * w + k, _mm256_fmadd_ps(_mm256_mul_ps(_mm256_sub_ps(_mm256_loadu_ps(x + k), mean), scale),
                                                                      _mm256_loadu_ps(norm.scale + k), _mm256_loadu_ps(norm.shift + k)));
            }
        });
    }

    // Lays n rows of keys and values out for look(), from place on. deep: places a head has room for.
    void lay(const float *k, const float *v, size_t n, size_t place, float *keep_keys, float *keep_values, size_t deep)
    {
        const size_t w = head.width, h = head_width();
        for (size_t one = 0; one < head.heads; one++)
            for (size_t t = 0; t < n; t++) {
                memcpy(keep_keys + (one * deep + place + t) * h, k + t * w + one * h, h * sizeof(float));
                for (size_t i = 0; i < h; i++) keep_values[(one * h + i) * deep + place + t] = v[t * w + one * h + i];
            }
    }

    // For each of n rows of questions, what it finds among the first count + t * later places.
    void look(const float *q, size_t n, const float *keep_keys, const float *keep_values, size_t deep, size_t count, size_t later, float *to)
    {
        enum { ROWS = 16 };
        const size_t w = head.width, h = head_width(), most = count + (n - 1) * later, whole = (most + 7) / 8 * 8, blocks = (n + ROWS - 1) / ROWS;
        const F8 scale = _mm256_set1_ps(1 / sqrtf((float)h));
        crew.run((int)(blocks * head.heads), [&](int task) {
            const size_t one = task % head.heads, first = task / head.heads * ROWS, rows = std::min((size_t)ROWS, n - first);
            alignas(32) float share[ROWS * 1504];
            dots(q + first * w + one * h, w, rows, keep_keys + one * deep * h, h, most, h, share, whole);
            for (size_t t = 0; t < rows; t++) {
                float *s = share + t * whole;
                for (size_t i = 0; i < whole; i += 8) _mm256_store_ps(s + i, _mm256_mul_ps(scale, _mm256_load_ps(s + i)));
                const size_t sees = count + (first + t) * later;
                softmax(s, sees);
                for (size_t i = (sees + 7) / 8 * 8; i < whole; i++) s[i] = 0;
            }
            dots(share, whole, rows, keep_values + one * h * deep, deep, h, whole, to + first * w + one * h, w);
        });
    }

    void feed(const Layer &l, std::vector<float> &x, size_t n, std::vector<float> &a, std::vector<float> &b, std::vector<float> &c)
    {
        normed(l.wide, x.data(), n, a.data());
        c.resize(n * head.wide);
        times(l.up, a.data(), head.width, n, c.data());
        crew.run((int)((n + 15) / 16), [&](int task) { gelu(c.data() + task * 16 * head.wide, std::min((size_t)16, n - task * 16) * head.wide); });
        times(l.down, c.data(), head.wide, n, b.data());
        for (size_t i = 0; i < n * head.width; i++) x[i] += b[i];
    }

    // The loudness of the 80 bands, 100 times a second: frames rows of bands, with a row of silence before and after.
    void spectrum(const float *samples, size_t count, size_t frames, std::vector<float> &to)
    {
        const size_t used = std::min(frames, (count + WINDOW / 2 + HOP - 1) / HOP), bins = head.bins;
        std::vector<float> sound((used + 1) * HOP + WINDOW + 8);
        std::copy(samples, samples + count, sound.begin() + WINDOW / 2);     // after 0.0125 s that mirror the beginning
        for (size_t i = 1; i <= WINDOW / 2 && i < count; i++) sound[WINDOW / 2 - i] = samples[i];
        to.assign((frames + 2) * head.bands, 0);
        float *const rows = to.data() + head.bands;
        enum { FEW = 8 };
        crew.run((int)((used + FEW - 1) / FEW), [&](int task) {
            const size_t first = task * FEW, n = std::min((size_t)FEW, used - first);
            float part[2][FEW * (WINDOW / 2 + 1)];
            for (int p = 0; p < 2; p++) dots(sound.data() + first * HOP, HOP, n, wave[p].data(), WINDOW, bins, WINDOW, part[p], bins);
            for (size_t t = 0; t < n; t++) for (size_t b = 0; b < head.bands; b++) {
                float power = 0;
                for (size_t k = 0; k < bins; k++) if (const float share = bands[b * bins + k]) {
                    const float re = part[0][t * bins + k], im = part[1][t * bins + k];
                    power += share * (re * re + im * im);
                }
                rows[(first + t) * head.bands + b] = log10f(std::max(power, 1e-10f));
            }
        });
        std::fill(rows + used * head.bands, rows + frames * head.bands, -10.0f);
        const float least = *std::max_element(rows, rows + frames * head.bands) - 8;
        for (size_t i = 0; i < frames * head.bands; i++) rows[i] = (std::max(rows[i], least) + 4) / 4;
    }

    void take_in(const float *samples, size_t count, size_t places)
    {
        const size_t w = head.width, frames = 2 * places;
        std::vector<float> loud, first((frames + 2) * w), x(places * w), a(places * w), b(places * w), c;
        spectrum(samples, count, frames, loud);
        times(slide1, loud.data(), head.bands, frames, first.data() + w);
        std::vector<float>().swap(loud);
        crew.run((int)frames, [&](int t) { gelu(first.data() + (t + 1) * w, w); });
        times(slide2, first.data(), 2 * w, places, x.data());
        std::vector<float>().swap(first);
        crew.run((int)places, [&](int t) { gelu(x.data() + t * w, w); });
        for (size_t i = 0; i < places * w; i++) x[i] += audio_place[i];
        heard = places, room = (places + 7) / 8 * 8;
        c.resize(places * std::max<size_t>(head.wide, 3 * w));      // shares room for q, k, v during attention
        std::vector<float> some_keys(room * w), some_values(room * w);
        for (const Layer &l : listen) {
            float *const q = c.data(), *const k = q + places * w, *const v = k + places * w;
            normed(l.before, x.data(), places, a.data());
            times(l.self.q, a.data(), w, places, q);
            times(l.self.k, a.data(), w, places, k);
            times(l.self.v, a.data(), w, places, v);
            lay(k, v, places, 0, some_keys.data(), some_values.data(), room);
            look(q, places, some_keys.data(), some_values.data(), room, places, 0, a.data());
            times(l.self.o, a.data(), w, places, b.data());
            for (size_t i = 0; i < places * w; i++) x[i] += b[i];
            feed(l, x, places, a, b, c);
        }
        std::vector<float>().swap(some_keys);
        std::vector<float>().swap(some_values);
        std::vector<float>().swap(b);
        normed(listened, x.data(), places, a.data());
        std::vector<float>().swap(x);
        c.resize(2 * places * w);
        heard_keys.assign(write.size() * room * w, 0), heard_values.assign(write.size() * room * w, 0);
        for (size_t i = 0; i < write.size(); i++) {
            float *const k = c.data(), *const v = k + places * w;
            times(write[i].other.k, a.data(), w, places, k);
            times(write[i].other.v, a.data(), w, places, v);
            lay(k, v, places, 0, &heard_keys[i * room * w], &heard_values[i * room * w], room);
        }
    }

    // Reads the tokens at a place of the text. Leaves the last layer's rows in x.
    void read(const std::vector<int> &ids, size_t place, std::vector<float> &x)
    {
        const size_t w = head.width, n = ids.size(), deep = head.words;
        std::vector<float> a(n * w), b(n * w), c, q(n * w), k(n * w), v(n * w);
        x.resize(n * w);
        for (size_t t = 0; t < n; t++) for (size_t i = 0; i < w; i++)
            x[t * w + i] = embed.scale[ids[t] * ((w + BLOCK - 1) / BLOCK) + i / BLOCK] * embed.rows[ids[t] * w + i] + text_place[(place + t) * w + i];
        for (size_t i = 0; i < write.size(); i++) {
            const Layer &l = write[i];
            normed(l.before, x.data(), n, a.data());
            times(l.self.q, a.data(), w, n, q.data());
            times(l.self.k, a.data(), w, n, k.data());
            times(l.self.v, a.data(), w, n, v.data());
            lay(k.data(), v.data(), n, place, &keys[i * deep * w], &values[i * deep * w], deep);
            look(q.data(), n, &keys[i * deep * w], &values[i * deep * w], deep, place + 1, 1, a.data());
            times(l.self.o, a.data(), w, n, b.data());
            for (size_t j = 0; j < n * w; j++) x[j] += b[j];
            normed(l.cross, x.data(), n, a.data());
            times(l.other.q, a.data(), w, n, q.data());
            look(q.data(), n, &heard_keys[i * room * w], &heard_values[i * room * w], room, heard, 0, a.data());
            times(l.other.o, a.data(), w, n, b.data());
            for (size_t j = 0; j < n * w; j++) x[j] += b[j];
            feed(l, x, n, a, b, c);
        }
        normed(written, x.data(), n, a.data());
        x.swap(a);
    }

    // How likely each token is after a row of x.
    void guess(const float *row, std::vector<float> &to)
    {
        to.resize((head.vocab + 7) / 8 * 8);
        times(embed, row, head.width, 1, to.data());
    }

    // The likeliest cut of the context's letters into tokens is not needed: the longest token that fits, from the left.
    void cut(const std::string &text, std::vector<int> &to) const
    {
        for (size_t i = 0; i < text.size();) {
            int best = -1;
            size_t length = 0;
            for (int id = 0; id < END; id++)
                if (letters[id][0] > length && !text.compare(i, letters[id][0], (const char *)letters[id] + 1, letters[id][0])) best = id, length = letters[id][0];
            if (best < 0) { i++; continue; }
            to.push_back(best);
            i += length;
        }
    }

    // With little silence after the words the model often says them again, and noise can send it round for good. Cuts the words
    // from where that begins. AGAIN: 4 tokens that stood at the beginning of the text or of a sentence before; what came first
    // still counts; so does a whole answer of up to 3 tokens ("Yes." and again "Yes."). LOST: anything else of 1 to 16 tokens
    // the third time in a row; then the words are not to be trusted.
    enum Circle { ONWARD, AGAIN, LOST };
    Circle circle(std::vector<int> &t) const
    {
        const auto ends = [&](int id) { const uint8_t *s = letters[id]; return *s && strchr(".!?", s[*s]); };
        if (t.size() >= 8 && ends(t[t.size() - 5]))
            for (size_t i = 0; i + 8 <= t.size(); i++)
                if ((!i || ends(t[i - 1])) && std::equal(t.end() - 4, t.end(), t.begin() + i)) { t.resize(t.size() - 4); return AGAIN; }
        for (size_t n = 1; n <= 16 && 3 * n <= t.size(); n++)
            if (std::equal(t.end() - n, t.end(), t.end() - 2 * n) && std::equal(t.end() - n, t.end(), t.end() - 3 * n)) {
                const bool answer = n <= 3 && t.size() == 3 * n && ends(t.back());
                t.resize(t.size() - 2 * n);
                return answer ? AGAIN : LOST;
            }
        return ONWARD;
    }
};

Whisper::~Whisper() { delete model; }

bool Whisper::open(const char *path, int threads, void (*start)(int))
{
    delete model;
    model = new Model;
    const char *why = threads < 1 || threads > 16 ? "1 to 16 threads" : model->open(path);
    if (!why && !model->crew.open(threads, start)) why = "cannot start a thread";
    error = why ? why : "";
    if (why) delete model, model = nullptr;
    return !why;
}

bool Whisper::hear(const float *samples, size_t count, Language language, std::string &text, const char *context, float least)
{
    text.clear();
    speech = sure = 0, tokens = 0;
    if (!model) return false;
    Model &m = *model;
    count = std::min(count, (size_t)RATE * MOST_SECONDS);
    if (!count) return true;
    const size_t places = std::min((size_t)m.head.places, std::max((size_t)(least * 50), count / 320 + 1));
    m.crew.set(true);
    m.take_in(samples, count, places);

    const size_t deep = m.head.words;
    m.keys.assign(m.write.size() * deep * m.head.width, 0), m.values.assign(m.write.size() * deep * m.head.width, 0);
    std::vector<int> ids, said;
    if (context && *context) {
        ids.push_back(Model::BEFORE);
        m.cut(std::string(" ") + context, ids);
        if (ids.size() > deep / 2) ids.resize(deep / 2);
    }
    const size_t start = ids.size();
    ids.insert(ids.end(), {Model::START, (int)language, Model::WRITE, Model::NO_TIMES});
    std::vector<float> x, odds;
    m.read(ids, 0, x);
    m.guess(&x[start * m.head.width], odds);
    softmax(odds.data(), m.head.vocab);
    speech = 1 - odds[Model::SILENCE];
    size_t place = ids.size();
    double all = 0;                         // of the logarithms
    Model::Circle round = Model::ONWARD;
    m.guess(&x[(ids.size() - 1) * m.head.width], odds);
    while (true) {
        for (const uint32_t one : m.never) odds[one] = -1e30f;
        if (said.empty()) odds[Model::SPACE] = odds[Model::END] = -1e30f;
        for (uint32_t i = Model::NO_TIMES; i < m.head.vocab; i++) odds[i] = -1e30f;
        softmax(odds.data(), m.head.vocab);
        const int best = (int)(std::max_element(odds.begin(), odds.begin() + m.head.vocab) - odds.begin());
        all += log(std::max(odds[best], 1e-9f));
        tokens++;
        if (best == Model::END) break;
        said.push_back(best);
        round = m.circle(said);
        if (said.size() == Model::MOST_WORDS || place + 1 >= deep) round = Model::LOST;      // it did not come to an end
        if (round) break;
        m.read({best}, place++, x);
        m.guess(x.data(), odds);
    }
    m.crew.set(false);
    sure = round == Model::LOST ? 0 : (float)exp(all / tokens);
    for (const int one : said) text.append((const char *)m.letters[one] + 1, m.letters[one][0]);
    text.erase(0, text.find_first_not_of(' '));
    return true;
}
