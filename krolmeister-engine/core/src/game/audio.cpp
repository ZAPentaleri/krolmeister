// Part of the Krolmeister Project (2019-2026).

#include "audio.h"

#ifdef KROL_TEST_TOOLS
#include "../testaids/byte_io.h"
#endif

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace krol::game {

// ── channels ──

void Mixer::play(int channel, std::shared_ptr<const Sound> sound, uint32_t loops, uint32_t volume) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!sound || sound->samples.empty() || sound->channels == 0 || sound->sampleRate == 0) {
        voices_.erase(channel);
        return;
    }
    pausedChannels_.erase(channel);
    ended_.erase(channel);
    startedAt_[channel] = ++serial_;
    Voice v;
    v.sound = std::move(sound);
    v.loopsLeft = loops;
    v.volume = std::min<uint32_t>(volume, 100);
    // (The sound layer's law takes the description's volume word as it is, signed: see bufferMbOf.)
    if ((law_ == kBuffer || law_ == kSos || law_ == kDws) && volume <= 0xFFFF && (volume > 100)) {
        v.exact = double(int16_t(uint16_t(volume)));
    }
    // (Games 1 and 2 and game V01: a channel in no kind's list takes the voice volume as the game starts; see
    // setLibraryLaw.)
    if ((law_ == kSos || law_ == kDws) && libraryNoKind_ < 0) libraryNoKind_ = int32_t(kindVolume_[kVoice]);
    voices_[channel] = std::move(v);
}

void Mixer::stop(int channel) {
    std::lock_guard<std::mutex> lock(mutex_);
    voices_.erase(channel);
    pausedChannels_.erase(channel);
    ended_.erase(channel);
    stoppedAt_[channel] = ++serial_;
}

bool Mixer::stopped(int channel) const {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto stop = stoppedAt_.find(channel);
    const auto start = startedAt_.find(channel);
    return stop != stoppedAt_.end() && (start == startedAt_.end() || stop->second > start->second);
}

void Mixer::setChannelPaused(int channel, bool paused) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (paused && voices_.count(channel)) pausedChannels_.insert(channel);
    else if (!paused) pausedChannels_.erase(channel);
}

bool Mixer::channelPaused(int channel) const {
    std::lock_guard<std::mutex> lock(mutex_);
    return pausedChannels_.count(channel) != 0;
}

void Mixer::stopAll() {
    std::lock_guard<std::mutex> lock(mutex_);
    for (const auto& [channel, at] : startedAt_) stoppedAt_[channel] = ++serial_;
    voices_.clear();
    pausedChannels_.clear();
    ended_.clear();
}

void Mixer::stopBelow(int channel) {
    std::lock_guard<std::mutex> lock(mutex_);
    for (auto it = startedAt_.begin(); it != startedAt_.lower_bound(channel); ++it) stoppedAt_[it->first] = ++serial_;
    voices_.erase(voices_.begin(), voices_.lower_bound(channel));
    pausedChannels_.erase(pausedChannels_.begin(), pausedChannels_.lower_bound(channel));
    ended_.erase(ended_.begin(), ended_.lower_bound(channel));
}

void Mixer::seekMs(int channel, int64_t ms) {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto found = voices_.find(channel);
    if (found == voices_.end() || !found->second.sound || ms < 0) return;
    found->second.position = uint64_t(ms) * found->second.sound->sampleRate / 1000 << 32;
}

void Mixer::setVolume(int channel, uint32_t volume) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = voices_.find(channel);
    if (it != voices_.end()) {
        it->second.volume = std::min<uint32_t>(volume, 100);
        it->second.exact = -1;
        it->second.trackWord = -1;
    }
}

void Mixer::setRate(int channel, uint32_t rate) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = voices_.find(channel);
    if (it != voices_.end()) it->second.rate = rate;
}

void Mixer::setPan(int channel, double left, double right) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = voices_.find(channel);
    if (it == voices_.end()) return;
    it->second.panLeft = std::clamp(left, 0.0, 1.0);
    it->second.panRight = std::clamp(right, 0.0, 1.0);
}

void Mixer::setLoops(int channel, uint32_t loops) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = voices_.find(channel);
    if (it != voices_.end()) it->second.loopsLeft = loops;
}

void Mixer::setPlaced(int channel, double left, double right) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = voices_.find(channel);
    if (it == voices_.end()) return;
    it->second.placed = true;
    it->second.panLeft = std::clamp(left, 0.0, 1.0);
    it->second.panRight = std::clamp(right, 0.0, 1.0);
}

std::shared_ptr<const Sound> Mixer::takeEnded(int channel) {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto it = ended_.find(channel);
    if (it == ended_.end()) return nullptr;
    std::shared_ptr<const Sound> sound = std::move(it->second);
    ended_.erase(it);
    return sound;
}

uint32_t Mixer::soundRate(int channel) const {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto it = voices_.find(channel);
    return it != voices_.end() && it->second.sound ? it->second.sound->sampleRate : 0;
}

// ── 3-D placement ──

