// Part of the Krolmeister Project (2019-2026).

#include "records_local.h"

#include <sstream>

namespace krol::game {

namespace {

// ── the phone ───────────────────────────────────────────────────────────

// (Game 10) The phone's two settings: commands 0 and 1 set the first off and on, 2 and 3 the
// second; any other does nothing. Both are off when a game begins and are kept in the saved game. The phone reads
// them: the first picks the battery's look, the second takes the phone's signal away (Phone::drawBattery,
// Phone::withoutSignal).
class PhoneSetting : public Record {
public:
    void read(In& in) override { command_ = in.u16(); }
    void execute(Engine& e) override {
        if (command_ <= 3) e.keptText(command_ < 2 ? "phone setting 10 a" : "phone setting 10 b") = command_ % 2 ? "1" : "0";
        else e.log("phone setting: command " + std::to_string(command_) + " is not a command");
        done = true;
    }

private:
    uint16_t command_ = 0;
};

// (Game 17) An entry added to the cell phone's book (as in the original): its contact, its number (shown while its
// flag is clear), the scene a call to it runs ("s1894") and that flag (65535: none).
class AddPhoneEntry : public Record {
public:
    void read(In& in) override {
        entry_.contact = in.name();
        entry_.number = in.name();
        entry_.scene = in.name();
        entry_.flag = in.u16();
    }
    void execute(Engine& e) override {
        e.addPhoneEntry(entry_);
        finish();
    }

private:
    Engine::PhoneBookLine entry_;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (records/records_phone.inc).
    void facts(std::vector<Fact>& out) const override;
#endif
};

// Marks the phone's battery as low or not (0, 1) or its signal as there or not (2, 3).
class PhoneSignal : public Record {
public:
    void read(In& in) override { mode_ = in.u16(); }
    void execute(Engine& e) override {
        if (mode_ < 2) {
            e.phone().setBatteryLow(mode_ == 1);
        } else if (mode_ < 4) {
            e.phone().setNoSignal(mode_ == 3);
        } else {
            e.log("phone signal: unknown mode " + std::to_string(mode_));
        }
        finish();
    }

private:
    uint16_t mode_ = 0;
};

// Puts a person in the phone's directory, or changes their entry: the number, the name, and
// the scene a call to them leads to.
class PhoneInfo : public Record {
public:
    void read(In& in) override {
        contact_.tag = in.u16();
        for (uint8_t& d : contact_.digits) d = in.u8();
        contact_.name = in.name(20);
        contact_.scene = in.u16();
        contact_.sceneWord = in.u16();
        contact_.flag = in.s16();
        contact_.value = in.s16();
    }
    void execute(Engine& e) override {
        e.phone().addContact(contact_);
        done = true;
    }

private:
    Phone::Contact contact_;
};

// Gives the phone something new on its web side: a link for the search list (list 1: the key of
// the link's text), or a message (list 0: the keys of its heading and of its text).
class SearchLink : public Record {
public:
    void read(In& in) override {
        list_ = in.u16();
        first_ = in.name();
        second_ = in.name();
        page_ = in.u16();
        in.skip(2);  // 10 on all but one record; the original keeps it and never looks at it
        flag_ = in.s16();
    }
    void execute(Engine& e) override {
        if (list_ == 0) e.phone().addMail(first_, second_, flag_, e.has(Feature::phoneMailRewrites));
        else e.phone().addLink(first_, page_, flag_);
        done = true;
    }

private:
    uint16_t page_ = 0;
    int16_t flag_ = -1;
    uint16_t list_ = 0;
    std::string first_, second_;
};

// The end of a call: back to the scene the phone was used in.
class PhonePopScene : public Record {
public:
    void read(In& in) override { scene_ = in.u16(); }
    // As in the original: with a scene named the game goes on to it; with none it goes back to
    // where the phone was used.
    void execute(Engine& e) override {
        // (Games 12 to 15: the phone's pop clears its word (see Engine::setPhoneSceneUp) on
        // the way to a named scene as on the way back, but only while the phone is in its call states, the only ones
        // in which the word is set; so clearing it here whenever the pop runs comes to the same.)
        e.setPhoneSceneUp(false);
        if (scene_ != kNoScene) {
            SceneChange to;
            to.scene = scene_;
            to.continueSound = true;
            e.changeScene(to);
        } else {
            e.popScene();
        }
        done = true;
    }

private:
    uint16_t scene_ = kNoScene;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (records/records_phone.inc).
    void facts(std::vector<Fact>& out) const override;
#endif
};

}  // namespace

void addPhoneRecords(std::map<std::string, Maker>& to) {
    to.insert({
        {"phone-setting/inventory-controls", made<PhoneSetting>},
        {"phone-entry/character-boot-files", made<AddPhoneEntry>},
        {"phone-info", made<PhoneInfo>},
        {"phone-pop-scene", made<PhonePopScene>},
        {"search-link", made<SearchLink>},
        {"phone-signal", made<PhoneSignal>},
    });
}

}  // namespace krol::game

#ifdef KROL_ENGINE_QUERY
#include "../../testaids/records/records_phone.inc"
#endif
