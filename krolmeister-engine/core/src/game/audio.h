// Part of the Krolmeister Project (2019-2026).

// Sound mixing. The game thread starts and stops sounds on numbered channels;
// the platform's audio thread pulls mixed samples with mix().
#pragma once

#include <array>
#include <functional>
#include <map>
#include <mutex>
#include <set>

#include "../media/media.h"

namespace krol::game {

class Mixer {
public:
    // loops 0 means repeat until stopped. volume is 0 to 100.
    void play(int channel, std::shared_ptr<const Sound> sound, uint32_t loops, uint32_t volume);
    void stop(int channel);
    void stopAll();
    // Every channel below this number falls silent; those at or above it play on (the Lua games' film tracks).
    void stopBelow(int channel);
    // The sound on a channel moved to a point, in milliseconds from its start.
    void seekMs(int channel, int64_t ms);
    void setVolume(int channel, uint32_t volume);
    // The sound on a channel played at another rate, in samples a second (0: its own), as a sound buffer's frequency
    // is set; it holds until another sound starts there.
    void setRate(int channel, uint32_t rate);
    // The sound on a channel panned: its left and right sides each taken at a share of the channel's loudness (0 to 1,
    // 1 both: centered, as every sound starts); it holds until another sound starts there. The engine works out the
    // shares by its own pan law.
    void setPan(int channel, double left, double right);
    // The own rate of the sound on a channel, in samples a second (0 if nothing plays on it).
    uint32_t soundRate(int channel) const;
    // The sound on a channel played its loops anew (0: until stopped), counted from now.
    void setLoops(int channel, uint32_t loops);
    // A channel placed in space: its two sides' amplitudes as given (place3D's left and right, the channel's own
    // volume already in them), in place of its law and pan; it holds until another sound starts there.
    void setPlaced(int channel, double left, double right);
    // The sound that last played to its end on a channel (not stopped, not replaced), once; null if none since.
    std::shared_ptr<const Sound> takeEnded(int channel);

    // DirectSound's 3-D sound model rendered on two speakers (games 3 to 15 place sounds with it; see place3D). Units
    // are the game's own (the distance factor enters only the Doppler speed); the listener's facing is its front
    // and top.
    struct Listener3D {
        std::array<double, 3> position{}, velocity{}, front{0, 0, 1}, top{0, 1, 0};
        double distanceFactor = 1, rolloffFactor = 1, dopplerFactor = 1;
    };
    struct Source3D {
        std::array<double, 3> position{}, velocity{};
        double minDistance = 1, maxDistance = 1e9;
        bool muteAtMax = false;  // (the buffer made with DirectSound's mute-at-the-far-distance flag)
    };
    // What the model gives one sound: its two sides' amplitudes (the buffer's volume and every attenuation in them)
    // for setPlaced; the distance's amplitude gain; the 3-D level, the buffer's volume and the 3-D level together, and
    // each speaker's level, in hundredths of a decibel; the Doppler speed along the line (millimeters a second, held to
    // half the speed of sound; plus: apart) and the pitch it gives (see dopplerRate).
    struct Placed3D {
        double left = 1, right = 1, gain = 1, levelMb = 0, leftMb = 0, rightMb = 0, speed = 0, pitch = 1;
        bool doppler = false;  // (whether the Doppler speed was worked out: else the rate stays as it is)
        double totalMb = 0;
    };
    // volumeMb: the buffer's own volume in hundredths of a decibel (0 to -10000), added to the 3-D level before the
    // system mixer's steps.
    static Placed3D place3D(const Listener3D& listener, const Source3D& source, int32_t volumeMb = 0);
    // A sound's rate after the Doppler speed of place3D, as the system's DirectSound works it out (at least 100).
    static uint32_t dopplerRate(uint32_t rate, double speed);