// DirectSound's 3-D model on stereo output, as the system's DirectSound does it in software without virtualization:
// - The source's place is taken in the listener's frame (front, right = top x front, the left-handed coordinates
//   DirectSound uses) in the game's own units; the distance factor does not enter the attenuation.
// - Distance: no attenuation up to the near distance; beyond it near / (near + rolloff x (d - near)), d held at the far
//   distance; at the far distance or past it a buffer made to mute there is silent (the games' buffers are). The 3-D
//   level is then 2000 log10 of that gain, cut to whole hundredths of a decibel, less 500 (5 dB).
// - Pan: the bearing atan2(right, front) in the horizontal plane, its power shared between the two speakers placed at
//   90 degrees left and right: at a bearing a short way a from the nearer-below speaker and b from the other, the
//   first takes 1 / (1 + t) and the second t / (1 + t), t = tan(a x 90 degrees / (a + b)); within 1e-5 of a speaker
//   all to it. A source nearer than 2.5 in that plane gives 0.5 + r / 5 of its power that way and the rest from the
//   opposite bearing; one at the listener half to each. Each speaker's level is 1000 log10 of its power, cut (-10000
//   for none).
// - The buffer's own volume and the 3-D level are added, and that sum and each speaker's level become amplitudes in the
//   system mixer's steps of ten hundredths of a decibel: cut after adding five, no lower than -9640, the step under
//   0 taken for 0 to -14, nothing below at -9640, each step's amplitude 65536 x 10^(step / 200) cut to a whole number,
//   0 and above full (65535), each over 65535; the sum's and the speaker's multiplied. A sum at -10000 or below mutes.
// - Doppler (when the Doppler factor is above 0 and either the listener or the source moves): the speed apart along
//   the line, (source position - listener position) . (source velocity - listener velocity) / distance, times the
//   distance factor, 1000 and the Doppler factor, held to +-179830; the rate times 359660 / (359660 + speed).
namespace {
float mixerAmplitude(int32_t mb) {
    if (mb >= 0) return float(0xffff) * (1.0f / 65535.0f);
    int32_t step = (mb + 5) / 10;
    step = step > -1 ? -1 : std::max(step, -964);
    return float(uint32_t(std::floor(65536.0 * std::pow(10.0, double(step) / 200.0)))) * (1.0f / 65535.0f);
}
}  // namespace

Mixer::Placed3D Mixer::place3D(const Listener3D& listener, const Source3D& source, int32_t volumeMb) {
    using V = std::array<double, 3>;
    const auto dot = [](const V& a, const V& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; };
    const auto length = [&](const V& a) { return std::sqrt(dot(a, a)); };
    const auto unit = [&](V a) {
        const double l = length(a);
        if (l > 0) for (double& c : a) c /= l;
        return a;
    };
    const auto cross = [](const V& a, const V& b) {
        return V{a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
    };
    Placed3D out;
    const V rel{source.position[0] - listener.position[0], source.position[1] - listener.position[1],
                source.position[2] - listener.position[2]};
    const V front = unit(listener.front);
    const V right = unit(cross(listener.top, front));
    const V up = cross(front, right);
    const double x = dot(rel, right), y = dot(rel, up), z = dot(rel, front);

    // The distance's attenuation.
    double d = std::sqrt(x * x + y * y + z * z);
    const bool atFar = d >= source.maxDistance;
    if (atFar) d = source.maxDistance;
    if (d > source.minDistance && listener.rolloffFactor > 0) {
        out.gain = source.minDistance / ((d - source.minDistance) * listener.rolloffFactor + source.minDistance);
    }
    bool muted = source.muteAtMax && atFar;
    if (!muted && out.gain > 0) {
        out.levelMb = double(int32_t(602.059991328 * std::log2(out.gain))) - 500;
    } else {
        out.levelMb = -10000;
    }
    out.totalMb = double(volumeMb) + out.levelMb;
    if (out.totalMb <= -10000) muted = true;

    // The pan: the power shared between the speakers at 90 degrees left (0) and right (1).
    constexpr double kPi = 3.1415927410125732, kTwoPi = 6.2831854820251465, kQuarter = 1.5707963705062866;
    double power[2] = {0, 0};
    const auto share = [&](double angle, double weight) {
        const double speakers[2] = {-kQuarter, kQuarter};
        int below = -1, above = -1;
        double belowD = -4, aboveD = 4;
        for (int i = 0; i < 2; ++i) {
            double delta = angle - speakers[i];
            if (delta > kPi) delta -= kTwoPi;
            else if (delta < -kPi) delta += kTwoPi;
            if (delta <= 0 && delta > belowD) below = i, belowD = delta;
            else if (delta >= 0 && delta < aboveD) above = i, aboveD = delta;
        }
        if (below < 0 || above < 0) below = above = 0;
        const double a = std::abs(belowD), b = std::abs(aboveD);
        if (a < 1e-5) {
            power[below] += weight;
        } else if (b < 1e-5) {
            power[above] += weight;
        } else {
            const double t = std::tan(a * kQuarter / (a + b));
            power[below] += weight / (t + 1);
            power[above] += t * (weight / (t + 1));
        }
    };
    if (std::abs(x) < 1e-5 && std::abs(z) < 1e-5) {
        power[0] = power[1] = 0.5;
    } else {
        const double bearing = std::atan2(x, z);
        const double r = std::sqrt(x * x + z * z);
        if (r < 2.5) {
            const double near = r / 5 + 0.5;
            share(bearing, near);
            share(bearing + kPi, 1 - near);
        } else {
            share(bearing, 1);
        }
    }
    const auto speakerMb = [](double p) { return p == 0 ? -10000.0 : double(int32_t(301.03 * std::log2(p))); };
    out.leftMb = speakerMb(power[0]);
    out.rightMb = speakerMb(power[1]);
    const float level = muted ? 0.0f : mixerAmplitude(int32_t(out.totalMb));
    out.left = double(level * mixerAmplitude(int32_t(out.leftMb)));
    out.right = double(level * mixerAmplitude(int32_t(out.rightMb)));

    // Doppler.
    const V zero{0, 0, 0};
    if (listener.dopplerFactor > 0 && !(listener.velocity == zero && source.velocity == zero)) {
        const V moving{source.velocity[0] - listener.velocity[0], source.velocity[1] - listener.velocity[1],
                       source.velocity[2] - listener.velocity[2]};
        const double apart = rel == zero ? 0.0 : dot(rel, moving) / length(rel);
        out.speed = std::clamp(apart * listener.distanceFactor * 1000.0 * listener.dopplerFactor, -179830.0, 179830.0);
        out.pitch = 359660.0 / (out.speed + 359660.0);
        out.doppler = true;
    }
    return out;
}

uint32_t Mixer::dopplerRate(uint32_t rate, double speed) {
    const float r = float(rate) * 359660.0f / (float(std::clamp(speed, -179830.0, 179830.0)) + 359660.0f);
    return std::max<uint32_t>(uint32_t(r), 100);
}

// ── channel state, kinds and the clock ──

void Mixer::setExactVolume(int channel, double volume) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = voices_.find(channel);
    if (it == voices_.end()) return;
    it->second.exact = std::max(volume, 0.0);
    it->second.volume = uint32_t(std::min(it->second.exact, 100.0));
}

