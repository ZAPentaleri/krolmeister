// Part of the Krolmeister Project (2019-2026).

#include "exelogic.h"
#include "../base/fallback.h"

#include <algorithm>
#include <random>

#include "../base/json.h"

namespace krol::game {

namespace {

constexpr uint32_t kStackBase = 0x7FF00000u;
constexpr uint32_t kStackSize = 0x8000u;
constexpr uint32_t kReturnToHost = 0xFFFFFFF0u;  // "return address" that ends the run
constexpr uint64_t kStepLimit = 4'000'000;

// The record a routine fills in before adding a reply: 400 bytes of text
// after a 6-byte head, then the sound name. The scene to go to is the first
// 16-bit field after the name field, whose length differs between original-engine
// versions: the engine gives its place for the game
// (setReplySceneAt; game V01 and games 1 and 2 at 0x1a1, games 4 and 10 at 0x1b8). Those
// are all the games whose packages carry reply logic; for a program given in place of
// the installed one the scene is the lowest 16-bit store the routine made past the
// name since its previous reply.
constexpr uint32_t kRecordText = 6;
constexpr uint32_t kRecordTextSize = 400;
constexpr uint32_t kRecordSound = 0x196;
constexpr uint32_t kRecordSoundSize = 33;

std::string hex(uint32_t v) {
    static const char digits[] = "0123456789abcdef";
    std::string s(8, '0');
    for (int i = 7; i >= 0; --i, v >>= 4) s[size_t(i)] = digits[v & 15];
    return s;
}

}  // namespace

// A deliberately small interpreter for 32-bit x86: flat memory, eight
// registers, four flags, and only the instructions the reply routines use.
class Machine {
public:
    Machine(const ExeLogic& logic, ProgramState& engine) : logic_(logic), engine_(engine), stack_(kStackSize, 0) {}

    std::vector<ProgramReply> run(uint32_t entry) {
        std::fill(std::begin(reg_), std::end(reg_), 0u);
        reg_[kEsp] = kStackBase + kStackSize - 0x100;
        push(kReturnToHost);
        eip_ = entry;
        try {
            for (uint64_t steps = 0; eip_ != kReturnToHost; ++steps) {
                if (steps > kStepLimit) throw Error("the reply routine did not finish");
                step();
            }
        } catch (const Error& ex) {
            // Keep what the routine had added so far; the caller reports the rest as lost.
            problem_ = ex.what();
        }
        return std::move(out_);
    }

private:
    enum { kEax, kEcx, kEdx, kEbx, kEsp, kEbp, kEsi, kEdi };
    struct Operand {
        bool isRegister = false;
        int reg = 0;
        uint32_t address = 0;
    };

    // ── memory ──────────────────────────────────────────────────────────
    bool inStack(uint32_t a) const { return a >= kStackBase && a < kStackBase + kStackSize; }

    const ExeLogic::Range* rangeAt(uint32_t a) const {
        for (const ExeLogic::Range& r : logic_.ranges_) {
            if (a >= r.address && a - r.address < r.bytes.size()) return &r;
        }
        return nullptr;
    }

    // The game state behind an address in the original's storage, if it is one.
    bool storageByte(uint32_t a, uint8_t& value) const {
        const ExeLogic::Storage* best = nullptr;
        for (const ExeLogic::Storage& s : logic_.storage_) {
            if (a >= s.address && a - s.address < s.stride * s.count && (!best || s.address > best->address)) best = &s;
        }
        if (!best) return false;
        const uint32_t index = (a - best->address) / best->stride;
        const uint32_t byte = (a - best->address) % best->stride;
        uint32_t element;
        if (best->kind == ExeLogic::Storage::Kind::Flags) {
            // Flags are stored by number, holding whatever the scripts set.
            element = engine_.flagValue(index);
        } else if (best->kind == ExeLogic::Storage::Kind::Items) {
            element = engine_.itemHeld(index) ? logic_.itemHeld_ : logic_.itemNotHeld_;
        } else {
            element = engine_.difficulty();
        }
        value = byte < 4 ? uint8_t(element >> (8 * byte)) : 0;
        return true;
    }

    uint8_t read8(uint32_t a) const {
        if (inStack(a)) return stack_[a - kStackBase];
        if (const ExeLogic::Range* r = rangeAt(a)) return r->bytes[a - r->address];
        uint8_t v = 0;
        if (storageByte(a, v)) return v;
        throw Error("the reply routine reads program memory at " + hex(a) + ", which the package does not describe");
    }

    uint32_t read(uint32_t a, int size) const {
        uint32_t v = 0;
        for (int i = 0; i < size; ++i) v |= uint32_t(read8(a + uint32_t(i))) << (8 * i);
        return v;
    }

