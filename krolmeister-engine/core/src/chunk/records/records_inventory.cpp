// Part of the Krolmeister Project (2019-2026).

#include "records_local.h"

#include <sstream>

namespace krol::game {

namespace {

// ── inventory ───────────────────────────────────────────────────────────

// Gives the player an item: into the hand (if the record says so and the hand is empty, or the record says it
// takes the place of what is held), or into the inventory. Or (take) takes an item from the player, from the
// inventory or the hand. Its forms: kPlain, the item alone (given: whether to the hand and whether it takes the place
// of what is held, words); kNumbered, the character it goes to or comes from by number (given: whether to the hand, a
// byte; then the place-taking word); kNumberedNoSwap, the same with no place-taking word; kNamed, the character by
// name (given: whether to the hand, a byte that is 1).
class ItemChange : public Record {
public:
    enum Form : uint8_t { kPlain, kNumbered, kNumberedNoSwap, kNamed };
    ItemChange(bool take, Form form) : take_(take), form_(form) {}
    void read(In& in) override {
        item_ = in.u16();
        if (form_ == kNamed) {
            characterName_ = in.name();
            if (!take_) toHand_ = in.u8() == 1;
        } else if (form_ != kPlain) {
            character_ = in.u8();
            if (!take_) toHand_ = in.u8() != 0;
        } else if (!take_) {
            toHand_ = in.u16() != 0;
        }
        if (!take_ && (form_ == kPlain || form_ == kNumbered)) swaps_ = in.u16() != 0;
    }
    void execute(Engine& e) override {
        if (form_ == kNamed) character_ = characterNamed(e, characterName_);
        if (take_) e.takeItemFrom(character_, int16_t(item_));
        else e.giveItemTo(character_, int16_t(item_), toHand_, swaps_);  // (see Engine::giveItemTo)
        done = true;
    }

private:
    bool take_;
    Form form_;
    std::string characterName_;
    uint8_t character_ = Engine::kPlayingCharacter;
    uint16_t item_ = 0;
    bool toHand_ = false, swaps_ = false;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (records/records_inventory.inc).
    void facts(std::vector<Fact>& out) const override;
#endif
};

// (Game 10) Enables or disables an inventory item: the item, the word that disables it (any
// other than 0) and the word that makes it speak when clicked disabled. The item is one item, or 100 every item, 101
// every item looked at and not carried (kind 3), 102 every other; the item's enabling is set and the record is done.
// What it changes is in Engine::takeItem and the view-item record.
// (Games 6 to 9: the same record for one item only, no groups; `item-enable/index-table` and
// `item-enable:words-first/index-table` tell games 7 and 8, whose disabled items say their remarks otherwise (see
// Engine::takeItem).)
class ItemEnable : public Record {
public:
    explicit ItemEnable(int form = 0) : form_(form) {}
    void read(In& in) override {
        item_ = in.s16();
        disable_ = in.s16() != 0;
        speaks_ = in.s16();
    }
    void execute(Engine& e) override {
        const auto& items = e.boot().items;
        if (form_ != 0) e.keptText("item enable form") = std::to_string(form_);
        if (item_ >= 100 && item_ <= 102 && !e.has(Feature::itemEnableForms)) {
            for (size_t i = 0; i < items.size(); ++i) {
                const bool lookedAt = items[i].keep == 3;
                if (item_ == 100 || (item_ == 101) == lookedAt) e.setItemEnable(int16_t(i), disable_, speaks_);
            }
        } else {
            e.setItemEnable(item_, disable_, speaks_);
        }
        done = true;
    }

private:
    int form_ = 0;
    int16_t item_ = 0, speaks_ = 0;
    bool disable_ = false;
};

// (Game 17) A list of items as a collection record writes it: a count (-1: a most and a kind first, then the
// count), then the items, whose kind is told by their size, the list ending the record (as in the original): 8
// bytes a number, 33 a name, 1 a yes-or-no. Numbers are kept by their exact bits, so that they compare as the
// original compares them.
struct CollectionItems {
    uint8_t kind = 0;  // 0 numbers, 1 names, 2 yes-or-nos (as Engine::Collection)
    uint32_t most = 0x7FFFFFFF;
    std::vector<std::string> items;
    void read(In& in) {
        int16_t n = in.s16();
        if (n == -1) {
            most = in.u32();
            in.u32();  // (the kind as written; told again by the items' size)
            n = in.s16();
        }
        if (n <= 0) return;
        const size_t each = in.remaining() / size_t(n);
        kind = each == 33 ? 1 : each == 1 ? 2 : 0;
        for (int16_t i = 0; i < n; ++i) {
            if (kind == 1) {
                items.push_back(in.name());
            } else if (kind == 2) {
                items.push_back(in.u8() != 0 ? "1" : "0");
            } else {
                const uint32_t lo = in.u32(), hi = in.u32();
                char text[20];
                std::snprintf(text, sizeof text, "%08x%08x", hi, lo);
                items.push_back(text);
            }
        }
    }
};

// (Game 17) Makes a collection (mode 0: replacing one of the name only if told to; at most so many items, of
// one kind) or deletes one (mode 1). A record may delete its collection when it goes, as its scene is left: every
// deleting record does (the original's default), and a making one when told to. Its debug display is left out: in
// games 17 and 18 it is drawn only when the record's own byte asks for it (the game ending
// with its error unless DebugOutput is on), and no record of either game sets that byte.
class CollectionControl : public Record {
public:
    void read(In& in) override { throw Error("collection record read without an engine"); (void)in; }
    void readWith(In& in, Engine& e) override {
        mode_ = in.u8();
        name_ = in.name();
        if (mode_ == 0) {
            replace_ = in.u8() != 0;
            deleteWhenGone_ = in.u8() != 0;
            most_ = in.u32();
            const uint8_t kind = in.u8();
            kind_ = kind == 1 ? 1 : kind == 2 ? 2 : 0;
            in.u8();  // (the debug display: none in games 17 and 18)
            in.rect();
            in.u32();  // (its color)
        } else if (mode_ != 1) {
            throw Error("a collection record of mode " + std::to_string(mode_));
        }
        (void)e;
    }
    void execute(Engine& e) override {
        // (Bound to go with the scene as it is made, not as the record is read: records are read also to describe the
        // game, which then bound every such collection of every scene read to the scene stood in.)
        if (mode_ == 0 && deleteWhenGone_) e.deleteWithScene(name_);
        if (mode_ == 0) e.makeCollection(name_, kind_, most_, replace_);
        else e.deleteCollection(name_);
        done = true;
    }

private:
    uint8_t mode_ = 0, kind_ = 0;
    std::string name_;
    bool replace_ = false, deleteWhenGone_ = true;
    uint32_t most_ = 0x7FFFFFFF;
};

// (Game 17) Adds items at the end of a collection, the oldest going while there are more than it keeps; a
// collection not made is only logged.
class CollectionEdit : public Record {
public:
    void read(In& in) override {
        const uint8_t type = in.u8();
        if (type != 1) throw Error("a collection edit of type " + std::to_string(type));
        name_ = in.name();
        items_.read(in);
    }
    void execute(Engine& e) override {
        Engine::Collection* c = e.collection(name_);
        if (!c) {
            e.log("collection " + name_ + " edited, which is not made");
            // (Game 17: the error routine's warning, the collection's name and the game's
            // words after it given as the module, with no error.)
            if (e.has(Feature::collectionWarnings)) e.programWarning("", name_ + e.placedText("program-error", "collection_add_missing"));
            else KROL_FALLBACK("chunk.collection.missing", name_);
        } else if (!items_.items.empty() && c->kind != items_.kind) {
            e.log("collection " + name_ + " edited with items of another kind");
        } else {
            c->items.insert(c->items.end(), items_.items.begin(), items_.items.end());
            while (c->items.size() > c->most) c->items.erase(c->items.begin());
        }
        done = true;
    }

private:
    std::string name_;
    CollectionItems items_;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (records/records_inventory.inc).
    void facts(std::vector<Fact>& out) const override;
#endif
};

// (Game 17) Tests a collection and sets a flag by the outcome (as in the original): type 0, whether it holds
// every item given (repeats counted, order not); 1, whether it is the items given, in order; 3, whether each item
// is the given one at its place, the given list repeated; the first flag when so, the second when not. Type 2
// compares its count with a number: the first flag when more, the second when as many, the third when fewer. A
// collection not made sets nothing.
class CollectionCheck : public Record {
public:
    void read(In& in) override {
        type_ = in.u8();
        name_ = in.name();
        if (type_ > 3) throw Error("a collection check of type " + std::to_string(type_));
        const int pairs = type_ == 2 ? 3 : 2;
        for (int i = 0; i < pairs; ++i) {
            Flag f;
            f.label = in.s16();
            f.value = in.u8();
            flags_.push_back(f);
        }
        if (type_ == 2) count_ = in.u32();
        else items_.read(in);
    }
    void execute(Engine& e) override {
        done = true;
        const Engine::Collection* c = e.collection(name_);
        if (!c) {
            e.log("collection " + name_ + " tested, which is not made");
            // (Game 17: the error routine's warning, as for an edit; see CollectionEdit.)
            if (e.has(Feature::collectionWarnings)) e.programWarning("", name_ + e.placedText("program-error", "collection_check_missing"));
            else KROL_FALLBACK("chunk.collection.missing", name_);
            return;
        }
        size_t outcome = 0;
        if (type_ == 2) {
            outcome = c->items.size() > count_ ? 0 : c->items.size() == count_ ? 1 : 2;
        } else {
            const std::vector<std::string>& want = items_.items;
            bool so = true;
            if (type_ == 0) {
                std::vector<std::string> left = c->items;
                for (const std::string& w : want) {
                    const auto at = std::find(left.begin(), left.end(), w);
                    if (at == left.end()) so = false;
                    else left.erase(at);
                }
            } else if (type_ == 1) {
                so = c->items == want;
            } else {
                for (size_t i = 0; i < c->items.size() && so; ++i) so = !want.empty() && c->items[i] == want[i % want.size()];
            }
            outcome = so ? 0 : 1;
        }
        if (flags_[outcome].label != kNoFlag) e.setFlag(flags_[outcome]);
    }

private:
    uint8_t type_ = 0;
    std::string name_;
    std::vector<Flag> flags_;
    uint32_t count_ = 0;
    CollectionItems items_;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (records/records_inventory.inc).
    void facts(std::vector<Fact>& out) const override;
#endif
};

// Adds an item to the inventory, the item's number alone (ADD_INVENTORY_NO_HS of games 1 to 5: 2 bytes).
class AddItemShort : public Record {
public:
    void read(In& in) override { item_ = in.s16(); }
    void execute(Engine& e) override {
        if (e.heldItem() != item_) e.addItem(item_);
        done = true;
    }

private:
    int16_t item_ = 0;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (records/records_inventory.inc).
    void facts(std::vector<Fact>& out) const override;
#endif
};

// Changes how much the player has of something (money, fuel): at once, or when a place is clicked. A
// change that would leave less than nothing is not made. It can show the thing's own art and its amount
// while it is there, and go to a scene once the change is made.
class ResourceUse : public Record {
public:
    // (game 15 names first the character whose resources change.)
    explicit ResourceUse(bool perCharacter = false) : perCharacter_(perCharacter) {}
    void read(In& in) override {
        if (perCharacter_) character_ = in.u8();
        resource_ = in.s16();
        amount_ = in.s16();
        mode_ = in.u8();
        flag_.label = in.s16();
        flag_.value = in.u8();
        failSound_ = in.name();
        doneSound_ = in.name();
        area_ = in.rect();
        ownPointer_ = in.u8() != 0;  // whether the pointer over the place is the resource's own
        next_.scene = in.u16();
        next_.continueSound = in.u16() != 0;
        showArt_ = in.u8() != 0;
        artX_ = in.s32();
        artY_ = in.s32();
        showAmount_ = in.u8() != 0;
        amountX_ = in.s32();
        amountY_ = in.s32();
    }
    bool clickable() const override { return !area_.empty(); }
    void execute(Engine& e) override {
        const BootData::Resource* info = resource_ >= 0 && size_t(resource_) < e.boot().resources.size()
                                             ? &e.boot().resources[size_t(resource_)] : nullptr;
        // (Game 12: over the place the pointer is 31 and the resource's number when the
        // record's byte asks for the resource's own, else the plain one.)
        // (Games 14 to 16: the same with 35 and the resource's number.)
        if (const int first = e.layout(Layout::resourcePointer)) cursor = uint16_t(ownPointer_ ? first + std::max<int16_t>(resource_, 0) : 0);
        show(e, info);
        if (state == State::Begin) {
            state = State::Run;
            if (area_.empty()) state = State::Trigger;
        }
        if (state == State::Run) {
            if (waiting_) {
                if (e.soundPlaying(channel_)) return;
                waiting_ = false;
                if (made_) {
                    hasHotspot = false;
                    if (next_.scene != kNoScene) e.changeScene(next_);
                    finish();
                    return;
                }
                // (Games 12, 14 and 15: a try that fails ends the record as one that
                // succeeds does, with no change of scene.)
                if (area_.empty() || e.has(Feature::failedTryEndsRecord)) {
                    finish();
                    return;
                }
            }
            hasHotspot = !area_.empty();
            hotspot = area_;
            return;
        }
        // Trigger: make the change, if it can be made.
        hasHotspot = false;
        double amount = amount_;
        if (mode_ == kAddFromTable || mode_ == kSetFromTable) {
            // (Game 15: 255 is the number itself; any other the table's value cut to a whole
            // number, one never set counting as its 9999.)
            if (e.has(Feature::resourceNumber255)) {
                amount = amount_ == 255 ? 255.0 : std::trunc(e.value(size_t(amount_)));
            } else {
                const double listed = e.value(size_t(amount_));
                amount = listed == kNoValue ? 0 : listed;
            }
        }
        const bool sets = mode_ == kSet || mode_ == kSetFromTable;
        double after = sets ? amount : e.characterResource(character_, size_t(resource_)) + amount;
        made_ = sets || after >= 0;
        // (Game 14: a value above the resource's most becomes 0.)
        if (e.has(Feature::resourceOverMostZero) && info && after > double(info->most)) after = 0;
        if (made_) {
            e.setCharacterResource(character_, size_t(resource_), after);
            if (flag_.label >= 0) e.setFlag(flag_);
        }
        e.log("resource " + std::to_string(resource_) + (made_ ? " is now " + std::to_string(e.resource(size_t(resource_))) : " is too low for this"));
        std::string sound = made_ ? doneSound_ : failSound_;
        std::string key = lowerAscii(sound);
        // (Game 12: a sound of "NO SOUND" or none says one of the resource's own three
        // remarks of the kind, the cannot ones or the done ones, picked by chance; only "NO SOUND PLAY" is silent.
        // Games 14 to 16 the same; game 16's table entry is laid out as 14's, two
        // bytes on from 12's, its table the UIRC chunk of the first look's own boot file, which Engine::boot appends.)
        const bool resourceRemarks = e.has(Feature::resourceRemarks);
        if (resourceRemarks && info && (sound.empty() || key == "no sound")) {
            std::vector<std::string> remarks;
            for (size_t i = made_ ? 3 : 0; i < (made_ ? 6u : 3u); ++i) {
                if (!info->sounds[i].empty() && lowerAscii(info->sounds[i]) != "no sound") remarks.push_back(info->sounds[i]);
            }
            sound = remarks.empty() ? std::string() : remarks[krol::UniformInt<size_t>(0, remarks.size() - 1)(e.random())];
            key = lowerAscii(sound);
        }
        if (!sound.empty() && key != "no sound" && key != "no sound play") {
            channel_ = info ? info->channel : 0;
            e.playSound(sound, channel_, 1, info ? info->volume : 100);
        }
        waiting_ = true;
        state = State::Run;
    }

private:
    enum { kSet = 0, kAdd = 1, kAddFromTable = 2, kSetFromTable = 3 };
    static constexpr int32_t kArtZ = 700;