uint32_t Mixer::volume(int channel) const {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto it = voices_.find(channel);
    return it != voices_.end() ? it->second.volume : 0;
}

void Mixer::setMuted(int channel, bool muted) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (muted) muted_.insert(channel);
    else muted_.erase(channel);
}

bool Mixer::muted(int channel) const {
    std::lock_guard<std::mutex> lock(mutex_);
    return muted_.count(channel) != 0;
}

bool Mixer::playing(int channel) const {
    std::lock_guard<std::mutex> lock(mutex_);
    return voices_.count(channel) != 0;
}

int64_t Mixer::positionMs(int channel) const {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto found = voices_.find(channel);
    if (found == voices_.end() || !found->second.sound || found->second.sound->sampleRate == 0) return -1;
    return int64_t(found->second.position >> 32) * 1000 / found->second.sound->sampleRate;
}

void Mixer::setPaused(bool paused) {
    std::lock_guard<std::mutex> lock(mutex_);
    paused_ = paused;
}

void Mixer::setGameClock(bool on) {
    std::lock_guard<std::mutex> lock(mutex_);
    gameClock_ = on;
    clockOwed_ = 0;
}

bool Mixer::gameClock() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return gameClock_;
}

void Mixer::pass(uint32_t ms) {
    size_t frames = 0;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!gameClock_) return;
        const uint64_t owed = clockOwed_ + uint64_t(ms) * kClockRate;
        frames = size_t(owed / 1000);
        clockOwed_ = owed % 1000;
    }
    clockOut_.resize(kClockFrames * 2);
    for (size_t done = 0; done < frames; done += kClockFrames) {
        const size_t now = std::min(kClockFrames, frames - done);
        std::memset(clockOut_.data(), 0, now * 2 * sizeof(int16_t));
        std::lock_guard<std::mutex> lock(mutex_);
        mixHeld(clockOut_.data(), now, kClockRate);
    }
}

void Mixer::setHeard(bool heard) {
    std::lock_guard<std::mutex> lock(mutex_);
    heard_ = heard;
}

bool Mixer::heard() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return heard_;
}

void Mixer::setKind(int channel, Kind kind) {
    std::lock_guard<std::mutex> lock(mutex_);
    kinds_[channel] = kind;
}

Mixer::Kind Mixer::kindOf(int channel) const {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto found = kinds_.find(channel);
    return found == kinds_.end() ? kKinds : found->second;
}

void Mixer::setKindVolume(Kind kind, uint32_t volume) {
    std::lock_guard<std::mutex> lock(mutex_);
    kindVolume_[kind] = std::min<uint32_t>(volume, 100);
    kindExact_[kind] = -1;
    if (kindShare_[kind] >= 0 && kindVolume_[kind] != kindShareWord_[kind]) kindShare_[kind] = -1;
}

uint32_t Mixer::kindVolume(Kind kind) const {
    std::lock_guard<std::mutex> lock(mutex_);
    return kindVolume_[kind];
}

void Mixer::setExactKindVolume(Kind kind, double volume) {
    std::lock_guard<std::mutex> lock(mutex_);
    kindExact_[kind] = std::clamp(volume, 0.0, 100.0);
    kindVolume_[kind] = uint32_t(kindExact_[kind]);
}

double Mixer::exactKindVolume(Kind kind) const {
    std::lock_guard<std::mutex> lock(mutex_);
    return kindExact_[kind] >= 0 ? kindExact_[kind] : double(kindVolume_[kind]);
}

// ── volume laws ──

void Mixer::setLaw(Law law) {
    std::lock_guard<std::mutex> lock(mutex_);
    law_ = law;
}

Mixer::Law Mixer::law() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return law_;
}

void Mixer::setChannelLaw(int channel, Law law) {
    std::lock_guard<std::mutex> lock(mutex_);
    channelLaws_[channel] = law;
}

void Mixer::setBufferLaw(const BufferLaw& law) {
    std::lock_guard<std::mutex> lock(mutex_);
    bufferLaw_ = law;
    law_ = kBuffer;
}

void Mixer::setNoKindVolume(int32_t volume) {
    std::lock_guard<std::mutex> lock(mutex_);
    bufferLaw_.noKindVolume = volume;
}

int32_t Mixer::bufferVolumeMb(int channel) const {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto it = voices_.find(channel);
    return it == voices_.end() ? 0 : bufferMbOf(channel, it->second);
}

