// Part of the Krolmeister Project (2019-2026).

#include "records_local.h"

#include <sstream>

namespace krol::game {

namespace {

// ── conversations ───────────────────────────────────────────────────────

// A set of conditions on flags and items; runs joined by "or" need one to hold.
struct Conditions {
    struct One {
        uint8_t kind = 0;  // 1 event flag, 2 inventory item
        Flag flag;
        bool orNext = false;
    };
    std::vector<One> all;

    void read(In& in) {
        all.resize(in.u16());
        for (One& c : all) {
            c.kind = in.u8();
            c.flag.label = in.s16();
            c.flag.value = in.u8();
            c.orNext = in.u8() != 0;
        }
    }
    bool hold(Engine& e) const {
        for (size_t i = 0; i < all.size();) {
            size_t end = i;
            bool any = one(e, all[i]);
            while (all[end].orNext && end + 1 < all.size()) {
                ++end;
                any = any || one(e, all[end]);
            }
            if (!any) return false;
            i = end + 1;
        }
        return true;
    }

private:
    static bool one(Engine& e, const One& c) {
        if (c.kind == 1) return e.flag(c.flag.label, c.flag.value);
        if (c.kind == 2) return e.hasItem(c.flag.label) == (c.flag.value != 0);
        KROL_FALLBACK("chunk.conversation.condition_kind", std::to_string(c.kind));
        return false;
    }
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (records/records_conversations.inc).
    std::string asText() const;
#endif
};

std::vector<ProgramReply> dataReplies(Engine& e, uint8_t who, uint8_t bye);
std::vector<ProgramReply> dataReplies(Engine& e, const std::string& who, const std::string& bye);

// A line of speech with its caption, then the player's replies. With cels,
// the speaker is animated from numbered pictures listed in a sheet.
class Conversation : public Record {
public:
    bool isConversation() const override { return true; }
    // later: the record of the games that keep no words in it: a line's words are those the text table has
    // under its sound's name. A sound named CONCAT stands for a list of sounds said one after another.
    // namedReplyFiles: game 16's, which names the files of the character's replies and goodbye where
    // the earlier form numbers the character (as in the original).
    // (countedSounds: game 17's, whose sounds are a counted list, the first said first, with no CONCAT to mark it; as
    // in the original.)
    explicit Conversation(bool cels, bool wordsFromTable = false, bool namedReplyFiles = false, bool countedSounds = false)
        : cels_(cels), wordsFromTable_(wordsFromTable || namedReplyFiles || countedSounds), namedReplyFiles_(namedReplyFiles || countedSounds), countedSounds_(countedSounds) {}
    ~Conversation() override {
        if (openCount_ && *openCount_ > 0) --*openCount_;
        if (boxAsks_) boxAsks_->push_back(false);
    }
    void read(In& in) override { throw Error("conversation read without an engine"); (void)in; }
    void readWith(In& in, Engine& e) override {
        if (wordsFromTable_) {
            if (countedSounds_) {
                const int16_t sounds = in.s16();
                for (int16_t i = 0; i < sounds; ++i) more_.push_back(in.name());
                sound_ = more_.empty() ? std::string("NO SOUND") : more_.front();
                if (!more_.empty()) more_.erase(more_.begin());
            } else {
                sound_ = in.name();
            }
            if (!countedSounds_ && sound_ == "CONCAT") {
                const uint16_t parts = in.u16();
                for (uint16_t i = 0; i < parts; ++i) {
                    const std::string part = in.name();
                    more_.push_back(part);
                }
                sound_ = more_.empty() ? std::string("NO SOUND") : more_.front();
                if (!more_.empty()) more_.erase(more_.begin());
                // (Game 14: four parts after the first at most; and one caption for the whole
                // line, the first part's words and each further part's after them, then the wait mark. Game 15 the
                // same, whose reader ends the game, through its error routine, on more than
                // four further parts: such a record is refused here.)
                if (e.has(Feature::fourFurtherSoundsMost) && more_.size() > 4) throw Error("a conversation line joins more than four further sounds");
                if (e.has(Feature::joinedSoundWords)) {
                    if (more_.size() > 4) more_.resize(4);
                    joinedText_ = e.conversationText(sound_);
                    for (const std::string& part : more_) joinedText_ += e.conversationText(part);
                    joinedText_ += "<w>";
                }
                // (Game 16: no limit on the parts; one caption made as the line starts: the
                // first part's words, or the game's missing-text form (from the package) followed by its name; then
                // each further part's words, a <n> before each when the text so far is not empty; a part with no
                // words adds nothing; no wait mark.)
                if (e.has(Feature::joinedSoundWordsOnLines)) {
                    joinedText_ = e.conversationText(sound_);
                    const std::string missing = joinedText_.empty() ? e.placedText("conversation", "missing_text") : std::string();
                    if (!missing.empty()) joinedText_ = missing + sound_;
                    for (const std::string& part : more_) {
                        const std::string words = e.conversationText(part);
                        if (words.empty()) continue;
                        if (!joinedText_.empty()) joinedText_ += "<n>";
                        joinedText_ += words;
                    }
                }
            }
            text_ = joinedText_.empty() ? e.conversationText(sound_) : joinedText_;
            // (Game 16: the line's first and end rows of its sheet, four bytes each. Games 13
            // to 15, 17 and 18 the same; games 13 to 15 hold -1 and -1 in every line.)
            if (e.has(Feature::lineSheetRows)) {
                rowFirst_ = in.s32();
                rowEnd_ = in.s32();
            } else {
                in.skip(8);
            }
            if (namedReplyFiles_) {
                replyFile_ = in.name();
                goodbyeFile_ = in.name();
            } else {
                extraReplies_ = in.u8();
                goodbye_ = in.u8();
            }
            next_.scene = in.u16();
            next_.frame = in.u16();
            next_.continueSound = true;
            hasNextScene_ = next_.scene != kNoScene && !(countedSounds_ && next_.scene == 0x7FFF);
            replies_.resize(in.u16());
            for (Reply& r : replies_) {
                r.sound = in.name();
                r.text = e.conversationText(r.sound);
                r.scene = in.u16();
                r.conditions.read(in);
            }
            effects_.resize(in.u16());
            for (Effect& f : effects_) {
                f.kind = in.u8();
                f.flag.label = in.s16();
                f.flag.value = in.u8();
            }
            return;
        }
        if (cels_) {
            sheet_ = in.name();
            in.skip(66);  // the two picture archives; pictures are found by name
            lastFrame_ = in.u16();
        }
        sound_ = in.name();
        volume_ = in.u16();
        text_ = e.conversationText(in.name());
        extraReplies_ = in.u8();
        goodbye_ = in.u8();
        hasNextScene_ = in.u8() == 1;
        next_.scene = in.u16();
        next_.frame = in.u16();
        next_.continueSound = true;
        replies_.resize(in.u16());
        for (size_t i = 0; i < replies_.size(); ++i) {
            Reply& r = replies_[i];
            try {
                r.conditions.read(in);
                r.text = e.conversationText(in.name());
                r.sound = in.name();
                r.scene = in.u16();
            } catch (const Error&) {
                // (Games 10 and 11: its reader has no bound and reads such replies from
                // whatever follows the record in memory; the condition loader then finds a leftover that is not whole
                // conditions and the game ends with its message as the scene loads (see loadRecord).)
                if (!e.has(Feature::conversationReadsPastEnd)) throw;
                throw RecordOverrun("conversation " + description + ": its replies run past its end");
            }
        }
        effects_.resize(in.u16());
        for (Effect& f : effects_) {
            f.conditions.read(in);
            f.kind = in.u8();
            f.flag.label = in.s16();
            f.flag.value = in.u8();
        }
    }
    void execute(Engine& e) override {
        // Another conversation has the floor. (Games 10 to 12: the record's start waits,
        // trying again each frame, until the conversation up ends or the scene goes. Games 13 to 15:
        // the record is ended at once, never said; game 13, with the makers' DebugOutput setting on, first shows its
        // warning in the framework's plain box (OK alone, the exclamation mark, the application's title), the scene's
        // number in it, its words from the package. Krolmeister's hidden DebugOutput setting logs it and shows it in
        // the platform's box.)
        if (e.conversationBusy(this)) {
            if (state == State::Begin && e.has(Feature::busyConversationEnds)) {
                if (e.has(Feature::busyConversationWarning) && e.debugOutput()) {
                    std::string warning = e.placedText("program-error", "two_conversations");
                    const size_t at = warning.find("%d");
                    if (at != std::string::npos) warning.replace(at, 2, std::to_string(e.currentScene().scene));
                    if (!warning.empty()) {
                        e.log("DebugOutput: the conversations' warning box: " + warning);
                        e.showProgramBox(warning, e.placedText("conditions", "caption"), BoxShower::Mark::Warning);
                    }
                }
                finish();
            }
            return;
        }
        switch (state) {
            case State::Begin:
                // (Game 17: a conversation opening counts itself among those open, and its
                // record going takes itself away; the conversation box shows while any is open, on any stream. Game 18
                // the same.)
                if (e.has(Feature::convoBoxWhileOpen) && !openCount_) {
                    openCount_ = e.openConversations();
                    ++*openCount_;
                }
                // (Game 16: no count; each line shows the box as it starts, and a started
                // line's record hides it as it goes, the inventory button enabled again.)
                if (e.has(Feature::convoBoxPerLine)) {
                    boxAsks_ = e.convoBoxAsks();
                    boxAsks_->push_back(true);
                }
                e.setTalking(this);
                e.clearReplyMarks();  // (games 1 to 10: a conversation's start clears the reply marks)
                // (Games 11 and 12: a line with a film (type 62) starts its sound a frame
                // after the record begins, with the film's first picture; the others at once.)
                framesBeforeFilm_ = e.has(Feature::lineFilmStartsLate) ? (type == 62 ? 2 : 1) : 0;
                if (framesBeforeFilm_ != 2) e.playSound(sound_, speechChannel(e), 1, volume_);
                e.showText(Engine::TextKind::Conversation, text_, true);
                e.setHeldItem(-1);
                shown_.clear();
                saying_ = 0;
                replyWaitsForLine_ = false;
                for (size_t i = 0; i < replies_.size(); ++i) {
                    if (replies_[i].conditions.hold(e)) shown_.push_back(i);
                }
                addProgramReplies(e);
                // (Game 11: the replies are written with the line as the record begins, and
                // answer from the line's start: a reply chosen while the line plays ends it at once. Games 12 to 15:
                // the replies answer from the line's start too, a reply chosen while it plays kept until it is over.)
                cut_ = false;
                e.takeTextBoxClick();
                if (e.has(Feature::repliesFromLineStart) && !shown_.empty()) {
                    std::vector<std::string> lines;
                    for (size_t i : shown_) lines.push_back(replies_[i].text);
                    e.setChoices(std::move(lines));
                }
                // A later conversation has speech pictures if there is a sheet under its sound's name. (Game 16:
                // only a type-57 record looks its sheet up; a type-58 one never does, so a
                // sheet left under its sound's name is never opened.)
                if (wordsFromTable_) {
                    sheet_ = sound_;
                    const bool gated = e.has(Feature::sheetOnlyForType57);  // (games 13 to 17)
                    cels_ = (!gated || type == 57) && e.resources().has(sheet_);
                }
                // (Games 13 to 16: a type-57 line looks up its sheet and what the sheet
                // names (pictures in 13 and 14, pictures or films in 15, films in 16) as it starts, and the game ends
                // if the sheet or one of those cannot be had. Games 13 and 14 look each Cal file the sheet names up
                // among those the boot file's PCAL chunk loaded beforehand, and end the game when one is not there;
                // no game's sheet a record can reach names another. Games 16 and 17 end it through the error routine,
                // its error and module the game's own text, from the package: the routine's box shows only
                // with the makers' DebugOutput setting on (see Engine::endProgram). The film's index in its error is
                // the film's place in the sheet's list, from 0. The reason the sheet's error gives after its
                // name is the file manager's text for a file not found, the sheet's name in capitals in it (16: and the
                // archive's name after it) (the archive's other failures cannot come about in a package).)
                if (e.has(Feature::missingSheetEndsByError) && type == 57) {
                    if (!cels_) {
                        const std::string reason = Engine::fillForm(e.placedText("conversation", "no_file"), {}, {soundInCapitals()});
                        const std::string error = Engine::fillForm(e.placedText("conversation", "no_sheet"), {}, {sound_, reason});
                        e.endProgram("conversation sheet " + sound_ + " is not in the game", error,
                                     e.placedText("conversation", "module"));
                        finish();
                        return;
                    }
                    loadSheet(e);
                    const std::vector<std::string> named = {bodyFilm_, headFilm_};
                    for (size_t at = 0; at < named.size(); ++at) {
                        const std::string& film = named[at];
                        if (film.empty() || e.resources().hasVideo(film)) continue;
                        e.endProgram("conversation sheet " + sheet_ + " names a film the game does not have: " + film,
                                     Engine::fillForm(e.placedText("conversation", "no_film"), {uint32_t(at)}, {film}),
                                     e.placedText("conversation", "module"));
                        finish();
                        return;
                    }
                }
                {
                    const bool opensAll = e.has(Feature::sheetOpenedAtStart) && type == 57;
                    if (opensAll && !cels_) {
                        const std::string reason = e.has(Feature::sheetErrorNamesArchive)
                            ? Engine::fillForm(e.placedText("conversation", "not_found"), {}, {soundInCapitals(), e.placedText("conversation", "tree")})
                            : std::string();
                        const std::string error = e.has(Feature::sheetErrorNamesArchive)
                            ? Engine::fillForm(e.placedText("conversation", "no_sheet"), {}, {sound_, reason})
                            : std::string();
                        e.endProgram("conversation sheet " + sound_ + " is not in the game", error,
                                     e.placedText("conversation", "module"));
                        finish();
                        return;
                    }
                    if (cels_ && e.has(Feature::sheetLoadedAtLineStart)) loadSheet(e);
                    const bool preloaded = e.has(Feature::preloadedCalFiles);
                    if (opensAll && preloaded) {
                        const std::vector<std::string>& listed = e.boot().preloadedCals;
                        for (const std::string& cal : calFiles_) {
                            if (std::find(listed.begin(), listed.end(), lowerAscii(cal)) != listed.end()) continue;
                            e.endProgram("conversation sheet " + sheet_ + " names a Cal file not loaded beforehand: " + cal);
                            finish();
                            return;
                        }
                    } else if (opensAll) {
                        std::vector<std::string> named = {bodyFilm_, headFilm_};
                        for (const SheetFilm& f : sheetFilms_) named.push_back(f.name);
                        for (const auto& frame : frames_) {
                            for (const std::string& name : frame) named.push_back(name);
                        }
                        for (size_t at = 0; at < named.size(); ++at) {
                            const std::string& film = named[at];
                            if (film.empty() || e.resources().hasVideo(film) || e.resources().has(film)) continue;
                            // (Game 16: a film of the sheet's list, by its place in it, with the error's words.)
                            const bool listed = e.has(Feature::sheetFilmListErrors) && at >= 2 && at < 2 + sheetFilms_.size();
                            e.endProgram("conversation sheet " + sheet_ + " names a film or picture the game does not have: " + film,
                                         listed ? Engine::fillForm(e.placedText("conversation", "cal_index"), {uint32_t(at - 2)}, {film})
                                                : std::string(),
                                         e.placedText("conversation", "module"));
                            finish();
                            return;
                        }
                    }
                }
                startMs_ = e.totalTimeMs();
                spokenMs_ = 0;
                phase_ = Phase::Speaking;
                state = State::Run;
                // (Games 11 and 12: the record's first frame ends here, the pop-up up and
                // the words written, nothing drawn of the line and main rendering left as it is; see below.)
                if (framesBeforeFilm_ > 0) break;
                [[fallthrough]];
            case State::Run:
                // (Games 11 and 12: a line with a film waits a frame for it, in which its
                // first picture is made and its sound starts; the frame after (one after the record's first for a
                // line with no film) its film runs, which turns main rendering on, and does so each frame while the
                // line plays. Until then the line's picture does not turn it on: see Engine::render.)
                if (framesBeforeFilm_ > 0 && --framesBeforeFilm_ > 0) {
                    e.playSound(sound_, speechChannel(e), 1, volume_);
                    drawCels(e, false);
                    break;
                }
                // (Games 13 to 15: each step of the line's run sets the main-rendering word,
                // before its further parts are looked at.)
                if (e.has(Feature::lineSetsRendering) && phase_ == Phase::Speaking) e.setMainRendering(true);
                drawCels(e);
                if (phase_ == Phase::Speaking && e.has(Feature::replyEndsLine) && !shown_.empty() && e.pickedChoice() >= 0) {
                    // (Game 11: a reply chosen while the line plays ends the line at once, its further parts unsaid.)
                    e.stopSound(speechChannel(e));
                    phase_ = Phase::Choosing;
                }
                if (phase_ == Phase::Speaking) {
                    // A click does not cut the line short: the original lets one only in a mode for its makers: with
                    // its "Fast Convo" mark the line counts as said at
                    // once when, in games 10 to 12, a reply is picked or, with no replies, the left button is held; in
                    // games 13 to 15 when a reply is clicked or, with none, the text box is.
                    if (e.fastConvoMark() && !cut_ && e.soundPlaying(speechChannel(e))) {
                        if (e.has(Feature::fastConvoByTextBox)) cut_ = shown_.empty() ? e.takeTextBoxClick() : e.pickedChoice() >= 0;
                        else cut_ = shown_.empty() ? e.pointerPressed() : e.pickedChoice() >= 0;
                        if (cut_) e.stopSound(speechChannel(e));
                    }
                    if (e.soundPlaying(speechChannel(e))) break;
                    if (cut_ && shown_.empty()) {
                        state = State::Trigger;
                        break;
                    }
                    // (Games 14 to 18: a line of the kind with a character film or sheet
                    // (type 57) says only its first part and goes on to the replies, no further sheet looked up; the
                    // others say their parts one after another with nothing drawn.)
                    const bool firstPartOnly = type == 57 && e.has(Feature::firstPartOnly);
                    if (saying_ < more_.size() && !firstPartOnly && !cut_) {
                        const std::string& part = more_[saying_++];
                        e.playSound(part, speechChannel(e), 1, volume_);
                        if (joinedText_.empty()) e.showText(Engine::TextKind::Conversation, e.conversationText(part), true);
                        // (The speech pictures of a further part: its own sheet if it has one, followed from
                        // its start. With none, the pose the last part ended on is held: the picture is
                        // worked out from how far the sound has played, and a new sound begins at zero,
                        // which would send the character back to the first pose of the part before. No game
                        // reaches this with a sheet: games 11's and 12's lines have one sound each (their records
                        // name one, and neither game knows a joined line), and games 14 to 18 say only the
                        // first part of a line with a sheet.)
                        if (cels_ && wordsFromTable_ && e.resources().has(part)) {
                            sheet_ = part;
                            loadSheet(e);
                            celFrame_ = -1;
                            spokenMs_ = 0;
                            holdPose_ = false;
                        } else {
                            holdPose_ = true;
                        }
                        break;
                    }
                    if (shown_.empty()) {
                        // (Games 16 to 18, a type-57 line: over only once its films and rows are, see lineOver; games
                        // 17 and 18 end a line by the same test as game 16.)
                        if (e.has(Feature::replyWaitsForLine) && type == 57 && !lineOver()) break;
                        // (Games 13 to 15, a type-57 line: over only once its sheet's last picture is shown; after
                        // its sound the picture goes on by one each pass, see drawCels and drawFilmSheet.)
                        if (e.has(Feature::celLineEndsAtLastFrame) && type == 57 && !celsAtLast()) break;
                        state = State::Trigger;
                        break;
                    }
                    if (!e.has(Feature::repliesFromLineStart)) {  // (games 10 to 15's are up from the line's start)
                        std::vector<std::string> lines;
                        for (size_t i : shown_) lines.push_back(replies_[i].text);
                        e.setChoices(std::move(lines));
                    }
                    phase_ = Phase::Choosing;
                } else if (phase_ == Phase::Choosing) {
                    // (Game 10: else the first reply mark set, which the makers' sheet may set.)
                    const int pick = e.pickedChoice() >= 0 ? e.pickedChoice() : e.markedReply();
                    if (pick < 0 || size_t(pick) >= shown_.size()) break;
                    picked_ = int(shown_[size_t(pick)]);
                    // (Game 11: a click on a reply only sets its flag; the reply's sound is
                    // played with no text written, captions on or off, and the box keeps the replies (and the
                    // character's words) until the conversation's end. Here the replies stay drawn; a further pick
                    // is not taken, as the conversation no longer asks for one.)
                    // (Game 17: the reply's sound is played and every other reply is disabled;
                    // no text is set or cleared, captions on or off, and all the replies stay shown until the end.
                    // Games 16 and 18 the same: game 16 stops the line's channel 12 first
                    // and plays the reply on channel 13; game 18 plays it on channel 25.)
                    // (Games 12 to 15: the click on a reply only marks it, and after the
                    // pick the reply's sound is played and nothing writes the box or clears it, captions on or off,
                    // so it stays as it was.)
                    const bool boxKept = e.has(Feature::replyBoxKept);
                    if (e.has(Feature::replyDisablesOthers)) {
                        if (e.has(Feature::replyStopsLineChannel)) e.stopSound(12);
                        e.disableChoicesBut(pick);
                    } else if (!e.has(Feature::replyOnlySetsFlag) && !boxKept) {
                        e.setChoices({});
                        e.showText(Engine::TextKind::Conversation, replies_[size_t(picked_)].text, true);
                    }
                    // (Game 16: a type-57 line's reply is said once the line is over, its films
                    // and rows ended (lineOver), the line's own channel quiet. Games 17 and 18 the
                    // same.)
                    replyWaitsForLine_ = e.has(Feature::replyWaitsForLine) && type == 57 && !lineOver();
                    if (!replyWaitsForLine_) e.playSound(replies_[size_t(picked_)].sound, replyChannel(e), 1, volume_);
                    phase_ = Phase::Replying;
                } else {
                    if (replyWaitsForLine_) {
                        if (!lineOver()) break;
                        replyWaitsForLine_ = false;
                        e.playSound(replies_[size_t(picked_)].sound, replyChannel(e), 1, volume_);
                        break;
                    }
                    // (Games 13 to 15 with the line cut: the player's reply sound is stopped as soon as it is found
                    // playing.)
                    if (cut_ && e.has(Feature::cutStopsReply)) e.stopSound(replyChannel(e));
                    if (!e.soundPlaying(replyChannel(e))) state = State::Trigger;
                }
                break;
            case State::Trigger:
                for (const Effect& f : effects_) {
                    if (!f.conditions.hold(e)) continue;
                    if (f.kind == 1) {
                        e.setFlag(f.flag);
                    } else if (f.kind == 2) {
                        if (f.flag.value) e.addItem(f.flag.label); else e.removeItem(f.flag.label);
                    }
                }
                // (Games 11 and 12: the record's end turns main rendering off, so nothing
                // is shown until the next line's film starts or another record draws: see Engine::render.)
                if (e.has(Feature::endTurnsRenderingOff)) e.setMainRendering(false);
                e.showCaption("");
                e.setChoices({});
                // (Game 10: with the makers' "End Convo" mark set, the
                // conversation's end goes back to the scene pushed, after the effects, in place of its own change.)
                if (e.endConvoMark()) {
                    e.popScene();
                } else if (picked_ >= 0) {
                    SceneChange to;
                    to.scene = replies_[size_t(picked_)].scene;
                    to.continueSound = true;
                    e.changeScene(to);
                } else if (hasNextScene_) {
                    e.changeScene(next_);
                } else {
                    e.setTalking(nullptr);  // it led nowhere: the next conversation in the scene may follow
                }
                // (Games 13 to 15: the record's full end clears the main-rendering word after
                // its pop or change of scene, whichever it made, so a pop's word does not stand.)
                if (e.has(Feature::fullEndClearsRendering)) e.setMainRendering(false);
                finish();
                break;
        }
    }

private:
    enum class Phase { Speaking, Choosing, Replying };
    // (Games 17 and 18: a conversation's line, its first sound as its further parts, is
    // said on channel 24 and the reply picked on 25. The other engines: 12 and 13.)
    static int speechChannel(const Engine& e) { return e.has(Feature::speechOnChannels24And25) ? 24 : 12; }
    static int replyChannel(const Engine& e) { return e.has(Feature::speechOnChannels24And25) ? 25 : 13; }
    static constexpr int32_t kCelZ = 500;
    struct Reply {
        Conditions conditions;
        std::string text, sound;
        uint16_t scene = kNoScene;
    };
    struct Effect {
        Conditions conditions;
        uint8_t kind = 0;
        Flag flag;
    };

