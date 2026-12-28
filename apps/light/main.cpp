// Island in real light, first step: the graphics chip draws a look at 1920 x 1080 straight into the TV's buffers, 60 pictures
// a second, and the program ends by itself after RUN_SECONDS. With WITH_MIND the 9B model answers questions meanwhile.
// build.sh builds it and says which look. Writes to the PS5's log and to /data/light/log.txt.
#include <math.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include "../island-ps5/video.h"
#include "../mind/heat.h"
#include "chip.h"
#include "kernel.h"
#include "kernels.h"            // made by build.sh
#ifdef WITH_MIND
#include "../mind/machine_ps5.h"
#include "../mind/mind_model.h"
#endif

#ifndef RUN_SECONDS
#define RUN_SECONDS 30
#endif
#ifndef FOLDER
#define FOLDER "/data/light"
#endif
enum { NO_TV = 3, TV_REFUSED = 4, CHIP_FAILED = 5, WRONG_NUMBERS = 6, TOO_HOT = 7, NO_ROOM = 8, ALL_FINE = 10 };
enum { WIDTH = 1920, HEIGHT = 1080 };

static double seconds()
{
    timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec + t.tv_nsec * 1e-9;
}

static Frame frame_at(double time, uint number)
{
    Frame f = {};
    f.width = WIDTH; f.height = HEIGHT; f.number = number; f.seed = 1;
    f.time = time; f.day = 0.74f; f.beam = -1; f.wind = 5; f.exposure = 1.3f;
    const float sun = (f.day - 0.25f) * 2 * PI;
    f.sun = normal3(f3(cosf(sun), sinf(sun), -0.35f));
    f.moon = normal3(f3(-cosf(sun), -sinf(sun), -0.25f));
    const float turn = 0.35f * sinf(time * 0.15f);
    f.eye = f3(4 * sinf(time * 0.1f), 3.2f + 0.4f * sinf(time * 0.7f), -time * 1.5f);
    const float3 ahead = normal3(f3(f.sun.x + turn, 0.02f + 0.04f * sinf(time * 0.23f), f.sun.z));
    f.right = normal3(cross3(ahead, f3(0, 1, 0)));
    f.up = cross3(f.right, ahead);
    f.forward = ahead * 1.6f;
    return f;
}

static const char *const names[] = {"scene", "show"};
enum { STEPS = 2 };
static float4 *light;                   // the picture in linear light

static bool draw(const Frame &f, uint32_t *tv, double *ms)
{
    const Pass pass = {{(unsigned long)light, (unsigned long)tv}, f};
    const Step steps[STEPS] = {{&scene_kernel, &pass, sizeof pass, WIDTH / 8, HEIGHT / 8}, {&show_kernel, &pass, sizeof pass, WIDTH / 8, HEIGHT / 8}};
    return chip_run(steps, STEPS, ms);
}

// Before the TV is touched: a small kernel whose numbers are known, then one whole picture in ordinary graphics memory.
static int first_jobs()
{
    enum { SIDE = 64 };
    uint32_t *const words = (uint32_t *)chip_memory(Video::BUFFER_BYTES);
    light = (float4 *)chip_memory(sizeof(float4) * WIDTH * HEIGHT);
    if (!words || !light) return NO_ROOM;
    if (!chip_load(&probe_kernel) || !chip_load(&scene_kernel) || !chip_load(&show_kernel)) return NO_ROOM;
    const Frame f = frame_at(0, 0);
    const Pass pass = {{(unsigned long)words}, f};
    const Step probe = {&probe_kernel, &pass, sizeof pass, SIDE / 8, SIDE / 8};
    double ms[STEPS];
    if (!chip_run(&probe, 1, ms)) return CHIP_FAILED;
    chip_flush(words, SIDE * SIDE * 4);
    for (uint y = 0; y < SIDE; y++) for (uint x = 0; x < SIDE; x++) {
        const uint wanted = (x | y << 8 | f.seed << 16) ^ g_bits(f.forward.z);
        if (words[y * SIDE + x] != wanted) { say("probe: %u, %u is 0x%08x, not 0x%08x", x, y, words[y * SIDE + x], wanted); return WRONG_NUMBERS; }
    }
    say("probe right, %.3f ms", ms[0]);
    if (!draw(f, words, ms)) return CHIP_FAILED;
    double sum = 0;
    int count = 0, wrong = 0;
    chip_flush(light, sizeof(float4) * WIDTH * HEIGHT);
    for (int i = 0; i < WIDTH * HEIGHT; i += 997, count++) {
        const float bright = luma(light[i].xyz);
        if (isfinite(bright)) sum += bright; else wrong++;
    }
    // build.sh prints the same line from the laptop: the brightness must agree to about 1 percent.
    say("first picture: brightness %.5f, %d of %d not a number, scene %.3f ms, show %.3f ms", sum / count, wrong, count, ms[0], ms[1]);
    return wrong ? WRONG_NUMBERS : 0;
}