// The sound buffer volume of games 3 to 18 (alike in each): each volume word in hundredths becomes a single-precision
// share (games 3 to 11 and 15 to 18: over 100.0; game 12: times 0.01 as a single; games 13 and 14: times 0.01),
// held to 0..1; the channel's share times its kind's, times the family's scale, less its span, is cut toward zero (an
// out-of-range result being the integer the processor gives, the most negative), held at most 0, and set to the span
// cut when at or below minus the span (-2857 in games 3 to 15, -5000 in 16 to 18). The mutex held.
int32_t Mixer::bufferMbOf(int channel, const Voice& v) const {
    const auto share = [&](double word, bool hold) {
        double s = bufferLaw_.share == BufferLaw::kTimesSingleHundredth ? word * double(0.01f)
                   : bufferLaw_.share == BufferLaw::kTimesHundredth   ? word * 0.01
                                                                       : word / 100.0;
        float f = float(s);
        if (hold && !(f < 1.0f)) f = 1.0f;
        if (hold && !(f > 0.0f)) f = 0.0f;
        return f;
    };
    const double myWord = v.exact != -1 ? v.exact : double(v.volume);
    float mine = share(myWord, bufferLaw_.holdVolume);
    if (v.ownOver100) mine = std::clamp(float(myWord / 100.0), 0.0f, 1.0f);
    const auto kind = kinds_.find(channel);
    double kindWord;
    if (kind != kinds_.end()) {
        kindWord = kindExact_[kind->second] >= 0 ? kindExact_[kind->second] : double(kindVolume_[kind->second]);
    } else {
        kindWord = bufferLaw_.noKindVolume >= 0 ? double(bufferLaw_.noKindVolume) : double(kindVolume_[kVoice]);
    }
    const float kindPart = share(kindWord, true);
    const double x = bufferLaw_.single
                         ? double(float(float(mine * kindPart) * float(bufferLaw_.scale)) - float(bufferLaw_.span))
                         : double(mine) * double(kindPart) * bufferLaw_.scale - bufferLaw_.span;
    int32_t mb = x > -2147483648.0 && x < 2147483648.0 ? int32_t(x) : INT32_MIN;
    if (mb >= 0) mb = 0;
    if (!(double(mb) > -bufferLaw_.span)) mb = int32_t(-bufferLaw_.span);
    return mb;
}

void Mixer::setOwnShareOver100(int channel) {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto it = voices_.find(channel);
    if (it != voices_.end()) it->second.ownOver100 = true;
}

void Mixer::setTrackWord(int channel, int32_t word) {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto it = voices_.find(channel);
    if (it != voices_.end()) it->second.trackWord = word;
}

int32_t Mixer::trackMb(int32_t word, bool single) {
    if (word == 0) return -10000;
    word = std::min<int32_t>(word, 0x7FFF);
    constexpr float kOver = 3.0518509447574615e-05f, kScale = 3333.333251953125f;
    const double product = single ? double(float(word) * kOver) : double(word) * double(kOver);
    double x = std::log10(product) * double(kScale);
    if (single) x = double(float(x));
    // (A 64-bit integer, rounded to nearest, of which the library keeps the low 32 bits.)
    const int32_t mb = std::isnan(x) ? 0 : int32_t(uint32_t(uint64_t(int64_t(std::nearbyint(x)))));
    return std::max<int32_t>(mb, -10000);
}

int32_t Mixer::trackMbOf(const Voice& v) const {
    const int32_t word = v.trackWord >= 0 ? v.trackWord : int32_t(v.volume * 32768 / 100);
    return trackMb(word, bufferLaw_.single);
}

int32_t Mixer::trackVolumeMb(int channel) const {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto it = voices_.find(channel);
    return it == voices_.end() ? 0 : trackMbOf(it->second);
}

// (A channel's gain, 1 being full, by its law; the mutex held.)
double Mixer::gainOf(int channel, const Voice& v) const {
    const auto kind = kinds_.find(channel);
    const auto own = channelLaws_.find(channel);
    const Law law = own != channelLaws_.end() ? own->second : law_;
    if (law == kBuffer) {
        // (A flat buffer: its volume through the system mixer's steps, times its speakers' level at 0 (no pan).)
        return double(mixerAmplitude(bufferMbOf(channel, v)) * mixerAmplitude(0));
    }
    if (law == kBinkTrack) {
        // (Bink's buffer the same way; its pan word, 32767 as the library opens a track, sets each side to 0.)
        return double(mixerAmplitude(trackMbOf(v)) * mixerAmplitude(0));
    }
    if (law == kWhole) {
        // The games' volume scale is linear in loudness terms; squaring it gives a usable curve for linear sample
        // scaling. (In 1/256ths, cut.)
        const uint32_t volume = kind == kinds_.end() ? v.volume : v.volume * kindVolume_[kind->second] / 100;
        return double(volume * volume * 256 / 10000) / 256;
    }
    double x = (v.exact >= 0 ? v.exact : double(v.volume)) / 100;
    if (kind != kinds_.end()) {
        const double k = kindExact_[kind->second] >= 0 ? kindExact_[kind->second] : double(kindVolume_[kind->second]);
        x *= k / 100;
    }
    if (law == kLinear) return x;
    if (law == kSquared) return x * x;
    if (law == kDirectSound) {
        if (x <= 0) return 0;
        if (x >= 1) return 1;
        const double mB = std::trunc(5000 * std::log10(x));
        return mB <= -10000 ? 0 : std::pow(10.0, mB / 2000);
    }
    return x <= 0 ? 0 : std::pow(std::min(1.0, x), 5.0 / 3.0);
}

// ── the sound libraries of games 1, 2 and V01 ──

void Mixer::setLibraryLaw(Law law, int32_t maxVolume) {
    std::lock_guard<std::mutex> lock(mutex_);
    law_ = law;
    libraryMax_ = maxVolume;
    libraryNoKind_ = -1;
    libraryOut_.clear();
    libraryPhase_ = 0;
}

void Mixer::setLibraryOriginal(bool original) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (original == libraryOriginal_) return;
    libraryOriginal_ = original;
    libraryOut_.clear();
    libraryPhase_ = 0;
}

bool Mixer::libraryOriginal() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return libraryOriginal_;
}

void Mixer::setSides(int channel, uint32_t left, uint32_t right) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = voices_.find(channel);
    if (it == voices_.end()) return;
    it->second.exact = double(int16_t(uint16_t(left)));
    it->second.volume = std::min<uint32_t>(left, 100);
    it->second.right = int32_t(uint16_t(right));
}

std::array<int32_t, 2> Mixer::sideVolumes(int channel) const {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto it = voices_.find(channel);
    return it == voices_.end() ? std::array<int32_t, 2>{0, 0} : librarySides(channel, it->second);
}