    // Replies that depend on the story so far, and the goodbye line, are decided
    // by routines in the game's own program, which the player's package carries and the engine runs.
    void addProgramReplies(Engine& e) {
        std::vector<ProgramReply> extra;
        if (ExeLogic* logic = e.programLogic()) {
            extra = logic->replies(e, extraReplies_);
            if (std::optional<ProgramReply> bye = logic->goodbye(e, goodbye_)) extra.push_back(*bye);
        } else if (!namedReplyFiles_) {
            // (A character asked for (below 10) that neither the program's logic nor a reply scene of the boot serves.)
            const auto served = [](const std::vector<uint16_t>& scenes, uint8_t c) { return c < scenes.size() && scenes[c] != kNoScene; };
            if (extraReplies_ < 10 && !served(e.boot().replyScenes, extraReplies_)) KROL_FALLBACK("chunk.conversation.no_reply_source", "replies " + std::to_string(extraReplies_));
            if (goodbye_ < 10 && !served(e.boot().goodbyeScenes, goodbye_)) KROL_FALLBACK("chunk.conversation.no_reply_source", "goodbye " + std::to_string(goodbye_));
        }
        // The later games keep these as records in a scene of the character's own.
        for (const ProgramReply& p : namedReplyFiles_ ? dataReplies(e, replyFile_, goodbyeFile_) : dataReplies(e, extraReplies_, goodbye_)) {
            extra.push_back(p);
        }
        // (Game 12: a reply is added to the list only while it holds fewer than 30, and
        // not when its words (their first 400 letters, compared without regard to case) are those of a reply already in
        // it, whatever its sound or scene.)
        const bool replyListLimit = e.has(Feature::replyListLimit);
        const auto caseless400 = [](const std::string& a, const std::string& b) {
            for (size_t i = 0; i < 400; ++i) {
                const char x = i < a.size() ? a[i] : '\0', y = i < b.size() ? b[i] : '\0';
                const char lx = x >= 'A' && x <= 'Z' ? char(x + 32) : x, ly = y >= 'A' && y <= 'Z' ? char(y + 32) : y;
                if (lx != ly) return false;
                if (x == '\0') return true;
            }
            return true;
        };
        // (Games 13 to 15: the list is made afresh as the line begins,
        // the record's own replies that hold, then every one of the reply scene that holds, then the goodbye, each
        // pushed on its end with no limit and none dropped, the same sound and scene included.)
        const bool replyListFresh = e.has(Feature::replyListFresh);
        if (replyListFresh) {
            if (ownReplies_ == SIZE_MAX) ownReplies_ = replies_.size();
            shown_.erase(std::remove_if(shown_.begin(), shown_.end(), [&](size_t k) { return k >= ownReplies_; }), shown_.end());
            if (replies_.size() > ownReplies_) replies_.resize(ownReplies_);
        }
        for (const ProgramReply& p : extra) {
            const std::string words = e.conversationText(p.sound);
            if (replyListLimit && shown_.size() + 1 > 30) continue;
            const bool known = replyListFresh ? false : replyListLimit ? std::any_of(shown_.begin(), shown_.end(), [&](size_t k) {
                return k < replies_.size() && caseless400(replies_[k].text, words);
            }) : std::any_of(replies_.begin(), replies_.end(), [&](const Reply& r) {
                return r.sound == p.sound && r.scene == p.scene;
            });
            if (known) continue;
            Reply r;
            r.text = words;
            r.sound = p.sound;
            r.scene = p.scene;
            replies_.push_back(std::move(r));
            shown_.push_back(replies_.size() - 1);
        }
    }

