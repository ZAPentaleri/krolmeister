// Part of the Krolmeister Project (2019-2026).

#include "records_local.h"

#include <sstream>

namespace krol::game {

namespace {

// ── game control: the interface, saves, the end of the game ──────────────

// Game 16: hides the pointer. It has no data of its own; from its first run until its scene
// is left the pointer is hidden and the mouse does nothing, and it never finishes. (Two such records nest.)
class HidePointer : public Record {
public:
    void read(In&) override {}
    void execute(Engine&) override {
        started_ = true;
        state = State::Run;
    }
    bool holdsPointer() const override { return started_; }

private:
    bool started_ = false;
};

// The last record of the scenes that build a pop-up's lists: they are ready.
class PopupPrep : public Record {
public:
    void read(In& in) override { in.skip(8); }
    void execute(Engine& e) override {
        e.listsReady();
        done = true;
    }
};

// Switches one of the bar's icons off or on, or opens its pop-up.
class ControlInterface : public Record {
public:
    // (game 15: the button takes one byte, and the character whose bar it is the other (9: the one played); see
    // Engine::controlBarIcon.)
    explicit ControlInterface(bool perCharacter = false) : perCharacter_(perCharacter) {}
    void read(In& in) override {
        if (perCharacter_) {
            icon_ = in.u8();
            character_ = in.u8();
        } else {
            icon_ = in.u16();
        }
        command_ = in.u8();
        add_ = in.u8() != 0;
        first_ = in.u16();
        last_ = in.u16();
    }
    void execute(Engine& e) override {
        e.controlBarIcon(icon_, command_, add_, first_, last_, character_);
        done = true;
    }

private:
    bool perCharacter_;
    uint16_t icon_ = 0, first_ = 0, last_ = 0;
    uint8_t command_ = 0, character_ = Engine::kPlayingCharacter;
    bool add_ = false;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (records/records_game.inc).
    void facts(std::vector<Fact>& out) const override;
    static constexpr uint16_t kPhoneIcon = 3;
#endif
};

// Game 16: a name and an area of the view (its awards' scenes name the award). As in the
// original, the record does nothing when it runs: it is done at once. (The original's only screenshots are its saved
// games' and a developer's dump of the screen to a file.) One named "Award" (each award screen's) records the
// award in the title's book, Krolmeister's own uniform record, which changes nothing in the game.
class ScreenShot : public Record {
public:
    void read(In& in) override {
        name_ = in.name();
        area_ = in.rect();
    }
    void execute(Engine& e) override {
        if (lowerAscii(name_) == "award") e.recordAwardScene();
        done = true;
    }

private:
    std::string name_;
    Rect area_;
};

// Game 18: a name of the game's own, and what is done with it, as it reads the records (types 114, 115 and
// 108): the game kept under the name ("Start_Game"), put back by it ("2nd Chance - Zattere": a second chance), or a
// puzzle's kept state cleared ("ScopaSave"), as the original does each. (The original's load is asked for here and
// made by its main loop; here it is made at once.)
class NamedSave : public Record {
public:
    enum class Kind { Save, Load, Clear };
    explicit NamedSave(Kind kind) : kind_(kind) {}
    void read(In& in) override { name_ = in.name(); }
    void execute(Engine& e) override {
        if (kind_ == Kind::Save) e.saveNamed(name_);
        else if (kind_ == Kind::Load) e.loadNamed(name_);
        else e.forgetText("kept " + name_);  // (the store of puzzles' kept state: Engine::keptText)
        done = true;
    }

private:
    Kind kind_;
    std::string name_;
};

// Game 16: an action on the interface's panels, as one of their own controls would send it: a
// command (1 show, 2 hide, 8 enable, 9 disable, and the panels' other numbers), the panel or control it is for, a
// text and a number (as in the original; see ndui.h). Games 16 to 18: the text sent is the words the game's text
// tables give the record's text as a key, none when they have no such key.
class PanelCommand : public Record {
public:
    void read(In& in) override {
        command_ = in.u32();
        victim_ = in.name();
        text_ = in.name();
        const uint32_t lo = in.u32(), hi = in.u32();
        const uint64_t bits = (uint64_t(hi) << 32) | lo;
        std::memcpy(&value_, &bits, sizeof value_);
    }
    void readWith(In& in, Engine& e) override {
        read(in);
        // (Games 16 and 17: the text, when given, must be a key of the game's text tables,
        // else the record loader's warning with it, always; the record is kept all the same.)
        if (in.warningsGame() != WarningsForm::none && !text_.empty() && !e.hasText(text_)) {
            in.warn("control_reference_missing", "control_module", {}, {text_});
        }
    }
    void execute(Engine& e) override {
        e.panelCommand(command_, victim_, text_.empty() ? std::string() : e.text(text_), value_);
        done = true;
    }

private:
    uint32_t command_ = 0;
    std::string victim_, text_;
    double value_ = 0;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (records/records_game.inc).
    void facts(std::vector<Fact>& out) const override;
#endif
};


// Game 15: another character becomes the one played (Nancy, Frank or Joe), with what they carry and
// their own flag set. The film of the scene as the new character sees it is named too.
class PlayCharacter : public Record {
public:
    // (nameOnly: game 17's names the character, "Bess" or "Nancy", and nothing more; as in the original.)
    explicit PlayCharacter(bool nameOnly = false) : nameOnly_(nameOnly) {}
    void read(In& in) override { throw Error("change of character read without an engine"); (void)in; }
    void readWith(In& in, Engine& e) override {
        for (const PlayerLook& p : e.boot().players) flags_.push_back(int16_t(p.id));
        if (nameOnly_) {
            const std::string name = in.name();
            character_ = characterNamed(e, name);
            if (character_ == Engine::kPlayingCharacter) character_ = 0xFF;  // (no such character: logged on running)
            return;
        }
        character_ = in.u8();
        // Some records name no film: what follows then is only the record's conditions, sixteen bytes each.
        if (in.remaining() % 16 != 0) film_ = in.name();
    }
    void execute(Engine& e) override {
        if (character_ >= e.boot().players.size()) {
            e.log("not run yet: play character " + std::to_string(character_) + ", who is not in the boot file's list");
        } else {
            // (Game 15: a switch that names a film drops the films' manager's film.)
            if (e.has(Feature::looseFilms) && !film_.empty()) e.dropLooseFilms();
            e.changePlayerCharacter(character_);
            e.log("playing character " + std::to_string(character_) + " (" + e.boot().players[character_].name + ")");
            // The place is the same; it is seen through the new character's eyes.
            if (!film_.empty()) e.changeSceneVideo(film_);
        }
        done = true;
    }

private:
    bool nameOnly_ = false;
    uint8_t character_ = 0;
    std::string film_;
    std::vector<int16_t> flags_;  // each character's flag, by the boot file's list
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (records/records_game.inc).
    void facts(std::vector<Fact>& out) const override;
#endif
};

// A point the game can be taken back to with "Second Chance".
class SaveContinue : public Record {
public:
    // (game 16's has no data of its own.)
    explicit SaveContinue(bool noData = false) : noData_(noData) {}
    void read(In& in) override {
        if (!noData_) in.skip(1);
    }
    void execute(Engine& e) override {
        done = true;  // before the game is kept, so that coming back does not keep it again mid-way
        e.keepSecondChance();
    }

private:
    bool noData_;
};

// The end of the game: lost, or won.
class GameOver : public Record {
public:
    // (game 16's has no data of its own, as in the original.)
    // (Game 15: the won game's byte, when set, opens the studio's web address and leaves the
    // game (see Engine::openStudioPage); its one such record holds 0.)
    explicit GameOver(bool won, bool noData = false) : won_(won), noData_(noData) {}
    void read(In& in) override {
        if (!noData_) opensPage_ = in.u8() != 0;
    }
    void execute(Engine& e) override {
        done = true;
        // (Games 3 to 7: a game won or lost unloads every channel's sound; see
        // Engine::unloadSound3D.)
        e.unloadSound3D(-1);
        if (won_ && opensPage_ && e.has(Feature::studioPage) && e.openStudioPage()) return;
        e.gameOver(won_);
    }

private:
    bool won_, noData_;
    bool opensPage_ = false;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (records/records_game.inc).
    void facts(std::vector<Fact>& out) const override;
#endif
};

// Shows the main menu, with the game left as it is (so that it can be gone back to). Game 11
// does just that: it stops what is sounding and makes the menu the next thing shown.
class GoToMenu : public Record {
public:
    void read(In& in) override { in.skip(1); }
    void execute(Engine& e) override {
        done = true;
        e.openScreen(Engine::Screen::Menu);
    }
};

}  // namespace

void addGameRecords(std::map<std::string, Maker>& to) {
    to.insert({
        {"control-interface", made<ControlInterface>},
        {"control-interface/two-characters", made<ControlInterface, true>},
        {"control-interface/interface-panels", made<PanelCommand>},
        {"save-named", made<NamedSave, NamedSave::Kind::Save>},
        {"load-named", made<NamedSave, NamedSave::Kind::Load>},
        {"puzzle-data:clear", made<NamedSave, NamedSave::Kind::Clear>},
        {"screen-shot/interface-panels", made<ScreenShot>},
        {"play-character", made<PlayCharacter>},
        {"play-character/character-boot-files", made<PlayCharacter, true>},
        {"popup-prep", made<PopupPrep>},
        {"save-continue", made<SaveContinue>},
        {"save-continue/interface-panels", made<SaveContinue, true>},
        {"lose-game", made<GameOver, false>},
        {"lose-game/interface-panels", made<GameOver, false, true>},
        {"win-game/interface-panels", made<GameOver, true, true>},
        {"main-menu", made<GoToMenu>},
        {"win-game", made<GameOver, true>},
        {"hide-cursor/interface-panels", made<HidePointer>},
    });
}

}  // namespace krol::game

#ifdef KROL_ENGINE_QUERY
#include "../../testaids/records/records_game.inc"
#endif
