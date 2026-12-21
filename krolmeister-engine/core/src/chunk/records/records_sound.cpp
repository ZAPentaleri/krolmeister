// Part of the Krolmeister Project (2019-2026).

#include "records_local.h"
#ifdef KROL_TEST_TOOLS
#include "../../testaids/testhooks.h"

#include <sstream>
#endif

namespace krol::game {

namespace {

// ── sound ───────────────────────────────────────────────────────────────

// One of a sound record's names, picked by chance; a name that begins with a star is not left to chance: it is the one
// played (its star taken off).
size_t pickName(std::vector<std::string>& names, Engine& e) {
    size_t pick = krol::UniformInt<size_t>(0, names.size() - 1)(e.random());
    for (size_t i = 0; i < names.size(); ++i) {
        if (!names[i].empty() && names[i][0] == '*') {
            names[i].erase(0, 1);
            pick = i;
        }
    }
    return pick;
}

// Plays a sound with its words, and may go to a scene when the sound is over, or at once. The terse forms: the flag
// form sets a flag, the random form picks one of several names (each with its own words). The later form, one record
// for every kind of sound as the later games have it: one of a list of names is played, picked by chance, with the
// words the text table has under that name; flags can be set.
class PlaySound : public Record {
public:
    enum Kind { kTerse, kTerseFlag, kRandomTerse, kNameList };
    explicit PlaySound(Kind kind) : kind_(kind) {}