    void write(uint32_t a, int size, uint32_t v) {
        for (int i = 0; i < size; ++i) {
            if (!inStack(a + uint32_t(i))) throw Error("the reply routine writes program memory at " + hex(a));
            stack_[a + uint32_t(i) - kStackBase] = uint8_t(v >> (8 * i));
        }
        if (size == 2 && noteWordStores_) wordStores_.push_back(a);
    }

    void push(uint32_t v) {
        reg_[kEsp] -= 4;
        write(reg_[kEsp], 4, v);
    }
    uint32_t pop() {
        const uint32_t v = read(reg_[kEsp], 4);
        reg_[kEsp] += 4;
        return v;
    }

    // ── decoding ────────────────────────────────────────────────────────
    uint8_t fetch8() {
        if (!rangeAt(eip_)) throw Error("the reply routine runs outside the code in the package, at " + hex(eip_));
        return read8(eip_++);
    }
    uint32_t fetch(int size) {
        uint32_t v = 0;
        for (int i = 0; i < size; ++i) v |= uint32_t(fetch8()) << (8 * i);
        return v;
    }
    int32_t fetchSigned8() { return int8_t(fetch8()); }

    Operand modrm(int& field) {
        const uint8_t b = fetch8();
        const int mod = b >> 6, rm = b & 7;
        field = (b >> 3) & 7;
        Operand op;
        if (mod == 3) {
            op.isRegister = true;
            op.reg = rm;
            return op;
        }
        uint32_t a = 0;
        if (rm == 4) {
            const uint8_t sib = fetch8();
            const int scale = sib >> 6, index = (sib >> 3) & 7, base = sib & 7;
            if (index != 4) a += reg_[index] << scale;
            if (base == 5 && mod == 0) a += fetch(4); else a += reg_[base];
        } else if (rm == 5 && mod == 0) {
            a = fetch(4);
        } else {
            a = reg_[rm];
        }
        if (mod == 1) a += uint32_t(fetchSigned8());
        if (mod == 2) a += fetch(4);
        op.address = a;
        return op;
    }

    static uint32_t mask(int size) { return size == 4 ? 0xFFFFFFFFu : size == 2 ? 0xFFFFu : 0xFFu; }

    uint32_t getReg(int r, int size) const {
        if (size == 1) return r < 4 ? reg_[r] & 0xFF : (reg_[r - 4] >> 8) & 0xFF;
        return reg_[r] & mask(size);
    }
    void setReg(int r, int size, uint32_t v) {
        if (size == 4) reg_[r] = v;
        else if (size == 2) reg_[r] = (reg_[r] & 0xFFFF0000u) | (v & 0xFFFF);
        else if (r < 4) reg_[r] = (reg_[r] & 0xFFFFFF00u) | (v & 0xFF);
        else reg_[r - 4] = (reg_[r - 4] & 0xFFFF00FFu) | ((v & 0xFF) << 8);
    }
    uint32_t get(const Operand& op, int size) const { return op.isRegister ? getReg(op.reg, size) : read(op.address, size); }
    void set(const Operand& op, int size, uint32_t v) {
        if (op.isRegister) setReg(op.reg, size, v); else write(op.address, size, v & mask(size));
    }

    // ── arithmetic ──────────────────────────────────────────────────────
    void setLogicFlags(uint32_t r, int size) {
        r &= mask(size);
        zf_ = r == 0;
        sf_ = (r >> (size * 8 - 1)) & 1;
        cf_ = of_ = false;
    }

    // The eight classic operations: add, or, adc, sbb, and, sub, xor, cmp.
    uint32_t alu(int op, uint32_t a, uint32_t b, int size) {
        const uint32_t m = mask(size);
        const int top = size * 8 - 1;
        a &= m;
        b &= m;
        uint32_t r;
        switch (op) {
            case 0:
                r = (a + b) & m;
                cf_ = r < a;
                of_ = ((~(a ^ b) & (a ^ r)) >> top) & 1;
                zf_ = r == 0;
                sf_ = (r >> top) & 1;
                return r;
            case 1: r = a | b; setLogicFlags(r, size); return r;
            case 4: r = a & b; setLogicFlags(r, size); return r;
            case 6: r = a ^ b; setLogicFlags(r, size); return r;
            case 5:
            case 7:
                r = (a - b) & m;
                cf_ = a < b;
                of_ = (((a ^ b) & (a ^ r)) >> top) & 1;
                zf_ = r == 0;
                sf_ = (r >> top) & 1;
                return op == 7 ? a : r;
            default:
                throw Error("the reply routine uses arithmetic this engine does not interpret");
        }
    }

