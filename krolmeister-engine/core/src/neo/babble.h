// Part of the Krolmeister Project (2019-2026).
// The babble voice: a stand-in for recorded voices, made from a caption's own text. Each letter is a short sung blip
// whose pitch the letter sets (around the voice's own pitch), spaces are short gaps and stops longer ones; a question
// rises at its end. Each character has a voice of its own (pitch, speed, timbre, how far the pitch wanders), and a
// line may be heard through a filter (an intercom, a telephone). The same text and voice always give the same sound.
//
// A timbre is how each blip sounds: its harmonic mix, its breath, the attack and fade of each blip, and how vowels
// and consonants are voiced. The six stock timbres (soft, reed, buzz, bright, breathy, hollow) are presets of it; a
// voice may keep a custom timbre of its own, a preset with some of its settings changed.
#pragma once

#include <optional>
#include <string>
#include <vector>

#include "../media/media.h"

namespace krol::neo {

struct Timbre {
    std::vector<double> harmonics{1, 0.25};  // the loudness of each harmonic, the voice's pitch first (at most 16)
    double tone = 0.85;          // the harmonics' sum is scaled by this
    double breath = 0;           // noise mixed into every blip (breathiness), 0 to 1
    double attack = 0.006;       // seconds for a blip to rise
    double fade = 0.025;         // seconds for it to fall away at its end
    double vowel = 0.066;        // a vowel's length in seconds, at speed 1
    double consonant = 0.046;    // a consonant's (or digit's) length
    double burst = 0.012;        // seconds of noise at the start of a hard consonant (k t p s c x z q)
    double burstNoise = 0.35;    // how loud that noise is
    double burstTone = 0.5;      // how much of the tone is kept under it
    double consonantLevel = 1;   // a consonant's loudness beside a vowel's
};

// A stock timbre by name; false (and soft) for a name that is not one.
bool timbrePreset(const std::string& name, Timbre& out);

// One setting of a custom timbre by its name in a voice's "custom" table (tone, breath, attack_ms, fade_ms, vowel_ms,
// consonant_ms, burst_ms, burst_noise, burst_tone, consonant_level), each kept within its range; false for a name
// that is not one. The harmonics are set with setTimbreHarmonics.
bool setTimbreField(Timbre& t, const std::string& name, double value);
void setTimbreHarmonics(Timbre& t, const std::vector<double>& harmonics);

struct Voice {
    double pitch = 200;      // the voice's middle, in hertz
    double speed = 1.0;      // 1 is about eighteen letters a second
    std::string timbre = "soft";  // soft, reed, buzz, bright, breathy, hollow
    double variation = 0.3;  // how far the pitch wanders from letter to letter, in octaves
    std::optional<Timbre> custom;  // a timbre of its own (the preset named above, changed), in its place
};

// The filters a line may be heard through: "" (none), "intercom", "phone", "radio", "muffled".
Sound babble(const std::string& text, const Voice& voice, const std::string& filter, uint32_t rate = 22050);

// A recording heard through one of the filters above, each of its channels alone; a copy as it is for none.
Sound filteredSound(const Sound& sound, const std::string& filter);

// A sound as a WAVE file's bytes (16-bit samples).
std::string waveBytes(const Sound& sound);

#ifdef KROL_AUTHORING
// A sound as a WAVE file's bytes in base64 (the editor plays the engine's own voice).
std::string waveBase64(const Sound& sound);
// A line's babble asked as JSON, { text, pitch, speed, timbre, variation, filter, custom }, answered as JSON:
// { ok, wav (waveBase64), ms }.
std::string babbleJson(const std::string& json);
#endif

}  // namespace krol::neo
