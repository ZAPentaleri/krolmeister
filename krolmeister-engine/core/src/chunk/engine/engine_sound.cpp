// Part of the Krolmeister Project (2019-2026).

#include "engine_internal.h"

#include <tuple>
#include <fstream>
#include <sstream>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "../../base/game_features.h"
#include "../records/records.h"

namespace krol::game {

// ── playing sounds ───────────────────────────────────────────────────────

void Engine::playSound(const std::string& name, int channel, uint32_t loops, uint32_t volume) {
    if (name.empty() || lowerAscii(name) == "no sound") return;
    // (Games 3 to 7: a load first unloads the channel's sound, which takes it off the count
    // of 3-D channels; the new sound's load sets its 3-D mode anew (see placeSound3D).)
    placed3D_.erase(channel);
    // (Game 17: the sound loader reads the file's first 30 bytes and takes it only with the
    // HIS mark, version 2 and a 0 after it; otherwise the load fails, unheard. A data size (at 24) below 0 fails it
    // too, and with DebugOutput on gives the error routine's warning, its words with the file's name and no module.
    // The original names the file by its whole path in the game's folder; Krolmeister by the sound's name and the
    // extension. The channel is let go first in every case.)
    if (has(Feature::soundFileHeadTest) && lowerAscii(name) != "silence") {
        const Bytes head = resources_.soundHead(name, 30);
        if (!head.empty()) {
            const bool marked = head.size() == 30 && std::memcmp(head.data(), "HIS\0", 4) == 0 && le16(&head[4]) == 2 &&
                                le16(&head[6]) == 0;
            if (!marked || int32_t(le32(&head[24])) < 0) {
                log("sound " + name + " is refused by the sound loader's header check");
                if (marked && debugOutput_) {
                    programWarning(fillForm(placedText("program-error", "his_invalid"), {}, {name + ".his"}), "");
                }
                mixer_.stop(channel);
                return;
            }
        }
    }
    std::shared_ptr<const Sound> sound;
    try {
        sound = resources_.sound(name);
    } catch (const Error& ex) {
        log("sound " + name + " could not be decoded: " + ex.what());
    }
    // (Game 15: channel 17's sound stays loaded after it ends, until another load into it (a
    // failed one, or "silence", lets it go), a stop-sound record naming 17, or the sound system's close; see
    // lastRemark_.)
    if (has(Feature::lastRemarkKept) && channel == kCannotChannel) lastRemark_ = sound && lowerAscii(name) != "silence" ? name : std::string();
    if (!sound) {
        log("sound " + name + " is not in the package");
        // (Games 3 to 9: the sound loader cannot open a file that is not
        // there and shows its message (the original's form, from the package: the channel, the file and the sound
        // system's error for it) in the framework's message box of OK alone, in every case: its caption the
        // application's title, its mark the exclamation mark the framework gives such a box. The sound is not loaded
        // nor played, and the game goes on once the box is closed. The original names the file by its whole path in the
        // installation's sound folder; Krolmeister by the sound's name and the extension.)
        const std::string form = placedText("sound", "load_error");
        if (has(Feature::soundLoadErrorBox) && !resources_.hasSound(name) && !form.empty()) {
            const std::string text = fillForm(form, {uint32_t(channel)}, {name + ".his", placedText("sound", "open_error")});
            log("the sound loader's box: " + text);
            showProgramBox(text, placedText("conditions", "caption"), BoxShower::Mark::Warning, true);
        }
        // (Games 1 and 2: their sound loader shows the sound shell's open
        // error alone (from the package) in the same box, in every case, and goes on unplayed; the scene summary's
        // sound reaches it as every other play does, unless it is the "no sound" name.)
        const std::string openError = placedText("sound", "open_error");
        if (has(Feature::soundOpenErrorBox) && !resources_.hasSound(name) && !openError.empty()) {
            log("the sound loader's box: " + openError);
            std::string caption = placedText("conditions", "caption");
            if (caption.empty()) caption = placedText("scene-stack", "caption");
            showProgramBox(openError, caption, BoxShower::Mark::Warning, true);
        }
        mixer_.stop(channel);
        return;
    }
    mixer_.play(channel, std::move(sound), bufferLoops(loops), volume);
    channelSound_[channel] = name;
    channelVolume_[channel] = volume;
    panAnchors_.erase(channel);  // (game V01: every other play marks its channel centered; see anchorSoundPan)
    if (mixer_.law() == Mixer::kBuffer) {
        log("sound " + name + " on channel " + std::to_string(channel) + ", volume " + std::to_string(volume) +
            ", loops " + std::to_string(loops) + ": buffer volume " + std::to_string(mixer_.bufferVolumeMb(channel)));
    }
    if (mixer_.law() == Mixer::kSos || mixer_.law() == Mixer::kDws) {
        const std::array<int32_t, 2> sides = mixer_.sideVolumes(channel);
        log("sound " + name + " on channel " + std::to_string(channel) + ", volume " + std::to_string(volume) +
            ": library volumes " + std::to_string(sides[0]) + " " + std::to_string(sides[1]));
    }
}

// (Games 3 to 18: their sound layer plays a buffer looping
// for loops 0 (with the play mode's bit 1 or 0x100 in 3 to 16; otherwise the end of a play starts it again, see
// placeSound3D), and any other number of loops once, without the looping flag.)
uint32_t Engine::bufferLoops(uint32_t loops) const {
    return mixer_.law() == Mixer::kBuffer && loops > 1 ? 1 : loops;
}

// (Games 1, 2 and V01: the games that mix through a sound library of their own, see setBufferLaw; read from
// the game's layouts, so a client can tell before the game runs.)
bool Engine::soundLibraryGame(const GamePackage& package) {
    std::string named;
    for (const auto& [name, value] : gameSwitches(package.manifest()).layouts) {
        if (name == "soundLaw") named = value;
    }
    const SoundLaw law = SoundLaw(Features::valueIndex(Layout::soundLaw, named));
    return law == SoundLaw::dwsLibrary || law == SoundLaw::sosLibrary;
}

bool Engine::soundLibraryGame() const { return mixer_.law() == Mixer::kSos || mixer_.law() == Mixer::kDws; }

void Engine::setLibraryAudio(bool original) {
    mixer_.setLibraryOriginal(original);
    log(std::string("audio quality: ") + (original ? "as the original (the library's 8 bits at 22,050 a second)" : "cleaner"));
}

// The volume law of the games' sound layer, by engine family (see Mixer::BufferLaw): games 3 to 11 (games 3 to
// 11), game 12, games 13 and 14, game 15, games 16 to 18. A channel in no kind's list takes the fourth kind's
// volume: games 3 to 11 copy the voice volume into it once as the game starts (set at the first tick, see
// stepSound3D), games 12 to 15 never set it (static memory, 0, so such a channel sounds at the floor), games 16 to 18
// set it with the voice volume at every change.
bool Engine::setBufferLaw() {
    const SoundLaw soundLaw = form<SoundLaw>(Layout::soundLaw);
    if (soundLaw == SoundLaw::dwsLibrary || soundLaw == SoundLaw::sosLibrary) {
        // (Games 1 and 2, game V01: the sound libraries they ship, see Mixer::kSos and kDws; V01's most a side may
        // be is its set-up file's MaxSoundVolume, 512 when it names none.)
        int32_t most = 0x200;
        for (const std::string& path : package_->list("config")) {
            if (path.size() < 4 || lowerAscii(path.substr(path.size() - 4)) != ".ini") continue;
            const Bytes bytes = package_->open(path)->readAll();
            std::istringstream lines(std::string(bytes.begin(), bytes.end()));
            std::string line;
            while (std::getline(lines, line)) {
                if (line.rfind("MaxSoundVolume=", 0) == 0) most = int32_t(uint16_t(std::atoi(line.c_str() + 15)));
            }
        }
        mixer_.setLibraryLaw(soundLaw == SoundLaw::dwsLibrary ? Mixer::kDws : Mixer::kSos, most);
        // (The films' own sound, channels 99 and 100, keeps the law it had, as for games 3 to 18.)
        mixer_.setChannelLaw(99, Mixer::kWhole);
        mixer_.setChannelLaw(100, Mixer::kWhole);
        return true;
    }
    if (soundLaw == SoundLaw::none) return false;
    Mixer::BufferLaw law;
    // (Games 3 to 11 take the description's volume word over 100 as it is; 12 to 18 hold it to 0..1.)
    law.holdVolume = !isAnyOf(soundLaw, {SoundLaw::none, SoundLaw::dwsLibrary, SoundLaw::sosLibrary, SoundLaw::volumeAsGiven});
    if (soundLaw == SoundLaw::singleHundredthShare) {
        law.share = Mixer::BufferLaw::kTimesSingleHundredth;
        law.noKindVolume = 0;
    } else if (soundLaw == SoundLaw::hundredthShare || soundLaw == SoundLaw::hundredthShareFilmVolume) {
        law.share = Mixer::BufferLaw::kTimesHundredth;
        law.scale = 2857.142857142857;
        law.noKindVolume = 0;
    } else if (soundLaw == SoundLaw::plainShareFilmVolume) {
        law.scale = 2857.142857142857;
        law.noKindVolume = 0;
    } else if (soundLaw == SoundLaw::singlePrecision) {
        law.scale = law.span = 5000;
        // (Games 16 to 18 make their Direct3D 9 device without keeping the processor's precision, which Direct3D then
        // sets to single.)
        law.single = true;
    }
    mixer_.setBufferLaw(law);
    // (The films' own sound, channels 99 and 100: Bink's track, see filmTrackWord.)
    mixer_.setChannelLaw(99, Mixer::kBinkTrack);
    mixer_.setChannelLaw(100, Mixer::kBinkTrack);
    mixer_.setChannelLaw(kPuzzleFilmChannel, Mixer::kBinkTrack);
    return true;
}

// A film's sound track in games 7 to 18 (games 3 to 6 have no film with a
// track): games 7 to 13 never set a track's volume, so Bink plays it at the word it opens with, 32767, whatever the
// player's volumes. Games 14 to 18 set it as the film starts, to ftol(v x 32768), v the record's volume taken as it is
// read: its byte, at most 100, as a share (game 14: times 0.01; 15 to 18: over 100.0) times the effects volume as a
// single share, or 100.0 for a film without a volume byte; the film volume record sets the word again from its byte's
// share alone. Games 16 to 18 work to single precision (see setBufferLaw).
int32_t Engine::filmTrackWord(uint8_t volume, bool given) const {
    const SoundLaw soundLaw = form<SoundLaw>(Layout::soundLaw);
    if (isAnyOf(soundLaw, {SoundLaw::none, SoundLaw::dwsLibrary, SoundLaw::sosLibrary})) return -1;
    if (!isAnyOf(soundLaw, {SoundLaw::hundredthShareFilmVolume, SoundLaw::plainShareFilmVolume, SoundLaw::singlePrecision})) return 0x7FFF;
    if (!given) return int32_t(100.0 * 32768);
    const uint32_t k = mixer_.kindVolume(Mixer::kEffects);
    const uint32_t b = std::min<uint32_t>(volume, 100);
    double v;
    if (soundLaw == SoundLaw::hundredthShareFilmVolume) v = double(b) * 0.01 * double(float(double(k) * 0.01));
    else if (soundLaw == SoundLaw::plainShareFilmVolume) v = double(b) / 100.0 * double(float(double(k) / 100.0));
    else v = double(float(float(double(b) / 100.0) * float(double(k) / 100.0)));
    return int32_t(v * 32768);
}

int32_t Engine::filmVolumeWord(uint8_t volume) const {
    const SoundLaw soundLaw = form<SoundLaw>(Layout::soundLaw);
    if (isAnyOf(soundLaw, {SoundLaw::none, SoundLaw::dwsLibrary, SoundLaw::sosLibrary})) return -1;
    if (!isAnyOf(soundLaw, {SoundLaw::hundredthShareFilmVolume, SoundLaw::plainShareFilmVolume, SoundLaw::singlePrecision})) return 0x7FFF;
    const double v = soundLaw == SoundLaw::hundredthShareFilmVolume ? double(volume) * 0.01
                     : soundLaw == SoundLaw::plainShareFilmVolume   ? double(volume) / 100.0
                                                                    : double(float(double(volume) / 100.0));
    return int32_t(v * 32768);
}

void Engine::playFilmTrack(int channel, std::shared_ptr<const Sound> sound, uint32_t volume, int32_t word) {
    const bool track = sound != nullptr;
    mixer_.play(channel, std::move(sound), 1, volume);
    if (track) setFilmTrack(channel, volume, word);
}

void Engine::setFilmTrack(int channel, uint32_t volume, int32_t word) {
    mixer_.setVolume(channel, volume);
    if (word < 0) return;
    mixer_.setTrackWord(channel, word);
    log("film track on channel " + std::to_string(channel) + ", word " + std::to_string(word) + ": track volume " +
        std::to_string(mixer_.trackVolumeMb(channel)));
}

// A puzzle's own film's track (games 13, 14 and 17): the puzzles
// open their films through the game's film manager, whose player gives Bink no track choice, and they never set
// a volume, so Bink plays the film's first track at the word it opens a track with, 32767, whatever the player's
// volumes; the track is started as the puzzle plays the film (the player's play steps Bink frame by frame from then
// on), and goes with the film when the scene is left. A film opened ahead of its play is silent until it: the Bink
// libraries decode a track's sound only as a frame is done, which the player does only while it plays. Game 17's
// one such puzzle is the skee ball (its return film, played as the record is read and at each press of the button);
// game 17's other puzzles that name films, and game 16's, open none of their own (film records and scenes show them).
void Engine::playPuzzleFilmTrack(const std::string& film) {
    if (!has(Feature::puzzleFilmTrack)) return;
    playFilmTrack(kPuzzleFilmChannel, resources_.videoSound(film), 100, 0x7FFF);
    onSceneLeft([this] { mixer_.stop(kPuzzleFilmChannel); });
}

// ── the pan of a sound anchored to a frame (game V01) ─────────────────
// The channel is marked as panned to the anchor frame and its pan is
// set at once; then at each frame change, while the sound plays, again. The pan (0 to 65535, 32768 centered) by the
// scene summary's turn in degrees: 180, from the frame's distance d to the anchor and the summary's pan step, 32768
// less (the frame at or past the anchor) or more (before it) step x d x 364; 360, d the frames from the anchor round
// the film (the frame count added when below it) against the film's quarters (i x count / 4, cut): falling from the
// middle to 0 over the first, rising back to the middle over the second, on to 65535 over the third and back to the
// middle over the fourth, each by d's part of a quarter times 32767; any other turn centered; cut to 0 to 65535. The
// channel's two volumes are then sent as they are, except that below the middle the second (the right side's) becomes
// the first times pan / 32768 and above it the first (the left side's) becomes the second times (65535 - pan) / 32767;
// the sound library mixes the first into the left of each stereo frame and the second into the right (every sound
// panned here has two equal volumes).
void Engine::anchorSoundPan(int channel, uint16_t anchorFrame) {
    panAnchors_[channel] = anchorFrame;
    setAnchoredPan(channel, anchorFrame);
}

void Engine::stepAnchoredPans() {
    if (panAnchors_.empty() || int64_t(current_.frame) == panLastFrame_) return;
    panLastFrame_ = int64_t(current_.frame);
    for (auto it = panAnchors_.begin(); it != panAnchors_.end();) {
        if (!mixer_.playing(it->first)) {
            it = panAnchors_.erase(it);
            continue;
        }
        setAnchoredPan(it->first, it->second);
        ++it;
    }
}

void Engine::setAnchoredPan(int channel, uint16_t anchor) {
    const int32_t frame = int32_t(int16_t(current_.frame));
    int32_t pan = 0x8000;
    if (panDegrees_ == 180) {
        const int32_t d = int16_t(frame >= int32_t(anchor) ? frame - int32_t(anchor) : int32_t(anchor) - frame);
        const int32_t move = int32_t(int64_t(panStep_) * d * 364);
        pan = frame >= int32_t(anchor) ? 0x8000 - move : 0x8000 + move;
    } else if (panDegrees_ == 360) {
        int32_t d = int16_t(frame - int32_t(anchor));
        if (d < 0) d = int16_t(d + panFrameCount_);
        std::array<int32_t, 4> q{};
        for (int i = 0; i < 4; ++i) q[size_t(i)] = int16_t(int32_t(float(i) * float(double(panFrameCount_) / 4.0)));
        const double quarter = double(q[1]);
        const auto part = [&](int32_t from) { return quarter != 0 ? double(d - from) / quarter * 32767.0 : 0.0; };
        if (q[0] <= d && d < q[1]) pan = 0x8000 - int32_t(part(0));
        else if (q[1] <= d && d < q[2]) pan = int32_t(part(q[1]));
        else if (q[2] <= d && d < q[3]) pan = int32_t(part(q[2]) + 32768.0);
        else if (q[3] <= d) pan = int32_t(65535.0 - part(q[3]));
    }
    pan = std::clamp(pan, 0, 0xFFFF);
    const double left = pan > 0x8000 ? double(65535 - pan) / 32767.0 : 1.0;
    const double right = pan < 0x8000 ? double(pan) / 32768.0 : 1.0;
    mixer_.setPan(channel, left, right);
}

// ── positional sound (games 3 to 15) ────────────────────────────────────
// The same sound layer in games 3 to 15:
// DirectSound's 3-D layer, its listener made with the distance, Doppler and rolloff factors at 1. Each scene load sets
// the listener: its position and the degrees a frame of the view turns it from the scene summary (games 3 to 6: the
// word at 138 and three numbers at 140, 144, 148; from game 7 the game's own 18 and the origin), and its direction
// from the scene change's three numbers (from game 7 all 0 becomes straight ahead, 0 0 1), faced at the change's
// frame; the facing is sent as the listener's front (its top straight up) and, as the games do, as its velocity
// too, through the layer's velocity setter, which doubles what it is given (every velocity the layer sends, the
// listener's and the sounds', is twice the vector it is handed). At each change of the view's frame, while a 3-D sound
// is loaded on any channel, the direction is turned round the vertical by the frames from that frame times the degrees
// (360 less that when the frame is past it), as Direct3D's turn about y. (Games 3 to 7 count a channel
// from its 3-D load until its sound is unloaded, by another load there, a stop record of type 155 or a game won or
// lost; a sound played to its end or stopped by type 154 or by a scene entry stays loaded and counted.)
// A sound's load sets its channel's 3-D mode from its play mode (the description's word after the source): 3, 7,
// 0x100 and above with that bit, or any with 0x20, normal 3-D with the block's near and far distances; any other mode
// 3-D off, heard flat. Then, as games 3 and 7 place it (4 and 5 share game 3's engine), each time sending
// the place as the position and, doubled, as the velocity:
// - any mode with 0x20: a place drawn in the block's box, each axis from its first number up by the C library's
//   random number modulo the side times 100 (cut), over 100 (the first number alone for a side under 1/100); and again
//   each time the sound plays to its end (below);
// - 3: the block's position;
// - 7: the anchor (a frame and a distance) straight ahead at that distance when the frame is the one the listener
//   faces its base direction at, else turned about y by the frames between times the listener's degrees (360 less that
//   when the frame is past it), as the listener is; only the frame-anchored sound (record type 152 of games 3 to 12,
//   which no game's data has) sets the anchor, so another 0x7 sound loads at the origin, as the channel's anchor is 0
//   and 0;
// - 0x100: the line's first end, then each step time one step of (second end - first end) / steps along it;
// - 0x500: a place drawn in the box, then a second drawn until it is at least half the box's diagonal away, and each
//   step time one step of (second - first) / steps toward it;
// - 0x300: the turning start point (steps held to 360), then each step time turned round the block's axis by
//   360 / steps degrees more (Direct3D's turn about x, y or z; another axis number leaves the channel's matrix as its
//   last turn left it, all 0 before any);
// - any other mode with 0x100: no place sent (the new buffer's own, the origin, standing still).
// A move or turn past its end (the steps taken, or past 360 degrees): with the description's loops 0, back to the
// line's first end (0x100), on to a new place drawn as at the start (0x500), or back to the turning start at angle 0
// (0x300); with any other loops, the sound is stopped there (its 3-D mark and count kept). Every mode with 0x100 is
// played looping, whatever its loops, until stopped; any other mode loops only with loops 0 and bit 1 (1, 3, 7). A
// sound that plays to its end (not stopped by the game): 0x20 draws a new place; then with loops 0 it plays again,
// at once, or with 0x10 after a wait drawn between the block's two waits (the first, if the second is not past it);
// a sound stopped by the game meanwhile does neither. The same end of a play holds for a flat sound (games 3 to
// 16): one with loops 0 and neither bit 1
// nor 0x100 plays again at once, or with 0x10 after the wait (kept here as a flat entry); only full sounds (games 3
// to 9) carry the waits, so in 10 to 16 the wait is 0 and the sound plays again at once.
// The step time is "past the next step" by the system clock in milliseconds, the next step being set from that clock.
// The volume: the buffer's own (Mixer::bufferVolumeMb, as for a flat sound), which DirectSound adds to the 3-D level
// before its mixer's steps (Mixer::place3D). Only full sounds (games 3 to 9) carry the block; the later engines'
// sounds and every other kind of sound load with play mode 1 or 2 and are heard flat. The model's rendering is
// Mixer::place3D.
bool Engine::positionalSound() const {
    return has(Feature::positionalSound);
}

namespace {
using Matrix3D = std::array<float, 16>;  // (row by row; a place is a row times it)

// Direct3D's turning matrix about x, y or z (0, 1, 2), as the games' helpers make it: the degrees times 0.017453292
// as a float, its sine and cosine as floats.
Matrix3D turnMatrix3D(int axis, float degrees) {
    Matrix3D m{};
    m[0] = m[5] = m[10] = m[15] = 1;
    const float a = float(double(degrees) * 0.017453292);
    const float c = float(std::cos(double(a))), s = float(std::sin(double(a)));
    if (axis == 0) m[5] = c, m[6] = s, m[9] = -s, m[10] = c;
    else if (axis == 1) m[0] = c, m[2] = -s, m[8] = s, m[10] = c;
    else m[0] = c, m[1] = s, m[4] = -s, m[5] = c;
    return m;
}

std::array<float, 3> turned3D(const Matrix3D& m, const std::array<float, 3>& v) {
    return {float(double(v[0]) * m[0] + double(v[1]) * m[4] + double(v[2]) * m[8] + double(m[12])),
            float(double(v[0]) * m[1] + double(v[1]) * m[5] + double(v[2]) * m[9] + double(m[13])),
            float(double(v[0]) * m[2] + double(v[1]) * m[6] + double(v[2]) * m[10] + double(m[14]))};
}

// The frames from the frame the listener faces its base direction at, in degrees, as the games work them out in
// 16-bit words.
int16_t frameAngle3D(int16_t frame, int16_t front, int16_t degrees) {
    if (frame > front) return int16_t(360 - int16_t(int16_t(frame - front) * degrees));
    return int16_t(int16_t(front - frame) * degrees);
}
}  // namespace

void Engine::startListener3D(const Bytes* ssum) {
    if (!positionalSound()) return;
    listenerFrontFrame3D_ = int16_t(next_.frame);
    listenerDegrees3D_ = 18;
    std::array<double, 3> position{};
    if (has(Feature::listenerFromSummary) && ssum && ssum->size() >= 152) {
        listenerDegrees3D_ = int16_t(le16(&(*ssum)[138]));
        for (size_t i = 0; i < 3; ++i) position[i] = double(int32_t(le32(&(*ssum)[140 + 4 * i])));
    }
    listenerBase3D_ = next_.facing;
    if (has(Feature::listenerFacesForward) && listenerBase3D_ == std::array<int32_t, 3>{0, 0, 0}) listenerBase3D_ = {0, 0, 1};
    turnListener3D(listenerFrontFrame3D_);
    listener3D_.position = position;
    listenerFrame3D_ = 10000;  // (the load's mark: the first frame shown is a change)
}

void Engine::turnListener3D(int32_t frame) {
    std::array<float, 3> front{float(listenerBase3D_[0]), float(listenerBase3D_[1]), float(listenerBase3D_[2])};
    if (int16_t(frame) != listenerFrontFrame3D_) {
        const int16_t angle = frameAngle3D(int16_t(frame), listenerFrontFrame3D_, listenerDegrees3D_);
        front = turned3D(turnMatrix3D(1, float(angle)), front);
    }
    // (A front of no length is refused by DirectSound, the facing staying as it was; the
    // velocity is set all the same, doubled by the layer's setter.)
    const std::array<double, 3> f{double(front[0]), double(front[1]), double(front[2])};
    if (f != std::array<double, 3>{0, 0, 0}) listener3D_.front = f;
    listener3D_.velocity = {double(front[0] + front[0]), double(front[1] + front[1]), double(front[2] + front[2])};
}

std::array<float, 3> Engine::randomPlace3D(const SoundPlace3D& place) {
    std::array<float, 3> out{};
    int32_t sides[3];
    for (size_t i = 0; i < 3; ++i) sides[i] = int32_t(double(place.box[2 * i + 1] - place.box[2 * i]) * 100.0);
    for (size_t i = 0; i < 3; ++i) {
        const int32_t from = place.box[2 * i];
        if (sides[i] == 0) {
            out[i] = float(from);
            continue;
        }
        // (The C library's rand: 0 to 32767.)
        const int32_t r = krol::UniformInt<int32_t>(0, 32767)(random_) % sides[i];
        out[i] = float(double(float(r)) / 100.0 + double(from));
    }
    return out;
}

// A 0x500 sound's next leg: (fresh) a first place drawn in the box; then a second drawn until it is at least half the
// box's diagonal away, and the step toward it. (A cap of a million draws stands in for the original's endless try,
// which no box of whole sides can need.)
void Engine::startMove3D(Placed3DSound& p, bool fresh) {
    if (fresh) p.at = randomPlace3D(p.place);
    std::array<float, 3> to{};
    for (int tries = 0; tries < 1000000; ++tries) {
        to = randomPlace3D(p.place);
        double sum = 0;
        for (size_t i = 0; i < 3; ++i) sum += (double(p.at[i]) - to[i]) * (double(p.at[i]) - to[i]);
        if (!(double(p.length) / 2.0 > double(float(std::sqrt(sum))))) break;
    }
    for (size_t i = 0; i < 3; ++i) p.step[i] = float(to[i] - p.at[i]) / float(p.place.steps);
    p.count = 0;
}

void Engine::sendPlace3D(Placed3DSound& p) {
    p.source.position = {double(p.at[0]), double(p.at[1]), double(p.at[2])};
    p.source.velocity = {double(p.at[0] + p.at[0]), double(p.at[1] + p.at[1]), double(p.at[2] + p.at[2])};
}

void Engine::placeSound3D(int channel, const SoundPlace3D& place) {
    if (!positionalSound() || !mixer_.playing(channel)) return;
    const uint16_t mode = place.playMode;
    if (!((mode & 0x20) || mode == 3 || mode == 7 || (mode & 0x100))) {
        // (A flat sound with loops 0 and neither bit 1 nor 0x100 is played once and, at its end, again: with 0x10
        // after the wait, kept as a flat entry; else at once, which the mixer's looping stands for.)
        if (place.loops == 0 && !(mode & 1) && (mode & 0x10)) {
            mixer_.setLoops(channel, 1);
            Placed3DSound flat;
            flat.place = place;
            flat.flat = true;
            placed3D_[channel] = flat;
        }
        return;
    }
    Placed3DSound p;
    p.place = place;
    // (A near or far distance of 0 or less is refused by DirectSound's setters: the
    // new buffer's defaults, 1 and 10^9, stay. Games 3 to 7 make every 3-D buffer with DirectSound's flag to mute it at
    // the far distance.)
    p.source.minDistance = place.minDistance > 0 ? double(place.minDistance) : 1.0;
    p.source.maxDistance = place.maxDistance > 0 ? double(place.maxDistance) : 1e9;
    p.source.muteAtMax = true;
    if (mode & 0x20) {
        p.at = randomPlace3D(place);
        sendPlace3D(p);
    }
    const uint64_t next = totalTimeMs_ + uint64_t(std::max(place.stepMs, 0));
    if (mode == 3) {
        p.at = {float(place.position[0]), float(place.position[1]), float(place.position[2])};
        sendPlace3D(p);
    } else if (mode == 7) {
        const float distance = float(place.anchorDistance);
        if (int32_t(place.anchorFrame) == int32_t(listenerFrontFrame3D_)) {
            p.at = {0, 0, distance};
        } else {
            const int16_t angle = frameAngle3D(place.anchorFrame, listenerFrontFrame3D_, listenerDegrees3D_);
            p.at = turned3D(turnMatrix3D(1, float(angle)), {0, 0, distance});
        }
        sendPlace3D(p);
    } else if (mode == 0x100) {
        const std::array<int32_t, 3> d{place.line[1] - place.line[0], place.line[3] - place.line[2],
                                       place.line[5] - place.line[4]};
        double sum = 0;
        for (size_t i = 0; i < 3; ++i) sum += double(float(d[i])) * float(d[i]);
        p.length = float(std::sqrt(sum));
        for (size_t i = 0; i < 3; ++i) p.step[i] = float(d[i]) / float(place.steps);
        p.count = 0;
        p.nextStepMs = next;
        p.at = {float(place.line[0]), float(place.line[2]), float(place.line[4])};
        sendPlace3D(p);
    } else if (mode == 0x500) {
        int32_t sum = 0;
        for (size_t i = 0; i < 3; ++i) sum += (place.box[2 * i + 1] - place.box[2 * i]) * (place.box[2 * i + 1] - place.box[2 * i]);
        p.length = float(std::sqrt(double(sum)));
        startMove3D(p, true);
        p.nextStepMs = next;
        sendPlace3D(p);
    } else if (mode == 0x300) {
        p.place.steps = std::min(place.steps, 360);
        p.stepDegrees = float(360.0 / double(float(p.place.steps)));
        p.angle = 0;
        p.nextStepMs = next;
        p.at = {float(place.turnStart[0]), float(place.turnStart[1]), float(place.turnStart[2])};
        sendPlace3D(p);
    }
    // (The play's looping, as the games' play routine asks it.)
    if (mode & 0x100) mixer_.setLoops(channel, 0);
    else if (place.loops == 0 && !(mode & 1)) mixer_.setLoops(channel, 1);
    placed3D_[channel] = p;
}

void Engine::unloadSound3D(int channel) {
    if (channel < 0) placed3D_.clear();
    else placed3D_.erase(channel);
}

void Engine::stepSound3D() {
    if (!positionalSound()) return;
    if (noKindVolume3D_ < 0) {
        // (Games 3 to 11: the fourth kind's volume, the voice volume copied once as the game starts; see setBufferLaw.)
        noKindVolume3D_ = int32_t(std::min<uint32_t>(mixer_.kindVolume(Mixer::kVoice), 100));
        if (isAnyOf(form<SoundLaw>(Layout::soundLaw), {SoundLaw::none, SoundLaw::dwsLibrary, SoundLaw::sosLibrary, SoundLaw::volumeAsGiven})) mixer_.setNoKindVolume(noKindVolume3D_);
    }
    const int64_t frame = int64_t(int16_t(current_.frame));
    if (frame != listenerFrame3D_) {
        const bool any3D = std::any_of(placed3D_.begin(), placed3D_.end(), [](const auto& c) { return !c.second.flat; });
        if (any3D) turnListener3D(int32_t(frame));
        listenerFrame3D_ = frame;
    }
    for (auto& [channel, p] : placed3D_) {
        // (A sound stopped by the game since its last start: no wait, no play again; see above.)
        if (p.waiting && mixer_.stopped(channel)) {
            p.waiting = false;
            p.waitSound.reset();
        }
        const uint16_t mode = p.place.playMode;
        const auto replay = [&](std::shared_ptr<const Sound> sound) {
            const auto volume = channelVolume_.find(channel);
            mixer_.play(channel, std::move(sound), 1, volume != channelVolume_.end() ? volume->second : 100);
        };
        bool moved = false;
        // (The sound played to its end: a new place for 0x20; with loops 0 it plays again, at once or after a wait.)
        if (std::shared_ptr<const Sound> ended = mixer_.takeEnded(channel)) {
            if (mode & 0x20) {
                p.at = randomPlace3D(p.place);
                sendPlace3D(p);
            }
            if (p.place.loops == 0) {
                if (mode & 0x10) {
                    const int32_t span = p.place.waitTo - p.place.waitFrom;
                    const int32_t wait =
                        span > 0 ? krol::UniformInt<int32_t>(0, 32767)(random_) % span + p.place.waitFrom : 0;
                    p.waiting = true;
                    p.dueMs = totalTimeMs_ + uint64_t(int64_t(wait) > 0 ? wait : 0);
                    p.waitSound = ended;
                } else {
                    replay(ended);
                }
            }
        }
        if (p.waiting) {
            if (totalTimeMs_ <= p.dueMs) continue;
            p.waiting = false;
            replay(std::move(p.waitSound));
        } else if (mixer_.playing(channel)) {
            if ((mode == 0x100 || mode == 0x500) && totalTimeMs_ > p.nextStepMs) {
                p.nextStepMs = totalTimeMs_ + uint64_t(std::max(p.place.stepMs, 0));
                if (double(p.count) + 1.0 < double(float(p.place.steps))) {
                    p.count += 1.0f;
                    for (size_t i = 0; i < 3; ++i) p.at[i] += p.step[i];
                    moved = true;
                } else if (p.place.loops == 0) {
                    if (mode == 0x100) p.at = {float(p.place.line[0]), float(p.place.line[2]), float(p.place.line[4])};
                    else startMove3D(p, false);
                    p.count = 0;
                    moved = true;
                } else {
                    mixer_.stop(channel);
                }
            } else if (mode == 0x300 && totalTimeMs_ > p.nextStepMs) {
                p.nextStepMs = totalTimeMs_ + uint64_t(std::max(p.place.stepMs, 0));
                const std::array<float, 3> start{float(p.place.turnStart[0]), float(p.place.turnStart[1]),
                                                 float(p.place.turnStart[2])};
                if (!(double(p.angle) + double(p.stepDegrees) > 360.0)) {
                    p.angle = p.angle + p.stepDegrees;
                    if (p.place.turnAxis <= 2) turnMatrix3D_[channel] = turnMatrix3D(p.place.turnAxis, p.angle);
                    const auto kept = turnMatrix3D_.find(channel);
                    p.at = turned3D(kept != turnMatrix3D_.end() ? kept->second : Matrix3D{}, start);
                    moved = true;
                } else if (p.place.loops == 0) {
                    p.at = start;
                    p.angle = 0;
                    moved = true;
                } else {
                    mixer_.stop(channel);
                }
            }
            if (moved) sendPlace3D(p);
        }
        if (p.flat || !mixer_.playing(channel)) continue;  // (played to its end or stopped: loaded still, unheard)
        // (The buffer's volume, as the games send it: see above.)
        const int32_t volumeMb = mixer_.bufferVolumeMb(channel);
        const Mixer::Placed3D r = Mixer::place3D(listener3D_, p.source, volumeMb);
        mixer_.setPlaced(channel, r.left, r.right);
        const uint32_t rate = mixer_.soundRate(channel);
        if (rate > 0) mixer_.setRate(channel, r.doppler ? Mixer::dopplerRate(rate, r.speed) : 0);
        const auto differs = [](double a, double b) { return std::abs(a - b) > 1e-6; };
        if (differs(r.left, p.logged.left) || differs(r.right, p.logged.right) || differs(r.pitch, p.logged.pitch)) {
            p.logged = r;
            char text[360];
            std::snprintf(text, sizeof text,
                          "positional sound: scene %u frame %d, channel %d at %.2f %.2f %.2f, listener at %.2f %.2f %.2f "
                          "facing %.2f %.2f %.2f: level %.0f, with volume %.0f, speakers %.0f %.0f, gain %.4f, left %.4f, "
                          "right %.4f, pitch %.5f",
                          unsigned(current_.scene), int(int16_t(current_.frame)), channel, p.source.position[0],
                          p.source.position[1], p.source.position[2], listener3D_.position[0], listener3D_.position[1],
                          listener3D_.position[2], listener3D_.front[0], listener3D_.front[1], listener3D_.front[2],
                          r.levelMb, r.totalMb, r.leftMb, r.rightMb, r.gain, r.left, r.right, r.pitch);
            log(text);
        }
    }
}

// Game V01, with its sound library: every sound description carries two volumes, which the
// channel's volume setting scales each by the sound kind's master volume and sends as the library's two volumes, the
// first mixed into the left of each stereo frame and the second into the right. Played here with both words, each side
// by the library's law (Mixer::kDws).
void Engine::playSoundSides(const std::string& name, int channel, uint32_t loops, uint16_t left, uint16_t right) {
    playSound(name, channel, loops, left);
    mixer_.setSides(channel, left, right);
    const std::array<int32_t, 2> sides = mixer_.sideVolumes(channel);
    log("sound " + name + " on channel " + std::to_string(channel) + ", sides " + std::to_string(left) + " " +
        std::to_string(right) + ": library volumes " + std::to_string(sides[0]) + " " + std::to_string(sides[1]));
}

}  // namespace krol::game
