// Part of the Krolmeister Project (2019-2026).

// Reply logic that the older games keep in their program code.
//
// A package may carry the game's executable, whole and unchanged (DD-009).
// It holds the routines that decide which story-dependent replies and which
// goodbye a conversation offers; the manifest says where they begin. This class interprets that machine code
// directly: reads of flag and inventory storage are answered from the running
// game, and the routine's calls to "add a reply" are collected as the result.
// It understands only the instructions those routines use, and stops with an
// error on anything else.
//
// A package made with a supplement (a .krolsup file given to the packager; see docs/spec/package-format.md) carries
// the same decisions as a table instead: for each character, each line's sound, scene and tests, in order. The class
// then answers from the table, with the same results, order and scenes.
#pragma once

#include <map>
#include <optional>
#include <random>

#include "../base/json.h"
#include "../archive/package.h"
#include "../base/random.h"

namespace krol::game {

// The parts of the running game that the program's reply routines look at.
class ProgramState {
public:
    virtual ~ProgramState() = default;
    virtual uint32_t flagValue(uint32_t index) = 0;   // as the game's scripts stored it
    virtual bool itemHeld(uint32_t index) = 0;
    virtual uint32_t difficulty() = 0;
    virtual std::mt19937& random() = 0;
    virtual void log(const std::string& line) = 0;
};

struct ProgramReply {
    std::string sound;   // also the key of the reply's text
    uint16_t scene = 0;  // where picking it leads
    std::string text;    // the text the routine copied into the record (see setLookupCopies); else empty
};

class ExeLogic {
public:
    // Returns nullptr if the package carries no game program. `note` then says why,
    // in the packager's words.
    static std::unique_ptr<ExeLogic> load(GamePackage& package, std::string& note);
    // The same from a manifest's "exe" section and the program it describes, or from a "reply_table" section.
    static std::unique_ptr<ExeLogic> fromProgram(const Json& exe, Bytes program);
    static std::unique_ptr<ExeLogic> fromTable(const Json& table);

    // The settings each game's reply routines take (the scene's place, the item values, the text helper; below).
    void applyGameRules(int replySceneAfterName, bool heldItemValues, bool lookupCopies);
    // True when the decisions come from a table (a supplement) rather than the packaged program.
    bool fromSupplement() const { return table_ != nullptr; }

    // Text a mechanic shows that the original keeps in its program: read from the packaged
    // program at the place the manifest gives. Empty if the package does not place it.
    std::string text(const std::string& mechanic, const std::string& name) const;

    // Where a reply's scene lies in the record the routines fill in, as the game's program reads it (0: no place given
    // for this game, the store rule stands; see Machine::call).
    void setReplySceneAt(uint32_t offset) { replySceneAt_ = offset; }

    // What the program's item slots hold for an item in hand and one not (1 and 0 unless given; game 2: 2 and 1).
    void setItemValues(uint32_t held, uint32_t notHeld) {
        itemHeld_ = held;
        itemNotHeld_ = notHeld;
    }

    // The text helper the routines call copies the reply's text from the program into the record (to, from, length),
    // and the reply's text is the record's (games 1 and 2); otherwise the engine looks the text up by the sound's name.
    void setLookupCopies(bool copies) { lookupCopies_ = copies; }

    size_t replyCharacters() const;
    size_t goodbyeCharacters() const;

    // Runs the routine for a character. If the code does something this
    // interpreter does not understand, the run stops there, the engine's log
    // says so, and the replies added up to that point are returned.
    std::vector<ProgramReply> replies(ProgramState& state, size_t character);
    std::optional<ProgramReply> goodbye(ProgramState& state, size_t character);

private:
    struct Range {
        uint32_t address = 0;
        Bytes bytes;
    };
    struct Storage {
        enum class Kind { Flags, Items, Difficulty, Unknown };
        Kind kind = Kind::Unknown;
        uint32_t address = 0;
        uint32_t stride = 4;
        uint32_t count = 0;  // elements the routines are known to look at
    };

    std::vector<ProgramReply> run(ProgramState& state, uint32_t routine);

    struct Table;
    struct TableRoutine;
    std::vector<ProgramReply> runTable(ProgramState& state, const TableRoutine& routine);
    std::shared_ptr<const Table> table_;

    std::vector<Range> ranges_;
    std::vector<Storage> storage_;
    std::vector<uint32_t> replyRoutines_, goodbyeRoutines_;
    std::map<std::string, uint32_t> texts_;  // "mechanic/name" -> address
    uint32_t lookup_ = 0, addReply_ = 0, addGoodbye_ = 0, random_ = 0;
    // Bytes of arguments each of those routines removes from the stack itself.
    uint32_t lookupPops_ = 0, addReplyPops_ = 0, addGoodbyePops_ = 0;
    uint32_t replySceneAt_ = 0;
    uint32_t itemHeld_ = 1, itemNotHeld_ = 0;
    bool lookupCopies_ = false;

    friend class Machine;
};

}  // namespace krol::game
