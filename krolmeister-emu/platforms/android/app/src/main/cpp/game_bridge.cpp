// Part of the Krolmeister Project (2019-2026).

// JNI entry points for running a game: the engine, its picture and its sound.
#include <jni.h>

#include <aaudio/AAudio.h>

#include <atomic>
#include <android/log.h>
#include <android/native_window.h>
#include <android/asset_manager.h>
#include <android/asset_manager_jni.h>
#include <android/native_window_jni.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#if !KROL_EMULATION
#include <unistd.h>
#endif

#include "client/opening.h"
#include "input/keyboard.h"
#include "input/touch.h"
#include "game/fonts.h"
#include "game/native_text.h"
#if KROL_EMULATION
#include "chunk/engine.h"
#include "lua/luagame.h"
#ifdef KROL_TEST_TOOLS
#include "testaids/explorer.h"  // (the automatic player: only in a build made for tests, see CMakeLists.txt)
#endif
#endif
#if KROL_NEO
#include "neo/files.h"
#include "neo/neogame.h"
#endif

using namespace krol;
using namespace krol::game;

namespace {

constexpr int32_t kAudioRate = 44100;

// A watched run of the automatic player (a test aid): it plays on a thread of its own, and leaves
// its latest picture and a line about how far it has got for the screen to show.
struct Watch {
    std::thread thread;
    std::atomic<bool> stop{false}, done{false};
    std::mutex lock;  // guards picture and status
    Surface picture;
    std::string status;
};

struct GameHandle {
    // Guards engine. Once the game's own thread runs (GameActivity.gameLoop), only that thread calls in here, the
    // screen's thread handing it everything in order; so no wait on a frame falls on the screen's thread. The mixer
    // has its own lock for the audio thread; shownLock below is the one the screen's thread takes.
    std::mutex lock;
    // (Each engine the flavor has, DD-049: one of them set for the game played.)
#if KROL_EMULATION
    std::unique_ptr<Engine> engine;
    // A game whose logic is in Lua scripts has this engine instead (see core/src/lua). Both views, the pointer,
    // typing and sound are joined up for it; what else is asked of it (saving on leaving, the game's own settings)
    // answers "nothing" so far.
    std::unique_ptr<lua::LuaGame> lua;
#endif
#if KROL_NEO
    // A NEO game (DD-049) has this engine instead: the classic view only, with the pointer, typing and sound joined up;
    // it keeps its progress in its own saves, and the questions of the set-up page and the modern view answer "nothing".
    std::unique_ptr<neo::NeoGame> neo;
#endif
#if KROL_EMULATION && KROL_NEO
    Mixer& mixer() { return neo ? neo->mixer() : lua ? lua->mixer() : engine->mixer(); }
    const Surface& screen() { return neo ? neo->screen() : lua ? lua->screen() : engine->screen(); }
    bool other() const { return lua || neo; }  // a game not of the chunk engine
#elif KROL_EMULATION
    Mixer& mixer() { return lua ? lua->mixer() : engine->mixer(); }
    const Surface& screen() { return lua ? lua->screen() : engine->screen(); }
    bool other() const { return bool(lua); }
#else
    Mixer& mixer() { return neo->mixer(); }
    const Surface& screen() { return neo->screen(); }
    bool other() const { return true; }
#endif
    AAudioStream* audio = nullptr;
    std::atomic<bool> audioLost{false};  // the system has taken the sound output away; it is opened afresh
    input::TouchPointer touch;  // fingers turned into the pointer (DD-014)
    input::Keyboard keyboard;   // keys and typing, the same for every platform
    // What the keyboard has, handed to the game; true if a typed character was refused (the lock is held).
    bool keysToGame() {
        const std::vector<input::KeyAction> actions = keyboard.take();
#if KROL_NEO
        if (neo) {
            neo->keyboard(actions);
            return false;
        }
#endif
#if KROL_EMULATION
        if (lua) {
            lua->keyboard(actions);
            return false;
        }
        return engine && input::deliver(*engine, actions);
#else
        return false;
#endif
    }
    JNIEnv* env = nullptr;      // the calling thread's, while a frame runs (a game's web link is opened from there)
    bool fromTouch = false;     // the pointer last came from fingers, not a real mouse
    bool mouseUsed = false;     // a real mouse has moved or clicked since the last frame
    bool paused = false;
    // The programs' boxes over the game with DebugOutput on (game/program_box.h), both families: kept for the app to
    // show (NativeEngine.gameBox), no frame of the game ticked until each is closed with OK (gameBoxClosed).
    std::shared_ptr<QueuedBoxes> boxes = std::make_shared<QueuedBoxes>();
    bool placed = false;        // the pointer has been given its starting place
    std::unique_ptr<Watch> watch;  // set while the automatic player has the game: nothing else may touch it
    // What the last frame left for gameDraw: the part of the screen to put on the surface, and whether the margins'
    // plain color goes there instead (the modern view's moment before its menu).
    Rect drawPart;
    bool drawHidden = false;
    TextLook textLook = TextLook::original;  // (the player's text setting, DD-033: native resolution is drawn in gameDraw)
    // The modern view's copy of the scene picture as last drawn, for gameSceneArea on the screen's thread, and whether
    // there is one (shownLock guards both).
    std::mutex shownLock;
    Surface shown;
    bool shownKept = false;
};

// Keeps the scene's part (view) of the screen just drawn for gameSceneArea, or that there is none (kept false).
void keepShown(GameHandle& game, const Surface& screen, const Rect& view, bool kept) {
    const Rect part = view.clipped(screen.bounds());
    std::lock_guard<std::mutex> lock(game.shownLock);
    game.shownKept = kept && !part.empty();
    if (!game.shownKept) return;
    game.shown.width = part.width();
    game.shown.height = part.height();
    game.shown.pixels.resize(size_t(part.width()) * size_t(part.height()));
    for (int32_t y = 0; y < part.height(); ++y) {
        std::memcpy(&game.shown.pixels[size_t(y) * size_t(part.width())], &screen.pixels[size_t(part.top + y) * screen.width + size_t(part.left)],
                    size_t(part.width()) * 4);
    }
}

// The makers' hidden switches for the next game started (NativeEngine.hiddenSettings; see Prefs.hidden).
bool hiddenDebugOutput = false, hiddenTestingMode = false, hiddenSidecar = false;
// The games' own INI switch for their clock (NativeEngine.clockSetting): the twenty-four-hour clock of games 17 and 18.
bool clockFormat24 = false;
// The games' own INI switch for their brightness (NativeEngine.gammaSetting): games 10 to 13's EnableGamma, 1 on, 0
// off, -1 as each game's INI has it.
int enableGamma = -1;
int awardPictures = 0;  // (the next game's own award pictures setting, awardPicturesSetting)
TextLook textLook = TextLook::original;  // (the next game's text, textLookSetting; DD-033)
std::string openAnyway;  // (the key of the next game's unrecognized content the player chose to open, openAnywaySetting)
// (Games 1, 2 and V01: the next game's own set-up page drift and audio quality, librarySettings; DD-032.)
bool setupDrift = false, libraryOriginal = true;
// NativeEngine.openLink, found once as a game starts (on the screen's own thread, whose class loader knows the app).
jclass engineClass = nullptr;
jmethodID openLinkMethod = nullptr;

void throwJava(JNIEnv* env, const char* message) {
    jclass cls = env->FindClass("java/lang/RuntimeException");
    if (cls) env->ThrowNew(cls, message);
}

aaudio_data_callback_result_t audioCallback(AAudioStream*, void* user, void* data, int32_t frames) {
    auto* game = static_cast<GameHandle*>(user);
    game->mixer().mix(static_cast<int16_t*>(data), size_t(frames), kAudioRate);
    return AAUDIO_CALLBACK_RESULT_CONTINUE;
}

// The system closes a sound output that has been idle in the background, and disconnects one whose
// device goes away (headphones pulled out). Either way the output is opened afresh.
void audioError(AAudioStream*, void* user, aaudio_result_t) { static_cast<GameHandle*>(user)->audioLost = true; }

void startAudio(GameHandle& game) {
    game.audioLost = false;
    AAudioStreamBuilder* builder = nullptr;
    if (AAudio_createStreamBuilder(&builder) != AAUDIO_OK) {
        game.mixer().setGameClock(true);
        return;
    }
    AAudioStreamBuilder_setFormat(builder, AAUDIO_FORMAT_PCM_I16);
    AAudioStreamBuilder_setChannelCount(builder, 2);
    AAudioStreamBuilder_setSampleRate(builder, kAudioRate);
    AAudioStreamBuilder_setDataCallback(builder, audioCallback, &game);
    AAudioStreamBuilder_setErrorCallback(builder, audioError, &game);
    if (AAudioStreamBuilder_openStream(builder, &game.audio) == AAUDIO_OK) {
        AAudioStream_requestStart(game.audio);
    } else {
        game.audio = nullptr;
        __android_log_print(ANDROID_LOG_WARN, "krolmeister", "audio output could not be opened");
    }
    AAudioStreamBuilder_delete(builder);
    // (No output: the game's sounds play on unheard at their real length all the same; see Mixer::setGameClock.)
    game.mixer().setGameClock(game.audio == nullptr);
}

#if KROL_EMULATION
// The automatic player's run, start to finish, on its own thread.
void watchRun(GameHandle* game, uint32_t seed, uint32_t seconds, uint32_t tries, std::string folder) {
    Watch& watch = *game->watch;
    Engine& engine = *game->engine;
#ifndef KROL_TEST_TOOLS
    // (A build for players carries no automatic player: the run is answered at once.)
    (void)engine, (void)seed, (void)seconds, (void)tries;
    std::ofstream(folder + "/explore-report.txt") << "  result: this build has no automatic player (build with -PkrolTestTools=true)\n";
    watch.done = true;
#else
    // Until the run ends, the folder says that it has not: what an earlier run left is not this one.
    std::ofstream(folder + "/explore-report.txt") << "  result: the run did not finish\n";
    try {
        // Begun exactly as the test tool begins one: the seed, then half a second of the game.
        engine.seed(seed);
        std::vector<int16_t> sound(size_t(kExplorerAudioRate) * kExplorerFrameMs / 1000 * 2);
        for (uint32_t done = 0; done < 500; done += kExplorerFrameMs) {
            engine.tick(kExplorerFrameMs);
            engine.mixer().mix(sound.data(), sound.size() / 2, kExplorerAudioRate);
            engine.takeFlagChanges();
            engine.takeLog();
        }
        Explorer explorer(engine, seed);
        explorer.mostTries = tries;
        explorer.drawn = true;
        explorer.stop = &watch.stop;
        explorer.onTick = [&](bool pictured) {
            if (!pictured) return;
            char line[320];
            std::snprintf(line, sizeof line, "%llu|%u|%u|%zu|%zu|%zu|%zu|%zu|%zu|%u|%zu|%d",
                          static_cast<unsigned long long>(explorer.playedMs / 1000), explorer.tries(), unsigned(engine.currentScene().scene),
                          explorer.cells.size(), explorer.scenes.size(), explorer.firstPlanSteps, explorer.planSteps,
                          explorer.firstPlanScenes, explorer.planScenes, explorer.stepsTaken, explorer.problems.size(),
                          explorer.planFound ? 1 : 0);
            std::lock_guard<std::mutex> lock(watch.lock);
            watch.picture = engine.screen();
            watch.status = line;
        };
        explorer.run(seconds);
        std::string report = exploreReport(explorer, engine, folder, {});
        report += explorer.won >= 0 ? "  result: the credits were reached\n" :
                  watch.stop ? "  result: stopped from outside\n" : "  result: the time ran out\n";
        std::ofstream(folder + "/explore-report.txt") << report;
        if (tries != 0) std::ofstream(folder + "/explore-trace.txt") << explorer.trace;
    } catch (const std::exception& ex) {
        std::ofstream(folder + "/explore-report.txt") << "  result: error: " << ex.what() << "\n";
        __android_log_print(ANDROID_LOG_ERROR, "krolmeister", "watched run: %s", ex.what());
    }
    watch.done = true;
#endif
}
#endif

void stopAudio(GameHandle& game) {
    if (!game.audio) return;
    AAudioStream_requestStop(game.audio);
    AAudioStream_close(game.audio);
    game.audio = nullptr;
}

// The text look the app numbers (0 the original look, 1 smoothed, 2 native resolution).
TextLook textLookOf(jint look) { return look == 1 ? TextLook::smoothed : look == 2 ? TextLook::native : TextLook::original; }

}  // namespace