// The side volumes games 1 and 2 and game V01 hand their sound libraries (the mutex held). The kind's share: its
// word times 0.01 (games 1, 2) or over 100.0 (V01), as a single, held to 0..1; a channel in no kind's list takes the
// fourth kind's, the voice volume copied as the game starts.
// - Games 1 and 2: the channel's volume word times 0.01 as a single, as a single; that times 32767, cut toward zero,
//   kept as a word; that times the kind's share, cut, kept as a word; at most 32767. Both sides alike (every
//   description's two volumes are equal).
// - V01: each side's word (unsigned) over 100.0, as a single; the set-up file's MaxSoundVolume times that, cut, kept as
//   an unsigned word, at most MaxSoundVolume; times the kind's share, cut, kept and held alike. A pan (setPan,
//   the game's pan of a sound anchored to a frame) takes each side times its share as a single, as a single, cut.
float Mixer::shareOf(int channel, Law law) const {
    const auto mine = channelShares_.find(channel);
    if (mine != channelShares_.end()) return mine->second;
    const auto kind = kinds_.find(channel);
    if (kind != kinds_.end() && kindShare_[kind->second] >= 0) return kindShare_[kind->second];
    double kindWord;
    if (kind != kinds_.end()) {
        kindWord = kindExact_[kind->second] >= 0 ? kindExact_[kind->second] : double(kindVolume_[kind->second]);
    } else {
        kindWord = libraryNoKind_ >= 0 ? double(libraryNoKind_) : double(kindVolume_[kVoice]);
    }
    float k = law == kSos ? float(kindWord * 0.01) : float(kindWord / 100.0);
    if (!(k < 1.0f)) k = 1.0f;
    if (!(k > 0.0f)) k = 0.0f;
    return k;
}

float Mixer::kindShare(Kind kind) const {
    std::lock_guard<std::mutex> lock(mutex_);
    if (kindShare_[kind] >= 0) return kindShare_[kind];
    const double word = kindExact_[kind] >= 0 ? kindExact_[kind] : double(kindVolume_[kind]);
    float k = law_ == kSos ? float(word * 0.01) : float(word / 100.0);
    if (!(k < 1.0f)) k = 1.0f;
    if (!(k > 0.0f)) k = 0.0f;
    return k;
}

void Mixer::setKindShare(Kind kind, float share, uint32_t word) {
    std::lock_guard<std::mutex> lock(mutex_);
    kindShare_[kind] = share;
    kindShareWord_[kind] = word;
}

void Mixer::setChannelShare(int channel, float share) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (share < 0) channelShares_.erase(channel);
    else channelShares_[channel] = share;
}

std::array<int32_t, 2> Mixer::librarySides(int channel, const Voice& v) const {
    const auto own = channelLaws_.find(channel);
    const Law law = own != channelLaws_.end() ? own->second : law_;
    const float k = shareOf(channel, law);
    const double left = v.exact != -1 ? v.exact : double(v.volume);
    const double words[2] = {left, v.right >= 0 ? double(int16_t(uint16_t(v.right))) : left};
    const double shares[2] = {v.panLeft, v.panRight};
    std::array<int32_t, 2> sides{};
    for (size_t i = 0; i < 2; ++i) {
        if (law == kSos) {
            const float f = float(words[i] * double(0.01f));
            const uint32_t w = uint32_t(int64_t(double(f) * 32767.0)) & 0xFFFF;
            sides[i] = int32_t(std::min<uint32_t>(uint32_t(int64_t(double(w) * double(k))) & 0xFFFF, 0x7FFF));
        } else {
            const float f = float(double(uint16_t(int32_t(words[i]))) / 100.0);
            const int32_t a = std::min<int32_t>(uint16_t(int64_t(double(libraryMax_) * double(f))), libraryMax_);
            int32_t b = std::min<int32_t>(uint16_t(int64_t(double(a) * double(k))), libraryMax_);
            if (shares[i] < 1) b = int32_t(int64_t(double(float(double(b) * double(float(shares[i]))))));
            sides[i] = b;
        }
    }
    return sides;
}

// ── mixing ──

void Mixer::holdBelow(int channel) {
    std::lock_guard<std::mutex> lock(mutex_);
    heldBelow_ = channel;
}

void Mixer::mix(int16_t* out, size_t frames, uint32_t rate) {
    std::memset(out, 0, frames * 2 * sizeof(int16_t));
    std::lock_guard<std::mutex> lock(mutex_);
    if (gameClock_) return;  // (the game's ticks are the clock: see setGameClock)
    mixHeld(out, frames, rate);
}

