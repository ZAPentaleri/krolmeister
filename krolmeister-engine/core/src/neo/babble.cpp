// Part of the Krolmeister Project (2019-2026).
// The babble voice (see babble.h).
#include "babble.h"

#include <algorithm>
#include <cstdint>
#include <vector>

#include "../base/json.h"
#include "../lua/krolmath.h"

namespace krol::neo {

namespace {

constexpr double kPi = 3.14159265358979323846;

// A small generator of its own, so that a line's noise is the same each time it is made.
struct Noise {
    uint32_t state;
    double next() {
        state = state * 1664525u + 1013904223u;
        return double(state >> 8) / double(1u << 24) * 2.0 - 1.0;
    }
};

bool isVowel(char c) { return c == 'a' || c == 'e' || c == 'i' || c == 'o' || c == 'u' || c == 'y'; }
bool isHard(char c) { return c == 'k' || c == 't' || c == 'p' || c == 's' || c == 'c' || c == 'x' || c == 'z' || c == 'q'; }

// Where a letter puts the pitch, from -1 to 1 of the voice's variation.
double letterPlace(char c) {
    switch (c) {
        case 'a': return 0.0;
        case 'e': return 0.35;
        case 'i': return 0.7;
        case 'o': return -0.35;
        case 'u': return -0.6;
        case 'y': return 0.5;
        default: break;
    }
    const int n = (c >= 'a' && c <= 'z') ? c - 'a' : (c >= '0' && c <= '9') ? c - '0' + 7 : 13;
    return double((n * 7) % 11) / 5.0 - 1.0;
}

// A blip's wave at a phase: the harmonics summed (a harmonic as loud as 1/n of the first divided by n), scaled by the
// tone, with the breath's noise added.
double wave(const Timbre& t, double phase, Noise& noise) {
    double v = 0;
    for (size_t i = 0; i < t.harmonics.size(); ++i) {
        const double a = t.harmonics[i];
        if (a == 0) continue;
        const double n = double(i + 1);
        const double s = krol_sin(n * phase);
        const double whole = 1.0 / a;
        v += (whole == double(int64_t(whole)) && 1.0 / whole == a) ? s / whole : a * s;
    }
    v = t.tone * v;
    if (t.breath != 0) v += t.breath * noise.next();
    return v;
}

double within(double v, double low, double high) { return v != v ? low : std::clamp(v, low, high); }

// One pole of a filter, low or high.
struct Pole {
    double a = 0, last = 0, lastIn = 0;
    bool high = false;
    Pole(double cutoff, uint32_t rate, bool isHigh) : high(isHigh) { a = krol_exp(-2.0 * kPi * cutoff / double(rate)); }
    double step(double x) {
        const double low = (1 - a) * x + a * last;
        last = low;
        if (!high) return low;
        return x - low;
    }
};

void filtered(std::vector<double>& samples, const std::string& filter, uint32_t rate, Noise& noise) {
    double highCut = 0, lowCut = 0, drive = 1, hiss = 0;
    int bits = 0;
    if (filter == "intercom") highCut = 400, lowCut = 2800, drive = 2.2, hiss = 0.015, bits = 6;
    else if (filter == "phone") highCut = 300, lowCut = 3400, drive = 1.6, hiss = 0.006;
    else if (filter == "radio") highCut = 500, lowCut = 2500, drive = 1.8, hiss = 0.035;
    else if (filter == "muffled") lowCut = 700;
    else return;
    std::vector<Pole> poles;
    if (highCut > 0) poles.emplace_back(highCut, rate, true), poles.emplace_back(highCut, rate, true);
    if (lowCut > 0) poles.emplace_back(lowCut, rate, false), poles.emplace_back(lowCut, rate, false);
    for (double& s : samples) {
        double x = s;
        for (Pole& p : poles) x = p.step(x);
        x *= drive;
        x = x / (1 + (x < 0 ? -x : x));
        x += hiss * noise.next();
        if (bits > 0) {
            const double steps = double(1 << bits);
            x = double(int64_t(x * steps)) / steps;
        }
        s = x;
    }
}

}  // namespace

bool timbrePreset(const std::string& name, Timbre& out) {
    out = Timbre{};
    if (name == "reed") out.harmonics = {1, 0, 1.0 / 3, 0, 1.0 / 5, 0, 1.0 / 7}, out.tone = 0.8;
    else if (name == "buzz") out.harmonics = {1, 1.0 / 2, 1.0 / 3, 1.0 / 4, 1.0 / 5, 1.0 / 6}, out.tone = 0.6;
    else if (name == "bright") out.harmonics = {1, 0.5, 0.33, 0.25}, out.tone = 0.6;
    else if (name == "breathy") out.harmonics = {1}, out.tone = 0.7, out.breath = 0.3;
    else if (name == "hollow") out.harmonics = {1, 0, 0.4}, out.tone = 0.8;
    else return name == "soft";
    return true;
}

bool setTimbreField(Timbre& t, const std::string& name, double v) {
    if (name == "tone") t.tone = within(v, 0, 4);
    else if (name == "breath") t.breath = within(v, 0, 1);
    else if (name == "attack_ms") t.attack = within(v, 0, 200) / 1000.0;
    else if (name == "fade_ms") t.fade = within(v, 0, 200) / 1000.0;
    else if (name == "vowel_ms") t.vowel = within(v, 10, 400) / 1000.0;
    else if (name == "consonant_ms") t.consonant = within(v, 10, 400) / 1000.0;
    else if (name == "burst_ms") t.burst = within(v, 0, 100) / 1000.0;
    else if (name == "burst_noise") t.burstNoise = within(v, 0, 1);
    else if (name == "burst_tone") t.burstTone = within(v, 0, 1);
    else if (name == "consonant_level") t.consonantLevel = within(v, 0, 2);
    else return false;
    return true;
}

void setTimbreHarmonics(Timbre& t, const std::vector<double>& harmonics) {
    t.harmonics.clear();
    for (size_t i = 0; i < harmonics.size() && i < 16; ++i) t.harmonics.push_back(within(harmonics[i], 0, 4));
}

std::string waveBytes(const Sound& s) {
    std::string wav = "RIFF";
    auto put = [&](uint32_t v, int bytes) {
        for (int b = 0; b < bytes; ++b) wav.push_back(char((v >> (8 * b)) & 0xFF));
    };
    const uint32_t channels = std::max<uint32_t>(1, s.channels);
    const uint32_t data = uint32_t(s.samples.size() * 2);
    put(36 + data, 4);
    wav += "WAVEfmt ";
    put(16, 4), put(1, 2), put(channels, 2), put(s.sampleRate, 4), put(s.sampleRate * 2 * channels, 4), put(2 * channels, 2), put(16, 2);
    wav += "data";
    put(data, 4);
    for (int16_t v : s.samples) put(uint16_t(v), 2);
    return wav;
}

#ifdef KROL_AUTHORING
std::string waveBase64(const Sound& sound) {
    static const char* A = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    const std::string bytes = waveBytes(sound);
    std::string out;
    out.reserve((bytes.size() + 2) / 3 * 4);
    for (size_t i = 0; i < bytes.size(); i += 3) {
        const uint32_t a = uint8_t(bytes[i]), b = i + 1 < bytes.size() ? uint8_t(bytes[i + 1]) : 0, c = i + 2 < bytes.size() ? uint8_t(bytes[i + 2]) : 0;
        const uint32_t n = (a << 16) | (b << 8) | c;
        out += A[(n >> 18) & 63];
        out += A[(n >> 12) & 63];
        out += i + 1 < bytes.size() ? A[(n >> 6) & 63] : '=';
        out += i + 2 < bytes.size() ? A[n & 63] : '=';
    }
    return out;
}

std::string babbleJson(const std::string& json) {
    Json ask;
    try {
        ask = Json::parse(json);
    } catch (const std::exception&) {
        return "{\"ok\":false,\"error\":\"the request is not JSON\"}";
    }
    Voice voice;
    if (ask["pitch"].type == Json::Type::Number) voice.pitch = ask["pitch"].number;
    if (ask["speed"].type == Json::Type::Number) voice.speed = ask["speed"].number;
    if (ask["variation"].type == Json::Type::Number) voice.variation = ask["variation"].number;
    voice.timbre = ask["timbre"].str("soft");
    const Json& custom = ask["custom"];
    if (custom.type == Json::Type::Object) {
        Timbre t;
        timbrePreset(voice.timbre, t);
        for (const auto& [key, value] : custom.object) {
            if (key == "harmonics" && value.type == Json::Type::Array) {
                std::vector<double> mix;
                for (const Json& x : value.array) {
                    if (x.type != Json::Type::Number) break;
                    mix.push_back(x.number);
                }
                setTimbreHarmonics(t, mix);
            } else if (value.type == Json::Type::Number) {
                setTimbreField(t, key, value.number);
            }
        }
        voice.custom = t;
    }
    std::string text = ask["text"].str();
    if (text.empty()) text = "Hello there. Is this the voice you wanted?";
    const Sound sound = babble(text, voice, ask["filter"].str());
    const double ms = sound.sampleRate ? double(sound.samples.size()) * 1000.0 / sound.sampleRate : 0;
    return "{\"ok\":true,\"ms\":" + std::to_string(int64_t(ms)) + ",\"wav\":\"" + waveBase64(sound) + "\"}";
}
#endif

Sound babble(const std::string& text, const Voice& voice, const std::string& filter, uint32_t rate) {
    Sound out;
    out.sampleRate = rate;
    out.channels = 1;
    const double speed = std::clamp(voice.speed, 0.25, 4.0);
    const double pitch = std::clamp(voice.pitch, 50.0, 1200.0);
    uint32_t seed = 2166136261u;
    for (unsigned char c : text) seed = (seed ^ c) * 16777619u;
    Noise noise{seed};
    Timbre timbre;
    if (voice.custom) timbre = *voice.custom;
    else timbrePreset(voice.timbre, timbre);

    // (The letters as sung: each a letter in small type, or a pause.)
    struct Sung {
        char letter;    // 0 for a pause
        double seconds;
    };
    std::vector<Sung> sung;
    for (size_t i = 0; i < text.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(text[i]);
        if (c >= 0x80 && c < 0xC0) continue;  // (the rest of a character of several bytes)
        const char lower = (c >= 'A' && c <= 'Z') ? char(c - 'A' + 'a') : char(c);
        if ((lower >= 'a' && lower <= 'z') || (lower >= '0' && lower <= '9') || c >= 0xC0) {
            const char letter = c >= 0xC0 ? 'a' : lower;
            sung.push_back({letter, (isVowel(letter) ? timbre.vowel : timbre.consonant) / speed});
        } else if (c == ' ') {
            sung.push_back({0, 0.03 / speed});
        } else if (c == ',' || c == ';' || c == ':') {
            sung.push_back({0, 0.14 / speed});
        } else if (c == '.' || c == '!' || c == '?') {
            sung.push_back({0, 0.25 / speed});
        }
    }
    // (A question rises over its last letters: those before the last "?" with nothing but pauses after it.)
    std::vector<double> rise(sung.size(), 0.0);
    {
        const size_t q = text.find_last_of('?');
        if (q != std::string::npos && text.find_first_not_of(" \t\r\n\"')?", q) == std::string::npos) {
            int letters = 0;
            for (size_t i = sung.size(); i-- > 0 && letters < 4;) {
                if (sung[i].letter) rise[i] = 0.12 * (4 - letters), ++letters;
            }
        }
    }
    int letterCount = 0;
    for (const Sung& s : sung) letterCount += s.letter ? 1 : 0;

    std::vector<double> samples;
    double phase = 0;
    int letterAt = 0;
    for (size_t i = 0; i < sung.size(); ++i) {
        const Sung& s = sung[i];
        const size_t n = size_t(s.seconds * rate);
        if (!s.letter) {
            samples.insert(samples.end(), n, 0.0);
            continue;
        }
        // (A sentence drifts down a little over its course.)
        const double drift = letterCount > 1 ? -0.12 * double(letterAt) / double(letterCount - 1) : 0;
        const double octaves = voice.variation * letterPlace(s.letter) + drift + rise[i];
        const double hz = pitch * krol_pow(2.0, octaves);
        const double attack = timbre.attack * rate, release = timbre.fade * rate;
        const bool hard = isHard(s.letter), consonant = !isVowel(s.letter);
        for (size_t k = 0; k < n; ++k) {
            double env = 1;
            if (double(k) < attack) env = double(k) / attack;
            if (double(n - k) < release) env = std::min(env, double(n - k) / release);
            phase += 2 * kPi * hz / rate;
            if (phase > 2 * kPi) phase -= 2 * kPi;
            double v = wave(timbre, phase, noise) * env;
            if (consonant && timbre.consonantLevel != 1) v *= timbre.consonantLevel;
            if (hard && double(k) < timbre.burst * rate) v = timbre.burstTone * v + timbre.burstNoise * noise.next();
            samples.push_back(v);
        }
        ++letterAt;
    }
    filtered(samples, filter, rate, noise);
    out.samples.resize(samples.size());
    for (size_t i = 0; i < samples.size(); ++i) {
        const double v = std::clamp(samples[i] * 0.5, -1.0, 1.0);
        out.samples[i] = int16_t(v * 32767.0);
    }
    return out;
}

Sound filteredSound(const Sound& sound, const std::string& filter) {
    Sound out = sound;
    if (filter.empty() || sound.channels == 0 || sound.sampleRate == 0) return out;
    const size_t channels = sound.channels, frames = sound.samples.size() / channels;
    for (size_t c = 0; c < channels; ++c) {
        std::vector<double> samples(frames);
        for (size_t i = 0; i < frames; ++i) samples[i] = double(sound.samples[i * channels + c]) / 32768.0;
        Noise noise{2166136261u + uint32_t(c)};
        filtered(samples, filter, sound.sampleRate, noise);
        for (size_t i = 0; i < frames; ++i) out.samples[i * channels + c] = int16_t(std::clamp(samples[i], -1.0, 1.0) * 32767.0);
    }
    return out;
}

}  // namespace krol::neo