    uint32_t volume(int channel) const;  // (0 if nothing plays on it)
    bool playing(int channel) const;
    // How far the sound on a channel has played, in milliseconds; -1 if nothing is playing there.
    int64_t positionMs(int channel) const;
    void setPaused(bool paused);
    // Sounds are of three kinds, each with a loudness of its own that the player sets
    // (0 to 100). A channel belongs to at most one kind; channels of no kind play in full.
    enum Kind { kVoice, kMusic, kEffects, kKinds };
    void setKind(int channel, Kind kind);
    // The kind a channel belongs to, kKinds for none.
    Kind kindOf(int channel) const;
    void setKindVolume(Kind kind, uint32_t volume);
    uint32_t kindVolume(Kind kind) const;
    // How a channel's loudness becomes its samples' gain. kWhole: the channel's loudness times its kind's, each and
    // their product in whole hundredths (cut), squared. The others take both as given (see setExactVolume): kSquared
    // their product squared, kLinear the product itself, kBink the product (at most 1) to the power 5/3, nothing at 0
    // or less (Bink's DirectSound volume curve), kDirectSound DirectSound's attenuation of the product x: nothing at 0
    // or less, full at 1 or more, else 10^(mB / 2000) with mB = trunc(5000 log10 x), nothing at -10000 or below.
    // kBuffer: the games' own sound layer over DirectSound (games 3 to 18), by the BufferLaw set with
    // setBufferLaw: the buffer's volume in hundredths of a decibel (bufferVolumeMb) through the system mixer's steps
    // (see place3D), as a flat sound is heard. kBinkTrack: a film's own sound track as the Bink library of games 7
    // to 18 plays it through DirectSound (see setTrackWord and trackMb), through the same system mixer's steps.
    // kSos (games 1 and 2) and kDws (game V01): the sound libraries those games ship, set with setLibraryLaw: the
    // game's side volumes from the channel's volume word and its kind's, then the library's mix of each sample at
    // them, into an output of 8 bits a sample (kSos in one channel, kDws in two); see audio.cpp.
    enum Law { kWhole, kSquared, kLinear, kBink, kDirectSound, kBuffer, kBinkTrack, kSos, kDws };
    void setLaw(Law law);  // (for every channel without a law of its own; kWhole until set)
    // (maxVolume: kDws's most a side may be, the set-up file's MaxSoundVolume. A channel in no kind's list takes the
    // voice volume as it is at the first play after this.)
    void setLibraryLaw(Law law, int32_t maxVolume = 0);
    // kSos, kDws: the audio quality setting (DD-032). Original (the default): the library's own
    // mix, as the libraries the games ship make it: 22,050 samples a second in calls of kLibraryCall samples (SOS: each
    // sound's place starts each call, and each loop, at its sample and a half, its step in 16.16, and the carried low
    // byte at 0), each sample held over the device's frames as a 22 kHz 8-bit stream plays. Not original: the same
    // law at the device's rate, each sound stepped over it (Krolmeister's cleaner mix).
    void setLibraryOriginal(bool original);
    bool libraryOriginal() const;
    static constexpr uint32_t kLibraryRate = 22050;
    static constexpr size_t kLibraryCall = 512;
    // kDws: a description's two volume words, the left's and the right's (a play takes the left's as its volume).
    void setSides(int channel, uint32_t left, uint32_t right);
    // The two side volumes kSos or kDws hands its library for the sound on a channel ({0, 0} if none plays).
    std::array<int32_t, 2> sideVolumes(int channel) const;
    // kSos, kDws: a kind's share as the game keeps it (a single, 0 to 1): from its word unless set here; a share set
    // holds until the kind's volume is set to a word other than `word`. A channel's own share (the set-up page's trial
    // sound while its slider moves) stands in for its kind's until set to -1.
    float kindShare(Kind kind) const;
    void setKindShare(Kind kind, float share, uint32_t word);
    void setChannelShare(int channel, float share);
    // How a family of the games works out a sound buffer's volume: the channel's volume and its kind's, each a word
    // of hundredths turned into a single-precision share by `share` (over 100.0; times 0.01 as a single; times 0.01)
    // and held to 0..1 (the channel's own only with `holdVolume`: its word is signed, and with 3 to 11's law a word
    // above 100 or below 0 is taken as it is), their product times `scale` less `span`, cut toward zero, at most 0 and,
    // at or below -span,
    // -span cut. A channel in no kind's list takes `noKindVolume` (0 to 100) as its kind's, or the voice volume as it
    // is when -1. With `single` the processor works to single precision (as Direct3D 9 sets it in games 16 to 18):
    // the product, its scaling and the span's subtraction are each rounded to a single, as is kBinkTrack's scaling.
    struct BufferLaw {
        enum Share { kOver100, kTimesSingleHundredth, kTimesHundredth } share = kOver100;
        double scale = 2857.142822265625, span = 2857.142857142857;
        int32_t noKindVolume = -1;
        bool holdVolume = true;
        bool single = false;
    };
    void setBufferLaw(const BufferLaw& law);  // (and the law kBuffer)
    void setNoKindVolume(int32_t volume);     // (the BufferLaw's noKindVolume)
    // The buffer volume of the sound on a channel by the BufferLaw, in hundredths of a decibel (0 if none plays).
    int32_t bufferVolumeMb(int channel) const;
    // A film track's Bink volume word (32768 full; the library holds it to at most 32767) on a kBinkTrack channel,
    // until the next play or setVolume; without one the word is the channel's volume x 32768 / 100.
    void setTrackWord(int channel, int32_t word);
    // The sound on a channel takes its own volume word's share over 100.0, held to 0..1, whatever the BufferLaw's
    // `share`, until the next play (game 12's frame-anchored sound).
    void setOwnShareOver100(int channel);
    // The Bink library's DirectSound volume for a track word, in hundredths of a decibel, in games 7 to 18 (their
    // binkw32.dll): 0 gives -10000; otherwise the word, at most 32767, times the single 1 / 32767, its log10 times the
    // single 3333.333, rounded to nearest (the low word of the 64-bit result: a negative word's undefined log gives 0),
    // at least -10000. `single`: the product and the last multiplication each rounded to a single.
    static int32_t trackMb(int32_t word, bool single);
    // The track volume of the sound on a channel (0 if none plays).
    int32_t trackVolumeMb(int channel) const;
    // True when the channel was stopped (stop, stopAll, stopBelow) since a sound last started there.
    bool stopped(int channel) const;
    Law law() const;
    void setChannelLaw(int channel, Law law);
    // A loudness kept as given, from 0 up (100 full; more is kept, as games 26 to 28's Sound:SetVolume keeps it) and
    // not cut to whole hundredths, for the laws other than kWhole (the whole hundredths, at most 100, are set with
    // it). setVolume and setKindVolume drop it.
    void setExactVolume(int channel, double volume);
    void setExactKindVolume(Kind kind, double volume);
    double exactKindVolume(Kind kind) const;
    // Holds every sound on a channel below this number where it is, silent, until the hold
    // is let go with 0. For the game's sounds while one of its screens is in front of it.
    void holdBelow(int channel);
    // A channel muted plays on unheard (game 16's Geiger counter can be muted while it ticks).
    void setMuted(int channel, bool muted);
    bool muted(int channel) const;
    // A channel paused keeps its sound where it is, silent, until resumed (game 16's interface pauses and resumes).
    void setChannelPaused(int channel, bool paused);
    bool channelPaused(int channel) const;

