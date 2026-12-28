// Island in a window on the laptop: the game as a library for scripts/play_island.py.
// Named .cc so that the PS4 build, which takes every .cpp here, leaves it out.
#include <signal.h>
#include <chrono>
#include <thread>
#include "platform.h"
#include "replay.h"

using namespace isle;

static Game *game;
static Game *replayGame = nullptr;
static View view;
static Sound sound;
static Relay relay;
static std::thread talker;
static uint32_t low[LOW_W * LOW_H];
static bool inspectOn = false;
static float lastFrameMs = 0.0f;
static float pendingLookX = 0.0f;
static InstantReplayBuffer deathCam;
static bool replayPlaying = false;
static size_t replayCursor = 0;
static uint32_t runSeed = 0;

extern "C" {

void island_open(const char *dir, const char *address)
{
    signal(SIGPIPE, SIG_IGN);
    game = new Game(dir);
    game->intro = true;
    runSeed = game->dice;
    deathCam.clear();
    replayPlaying = false;
    replayCursor = 0;
    if (relay.address(address)) game->voice = &relay, talker = std::thread([] { relay.run(); });
}

// A real keyboard: no letters on the screen, and the buttons have the names of its keys.
void island_keyboard(bool real) { game->keyboard = real; }

void island_3d(bool on) { game->setView3d(on); }

bool island_is_3d() { return game->view3d; }

// Gentle horizontal camera turn in radians (used by mouse-drag look in 3D mode).
void island_turn(float delta)
{
    if (!game || !game->view3d) return;
    game->yaw += delta;
    while (game->yaw > 3.14159265f) game->yaw -= 6.28318530f;
    while (game->yaw < -3.14159265f) game->yaw += 6.28318530f;
    if (game->low.on) game->low.face = Game::yawFace(game->yaw);
    else game->face = Game::yawFace(game->yaw);
}

// Right-stick horizontal look input (-1..1) applied on the next island_step call.
void island_look(float lookX)
{
    pendingLookX = std::max(-1.0f, std::min(1.0f, lookX));
}

void island_inspect(bool on) { inspectOn = on; }

int island_screen() { return game->screen; }

void island_type(char c)
{
    if (game->screen == KEYS && c >= 32 && c < 127 && game->c.typed.size() < MOST_TYPED && (c != ' ' || !game->c.typed.empty()))
        game->c.typed += c;
}

// Words heard by the microphone. False: nobody is listening just now.
bool island_tell(const char *words)
{
    const std::string said = plain(words).substr(0, 200);
    if ((game->screen != TALK && game->screen != KEYS) || game->c.waiting || said.find_first_not_of(' ') == std::string::npos) return false;
    game->tell(said);
    return true;
}

// Local ambient microphone level, 0.0 (quiet) to 1.0 (loud).
void island_noise(float level)
{
    if (!game) return;
    game->micNoise = std::max(0.0f, std::min(1.0f, level));
}

// Subtle vocal pitch (0..1, 0.5 neutral) and glide slope (-1..1, 0 flat) from local speech analysis.
void island_voice_tone(float pitch, float slope)
{
    if (!game) return;
    game->voicePitch = std::max(0.0f, std::min(1.0f, pitch));
    game->voiceSlope = std::max(-1.0f, std::min(1.0f, slope));
}

// buttons: up, down, left, right, cross, circle, square, triangle, options from the lowest bit. Gives 480 x 270 BGRA.
const uint32_t *island_step(int buttons, float x, float y, float dt)
{
    if (replayPlaying && game && deathCam.count() > 0) {
        const size_t total = deathCam.count();
        const size_t idx = replayCursor % total;
        replayCursor = (idx + 1) % total;
        if (!replayGame) replayGame = new Game(*game);
        replayGame->voice = nullptr;
        if (const DeathCamFrame *f = deathCam.at(idx)) deathCam.applyFrame(*replayGame, *f);
        view.draw(*replayGame, low);
        // Subtle 2px amber timeline bar along the bottom edge and a corner playback dot.
        const int fillW = (int)((idx + 1) * (size_t)LOW_W / total);
        for (int px = 0; px < LOW_W; px++) {
            const uint32_t col = px < fillW ? 0xFFEAB056u : 0xFF192430u;
            low[(LOW_H - 2) * LOW_W + px] = col;
            low[(LOW_H - 1) * LOW_W + px] = col;
        }
        const bool blink = ((idx / 15) & 1) == 0;
        if (blink) {
            for (int dy = 6; dy < 11; dy++)
                for (int dx = 6; dx < 11; dx++)
                    low[dy * LOW_W + dx] = 0xFFE07B72u;
        }
        for (uint32_t &p : low) p |= 0xFF000000u;
        return low;
    }
    const auto t0 = std::chrono::steady_clock::now();
    // Bit 9 runs, bit 10 talks with Kiko, bit 11 toggles 3D, bit 12 strafes left, bit 13 strafes right, bits 14..16 whistle note.
    const auto on = [&](int bit) { return (buttons >> bit & 1) != 0; };
    const uint8_t note = (uint8_t)((buttons >> 14) & 7);
    const Pad pad = {on(0), on(1), on(2), on(3), on(4), on(5), on(6), on(7), on(8), x, y, on(9), on(10), on(11), on(12), on(13), note, pendingLookX};
    game->step(pad, dt);
    deathCam.capture(*game, pad, dt);
    if (inspectOn) {
        InspectData d;
        d.on = true;
        inspectFrom(d, *game, sound, lastFrameMs);
        view.draw(*game, low, &d);
    } else {
        view.draw(*game, low);
    }
    sound.listen(*game);
    for (uint32_t &p : low) p |= 0xFF000000u;
    lastFrameMs = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - t0).count();
    return low;
}

// Save the 600-frame instant replay ring buffer to path (or <save_dir>/last_run.rec if empty/null).
bool island_replay_save(const char *path)
{
    if (!game || deathCam.count() == 0) return false;
    ReplayTape tape;
    uint32_t flags = 0;
    if (game->view3d)    flags |= RF_START_3D;
    if (game->useNeural) flags |= RF_NEURAL;
    if (game->keyboard)  flags |= RF_KEYBOARD;
    if (!deathCam.toTape(tape, runSeed, game->s.mode, game->s.dailyDate, 1.0f / 60.0f, flags)) return false;
    const std::string dst = (path && path[0]) ? std::string(path) : (game->dir + "/last_run.rec");
    return tape.saveFile(dst);
}

// Toggle 10-second live Instant Replay / Death Cam playback (returns true when playing).
bool island_replay_toggle()
{
    if (!game || deathCam.count() == 0) {
        replayPlaying = false;
        return false;
    }
    replayPlaying = !replayPlaying;
    if (replayPlaying) {
        replayCursor = 0;
        if (!replayGame) replayGame = new Game(*game);
        else *replayGame = *game;
        replayGame->voice = nullptr;
    }
    return replayPlaying;
}

bool island_replay_playing() { return replayPlaying; }

int island_replay_frames() { return (int)deathCam.count(); }

// The next moments to play, 48,000 a second, each a sample for the left and one for the right.
void island_sound(int16_t *out, int count) { sound.fill(out, count); }

void island_close()
{
    replayPlaying = false;
    delete replayGame;
    replayGame = nullptr;
    if (game->screen != TITLE) game->save();
    if (talker.joinable()) relay.quit(), talker.join();
}

}