    void show(Engine& e, const BootData::Resource* info) {
        if (!info) return;
        if (showArt_ && e.resources().has(info->image)) {
            e.draw({kArtZ, e.resources().image(info->image), info->source, artX_, artY_});
        }
        if (showAmount_ && info->font < e.fonts().count()) {
            // The bare number, whatever the resource's decimals; the place given is the letters' bottom row.
            const std::string text = amountText(e.resource(size_t(resource_)), 0);
            if (text != shownText_ || !amountPicture_) {
                shownText_ = text;
                int32_t used = 0;
                const Fonts& fonts = e.fonts();
                amountPicture_ = std::make_shared<Surface>(
                    fonts.render(info->font, text, fonts.width(info->font, text) + 4, fonts.lineHeight(info->font), 0, 0, used));
            }
            e.draw({kArtZ + 1, amountPicture_, amountPicture_->bounds(), amountX_,
                    amountY_ - e.fonts().lineHeight(info->font) + 1});
        }
    }

    bool perCharacter_;
    uint8_t character_ = Engine::kPlayingCharacter;
    int16_t resource_ = 0, amount_ = 0;
    uint8_t mode_ = 0;
    Flag flag_;
    std::string failSound_, doneSound_;
    Rect area_;
    SceneChange next_;
    bool showArt_ = false, showAmount_ = false;
    int32_t artX_ = 0, artY_ = 0, amountX_ = 0, amountY_ = 0;
    bool waiting_ = false, made_ = false, ownPointer_ = false;
    int channel_ = 0;
    std::string shownText_;
    std::shared_ptr<Surface> amountPicture_;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (records/records_inventory.inc).
    void places(std::vector<Place>& out) const override;
    void facts(std::vector<Fact>& out) const override;
#endif
};

// Gives an item a remark of its own, in place of those it has in the boot data.
class ItemRemark : public Record {
public:
    // perCharacter: game 15's inventory sound override, laid out as game 12's with the spare byte after the item the
    // character.
    explicit ItemRemark(bool perCharacter = false) : perCharacter_(perCharacter) {}
    void read(In& in) override {
        command_ = in.u8();
        item_ = in.u16();
        character_ = in.u8();
        in.skip(1);  // spare
        words_ = in.pieces(60);  // the remark's words (the text table has them under the sound's name)
        sound_ = in.name();
        // (The rest of the record's sound description: its channel, three words not used here, its loop count, volume
        // and pan; game 15 copies them with the name.)
        channel_ = in.u16();
        in.skip(6);
        loops_ = in.u32();
        volume_ = in.u16();
        pan_ = in.s16();
    }
    void execute(Engine& e) override {
        // (Game 15: the override is kept per character and item, 9 meaning the character
        // played; 0 sets "NO SOUND", 1 clears it, 2 sets the record's sound, 3 the name of the PUIV chunk last read
        // (the character played's); any other command is the data's slip and does nothing. The override is a whole
        // sound description: 2 copies the record's own, 3 the PUIV chunk's, 0 only the name, the rest as it was.)
        if (perCharacter_ && e.has(Feature::itemRemarksPerCharacter)) {
            const uint8_t character = character_ == 9 ? e.playerCharacter() : character_;
            const int16_t key = Engine::itemRemarkKey(character, item_);
            if (command_ == 0) {
                e.setItemRemark(key, "NO SOUND");
            } else if (command_ == 1) {
                e.clearItemRemark(key);
            } else if (command_ == 2) {
                e.setItemRemark(key, sound_);
                e.setRemarkSound(key, channel_, loops_, volume_, pan_);
            } else if (command_ == 3) {
                e.setItemRemark(key, e.playedItemSoundsName());
                e.setRemarkSoundFromItemSounds(key);
            } else {
                e.log("item remark: command " + std::to_string(command_) + " is not a command");
            }
            done = true;
            return;
        }
        // (Game 12: 0 silences the item's remarks, 1 gives it back its own, 2 sets the
        // record's; 3 takes the engine's current words and sound, which are not kept here: no record of game 12 uses
        // command 3, so it is only logged.)
        // (Games 3 to 11 have the same four commands; no record of games 3 to 11 uses command 3
        // either, so it is logged there too.)
        if (e.has(Feature::remarkCommandsLogged) && command_ != 2) {
            if (command_ == 0) e.setItemRemark(int16_t(item_), "NO SOUND");
            else if (command_ == 1) e.clearItemRemark(int16_t(item_));
            else e.log("item remark: command " + std::to_string(command_) + " is not handled");
            done = true;
            return;
        }
        e.setItemRemark(int16_t(item_), sound_);
        // (Games 10 and 11: the override is the record's whole sound description, played at
        // its own volume, and its own words are what the remark says when the text table has none of 60 letters or
        // fewer under its sound's name. Kept here in game 15's description store and among the kept texts.)
        // (Games 6 to 9: the override is kept whole the same way; game 9 says it at
        // its own volume with its own words, see Engine::takeItem. Games 3 to 5 the same: a
        // place wanting the item shows the record's words and plays its description, see Engine::clickRecords.)
        if (e.has(Feature::recordRemarkWords)) {
            e.setRemarkSound(int16_t(item_), channel_, loops_, volume_, pan_);
            e.keptText("item remark words " + std::to_string(item_)) = words_;
        }
        done = true;
    }

private:
    bool perCharacter_ = false;
    uint8_t command_ = 2, character_ = 0;
    uint16_t item_ = 0;
    std::string sound_, words_;
    uint16_t channel_ = 0, volume_ = 100;
    uint32_t loops_ = 1;
    int16_t pan_ = 0;
};

// Goes to an item's close-up scene, giving the player the item first if the record says so.
class ViewItem : public Record {
public:
    void read(In& in) override {
        item_ = in.u16();
        // (Game 17's is the item alone: it is looked at, not given.)
        if (in.remaining() >= 2) gives_ = in.u16() != 0;
    }
    void execute(Engine& e) override {
        if (gives_ && !e.hasItem(int16_t(item_))) e.addItem(int16_t(item_));
        e.viewItem(int16_t(item_));
        done = true;
    }

private:
    uint16_t item_ = 0;
    bool gives_ = false;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (records/records_inventory.inc).
    void facts(std::vector<Fact>& out) const override;
#endif
};

// (Game 10) The view of an item: the item and a word that keeps it as the item being viewed.
// Only an item looked at, not carried (kind 3), with a close-up scene and not disabled (see ItemEnable) is viewed: the
// item is never given. With the word 1, as every record of the game has it, the close-up is come back from as the
// inventory's own (Engine::viewItem); the word 0 goes to the close-up without keeping the item as viewed. Games 8 and
// 9 (games 6 to 9) the same.
class ViewItemCloseUp : public Record {
public:
    void read(In& in) override {
        item_ = in.s16();
        keeps_ = in.s16() != 0;
    }
    void execute(Engine& e) override {
        const auto& items = e.boot().items;
        // (Games 6 to 9, games 8 and 9: the same rule; a close-up scene of 0 is refused too.)
        if (item_ >= 0 && size_t(item_) < items.size() && items[size_t(item_)].keep == 3 && items[size_t(item_)].scene != kNoScene &&
            !(e.has(Feature::closeUpSceneZeroRefused) && items[size_t(item_)].scene == 0) && !e.itemDisabled(item_)) {
            // (Game 10: the word 1 keeps the item as the one being viewed, any other clears
            // that, the item taken out of the row either way; the record itself plays no click. Games 8 and 9 the
            // same.)
            e.viewItem(item_, keeps_);
        }
        done = true;
    }

private:
    int16_t item_ = -1;
    bool keeps_ = true;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (records/records_inventory.inc).
    void facts(std::vector<Fact>& out) const override;
#endif
};

}  // namespace

void addInventoryRecords(std::map<std::string, Maker>& to) {
    to.insert({
        {"item-enable", made<ItemEnable>},
        {"item-enable/index-table", made<ItemEnable, 7>},
        {"item-enable:words-first/index-table", made<ItemEnable, 8>},
        {"add-item", made<ItemChange, false, ItemChange::kPlain>},
        {"add-item/two-characters", made<ItemChange, false, ItemChange::kNumbered>},
        {"add-item/interface-panels", made<ItemChange, false, ItemChange::kNumberedNoSwap>},
        {"add-item/character-boot-files", made<ItemChange, false, ItemChange::kNamed>},
        {"remove-item", made<ItemChange, true, ItemChange::kPlain>},
        {"remove-item/two-characters", made<ItemChange, true, ItemChange::kNumbered>},
        {"remove-item/character-boot-files", made<ItemChange, true, ItemChange::kNamed>},
        {"collection-control", made<CollectionControl>},
        {"collection-edit", made<CollectionEdit>},
        {"collection-check", made<CollectionCheck>},
        {"add-item:short", made<AddItemShort>},
        {"resource-use", made<ResourceUse>},
        {"resource-use/two-characters", made<ResourceUse, true>},
        {"item-remark", made<ItemRemark>},
        {"item-remark/two-characters", made<ItemRemark, true>},
        {"view-item", made<ViewItem>},
        {"view-item/inventory-controls", made<ViewItemCloseUp>},
    });
}

}  // namespace krol::game

#ifdef KROL_ENGINE_QUERY
#include "../../testaids/records/records_inventory.inc"
#endif