    // Writes frames of interleaved stereo at the given rate. Safe to call
    // from another thread.
    void mix(int16_t* out, size_t frames, uint32_t rate);

    // The game's timing never hangs on whether its sound is heard. A device (or a tool) pulls the mix with mix(), and
    // that is the mixer's clock; with no device to pull it (sound off, or no output to be had), the client sets the
    // game clock and the game's own ticks (Engine::tick, LuaGame::tick) call pass(): every sound plays on unheard at
    // its real length, mixed exactly as a device would mix it (kClockRate frames a second, in calls of kClockFrames),
    // so channels advance, sounds end and waits on them let go; mix() then gives silence and moves nothing. Off until
    // set (the tools pull the mix themselves; KROL_SOUND_OFF=1 sets it in krolrun and krollua).
    void setGameClock(bool on);
    bool gameClock() const;
    void pass(uint32_t ms);
    static constexpr uint32_t kClockRate = 44100;
    static constexpr size_t kClockFrames = 1024;
    // Unheard: mix() mixes and advances every sound as ever, then gives silence (the background setting's "sound
    // only": the game goes on, its sounds go on unheard).
    void setHeard(bool heard);
    bool heard() const;
    // Samples left out (for the test tools' replays, which hear nothing): mix() and pass() move every sound on exactly
    // as mixing would (each channel's place, loops, end and the libraries' calls) but make no samples, giving silence.
    void setSamplesLeftOut(bool on);
#ifdef KROL_TEST_TOOLS
    // (Test tools) The whole mixer as it stands, for a replay's checkpoint (testaids/checkpoints.h): every sound by the
    // name `nameOf` gives it; false if that names one "" (a sound it cannot name). restoreSnapshot puts such a state
    // back, `soundOf` giving each sound by its name; the samples-left-out setting stays as it is.
    bool snapshot(Bytes& out, const std::function<std::string(const Sound*)>& nameOf) const;
    void restoreSnapshot(const Bytes& in, const std::function<std::shared_ptr<const Sound>(const std::string&)>& soundOf);
#endif

private:
    struct Voice {
        std::shared_ptr<const Sound> sound;
        uint64_t position = 0;  // in source frames, 32.32 fixed point
        uint32_t loopsLeft = 0; // 0 = forever
        uint32_t volume = 100;
        double exact = -1;      // (the loudness as given, or -1: `volume`)
        uint32_t rate = 0;      // (samples a second it plays at, 0: the sound's own)
        double panLeft = 1, panRight = 1;  // (see setPan)
        bool placed = false;               // (see setPlaced: the pan's two sides are the whole gain)
        int32_t trackWord = -1;            // (see setTrackWord; -1: from `volume`)
        bool ownOver100 = false;           // (see setOwnShareOver100)
        int32_t right = -1;                // (kDws: the right side's volume word, see setSides; -1: as the left)
    };
    void mixHeld(int16_t* out, size_t frames, uint32_t rate);  // (mix's work, into zeroed frames; the mutex held)
    // (With samples left out: a voice moved on by that many frames as the mixing loop moves it, starting again at a
    // sample and a half on each loop when `restartAtHalf`; true when it played to its end.)
    static bool moveOn(Voice& v, uint64_t total, uint64_t step, size_t frames, bool restartAtHalf);
    bool samplesLeftOut_ = false;
    std::array<int32_t, 2> librarySides(int channel, const Voice& v) const;  // (kSos, kDws; the mutex held)
    bool mixLibrary(int channel, Voice& v, Law law, int32_t* sum, size_t frames, uint64_t step, uint64_t total,
                    bool asCalled = false);
    void libraryCall();  // (the original form's next call of the library, into libraryOut_; the mutex held)
    int32_t trackMbOf(const Voice& v) const;  // (the mutex held)
    double gainOf(int channel, const Voice& v) const;
    int32_t bufferMbOf(int channel, const Voice& v) const;  // (the mutex held)