    void read(In& in) override { throw Error("sound record read without an engine"); (void)in; }
    void readWith(In& in, Engine& e) override {
        if (kind_ == kNameList) readNameList(in, e);
        else readTerse(in, e);
    }
    void execute(Engine& e) override {
        switch (state) {
            case State::Begin:
#ifdef KROL_TEST_TOOLS
                testhooks::soundWords()[lowerAscii(sound_.name)] = !caption_.empty();
#endif
                if (kind_ == kNameList) {
                    // (Game 15: a sound block's start looks its name up in the music table; a part
                    // of the world there has one of its pieces drawn by chance, and that piece is what is played, with
                    // the block's own loop count; an empty piece name falls back to the name as given. Games 13 and 14:
                    // the same. Games 17 and 18: the same, from the world's parts' pieces.)
                    if (e.has(Feature::musicPartsOnSound)) {
                        const auto place = e.boot().musicPlaces.find(lowerAscii(sound_.name));
                        if (place != e.boot().musicPlaces.end() && !place->second.empty()) {
                            const std::string& piece = place->second[krol::UniformInt<size_t>(0, place->second.size() - 1)(e.random())];
                            if (!piece.empty()) sound_.name = piece;
                        }
                    }
                }
                sound_.play(e);
                if (kind_ == kNameList) showWords(e);
                else if (!caption_.empty()) e.showSpokenOn(caption_, sound_.channel);
                for (const Flag& f : flags_) e.setFlag(f);
                // (Games 17 and 18: a sound that goes on at once asks for its scene as it starts, in the same run, and
                // the record is done there, its sound playing on and its words left up; so its change comes before any
                // asked by a later record of the same run.)
                if (kind_ == kNameList && immediate_ && e.has(Feature::soundRecordRunsUntilQuiet)) {
                    e.changeScene(change_);
                    finish();
                    break;
                }
                if (change_.scene == kNoScene && sound_.loops == 0 && !runsOn(e)) {
                    done = true;
                    break;
                }
                state = State::Run;
                break;
            case State::Run:
                if (immediate_ || !e.soundPlaying(sound_.channel)) state = State::Trigger;
                break;
            case State::Trigger:
                // (Games 13 to 16: the record's end takes down the words it put up (in 13
                // to 15 the place the byte, resolved, names: 1 the tall bar is restored, 2 the text box cleared; in 16
                // the caption panel is cleared only if it still shows these words), with no time added after the
                // sound. Games 17 and 18, the only others that make this record: the record
                // lasts while its channel plays; then its words are taken down if no caption has been written since
                // (the caption's number still the last), whatever the byte; one that goes on at once (its scene asked
                // for as it starts) ends there, its words left up.)
                if (kind_ == kNameList && !shown_.empty() && (routesWordsByByte(e) ? shownPlace_ != 0 : !immediate_)) {
                    e.takeDownText(shown_);
                }
                e.changeScene(change_);
                if (!immediate_) e.stopSound(sound_.channel);
                finish();
                break;
        }
    }

private:
    void readTerse(In& in, Engine& e) {
        std::vector<std::string> names;
        if (kind_ == kRandomTerse) {
            const uint16_t n = in.u16();
            for (uint16_t i = 1; i < n; ++i) names.push_back(in.name());
        }
        sound_.readTerse(in);
        immediate_ = in.u8() != 0;
        change_.scene = in.u16();
        change_.continueSound = true;
        if (kind_ == kTerseFlag) {
            Flag& f = flags_.emplace_back();
            f.label = in.s16();
            f.value = in.u8();
        }
        std::vector<std::string> captions{readCaption(in, e)};
        if (kind_ == kRandomTerse) {
            names.push_back(sound_.name);
            // As in the original: the captions are stored in the names' own order, one for each, and
            // the sound picked takes the caption in its place.
            for (size_t i = 1; i < names.size(); ++i) captions.push_back(readCaption(in, e));
            const size_t pick = pickName(names, e);
            sound_.name = names[pick];
            caption_ = captions[std::min(pick, captions.size() - 1)];
        } else {
            caption_ = captions[0];
        }
    }
    void readNameList(In& in, Engine& e) {
        std::vector<std::string> names(in.u16());
        for (std::string& name : names) name = in.name();
        sound_.channel = in.u16();
        sound_.loops = in.u32();
        sound_.volume = in.u16();
        immediate_ = in.u8() != 0;
        change_.scene = in.u16();
        change_.continueSound = true;
        afterSound_ = in.u8();  // where the words go and what becomes of them afterward (see showWords and Trigger)
        flags_.resize(in.u16());
        for (Flag& f : flags_) {
            f.label = in.s16();
            f.value = uint8_t(in.s16());
        }
        if (names.empty()) return;
        sound_.name = names[pickName(names, e)];
        caption_ = e.spokenText(sound_.name);
    }
    // Whether a record with no scene to go to and a sound that does not repeat runs on until the sound is over: the
    // terse forms when they set a flag; the later form in games 17 and 18 (whatever its scene and loops: see Trigger).
    bool runsOn(const Engine& e) const {
        if (kind_ == kNameList) return e.has(Feature::soundRecordRunsUntilQuiet);
        return std::any_of(flags_.begin(), flags_.end(), [](const Flag& f) { return f.label != kNoFlag; });
    }
    static bool routesWordsByByte(const Engine& e) { return e.has(Feature::soundWordsPlaceByte); }
    // Where the words go, by the record's byte. (Games 13 to 15: 3 shows none; 0 is measured
    // in the text box and becomes 2 for two lines or fewer, else 1; 1 puts them in the task bar in its tall state,
    // 2 in the text box (in games 14 and 15 only while captions are on). Game 16: 3 shows none; 0, 1 and 2 alike put
    // them in the caption panel. Games 13 to 15: the tall state is the caption pop-up over
    // the bar (game 13's SCTB with its scroll bar; 14's and 15's caption pop-up in the conversation's layout).)
    void showWords(Engine& e) {
        shownPlace_ = 0;
        shown_ = caption_;
        // (Games 13 to 15: route 1 with an empty text still raises the caption pop-up, with
        // no words (14 and 15 write a blank there; 13 writes nothing, its box keeping the words it last held, which no
        // record of game 13 reaches: none has route 1 with an empty text). A text that ends at once stands for it.)
        if (caption_.empty() && afterSound_ == 1 && e.has(Feature::emptyRouteRaisesCaption)) shown_ = "<e>";
        if (shown_.empty()) return;
        if (!routesWordsByByte(e)) {
            // (Games 17 and 18: the sound's player writes the words in the caption control
            // as the sound starts, unless the byte is 3, which shows none; the record keeps the caption's number to
            // take them down at its end, see Trigger.)
            if (afterSound_ == 3 && e.has(Feature::soundWordsInControl)) {
                shown_.clear();
                return;
            }
            e.showSpokenOn(shown_, sound_.channel);
            return;
        }
        if (afterSound_ == 3) return;
        if (e.has(Feature::soundWordsInBox)) {
            e.showSpokenOn(shown_, sound_.channel);
            shownPlace_ = 1;
            return;
        }
        // (Games 13 to 15: any byte but 0, 1 and 2 shows nothing.)
        const uint8_t place = wordsPlaceByByte(e, shown_, afterSound_);
        if (place == 0) return;
        if (place == 1) {
            // (Game 13: the large panel is the task bar raised, its words in the bar's area.)
            e.showSpokenOn(shown_, sound_.channel, e.has(Feature::captionTallBarRoute) ? Engine::CaptionPlace::TallBar : Engine::CaptionPlace::Box, true);
            // (Games 14 and 15: route 1 writes the words on the caption pop-up with the
            // speaker code -2, which takes the conversation's layout, 10 in and 15 down, not the caption's. The record
            // runner hands the writer's call a byte of 0, so the blank written when that byte is set and captions are
            // off never comes from a record.)
            putWordsTall(e, shown_);
        } else {
            e.showSpokenOn(shown_, sound_.channel, Engine::CaptionPlace::Strip, e.has(Feature::stripWordsUncaptioned));
        }
        shownPlace_ = place;
    }