void Mixer::mixHeld(int16_t* out, size_t frames, uint32_t rate) {
    if (paused_ || rate == 0) return;
    // (kSos and kDws: the libraries' own mix, summed apart and written out 8 bits a sample at the end; see mixLibrary.)
    std::vector<int32_t> library;
    Law libraryLaw = kWhole;
    // (The original form: the library's own calls at 22,050 a second, made as the device's frames reach them; see
    // libraryCall, after this loop.)
    const bool asCalled = libraryOriginal_ && (law_ == kSos || law_ == kDws);
    for (auto it = voices_.begin(); it != voices_.end();) {
        if (it->first < heldBelow_ || pausedChannels_.count(it->first)) {
            ++it;
            continue;
        }
        Voice& v = it->second;
        const Sound& s = *v.sound;
        const uint64_t total = s.samples.size() / s.channels;
        const uint64_t step = (uint64_t(v.rate ? v.rate : s.sampleRate) << 32) / rate;
        const auto own = channelLaws_.find(it->first);
        const Law law = own != channelLaws_.end() ? own->second : law_;
        if ((law == kSos || law == kDws) && asCalled) {
            ++it;
            continue;
        }
        if (samplesLeftOut_) {
            if (moveOn(v, total, step, frames, false)) {
                ended_[it->first] = v.sound;
                it = voices_.erase(it);
            } else {
                ++it;
            }
            continue;
        }
        if (law == kSos || law == kDws) {
            if (library.empty()) library.assign(frames * 2, 0);
            libraryLaw = law;
            if (mixLibrary(it->first, v, law, library.data(), frames, step, total)) {
                ended_[it->first] = v.sound;
                it = voices_.erase(it);
            } else {
                ++it;
            }
            continue;
        }
        // (The gain in 1/65536ths: kWhole's 1/256ths exactly.)
        const int32_t gain =
            muted_.count(it->first) ? 0 : v.placed ? 65536 : int32_t(std::min(1.0, gainOf(it->first, v)) * 65536 + 0.5);
        const int32_t gainLeft = v.panLeft >= 1 ? gain : int32_t(gain * v.panLeft);
        const int32_t gainRight = v.panRight >= 1 ? gain : int32_t(gain * v.panRight);
        bool finished = false;
        for (size_t i = 0; i < frames; ++i) {
            uint64_t frame = v.position >> 32;
            if (frame >= total) {
                if (v.loopsLeft == 1) {
                    finished = true;
                    break;
                }
                if (v.loopsLeft > 1) --v.loopsLeft;
                v.position -= total << 32;
                frame = v.position >> 32;
                if (frame >= total) {
                    finished = true;
                    break;
                }
            }
            const int16_t* in = &s.samples[size_t(frame) * s.channels];
            const int32_t left = in[0];
            const int32_t right = s.channels > 1 ? in[1] : in[0];
            const int32_t l = out[i * 2] + int32_t((int64_t(left) * gainLeft) >> 16);
            const int32_t r = out[i * 2 + 1] + int32_t((int64_t(right) * gainRight) >> 16);
            out[i * 2] = int16_t(std::clamp(l, -32768, 32767));
            out[i * 2 + 1] = int16_t(std::clamp(r, -32768, 32767));
            v.position += step;
        }
        if (finished) {
            ended_[it->first] = v.sound;
            it = voices_.erase(it);
        } else {
            ++it;
        }
    }
    // (The libraries' output, 8 bits a sample: games 1 and 2's held to the 16-bit range and cut to its high byte, in
    // one channel; V01's held to -128..127, in two.)
    for (size_t i = 0; !library.empty() && i < frames; ++i) {
        int32_t l, r;
        if (libraryLaw == kSos) {
            l = r = (std::clamp(library[i * 2], -32768, 32767) >> 8) * 256;
        } else {
            l = std::clamp(library[i * 2], -128, 127) * 256;
            r = std::clamp(library[i * 2 + 1], -128, 127) * 256;
        }
        out[i * 2] = int16_t(std::clamp(out[i * 2] + l, -32768, 32767));
        out[i * 2 + 1] = int16_t(std::clamp(out[i * 2 + 1] + r, -32768, 32767));
    }
    // (The original form: each device frame takes the library's sample under it, held, as a 22 kHz stream plays.)
    if (asCalled) {
        const uint64_t step = (uint64_t(kLibraryRate) << 32) / rate;
        for (size_t i = 0; i < frames; ++i) {
            while (libraryOut_.empty() || (libraryPhase_ >> 32) >= kLibraryCall) {
                if (!libraryOut_.empty()) libraryPhase_ -= uint64_t(kLibraryCall) << 32;
                libraryCall();
            }
            if (samplesLeftOut_) {
                libraryPhase_ += step;
                continue;
            }
            const size_t at = size_t(libraryPhase_ >> 32) * 2;
            out[i * 2] = int16_t(std::clamp(out[i * 2] + libraryOut_[at], -32768, 32767));
            out[i * 2 + 1] = int16_t(std::clamp(out[i * 2 + 1] + libraryOut_[at + 1], -32768, 32767));
            libraryPhase_ += step;
        }
    }
    if (!heard_) std::memset(out, 0, frames * 2 * sizeof(int16_t));  // (see setHeard)
}

// One call of the library in the original form (setLibraryOriginal): every sound of the library's law mixed into a sum
// of kLibraryCall samples at 22,050 a second, as the libraries call. SOS: a sound not at that rate steps by its rate
// times 65536 over 22,050, cut, in 16.16 (one sample a step at that rate); its place at each call and each loop is its
// sample and a half (the call's fraction starts at half and is not kept); the carried low byte starts at 0.
// DiamondWare's: each sound stepped at its rate over 22,050 (it keeps no state between calls, so the call's length
// changes nothing). The output written out 8 bits a sample, as mix() writes the cleaner form's (the mutex held).
void Mixer::libraryCall() {
    std::vector<int32_t> sum(kLibraryCall * 2, 0);
    for (auto it = voices_.begin(); it != voices_.end();) {
        const auto own = channelLaws_.find(it->first);
        const Law law = own != channelLaws_.end() ? own->second : law_;
        if ((law != kSos && law != kDws) || it->first < heldBelow_ || pausedChannels_.count(it->first)) {
            ++it;
            continue;
        }
        Voice& v = it->second;
        const Sound& s = *v.sound;
        const uint64_t total = s.samples.size() / s.channels;
        const uint32_t soundRate = v.rate ? v.rate : s.sampleRate;
        uint64_t step = (uint64_t(soundRate) << 32) / kLibraryRate;
        if (law == kSos) {
            step = soundRate == kLibraryRate ? uint64_t(1) << 32
                                             : uint64_t(uint32_t((uint64_t(soundRate) << 16) / kLibraryRate)) << 16;
        }
        if (samplesLeftOut_) {
            if (law == kSos) v.position = (v.position & ~uint64_t(0xFFFFFFFF)) | 0x80000000u;
            if (moveOn(v, total, step, kLibraryCall, law == kSos)) {
                ended_[it->first] = v.sound;
                it = voices_.erase(it);
            } else {
                ++it;
            }
            continue;
        }
        if (mixLibrary(it->first, v, law, sum.data(), kLibraryCall, step, total, law == kSos)) {
            ended_[it->first] = v.sound;
            it = voices_.erase(it);
        } else {
            ++it;
        }
    }
    libraryOut_.assign(kLibraryCall * 2, 0);
    for (size_t i = 0; i < kLibraryCall && !samplesLeftOut_; ++i) {
        if (law_ == kSos) {
            libraryOut_[i * 2] = libraryOut_[i * 2 + 1] = int16_t((std::clamp(sum[i * 2], -32768, 32767) >> 8) * 256);
        } else {
            libraryOut_[i * 2] = int16_t(std::clamp(sum[i * 2], -128, 127) * 256);
            libraryOut_[i * 2 + 1] = int16_t(std::clamp(sum[i * 2 + 1], -128, 127) * 256);
        }
    }
}