    bool condition(int cc) const {
        bool r;
        switch (cc >> 1) {
            case 0: r = of_; break;
            case 1: r = cf_; break;
            case 2: r = zf_; break;
            case 3: r = cf_ || zf_; break;
            case 4: r = sf_; break;
            case 6: r = sf_ != of_; break;
            case 7: r = zf_ || sf_ != of_; break;
            default: throw Error("the reply routine tests a condition this engine does not interpret");
        }
        return (cc & 1) ? !r : r;
    }

    // ── calls into the original engine ──────────────────────────────────
    void call(uint32_t target) {
        // Some programs reach every routine through a stub that only jumps to it.
        for (int hops = 0; hops < 3 && rangeAt(target) && read8(target) == 0xE9; ++hops) {
            target = target + 5 + read(target + 1, 4);
        }
        if (target == logic_.lookup_ && logic_.lookup_ != 0) {
            // Fetches the reply's text; the engine looks text up itself, unless the helper is the program's copy of the
            // text into the record (games 1 and 2: to, from, length), which is then made.
            if (logic_.lookupCopies_) {
                const uint32_t to = read(reg_[kEsp], 4), from = read(reg_[kEsp] + 4, 4), length = read(reg_[kEsp] + 8, 4);
                if (length > kRecordTextSize) throw Error("the reply routine copies a text longer than a reply's");
                for (uint32_t i = 0; i < length; ++i) write(to + i, 1, read8(from + i));
            }
            reg_[kEax] = 0;
            reg_[kEsp] += logic_.lookupPops_;
        } else if (target == logic_.addReply_ || (target == logic_.addGoodbye_ && logic_.addGoodbye_ != 0)) {
            const uint32_t record = read(reg_[kEsp], 4);
            reg_[kEsp] += target == logic_.addReply_ ? logic_.addReplyPops_ : logic_.addGoodbyePops_;
            ProgramReply reply;
            if (logic_.lookupCopies_) {  // the text the routine copied in, kept as a record's text field is read
                for (uint32_t i = 0; i < kRecordTextSize; ++i) {
                    if (const char c = char(read8(record + kRecordText + i))) reply.text.push_back(c);
                }
                while (!reply.text.empty() && reply.text.back() == ' ') reply.text.pop_back();
            }
            for (uint32_t i = 0; i < kRecordSoundSize; ++i) {
                const char c = char(read8(record + kRecordSound + i));
                if (!c) break;
                reply.sound.push_back(c);
            }
            const uint32_t afterName = record + kRecordSound + uint32_t(reply.sound.size()) + 1;
            uint32_t scene = logic_.replySceneAt_ != 0 ? record + logic_.replySceneAt_ : 0;
            for (uint32_t a : wordStores_) {
                if (logic_.replySceneAt_ != 0) break;
                if (a >= afterName && a < record + kRecordSound + 0x80 && (scene == 0 || a < scene)) scene = a;
            }
            if (scene == 0) throw Error("a reply was added without a scene to go to");
            reply.scene = uint16_t(read(scene, 2));
            wordStores_.clear();
            out_.push_back(std::move(reply));
        } else if (target == logic_.random_ && logic_.random_ != 0) {
            reg_[kEax] = krol::UniformInt<uint32_t>(0, 0x7FFF)(engine_.random());
        } else if (rangeAt(target)) {
            push(eip_);
            eip_ = target;
        } else {
            throw Error("the reply routine calls program code at " + hex(target) + ", which the package does not carry");
        }
    }