    Kind kind_;
    SoundRef sound_;
    bool immediate_ = false;
    uint8_t afterSound_ = 0;  // (the later form)
    uint8_t shownPlace_ = 0;  // (the later form; games 13 to 16) where the words were put: 0 nowhere
    SceneChange change_;
    std::vector<Flag> flags_;
    std::string caption_;
    std::string shown_;  // (the later form) the words put up (the caption, or route 1's empty pop-up)
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (records/records_sound.inc).
    void facts(std::vector<Fact>& out) const override;
#endif
};

// Game 14's sounds said one after another: groups of sounds, each group captioned as one (the words of
// each sound, with a line broken after those marked so), a sound followed by a pause in seconds before the next.
// The joined kind sets flags as each group begins; the several kind sets one list of flags as it starts. Both may
// lead on to a scene when the last has been said. (Laid out as game 14 lays it out; the record lengths agree
// for all of the game's records. Games 15 to 18 make the same record; where its words go, see readWith.)
class JoinedSound : public Record {
public:
    explicit JoinedSound(bool flagsByGroup) : byGroup_(flagsByGroup) {}
    void read(In& in) override { throw Error("sound record read without an engine"); (void)in; }
    void readWith(In& in, Engine& e) override {
        int16_t left = in.s16();
        while (left > 0) {
            const int16_t size = in.s16();
            if (size <= 0) break;
            Group group;
            group.sounds.resize(size_t(size));
            for (Part& part : group.sounds) {
                part.name = in.name();
                part.lineAfter = in.u8() != 0;
                part.pauseS = in.s16();
            }
            if (byGroup_) readFlags(in, group.flags);
            for (size_t i = 0; i < group.sounds.size(); ++i) {
                const Part& part = group.sounds[i];
                // (Game 14: each part's words from the autotext, else the conversation texts.)
                const std::string words = e.spokenText(part.name);
                if (words.empty()) continue;
                group.caption += words;
                // (Games 14 and 15: a break after every part marked so, the group's last
                // too.)
                if (part.lineAfter) group.caption += "<n>";
                // (Games 14 and 15: each such break before the group's last part is
                // counted, to be added to the words' measured lines.)
                if (part.lineAfter && i + 1 < group.sounds.size()) ++group.breaks;
            }
            groups_.push_back(std::move(group));
            left = int16_t(left - size);
        }
        sound_.channel = in.u16();
        sound_.loops = in.u32();
        sound_.volume = in.u16();
        change_.scene = in.u16();
        change_.continueSound = true;
        captionMode_ = in.u8();
        // (Games 14 and 15: the byte is where the words go: 3 nowhere, 0 by their length,
        // 1 the pop-up box, 2 the bar's strip; any other shows nothing. Games 16 to 18:
        // 3 shows nothing, any other value puts the words in the caption control. These are the only engines
        // that make this record.)
        captioned_ = captionMode_ != 3;
        wordsInBox_ = e.has(Feature::soundGroupWordsAlwaysShown);
        wordsOnPopUp_ = e.has(Feature::soundGroupWordsByCaptions);
        if (!byGroup_) readFlags(in, flags_);
    }
    void execute(Engine& e) override {
        switch (state) {
            case State::Begin:
                for (const Flag& f : flags_) e.setFlag(f);
                group_ = part_ = 0;
                started_ = false;
                state = State::Run;
                [[fallthrough]];
            case State::Run:
                // A part over (and its pause gone by) is followed by the next in the same step, so that the channel
                // is never silent between parts: a scene's records that wait for the channel to fall silent wait for
                // the whole sequence.
                if (started_ && !e.soundPlaying(sound_.channel) && e.totalTimeMs() >= pauseUntilMs_) {
                    ++part_;
                    started_ = false;
                    // (Games 14 and 15: as a group ends, by the byte as given, unresolved:
                    // 1 the pop-up box is taken down, 2 the strip cleared; 0 leaves the words up.)
                    if ((wordsInBox_ || wordsOnPopUp_) && (captionMode_ == 1 || captionMode_ == 2) && part_ >= groups_[group_].sounds.size()) {
                        e.takeDownText(groups_[group_].caption + "<e>");
                    }
                }
                while (group_ < groups_.size() && part_ >= groups_[group_].sounds.size()) {
                    ++group_;
                    part_ = 0;
                }
                if (group_ < groups_.size()) {
                    if (!started_) {
                        start(e);
                        started_ = true;
                    }
                    break;
                }
                state = State::Trigger;
                [[fallthrough]];  // (at once, for the same reason)
            case State::Trigger:
                if (change_.scene != kNoScene) e.changeScene(change_);
                finish();
                break;
        }
    }

private:
    struct Part {
        std::string name;
        bool lineAfter = false;
        int16_t pauseS = 0;
    };
    struct Group {
        std::vector<Part> sounds;
        std::vector<Flag> flags;
        std::string caption;
        size_t breaks = 0;  // (games 14 and 15) the breaks put between two parts
    };
    static void readFlags(In& in, std::vector<Flag>& out) {
        out.resize(size_t(std::max<int16_t>(in.s16(), 0)));
        for (Flag& f : out) {
            f.label = in.s16();
            f.value = uint8_t(in.s16());
        }
    }
    void start(Engine& e) {
        const Group& group = groups_[group_];
        if (part_ == 0) {
            for (const Flag& f : group.flags) e.setFlag(f);
            if (captioned_ && !group.caption.empty()) {
                if (wordsInBox_) {
                    // (Game 14: 0 placed as in game 15, by the measured lines and the
                    // breaks between parts; any value but 0, 1 and 2 shows nothing.)
                    const std::string words = group.caption + "<e>";
                    const uint8_t place = wordsPlaceByByte(e, words, captionMode_, group.breaks);
                    if (place == 1) e.showSpokenIn(words, Engine::CaptionPlace::Box);
                    else if (place == 2) e.showSpokenIn(words, Engine::CaptionPlace::Strip);
                } else if (wordsOnPopUp_) {
                    // (Game 15: built and written only while captions are on; 1 written on
                    // the caption pop-up as the sound record's route 1 writes, 2 in the strip.)
                    const std::string words = group.caption + "<e>";
                    const uint8_t place = wordsPlaceByByte(e, words, captionMode_, group.breaks);
                    if (place == 1) {
                        e.showSpokenOn(words, sound_.channel, Engine::CaptionPlace::Box, false);
                        putWordsTall(e, words);
                    } else if (place == 2) {
                        e.showSpokenOn(words, sound_.channel, Engine::CaptionPlace::Strip, false);
                    }
                } else {
                    e.showSpoken(group.caption + "<e>");
                }
            }
        }
        const Part& part = group.sounds[part_];
        SoundRef one = sound_;
        one.name = part.name;
        const bool heard = !one.name.empty() && (wordsInBox_ ? lowerAscii(one.name) != "no sound" : one.name != "NO SOUND");
        if (heard) one.play(e);
        // (Games 14 and 15: a part not played starts no pause.)
        const bool pauses = part.pauseS > 0 && (heard || !(wordsInBox_ || wordsOnPopUp_));
        pauseUntilMs_ = e.totalTimeMs() + (pauses ? uint32_t(part.pauseS) * 1000 : 0);
    }