#ifdef WITH_MIND
static mind::Model *mind_;              // never destroyed by itself: the end is leave()
static const char *const questions[] = {"Good evening! Who are you?", "Why is the lighthouse dark tonight?", "What do you hear out on the water?"};

// Asks one question after another, for ever; the words go to the log.
static void talk(mind::Model &m, std::string &answer, int &asked)
{
    char text[256];
    const mind::News news = m.poll(text, sizeof text);
    answer += text;
    if (news.finished) say("%.1f tokens a second: %.180s", m.speed(), answer.c_str());
    static bool failed;                     // an answer can fail and the next one be tried: say why, once
    const char *const why = m.error();
    if (((news.finished && why && *why) || news.status == mind::FAILED) && !failed) say("the mind failed: %s", why ? why : "no reason"), failed = true;
    if (news.status != mind::READY) return;
    answer.clear();
    const mind::Turn turns[] = {{mind::SYSTEM, "You are Runa, an old fisher on a small island. You answer in three or four sentences."},
                                {mind::USER, questions[asked++ % 3]}};
    if (!m.ask(turns, 2, 120)) say("not asked: %s", m.error());
}
#endif

static int show(Video &video, double until)
{
    double sum[STEPS] = {}, worst[STEPS] = {}, wait = 0, longest = 0;
    int pictures = 0;
    uint number = 0;
    Heat heat = {};
    const double start = seconds();
    double second = start, before = start;
    for (double t; (t = seconds()) < until;) {
#ifdef WITH_MIND
        static std::string answer;
        static int asked;
        talk(*mind_, answer, asked);
#endif
        double ms[STEPS];
        const double sent = seconds();
        if (!draw(frame_at(t - start, number++), video.tiles[video.next], ms)) return CHIP_FAILED;
        double chip = 0;
        for (int i = 0; i < STEPS; i++) sum[i] += ms[i], chip += ms[i], worst[i] = fmax(worst[i], ms[i]);
        wait = fmax(wait, (seconds() - sent) * 1e3 - chip);         // the way to the chip and back, and the mind's slices
        if (!video.flip()) return TV_REFUSED;
        pictures++;
        t = seconds();
        longest = fmax(longest, (t - before) * 1e3);
        before = t;
        if (t - second < 1) continue;
        char line[200];
        int n = snprintf(line, sizeof line, "%.1f pictures a second, longest %.1f ms;", pictures / (t - second), longest);
        for (int i = 0; i < STEPS; i++) n += snprintf(line + n, sizeof line - n, " %s %.2f (%.2f)", names[i], sum[i] / pictures, worst[i]), sum[i] = worst[i] = 0;
        const Slices s = chip_slices();
        if (s.count) n += snprintf(line + n, sizeof line - n, "; mind %u slices, %.0f ms, longest %.2f", s.count, s.ms, s.worst);
        const int celsius = chip_celsius();
        say("%s; wait %.2f ms; %d C", line, wait, celsius);
        heat.worked += t - second;
        if (heat_rest(&heat, celsius)) { say("too hot, or no temperature for too long"); return TOO_HOT; }
        second = t, wait = longest = 0, pictures = 0;
    }
    return ALL_FINE;
}

// A buffer that the TV shows cannot be given back (0x80290009, "busy"), so show none first. -1 is the PS4's number for none.
static void close_video(Video &video)
{
    if (video.handle >= 0 && video.registered) {
        const int32_t error = video.submit(video.handle, -1, 1, 0);
        if (error < 0) say("no empty picture: 0x%08x", (unsigned)error);
        for (int i = 0; i < 200 && video.pending(video.handle) > 0; i++) sceKernelUsleep(500);
        sceKernelUsleep(40000);
    }
    video.close();
}

static void say_signal(int number) { say("signal %d: leaving", number); }

int main(int count, char **words)
{
    const bool slot = in_app_slot(count, words);
    signal(SIGPIPE, SIG_IGN);
    mkdir(FOLDER, 0777);
    if (!log_open(FOLDER "/log.txt")) say("no log file");
    if (!slot) { say("only in the app slot"); leave(1); }
    leave_on_signals(ENDED, say_signal);
    chip_open(RUN_SECONDS + 40);
    int code = first_jobs();
#ifdef WITH_MIND
    size_t need[2];
    Machine machine;
    if (!code && !engine::Engine::needs("/data/beak", need)) { say("no mind.bundle in /data/beak"); code = NO_ROOM; }
    if (code) leave(code);
    machine_open(&machine, need[CACHED], need[GPU], RUN_SECONDS + 40, slot);
    chip_share(&machine);
    mind_ = new mind::Model(machine);
    if (!mind_->open("/data/beak")) say("the mind did not open: %s", mind_->error());
#endif
    static Video video;
    if (!code) code = video.open() ? show(video, seconds() + RUN_SECONDS) : NO_TV;
    say(code == ALL_FINE ? "ALL GOOD" : "FAILED, code %d", code);
    close_video(video);
#ifdef WITH_MIND
    delete mind_;                       // waits for the list that runs now
#endif
    leave(code);
}