    // The line's sound name in capitals, as the file manager's error gives a file's name (games 16 and 17).
    std::string soundInCapitals() const {
        std::string capitals = sound_;
        for (char& c : capitals) c = char(c >= 'a' && c <= 'z' ? c - 32 : c);
        return capitals;
    }

    void loadSheet(Engine& e) {
        frames_.clear();
        calFiles_.clear();
        try {
            const Bytes sheet = e.resources().data(sheet_);
            In in(sheet);
            // Game 16's sheets name two films, the body's and the head's, and where each is
            // drawn; each frame gives the body film's frame to show (the head film is shown frame by frame with the
            // line). Laid out as the game's sheets are: their lengths agree with it, frames of 24 bytes.
            // Game 15's have the same head, but name a picture archive for the body, and each frame (of 140 bytes,
            // room for four names) names the body's picture in it. The head is a film as above while the character
            // speaks; while they listen the sheet names a picture archive for the head too, and each frame names the
            // head's picture second.
            if (sheet.size() >= kFilmSheetHeader && std::equal(sheet.begin(), sheet.begin() + 6, "XSHEET")) {
                in.seek(34);
                const uint16_t count = in.u16();
                if (sheet.size() == kFilmSheetHeader + size_t(count) * 140) {
                    in.seek(38 + 33);
                    bodyFilm_.clear();
                    headFilm_ = in.name();
                    in.seek(170);
                    for (Rect* r : {&bodyPlace_, &headPlace_}) {
                        r->left = in.s32();
                        r->top = in.s32();
                        r->right = in.s32();
                        r->bottom = in.s32();
                    }
                    in.seek(234);
                    frameMs_ = std::max<uint16_t>(in.u16(), 1);
                    bodyCels_.clear();
                    headCels_.clear();
                    for (uint16_t i = 0; i < count; ++i) {
                        in.seek(kFilmSheetHeader + size_t(i) * 140);
                        bodyCels_.push_back(in.name());
                        headCels_.push_back(in.name());
                    }
                    lastFrame_ = count > 0 ? uint16_t(count - 1) : 0;
                    filmSheet_ = true;
                    headFilmAt_ = -1;
                    headFilmMissing_ = false;
                    headNow_.reset();
                    headVideo_.reset();
                    bodyCel_ = Picture{};
                    headCel_ = Picture{};
                    headFilmAlone_ = e.has(Feature::sheetHeadFilmPlaysAlone);
                    headFilmStartMs_ = -1;
                    headFilmDone_ = false;
                    headPictureRow_ = false;
                    return;
                }
                if (sheet.size() == kFilmSheetHeader + size_t(count) * 24 && e.has(Feature::filmSheets)) {
                    // (Game 16: the header names up to four films, each with its place; every
                    // film is opened, and each row of six numbers gives each film, by its column, the frame to show,
                    // -1 leaving that film to play on by itself. Games 17 and 18 the same: the
                    // films' count, the frames by column, the line's rows from its sound's time or one a pass, the
                    // films left at -1 started with the line and the line done when they are; every sheet of game 17
                    // names two films, the body's and the head's, the head's column mostly -1. Their line's end
                    // waiting for those films is game 16's only here.)
                    bodyCels_.clear();
                    sheetFilms_.clear();
                    sheetFilmRow_ = -1;
                    in.seek(36);
                    const uint16_t films = std::min<uint16_t>(in.u16(), 4);
                    for (uint16_t f = 0; f < films; ++f) {
                        SheetFilm film;
                        in.seek(38 + size_t(f) * 33);
                        film.name = in.name();
                        in.seek(170 + size_t(f) * 16);
                        film.place.left = in.s32();
                        film.place.top = in.s32();
                        film.place.right = in.s32();
                        film.place.bottom = in.s32();
                        sheetFilms_.push_back(std::move(film));
                    }
                    in.seek(234);
                    frameMs_ = std::max<uint16_t>(in.u16(), 1);
                    for (uint16_t i = 0; i < count; ++i) {
                        in.seek(kFilmSheetHeader + size_t(i) * 24);
                        for (uint16_t f = 0; f < 6; ++f) {
                            const int32_t n = in.s32();
                            if (f < sheetFilms_.size()) sheetFilms_[f].frames.push_back(n);
                        }
                    }
                    lastFrame_ = count > 0 ? uint16_t(count - 1) : 0;
                    filmSheet_ = true;
                    return;
                }
                if (sheet.size() == kFilmSheetHeader + size_t(count) * 24) {
                    bodyCels_.clear();
                    sheetFilms_.clear();
                    in.seek(38);
                    bodyFilm_ = in.name();
                    headFilm_ = in.name();
                    in.seek(170);
                    for (Rect* r : {&bodyPlace_, &headPlace_}) {
                        r->left = in.s32();
                        r->top = in.s32();
                        r->right = in.s32();
                        r->bottom = in.s32();
                    }
                    in.seek(234);
                    frameMs_ = std::max<uint16_t>(in.u16(), 1);
                    in.seek(kFilmSheetHeader);
                    bodyFrames_.clear();
                    for (uint16_t i = 0; i < count; ++i) {
                        bodyFrames_.push_back(in.s32());
                        in.skip(20);
                    }
                    lastFrame_ = count > 0 ? uint16_t(count - 1) : 0;
                    filmSheet_ = true;
                    headFilmAt_ = -1;
                    headNow_.reset();
                    headVideo_.reset();
                    return;
                }
            }
            // The sheet's second form lists four pictures to a frame (two people, each a body and a head) and
            // names the picture archives they are in before the frames (see readCelSheet).
            CelSheet read = readCelSheet(sheet);
            calFiles_ = std::move(read.archives);
            frameMs_ = read.frameMs;
            frames_ = std::move(read.frames);
            const size_t count = frames_.size();
            if (wordsFromTable_) lastFrame_ = count > 0 ? uint16_t(count - 1) : 0;
        } catch (const Error& ex) {
            e.log("conversation sheet " + sheet_ + " could not be read: " + ex.what());
            frames_.clear();
        }
    }

    // turnsRenderingOn: whether the pictures drawn turn main rendering on (see Drawable).
    void drawCels(Engine& e, bool turnsRenderingOn = true) {
        if (filmSheet_) {
            drawFilmSheet(e);
            return;
        }
        if (frames_.empty()) return;
        const size_t last = std::min<size_t>(lastFrame_, frames_.size() - 1);
        // The picture follows the voice: which one shows is worked out from how far the line has played, as
        // the original does, so the two cannot drift apart. Once the line is over the last picture stays.
        const int64_t spoken = e.mixer().positionMs(speechChannel(e));
        if (holdPose_) spokenMs_ = UINT32_MAX;
        else if (spoken >= 0) spokenMs_ = uint32_t(spoken);
        else if (phase_ != Phase::Speaking) spokenMs_ = UINT32_MAX;
        size_t at = std::min<size_t>(spokenMs_ / frameMs_, last);
        if (stepsAfterSound(e, spoken)) at = std::min<size_t>(size_t(celFrame_) + 1, last);
        if (int64_t(at) != celFrame_) {
            celFrame_ = int64_t(at);
            // The body is drawn before the head.
            // (Game 13: the slots in order, 0 first, with no swap of each pair.)
            const bool slotOrder = e.has(Feature::slotsInOrder);
            for (size_t layer = 0; layer < 4; ++layer) {
                // of each pair, the second is drawn first
                const std::string& name = frames_[at][slotOrder ? layer : layer ^ 1];
                try {
                    if (!name.empty() && e.resources().has(name)) celsNow_[layer] = e.resources().picture(name);
                } catch (const Error&) {
                    // keep the previous picture
                }
            }
        }
        for (size_t layer = 0; layer < 4; ++layer) {
            const Picture& p = celsNow_[layer];
            if (!p.surface) continue;
            Drawable d{kCelZ + int32_t(layer), p.surface, p.source, p.dest.left, p.dest.top};
            d.turnsRenderingOn = turnsRenderingOn;
            e.draw(d);
        }
    }