    bool byGroup_ = true, captioned_ = true, started_ = false, wordsInBox_ = false, wordsOnPopUp_ = false;
    uint8_t captionMode_ = 0;
    std::vector<Group> groups_;
    std::vector<Flag> flags_;
    SoundRef sound_;
    SceneChange change_;
    size_t group_ = 0, part_ = 0;
    uint32_t pauseUntilMs_ = 0;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (records/records_sound.inc).
    void facts(std::vector<Fact>& out) const override;
#endif
};

// Game 14: the film of this name, if one is playing, takes this volume.
class FilmVolume : public Record {
public:
    void read(In& in) override {
        name_ = in.name();
        volume_ = std::min<uint8_t>(in.u8(), 100);
    }
    void execute(Engine& e) override {
        e.setFilmVolume(name_, volume_);
        done = true;
    }

private:
    std::string name_;
    uint8_t volume_ = 100;
};

// Sets the volume of a sound channel (0 to 100).
class SetVolume : public Record {
public:
    // (game 16's volume takes four bytes, held to 0 to 100, as in the original.)
    explicit SetVolume(bool wideVolume = false) : wideVolume_(wideVolume) {}
    void read(In& in) override {
        channel_ = in.u16();
        volume_ = wideVolume_ ? uint8_t(std::clamp<int32_t>(in.s32(), 0, 100)) : in.u8();
    }
    void execute(Engine& e) override {
        e.mixer().setVolume(channel_, volume_);
        done = true;
    }

private:
    bool wideVolume_;
    uint16_t channel_ = 0;
    uint8_t volume_ = 0;
};

// (Games 3 to 12, `play-sound:frame-anchor/title-strings`, type 152) A sound anchored to a frame of the view, in
// games 3 to 12 (alike in each; no game's data has one): 61 bytes, the name,
// the channel, the play format, the source (unused: the game takes every sound from the installed folder), the
// loops (a dword), two volumes, the anchor frame (a word), two dwords the play leaves alone, and the anchor's distance
// (a single-precision number).
// Run once its conditions hold: the channel's play mode set to 7 and its anchor to the frame and distance, the sound
// loaded and played on the channel (the first volume held to 0..1; play format 1 by its loops, 2 looping until
// stopped), placed straight ahead of the anchor frame at the distance and turned with the view as a mode 7 sound
// (see Engine::placeSound3D); then the record is done. A play format other than 1 or 2 shows the game's message
// (from the package) in the framework's box and ends the game. (Game 12 takes the volume's share as its hundredths
// times 0.01, which comes to the share over 100.0 that 3 to 11 take, not its other sounds' times 0.01 as a single.)
class FrameAnchoredSound : public Record {
public:
    void read(In& in) override {
        sound_.name = in.name();
        sound_.channel = in.u16();
        format_ = in.s16();
        in.skip(2);
        sound_.loops = in.u32();
        sound_.volume = uint16_t(std::clamp<int32_t>(in.s16(), 0, 100));
        in.skip(2);
        place_.anchorFrame = in.s16();
        in.skip(8);
        const uint32_t bits = in.u32();
        std::memcpy(&place_.anchorDistance, &bits, sizeof bits);
        place_.playMode = 7;
        place_.loops = sound_.loops;
    }
    void execute(Engine& e) override {
        if (format_ != 1 && format_ != 2) {
            const std::string message = e.placedText("sound", "frame_anchor_format");
            if (message.empty()) e.endProgram("a frame-anchored sound with a play format neither 1 nor 2");
            else e.endProgramWithMessage(message, e.placedText("conditions", "caption"));
            done = true;
            return;
        }
        e.playSound(sound_.name, sound_.channel, format_ == 2 ? 0 : sound_.loops, sound_.volume);
        if (e.has(Feature::soundShareOver100)) e.mixer().setOwnShareOver100(sound_.channel);
        e.placeSound3D(sound_.channel, place_);
        done = true;
    }

private:
    SoundRef sound_;
    SoundPlace3D place_;
    int16_t format_ = 1;
};

// Stops the sound on a channel, sets a flag and goes to a scene.
class StopSound : public Record {
public:
    // (game 16's: the channel, the scene, the scene change's frame, and the flag with a value
    // of two bytes.)
    explicit StopSound(bool changeFrame = false) : changeFrame_(changeFrame) {}
    void read(In& in) override {
        channel_ = in.u16();
        if (changeFrame_) {
            change_.scene = in.u16();
            third_ = in.u16();
            change_.continueSound = third_ != 0;
            flag_.label = in.s16();
            flag_.value = uint8_t(in.u16());
            return;
        }
        // (Games 3 to 15: after the change the flag (none for
        // -1) and its value, then the main-rendering word the change carries, 27 bytes in all.)
        change_ = readSceneChange(in);
        flag_.label = in.s16();
        flag_.value = in.u8();
        rendering_ = in.s16();
    }
    void execute(Engine& e) override {
        if (changeFrame_ && e.has(Feature::stopSoundGroupsFlagOne)) {
            // (Game 16: channel 20 stops channels 0 to 13 and 21 stops 1 to 13, any other that
            // channel alone; the flag is set to 1 for any value but 0; the third field is the scene change's frame.)
            if (channel_ == 20 || channel_ == 21) {
                for (int c = channel_ == 20 ? 0 : 1; c <= 13; ++c) e.stopSound(c);
            } else {
                e.stopSound(channel_);
            }
            if (flag_.label != kNoFlag) e.setFlag(Flag{flag_.label, uint8_t(flag_.value != 0 ? 1 : 0)});
            SceneChange to = change_;
            to.continueSound = false;
            to.frame = third_;
            if (to.scene != kNoScene) e.changeScene(to);
            done = true;
            return;
        }
        // (Games 10 and 11: channel 20 stops channels 0 to 13 and 21 stops 1 to 13, as
        // game 16's; any other that channel alone.)
        if (e.has(Feature::stopSoundGroups) && (channel_ == 20 || channel_ == 21)) {
            for (int c = channel_ == 20 ? 0 : 1; c <= 13; ++c) e.stopSound(c);
        } else {
            e.stopSound(channel_);
        }
        // (The change, when it names a scene, writes the main-rendering word: 1 off, anything else on.)
        if (change_.scene != kNoScene) e.setMainRendering(rendering_ != 1);
        // (Games 3 to 7: type 155 also unloads the channel's sound, type 154 leaves it
        // loaded; see Engine::unloadSound3D.)
        if (type == 155) e.unloadSound3D(channel_);
        // (Game 15: a stop naming channel 17, the item remarks', also lets go of its sound.)
        if (e.has(Feature::lastRemarkKept) && channel_ == 17) e.releaseRemark();
        e.setFlag(flag_);
        e.changeScene(change_);
        done = true;
    }

private:
    bool changeFrame_;
    uint16_t third_ = 0;  // (changeFrame) the third field: the scene change's frame
    int16_t rendering_ = 2;  // (games 3 to 15) the main-rendering word the change carries
    uint16_t channel_ = 0;
    SceneChange change_;
    Flag flag_;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (records/records_sound.inc).
    void facts(std::vector<Fact>& out) const override;
#endif
};

// Brings a channel's sound down to silence over a time (as in the original; game 17's is the same
// record as game 16's): the channel, then the time in milliseconds.
class SoundFade : public Record {
public:
    void read(In& in) override {
        channel_ = in.u16();
        ms_ = in.u32();
    }
    void execute(Engine& e) override {
        e.fadeOutChannel(channel_, ms_);
        done = true;
    }

private:
    uint16_t channel_ = 0;
    uint32_t ms_ = 0;
};

// The full sound record of games 3 to 9 (PLAY_DIGI_SOUND, 150; 151 in game 6), as game 6 lays it out: a full
// sound description (49 bytes), a 97-byte block for the sound's place in space, a byte for the scene change to come at
// once (none in games 3 to 5), the scene change, a flag and two bytes. The captioned form (157) has a caption after it;
// the random form (158) a counted list of names before it, in place of the description's name. The hotspot form (153
// of game 6): the description, the change, the flag, two bytes and the places it is clicked at.
// The run in games 3 to 9: the
// caption shown (the captioned form only: the others show none), the sound played; a record with no scene change, no
// flag and a loop word of 0 is done at once and never runs again; otherwise, once the sound is over (at once by the
// at-once byte; games 3 to 5 have none and always wait), the scene change and the flag, and a sound that was waited
// for is stopped on its channel. Games 8 and 9 (flagFirst) set the flag before the sound is played and none at the
// end. The hotspot form (153 of game 6): clicked, the sound played and at once the flag and the change, nothing
// waiting for the sound.
// Game 1 (`play-sound/map-screen`, `play-sound:hotspots/map-screen`, in its units): 150 is the plain form with
// a description of its own and no place in space, run as games 3's to 5's (always waiting, the change and the flag at
// the end, the channel stopped); 153 is the hotspot form with the 34-byte description, run as game 6's 153.
class FullSound : public Record {
public:
    // kPanAnchor: game V01's 152 (`play-sound:pan-anchor`): 32 bytes,
    // the name, the channel, two play words, the loops (a dword), a word, two volumes, the anchor frame and the rate (a
    // dword); no change, no flag. Run once: a sound already playing on its channel ends the record with nothing played;
    // else the sound is played, panned to the anchor frame (see Engine::anchorSoundPan), and the record is done for
    // good, whatever its run kind. Game V01's 153 (`play-sound:hotspots/loose-files`): the 34-byte description, the
    // hotspots' count and the hotspots (a frame and a rectangle), no change and no flag; as it starts, a sound already
    // playing on its channel ends the record (done as its run kind says); else clicked, the sound is played and the
    // record is done.
    enum Form { kPlain, kCaption, kRandom, kHotspots, kPanAnchor };
    // tableIndex: game 6's table-index sound (66): a table index word before a plain full
    // sound; while its channel is quiet the run names the sound the table's base name followed by the value at that
    // index in decimal, shows that value's caption (when it has one) and runs as the full sound; while the channel
    // still plays it waits.
    FullSound(Form form, bool atOnceByte, bool flagFirst = false, bool tableIndex = false)
        : form_(form), atOnceByte_(atOnceByte), flagFirst_(flagFirst), tableIndex_(tableIndex) {}
    void read(In& in) override { throw Error("sound record read without an engine"); (void)in; }
    void readWith(In& in, Engine& e) override {
        if (tableIndex_) index_ = in.u16();
        if (form_ == kPanAnchor) {
            sound_.name = in.name();
            sound_.channel = in.u16();
            in.skip(4);
            sound_.loops = in.u32();
            in.skip(2);
            sound_.volume = in.u16();
            in.skip(2);
            anchor_ = in.u16();
            in.skip(4);
            return;
        }
        if (form_ == kHotspots && e.has(Feature::soundHotspotsWithoutChange)) {
            sound_.readNormal(in);
            hotspots_ = readHotspots(in);
            stopsIfPlaying_ = true;
            return;
        }
        std::vector<std::string> names;
        if (form_ == kRandom) {
            const uint16_t count = in.u16();
            for (uint16_t i = 0; i < count; ++i) names.push_back(in.name());
            // (The description after the list lacks its name.)
            readFullDescription(in);
            if (!names.empty()) sound_.name = names[krol::UniformInt<size_t>(0, names.size() - 1)(e.random())];
        } else if (form_ == kPlain && in.units.smallSizes()) {
            // (Game 1's 150 (`play-sound/map-screen`): a description of its own, 30 bytes: the name,
            // the channel, a play word, two bytes, the loops (a dword), a word, two volumes, the rate and two bytes;
            // then the change, the flag and the scene sound mark word, as games 3 to 5's full sound.)
            sound_.name = in.name();
            sound_.channel = in.u16();
            in.skip(4);
            sound_.loops = in.u32();
            in.skip(2);
            sound_.volume = in.u16();
            in.skip(6);
        } else if (form_ != kHotspots) {
            sound_.name = in.name();
            readFullDescription(in);
        } else {
            sound_.readNormal(in);
        }
        if (form_ != kHotspots && !in.units.smallSizes()) {
            // (The sound's place in space, as games 3 and 6 copy it into the channel: see
            // SoundPlace3D and Engine::placeSound3D.)
            place_.waitFrom = int32_t(in.u32());
            place_.waitTo = int32_t(in.u32());
            for (int32_t& v : place_.box) v = int32_t(in.u32());
            for (int32_t& v : place_.position) v = int32_t(in.u32());
            place_.stepMs = int32_t(in.u32());
            place_.steps = int32_t(in.u32());
            for (int32_t& v : place_.line) v = int32_t(in.u32());
            for (int32_t& v : place_.turnStart) v = int32_t(in.u32());
            place_.turnAxis = in.u8();
            place_.minDistance = int32_t(in.u32());
            place_.maxDistance = int32_t(in.u32());
            if (atOnceByte_) atOnce_ = in.u8() != 0;
        }
        // (One game's 150 and 151 (`play-sound/loose-files`, `play-sound:stream/loose-files`): game 1's 150
        // with the longer change (see readPaletteSceneChange), 46 bytes; 151 is the same record played as a stream,
        // which changes nothing here.)
        change_ = form_ == kPlain && in.units.smallSizes() && e.has(Feature::sceneChangeWithPalette) ? readPaletteSceneChange(in) : readSceneChange(in);
        flag_.label = in.s16();
        flag_.value = in.u8();
        // (The main-rendering word the change writes, in games 1, 3 and 6; see
        // SceneChange::rendering.)
        change_.rendering = in.u16();
        if (form_ == kCaption) caption_ = readCaption(in, e);
        if (form_ == kHotspots) hotspots_ = readHotspots(in);
    }
    bool clickable() const override { return form_ == kHotspots; }
    void execute(Engine& e) override {
        if (form_ == kPanAnchor) {
            if (!e.soundPlaying(sound_.channel)) {
                sound_.play(e);
                e.anchorSoundPan(sound_.channel, anchor_);
            }
            repeats = false;
            done = true;
            return;
        }
        if (stopsIfPlaying_ && state == State::Begin && e.soundPlaying(sound_.channel)) {
            done = true;
            return;
        }
        if (stopsIfPlaying_ && state == State::Trigger) {
            hasHotspot = false;
            sound_.play(e);
            done = true;
            return;
        }
        if (form_ == kHotspots) {
            if (state != State::Trigger) {
                state = State::Run;
                pickHotspot(*this, hotspots_, e);
                return;
            }
            hasHotspot = false;
            sound_.play(e);
            if (change_.scene != kNoScene) e.changeScene(change_);
            e.setFlag(flag_);
            done = true;
            return;
        }
        switch (state) {
            case State::Begin:
                if (tableIndex_) {
                    if (!e.hasPuzzleTable() || e.soundPlaying(sound_.channel)) break;
                    const int32_t v = e.puzzleTableValue(int32_t(index_));
                    sound_.name = e.puzzleTableSoundBase() + std::to_string(v);
                    caption_ = e.puzzleTableCaption(v);
                }
                if (flagFirst_) e.setFlag(flag_);
                sound_.play(e);
                e.placeSound3D(sound_.channel, place_);
                if (!caption_.empty()) e.showSpokenOn(caption_, sound_.channel);
                if (change_.scene == kNoScene && flag_.label == kNoFlag && sound_.loops == 0) {
                    done = true;
                    break;
                }
                state = State::Run;
                break;
            case State::Run:
                if (atOnce_ || !e.soundPlaying(sound_.channel)) state = State::Trigger;
                break;
            case State::Trigger:
                if (change_.scene != kNoScene) e.changeScene(change_);
                if (!flagFirst_) e.setFlag(flag_);
                if (!atOnce_) e.stopSound(sound_.channel);
                done = true;
                break;
        }
    }

private:
    // (Games 3 to 9 (game 6's loader copies 170 bytes), in every record of
    // games 3 to 9: the full sounds' description is 47 bytes, two fewer than the later games' (readNormal):
    // the name, the channel, two words, the loops (a dword) and two volumes, the first taken; the place in space
    // follows at once. The second word is the play mode that sets the channel's 3-D mode, as games 3, 6 and 11
    // copy it.)
    void readFullDescription(In& in) {
        sound_.channel = in.u16();
        in.skip(2);
        place_.playMode = in.u16();
        sound_.loops = in.u32();
        place_.loops = sound_.loops;
        sound_.volume = in.u16();
        in.skip(2);
    }
    Form form_;
    bool atOnceByte_, flagFirst_;
    bool tableIndex_ = false;
    uint16_t index_ = 0;
    uint16_t anchor_ = 0;  // (kPanAnchor) the anchor frame
    bool stopsIfPlaying_ = false;     // (game V01's 153)
    bool atOnce_ = false;
    SoundRef sound_;
    SoundPlace3D place_;  // (games 3 to 9: the place in space; mode 1, flat, where the record has none)
    SceneChange change_;
    Flag flag_;
    std::string caption_;
    std::vector<Hotspot> hotspots_;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (records/records_sound.inc).
    void facts(std::vector<Fact>& out) const override;
    void places(std::vector<Place>& out) const override;
#endif
};

}  // namespace

void addSoundRecords(std::map<std::string, Maker>& to) {
    to.insert({
        {"play-sound/phone-camera", made<PlaySound, PlaySound::kNameList>},
        {"play-sound:joined", made<JoinedSound, true>},
        {"play-sound:several", made<JoinedSound, false>},
        {"movie-volume", made<FilmVolume>},
        {"set-volume", made<SetVolume>},
        {"set-volume/interface-panels", made<SetVolume, true>},
        {"stop-sound", made<StopSound>},
        {"stop-sound/interface-panels", made<StopSound, true>},
        {"play-sound", made<PlaySound, PlaySound::kTerse>},
        {"play-sound:flag", made<PlaySound, PlaySound::kTerseFlag>},
        {"play-sound:random", made<PlaySound, PlaySound::kRandomTerse>},
        {"play-sound:frame-anchor/title-strings", made<FrameAnchoredSound>},
        {"sound-fade/interface-panels", made<SoundFade>},
        {"play-sound:full", made<FullSound, FullSound::kPlain, true>},
        {"table-index:sound", made<FullSound, FullSound::kPlain, true, false, true>},
        {"play-sound:full/title-strings", made<FullSound, FullSound::kPlain, false>},
        {"play-sound:full/index-table", made<FullSound, FullSound::kPlain, true, true>},
        {"play-sound:full-caption", made<FullSound, FullSound::kCaption, true>},
        {"play-sound:full-caption/title-strings", made<FullSound, FullSound::kCaption, false>},
        {"play-sound:full-caption/index-table", made<FullSound, FullSound::kCaption, true, true>},
        {"play-sound:full-random", made<FullSound, FullSound::kRandom, true>},
        {"play-sound:full-random/index-table", made<FullSound, FullSound::kRandom, true, true>},
        {"play-sound:full-hotspots", made<FullSound, FullSound::kHotspots, true>},
        {"play-sound/map-screen", made<FullSound, FullSound::kPlain, false>},
        {"play-sound:hotspots/map-screen", made<FullSound, FullSound::kHotspots, false>},
        {"play-sound/loose-files", made<FullSound, FullSound::kPlain, false>},
        {"play-sound:stream/loose-files", made<FullSound, FullSound::kPlain, false>},
        {"play-sound:hotspots/loose-files", made<FullSound, FullSound::kHotspots, false>},
        {"play-sound:pan-anchor", made<FullSound, FullSound::kPanAnchor, false>},
    });
}

}  // namespace krol::game

#ifdef KROL_ENGINE_QUERY
#include "../../testaids/records/records_sound.inc"
#endif