bool Mixer::moveOn(Voice& v, uint64_t total, uint64_t step, size_t frames, bool restartAtHalf) {
    size_t left = frames;
    while (left > 0) {
        if ((v.position >> 32) >= total) {
            if (v.loopsLeft == 1) return true;
            if (v.loopsLeft > 1) --v.loopsLeft;
            if (restartAtHalf) v.position = 0x80000000u;
            else v.position -= total << 32;
            if ((v.position >> 32) >= total) return true;
        }
        // (The frames taken before the place reaches the end: each is taken while the place is short of it.)
        const uint64_t end = total << 32;
        uint64_t n = step == 0 ? left : (end - v.position + step - 1) / step;
        if (n > left) n = left;
        v.position += n * step;
        left -= size_t(n);
    }
    return false;
}

void Mixer::setSamplesLeftOut(bool on) {
    std::lock_guard<std::mutex> lock(mutex_);
    samplesLeftOut_ = on;
}

// One sound mixed as its library mixes it (kSos: HMI SOS, games 1 and 2; kDws: DiamondWare's, game V01), the
// libraries the games ship, at the side volumes of librarySides; true when it played to its end. Both libraries
// add each sample into a sum kept apart (the mutex held):
// - SOS, its output one channel of 8 bits (the games ask for it): with both sides at 0x7ff0 or more (and the master
//   volume, never set by the games, at its 0x7fff) the sample as it is, else the sample (an 8-bit one as its byte
//   above the low byte of the last product, which starts at 0 in each call) times the left side, its upper 16 bits
//   doubled, as a word; a stereo sound gives its left sample alone. In the cleaner form the low byte starts at 0
//   in each mix(); in the original, at each of the library's calls.
// - DiamondWare's, its output two channels of 8 bits (the game asks for it): nothing with both sides at 0; with both
//   at 256 the sample's high byte (an 8-bit sample itself); with both below 256 the high byte through the library's 16
//   volume rows (the high byte times the side's top four bits over 16, cut toward zero); else an 8-bit sample times the
//   side, a 16-bit one times the side over 256, over 256, rounded down. A one-channel sound feeds both.
// asCalled (SOS in the original form, see libraryCall): the place's fraction starts at half at the call and at each
// loop, and the low byte at 0 at each loop too.
bool Mixer::mixLibrary(int channel, Voice& v, Law law, int32_t* sum, size_t frames, uint64_t step, uint64_t total,
                       bool asCalled) {
    if (asCalled) v.position = (v.position & ~uint64_t(0xFFFFFFFF)) | 0x80000000u;
    const Sound& s = *v.sound;
    const bool heard = !muted_.count(channel);
    const std::array<int32_t, 2> sides = librarySides(channel, v);
    const bool eight = s.bits == 8;
    const bool scaled = sides[0] < 0x7ff0 || sides[1] < 0x7ff0;
    enum { kSilent, kUnity, kRows, kLinearSides } way = kLinearSides;
    if (sides[0] + sides[1] == 0) way = kSilent;
    else if (sides[0] == 256 && sides[1] == 256) way = kUnity;
    else if (sides[0] < 256 && sides[1] < 256) way = kRows;
    uint32_t low = 0;
    for (size_t i = 0; i < frames; ++i) {
        uint64_t frame = v.position >> 32;
        if (frame >= total) {
            if (v.loopsLeft == 1) return true;
            if (v.loopsLeft > 1) --v.loopsLeft;
            if (asCalled) {
                v.position = 0x80000000u;
                low = 0;
            } else {
                v.position -= total << 32;
            }
            frame = v.position >> 32;
            if (frame >= total) return true;
        }
        const int16_t* in = &s.samples[size_t(frame) * s.channels];
        v.position += step;
        if (!heard) continue;
        if (law == kSos) {
            int32_t x = in[0];
            if (scaled) {
                if (eight) x = int16_t(uint16_t((uint16_t(in[0]) & 0xFF00) | low));
                const int32_t p = x * sides[0];
                low = uint32_t(p) & 0xFF;
                x = int16_t(uint16_t(uint32_t(p >> 16) * 2));
            }
            sum[i * 2] += x;
            continue;
        }
        for (size_t side = 0; side < 2; ++side) {
            const int32_t x = in[s.channels > 1 ? side : 0];
            const int32_t high = x >> 8, volume = sides[side];
            int32_t c = 0;
            if (way == kUnity) c = high;
            else if (way == kRows) c = high * (volume >> 4) / 16;
            else if (way == kLinearSides) c = eight ? (high * volume) >> 8 : (x * volume) >> 16;
            sum[i * 2 + side] += c;
        }
    }
    return false;
}