    // ── one instruction ─────────────────────────────────────────────────
    void step() {
        int size = 4;
        bool repeat = false, repeatWhileNotEqual = false;
        uint8_t op = fetch8();
        for (;; op = fetch8()) {
            if (op == 0x66) size = 2;
            else if (op == 0xF3) repeat = true;
            else if (op == 0xF2) repeat = repeatWhileNotEqual = true;
            else break;
        }
        int field = 0;
        if (op < 0x40 && (op & 7) < 6) {  // add/or/and/sub/xor/cmp in their six plain forms
            const int kind = op >> 3, form = op & 7;
            if (form == 4) {
                setReg(kEax, 1, alu(kind, getReg(kEax, 1), fetch8(), 1));
            } else if (form == 5) {
                setReg(kEax, size, alu(kind, getReg(kEax, size), fetch(size), size));
            } else {
                const int s = (form & 1) ? size : 1;
                const Operand rm = modrm(field);
                if (form < 2) {
                    const uint32_t r = alu(kind, get(rm, s), getReg(field, s), s);
                    if (kind != 7) set(rm, s, r);
                } else {
                    const uint32_t r = alu(kind, getReg(field, s), get(rm, s), s);
                    if (kind != 7) setReg(field, s, r);
                }
            }
            return;
        }
        if (op >= 0x40 && op <= 0x4F) {  // inc/dec register; the carry flag is kept
            const bool carry = cf_;
            const int r = op & 7;
            setReg(r, size, alu(op < 0x48 ? 0 : 5, getReg(r, size), 1, size));
            cf_ = carry;
            return;
        }
        if (op >= 0x50 && op <= 0x57) { push(reg_[op & 7]); return; }
        if (op >= 0x58 && op <= 0x5F) { reg_[op & 7] = pop(); return; }
        if (op >= 0x70 && op <= 0x7F) {
            const int32_t rel = fetchSigned8();
            if (condition(op & 15)) eip_ += uint32_t(rel);
            return;
        }
        if (op >= 0xB0 && op <= 0xB7) { setReg(op & 7, 1, fetch8()); return; }
        if (op >= 0xB8 && op <= 0xBF) { setReg(op & 7, size, fetch(size)); return; }
        switch (op) {
            case 0x68: push(fetch(4)); return;
            case 0x6A: push(uint32_t(fetchSigned8())); return;
            case 0x69:
            case 0x6B: {
                const Operand rm = modrm(field);
                const int32_t a = int32_t(get(rm, size));
                const int32_t b = op == 0x6B ? fetchSigned8() : int32_t(fetch(size));
                setReg(field, size, uint32_t(int64_t(a) * b));
                return;
            }
            case 0x80:
            case 0x81:
            case 0x83: {
                const int s = op == 0x80 ? 1 : size;
                const Operand rm = modrm(field);
                const uint32_t imm = op == 0x81 ? fetch(s) : uint32_t(fetchSigned8());
                const uint32_t r = alu(field, get(rm, s), imm, s);
                if (field != 7) set(rm, s, r);
                return;
            }
            case 0x84:
            case 0x85: {
                const int s = op == 0x84 ? 1 : size;
                const Operand rm = modrm(field);
                setLogicFlags(get(rm, s) & getReg(field, s), s);
                return;
            }
            case 0x88:
            case 0x89: {
                const int s = op == 0x88 ? 1 : size;
                const Operand rm = modrm(field);
                set(rm, s, getReg(field, s));
                return;
            }
            case 0x8A:
            case 0x8B: {
                const int s = op == 0x8A ? 1 : size;
                const Operand rm = modrm(field);
                setReg(field, s, get(rm, s));
                return;
            }
            case 0x8D: {
                const Operand rm = modrm(field);
                if (rm.isRegister) break;
                reg_[field] = rm.address;
                return;
            }
            case 0x99: reg_[kEdx] = (reg_[kEax] & 0x80000000u) ? 0xFFFFFFFFu : 0; return;
            case 0xA0: setReg(kEax, 1, read8(fetch(4))); return;        // mov al, [address]
            case 0xA1: {                                                // mov eax, [address]
                const uint32_t a = fetch(4);
                setReg(kEax, size, read(a, size));
                return;
            }
            case 0xA2:                                                  // mov [address], al
            case 0xA3: {                                                // mov [address], eax
                const uint32_t a = fetch(4);
                const int s = op == 0xA2 ? 1 : size;
                write(a, s, getReg(kEax, s));
                return;
            }
            case 0xA4:
            case 0xA5: {  // movs
                const int s = op == 0xA4 ? 1 : size;
                for (uint32_t n = repeat ? reg_[kEcx] : 1; n > 0; --n) {
                    write(reg_[kEdi], s, read(reg_[kEsi], s));
                    reg_[kEsi] += uint32_t(s);
                    reg_[kEdi] += uint32_t(s);
                }
                if (repeat) reg_[kEcx] = 0;
                return;
            }
            case 0xAA:
            case 0xAB: {  // stos
                const int s = op == 0xAA ? 1 : size;
                for (uint32_t n = repeat ? reg_[kEcx] : 1; n > 0; --n) {
                    write(reg_[kEdi], s, getReg(kEax, s));
                    reg_[kEdi] += uint32_t(s);
                }
                if (repeat) reg_[kEcx] = 0;
                return;
            }
            case 0xAE: {  // scasb
                if (!repeat) {
                    alu(7, getReg(kEax, 1), read8(reg_[kEdi]++), 1);
                    return;
                }
                while (reg_[kEcx] != 0) {
                    --reg_[kEcx];
                    alu(7, getReg(kEax, 1), read8(reg_[kEdi]++), 1);
                    if (zf_ == repeatWhileNotEqual) break;
                }
                return;
            }
            case 0xC1:
            case 0xD1: {
                const Operand rm = modrm(field);
                const uint32_t count = (op == 0xC1 ? fetch8() : 1) & 31;
                uint32_t v = get(rm, size);
                if (count == 0) return;
                if (field == 4) v <<= count;
                else if (field == 5) v >>= count;
                else if (field == 7) v = uint32_t(int32_t(v << (32 - size * 8)) >> (32 - size * 8) >> count);
                else break;
                set(rm, size, v);
                setLogicFlags(v, size);
                return;
            }
            case 0xC2: {
                const uint32_t extra = fetch(2);
                eip_ = pop();
                reg_[kEsp] += extra;
                return;
            }
            case 0xC3: eip_ = pop(); return;
            case 0xC9:  // leave: the frame given up
                reg_[kEsp] = reg_[kEbp];
                reg_[kEbp] = pop();
                return;
            case 0xC6:
            case 0xC7: {
                const int s = op == 0xC6 ? 1 : size;
                const Operand rm = modrm(field);
                if (field != 0) break;
                set(rm, s, fetch(s));
                return;
            }
            case 0xE8: {
                const uint32_t rel = fetch(4);
                call(eip_ + rel);
                return;
            }
            case 0xE9: {
                const uint32_t rel = fetch(4);
                eip_ += rel;
                return;
            }
            case 0xEB: {
                const int32_t rel = fetchSigned8();
                eip_ += uint32_t(rel);
                return;
            }
            case 0xF7: {
                const Operand rm = modrm(field);
                if (field == 0) {
                    setLogicFlags(get(rm, size) & fetch(size), size);
                } else if (field == 2) {
                    set(rm, size, ~get(rm, size));
                } else if (field == 3) {
                    set(rm, size, alu(5, 0, get(rm, size), size));
                } else if (field == 7 && size == 4) {
                    const int64_t dividend = int64_t((uint64_t(reg_[kEdx]) << 32) | reg_[kEax]);
                    const int32_t divisor = int32_t(get(rm, 4));
                    if (divisor == 0) throw Error("the reply routine divides by zero");
                    reg_[kEax] = uint32_t(dividend / divisor);
                    reg_[kEdx] = uint32_t(dividend % divisor);
                } else {
                    break;
                }
                return;
            }
            case 0xFF: {
                const Operand rm = modrm(field);
                if (field == 0 || field == 1) {
                    const bool carry = cf_;
                    set(rm, size, alu(field == 0 ? 0 : 5, get(rm, size), 1, size));
                    cf_ = carry;
                } else if (field == 2) {
                    call(get(rm, 4));
                } else if (field == 4) {
                    eip_ = get(rm, 4);
                } else if (field == 6) {
                    push(get(rm, 4));
                } else {
                    break;
                }
                return;
            }
            case 0x0F: {
                const uint8_t second = fetch8();
                if (second >= 0x80 && second <= 0x8F) {
                    const uint32_t rel = fetch(4);
                    if (condition(second & 15)) eip_ += rel;
                    return;
                }
                if (second == 0xB6 || second == 0xB7 || second == 0xBE || second == 0xBF) {
                    const int from = (second & 1) ? 2 : 1;
                    const Operand rm = modrm(field);
                    uint32_t v = get(rm, from);
                    if (second >= 0xBE) v = from == 1 ? uint32_t(int32_t(int8_t(v))) : uint32_t(int32_t(int16_t(v)));
                    setReg(field, size, v);
                    return;
                }
                if (second == 0xAF) {
                    const Operand rm = modrm(field);
                    setReg(field, size, uint32_t(int64_t(int32_t(getReg(field, size))) * int32_t(get(rm, size))));
                    return;
                }
                throw Error("the reply routine uses an instruction this engine does not interpret (0f " + hex(second).substr(6) +
                            " at " + hex(eip_) + ")");
            }
            default:
                break;
        }
        throw Error("the reply routine uses an instruction this engine does not interpret (" + hex(op).substr(6) + " at " +
                    hex(eip_) + ")");
    }