    // (Game 16's sheets: see loadSheet. Each film is opened to play once over the line's rows
    // taken as its frames: from the first row (-1 as 0) to the end row, the film's last frame when the end row is -1
    // (kept within the film). It is set at once to the first row's frame (the first row itself when that is -1), and
    // again only as the row changes, to each film whose column in the new row is not -1. Between those it plays on by
    // itself at its own rate, a frame after the film's last being its first; on its end frame it is done and paused
    // there for good, a later row still setting the frame it shows.)
    void drawSheetFilms(Engine& e) {
        const int64_t spoken = e.mixer().positionMs(speechChannel(e));
        if (holdPose_) spokenMs_ = UINT32_MAX;
        else if (spoken >= 0) spokenMs_ = uint32_t(spoken);
        else if (phase_ != Phase::Speaking) spokenMs_ = UINT32_MAX;
        // (Game 16: while the line's sound plays the row is the time since it began over the frame
        // time, counted from row 0 whatever the line's first row, and held at its end row, or at the sheet's last row
        // when the end row is -1. The first row (-1 taken as 0) is only where the films are set as the line opens.)
        const size_t first = rowFirst_ < 0 ? 0 : size_t(rowFirst_);
        const size_t stop = rowEnd_ < 0 ? size_t(lastFrame_) : std::min<size_t>(size_t(rowEnd_), lastFrame_);
        const size_t steps = spokenMs_ / frameMs_;
        size_t at = std::min<size_t>(steps, stop);
        // (Game 16: with the line's channel quiet the row goes on by one each pass, held at the
        // end row, so that the line can come to its end row after its sound.)
        if (spoken < 0 && !holdPose_ && sheetFilmRow_ >= 0) at = std::min<size_t>(size_t(sheetFilmRow_) + 1, stop);
        for (size_t f = 0; f < sheetFilms_.size(); ++f) {
            SheetFilm& film = sheetFilms_[f];
            if (film.missing) continue;
            try {
                if (!film.video) film.video = e.resources().video(film.name);
                if (!film.video) {
                    std::string all;
                    for (const SheetFilm& other : sheetFilms_) all += (all.empty() ? "" : ", ") + other.name;
                    e.log("conversation films " + all + " could not be shown: the game has no film named " + film.name);
                    film.missing = true;
                    continue;
                }
                const uint32_t frames = film.video->frameCount();
                if (frames == 0) continue;
                const uint32_t endFrame = rowEnd_ < 0 ? frames - 1 : std::min<uint32_t>(uint32_t(rowEnd_), frames - 1);
                const int32_t wanted = at < film.frames.size() ? film.frames[at] : -1;
                if (!film.sought || (int64_t(at) != sheetFilmRow_ && wanted >= 0)) {
                    // (Not yet set: the frame of the first row's column, or the first row itself where that is -1, then
                    // the column of the row now drawn where that is not -1, as the game sets both in turn.)
                    const int32_t atFirst = first < film.frames.size() ? film.frames[first] : -1;
                    const int32_t to = wanted >= 0 ? wanted : film.sought ? -1 : atFirst >= 0 ? atFirst : int32_t(first);
                    if (to >= 0) {
                        film.setAt = std::min<uint32_t>(uint32_t(to), frames - 1);
                        film.setMs = e.totalTimeMs();
                    }
                    film.sought = true;
                }
                uint32_t frame = film.setAt;
                if (!film.done) {
                    // (Forward a frame at each of the film's own frame times, the last wrapping to the first, until
                    // the end frame.)
                    const uint32_t steps = film.video->frameAtMs(e.totalTimeMs() - film.setMs);
                    const uint32_t toEnd = film.setAt <= endFrame ? endFrame - film.setAt : frames - film.setAt + endFrame;
                    if (steps >= toEnd) {
                        frame = endFrame;
                        film.setAt = endFrame;
                        film.done = true;
                    } else {
                        frame = (film.setAt + steps) % frames;
                    }
                }
                if (int64_t(frame) != film.shownAt) {
                    film.now = std::make_shared<const Surface>(toSurface(film.video->frame(frame), keyed(e)));
                    film.shownAt = int64_t(frame);
                }
                if (film.now) e.draw({kCelZ + int32_t(f), film.now, film.now->bounds(), film.place.left, film.place.top});
            } catch (const Error& ex) {
                e.log("conversation film " + film.name + " could not be shown: " + ex.what());
                film.missing = true;
            }
        }
        sheetFilmRow_ = int64_t(at);
    }
    // (game 16's sheets: see loadSheet.)
    void drawFilmSheet(Engine& e) {
        if (!sheetFilms_.empty()) {
            drawSheetFilms(e);
            return;
        }
        const int64_t spoken = e.mixer().positionMs(speechChannel(e));
        if (holdPose_) spokenMs_ = UINT32_MAX;
        else if (spoken >= 0) spokenMs_ = uint32_t(spoken);
        else if (phase_ != Phase::Speaking) spokenMs_ = UINT32_MAX;
        // (Games 13 to 15: the row is the time since the line's sound began over the frame
        // time, from row 0, held at the line's end row (-1: the sheet's last); the first row only sizes the game's
        // store of frames read ahead.)
        const size_t stop = rowEnd_ < 0 ? size_t(lastFrame_) : std::min<size_t>(size_t(rowEnd_), lastFrame_);
        size_t at = std::min<size_t>(spokenMs_ / frameMs_, stop);
        if (stepsAfterSound(e, spoken)) at = std::min<size_t>(size_t(celFrame_) + 1, stop);
        if (int64_t(at) != celFrame_ && !bodyCels_.empty() && at < bodyCels_.size()) {
            celFrame_ = int64_t(at);
            try {
                const std::string& name = bodyCels_[at];
                if (!name.empty() && e.resources().has(name)) bodyCel_ = e.resources().picture(name);
                const std::string head = at < headCels_.size() ? headCels_[at] : std::string();
                headPictureRow_ = !head.empty();
                if (!head.empty()) {
                    // (A listening line's head: a picture named by the frame.)
                    if (e.resources().has(head)) headCel_ = e.resources().picture(head);
                    headNow_.reset();
                } else if (headFilmAlone_) {
                    // (The head film goes on by its own clock: see stepHeadFilmAlone.)
                } else if (!headFilm_.empty() && !headFilmMissing_) {
                    if (!headVideo_) headVideo_ = e.resources().video(headFilm_);
                    if (!headVideo_) {
                        // (The body is still drawn: a missing head film takes only the head away.)
                        e.log("conversation head film " + headFilm_ + " is not in the game");
                        headFilmMissing_ = true;
                    } else if (at < headVideo_->frameCount() && int64_t(at) != headFilmAt_) {
                        headNow_ = std::make_shared<const Surface>(toSurface(headVideo_->frame(uint32_t(at)), keyed(e)));
                        headFilmAt_ = int64_t(at);
                        headCel_ = Picture{};
                    }
                }
            } catch (const Error& ex) {
                e.log("conversation pictures and film " + headFilm_ + " could not be shown: " + ex.what());
                filmSheet_ = false;
                return;
            }
        } else if (int64_t(at) != celFrame_ && at < bodyFrames_.size()) {
            celFrame_ = int64_t(at);
            try {
                const int32_t body = bodyFrames_[at];
                if (body >= 0) {
                    auto found = bodyCache_.find(body);
                    if (found == bodyCache_.end()) {
                        if (!bodyVideo_ || bodyVideoName_ != bodyFilm_) {
                            bodyVideo_ = e.resources().video(bodyFilm_);
                            // (Two of game 16's sheets name a body film it was shipped without.)
                            if (!bodyVideo_) throw Error("the game has no film named " + bodyFilm_);
                            bodyVideoName_ = bodyFilm_;
                            bodyCache_.clear();
                        }
                        if (uint32_t(body) < bodyVideo_->frameCount()) {
                            found = bodyCache_.emplace(body, std::make_shared<const Surface>(toSurface(bodyVideo_->frame(uint32_t(body)), keyed(e)))).first;
                        }
                    }
                    if (found != bodyCache_.end()) bodyNow_ = found->second;
                }
                if (!headFilm_.empty()) {
                    if (!headVideo_) headVideo_ = e.resources().video(headFilm_);
                    if (!headVideo_) throw Error("the game has no film named " + headFilm_);
                    if (at < headVideo_->frameCount() && int64_t(at) != headFilmAt_) {
                        headNow_ = std::make_shared<const Surface>(toSurface(headVideo_->frame(uint32_t(at)), keyed(e)));
                        headFilmAt_ = int64_t(at);
                    }
                }
            } catch (const Error& ex) {
                e.log("conversation films " + bodyFilm_ + ", " + headFilm_ + " could not be shown: " + ex.what());
                filmSheet_ = false;
                return;
            }
        }
        if (headFilmAlone_ && !bodyCels_.empty()) stepHeadFilmAlone(e);
        if (!bodyCels_.empty()) {
            if (bodyCel_.surface) e.draw({kCelZ, bodyCel_.surface, bodyCel_.source, bodyCel_.dest.left, bodyCel_.dest.top});
            if (headCel_.surface) e.draw({kCelZ + 1, headCel_.surface, headCel_.source, headCel_.dest.left, headCel_.dest.top});
        } else if (bodyNow_) {
            e.draw({kCelZ, bodyNow_, bodyNow_->bounds(), bodyPlace_.left, bodyPlace_.top});
        }
        if (headNow_) e.draw({kCelZ + 1, headNow_, headNow_->bounds(), headPlace_.left, headPlace_.top});
    }

    // (Game 15: the sheet's head film, a name that is no picture archive, is opened with the line and plays once by
    // its own rate from its first frame to its last, whatever the rows; it is done as its last frame is shown, and
    // stays on it. A row naming a head picture shows that instead. A film that cannot be opened is passed over.)
    void stepHeadFilmAlone(Engine& e) {
        if (headFilm_.empty() || headFilmMissing_) return;
        if (!headVideo_) {
            headVideo_ = e.resources().video(headFilm_);
            if (!headVideo_ || headVideo_->frameCount() == 0) {
                headVideo_.reset();
                headFilmMissing_ = true;
                return;
            }
        }
        const uint32_t now = e.totalTimeMs();
        if (headFilmStartMs_ < 0) headFilmStartMs_ = now;
        const uint32_t count = headVideo_->frameCount();
        const uint32_t at = std::min<uint32_t>(headVideo_->frameAtMs(uint64_t(now - uint32_t(headFilmStartMs_))), count - 1);
        if (at + 1 >= count) headFilmDone_ = true;
        if (headPictureRow_ || int64_t(at) == headFilmAt_) return;
        try {
            headNow_ = std::make_shared<const Surface>(toSurface(headVideo_->frame(at), keyed(e)));
            headFilmAt_ = int64_t(at);
            headCel_ = Picture{};
        } catch (const Error& ex) {
            e.log("conversation head film " + headFilm_ + " could not be shown: " + ex.what());
            headFilmMissing_ = true;
        }
    }

    // (Game 17: no color is keyed out; a film's cut-out is its own alpha plane.)
    static bool keyed(const Engine& e) { return e.has(Feature::celsKeyed); }

    static constexpr size_t kFilmSheetHeader = 238;
    struct SheetFilm {
        std::string name;
        Rect place;
        std::vector<int32_t> frames;  // by row
        std::unique_ptr<Video> video;
        std::shared_ptr<const Surface> now;
        int64_t shownAt = -1;
        uint32_t setAt = 0, setMs = 0;
        bool sought = false;  // set to a frame since it was opened
        bool done = false;    // it reached its end frame and was paused there
        bool missing = false;
    };
    std::vector<SheetFilm> sheetFilms_;  // (game 16) the sheet's films
    int32_t rowFirst_ = -1, rowEnd_ = -1;  // (games 13 to 18) the line's first and end rows of the sheet
    int64_t sheetFilmRow_ = -1;  // (game 16) the sheet's row its films were last drawn at
    // (game 16) a reply picked, its sound waiting for the line's films and rows to end
    bool replyWaitsForLine_ = false;

    // (Games 16 to 18: a type-57 line is over, with no replies or one picked, once every
    // film its row leaves to play by itself (column -1) is done and the row is the line's end row, the sheet's last
    // when it has none, whatever its sound; a film that could not be had is passed over.)
    bool lineOver() const {
        if (sheetFilms_.empty()) return true;
        const size_t stop = rowEnd_ < 0 ? size_t(lastFrame_) : std::min<size_t>(size_t(rowEnd_), lastFrame_);
        if (sheetFilmRow_ != int64_t(stop)) return false;
        for (const SheetFilm& film : sheetFilms_) {
            if (film.missing || !film.video) continue;
            const int32_t column = size_t(sheetFilmRow_) < film.frames.size() ? film.frames[size_t(sheetFilmRow_)] : -1;
            if (column == -1 && !film.done) return false;
        }
        return true;
    }
    // (Games 13 to 15: with the line's channel quiet, the picture goes on by one each pass from the one shown.)
    bool stepsAfterSound(const Engine& e, int64_t spoken) const {
        return e.has(Feature::celLineEndsAtLastFrame) && spoken < 0 && !holdPose_ && phase_ == Phase::Speaking && celFrame_ >= 0;
    }
    // (Games 13 to 15: the picture shown is the sheet's last, or the line's end row's; a line with no pictures is
    // over at once. Game 15: and its head film, playing by itself, is done.)
    bool celsAtLast() const {
        if (filmSheet_) {
            if (!sheetFilms_.empty()) return true;
            if (headFilmAlone_ && headVideo_ && !headFilmMissing_ && !headFilmDone_) return false;
            const size_t stop = rowEnd_ < 0 ? size_t(lastFrame_) : std::min<size_t>(size_t(rowEnd_), lastFrame_);
            const size_t count = !bodyCels_.empty() ? bodyCels_.size() : bodyFrames_.size();
            if (count == 0) return true;
            return celFrame_ == int64_t(std::min(stop, count - 1));
        }
        if (frames_.empty()) return true;
        return celFrame_ == int64_t(std::min<size_t>(lastFrame_, frames_.size() - 1));
    }
    bool filmSheet_ = false;
    std::string bodyFilm_, headFilm_, bodyVideoName_;
    Rect bodyPlace_, headPlace_;
    std::vector<int32_t> bodyFrames_;
    std::vector<std::string> bodyCels_, headCels_;  // (game 15's sheets: the body's and head's picture of each frame)
    Picture bodyCel_, headCel_;
    bool headFilmMissing_ = false;
    std::unique_ptr<Video> bodyVideo_, headVideo_;
    std::map<int32_t, std::shared_ptr<const Surface>> bodyCache_;
    std::shared_ptr<const Surface> bodyNow_, headNow_;
    int64_t headFilmAt_ = -1;
    // (game 15) the head film plays by its own clock (see stepHeadFilmAlone): when it began, whether it is done, and
    // whether the row shown names a head picture instead
    bool headFilmAlone_ = false, headFilmDone_ = false, headPictureRow_ = false;
    int64_t headFilmStartMs_ = -1;