#ifdef KROL_TEST_TOOLS
bool Mixer::snapshot(Bytes& out, const std::function<std::string(const Sound*)>& nameOf) const {
    std::lock_guard<std::mutex> lock(mutex_);
    testaids::ByteWriter w;
    bool named = true;
    const auto sound = [&](const std::shared_ptr<const Sound>& s) {
        const std::string name = s ? nameOf(s.get()) : std::string();
        if (s && name.empty()) named = false;
        w.text(name);
    };
    w.u32(uint32_t(voices_.size()));
    for (const auto& [channel, v] : voices_) {
        w.i64(channel);
        sound(v.sound);
        w.u64(v.position);
        w.u32(v.loopsLeft);
        w.u32(v.volume);
        w.f64(v.exact);
        w.u32(v.rate);
        w.f64(v.panLeft);
        w.f64(v.panRight);
        w.u8(v.placed);
        w.i64(v.trackWord);
        w.u8(v.ownOver100);
        w.i64(v.right);
    }
    w.u8(paused_);
    w.u8(gameClock_);
    w.u8(heard_);
    w.u64(clockOwed_);
    w.i64(heldBelow_);
    w.u32(uint32_t(kinds_.size()));
    for (const auto& [channel, kind] : kinds_) {
        w.i64(channel);
        w.u32(uint32_t(kind));
    }
    for (const std::set<int>* group : {&muted_, &pausedChannels_}) {
        w.u32(uint32_t(group->size()));
        for (int channel : *group) w.i64(channel);
    }
    w.u32(uint32_t(ended_.size()));
    for (const auto& [channel, s] : ended_) {
        w.i64(channel);
        sound(s);
    }
    for (int k = 0; k < kKinds; ++k) {
        w.u32(kindVolume_[k]);
        w.f64(kindExact_[k]);
        w.f32(kindShare_[k]);
        w.u32(kindShareWord_[k]);
    }
    w.u32(uint32_t(law_));
    w.u32(uint32_t(channelLaws_.size()));
    for (const auto& [channel, law] : channelLaws_) {
        w.i64(channel);
        w.u32(uint32_t(law));
    }
    w.u32(uint32_t(bufferLaw_.share));
    w.f64(bufferLaw_.scale);
    w.f64(bufferLaw_.span);
    w.i64(bufferLaw_.noKindVolume);
    w.u8(bufferLaw_.holdVolume);
    w.u8(bufferLaw_.single);
    w.i64(libraryMax_);
    w.i64(libraryNoKind_);
    w.u8(libraryOriginal_);
    w.bytes(libraryOut_.data(), libraryOut_.size() * sizeof(int16_t));
    w.u64(libraryPhase_);
    w.u32(uint32_t(channelShares_.size()));
    for (const auto& [channel, share] : channelShares_) {
        w.i64(channel);
        w.f32(share);
    }
    w.u64(serial_);
    for (const std::map<int, uint64_t>* marks : {&startedAt_, &stoppedAt_}) {
        w.u32(uint32_t(marks->size()));
        for (const auto& [channel, at] : *marks) {
            w.i64(channel);
            w.u64(at);
        }
    }
    if (!named) return false;
    out = std::move(w.out);
    return true;
}

void Mixer::restoreSnapshot(const Bytes& in, const std::function<std::shared_ptr<const Sound>(const std::string&)>& soundOf) {
    std::lock_guard<std::mutex> lock(mutex_);
    testaids::ByteReader r(in);
    const auto sound = [&]() -> std::shared_ptr<const Sound> {
        const std::string name = r.text();
        return name.empty() ? nullptr : soundOf(name);
    };
    voices_.clear();
    for (uint32_t n = r.u32(); n > 0; --n) {
        const int channel = int(r.i64());
        Voice v;
        v.sound = sound();
        v.position = r.u64();
        v.loopsLeft = r.u32();
        v.volume = r.u32();
        v.exact = r.f64();
        v.rate = r.u32();
        v.panLeft = r.f64();
        v.panRight = r.f64();
        v.placed = r.u8() != 0;
        v.trackWord = int32_t(r.i64());
        v.ownOver100 = r.u8() != 0;
        v.right = int32_t(r.i64());
        if (!v.sound) throw Error("a checkpoint's sound could not be found again");
        voices_[channel] = std::move(v);
    }
    paused_ = r.u8() != 0;
    gameClock_ = r.u8() != 0;
    heard_ = r.u8() != 0;
    clockOwed_ = r.u64();
    heldBelow_ = int(r.i64());
    kinds_.clear();
    for (uint32_t n = r.u32(); n > 0; --n) {
        const int channel = int(r.i64());
        kinds_[channel] = Kind(r.u32());
    }
    for (std::set<int>* group : {&muted_, &pausedChannels_}) {
        group->clear();
        for (uint32_t n = r.u32(); n > 0; --n) group->insert(int(r.i64()));
    }
    ended_.clear();
    for (uint32_t n = r.u32(); n > 0; --n) {
        const int channel = int(r.i64());
        ended_[channel] = sound();
    }
    for (int k = 0; k < kKinds; ++k) {
        kindVolume_[k] = r.u32();
        kindExact_[k] = r.f64();
        kindShare_[k] = r.f32();
        kindShareWord_[k] = r.u32();
    }
    law_ = Law(r.u32());
    channelLaws_.clear();
    for (uint32_t n = r.u32(); n > 0; --n) {
        const int channel = int(r.i64());
        channelLaws_[channel] = Law(r.u32());
    }
    bufferLaw_.share = BufferLaw::Share(r.u32());
    bufferLaw_.scale = r.f64();
    bufferLaw_.span = r.f64();
    bufferLaw_.noKindVolume = int32_t(r.i64());
    bufferLaw_.holdVolume = r.u8() != 0;
    bufferLaw_.single = r.u8() != 0;
    libraryMax_ = int32_t(r.i64());
    libraryNoKind_ = int32_t(r.i64());
    libraryOriginal_ = r.u8() != 0;
    const Bytes out = r.bytes();
    libraryOut_.assign(out.size() / sizeof(int16_t), 0);
    if (!out.empty()) std::memcpy(libraryOut_.data(), out.data(), libraryOut_.size() * sizeof(int16_t));
    libraryPhase_ = r.u64();
    channelShares_.clear();
    for (uint32_t n = r.u32(); n > 0; --n) {
        const int channel = int(r.i64());
        channelShares_[channel] = r.f32();
    }
    serial_ = r.u64();
    for (std::map<int, uint64_t>* marks : {&startedAt_, &stoppedAt_}) {
        marks->clear();
        for (uint32_t n = r.u32(); n > 0; --n) {
            const int channel = int(r.i64());
            (*marks)[channel] = r.u64();
        }
    }
}
#endif

}  // namespace krol::game