    mutable std::mutex mutex_;
    std::map<int, Voice> voices_;
    bool paused_ = false;
    bool gameClock_ = false, heard_ = true;  // (see setGameClock, setHeard)
    uint64_t clockOwed_ = 0;                 // (pass: the thousandths of a frame carried over)
    std::vector<int16_t> clockOut_;          // (pass: the mix let go; the game's thread alone)
    int heldBelow_ = 0;
    std::map<int, Kind> kinds_;
    std::set<int> muted_, pausedChannels_;
    std::map<int, std::shared_ptr<const Sound>> ended_;  // (see takeEnded)
    uint32_t kindVolume_[kKinds] = {100, 100, 100};
    double kindExact_[kKinds] = {-1, -1, -1};
    Law law_ = kWhole;
    std::map<int, Law> channelLaws_;
    BufferLaw bufferLaw_;
    int32_t libraryMax_ = 0, libraryNoKind_ = -1;  // (see setLibraryLaw)
    // (see setLibraryOriginal: the last call's output, two 16-bit sides a sample, and the next device frame's place in
    // it, 32.32)
    bool libraryOriginal_ = true;
    std::vector<int16_t> libraryOut_;
    uint64_t libraryPhase_ = 0;
    float kindShare_[kKinds] = {-1, -1, -1};      // (see setKindShare; -1: from the word)
    uint32_t kindShareWord_[kKinds] = {0, 0, 0};
    std::map<int, float> channelShares_;          // (see setChannelShare)
    float shareOf(int channel, Law law) const;     // (the mutex held)
    // (see stopped: each channel's last start and last stop, counted in one series)
    uint64_t serial_ = 0;
    std::map<int, uint64_t> startedAt_, stoppedAt_;
};

}  // namespace krol::game