    bool countedSounds_ = false;
    // (games 17, 18) the engine's count of open conversations, once this one has opened
    std::shared_ptr<int> openCount_;
    std::shared_ptr<std::vector<bool>> boxAsks_;  // (game 16) the engine's list of the box's asks,
                                                // once this one has started
    bool cels_, wordsFromTable_ = false;
    std::vector<std::string> more_;  // further sounds of a line said in parts
    std::string joinedText_;         // (game 14) the one caption of a line said in parts
    size_t saying_ = 0;
    int framesBeforeFilm_ = 0;  // (games 11 and 12) frames left before the line's film runs
    std::string sheet_, sound_, text_;
    uint16_t lastFrame_ = 0, volume_ = 100;
    uint8_t extraReplies_ = 0xFF, goodbye_ = 0xFF;  // character numbers; out of range means none
    bool namedReplyFiles_ = false;
    std::string replyFile_, goodbyeFile_;  // (namedReplyFiles)
    bool hasNextScene_ = false;
    SceneChange next_;
    std::vector<Reply> replies_;
    size_t ownReplies_ = SIZE_MAX;  // (games 13 to 15: how many of replies_ are the record's own, the rest added)
    std::vector<Effect> effects_;
    std::vector<size_t> shown_;
    int picked_ = -1;
    bool cut_ = false;  // (the "Fast Convo" cut: the line counted as said; cleared as a conversation starts)
    Phase phase_ = Phase::Speaking;
    uint32_t startMs_ = 0, spokenMs_ = 0;
    uint32_t frameMs_ = 66;
    std::vector<std::array<std::string, 4>> frames_;
    std::vector<std::string> calFiles_;  // the picture archives (Cal files) the sheet names
    int64_t celFrame_ = -1;
    bool holdPose_ = false;  // a further part of the line with no sheet of its own is being said
    std::array<Picture, 4> celsNow_;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (records/records_conversations.inc).
    void facts(std::vector<Fact>& out) const override;
    std::vector<uint16_t> choiceScenes() const override;
    static constexpr uint8_t kCharacters = 10;  // (as many as the boot data names reply scenes for)
#endif
};

// The replies and the goodbye that the game's data holds for the characters a conversation names.
namespace {

// The replies (or, with first, the one goodbye) whose conditions hold among the records of a file of the archive.
void offeredFrom(Engine& e, const std::string& name, bool first, std::vector<ProgramReply>& out) {
    if (name.empty()) return;
    if (!e.resources().has(name)) {
        if (name.rfind("NO_", 0) != 0) KROL_FALLBACK("chunk.conversation.data_replies_missing", name);  // (game 16: NO_... names no file: none)
        return;
    }
    std::vector<Chunk> chunks;
    try {
        chunks = parseChunks(e.resources().data(name));
    } catch (const Error&) {
        KROL_FALLBACK("chunk.conversation.data_replies_unreadable", name);
        return;
    }
    for (const Chunk& chunk : chunks) {
        if (chunk.tag != "ACT") continue;
        std::unique_ptr<Record> record = loadRecord(chunk.data, e);
        std::string sound;
        std::vector<uint16_t> to;
        if (!record || !record->reply(sound, to) || to.empty()) continue;
        evaluate(*record, e, false);
        if (!record->dependencies.satisfied) continue;
        // A goodbye leads to one of its scenes, picked by chance.
        const size_t pick = to.size() > 1 ? krol::UniformInt<size_t>(0, to.size() - 1)(e.random()) : 0;
        out.push_back({sound, to[pick]});
        if (first) return;
    }
}

}  // namespace

std::vector<ProgramReply> dataReplies(Engine& e, uint8_t who, uint8_t bye) {
    std::vector<ProgramReply> out;
    const auto scene = [](const std::vector<uint16_t>& scenes, uint8_t character) {
        return character >= scenes.size() || scenes[character] == kNoScene ? std::string() : "S" + std::to_string(scenes[character]);
    };
    offeredFrom(e, scene(e.boot().replyScenes, who), false, out);
    offeredFrom(e, scene(e.boot().goodbyeScenes, bye), true, out);
    return out;
}

// (game 16 names the files themselves.)
std::vector<ProgramReply> dataReplies(Engine& e, const std::string& who, const std::string& bye) {
    std::vector<ProgramReply> out;
    offeredFrom(e, who, false, out);
    offeredFrom(e, bye, true, out);
    return out;
}

// A count the early games keep in a word and read by its low byte alone, signed (games 1 to 9).
int lowCount(In& in) { return int(int8_t(in.u16() & 0xFF)); }

// The conversation of games 1 to 9 in its full form: the line (its sound and caption), the replies with a scene change
// and a flag each, scene branches and a flag list, as game 1 (type 50), game 2 (56 to 58) and games 3 to 9 (57 to 60)
// lay it out. Forms:
//  - kFilmPadded: game 1's 50: a film head of 61 bytes, the caption (1500), the line's sound, the replies' sound, 5
//    bytes, the scene change, 50 bytes; replies, branches and flags each with 50 bytes after the scene change.
//  - kFilm / kCelsShortNames / kSoundShortNames: game 2's 56 (a film head of 57), 57 (a cel head of 199) and 58: the
//    line's sound, the caption, the replies' sound, 5 bytes, the scene change and 2 bytes; 2 bytes after each scene
//    change.
//  - kCels / kSound and their keyed forms: games 3 to 9's 57 to 60: a cel head of 314 for 57 and 59, the line's sound,
//    the caption inline (1500) or by key (33), then as game 2's with the later units and the reply's text or key.
// The counts are words read by their low byte. The run (game 1's and 2's, read): the replies whose conditions hold
// are offered by their add rule (0 added unless a reply with the same words is shown, 1 moved to the end, 2 taken
// out); the character's program replies and goodbye are added after them; a reply clicked while the line is said is
// kept and taken when it is over; the reply's sound is said; then the flag list, the reply's flag, and the scene:
// the reply's (unless 9999), else the first branch that holds, else the record's own if its byte says so (1), else
// the scene pushed before if that byte says so (1), else none.
// Games 6 and 8 (rules6) (the same rules for 57 to 60, and in games 8 and 9 for 62 and 63
// too): the line on channel 12 and the reply on 13; a flag-list item entry adds the item for the value 1 and takes it
// away for any other; an item condition holds when the item's state (in the inventory 1, else 0) equals the value.
//  - kTerseCels / kTerse: games 8's and 9's terse records (62 with a short cel head, 63 without): the head, the
//    line's sound and volume, the caption's key, the reply and goodbye characters, whether it goes on and its scene,
//    the reply count (a word), the replies (conditions, key, sound, scene) and the flags; no branches. Run as the full
//    form with rules6.
// Game 9's full forms take rules6 too. Games 3, 4, 5 and 7 (rules3): the
// line on channel 12 and the reply on 13, the flag list's item entry and the item condition as rules6's.
// The pick (games 1 to 9, 2's and 8's by the same states): the reply
// clicked only marks its slot; nothing is written or cleared, the box keeping the line's words and the replies until
// the end, captions on or off.
class BranchingConversation : public Record {
public:
    enum Form { kFilmPadded, kFilm, kCelsShortNames, kSoundShortNames, kCels, kSound, kCelsKeyed, kSoundKeyed, kTerseCels, kTerse };
    enum Rules { kRulesBuilt, kStateRules, kStateRulesStrictCels };
    explicit BranchingConversation(Form form, Rules rules = kRulesBuilt)
        : form_(form), stateRulesStrictCels_(rules == kStateRulesStrictCels || form == kTerseCels || form == kTerse), stateRules_(rules == kStateRules) {}
    bool isConversation() const override { return true; }
    void read(In& in) override { throw Error("conversation read without an engine"); (void)in; }
    void readWith(In& in, Engine& e) override {
        if (form_ == kTerseCels || form_ == kTerse) {
            readTerse(in, e);
            return;
        }
        // (Game 2's 57 and 58 bear the names of games 3 to 9's: its units tell them apart.)
        if (in.units.smallSizes() && form_ == kCels) form_ = kCelsShortNames;
        if (in.units.smallSizes() && form_ == kSound) form_ = kSoundShortNames;
        const bool twoMeansSet = form_ == kFilmPadded || form_ == kFilm || form_ == kCelsShortNames || form_ == kSoundShortNames;
        const bool keyed = form_ == kCelsKeyed || form_ == kSoundKeyed;
        const size_t tail = form_ == kFilmPadded ? 50 : 2;
        palettedFilm_ = form_ == kFilmPadded && e.has(Feature::filmHeadWithPalette);
        if (form_ == kFilmPadded) {
            readFilmHead(in);
            text_ = in.pieces(1500);
            line_.readNormal(in);
        } else {
            if (form_ == kFilm) {
                readFilmHead(in);
            } else if (form_ == kCelsShortNames) {
                readCelHead(in, 10);  // (game 2's cel head of 199 bytes: names of 10)
            } else if (form_ == kCels || form_ == kCelsKeyed) {
                readCelHead(in, 33);
            }
            line_.readNormal(in);
            text_ = keyed ? e.conversationText(in.name()) : in.pieces(1500);
        }
        replySound_.readNormal(in);
        in.skip(1);  // (the clear mode: 0 in every record, the reply list emptied)
        replyCharacter_ = in.u8();
        goodbyeCharacter_ = in.u8();
        defaultNext_ = in.u8() == 1;
        popNext_ = in.u8() == 1;
        next_ = readChange(in);
        in.skip(tail);
        const int replies = lowCount(in);
        for (int i = 0; i < replies; ++i) {
            Reply r;
            r.conditions = readConditions(in);
            r.text = keyed ? e.conversationText(in.name()) : in.pieces(400);
            r.sound = in.name();
            r.rule = in.u8();
            r.change = readChange(in);
            r.flag.label = in.s16();
            r.flag.value = in.u8();
            in.skip(tail);
            replies_.push_back(std::move(r));
        }
        const int branches = lowCount(in);
        for (int i = 0; i < branches; ++i) {
            Branch b;
            b.conditions = readConditions(in);
            b.change = readChange(in);
            in.skip(tail);
            branches_.push_back(std::move(b));
        }
        const int flags = lowCount(in);
        for (int i = 0; i < flags; ++i) {
            FlagEffect f;
            f.conditions = readConditions(in);
            f.kind = in.u8();
            f.flag.label = in.s16();
            f.flag.value = in.u8();
            flags_.push_back(std::move(f));
        }
        twoMeansSet_ = twoMeansSet;
    }
    void readTerse(In& in, Engine& e) {
        if (form_ == kTerseCels) {
            // (The short cel head, in games 8 and 9: the sheet, the body's and the head's trees,
            // then the head's last frame; the rest takes the defaults: first frame 0, the drawing order 1, 0,
            // 2, 3, every override 1 (the cel's own rects).)
            cel_.sheet = in.name(33);
            cel_.trees[0] = in.name(33);
            cel_.trees[1] = in.name(33);
            cel_.first = 0;
            cel_.last = in.u16();
            cel_.order = {1, 0, 2, 3};
            cel_.overrides = {1, 1, 1, 1};
            cel_.read = true;
        }
        line_.name = in.name();
        line_.loops = 1;
        line_.volume = in.u16();
        replySound_.volume = line_.volume;
        text_ = e.conversationText(in.name());
        replyCharacter_ = in.u8();
        goodbyeCharacter_ = in.u8();
        defaultNext_ = in.u8() == 1;
        next_.scene = in.u16();
        next_.continueSound = true;
        const uint16_t replies = in.u16();
        for (uint16_t i = 0; i < replies; ++i) {
            Reply r;
            r.conditions = readConditions(in);
            r.text = e.conversationText(in.name());
            r.sound = in.name();
            // (The terse layout has no add rule: game 8 gives every terse reply rule 0,
            // added unless one with the same words is shown.)
            r.rule = 0;
            r.change.scene = in.u16();
            r.change.continueSound = true;
            replies_.push_back(std::move(r));
        }
        const int flags = lowCount(in);
        for (int i = 0; i < flags; ++i) {
            FlagEffect f;
            f.conditions = readConditions(in);
            f.kind = in.u8();
            f.flag.label = in.s16();
            f.flag.value = in.u8();
            flags_.push_back(std::move(f));
        }
    }
    void execute(Engine& e) override {
        if (e.conversationBusy(this)) return;
        switch (state) {
            case State::Begin: {
                // (Games 1 to 9: the line's start writes 1 into the
                // main-rendering word, and the record's end writes 0 after its change (below).)
                if (e.rendersByRecordWordsKeepScreen()) e.setMainRendering(true);
                e.setTalking(this);
                e.setHeldItem(-1);
                e.clearReplyMarks();  // (games 1 to 10: a conversation's start clears the reply marks)
                shown_.clear();
                for (const Reply& r : replies_) {
                    if (!holds(e, r.conditions)) continue;
                    auto same = std::find_if(shown_.begin(), shown_.end(), [&](const Reply& s) { return s.text == r.text; });
                    if (r.rule == 0) {
                        if (same == shown_.end()) shown_.push_back(r);
                    } else if (r.rule == 1) {
                        if (same != shown_.end()) shown_.erase(same);
                        shown_.push_back(r);
                    } else if (r.rule == 2) {
                        if (same != shown_.end()) shown_.erase(same);
                    }
                }
                addProgramReplies(e);
                // (Game V01: the set-up's Character Speech box off, the line's sound is neither
                // loaded nor played. Games 1 to 5 the same.)
                const bool boxes = speechBoxes(e);
                if (!boxes || e.settings().characterSpeech) e.playSound(line_.name, lineChannel(), line_.loops, line_.volume);
                startCels(e);
                drawCelsOrFilm(e);
                {
                    // (Game 1's 50: with Closed Captioning off the box is written from after the
                    // line's part (its "<o>" mark) only; on, the whole text.)
                    const size_t after = form_ == kFilmPadded && !e.closedCaptions() ? text_.find("<o>") : std::string::npos;
                    e.showText(Engine::TextKind::Conversation, after == std::string::npos ? text_ : text_.substr(after + 3), true);
                }
                std::vector<std::string> lines;
                for (const Reply& r : shown_) lines.push_back(r.text);
                e.setChoices(std::move(lines));
                // (Game V01: the text box on the frame is written from the whole caption field
                // and the replies shown with their sounds' names; see Engine::writeFrameTextBox.
                // Games 1 to 9 the same.)
                if ((palettedFilm_ || twoMeansSet_ || e.has(Feature::captionsInFrameWindow)) && e.frameTextBoxRead()) {
                    std::vector<std::pair<std::string, std::string>> box;
                    for (const Reply& r : shown_) box.emplace_back(r.text, r.sound);
                    e.writeFrameTextBox(text_, box);
                }
                saying_ = true;
                state = State::Run;
                break;
            }
            case State::Run:
                drawCelsOrFilm(e);
                if (saying_) {
                    // (Games 1 to 10: with the makers' "Fast
                    // Convo" mark the line counts as said at once: a reply clicked while it plays cuts it, and a line
                    // with no replies ends while the left button is held, else plays on to its end.)
                    const bool cut = e.fastConvoMark() && (shown_.empty() ? e.pointerPressed() : pickOf(e) >= 0);
                    // (Games 1 and 2: with a film or cels the line is said once its frame
                    // reaches the last; in game 2 also once its sound has ended; in game 1 only so, its frames counting
                    // on after the sound. The line's sound is stopped as the replies' turn ends it (a reply picked, or
                    // none to pick).)
                    // (Games 3 to 5: with Character Speech off the line is said
                    // once the head's clock reaches its last frame; a line with no head (58 and 60) at once.)
                    const bool unspokenLine = e.has(Feature::characterSpeechSetting) && !e.settings().characterSpeech;
                    const bool framed = cel_.at >= 0 && (film_ || !cel_.frames.empty()) &&
                                        (e.has(Feature::lineClockFramed) || unspokenLine);
                    const bool reached = framed && cel_.at >= clockLast();
                    const bool headlessLine = unspokenLine && cel_.frames.empty() && !film_;
                    const bool over = unspokenLine ? reached || headlessLine
                                      : framed && e.has(Feature::framedLineByClock) ? reached : !e.soundPlaying(lineChannel()) || reached;
                    if (!over && !cut) break;
                    if (cut) e.stopSound(lineChannel());
                    saying_ = false;
                    if (shown_.empty()) {
                        if (twoMeansSet_) e.stopSound(lineChannel());
                        state = State::Trigger;
                        break;
                    }
                }
                if (picked_ < 0) {
                    const int pick = pickOf(e);
                    if (pick < 0 || size_t(pick) >= shown_.size()) break;
                    picked_ = pick;
                    if (twoMeansSet_) e.stopSound(lineChannel());
                    if (!twoMeansSet_ && !stateRulesStrictCels_ && !stateRules_) e.setChoices({});
                    const Reply& r = shown_[size_t(picked_)];
                    // (Game V01: the set-up's Player Speech box off, the reply picked is not
                    // spoken. Game 1 the same; game 2 reads that box only to keep
                    // it in its settings, so in game 2 it changes nothing here. Games 3 to 5 as game 1.)
                    const bool spoken = !e.has(Feature::playerSpeechSetting) || e.settings().playerSpeech;
                    if (spoken && !silentName(r.sound)) e.playSound(r.sound, replyChannel(), 1, replySound_.volume);
                    break;
                }
                if (!e.soundPlaying(replyChannel())) state = State::Trigger;
                break;
            case State::Trigger: {
                for (const FlagEffect& f : flags_) {
                    if (!holds(e, f.conditions)) continue;
                    if (f.kind == 1) {
                        e.setFlag(f.flag);
                    } else if (f.kind == 2) {
                        const bool give = twoMeansSet_ ? f.flag.value == 2 : stateRulesStrictCels_ || stateRules_ ? f.flag.value == 1 : f.flag.value != 0;
                        if (give) e.addItem(f.flag.label); else e.removeItem(f.flag.label);
                    }
                }
                const Reply* chosen = picked_ >= 0 ? &shown_[size_t(picked_)] : nullptr;
                if (chosen && chosen->flag.label != kNoFlag) e.setFlag(chosen->flag);
                e.showCaption("");
                e.setChoices({});
                if (palettedFilm_ || twoMeansSet_) e.frameTextBoxDone();  // (game V01, games 1 and 2: the words
                                                           // stay, the thumb at the top)
                const Branch* branch = nullptr;
                for (const Branch& b : branches_) {
                    if (holds(e, b.conditions)) {
                        branch = &b;
                        break;
                    }
                }
                // (Games 1 to 9: with the
                // makers' "End Convo" mark set (developer mode's E), the conversation's end goes back to the scene
                // pushed in place of every way it ends.)
                if (e.endConvoMark()) e.popScene();
                else if (chosen && chosen->change.scene != kNoScene) e.changeScene(chosen->change);
                else if (branch) e.changeScene(branch->change);
                else if (defaultNext_) e.changeScene(next_);
                else if (popNext_) e.popScene();
                // (Games 1 to 9: the end writes 0 whatever its way out, after the change and after a pop's own
                // word; the next scene's records set it again.)
                if (e.rendersByRecordWordsKeepScreen()) e.setMainRendering(false);
                e.setTalking(nullptr);
                finish();
                break;
            }
        }
    }

private:
    struct Condition {
        uint8_t kind = 0;
        int16_t label = 0;
        uint8_t value = 0;
        bool orMark = false;
    };
    struct Reply {
        std::vector<Condition> conditions;
        std::string text, sound;
        uint8_t rule = 0;
        SceneChange change;
        Flag flag;
    };
    struct Branch {
        std::vector<Condition> conditions;
        SceneChange change;
    };
    struct FlagEffect {
        std::vector<Condition> conditions;
        uint8_t kind = 0;
        Flag flag;
    };