    const ExeLogic& logic_;
    ProgramState& engine_;
    std::vector<uint8_t> stack_;
    uint32_t reg_[8] = {};
    uint32_t eip_ = 0;
    bool zf_ = false, sf_ = false, cf_ = false, of_ = false;
    std::vector<ProgramReply> out_;
    std::vector<uint32_t> wordStores_;  // where 16-bit values were stored since the last reply
    bool noteWordStores_ = true;

public:
    std::string problem_;
};

std::unique_ptr<ExeLogic> ExeLogic::load(GamePackage& package, std::string& note) {
    const Json& manifest = package.manifest();
    const Json& exe = manifest["exe"];
    note = manifest["exe_note"].str();
    if (exe.isNull()) {
        // A package whose program yields none may carry the same decisions as a table, from a supplement.
        const Json& table = manifest["reply_table"];
        return table.isNull() ? nullptr : fromTable(table);
    }
    return fromProgram(exe, package.open(exe["file"].str())->readAll());
}

std::unique_ptr<ExeLogic> ExeLogic::fromProgram(const Json& exe, Bytes program) {
    auto logic = std::unique_ptr<ExeLogic>(new ExeLogic());
    if (int64_t(program.size()) != exe["source"]["size"].integer()) {
        throw Error("The game program in the package is not the size its manifest says.");
    }
    for (const Json& row : exe["sections"].array) {
        const uint64_t offset = uint64_t(row["file_offset"].integer());
        const uint64_t size = uint64_t(row["size"].integer());
        if (offset + size > program.size()) throw Error("The game program in the package is cut short.");
        Range r;
        r.address = uint32_t(row["address"].integer());
        r.bytes.assign(program.begin() + ptrdiff_t(offset), program.begin() + ptrdiff_t(offset + size));
        logic->ranges_.push_back(std::move(r));
    }
    for (const Json& row : exe["storage"].array) {
        Storage s;
        const std::string kind = row["kind"].str();
        s.kind = kind == "flags" ? Storage::Kind::Flags : kind == "items" ? Storage::Kind::Items
               : kind == "difficulty" ? Storage::Kind::Difficulty : Storage::Kind::Unknown;
        if (s.kind == Storage::Kind::Unknown) continue;  // a kind this engine does not know is left undescribed
        s.address = uint32_t(row["address"].integer());
        s.stride = uint32_t(std::max<int64_t>(row["stride"].integer(4), 1));
        s.count = uint32_t(std::max<int64_t>(row["count"].integer(0), 0));
        logic->storage_.push_back(s);
    }
    const Json& texts = exe["texts"];
    if (!texts.isNull()) {
        for (const auto& [mechanic, pieces] : texts.object) {
            for (const auto& [name, address] : pieces.object) logic->texts_[mechanic + "/" + name] = uint32_t(address.integer());
        }
    }
    logic->lookup_ = uint32_t(exe["lookup"].integer());
    logic->lookupPops_ = uint32_t(exe["lookup_pops"].integer());
    // A package that does not record the pops: the add routine removes its one argument.
    logic->addReplyPops_ = uint32_t(exe["replies"]["add_pops"].integer(4));
    for (const Json& a : exe["replies"]["routines"].array) logic->replyRoutines_.push_back(uint32_t(a.integer()));
    logic->addReply_ = uint32_t(exe["replies"]["add"].integer());
    const Json& goodbyes = exe["goodbyes"];
    if (!goodbyes.isNull()) {
        for (const Json& a : goodbyes["routines"].array) logic->goodbyeRoutines_.push_back(uint32_t(a.integer()));
        logic->addGoodbye_ = uint32_t(goodbyes["add"].integer());
        logic->addGoodbyePops_ = uint32_t(goodbyes["add_pops"].integer(4));
        logic->random_ = uint32_t(goodbyes["random"].integer());
    }
    return logic;
}

std::string ExeLogic::text(const std::string& mechanic, const std::string& name) const {
    auto it = texts_.find(mechanic + "/" + name);
    if (it == texts_.end()) return "";
    for (const Range& r : ranges_) {
        if (it->second < r.address || it->second >= r.address + r.bytes.size()) continue;
        std::string out;
        for (size_t i = it->second - r.address; i < r.bytes.size() && r.bytes[i] != 0 && out.size() < 96; ++i) out.push_back(char(r.bytes[i]));
        return out;
    }
    return "";
}

std::vector<ProgramReply> ExeLogic::run(ProgramState& engine, uint32_t routine) {
    Machine machine(*this, engine);
    std::vector<ProgramReply> out = machine.run(routine);
    if (!machine.problem_.empty()) {
        engine.log("reply logic stopped early, later replies are missing: " + machine.problem_);
    }
    return out;
}

void ExeLogic::applyGameRules(int replySceneAfterName, bool heldItemValues, bool lookupCopies) {
    // (V01 and games 1 to 11: the reply's scene, the first word of its scene change, follows the sound's name field: 11
    // bytes in V01 and games 1 and 2, 34 in games 3 to 11. Game 2's item slots: 2 for an item in hand, 1 for one not
    // (games 3 to 11: 1 and 0). Games 1 to 5: each reply's text is one the routine copies into the record through the
    // text helper (to, from, length); V01's routine copies it in itself; games 6 to 11's helper looks the text up by
    // the reply's sound name. A table
    // carries all of this already.)
    if (replySceneAfterName != 0) setReplySceneAt(0x196 + replySceneAfterName);
    if (heldItemValues) setItemValues(2, 1);
    if (lookupCopies) setLookupCopies(true);
}

// ── the table form ───────────────────────────────────────────────────────────────────────────────────────────────
//
// For each character, the routine's lines in its order; a line is added when one of its terms holds (a term: all
// its tests hold; no terms: always). A goodbye routine adds its last line that holds. A routine that draws a random
// number (0 to 32767, as the interpreter's draw) draws it once, before its tests.
struct ExeLogic::TableRoutine {
    struct Test {
        enum class Kind { Flag, Item, Difficulty, Random } kind = Kind::Flag;
        uint32_t index = 0;
        std::string op;  // == != < <= > >= (signed), <u <=u >u >=u (unsigned); ==0 !=0 with "and"
        int64_t value = 0;
        uint32_t andMask = 0;
        bool hasAnd = false;
        int bytes = 4, size = 4;
        bool signExtend = false;
        uint32_t mod = 1;
        std::vector<uint32_t> in;
    };
    struct Line {
        std::string sound, text;
        uint16_t scene = 0;
        std::vector<std::vector<Test>> terms;
    };
    bool present = false;  // false: a slot the program never fills
    bool random = false;
    std::vector<Line> lines;
};

struct ExeLogic::Table {
    std::vector<TableRoutine> replies, goodbyes;
    uint32_t itemHeld = 1, itemNotHeld = 0;
};

namespace {

// The table's texts are the program's single-byte texts, written in JSON as code points below 256.
std::string singleBytes(const std::string& utf8) {
    std::string out;
    for (size_t i = 0; i < utf8.size(); ++i) {
        const unsigned char c = uint8_t(utf8[i]);
        if (c >= 0xC0 && c < 0xC4 && i + 1 < utf8.size()) {
            out.push_back(char(((c & 0x1F) << 6) | (uint8_t(utf8[++i]) & 0x3F)));
        } else {
            out.push_back(char(c));
        }
    }
    return out;
}

uint32_t widthMask(int bytes) { return bytes >= 4 ? 0xFFFFFFFFu : (1u << (8 * bytes)) - 1; }

// Whether a table's test holds: the stored value's low bytes, extended, then its low bytes of the comparison's size,
// compared with the number as the routine's comparison and jump do.
bool testHolds(uint32_t element, const std::string& op, int64_t value, bool hasAnd, uint32_t andMask, int bytes,
               int size, bool signExtend) {
    uint32_t x = element & widthMask(bytes);
    if (signExtend && bytes < 4 && ((x >> (8 * bytes - 1)) & 1)) x |= ~widthMask(bytes);
    x &= widthMask(size);
    if (hasAnd) {
        const bool zero = (x & andMask & widthMask(size)) == 0;
        return op == "==0" ? zero : !zero;
    }
    const uint32_t v = uint32_t(value) & widthMask(size);
    if (op == "==") return x == v;
    if (op == "!=") return x != v;
    if (op == "<u") return x < v;
    if (op == "<=u") return x <= v;
    if (op == ">u") return x > v;
    if (op == ">=u") return x >= v;
    const auto asSigned = [size](uint32_t u) {
        const int64_t top = int64_t(1) << (8 * size - 1);
        return int64_t(u) >= top ? int64_t(u) - 2 * top : int64_t(u);
    };
    const int64_t a = asSigned(x), b = asSigned(v);
    if (op == "<") return a < b;
    if (op == "<=") return a <= b;
    if (op == ">") return a > b;
    if (op == ">=") return a >= b;
    throw Error("A reply table's test compares in a way this engine does not know (" + op + ").");
}

}  // namespace

std::unique_ptr<ExeLogic> ExeLogic::fromTable(const Json& json) {
    auto table = std::make_shared<Table>();
    const Json& items = json["storage"]["items"];
    table->itemHeld = uint32_t(items["held"].integer(1));
    table->itemNotHeld = uint32_t(items["not_held"].integer(0));
    using Test = TableRoutine::Test;
    const auto readTest = [](const Json& t) {
        Test test;
        if (!t["random_mod"].isNull()) {
            test.kind = Test::Kind::Random;
            test.mod = uint32_t(std::max<int64_t>(t["random_mod"].integer(1), 1));
            for (const Json& v : t["in"].array) test.in.push_back(uint32_t(v.integer()));
            return test;
        }
        if (!t["flag"].isNull()) {
            test.kind = Test::Kind::Flag;
            test.index = uint32_t(t["flag"].integer());
        } else if (!t["item"].isNull()) {
            test.kind = Test::Kind::Item;
            test.index = uint32_t(t["item"].integer());
        } else if (!t["difficulty"].isNull()) {
            test.kind = Test::Kind::Difficulty;
        } else {
            throw Error("A reply table's test names nothing it tests.");
        }
        test.op = t["op"].str();
        test.value = t["value"].integer();
        test.hasAnd = !t["and"].isNull();
        test.andMask = uint32_t(t["and"].integer());
        test.bytes = int(t["bytes"].integer(4));
        test.size = int(t["size"].integer(4));
        test.signExtend = t["extend"].str() == "sign";
        return test;
    };
    const auto readRoutines = [&](const Json& list, std::vector<TableRoutine>& out) {
        for (const Json& r : list.array) {
            TableRoutine routine;
            routine.present = !r.isNull();
            routine.random = r["random"].boolean;
            for (const Json& l : r["lines"].array) {
                TableRoutine::Line line;
                line.sound = l["sound"].str();
                line.text = singleBytes(l["text"].str());
                line.scene = uint16_t(l["scene"].integer());
                if (!l["tests"].isNull()) {
                    line.terms.emplace_back();
                    for (const Json& t : l["tests"].array) line.terms.back().push_back(readTest(t));
                } else {
                    for (const Json& term : l["any"].array) {
                        line.terms.emplace_back();
                        for (const Json& t : term.array) line.terms.back().push_back(readTest(t));
                    }
                }
                routine.lines.push_back(std::move(line));
            }
            out.push_back(std::move(routine));
        }
    };
    readRoutines(json["replies"], table->replies);
    readRoutines(json["goodbyes"], table->goodbyes);
    auto logic = std::unique_ptr<ExeLogic>(new ExeLogic());
    logic->table_ = std::move(table);
    return logic;
}

size_t ExeLogic::replyCharacters() const { return table_ ? table_->replies.size() : replyRoutines_.size(); }
size_t ExeLogic::goodbyeCharacters() const { return table_ ? table_->goodbyes.size() : goodbyeRoutines_.size(); }

std::vector<ProgramReply> ExeLogic::replies(ProgramState& engine, size_t character) {
    if (table_) {
        if (character >= table_->replies.size()) {
            if (character < 10) KROL_FALLBACK("chunk.exelogic.reply_character", std::to_string(character));  // (10 and up: no character)
            return {};
        }
        return runTable(engine, table_->replies[character]);
    }
    if (character >= replyRoutines_.size()) {
        if (character < 10) KROL_FALLBACK("chunk.exelogic.reply_character", std::to_string(character));  // (10 and up: no character)
        return {};
    }
    return run(engine, replyRoutines_[character]);
}

std::optional<ProgramReply> ExeLogic::goodbye(ProgramState& engine, size_t character) {
    std::vector<ProgramReply> out;
    if (table_) {
        if (character >= table_->goodbyes.size()) return std::nullopt;
        out = runTable(engine, table_->goodbyes[character]);
    } else {
        if (character >= goodbyeRoutines_.size()) return std::nullopt;
        out = run(engine, goodbyeRoutines_[character]);
    }
    if (out.empty()) return std::nullopt;
    return out.back();
}

std::vector<ProgramReply> ExeLogic::runTable(ProgramState& engine, const TableRoutine& routine) {
    using Test = TableRoutine::Test;
    if (!routine.present) {
        // (As the interpreter does with a slot the program never fills: it stops at once.)
        engine.log("reply logic stopped early, later replies are missing: the table has no routine for this character");
        return {};
    }
    const uint32_t drawn = routine.random ? krol::UniformInt<uint32_t>(0, 0x7FFF)(engine.random()) : 0;
    const auto element = [&](const Test& t) -> uint32_t {
        switch (t.kind) {
            case Test::Kind::Flag: return engine.flagValue(t.index);
            case Test::Kind::Item: return engine.itemHeld(t.index) ? table_->itemHeld : table_->itemNotHeld;
            case Test::Kind::Difficulty: return engine.difficulty();
            default: return 0;
        }
    };
    std::vector<ProgramReply> out;
    for (const TableRoutine::Line& line : routine.lines) {
        bool added = line.terms.empty();
        for (const std::vector<Test>& term : line.terms) {
            bool all = true;
            for (const Test& t : term) {
                const bool holds = t.kind == Test::Kind::Random
                    ? std::find(t.in.begin(), t.in.end(), drawn % t.mod) != t.in.end()
                    : testHolds(element(t), t.op, t.value, t.hasAnd, t.andMask, t.bytes, t.size, t.signExtend);
                if (!holds) {
                    all = false;
                    break;
                }
            }
            if (all) {
                added = true;
                break;
            }
        }
        if (!added) continue;
        ProgramReply reply;
        reply.sound = line.sound;
        reply.scene = line.scene;
        reply.text = line.text;
        out.push_back(std::move(reply));
    }
    return out;
}

}  // namespace krol::game