extern "C" {

// Takes ownership of fd. Readies a new game, or with saved bytes the saved one, and shows the
// game's own menu in front of it, as the original does when it is run (the classic interface).
// saveFolder: where this game's named saves are kept.
// Returns a handle, or throws with a message for the player.
JNIEXPORT jlong JNICALL Java_net_zoetrophy_krolmeister_NativeEngine_startGame(JNIEnv* env, jobject, jint fd,
                                                                             jbyteArray saved, jstring saveFolder, jboolean bonusEdition) {
    try {
        auto game = std::make_unique<GameHandle>();
        auto package = std::make_shared<GamePackage>(openFileDescriptor(fd, true));
        client::OpeningSettings opening;
        if (saveFolder) {
            const char* chars = env->GetStringUTFChars(saveFolder, nullptr);
            if (chars) opening.saveFolder = std::string(chars);
            if (chars) env->ReleaseStringUTFChars(saveFolder, chars);
        }
        opening.awardPictures = AwardPictures(awardPictures);
        opening.openAnyway = openAnyway;
        opening.textLook = textLook;
        game->textLook = textLook;
        opening.debugOutput = hiddenDebugOutput;
        opening.boxes = game->boxes;
        opening.testingMode = hiddenTestingMode;
        opening.clockFormat24 = clockFormat24;
        opening.setupDrift = setupDrift;
        opening.libraryOriginal = libraryOriginal;
        // (The app shows the game on the whole screen: games 10 to 13 then offer their brightness, as the originals
        // do full screen, when their EnableGamma allows.)
        opening.fullScreen = true;
        opening.enableGamma = enableGamma;
        // (The player's "Bonus Edition Content" setting, DD-025.)
        opening.bonusEdition = bonusEdition == JNI_TRUE;
#ifdef KROL_TEST_TOOLS
        opening.seedChanceFromClock = false;  // (test builds keep their seed)
#endif
        opening.sidecar = hiddenSidecar;
        // (The system's language, for a NEO game's first choice of its languages.)
        if (jclass localeClass = env->FindClass("java/util/Locale")) {
            jmethodID getDefault = env->GetStaticMethodID(localeClass, "getDefault", "()Ljava/util/Locale;");
            jmethodID toTag = env->GetMethodID(localeClass, "toLanguageTag", "()Ljava/lang/String;");
            jobject locale = getDefault ? env->CallStaticObjectMethod(localeClass, getDefault) : nullptr;
            auto tag = static_cast<jstring>(locale && toTag ? env->CallObjectMethod(locale, toTag) : nullptr);
            if (tag) {
                if (const char* chars = env->GetStringUTFChars(tag, nullptr)) {
                    opening.language = std::string(chars);
                    env->ReleaseStringUTFChars(tag, chars);
                }
                env->DeleteLocalRef(tag);
            }
            if (locale) env->DeleteLocalRef(locale);
            env->DeleteLocalRef(localeClass);
        }
        if (env->ExceptionCheck()) env->ExceptionClear();
        // (The pointer and the typefaces are given by the app once the game has started: gameShowPointer, gameFonts.)
        std::optional<Bytes> kept;
#if KROL_EMULATION
        if (lua::LuaGame::isLuaGame(*package)) {
            // (A game's web link, Game:ShowLink: handed to NativeEngine.openLink on the frame's own thread.)
            if (!engineClass) {
                if (jclass found = env->FindClass("net/zoetrophy/krolmeister/NativeEngine")) {
                    engineClass = static_cast<jclass>(env->NewGlobalRef(found));
                    openLinkMethod = env->GetStaticMethodID(engineClass, "openLink", "(Ljava/lang/String;)Z");
                    if (!openLinkMethod) env->ExceptionClear();
                } else {
                    env->ExceptionClear();
                }
            }
            GameHandle* held = game.get();
            opening.linkOpener = [held](const std::string& url) {
                JNIEnv* e = held->env;
                if (!e || !engineClass || !openLinkMethod) return false;
                jstring text = e->NewStringUTF(url.c_str());
                const jboolean opened = e->CallStaticBooleanMethod(engineClass, openLinkMethod, text);
                e->DeleteLocalRef(text);
                if (e->ExceptionCheck()) {
                    e->ExceptionClear();
                    return false;
                }
                return opened == JNI_TRUE;
            };
        }
        // (A game whose logic is in its data chunks goes on from the progress the app kept, when there is some; a Lua
        // game keeps its players and their saved games itself, in the game's own folder of saves.)
        if (saved && !lua::LuaGame::isLuaGame(*package)) {
            const jsize size = env->GetArrayLength(saved);
            Bytes bytes(static_cast<size_t>(size));
            env->GetByteArrayRegion(saved, 0, size, reinterpret_cast<jbyte*>(bytes.data()));
            kept = std::move(bytes);
        }
#else
        (void)saved;  // (a NEO game keeps its progress in its own saves)
#endif
        std::string said;
        client::OpenedGame opened = client::openGame(package, opening, kept, said);
        // Kept progress that cannot be restored is set aside: the game starts new, at its menu (DD-035).
        if (kept && !opened.restored) {
            __android_log_print(ANDROID_LOG_ERROR, "krolmeister", "the kept progress could not be restored: %s", opened.keptTrouble.c_str());
        }
#if KROL_EMULATION
        game->lua = std::move(opened.lua);
        game->engine = std::move(opened.classic);
#endif
#if KROL_NEO
        game->neo = std::move(opened.neo);
#endif
        startAudio(*game);
        return reinterpret_cast<jlong>(game.release());
    } catch (const std::exception& ex) {
        throwJava(env, ex.what());
    }
    return 0;
}

// The player's progress, to keep until next time; null if no game has been begun.
JNIEXPORT jbyteArray JNICALL Java_net_zoetrophy_krolmeister_NativeEngine_saveGame(JNIEnv* env, jobject, jlong handle) {
    auto* game = reinterpret_cast<GameHandle*>(handle);
    if (!game) return nullptr;
    if (game->watch) return nullptr;
    if (game->other()) return nullptr;
#if KROL_EMULATION
    std::lock_guard<std::mutex> lock(game->lock);
    if (!game->engine->gameUnderWay()) return nullptr;  // only the start menu has been seen
    const Bytes bytes = game->engine->save();
    jbyteArray out = env->NewByteArray(jsize(bytes.size()));
    if (out) env->SetByteArrayRegion(out, 0, jsize(bytes.size()), reinterpret_cast<const jbyte*>(bytes.data()));
    return out;
#else
    (void)env;
    return nullptr;
#endif
}

// A picture of the screen the player took (game 18's cheat-mode P), as PNG bytes, or null when none waits.
JNIEXPORT jbyteArray JNICALL Java_net_zoetrophy_krolmeister_NativeEngine_gameTakePicture(JNIEnv* env, jobject, jlong handle) {
#if KROL_EMULATION
    auto* game = reinterpret_cast<GameHandle*>(handle);
    if (!game || game->lua || !game->engine) return nullptr;
    std::lock_guard<std::mutex> lock(game->lock);
    std::string name, png;
    if (!game->engine->takePicture(name, png)) return nullptr;
    jbyteArray out = env->NewByteArray(jsize(png.size()));
    if (out) env->SetByteArrayRegion(out, 0, jsize(png.size()), reinterpret_cast<const jbyte*>(png.data()));
    return out;
#else
    (void)env, (void)handle;
    return nullptr;
#endif
}

JNIEXPORT void JNICALL Java_net_zoetrophy_krolmeister_NativeEngine_stopGame(JNIEnv*, jobject, jlong handle) {
    auto* game = reinterpret_cast<GameHandle*>(handle);
    if (!game) return;
    if (game->watch) {
        game->watch->stop = true;
        if (game->watch->thread.joinable()) game->watch->thread.join();
    }
    stopAudio(*game);
    delete game;
}

// (The sound alone held, the game going on: the background setting's second choice. pauseGame lets it go again.)
JNIEXPORT void JNICALL Java_net_zoetrophy_krolmeister_NativeEngine_quietGame(JNIEnv*, jobject, jlong handle, jboolean quiet) {
    auto* game = reinterpret_cast<GameHandle*>(handle);
    if (!game || game->watch) return;
    std::lock_guard<std::mutex> lock(game->lock);
    // (The game goes on and so do its sounds, unheard.)
    game->mixer().setHeard(quiet == JNI_FALSE);
}

// Stops or restarts the game's clock and sound. The picture is still drawn while stopped.
JNIEXPORT void JNICALL Java_net_zoetrophy_krolmeister_NativeEngine_pauseGame(JNIEnv*, jobject, jlong handle, jboolean paused) {
    auto* game = reinterpret_cast<GameHandle*>(handle);
    if (!game) return;
    if (game->watch) return;
    std::lock_guard<std::mutex> lock(game->lock);
    game->paused = paused != JNI_FALSE;
    if (game->paused) {
        game->keyboard.releaseAll();
        game->keysToGame();
    }
    game->mixer().setPaused(game->paused);
    if (!game->paused) game->mixer().setHeard(true);  // (quietGame's unheard sounds heard again)
    // The sound output is given up while the game is paused and opened afresh when it carries on: one
    // left open while the app is away comes back silent.
    if (game->paused) stopAudio(*game);
    else if (!game->audio) startAudio(*game);
}

// A real mouse: where it is in game pixels and which buttons are down (1 left, 2 right).
JNIEXPORT void JNICALL Java_net_zoetrophy_krolmeister_NativeEngine_gamePointer(JNIEnv*, jobject, jlong handle, jint x, jint y,
                                                                               jint buttons) {
    auto* game = reinterpret_cast<GameHandle*>(handle);
    if (!game) return;
    if (game->watch) return;
    std::lock_guard<std::mutex> lock(game->lock);
    game->fromTouch = false;
    game->mouseUsed = true;
    game->touch.setPosition(float(x), float(y));  // so the steering pad carries on from here
#if KROL_NEO
    if (game->neo) {
        game->neo->pointer(x, y, (buttons & 1) != 0, (buttons & 2) != 0);
        return;
    }
#endif
#if KROL_EMULATION
    if (game->lua) {
        game->lua->pointer(x, y, (buttons & 1) != 0, (buttons & 2) != 0);
        return;
    }
    // (Games 12 to 15 hold the pointer to a conversation's pop-up (Engine::pointerHold): the system's mouse pointer
    // cannot be moved here, so a press outside it is not passed on and the game's pointer is kept inside it.)
    Rect area;
    if (game->engine->pointerHold(area)) {
        const bool outside = x < area.left || x > area.right || y < area.top || y > area.bottom;
        x = std::clamp(int32_t(x), area.left, area.right);
        y = std::clamp(int32_t(y), area.top, area.bottom);
        if (outside) buttons = 0;
        if (!game->engine->modern()) game->touch.setPosition(float(x), float(y));
    }
    game->engine->pointer(x, y, uint32_t(buttons));
#endif
}

// A real mouse's wheel, 120 a notch, more than zero turned away from the player: a scripted game's (LuaGame::wheel);
// games 12 to 15's text pop-ups and games 16 to 18's scrolling panels (Engine::wheelTurned); and game 18's list
// boxes, in lines (Engine::wheel): the turn's whole notches, toward the player more, times the wheel lines a notch, 3
// here as for the scripted games (Android has no such setting; Windows passes the player's).
JNIEXPORT void JNICALL Java_net_zoetrophy_krolmeister_NativeEngine_gameWheel(JNIEnv*, jobject, jlong handle, jint units) {
    auto* game = reinterpret_cast<GameHandle*>(handle);
    if (!game || game->watch) return;
    std::lock_guard<std::mutex> lock(game->lock);
#if KROL_NEO
    if (game->neo) {
        game->neo->wheel(int(units));
        return;
    }
#endif
#if KROL_EMULATION
    if (game->lua) {
        game->lua->wheel(int(units));
        return;
    }
    constexpr int32_t kWheelLines = 3;
    const int32_t lines = (-int32_t(units) / 120) * kWheelLines;
    if (lines != 0) game->engine->wheel(lines);
    game->engine->wheelTurned(int32_t(units));
#endif
}

// A real mouse left the game's window (LuaGame::pointerLeft).
JNIEXPORT void JNICALL Java_net_zoetrophy_krolmeister_NativeEngine_gamePointerLeft(JNIEnv*, jobject, jlong handle) {
#if KROL_EMULATION
    auto* game = reinterpret_cast<GameHandle*>(handle);
    if (!game || game->watch || !game->lua) return;
    std::lock_guard<std::mutex> lock(game->lock);
    game->lua->pointerLeft();
#else
    (void)handle;
#endif
}

// The game's window gained or lost the focus (LuaGame::windowActive); losing it lets go every key still down.
JNIEXPORT void JNICALL Java_net_zoetrophy_krolmeister_NativeEngine_gameWindowActive(JNIEnv*, jobject, jlong handle, jboolean active) {
    auto* game = reinterpret_cast<GameHandle*>(handle);
    if (!game || game->watch) return;
    std::lock_guard<std::mutex> lock(game->lock);
    if (active == JNI_FALSE) {
        game->keyboard.releaseAll();
        game->keysToGame();
    }
#if KROL_EMULATION
    if (game->lua) game->lua->windowActive(active != JNI_FALSE);
#endif
}

// The makers' hidden switches for the next game started (see Prefs.hidden).
JNIEXPORT void JNICALL Java_net_zoetrophy_krolmeister_NativeEngine_hiddenSettings(JNIEnv*, jobject, jboolean debugOutput,
                                                                                  jboolean testingMode, jboolean sidecar) {
    hiddenDebugOutput = debugOutput != JNI_FALSE;
    hiddenTestingMode = testingMode != JNI_FALSE;
    hiddenSidecar = sidecar != JNI_FALSE;
}

// The games' clock switch for the next game started: the INI's ClockFormat, 24 or 12 (see Prefs.hidden).
JNIEXPORT void JNICALL Java_net_zoetrophy_krolmeister_NativeEngine_clockSetting(JNIEnv*, jobject, jint format) {
    clockFormat24 = format == 24;
}

// The games' brightness switch for the next game started: the INI's EnableGamma, 1 or 0, or -1 as installed (see
// Prefs.hiddenValue).
JNIEXPORT void JNICALL Java_net_zoetrophy_krolmeister_NativeEngine_gammaSetting(JNIEnv*, jobject, jint value) {
    enableGamma = value == 0 || value == 1 ? int(value) : -1;
}

// The next game's own award pictures setting (game/awards.h): 0 off, 1 JPEG, 2 PNG, 3 PNG made larger.
JNIEXPORT void JNICALL Java_net_zoetrophy_krolmeister_NativeEngine_awardPicturesSetting(JNIEnv*, jobject, jint kind) {
    awardPictures = std::clamp(int(kind), 0, 3);
}

// The next game's text (DD-033): the original look, smoothed (soft edges at every size), or native resolution (drawn
// again at the screen's resolution, see game/native_text.h).
JNIEXPORT void JNICALL Java_net_zoetrophy_krolmeister_NativeEngine_textLookSetting(JNIEnv*, jobject, jint look) {
    textLook = textLookOf(look);
}

// Games 1, 2 and V01 (DD-032): the next game's own set-up page drift (on as the original programs, off by default) and
// audio quality (the sound library's own output, the default, or the cleaner mix).
JNIEXPORT void JNICALL Java_net_zoetrophy_krolmeister_NativeEngine_librarySettings(JNIEnv*, jobject, jboolean drift, jboolean original) {
    setupDrift = drift == JNI_TRUE;
    libraryOriginal = original == JNI_TRUE;
}

// The same two settings for the game being played, as the settings screen leaves them.
JNIEXPORT void JNICALL Java_net_zoetrophy_krolmeister_NativeEngine_gameLibrarySettings(JNIEnv*, jobject, jlong handle, jboolean drift,
                                                                                       jboolean original) {
#if KROL_EMULATION
    auto* game = reinterpret_cast<GameHandle*>(handle);
    if (!game || game->watch || game->lua || !game->engine) return;
    std::lock_guard<std::mutex> lock(game->lock);
    game->engine->setSetupDrift(drift == JNI_TRUE);
    game->engine->setLibraryAudio(original == JNI_TRUE);
#else
    (void)handle, (void)drift, (void)original;
#endif
}

// An award's picture waiting to be kept: its bytes, its file's name put in name[0]; null when none waits.
JNIEXPORT jbyteArray JNICALL Java_net_zoetrophy_krolmeister_NativeEngine_gameTakeAwardPicture(JNIEnv* env, jobject, jlong handle,
                                                                                            jobjectArray name) {
#if KROL_EMULATION
    auto* game = reinterpret_cast<GameHandle*>(handle);
    if (!game || game->watch) return nullptr;
    std::lock_guard<std::mutex> lock(game->lock);
    std::string file, bytes;
    const bool waiting = game->lua ? game->lua->awards().takePicture(file, bytes)
                                   : (game->engine && game->engine->awards().takePicture(file, bytes));
    if (!waiting) return nullptr;
    if (name && env->GetArrayLength(name) > 0) {
        jstring text = env->NewStringUTF(file.c_str());
        env->SetObjectArrayElement(name, 0, text);
        env->DeleteLocalRef(text);
    }
    jbyteArray out = env->NewByteArray(jsize(bytes.size()));
    if (out) env->SetByteArrayRegion(out, 0, jsize(bytes.size()), reinterpret_cast<const jbyte*>(bytes.data()));
    return out;
#else
    (void)env, (void)handle, (void)name;
    return nullptr;
#endif
}

// The message the game's program showed as it ended: its caption, a line break and its text; null when none.
JNIEXPORT jstring JNICALL Java_net_zoetrophy_krolmeister_NativeEngine_gameEndMessage(JNIEnv* env, jobject, jlong handle) {
    auto* game = reinterpret_cast<GameHandle*>(handle);
    if (!game || game->watch) return nullptr;
    std::string text;
    {
        std::lock_guard<std::mutex> lock(game->lock);
#if KROL_EMULATION && KROL_NEO
        const std::string& message = game->neo ? game->neo->endMessage() : game->lua ? game->lua->endMessage() : game->engine->endMessage();
        const std::string& caption = game->neo ? game->neo->endCaption() : game->lua ? game->lua->endCaption() : game->engine->endCaption();
#elif KROL_NEO
        const std::string& message = game->neo->endMessage();
        const std::string& caption = game->neo->endCaption();
#else
        const std::string& message = game->lua ? game->lua->endMessage() : game->engine->endMessage();
        const std::string& caption = game->lua ? game->lua->endCaption() : game->engine->endCaption();
#endif
        if (message.empty()) return nullptr;
        text = caption + "\n" + message;
    }
    return env->NewStringUTF(text.c_str());
}

// A program's box to show over the game (with DebugOutput on), taken as it is read: its mark ("stop" or "warning"),
// a line break, its caption, a line break, its text; null when none waits or one is up. gameBoxClosed: its OK.
JNIEXPORT jstring JNICALL Java_net_zoetrophy_krolmeister_NativeEngine_gameBox(JNIEnv* env, jobject, jlong handle) {
    auto* game = reinterpret_cast<GameHandle*>(handle);
    if (!game || game->watch) return nullptr;
    QueuedBoxes::Box box;
    if (!game->boxes->takeToShow(box)) return nullptr;
    const std::string text = std::string(box.mark == BoxShower::Mark::Stop ? "stop" : "warning") + "\n" + box.caption + "\n" + box.text;
    return env->NewStringUTF(text.c_str());
}
JNIEXPORT void JNICALL Java_net_zoetrophy_krolmeister_NativeEngine_gameBoxClosed(JNIEnv*, jobject, jlong handle) {
    auto* game = reinterpret_cast<GameHandle*>(handle);
    if (game) game->boxes->closed();
}

// The clipboard, for a scripted game's text boxes (LuaGame::setClipboardText, takeCopiedText).
JNIEXPORT void JNICALL Java_net_zoetrophy_krolmeister_NativeEngine_gameClipboard(JNIEnv* env, jobject, jlong handle, jstring text) {
#if KROL_EMULATION
    auto* game = reinterpret_cast<GameHandle*>(handle);
    if (!game || !game->lua || !text) return;
    const char* chars = env->GetStringUTFChars(text, nullptr);
    if (!chars) return;
    std::string given(chars);
    env->ReleaseStringUTFChars(text, chars);
    std::lock_guard<std::mutex> lock(game->lock);
    game->lua->setClipboardText(given);
#else
    (void)env, (void)handle, (void)text;
#endif
}
JNIEXPORT jstring JNICALL Java_net_zoetrophy_krolmeister_NativeEngine_gameCopied(JNIEnv* env, jobject, jlong handle) {
#if KROL_EMULATION
    auto* game = reinterpret_cast<GameHandle*>(handle);
    if (!game || !game->lua) return nullptr;
    std::string copied;
    {
        std::lock_guard<std::mutex> lock(game->lock);
        if (!game->lua->takeCopiedText(copied)) return nullptr;
    }
    return env->NewStringUTF(copied.c_str());
#else
    (void)env, (void)handle;
    return nullptr;
#endif
}

// One finger's news (0 down, 1 move, 2 up, 3 cancel), in screen pixels. The core works out what it means.
JNIEXPORT void JNICALL Java_net_zoetrophy_krolmeister_NativeEngine_gameTouch(JNIEnv*, jobject, jlong handle, jint id, jint action,
                                                                             jfloat x, jfloat y, jlong timeMs) {
    auto* game = reinterpret_cast<GameHandle*>(handle);
    if (!game || action < 0 || action > 3) return;
    if (game->watch) return;
    std::lock_guard<std::mutex> lock(game->lock);
    game->touch.touch(id, input::TouchAction(action), x, y, uint32_t(timeMs));
}

// The screen as it is laid out now. content holds eight numbers for each area showing game
// content (its screen box, then the game pixels it stands for); the other three are boxes
// (left, top, right, bottom) and may be empty.
JNIEXPORT void JNICALL Java_net_zoetrophy_krolmeister_NativeEngine_gameLayout(JNIEnv* env, jobject, jlong handle, jfloatArray content,
                                                                              jfloatArray pad, jfloatArray left, jfloatArray right) {
    auto* game = reinterpret_cast<GameHandle*>(handle);
    if (!game) return;
    if (game->watch) return;
    auto numbers = [&](jfloatArray array) {
        std::vector<float> out(array ? size_t(env->GetArrayLength(array)) : 0);
        if (!out.empty()) env->GetFloatArrayRegion(array, 0, jsize(out.size()), out.data());
        return out;
    };
    auto box = [](const std::vector<float>& n, size_t at) {
        return at + 4 <= n.size() ? input::Box{n[at], n[at + 1], n[at + 2], n[at + 3]} : input::Box{};
    };
    const std::vector<float> c = numbers(content);
    std::vector<input::ContentArea> areas;
    for (size_t at = 0; at + 8 <= c.size(); at += 8) areas.push_back({box(c, at), box(c, at + 4)});
    std::lock_guard<std::mutex> lock(game->lock);
    game->touch.setLayout(std::move(areas), box(numbers(pad), 0), box(numbers(left), 0), box(numbers(right), 0));
    if (!game->placed) {
        // The pointer starts in the middle of the picture, not in its corner.
        const Surface& screen = game->screen();
        game->touch.setPosition(float(screen.width) / 2, float(screen.height) / 2);
        game->placed = true;
    }
}

// How the steering pad behaves: 0 trackpad, 1 absolute pad, 2 thumbstick; and its speeds.
JNIEXPORT void JNICALL Java_net_zoetrophy_krolmeister_NativeEngine_gameTouchSettings(JNIEnv*, jobject, jlong handle, jint mode,
                                                                                     jfloat trackpadSpeed, jfloat stickSpeed) {
    auto* game = reinterpret_cast<GameHandle*>(handle);
    if (!game) return;
    if (game->watch) return;
    std::lock_guard<std::mutex> lock(game->lock);
    input::TouchSettings settings = game->touch.settings();
    settings.mode = mode == 1 ? input::PadMode::Absolute : mode == 2 ? input::PadMode::Stick : input::PadMode::Trackpad;
    settings.trackpadSpeed = trackpadSpeed;
    settings.stickTopSpeed = stickSpeed;
    game->touch.setSettings(settings);
}

// The slider's news: the pointer goes that far across the picture (0 to 1) and stays as far down as it was.
JNIEXPORT void JNICALL Java_net_zoetrophy_krolmeister_NativeEngine_gameSlide(JNIEnv*, jobject, jlong handle, jfloat share) {
#if KROL_EMULATION
    auto* game = reinterpret_cast<GameHandle*>(handle);
    if (!game || game->watch || !game->lua) return;
    std::lock_guard<std::mutex> lock(game->lock);
    game->fromTouch = false;
    game->mouseUsed = true;
    game->lua->slide(double(share));
    // so the steering pad carries on from here
    game->touch.setPosition(float(game->lua->pointerX()), float(game->lua->pointerY()));
#else
    (void)handle, (void)share;
#endif
}

// Whether the game's own pointer is drawn into the picture.
JNIEXPORT void JNICALL Java_net_zoetrophy_krolmeister_NativeEngine_gameShowPointer(JNIEnv*, jobject, jlong handle, jboolean shown) {
    auto* game = reinterpret_cast<GameHandle*>(handle);
    if (!game) return;
    if (game->watch) return;
    std::lock_guard<std::mutex> lock(game->lock);
#if KROL_NEO
    if (game->neo) {
        game->neo->showPointer(shown != JNI_FALSE);
        return;
    }
#endif
#if KROL_EMULATION
    if (game->lua) {
        game->lua->showPointer(shown != JNI_FALSE);
        return;
    }
    game->engine->showPointer(shown != JNI_FALSE);
#endif
}

// The running game's text (DD-033), changed while it plays: as textLookSetting; letters drawn from then on take it.
JNIEXPORT void JNICALL Java_net_zoetrophy_krolmeister_NativeEngine_gameTextLook(JNIEnv*, jobject, jlong handle, jint look) {
    auto* game = reinterpret_cast<GameHandle*>(handle);
    if (!game) return;
    if (game->watch) return;
    std::lock_guard<std::mutex> lock(game->lock);
    game->textLook = textLookOf(look);
#if KROL_NEO
    if (game->neo) {
        game->neo->setTextLook(game->textLook);
        return;
    }
#endif
#if KROL_EMULATION
    if (game->lua) {
        game->lua->setTextLook(game->textLook);
        return;
    }
    if (game->engine) game->engine->setTextLook(game->textLook);
#endif
}

// The running game's own award pictures setting (game/awards.h), changed while it plays: 0 off, 1 JPEG, 2 PNG, 3 PNG
// made larger. Awards won from then on take it.
JNIEXPORT void JNICALL Java_net_zoetrophy_krolmeister_NativeEngine_gameAwardPictures(JNIEnv*, jobject, jlong handle, jint kind) {
#if KROL_EMULATION
    auto* game = reinterpret_cast<GameHandle*>(handle);
    if (!game) return;
    if (game->watch) return;
    std::lock_guard<std::mutex> lock(game->lock);
    const AwardPictures pictures = AwardPictures(std::clamp(int(kind), 0, 3));
    if (game->lua) {
        game->lua->awards().setPictures(pictures);
        return;
    }
    if (game->engine) game->engine->awards().setPictures(pictures);
#else
    (void)handle, (void)kind;
#endif
}

// Whether the package says this game ever uses a control ("arrows", "keyboard").
JNIEXPORT jboolean JNICALL Java_net_zoetrophy_krolmeister_NativeEngine_gameUses(JNIEnv* env, jobject, jlong handle, jstring control) {
    auto* game = reinterpret_cast<GameHandle*>(handle);
    if (!game || !control) return JNI_FALSE;
    if (game->watch) return JNI_FALSE;
    const char* chars = env->GetStringUTFChars(control, nullptr);
    const std::string name(chars ? chars : "");
    if (chars) env->ReleaseStringUTFChars(control, chars);
    std::lock_guard<std::mutex> lock(game->lock);
    // (A NEO game: the classic view only; keys and typing always.)
#if KROL_EMULATION
    if (game->other() && !game->lua) return name == "keyboard" ? JNI_TRUE : JNI_FALSE;
#else
    return name == "keyboard" ? JNI_TRUE : JNI_FALSE;
#endif
#if KROL_EMULATION
    // ("modern": whether the game has the modern view; every game of the chunk engine has, and of the Lua engine's
    // those it offers it for, see LuaGame::modernOffered.)
    if (game->lua) {
        if (name == "modern") return game->lua->modernOffered() ? JNI_TRUE : JNI_FALSE;
        return name == "keyboard" ? JNI_TRUE : JNI_FALSE;  // (a player's name is typed)
    }
    if (name == "modern") return JNI_TRUE;
    // ("soundlibrary": games 1, 2 and V01, whose sound is mixed through the library their program ships, DD-032.)
    if (name == "soundlibrary") return game->engine->soundLibraryGame() ? JNI_TRUE : JNI_FALSE;
    return game->engine->gameUses(name) ? JNI_TRUE : JNI_FALSE;
#endif
}

// The characters the place being typed into will take just now, one byte each; empty when nothing
// is being typed.
JNIEXPORT jbyteArray JNICALL Java_net_zoetrophy_krolmeister_NativeEngine_gameTypingChars(JNIEnv* env, jobject, jlong handle) {
    auto* game = reinterpret_cast<GameHandle*>(handle);
    if (!game) return nullptr;
    if (game->watch) return nullptr;
    std::string chars;
    {
        std::lock_guard<std::mutex> lock(game->lock);
#if KROL_EMULATION
        Rect area;
        if (game->other() && !game->lua) {
            // (A NEO game takes what is typed through the keys, whatever it is.)
        } else if (game->lua) {
            // (Letters, figures, the space and two marks: what the game's own name box keeps.)
            if (game->lua->typingArea(area)) chars = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 _-";
        } else {
            chars = game->engine->typingChars();
        }
#endif
    }
    jbyteArray out = env->NewByteArray(jsize(chars.size()));
    if (out && !chars.empty()) env->SetByteArrayRegion(out, 0, jsize(chars.size()), reinterpret_cast<const jbyte*>(chars.data()));
    return out;
}

// The player's choices on the game's set-up page: voice, music and effects loudness (0 to 100),
// closed captioning (0 or 1), auto move (0 or 1); then the other boxes (games 1 to 5's player's and characters' speech,
// game V01's interlaced video), games 10 to 13's brightness (GammaAdjustment) and game 18's text size (FontScale, in
// thousandths). Kept as the game's INI keeps them; an older store of five values leaves the rest as the game sets them.
JNIEXPORT jintArray JNICALL Java_net_zoetrophy_krolmeister_NativeEngine_gameSettings(JNIEnv* env, jobject, jlong handle) {
    auto* game = reinterpret_cast<GameHandle*>(handle);
    if (!game) return nullptr;
    if (game->watch) return nullptr;
    if (game->other()) return nullptr;
#if KROL_EMULATION
    std::lock_guard<std::mutex> lock(game->lock);
    const Engine::Settings& s = game->engine->settings();
    const jint values[10] = {jint(s.volume[0]), jint(s.volume[1]), jint(s.volume[2]), s.closedCaptions ? 1 : 0, s.autoMove ? 1 : 0,
                             s.playerSpeech ? 1 : 0, s.characterSpeech ? 1 : 0, s.interlacedVideo ? 1 : 0, jint(s.gamma),
                             jint(s.fontScale)};
    jintArray out = env->NewIntArray(10);
    if (out) env->SetIntArrayRegion(out, 0, 10, values);
    return out;
#else
    (void)env;
    return nullptr;
#endif
}

JNIEXPORT void JNICALL Java_net_zoetrophy_krolmeister_NativeEngine_gameSetSettings(JNIEnv* env, jobject, jlong handle,
                                                                                   jintArray values) {
    auto* game = reinterpret_cast<GameHandle*>(handle);
    if (!game || !values || env->GetArrayLength(values) < 5) return;
    if (game->watch || game->other()) return;
#if KROL_EMULATION
    jint v[10];
    const jsize given = std::min<jsize>(env->GetArrayLength(values), 10);
    env->GetIntArrayRegion(values, 0, given, v);
    std::lock_guard<std::mutex> lock(game->lock);
    // (The settings not on the set-up page, the clock's form among them, kept as they are.)
    Engine::Settings s = game->engine->settings();
    for (size_t k = 0; k < 3; ++k) s.volume[k] = uint32_t(std::max<jint>(0, std::min<jint>(v[k], 100)));
    s.closedCaptions = v[3] != 0;
    s.autoMove = v[4] != 0;
    if (given >= 10) {
        s.playerSpeech = v[5] != 0;
        s.characterSpeech = v[6] != 0;
        s.interlacedVideo = v[7] != 0;
        s.gamma = uint32_t(std::max<jint>(0, v[8]));
        s.fontScale = uint32_t(std::max<jint>(1, v[9]));
    }
    game->engine->setSettings(s);
#endif
}

// A key going down or up, by the number Windows gives it, and the character it types going down (0 if none).
// Handed to the shared keyboard (core/src/input/keyboard), which makes of it what the game takes. Gives true if a
// typed character was refused while the game wanted typing.
JNIEXPORT jboolean JNICALL Java_net_zoetrophy_krolmeister_NativeEngine_gameKeyEvent(JNIEnv*, jobject, jlong handle, jint code,
                                                                                    jboolean down, jint character) {
    auto* game = reinterpret_cast<GameHandle*>(handle);
    if (!game || game->watch) return JNI_FALSE;
    std::lock_guard<std::mutex> lock(game->lock);
    game->keyboard.key(int(code), down == JNI_TRUE, uint32_t(character > 0 ? character : 0));
    return game->keysToGame() ? JNI_TRUE : JNI_FALSE;
}

// A character typed by other means (the device's on-screen keyboard, the app's own): 8 rubs out, 13 is Enter.
// Gives true if it was refused while the game wanted typing.
JNIEXPORT jboolean JNICALL Java_net_zoetrophy_krolmeister_NativeEngine_gameCharacter(JNIEnv*, jobject, jlong handle, jint character) {
    auto* game = reinterpret_cast<GameHandle*>(handle);
    if (!game || game->watch || character < 0) return JNI_FALSE;
    std::lock_guard<std::mutex> lock(game->lock);
    game->keyboard.character(uint32_t(character));
    return game->keysToGame() ? JNI_TRUE : JNI_FALSE;
}

// Advances the game. Returns -1, or, while the game is waiting for typed text, the screen rows that must stay in
// view: the top row times 1000 plus the row just under the bottom. state, if given, receives five numbers: whether
// the game wants the arrow keys now, whether the pointer was used since the last frame, where the pointer is across
// and down the game picture in thousandths, and whether the player has chosen to leave the game from its own menu.
// gameDraw then puts the screen on the surface; the two are apart so that the surface is held only while a picture
// is put on it, never through a frame of the game.
JNIEXPORT jint JNICALL Java_net_zoetrophy_krolmeister_NativeEngine_gameFrame(JNIEnv* env, jobject, jlong handle, jint deltaMs,
                                                                             jlong nowMs, jintArray state) {
    auto* game = reinterpret_cast<GameHandle*>(handle);
    if (!game) return -1;
    if (game->watch) return -1;
    std::lock_guard<std::mutex> lock(game->lock);
    game->touch.tick(uint32_t(nowMs));
    if (game->audioLost && !game->paused) {
        stopAudio(*game);
        startAudio(*game);
    }
    bool used = game->mouseUsed;
    game->mouseUsed = false;
    if (game->touch.takeUsed()) {
        game->fromTouch = true;
        used = true;
    }
#if KROL_NEO
    if (game->neo) {
        neo::NeoGame& neo = *game->neo;
        if (game->fromTouch) neo.pointer(game->touch.x(), game->touch.y(), (game->touch.buttons() & 1) != 0, (game->touch.buttons() & 2) != 0);
        if (!game->paused && !game->boxes->waiting() && !neo.quitAsked()) {
            try {
                neo.tick(uint32_t(deltaMs));
            } catch (const std::exception& ex) {
                __android_log_print(ANDROID_LOG_ERROR, "krolmeister", "engine error: %s", ex.what());
            }
        }
        for (const std::string& line : neo.takeLog()) __android_log_print(ANDROID_LOG_INFO, "krolmeister", "%s", line.c_str());
        game->drawPart = neo.screen().bounds();
        game->drawHidden = false;
        keepShown(*game, neo.screen(), game->drawPart, false);
        // (The classic view's figures: no arrows, slider, space bar or scrolling asked for; the whole screen shown.)
        if (state) {
            const jint values[9] = {0, used ? 1 : 0, jint(game->touch.shareX() * 1000), jint(game->touch.shareY() * 1000), neo.quitAsked() ? 1 : 0,
                                    0, 0, 0, 0};
            env->SetIntArrayRegion(state, 0, std::min<jsize>(env->GetArrayLength(state), 9), values);
        }
        return -1;
    }
#endif
#if KROL_EMULATION
    if (game->lua) {
        lua::LuaGame& lua = *game->lua;
        if (game->fromTouch) lua.pointer(game->touch.x(), game->touch.y(), (game->touch.buttons() & 1) != 0, (game->touch.buttons() & 2) != 0);
        game->env = env;  // (for a web link the frame's scripts may open)
        // (Not while a program's box waits for its OK, nor once the game has ended behind one.)
        if (!game->paused && !game->boxes->waiting() && !lua.quitAsked()) lua.tick(uint32_t(deltaMs));
        game->env = nullptr;
        for (const std::string& line : lua.takeLog()) __android_log_print(ANDROID_LOG_INFO, "krolmeister", "%s", line.c_str());
        // In the modern presentation, while the game is played with its bar up, only the scene's part of the
        // screen is put on the surface (see LuaGame::modernSceneOnly).
        Rect part = lua.screen().bounds();
        Rect view;
        const bool sceneOnly = lua.modernSceneOnly(view);
        if (sceneOnly) part = view.clipped(part);
        game->drawPart = part;
        game->drawHidden = false;
        keepShown(*game, lua.screen(), part, sceneOnly);
        if (state && env->GetArrayLength(state) >= 6) {
            const jint values[6] = {0, used ? 1 : 0, jint(game->touch.shareX() * 1000), jint(game->touch.shareY() * 1000), lua.quitAsked() ? 1 : 0,
                                    sceneOnly ? 1 : 0};
            env->SetIntArrayRegion(state, 0, 6, values);
            // (A seventh figure, where there is room for it: 0 if no slider for the pointer is wanted, otherwise 1
            // and how far along the slider its knob belongs, in thousandths.)
            // (Eighth: whether the game waits for the space bar; no Lua-engine game does.)
            if (env->GetArrayLength(state) >= 8) {
                const jint space = 0;
                env->SetIntArrayRegion(state, 7, 1, &space);
            }
            // (Ninth: the ways the view can scroll now; no Lua-engine game's.)
            if (env->GetArrayLength(state) >= 9) {
                const jint ways = 0;
                env->SetIntArrayRegion(state, 8, 1, &ways);
            }
            if (env->GetArrayLength(state) >= 7) {
                const jint slider = lua.wantsSlider() ? 1 + jint(lua.sliderShare() * 1000) : 0;
                env->SetIntArrayRegion(state, 6, 1, &slider);
            }
        }
        Rect area;
        return lua.typingArea(area) ? jint(std::max(area.top, 0) * 1000 + std::max(area.bottom, 0)) : -1;
    }
    if (game->fromTouch) game->engine->pointer(game->touch.x(), game->touch.y(), game->touch.buttons());
    if (!game->paused && !game->boxes->waiting() && !game->engine->quitAsked()) {
        try {
            game->engine->tick(uint32_t(deltaMs));
        } catch (const std::exception& ex) {
            __android_log_print(ANDROID_LOG_ERROR, "krolmeister", "engine error: %s", ex.what());
        }
    }
    // (Games 12 to 15 hold the pointer to a conversation's pop-up and may move it (Engine::pointerHold): fingers
    // landing outside it are ignored and, in the classic view, the pads' pointer is kept inside it and moved where the
    // game moves it.)
    {
        Rect area;
        const bool held = game->engine->pointerHold(area);
        game->touch.setHold(held, input::Box{float(area.left), float(area.top), float(area.right), float(area.bottom)},
                            !game->engine->modern());
        int32_t mx = 0, my = 0;
        if (game->engine->takePointerMove(mx, my)) game->touch.setPosition(float(mx), float(my));
    }
    for (const std::string& line : game->engine->takeLog()) {
        __android_log_print(ANDROID_LOG_INFO, "krolmeister", "%s", line.c_str());
    }
    // In the modern presentation, while the game itself shows, only the scene picture is put on the surface.
    // The phone and the notebook are drawn wholly inside the scene picture, so they are shown the same way.
    const std::string showing = game->engine->screenName();
    const bool modern = game->engine->modern();
    const bool sceneOnly = modern && (showing == "game" || showing == "phone" || showing == "notebook");
    const Surface& screen = game->engine->screen();
    const Rect view = game->engine->shownViewport().clipped(screen.bounds());
    game->drawPart = sceneOnly ? view : screen.bounds();
    // In the modern presentation the game's own menu is never shown, not even for the moment before the
    // platform's menu is drawn over it: the surface is given the margins' plain dark blue instead.
    game->drawHidden = modern && showing == "menu";
    keepShown(*game, screen, view, modern);
    if (state && env->GetArrayLength(state) >= 6) {
        const jint only = sceneOnly ? 1 : 0;
        env->SetIntArrayRegion(state, 5, 1, &only);
    }
    if (state && env->GetArrayLength(state) >= 5) {
        const jint values[5] = {game->engine->wantsArrows() ? 1 : 0, used ? 1 : 0, jint(game->touch.shareX() * 1000),
                                jint(game->touch.shareY() * 1000), game->engine->quitAsked() ? 1 : 0};
        env->SetIntArrayRegion(state, 0, 5, values);
        // (Eighth: whether the game waits for the space bar: the driving puzzle, to park.)
        if (env->GetArrayLength(state) >= 8) {
            const jint space = game->engine->wantsSpace() ? 1 : 0;
            env->SetIntArrayRegion(state, 7, 1, &space);
        }
        // (Ninth: the ways the view can scroll now, for the touch controls; see Engine::scrollWays.)
        if (env->GetArrayLength(state) >= 9) {
            const jint ways = game->engine->scrollWays();
            env->SetIntArrayRegion(state, 8, 1, &ways);
        }
    }
    const Rect& area = game->engine->typingArea();
    return game->engine->wantsKeyboard() ? jint(std::max(area.top, 0) * 1000 + std::max(area.bottom, 0)) : -1;
#else
    (void)env, (void)state, (void)used;
    return -1;
#endif
}

// Puts the screen as the last gameFrame left it (its part of it) on the surface, which shows it at width by height
// pixels. With native-resolution text (DD-033), the part is put there at that size, its letters drawn again at that
// size (game/native_text.h); else at the game's own size, which the system enlarges.
JNIEXPORT void JNICALL Java_net_zoetrophy_krolmeister_NativeEngine_gameDraw(JNIEnv* env, jobject, jlong handle, jobject surface, jint width,
                                                                            jint height) {
    auto* game = reinterpret_cast<GameHandle*>(handle);
    if (!game || game->watch || !surface) return;
    ANativeWindow* window = ANativeWindow_fromSurface(env, surface);
    if (!window) return;
    std::lock_guard<std::mutex> lock(game->lock);
    const Surface& frame = game->screen();
    const Rect part = game->drawPart.clipped(frame.bounds());
    if (part.empty()) {
        ANativeWindow_release(window);
        return;
    }
    Surface larger;
    const bool native = game->textLook == TextLook::native && !game->drawHidden && width > 0 && height > 0;
    if (native) larger = composeNative(nativeText(frame, part, width, height), true);
    const Surface& screen = native ? larger : frame;
    const Rect shown = native ? larger.bounds() : part;
    ANativeWindow_setBuffersGeometry(window, shown.width(), shown.height(), WINDOW_FORMAT_RGBX_8888);
    ANativeWindow_Buffer buffer;
    if (ANativeWindow_lock(window, &buffer, nullptr) == 0) {
        const int32_t rows = std::min(buffer.height, shown.height());
        const int32_t columns = std::min(buffer.width, shown.width());
        for (int32_t y = 0; y < rows; ++y) {
            uint8_t* row = static_cast<uint8_t*>(buffer.bits) + size_t(y) * buffer.stride * 4;
            if (game->drawHidden) {
                std::fill(reinterpret_cast<uint32_t*>(row), reinterpret_cast<uint32_t*>(row) + columns, 0xFF3A2A0Bu);
                continue;
            }
            std::memcpy(row, &screen.pixels[size_t(shown.top + y) * screen.width + size_t(shown.left)], size_t(columns) * 4);
        }
        ANativeWindow_unlockAndPost(window);
    }
    ANativeWindow_release(window);
}

// A test aid: begins a new game at a scene, carrying the items numbered in the text ("4,23"); only in a build for tests
// (KROL_TEST_TOOLS), and in any other it does nothing.
JNIEXPORT void JNICALL Java_net_zoetrophy_krolmeister_NativeEngine_gameDebugScene(JNIEnv* env, jobject, jlong handle, jint scene, jstring items) {
#if defined(KROL_TEST_TOOLS) && KROL_EMULATION
    auto* game = reinterpret_cast<GameHandle*>(handle);
    if (!game || game->watch) return;
    const char* chars = items ? env->GetStringUTFChars(items, nullptr) : nullptr;
    const std::string list = chars ? chars : "";
    if (chars) env->ReleaseStringUTFChars(items, chars);
    std::lock_guard<std::mutex> lock(game->lock);
    if (!game->engine && !game->lua) return;  // (a NEO game: none)
    if (game->lua) {
        // (A Lua game's scenes have names: the words given are the scene's name, or failing that "s" and the number.)
        game->lua->debugScene(list.empty() ? "s" + std::to_string(scene) : list, "");
        return;
    }
    try {
        game->engine->start();
        game->engine->openScreen(Engine::Screen::Game);
        game->engine->mixer().holdBelow(0);  // the game's sounds, held while the menu was up, go on
        game->engine->tick(33);
        for (size_t at = 0; at < list.size();) {
            const size_t end = std::min(list.find(',', at), list.size());
            // (A number is an item to carry; "f" and a number is a flag to set.)
            if (end > at && list[at] == 'f') game->engine->setFlag(int16_t(std::atoi(list.substr(at + 1, end - at - 1).c_str())), 1);
            else if (end > at) game->engine->addItem(int16_t(std::atoi(list.substr(at, end - at).c_str())), false);
            at = end + 1;
        }
        SceneChange to;
        to.scene = uint16_t(scene);
        game->engine->changeScene(to);
    } catch (const std::exception& ex) {
        __android_log_print(ANDROID_LOG_ERROR, "krolmeister", "engine error: %s", ex.what());
    }
#else
    (void)env;
    (void)handle;
    (void)scene;
    (void)items;
#endif
}

// Chooses how the game is presented: the classic view (the whole frame) or the modern one (DD-003).
JNIEXPORT void JNICALL Java_net_zoetrophy_krolmeister_NativeEngine_gamePresentation(JNIEnv*, jobject, jlong handle, jboolean modern) {
#if KROL_EMULATION
    auto* game = reinterpret_cast<GameHandle*>(handle);
    if (!game || game->watch) return;
    std::lock_guard<std::mutex> lock(game->lock);
    if (game->lua) {
        game->lua->setModern(modern != JNI_FALSE);
        return;
    }
    if (!game->engine) return;
    game->engine->setPresentation(modern != JNI_FALSE ? Engine::Presentation::Modern : Engine::Presentation::Classic);
#else
    (void)handle, (void)modern;
#endif
}

// Whether a thing is touched on its outline where that is trusted, and the least size such a target may have
// (in the scene picture's measure).
JNIEXPORT void JNICALL Java_net_zoetrophy_krolmeister_NativeEngine_gameTargets(JNIEnv*, jobject, jlong handle, jboolean shaped, jint least) {
    auto* game = reinterpret_cast<GameHandle*>(handle);
    if (!game || game->watch || game->other()) return;
#if KROL_EMULATION
    std::lock_guard<std::mutex> lock(game->lock);
    game->engine->setShapedTargets(shaped != JNI_FALSE, int32_t(least));
#else
    (void)shaped, (void)least;
#endif
}

// What the modern view shows in place of the game's own bar and text box (see Engine::presentationFacts).
JNIEXPORT jstring JNICALL Java_net_zoetrophy_krolmeister_NativeEngine_gameFacts(JNIEnv* env, jobject, jlong handle) {
    auto* game = reinterpret_cast<GameHandle*>(handle);
    if (!game || game->watch) return nullptr;
    std::string facts;
    {
        std::lock_guard<std::mutex> lock(game->lock);
#if KROL_EMULATION
        facts = game->lua ? game->lua->modernFacts() : game->engine ? game->engine->presentationFacts() : std::string();
#endif
    }
    if (facts.empty()) return nullptr;
    return env->NewStringUTF(facts.c_str());
}

// Something done from the modern view's own controls. what: 0 a bar button, 1 take an item in hand
// (-1: put it back), 2 pick a reply, 3 answer the question on screen, 4 turn the view (-1 left, 1 right), 5 take the
// settings asked, 6 scroll the view a step (1 left, 2 right, 3 up, 4 down; see Engine::scrollWays).
JNIEXPORT void JNICALL Java_net_zoetrophy_krolmeister_NativeEngine_gameAct(JNIEnv*, jobject, jlong handle, jint what, jint number) {
#if KROL_EMULATION
    auto* game = reinterpret_cast<GameHandle*>(handle);
    if (!game || game->watch) return;
    std::lock_guard<std::mutex> lock(game->lock);
    if (game->lua) {
        if (what >= 0 && what <= 2) game->lua->modernAct(what, number);
        return;
    }
    if (!game->engine) return;
    try {
        if (what == 0) game->engine->pressBarButton(uint32_t(number));
        else if (what == 1) game->engine->takeItem(int16_t(number));
        else if (what == 2) game->engine->choose(number);
        else if (what == 3) game->engine->answerQuestion(number);
        else if (what == 4) game->engine->turnView(number);
        else if (what == 5) game->engine->takeSettingsAsked();
        else if (what == 6) game->engine->scrollView(number);
    } catch (const std::exception& ex) {
        __android_log_print(ANDROID_LOG_ERROR, "krolmeister", "engine error: %s", ex.what());
    }
#else
    (void)handle, (void)what, (void)number;
#endif
}

// The rows of the scene picture the modern view's captions cover now (see Engine::setCoveredRows); -1, -1 for none.
JNIEXPORT void JNICALL Java_net_zoetrophy_krolmeister_NativeEngine_gameCovered(JNIEnv*, jobject, jlong handle, jint top, jint bottom) {
    auto* game = reinterpret_cast<GameHandle*>(handle);
    if (!game || game->watch || game->other()) return;
#if KROL_EMULATION
    std::lock_guard<std::mutex> lock(game->lock);
    game->engine->setCoveredRows(top, bottom);
#else
    (void)top, (void)bottom;
#endif
}

// Does one of the things the modern view's own menu offers (see Engine::menuDo).
JNIEXPORT void JNICALL Java_net_zoetrophy_krolmeister_NativeEngine_gameMenu(JNIEnv* env, jobject, jlong handle, jstring what, jstring name) {
#if KROL_EMULATION
    auto* game = reinterpret_cast<GameHandle*>(handle);
    if (!game || game->watch || !what) return;
    const auto text = [&](jstring s) {
        const char* chars = s ? env->GetStringUTFChars(s, nullptr) : nullptr;
        const std::string out = chars ? chars : "";
        if (chars) env->ReleaseStringUTFChars(s, chars);
        return out;
    };
    const std::string doing = text(what), named = text(name);
    std::lock_guard<std::mutex> lock(game->lock);
    if (game->lua) {
        game->lua->modernMenu(doing, named);
        return;
    }
    if (!game->engine) return;
    try {
        game->engine->menuDo(doing, named);
    } catch (const std::exception& ex) {
        __android_log_print(ANDROID_LOG_ERROR, "krolmeister", "engine error: %s", ex.what());
    }
#else
    (void)env, (void)handle, (void)what, (void)name;
#endif
}

// An item's small picture, as colors for a bitmap; size receives its width and height. Null if it has none.
JNIEXPORT jintArray JNICALL Java_net_zoetrophy_krolmeister_NativeEngine_gameItemPicture(JNIEnv* env, jobject, jlong handle, jint item,
                                                                                    jintArray size) {
    auto* game = reinterpret_cast<GameHandle*>(handle);
    if (!game || game->watch) return nullptr;
    Surface picture;
    {
        std::lock_guard<std::mutex> lock(game->lock);
#if KROL_EMULATION
        picture = game->lua ? game->lua->modernItemPicture(item) : game->engine ? game->engine->itemPicture(int16_t(item)) : Surface();
#else
        (void)item;
#endif
    }
    if (picture.width <= 0 || picture.height <= 0 || !size || env->GetArrayLength(size) < 2) return nullptr;
    std::vector<jint> colors(picture.pixels.size());
    for (size_t i = 0; i < colors.size(); ++i) {
        const uint32_t p = picture.pixels[i];  // red lowest; a bitmap wants blue lowest
        colors[i] = jint(0xFF000000u | ((p & 0xFF) << 16) | (p & 0xFF00) | ((p >> 16) & 0xFF));
    }
    const jint dims[2] = {picture.width, picture.height};
    env->SetIntArrayRegion(size, 0, 2, dims);
    jintArray out = env->NewIntArray(jsize(colors.size()));
    if (out) env->SetIntArrayRegion(out, 0, jsize(colors.size()), colors.data());
    return out;
}

// A part of the scene picture as it was last drawn, as bitmap colors: the area is in the scene picture's own measure,
// and size receives the left, top, width and height of what is given (the area kept within the picture). From the
// copy each frame keeps (keepShown), so the screen's thread asks it without waiting on a frame of the game.
JNIEXPORT jintArray JNICALL Java_net_zoetrophy_krolmeister_NativeEngine_gameSceneArea(JNIEnv* env, jobject, jlong handle, jint left, jint top,
                                                                                    jint right, jint bottom, jintArray size) {
    auto* game = reinterpret_cast<GameHandle*>(handle);
    if (!game || game->watch || !size || env->GetArrayLength(size) < 4) return nullptr;
    std::vector<jint> colors;
    Rect area;
    {
        std::lock_guard<std::mutex> lock(game->shownLock);
        if (!game->shownKept) return nullptr;
        const Surface& shown = game->shown;
        area = Rect{left, top, right, bottom}.clipped(shown.bounds());
        if (area.empty()) return nullptr;
        colors.resize(size_t(area.width()) * size_t(area.height()));
        for (int32_t y = 0; y < area.height(); ++y) {
            for (int32_t x = 0; x < area.width(); ++x) {
                const uint32_t p = shown.pixels[size_t(area.top + y) * shown.width + size_t(area.left + x)];
                colors[size_t(y) * area.width() + x] = jint(0xFF000000u | ((p & 0xFF) << 16) | (p & 0xFF00) | ((p >> 16) & 0xFF));
            }
        }
    }
    const jint dims[4] = {area.left, area.top, area.width(), area.height()};
    env->SetIntArrayRegion(size, 0, 4, dims);
    jintArray out = env->NewIntArray(jsize(colors.size()));
    if (out) env->SetIntArrayRegion(out, 0, jsize(colors.size()), colors.data());
    return out;
}

// The key of the unrecognized content of the package behind fd (which is taken), client::unrecognizedContent; empty
// for none or a package that cannot be read.
JNIEXPORT jstring JNICALL Java_net_zoetrophy_krolmeister_NativeEngine_unrecognizedContent(JNIEnv* env, jobject, jint fd) {
    std::string key;
    try {
        key = client::unrecognizedContent(std::make_shared<GamePackage>(openFileDescriptor(fd, true)));
    } catch (const std::exception&) {
    }
    return env->NewStringUTF(key.c_str());
}

// The key of the next game's unrecognized content the player chose to open anyway; empty for none.
JNIEXPORT void JNICALL Java_net_zoetrophy_krolmeister_NativeEngine_openAnywaySetting(JNIEnv* env, jobject, jstring key) {
    openAnyway.clear();
    if (!key) return;
    if (const char* chars = env->GetStringUTFChars(key, nullptr)) {
        openAnyway = chars;
        env->ReleaseStringUTFChars(key, chars);
    }
}

// The kind of game the package behind fd (which is taken) holds: 0 one whose logic is in its data chunks (or a package
// that cannot be read), 1 one whose logic is in Lua scripts, 2 a NEO game.
JNIEXPORT jint JNICALL Java_net_zoetrophy_krolmeister_NativeEngine_gameKind(JNIEnv*, jobject, jint fd) {
    try {
        GamePackage package(openFileDescriptor(fd, true));
#if KROL_NEO
        if (neo::isNeoPackage(package)) return 2;
#endif
#if KROL_EMULATION
        return lua::LuaGame::isLuaGame(package) ? 1 : 0;
#endif
    } catch (const std::exception&) {
    }
    return 0;
}

// The width and height of the game's screen.
JNIEXPORT jintArray JNICALL Java_net_zoetrophy_krolmeister_NativeEngine_gameSize(JNIEnv* env, jobject, jlong handle) {
    auto* game = reinterpret_cast<GameHandle*>(handle);
    if (!game) return nullptr;
    jint dims[2];
    {
        std::lock_guard<std::mutex> lock(game->lock);
        dims[0] = game->screen().width;
        dims[1] = game->screen().height;
    }
    jintArray out = env->NewIntArray(2);
    if (out) env->SetIntArrayRegion(out, 0, 2, dims);
    return out;
}

// Gives a Lua game, or one of games V01 and 16 to 18 (their interface's texts and captions, V01's launcher),
// the typefaces that stand in for the ones it names (see core/src/game/fonts.h), from the app's own files. Does
// nothing for other games.
JNIEXPORT void JNICALL Java_net_zoetrophy_krolmeister_NativeEngine_gameFonts(JNIEnv* env, jobject, jlong handle, jobject assets) {
    auto* game = reinterpret_cast<GameHandle*>(handle);
    if (!game || !assets) return;
#if KROL_EMULATION
    if (!game->other() && !(game->engine && game->engine->wantsTypefaces())) return;
#endif
    AAssetManager* manager = AAssetManager_fromJava(env, assets);
    if (!manager) return;
    for (const lua::StandInFont& face : lua::kStandInFonts) {
        AAsset* asset = AAssetManager_open(manager, face.file, AASSET_MODE_BUFFER);
        if (!asset) {
            __android_log_print(ANDROID_LOG_WARN, "krolmeister", "typeface %s is not in the app", face.file);
            continue;
        }
        Bytes bytes(size_t(AAsset_getLength(asset)));
        const int got = AAsset_read(asset, bytes.data(), bytes.size());
        AAsset_close(asset);
        if (got != int(bytes.size())) continue;
        std::lock_guard<std::mutex> lock(game->lock);
#if KROL_NEO
        if (game->neo) {
            game->neo->setFont(face.kind, std::move(bytes));
            continue;
        }
#endif
#if KROL_EMULATION
        if (game->lua) game->lua->setFont(face.kind, std::move(bytes));
        else game->engine->setFont(face.kind, std::move(bytes));
#endif
    }
}

// A test aid: takes ownership of fd, begins a new game with no sound and no saved games, and has the
// automatic player play it for the seconds given (and no more than the tries given, if not 0),
// writing what it found into the folder when it stops. Returns a handle for watchFrame and stopGame.
JNIEXPORT jlong JNICALL Java_net_zoetrophy_krolmeister_NativeEngine_startWatch(JNIEnv* env, jobject, jint fd, jint seed,
                                                                              jint seconds, jint tries, jstring folder) {
#if !KROL_EMULATION
    // (The automatic player plays the games whose logic is in their data chunks: none in this flavor.)
    (void)seed, (void)seconds, (void)tries, (void)folder;
    ::close(fd);
    throwJava(env, "This edition of Krolmeister has no automatic player.");
    return 0;
#else
    try {
        auto game = std::make_unique<GameHandle>();
        game->engine = std::make_unique<Engine>(std::make_shared<GamePackage>(openFileDescriptor(fd, true)));
        game->engine->start();
        const char* chars = env->GetStringUTFChars(folder, nullptr);
        const std::string where = chars ? chars : "";
        if (chars) env->ReleaseStringUTFChars(folder, chars);
        game->watch = std::make_unique<Watch>();
        GameHandle* raw = game.release();
        raw->watch->thread = std::thread(watchRun, raw, uint32_t(seed), uint32_t(seconds), uint32_t(tries), where);
        return reinterpret_cast<jlong>(raw);
    } catch (const std::exception& ex) {
        throwJava(env, ex.what());
    }
    return 0;
#endif
}

// Draws the automatic player's latest picture onto the surface and returns its line of numbers, with
// "done|" before them once the run has ended.
JNIEXPORT jstring JNICALL Java_net_zoetrophy_krolmeister_NativeEngine_watchFrame(JNIEnv* env, jobject, jlong handle, jobject surface) {
    auto* game = reinterpret_cast<GameHandle*>(handle);
    if (!game || !game->watch) return nullptr;
    Watch& watch = *game->watch;
    std::lock_guard<std::mutex> lock(watch.lock);
    const std::string status = (watch.done ? "done|" : "") + watch.status;
    ANativeWindow* window = surface && watch.picture.width > 0 ? ANativeWindow_fromSurface(env, surface) : nullptr;
    if (window) {
        const Surface& screen = watch.picture;
        ANativeWindow_setBuffersGeometry(window, screen.width, screen.height, WINDOW_FORMAT_RGBX_8888);
        ANativeWindow_Buffer buffer;
        if (ANativeWindow_lock(window, &buffer, nullptr) == 0) {
            const int32_t rows = std::min(buffer.height, screen.height);
            const int32_t columns = std::min(buffer.width, screen.width);
            for (int32_t y = 0; y < rows; ++y) {
                std::memcpy(static_cast<uint8_t*>(buffer.bits) + size_t(y) * buffer.stride * 4,
                            &screen.pixels[size_t(y) * screen.width], size_t(columns) * 4);
            }
            ANativeWindow_unlockAndPost(window);
        }
        ANativeWindow_release(window);
    }
    return env->NewStringUTF(status.c_str());
}

}  // extern "C"