    static std::vector<Condition> readConditions(In& in) {
        std::vector<Condition> out(size_t(std::max(lowCount(in), 0)));
        for (Condition& c : out) {
            c.kind = in.u8();
            c.label = in.s16();
            c.value = in.u8();
            c.orMark = in.u8() != 0;
        }
        return out;
    }
    // (Game 1: kind 1 an event flag at the value, 2 an item's state at the value (1 not held, 2
    // held), any other kind false; of two neighbors both carrying the "or" mark, one true makes the other true; all
    // must then hold, and none at all holds. With rules6 or rules3 (games 3 to 9): see the
    // class.)
    bool holds(Engine& e, const std::vector<Condition>& all) const {
        std::vector<bool> truth(all.size());
        for (size_t i = 0; i < all.size(); ++i) {
            const Condition& c = all[i];
            if (c.kind == 1) truth[i] = e.flag(c.label, c.value);
            else if (c.kind == 2 && (stateRulesStrictCels_ || stateRules_)) truth[i] = (e.hasItem(c.label) ? 1 : 0) == c.value;
            else if (c.kind == 2) truth[i] = e.hasItem(c.label) == (twoMeansSet_ ? c.value == 2 : c.value != 0);
        }
        for (bool changed = true; changed;) {
            changed = false;
            for (size_t i = 0; i + 1 < all.size(); ++i) {
                if (!all[i].orMark || !all[i + 1].orMark || truth[i] == truth[i + 1]) continue;
                truth[i] = truth[i + 1] = true;
                changed = true;
            }
        }
        return std::all_of(truth.begin(), truth.end(), [](bool b) { return b; });
    }
    void addProgramReplies(Engine& e) {
        ExeLogic* logic = e.programLogic();
        if (!logic) return;
        std::vector<ProgramReply> extra;
        if (replyCharacter_ != kNone) extra = logic->replies(e, replyCharacter_);
        if (goodbyeCharacter_ != kNone) {
            if (std::optional<ProgramReply> bye = logic->goodbye(e, goodbyeCharacter_)) extra.push_back(*bye);
        }
        for (const ProgramReply& p : extra) {
            Reply r;
            r.text = p.text.empty() ? e.conversationText(p.sound) : p.text;
            r.sound = p.sound;
            r.change.scene = p.scene;
            r.change.continueSound = true;
            if (std::any_of(shown_.begin(), shown_.end(), [&](const Reply& s) { return s.text == r.text && !r.text.empty(); })) continue;
            shown_.push_back(std::move(r));
        }
    }
    // The reply taken: the one clicked, else (games 1 to 10) the first reply mark set,
    // which the makers' cheat sheet may have set.
    int pickOf(Engine& e) const {
        const int pick = e.pickedChoice();
        if (pick >= 0) return pick;
        const int marked = e.markedReply();
        return marked >= 0 && size_t(marked) < shown_.size() ? marked : -1;
    }
    // (Games 1 and 2: the line on channel 7, the reply on 8. With rules6 or rules3 (games 3 to 9): 12 and 13.)
    // Whether the set-up page's Character Speech box decides if the line's sound is played
    // (game V01, games 1 to 5).
    static bool speechBoxes(const Engine& e) {
        return e.has(Feature::speechSettings);
    }
    int lineChannel() const { return twoMeansSet_ ? 7 : stateRulesStrictCels_ || stateRules_ ? 12 : line_.channel; }
    int replyChannel() const { return twoMeansSet_ ? 8 : stateRulesStrictCels_ || stateRules_ ? 13 : replySound_.channel; }

    // ── the character's cels (57 and 59 of games 3 to 9) ──
    // The 314-byte head, in game 3: the sheet's name, four picture archives (trees: the body's, the
    // head's, two unused), three frame-step bytes, the first and last frame words, three cache words, four
    // drawing-order bytes, four rect-override bytes (2: the head's own rects below, else the cel's), four
    // source and four dest rects.
    // (Game 3 as well: the frame steps, one for each setting of the shipped settings file's
    // conversation quality, which every game ships at 0, step to the next frame drawn and loaded: the first step is 1
    // in every record of games 3 to 9, so every frame is taken in turn. The first frame word sizes the cache and is the
    // frame shown before the clock runs; it is 0 in every record of games 3 to 9.)
    // (Game 2's 57: the same head of 199 bytes, its five names 10 bytes each; every record's
    // steps 1, 2, 3, order 0, 1, 2, 3 and overrides 1.)
    void readCelHead(In& in, size_t nameSize) {
        cel_.sheet = in.name(nameSize);
        for (std::string& tree : cel_.trees) tree = in.name(nameSize);
        cel_.nameSize = nameSize;
        in.skip(3);  // (the frame steps)
        cel_.first = in.u16();
        cel_.last = in.u16();
        in.skip(6);  // (the cache words)
        for (uint8_t& b : cel_.order) b = in.u8();
        for (uint8_t& b : cel_.overrides) b = in.u8();
        for (Rect& r : cel_.source) r = in.rect();
        for (Rect& r : cel_.dest) r = in.rect();
        cel_.read = true;
    }
    // (Games 3 to 5: the sheet read as Conversation's second form, as the line starts.
    // Games 6 to 9: only for the cel types, 57 and 59 in games
    // 6 and 7, also 62 (the terse cel form) in games 8 and 9; the same sheet and clock. Game 2:
    // its 57 from its XSHEET (readCelSheet's names of 10), the same order, rects and sound clock.)
    void startCels(Engine& e) {
        cel_.frames.clear();
        cel_.at = -1;
        cel_.shown = -1;
        cel_.heard = false;
        cel_.nextMs = 0;
        cel_.sync = -1;
        cel_.startMs = e.totalTimeMs();
        film_.reset();
        filmNow_.reset();
        filmShown_ = -1;
        const ConversationFilm film = e.form<ConversationFilm>(Layout::conversationFilm);
        if ((form_ == kFilmPadded && film == ConversationFilm::video) || (form_ == kFilm && film == ConversationFilm::fullVideo)) {
            // (Game V01: the film's palette part put in force as the film starts; see readFilmHead.)
            if (palettedFilm_ && filmPaletteCount_ != 0) e.resources().applyPalette(filmPalette_, filmPaletteFirst_, filmPaletteCount_);
            try {
                if (e.resources().hasVideo(video_)) film_ = e.resources().video(video_);
            } catch (const Error& ex) {
                e.log("conversation film " + video_ + " could not be opened: " + ex.what());
            }
            if (!film_) e.log("conversation film " + video_ + " is not in the package");
            // (Game V01: unlike game 1's opaque copy, the film's 8-bit surface is keyed by
            // the boot's key index and drawn keyed over the scene.)
            if (palettedFilm_ && film_) film_->setKeyIndex(e.boot().keyColorIndex);
            return;
        }
        const bool celForm = form_ == kCels || form_ == kCelsKeyed || form_ == kTerseCels || form_ == kCelsShortNames;
        if (!cel_.read || !celForm) return;
        const CelRules rules = e.form<CelRules>(Layout::celRules);
        if (!((rules == CelRules::smallCelHead && form_ == kCelsShortNames) || (rules == CelRules::fullCels && stateRules_) ||
              (rules == CelRules::fullAndTerseCels && (stateRules_ || stateRulesStrictCels_)))) {
            return;
        }
        try {
            CelSheet sheet = readCelSheet(e.resources().data(cel_.sheet), cel_.nameSize);
            cel_.frames = std::move(sheet.frames);
            cel_.frameMs = sheet.frameMs;
        } catch (const Error& ex) {
            e.log("conversation sheet " + cel_.sheet + " could not be read: " + ex.what());
            cel_.frames.clear();
        }
        // (Games 3 to 9: each tree's header word after its count says how its cels are drawn
        // (CifTree::flags). Game 2, keeps the same word in its tree table as the tree opens, its
        // low byte the kind and its high byte the copy.)
        for (size_t slot = 0; slot < 4; ++slot) cel_.treeFlags[slot] = cel_.trees[slot].empty() ? 0 : e.resources().archiveFlags(cel_.trees[slot]);
    }
    // (Games 3 to 5: the frame is the line's sound position on its channel at 15 frames a
    // second of sound (with no sound, the time since the line started plus 1 ms over the sheet's frame time), never
    // going back and held at the head's last frame; slot i's picture is named by the frame's name i, from tree i; the
    // slots drawn in the order bytes' order (the body first). By its tree's header word: copied keyed (1) or opaque
    // (2), else not drawn; a tree of kind 2 at the cel's own rects, the others at the head's rects where the slot's
    // override byte is 2 (every tree of games 3 to 9 is opaque, the bodies mostly kind 2, the heads kind 1). The
    // game puts the scene back under a cel's last place before drawing it anew; here every frame is drawn afresh.)
    // (Games 2 to 9: once the line's sound is over, its channel no
    // longer playing, the sync frame is -1 and the head's last frame is shown. Without sound (the games' clock with
    // the sound system off; here a line with no sound): when the next time comes, the frame is the time since the line
    // started plus 1 ms over the frame time, the next time a frame time (times the quality's step, 1 at the shipped
    // quality) on, the first change waiting the delay more: in games 1 to 7 the shipped settings' NonSoundFrameTime
    // (66 ms, which replaces the sheet's or film's own) and NonSoundTimeDelay (300 ms); game 2's are its installer's.
    // Games 8 and 9 have no such clock: a line with no sound shows the last frame, as its sync frame is -1.)
    // (Game 1, with its sound library: the film's sync frame is the line's sound position at 15
    // frames a second, never going back; once the sound no longer plays it counts on by one each 66 ms (the settings'
    // frame time), held at the film's frame count; the frame shown is held at the record's last.)
    int64_t clockLast() const {
        if (film_) return std::min<int64_t>(cel_.last, int64_t(film_->frameCount()) - 1);
        return std::min<int64_t>(cel_.last, int64_t(cel_.frames.size()) - 1);
    }
    int64_t stepClock(Engine& e, int64_t last) {
        int64_t frame = cel_.at;
        const uint64_t now = e.totalTimeMs();
        // (Games 1 and 2: the film follows the line's sound only with Character Speech on
        // (and the sound system, always on here) and the summary's clock byte 0 (BootData::convoFilmByClock); else
        // it takes this clock, the line spoken or not.)
        // (Games 3 to 5: with Character Speech off it takes the no-sound clock.)
        const bool speechOffClock = (e.has(Feature::lineClockWhenSpeechOff) &&
                              (!e.settings().characterSpeech || e.boot().convoFilmByClock)) ||
                             (e.has(Feature::characterSpeechSetting) && !e.settings().characterSpeech);
        const bool timerClock = speechOffClock || (silentName(line_.name) && e.has(Feature::silentLinesByTimer));
        if (timerClock) {
            const uint64_t frameMs = 66u;
            if (cel_.nextMs == 0) cel_.nextMs = uint64_t(cel_.startMs) + frameMs + 300u;
            if (now >= cel_.nextMs) {
                frame = int64_t((now - cel_.startMs + 1) / frameMs);
                cel_.nextMs = now + frameMs;
            }
        } else if (e.has(Feature::framedLineByClock)) {
            const int64_t spoken = e.mixer().positionMs(lineChannel());
            if (spoken >= 0) {
                cel_.sync = std::max<int64_t>(cel_.sync, spoken * 15 / 1000);
            } else if (now > cel_.nextMs) {
                ++cel_.sync;
                cel_.nextMs = now + 66u;
            }
            cel_.sync = std::min<int64_t>(cel_.sync, int64_t(cel_.last) - int64_t(cel_.first) + 1);
            frame = cel_.sync;
        } else {
            const int64_t spoken = e.mixer().positionMs(lineChannel());
            if (spoken >= 0) {
                frame = spoken * 15 / 1000;
                cel_.heard = true;
            } else if (cel_.heard || silentName(line_.name)) {
                frame = last;
            }
        }
        frame = std::max<int64_t>(std::max<int64_t>(frame, cel_.at), 0);
        frame = std::min<int64_t>(frame, last);
        cel_.at = frame;
        return frame;
    }
    // (Games 1 and 2: the film of game 1's 50 and game 2's 56 shown by the same clock, its
    // frame copied opaque from the record's source rectangle to its destination in the view. Every record of the two
    // games keeps its film's frames at full size (the head's form word 2): the original's other form, a half-size film
    // doubled, is in none. Game V01: the same form word, 1 in every record, draws the film
    // doubled (each pixel twice across and each row twice down), the source rectangle in the doubled film's
    // space, and keyed by the boot's key index (see startCels).)
    void drawFilm(Engine& e) {
        if (film_->frameCount() == 0) return;
        const int64_t frame = stepClock(e, clockLast());
        if (frame != filmShown_) {
            filmShown_ = frame;
            try {
                Surface shown = toSurface(film_->frame(uint32_t(frame)), false);
                if (filmForm_ == 1) shown = doubledSurface(shown);
                filmNow_ = std::make_shared<Surface>(std::move(shown));
            } catch (const Error& ex) {
                e.log("conversation film " + video_ + " stopped decoding: " + ex.what());
                film_.reset();
                return;
            }
        }
        if (filmNow_) e.draw({kCelZ, filmNow_, filmSource_, filmDest_.left, filmDest_.top});
    }
    void drawCelsOrFilm(Engine& e) {
        if (film_) {
            drawFilm(e);
            return;
        }
        if (cel_.frames.empty()) return;
        const int64_t frame = stepClock(e, clockLast());
        if (frame != cel_.shown) {
            cel_.shown = frame;
            const auto& names = cel_.frames[size_t(frame)];
            for (size_t slot = 0; slot < 4; ++slot) {
                const std::string& name = names[slot];
                const uint8_t copy = uint8_t(cel_.treeFlags[slot] >> 8);
                if (cel_.trees[slot].empty() || name.empty() || (copy != 1 && copy != 2)) {
                    cel_.now[slot] = Picture{};
                    continue;
                }
                try {
                    if (e.resources().has(name)) cel_.now[slot] = e.resources().picture(name, copy == 1);
                } catch (const Error&) {
                    // keep the previous picture
                }
            }
        }
        for (uint8_t step = 0; step < 4; ++step) {
            for (size_t slot = 0; slot < 4; ++slot) {
                if (cel_.order[slot] != step || !cel_.now[slot].surface) continue;
                const Picture& p = cel_.now[slot];
                // (Game 2: the head's rects wherever the override byte is 2, whatever the kind.)
                const bool own = cel_.overrides[slot] != 2 || (!e.has(Feature::headRectsByOverride) && (cel_.treeFlags[slot] & 0xff) == 2);
                const Rect& source = own ? p.source : cel_.source[slot];
                const Rect& dest = own ? p.dest : cel_.dest[slot];
                // (Games 6 to 9: a cel of the kinds 0, 1 and 3 first has the scene's
                // background put back over its place this frame; a cel of kind 2 has its last frame's place put back,
                // which drawing every frame afresh does here. The cel's word handed to both blits is its bitmap's row
                // stride, which the decoded picture carries in its own form.)
                if (e.has(Feature::celStrideWord) && (cel_.treeFlags[slot] & 0xff) != 2) {
                    const Rect under{dest.left, dest.top, dest.left + source.width(), dest.top + source.height()};
                    Drawable restore{kCelZ + int32_t(step), nullptr, under, under.left, under.top};
                    restore.background = true;
                    e.draw(restore);
                }
                e.draw({kCelZ + int32_t(step), p.surface, source, dest.left, dest.top});
            }
        }
    }
    static constexpr int32_t kCelZ = 500;
    struct CelHead {
        bool read = false;
        std::string sheet;
        std::array<std::string, 4> trees;
        std::array<uint16_t, 4> treeFlags{};
        uint16_t first = 0, last = 0, frameMs = 66;
        std::array<uint8_t, 4> order{}, overrides{};
        std::array<Rect, 4> source{}, dest{};
        std::vector<std::array<std::string, 4>> frames;
        std::array<Picture, 4> now;
        int64_t at = -1, shown = -1;
        int64_t sync = -1;    // (game 1: the sound library's sync frame)
        uint32_t startMs = 0;
        uint64_t nextMs = 0;  // (the clock without sound: the time of the next change)
        bool heard = false;   // the line's sound has been heard playing
        size_t nameSize = 33;
    };
    CelHead cel_;
    // (Games 1's 50 and 2's 56) The film head: the name, game 1's extra word, the form word (2: full size), three
    // quality steps, the first and last frames (kept in cel_), three cache percents, game 1's spare word, then the
    // source and destination rectangles (61 bytes in game 1, 57 in game 2).
    // (Game V01's 50 (`conversation:video/loose-files`): game 1's form with the
    // film palette's name after the film's, the first palette entry and the count of entries the film's palette sets
    // after the three bytes (put into the palette in force as the film starts), and the 11-byte change (see
    // readPaletteSceneChange) for the record's, each reply's and each branch's scene.)
    void readFilmHead(In& in) {
        video_ = in.name();
        if (palettedFilm_) filmPalette_ = in.name();
        if (form_ == kFilmPadded) in.skip(2);
        filmForm_ = in.u16();
        in.skip(3);
        if (palettedFilm_) {
            filmPaletteFirst_ = in.u16();
            filmPaletteCount_ = in.u16();
        }
        cel_.first = in.u16();
        cel_.last = in.u16();
        in.skip(form_ == kFilmPadded ? 8 : 6);
        filmSource_ = in.rect();
        filmDest_ = in.rect();
    }
    SceneChange readChange(In& in) const { return palettedFilm_ ? readPaletteSceneChange(in) : readSceneChange(in); }
    bool palettedFilm_ = false;  // (game V01: see readFilmHead)
    std::string filmPalette_;
    uint16_t filmPaletteFirst_ = 0, filmPaletteCount_ = 0;
    std::unique_ptr<Video> film_;
    std::shared_ptr<const Surface> filmNow_;
    int64_t filmShown_ = -1;
    uint16_t filmForm_ = 2;
    Rect filmSource_, filmDest_;

    static constexpr uint8_t kNone = 10;
    Form form_;
    bool stateRulesStrictCels_ = false, stateRules_ = false;
    bool twoMeansSet_ = false;
    std::string video_, text_;
    SoundRef line_, replySound_;
    uint8_t replyCharacter_ = kNone, goodbyeCharacter_ = kNone;
    bool defaultNext_ = false, popNext_ = false;
    SceneChange next_;
    std::vector<Reply> replies_;
    std::vector<Branch> branches_;
    std::vector<FlagEffect> flags_;
    std::vector<Reply> shown_;
    int picked_ = -1;
    bool saying_ = false;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (records/records_conversations.inc).
    void facts(std::vector<Fact>& out) const override;
    std::vector<uint16_t> choiceScenes() const override;
#endif
};

// Game 1's hint system (`hint-system/map-screen`, 160: a character byte, 0 Ned, 1 Bess, 2 George, then a sound
// description in game 1's units whose channel is used). The character's routine picks one of the character's
// eleven hints by the story so far; the hint is copied from the game's hint tables (33 entries of 648 bytes, the
// package's placed text "hints"/"tables": its number, its cost, a sound name of 10 bytes and a text of 200 bytes for
// each difficulty, then seven words: the scene, frame and vertical offset to go to (9999 none), the change's continue
// word (0: the scene's sounds stop), the main-rendering word's, a flag and its value). With no hints left at
// the difficulty the routine answers its first hint ("nothing now"); the hint given last time costs nothing. Its sound
// plays on the record's channel (unless "NO SOUND") and its text is written; once the sound is over the hints left take
// the cost (-1 or 0), held at 0, then the scene change and the flag. The hints left start from the boot's HINT chunk at
// a new game; they and the last hint are kept among the kept texts, so in the saved game.
class HintSystem : public Record {
public:
    void read(In& in) override {
        character_ = in.u8();
        in.name();  // the record's own sound name, which the hint's replaces
        channel_ = in.u16();
        // (The rest of game 1's 34-byte description, as its 153 lays it out: three words, a byte and a word, the loops,
        // a word, the volume, a second volume word and the rate (four bytes); all three 160 records of game 1 end so.)
        in.skip(8);
        loops_ = in.u32();
        in.skip(2);
        volume_ = in.u16();
        in.skip(6);
    }
    void execute(Engine& e) override {
        if (state == State::Begin) {
            const std::string tables = e.placedText("hints", "tables");
            const size_t difficulty = std::min<size_t>(e.difficulty(), 2);
            std::array<int32_t, 3> left{};
            readLeft(e, left);
            const int pick = routine(e, character_, left[difficulty] == 0);
            const size_t at = (size_t(std::min<uint8_t>(character_, 2)) * 11 + size_t(pick)) * kEntry;
            if (tables.size() < at + kEntry) {
                e.log("hint system: the package carries no hint tables");
                done = true;
                return;
            }
            const auto word = [&](size_t offset) {
                return int16_t(uint8_t(tables[at + offset]) | (uint16_t(uint8_t(tables[at + offset + 1])) << 8));
            };
            const auto field = [&](size_t offset, size_t size) {
                const std::string raw = tables.substr(at + offset, size);
                return raw.substr(0, raw.find('\0'));
            };
            number_ = word(0);
            cost_ = word(2);
            if (std::to_string(number_) == e.keptText("hint last")) cost_ = 0;
            const std::string sound = field(4 + 10 * difficulty, 10);
            const std::string text = field(0x22 + 200 * difficulty, 200);
            for (size_t i = 0; i < 7; ++i) words_[i] = word(0x27a + 2 * i);
            playing_ = !silentName(sound);
            if (playing_) e.playSound(sound, channel_, loops_, volume_);
            // (Game 1: written on the text box whatever the captions, by its other records'
            // writer; see Engine::writeFramePlainText.)
            if (!text.empty() && !e.writeFramePlainText(text)) e.showSpoken(text);
            state = State::Run;
            return;
        }
        if (playing_) {
            if (e.soundPlaying(channel_)) return;
            e.stopSound(channel_);
            playing_ = false;
        }
        std::array<int32_t, 3> left{};
        readLeft(e, left);
        const size_t difficulty = std::min<size_t>(e.difficulty(), 2);
        e.keptText("hint last") = std::to_string(number_);
        left[difficulty] = std::max<int32_t>(left[difficulty] + cost_, 0);
        e.keptText("hints left") = std::to_string(left[0]) + " " + std::to_string(left[1]) + " " + std::to_string(left[2]);
        if (uint16_t(words_[0]) != kNoScene && words_[0] != 9999) {
            SceneChange to;
            to.scene = uint16_t(words_[0]);
            to.frame = uint16_t(words_[1]);
            to.verticalOffset = uint16_t(words_[2]);
            // (Game 1: the fourth word is the change's continue word, sounds going on unless it is
            // 0, as every record's change; the fifth writes the main-rendering word, set unless it is 1 (the word
            // game 14's changes write, see Engine::mainRendering; game 1's puzzles' sounds also
            // play only while it is set).)
            to.soundWord = uint16_t(words_[3]);
            to.continueSound = words_[3] != 0;
            e.setMainRendering(words_[4] != 1);
            e.changeScene(to);
        }
        if (words_[5] != -1) e.setFlag(words_[5], uint8_t(words_[6]));
        done = true;
    }

private:
    static constexpr size_t kEntry = 648;
    static void readLeft(Engine& e, std::array<int32_t, 3>& left) {
        const std::string kept = e.keptText("hints left");
        if (kept.empty()) {
            for (size_t i = 0; i < 3; ++i) left[i] = e.boot().hintsAtStart[i];
            return;
        }
        std::istringstream in(kept);
        in >> left[0] >> left[1] >> left[2];
    }
    // The character's routine: F an event flag at a value (1 false, 2 true), I an item (2 held, 1 not).
    static int routine(Engine& e, uint8_t character, bool noneLeft) {
        if (noneLeft) return 0;
        const auto F = [&](int16_t n, uint8_t v) { return e.flag(n, v); };
        const auto I = [&](int16_t m, int v) { return e.hasItem(m) == (v == 2); };
        if (character == 0) {
            if (F(0, 1)) return 1;
            if (F(0, 2) && F(1, 1)) return 2;
            if (F(1, 2) && I(3, 1)) return 3;
            if (F(85, 1) && I(3, 2)) return 4;
            if (F(85, 2) && F(86, 1)) return 5;
            if (F(87, 1) && F(86, 2)) return 6;
            if (F(10, 2) && F(59, 2) && I(7, 1)) return 8;
            return 0;
        }
        if (character == 1) {
            if (F(87, 1)) return 1;
            if (F(87, 2) && F(60, 1)) return 2;
            if (F(90, 1)) {
                if (F(60, 2) && F(86, 1)) return 3;
                if (F(86, 2) && F(60, 2)) return 6;
            }
            if (F(90, 2) && F(86, 1)) return 4;
            if (I(0, 1)) {
                if (F(89, 2) && F(10, 1)) return 7;
                if (I(7, 1) && F(10, 2) && F(59, 2)) return 9;
            }
            if (I(0, 2) && I(7, 1) && F(10, 2) && F(59, 2)) return 8;
            return 0;
        }
        if (F(74, 2)) return 10;
        if (F(91, 1)) return 1;
        if (I(9, 1) && F(91, 2)) return 2;
        if (I(9, 2) && F(91, 2)) {
            if (F(92, 1) && F(93, 1)) return 3;
            if (F(92, 2) && F(93, 1)) return 4;
            if (F(92, 2) && F(93, 2) && F(59, 1)) return 5;
        }
        if (F(10, 1) && F(59, 2) && I(9, 2)) return 6;
        if (I(7, 1) && F(59, 2) && F(10, 2)) return 7;
        return 0;
    }

    uint8_t character_ = 0;
    uint16_t channel_ = 0, volume_ = 100;
    uint32_t loops_ = 1;
    int16_t number_ = 0, cost_ = 0;
    std::array<int16_t, 7> words_{};
    bool playing_ = false;
};

// One reply the player can give a character, or (with several scenes) that character's goodbye. It does
// nothing by itself: a conversation reads the records of the character's scene and offers those whose
// conditions hold.
class DataReply : public Record {
public:
    // kGoodbyeLists: the later goodbye, a list of sounds and a list of scenes, one of each picked by chance.
    enum Form { kReply = 0, kGoodbye = 1, kGoodbyeLists = 2 };
    explicit DataReply(int form) : goodbye_(form != kReply), lists_(form == kGoodbyeLists) {}
    void read(In& in) override {
        if (lists_) {
            sounds_.resize(in.u16());
            for (std::string& sound : sounds_) sound = in.name();
            scenes_.resize(in.u16());
            for (uint16_t& scene : scenes_) scene = in.u16();
            return;
        }
        sound_ = in.name();
        if (!goodbye_) {
            scenes_.push_back(in.u16());
            return;
        }
        const uint16_t count = in.u16();
        for (uint16_t i = 0; i < 5; ++i) {
            const uint16_t scene = in.u16();
            if (i < count) scenes_.push_back(scene);
        }
    }
    void readWith(In& in, Engine& e) override {
        read(in);
        if (lists_ && !sounds_.empty()) sound_ = sounds_[krol::UniformInt<size_t>(0, sounds_.size() - 1)(e.random())];
    }
    bool reply(std::string& sound, std::vector<uint16_t>& scenes) const override {
        sound = sound_;
        scenes = scenes_;
        return true;
    }
    void execute(Engine&) override { done = true; }

private:
    bool goodbye_, lists_ = false;
    std::string sound_;
    std::vector<std::string> sounds_;
    std::vector<uint16_t> scenes_;
};

}  // namespace

void addConversationRecords(std::map<std::string, Maker>& to) {
    using C = BranchingConversation;
    to.insert({
        {"conversation", made<Conversation, false>},
        {"conversation:cels", made<Conversation, true>},
        {"conversation/phone-camera", made<Conversation, false, true>},
        {"conversation/interface-panels", made<Conversation, false, true, true>},
        {"conversation/character-boot-files", made<Conversation, false, true, true, true>},
        {"hint-system/map-screen", made<HintSystem>},
        {"conversation:video/map-screen", made<BranchingConversation, BranchingConversation::kFilmPadded>},
        {"conversation:video/loose-files", made<BranchingConversation, BranchingConversation::kFilmPadded>},
        {"conversation:full-video/clicking-clock", made<BranchingConversation, BranchingConversation::kFilm>},
        {"conversation:full-cels", made<BranchingConversation, BranchingConversation::kCels>},
        {"conversation:full", made<BranchingConversation, BranchingConversation::kSound>},
        {"conversation:full-cels-keyed", made<BranchingConversation, BranchingConversation::kCelsKeyed>},
        {"conversation:full-keyed", made<BranchingConversation, BranchingConversation::kSoundKeyed>},
        {"conversation:cels/index-table", made<BranchingConversation, BranchingConversation::kTerseCels>},
        {"conversation/index-table", made<BranchingConversation, BranchingConversation::kTerse>},
        {"conversation:full-cels/index-table", made<C, C::kCels, C::kStateRulesStrictCels>},
        {"conversation:full/index-table", made<C, C::kSound, C::kStateRulesStrictCels>},
        {"conversation:full-cels-keyed/index-table", made<C, C::kCelsKeyed, C::kStateRulesStrictCels>},
        {"conversation:full-keyed/index-table", made<C, C::kSoundKeyed, C::kStateRulesStrictCels>},
        {"conversation:full-cels/title-strings", made<C, C::kCels, C::kStateRules>},
        {"conversation:full/title-strings", made<C, C::kSound, C::kStateRules>},
        {"conversation:full-cels-keyed/title-strings", made<C, C::kCelsKeyed, C::kStateRules>},
        {"conversation:full-keyed/title-strings", made<C, C::kSoundKeyed, C::kStateRules>},
        {"reply", made<DataReply, DataReply::kReply>},
        {"reply:goodbye", made<DataReply, DataReply::kGoodbye>},
        {"reply:goodbye/phone-camera", made<DataReply, DataReply::kGoodbyeLists>},
    });
}

}  // namespace krol::game

#ifdef KROL_ENGINE_QUERY
#include "../../testaids/records/records_conversations.inc"
#endif
