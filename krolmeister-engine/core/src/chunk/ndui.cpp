// Part of the Krolmeister Project (2019-2026).

#include "ndui.h"
#include "../game/leftover.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <set>

namespace krol::game::ndui {

namespace {

// (Game 17's layout, while one of its objects is read: see Library::byteAfterFlag and Control::tipText.)
bool withByteAfterFlag = false;
// (The last control whose header was read, and its kind: named when an object cannot be read.)
std::string lastControl;
// (Game 18: where a text added to a control's text begins. That library's AddText keeps the runs it has but the last,
// and reads again from that run's start through the new part (see layOut), so the part is marked off in the text kept
// as the control's source.)
constexpr char kAddedPart = '\x1e';

// (The panels' areas are written with the right and bottom edges outside, unlike the records'.)
Rect area(In& in) {
    Rect r;
    r.left = in.s32();
    r.top = in.s32();
    r.right = in.s32();
    r.bottom = in.s32();
    return r;
}

// A color as written: alpha, red, green, blue, one byte each; kept as 0xAARRGGBB.
uint32_t color(In& in) {
    uint32_t c = 0;
    for (int i = 0; i < 4; ++i) c = (c << 8) | in.u8();
    return c;
}

double number(In& in) {
    const uint32_t lo = in.u32(), hi = in.u32();
    const uint64_t bits = (uint64_t(hi) << 32) | lo;
    double d = 0;
    std::memcpy(&d, &bits, sizeof d);
    return d;
}

Font readFont(In& in) {
    Font f;
    f.name = in.name();
    f.upper = in.u8() != 0;
    f.alignX = in.u32();
    f.alignY = in.u32();
    f.wrap = in.u8() != 0;
    for (uint32_t& c : f.colors) c = color(in);
    return f;
}

Element readElement(In& in) {
    Element e;
    e.texture = in.name();
    e.source = area(in);
    for (uint32_t& c : e.colors) c = color(in);
    e.font = readFont(in);
    if (withByteAfterFlag) e.tail = in.u8();  // (game 17: see Element::tail)
    return e;
}

Action readAction(In& in) {
    Action a;
    a.cause = in.s32();
    a.type = in.u32();
    a.victim = in.name();
    a.context = in.u8() != 0;
    a.value = number(in);
    // (A whole number written after it takes its place, unless it is -4.)
    const int16_t whole = in.s16();
    if (whole != -4) a.value = whole;
    a.text = in.name();
    return a;
}

// What every control begins with: its version, its state, its name, its area, its text, its actions and its look.
Control readControl(In& in, uint32_t kind);

void readHeader(In& in, Control& c) {
    in.name();  // the version of the description ("1.0.0.0")
    c.state = in.u32();
    c.name = in.name();
    lastControl = c.name + " (kind " + std::to_string(uint32_t(c.kind)) + ")";
    c.rect = area(in);
    c.text = in.name();
    // (Games 17 and 18: the text written is never given to the
    // control; a text not empty becomes a stored action put first among the control's own, its load event (18) asking
    // Engine_Autotext the text of that name (31), which the engine's handler sets on the control when its text tables
    // hold it. See Panels::askLoadTexts.)
    if (withByteAfterFlag && !c.text.empty()) {
        c.actions.push_back({kOnDraw, kAskString, "Engine_Autotext", true, 0, c.text});
        c.text.clear();
    }
    if (withByteAfterFlag) c.tipText = in.name();  // (game 17)
    const int16_t actions = in.s16();
    for (int16_t i = 0; i < actions; ++i) c.actions.push_back(readAction(in));
    c.element = readElement(in);

    c.visible = c.state != 2;
    c.enabled = c.state != 1;
}

Control readControl(In& in, uint32_t kind) {
    Control c;
    if (kind == uint32_t(Kind::InvButton)) {
        c = readControl(in, uint32_t(Kind::Button));
        c.kind = Kind::InvButton;
        // (From game 17 the kind ends with the button: no item fields. Game 17's one, the inventory's template, and
        // game 18's paper doll and PDA buttons, which other controls follow, are so written.)
        if (withByteAfterFlag) return c;
        c.invItem = in.s16();
        c.invKind = in.u32();
        c.invScene = in.u32();
        c.invCount = in.s16();
        return c;
    }
    if (kind == uint32_t(Kind::VarStatic)) {
        c = readControl(in, uint32_t(Kind::Static));
        c.kind = Kind::VarStatic;
        c.var[0] = in.u32();
        c.var[1] = in.u32();
        return c;
    }
    c.kind = Kind(kind);
    readHeader(in, c);
    switch (c.kind) {
        case Kind::Static:
            break;
        case Kind::Button:
            c.texture2 = in.name();
            c.source2 = area(in);
            c.pressedX = in.s32();
            c.pressedY = in.s32();
            break;
        case Kind::CheckBox:
            c.texture2 = in.name();
            c.source2 = area(in);
            c.checked = in.u8() == 1;
            break;
        case Kind::Slider:
            c.texture2 = in.name();
            c.source2 = area(in);
            c.texture3 = in.name();
            c.source3 = area(in);
            c.low = in.s32();
            c.high = in.s32();
            c.value = in.s32();
            break;
        case Kind::ScrollBar:
            for (int i = 0; i < 3; ++i) c.more.push_back(readElement(in));
            c.number = in.u32();  // (its page, as games 16's to 18's libraries read it)
            c.high = 1;           // (made with its range 0 to 1 and its place 0)
            break;
        case Kind::RadioButton:
            c.texture2 = in.name();
            c.source2 = area(in);
            c.group = in.name();
            break;
        case Kind::RadioGroup: {
            c.selected = in.name();
            const int16_t buttons = in.s16();
            for (int16_t i = 0; i < buttons; ++i) {
                in.u32();  // (the kind, a radio button)
                c.parts.push_back(readControl(in, uint32_t(Kind::RadioButton)));
            }
            break;
        }
        case Kind::EditBox:
            for (uint32_t& col : c.editColors) col = color(in);
            c.number = in.u32();
            break;
        case Kind::ListBox: {
            c.more.push_back(readElement(in));  // the chosen line's look
            if (in.u32() != uint32_t(Kind::ScrollBar)) throw Error("a list whose scroll bar is not one");
            c.parts.push_back(readControl(in, uint32_t(Kind::ScrollBar)));
            c.number = in.u32();
            c.number2 = in.u32();
            const int16_t items = in.s16();
            for (int16_t i = 0; i < items; ++i) c.items.push_back(in.name());
            c.selected = in.name();
            break;
        }
        case Kind::Tooltip:
            c.tipNumbers[0] = number(in);
            c.tipNumbers[1] = number(in);
            c.tipWhole = in.s16();
            break;
        default:
            throw Error("a control of kind " + std::to_string(kind) + ", which the library does not make");
    }
    return c;
}

Panel readPanel(In& in, uint32_t objectKind, bool byteAfterFlag) {
    Panel p;
    p.objectKind = objectKind;
    in.name();  // the version of the description ("7.2.5.0")
    p.mode = in.u32();
    p.flow = in.u32();
    p.layoutKind = in.u32();
    p.spacing = in.s32();
    p.rowGap = in.s32();
    p.margins = area(in);
    p.color = color(in);
    p.flag = in.u8() != 0;
    if (byteAfterFlag) p.keepsClick = in.u8() != 0;  // (games 17 and 18: see Panel::keepsClick)
    if (in.u32() != 2) throw Error("a panel whose own picture is not a static");
    p.back = readControl(in, uint32_t(Kind::Static));
    // (Game 17: the panel's tooltip, a control of its own, after its picture.)
    if (byteAfterFlag) {
        const uint32_t tipKind = in.u32();
        if (tipKind != uint32_t(Kind::Tooltip)) throw Error("a panel tooltip of kind " + std::to_string(tipKind));
        p.back.tooltip.push_back(readControl(in, tipKind));
    }
    const int16_t children = in.s16();
    for (int16_t i = 0; i < children; ++i) p.children.push_back(readControl(in, in.u32()));
    if (objectKind == 11 || objectKind == 13) {
        p.scrollBar = in.name();
        p.scrollStep = in.u32();
    }
    p.shown = p.mode == 2 ? 0 : 1;
    p.input = p.mode != 1;
    return p;
}

bool startsWith(const std::string& s, const char* prefix) { return s.compare(0, std::strlen(prefix), prefix) == 0; }

// The alignment as Typefaces takes it.
int across(uint32_t a) { return a == 1 ? 1 : a == 2 ? 0 : -1; }
int down(uint32_t a) { return a == 2 ? 0 : a == 4 ? 1 : -1; }

}  // namespace

void readObject(const Bytes& chunk, Library& into) {
    In in(chunk);
    withByteAfterFlag = into.byteAfterFlag;
    const uint32_t kind = in.u8();
    if (kind == 0 || kind == 11 || kind == 13) {
        into.panels.push_back(readPanel(in, kind, into.byteAfterFlag));
    } else if (kind == 40) {
        in.name();  // the version
        Control c = readControl(in, in.u32());
        into.templates[c.name] = std::move(c);
    } else {
        throw Error("an interface object of kind " + std::to_string(kind));
    }
    if (in.remaining() != 0) throw Error(std::to_string(in.remaining()) + " bytes left after an interface object");
}

void Panels::load(const std::function<Bytes(const std::string&)>& file, const std::string& main, Host& host) {
    host_ = &host;
    panels_.clear();
    templates_.clear();
    std::set<std::string> read;
    std::function<void(const std::string&)> one = [&](const std::string& name) {
        std::string key = name;
        std::transform(key.begin(), key.end(), key.begin(), [](unsigned char ch) { return char(std::toupper(ch)); });
        if (!read.insert(key).second) return;
        const Bytes data = file(name);
        if (data.empty()) {
            host.log("interface file " + name + " is not in the package");
            return;
        }
        Library lib;
        lib.byteAfterFlag = byteAfterFlag_;
        for (const Chunk& chunk : parseChunks(data)) {
            if (chunk.tag == "USE") {
                In in(chunk.data);
                const uint16_t count = in.u16();
                for (uint16_t i = 0; i < count; ++i) one(in.name());
            } else if (chunk.tag == "NDUI") {
                try {
                    readObject(chunk.data, lib);
                } catch (const Error& ex) {
                    host.log("interface object in " + name + " could not be read: " + ex.what() + "; the last control read: " + lastControl);
                }
            }
        }
        for (Panel& p : lib.panels) panels_.push_back(std::move(p));
        for (auto& [n, c] : lib.templates) templates_[n] = std::move(c);
    };
    one(main);
    for (Panel& p : panels_) layout(p);
    askLoadTexts();  // (games 17 and 18: each control's text asked by its name, see askLoadText)
    // (Game 16's library: after a panel's layout it sends the panel's own event 0, so the panel runs its
    // actions of cause 0; its actions of cause 1 run only on its own click (a release no control takes), never at load
    // (the inventory panel's cause-1 action included). Games 17's and 18's libraries, the same.)
    for (Panel& p : panels_) fire(p.back, kAfterLayout, p.name());
}

// ── finding panels and controls, and acting on them ──────────────────────

Panel* Panels::panel(const std::string& name) {
    for (Panel& p : panels_) {
        if (p.name() == name) return &p;
    }
    return nullptr;
}

Control* Panels::control(const std::string& name, Panel** in) {
    for (Panel& p : panels_) {
        for (Control& c : p.children) {
            if (c.name == name) {
                if (in) *in = &p;
                return &c;
            }
        }
    }
    return nullptr;
}

void Panels::act(const Action& action, const std::string& sender) {
    if (startsWith(action.victim, "Engine_")) {
        if (host_) host_->panelAction(action, sender);
        return;
    }
    if (Panel* p = panel(action.victim)) {
        switch (action.type) {
            case kShow: show(*p, true); break;
            case kHide: show(*p, false); break;
            case kToggle: show(*p, !p->visible()); break;
            case kEnable:
                p->input = true;
                if (byteAfterFlag_) fire(*p, kOnEnable);  // (game 17's panels: see kOnEnable)
                retestPointerMove(*p);  // (game 16's library: the dialog's Refresh)
                break;
            case kDisable:
                p->input = false;
                if (byteAfterFlag_) fire(*p, kOnDisable);
                retestPointerMove(*p);
                break;
            case kScroll: p->scrolled = int32_t(action.value); layout(*p); break;
            case kCommit:
                // (Games 16's to 18's scrolling panels and inventory panels: see scrollTo.)
                if (scrollBars_ != PanelLibrary::none && (p->objectKind == 11 || p->objectKind == 13)) {
                    scrollTo(*p, action.value, sender);
                    break;
                }
                if (host_) host_->log("interface action 13 on panel " + p->name() + " is not done");
                break;
            default:
                if (host_) host_->log("interface action " + std::to_string(action.type) + " on panel " + p->name() + " is not done");
        }
        return;
    }
    Panel* in = nullptr;
    if (Control* c = control(action.victim, &in)) {
        switch (action.type) {
            case kShow: c->visible = true; break;
            case kHide: c->visible = false; break;
            case kToggle: c->visible = !c->visible; break;
            case kEnable: c->enabled = true; break;
            case kDisable: c->enabled = false; break;
            case kToggleEnabled:
                // (Games 16's to 18's controls: every kind of control takes it so.)
                if (controlActions_ != PanelLibrary::none) {
                    c->enabled = !c->enabled;
                    break;
                }
                if (host_) host_->log("interface action 10 on " + c->name + " is not done");
                break;
            case kBeginFlash:
            case kEndFlash:
                // (Game 18's controls, every kind taking it so: 50 sets the
                // turns to the number given, cut toward 0, or endless when it is 0 or less; 51 sets them to 0. A flash
                // begun while none runs starts on its way to the pointed-at look.)
                if (controlActions_ == PanelLibrary::passesClicksScaledFonts) {
                    if (c->flashTurns <= 0) c->flashToOver = true;
                    const double turns = action.type == kBeginFlash ? action.value : 0.0;
                    c->flashTurns = action.type == kBeginFlash && turns <= 0 ? INT32_MAX : int32_t(turns);
                    break;
                }
                if (host_) host_->log("interface action " + std::to_string(action.type) + " on " + c->name + " is not done");
                break;
            case kSet: {
                // (Game 16's list: setting its text removes every line, whatever the text.)
                if (listActions_ == PanelLibrary::stopsClicks && c->kind == Kind::ListBox) {
                    clearList(*c);
                    break;
                }
                // (A value given to a control: the text given, or what the sender has chosen.)
                std::string text = action.text;
                if (text.empty()) {
                    if (const Control* from = control(sender)) text = from->selected;
                }
                // (As the library's SetText: the text given is kept as the source even when refused; what shows is
                // the runs laid out before the mark it refuses, see layOut.)
                c->text = text;
                break;
            }
            case kScroll:
                // (On a text, the text given is added at its end, as the library's AddText: in games 16 and 17 the
                // source and the new text laid out anew (so refused again while the source holds a mark refused), in
                // game 18 the last run laid out again from its start through the new part, after the runs before it.)
                if (c->kind == Kind::Static || c->kind == Kind::VarStatic) {
                    if (markup_ == PanelLibrary::passesClicksScaledFonts && !c->text.empty()) c->text += kAddedPart;
                    c->text += action.text;
                    break;
                }
                if (host_) host_->log("interface action 11 on " + c->name + " is not done");
                break;
            case kClearList:
                // (Games 17's and 18's lists: 6 removes every line.)
                if (listActions_ == PanelLibrary::passesClicks && c->kind == Kind::ListBox) {
                    clearList(*c);
                    break;
                }
                if (host_) host_->log("interface action 6 on " + c->name + " is not done");
                break;
            case kCommit:
                // (Games 16's to 18's lists: 13 chooses the line of the number given.)
                if (listActions_ != PanelLibrary::none && c->kind == Kind::ListBox) {
                    const int32_t line = int32_t(action.value);
                    if (line >= 0 && size_t(line) < c->items.size()) c->selected = c->items[size_t(line)];
                    break;
                }
                // (Games 16's to 18's scroll bars: in 16 and 17, 13 moves the place back by
                // the number given, cut toward 0; in 18 it sets the place to it; either way held within the range and
                // the thumb set from it.)
                if (scrollBars_ != PanelLibrary::none && c->kind == Kind::ScrollBar) {
                    if (scrollBars_ == PanelLibrary::passesClicksScaledFonts) {
                        c->value = int32_t(action.value);
                        barCap(*c);
                        barUpdate(*c);
                    } else {
                        barScroll(*c, -int32_t(action.value));
                    }
                    break;
                }
                if (host_) host_->log("interface action 13 on " + c->name + " is not done");
                break;
            case kSetRange:
                // (Games 16's to 18's scroll bars: 5 sets the range from 0 to the number given, cut toward 0,
                // the place held within it and the thumb set from it.)
                if (scrollBars_ != PanelLibrary::none && c->kind == Kind::ScrollBar) {
                    c->low = 0;
                    c->high = int32_t(action.value);
                    barCap(*c);
                    barUpdate(*c);
                    break;
                }
                if (host_) host_->log("interface action 5 on " + c->name + " is not done");
                break;
            case kMoveBack:
                // (Game 18's scroll bar: 15 moves the place back by the number given, cut toward 0.)
                if (scrollBars_ == PanelLibrary::passesClicksScaledFonts && c->kind == Kind::ScrollBar) {
                    barScroll(*c, -int32_t(action.value));
                    break;
                }
                if (host_) host_->log("interface action 15 on " + c->name + " is not done");
                break;
            case kPicture:
                // (Games 16's to 18's texts: 14 names the text's first picture anew and
                // asks its maker for it again (a picture of the engine's own, as the save boxes' is). In game 16's
                // library only a name that is the picture's own, or none, is taken so. In 17's and 18's a value other
                // than 0 also gives the part of the picture shown: its four 16-bit words, left, top, right, bottom.)
                if (listActions_ != PanelLibrary::none && c->kind == Kind::Static) {
                    if (listActions_ == PanelLibrary::stopsClicks) {
                        if (!action.text.empty() && action.text != c->element.texture) {
                            if (host_) host_->log("interface action 14 on " + c->name + " naming another picture is not done");
                            break;
                        }
                    } else {
                        c->element.texture = action.text;
                        if (action.value != 0) {
                            uint64_t bits = 0;
                            std::memcpy(&bits, &action.value, sizeof bits);
                            c->element.source = Rect{int32_t(bits & 0xFFFF), int32_t((bits >> 16) & 0xFFFF), int32_t((bits >> 32) & 0xFFFF),
                                                     int32_t((bits >> 48) & 0xFFFF)};
                        }
                    }
                    if (host_) host_->panelPictureAsked(c->element.texture);
                    break;
                }
                if (host_) host_->log("interface action 14 on " + c->name + " is not done");
                break;
            default:
                if (host_) host_->log("interface action " + std::to_string(action.type) + " on " + c->name + " is not done");
        }
        layout(*in);
        return;
    }
    // (Games 16 and 17: the manager offers the action to each panel
    // and handler in turn, each comparing the victim's name with its own, and one that no one takes is answered false
    // and nothing more; the game's own handlers are asked first, and its record does nothing with the answer and goes
    // on. Only Krolmeister's log tells it.)
    if (host_) {
        host_->log("interface action " + std::to_string(action.type) + " on " + action.victim +
                   (controlActions_ == PanelLibrary::stopsClicks ? ", which no panel, control or handler takes (as the original, nothing is done)"
                                          : ", which is not a panel or a control"));
    }
}

// (Games 16's to 18's lists: every line let go, the count 0, the scroll back at the top, no
// line chosen.)
void Panels::clearList(Control& c) {
    c.items.clear();
    c.selected.clear();
    c.firstLine = 0;
}

void Panels::show(Panel& p, bool on) {
    // (Game 16's library: showing or hiding a panel runs the dialog's Refresh, its move test at the last point
    // it was given; see pointerMoveTest.)
    if (on) {
        // (Each showing is counted, or with the show not counted (setShowCounted) the panel is simply shown; either
        // way each is told to the panel and its controls.)
        p.shown = showCounted_ ? p.shown + 1 : 1;
        layout(p);
        fire(p, kOnShow);
        retestPointerMove(p);
        return;
    }
    if (!showCounted_) {
        // (Every hide hides the panel and is told to it and its controls, shown or not.)
        p.shown = 0;
        fire(p, kOnHide);
        retestPointerMove(p);
        return;
    }
    if (p.shown <= 0) {
        p.shown = 0;
        return;
    }
    if (--p.shown == 0) fire(p, kOnHide);
    retestPointerMove(p);
}

void Panels::fire(Panel& p, int32_t cause) {
    fire(p.back, cause, p.name(), true);
    for (Control& c : p.children) fire(c, cause, c.name);
}

// (Games 16's, 17's and 18's libraries: each class's handler gives a value and a text for the events it
// knows, starting from 0 and "" (the panel's handler too):
// - a button's event 1: its control number, counted from 1 among its panel's controls in the order they were read
//   (16's inventory panel numbers each control by its own word + 10), and its name; 16's inventory button's event 1:
//   its item word, and its name (17's and 18's inventory buttons answer as buttons);
// - a list's events 10 and 11: the chosen line's number (-1 none) and its text;
// - a check box's events 4 and 5: 1 checked, 0 not, and its name;
// - a slider's event 6 (17 and 18 also 7): its position, and its name;
// - a radio button's event 3: its place in its group, and its name;
// - an edit box's events 8 and 9: 0 and its text;
// - a scroll bar's event 15: its position, and "";
// - the panel's own event 1 (its click): -1 and the panel's name.
// Krolmeister's own "any" firing (kOnUse) stands for the control's own event.)
void Panels::senderValue(const Control& c, int32_t cause, bool panelOwn, const std::string& sender, double& value, std::string& text) const {
    value = 0;
    text.clear();
    if (panelOwn) {
        if (cause == kOnClick) {
            value = -1;
            text = sender;
        }
        return;
    }
    const auto is = [cause](std::initializer_list<int32_t> events) {
        return cause == kOnUse || std::find(events.begin(), events.end(), cause) != events.end();
    };
    switch (c.kind) {
        case Kind::Button:
        case Kind::InvButton: {
            if (!is({kOnClick})) return;
            text = c.name;
            if (senderValues_ == PanelLibrary::stopsClicks && c.kind == Kind::InvButton) {
                value = c.invItem;
                return;
            }
            for (const Panel& p : panels_) {
                for (size_t i = 0; i < p.children.size(); ++i) {
                    if (&p.children[i] != &c) continue;
                    value = senderValues_ == PanelLibrary::stopsClicks && p.objectKind == 13 ? double(c.invItem + 10) : double(i + 1);
                }
            }
            return;
        }
        case Kind::ListBox: {
            if (!is({kOnOpen, kOnSelect})) return;
            const auto line = std::find(c.items.begin(), c.items.end(), c.selected);
            value = c.selected.empty() || line == c.items.end() ? -1 : double(line - c.items.begin());
            text = c.selected;
            return;
        }
        case Kind::CheckBox:
            if (cause != kOnUse && cause != kOnCheck && cause != kOnUncheck) return;
            value = cause == kOnCheck ? 1 : cause == kOnUncheck ? 0 : c.checked ? 1 : 0;
            text = c.name;
            return;
        case Kind::Slider:
            if (cause != kOnUse && cause != 6 && !(senderValues_ == PanelLibrary::passesClicks && cause == kOnSlid)) return;
            value = c.value;
            text = c.name;
            return;
        case Kind::RadioButton:
            if (!is({kOnChecked})) return;
            for (const Panel& p : panels_) {
                for (const Control& g : p.children) {
                    if (g.kind != Kind::RadioGroup) continue;
                    for (size_t i = 0; i < g.parts.size(); ++i) {
                        if (&g.parts[i] == &c) value = double(i);
                    }
                }
            }
            text = c.name;
            return;
        case Kind::EditBox:
            if (!is({kOnEnter, 9})) return;
            text = c.text;
            return;
        case Kind::ScrollBar:
            if (!is({kOnScroll})) return;
            value = c.value;
            return;
        default:
            return;
    }
}

void Panels::fire(Control& c, int32_t cause, const std::string& sender, bool panelOwn) {
    // (Copied first: an action may change the panels the control is in.)
    const std::vector<Action> actions = c.actions;
    // (Games 16's, 17's and 18's libraries: an action whose flag byte is clear is not handed over as stored
    // but made afresh with the value and the text the sender's handler gives for the event; see senderValue. The
    // control's name still goes with it, for Krolmeister's own look-ups.)
    double value = 0;
    std::string text;
    if (senderValues_ != PanelLibrary::none) senderValue(c, cause, panelOwn, sender, value, text);
    for (const Action& a : actions) {
        if (a.cause != cause || a.cause == kOnDraw) continue;
        if (senderValues_ != PanelLibrary::none && !a.context) {
            Action made = a;
            made.value = value;
            made.text = text;
            act(made, sender);
            continue;
        }
        act(a, sender);
    }
}

void Panels::layout(Panel& p, bool tie) {
    const Rect& box = p.back.rect;
    p.back.at = box;
    // (Games 16's to 18's libraries: after its layout a panel sends its own event 0, which a scrolling panel
    // shown ties to its bar's action 5 (the range) with the furthest its rows reach from its top, the top margin at the
    // least, none (0) for a panel whose controls stand where they are written; the figure raised, when it less the
    // panel's height is not a whole number of steps, to the next whole step. A panel hidden sends nothing.)
    const auto giveRange = [&](int32_t furthest) {
        if (!tie || scrollBars_ == PanelLibrary::none || (p.objectKind != 11 && p.objectKind != 13) || !p.visible() || p.scrollBar.empty()) return;
        const int32_t step = std::max<int32_t>(1, int32_t(p.scrollStep));
        const int32_t left = (furthest + box.top - box.bottom) % step;
        if (left > 0) furthest += step - left;
        act({kAfterLayout, kSetRange, p.scrollBar, false, double(furthest), p.name()}, p.name());
    };
    if (p.flow != 1 && p.flow != 2) {
        for (Control& c : p.children) {
            c.at = c.rect.moved(box.left, box.top - p.scrolled);
            // (A list's scroll bar is a control of its own, placed by its own rectangle (game 18's interface
            // library), not at the list's edge.)
            if (c.kind == Kind::ListBox && !c.parts.empty()) c.parts[0].at = c.parts[0].rect.moved(box.left, box.top - p.scrolled);
            // (A radio group's buttons stand at their own rectangles, in games 16 to 18.)
            if (c.kind == Kind::RadioGroup) {
                for (Control& b : c.parts) b.at = b.rect.moved(box.left, box.top - p.scrolled);
            }
        }
        giveRange(0);
        return;
    }
    // In rows, as the library lays them out: from the left (or right) margin, each control after the last with the
    // spacing between, a control that would pass the far margin starting a new row below the lowest of the row
    // before and the row gap; controls not shown take no place.
    const int32_t width = box.width();
    const int32_t start = p.flow == 1 ? p.margins.left : width - p.margins.right;
    int32_t x = start, y = p.margins.top, lowest = y;
    for (Control& c : p.children) {
        if (!c.visible) continue;
        const int32_t w = c.rect.width(), h = heightOf(c);
        if (p.flow == 1) {
            if (x + w > width - p.margins.right) {
                x = p.margins.left;
                y = p.rowGap + lowest;
            }
            c.at = {box.left + x, box.top + y - p.scrolled, box.left + x + w, box.top + y + h - p.scrolled};
            x += p.spacing + w;
        } else {
            if (x - w < p.margins.left) {
                x = width - p.margins.right;
                y = p.rowGap + lowest;
            }
            c.at = {box.left + x - w, box.top + y - p.scrolled, box.left + x, box.top + y + h - p.scrolled};
            x -= p.spacing + w;
        }
        lowest = std::max(lowest, y + h);
        // A radio group's buttons, one under another within it, the row gap between, as games 16 to 18's
        // libraries place them.
        if (c.kind == Kind::ListBox) {
            if (!c.parts.empty()) c.parts[0].at = c.parts[0].rect.moved(box.left, box.top - p.scrolled);
            continue;
        }
        int32_t inside = c.at.top;
        for (Control& b : c.parts) {
            if (!b.visible) continue;
            const int32_t bh = heightOf(b);
            b.at = {c.at.left + b.rect.left, inside, c.at.left + b.rect.left + b.rect.width(), inside + bh};
            inside += bh + p.rowGap;
        }
    }
    giveRange(lowest);
}

// ── the scroll bars and scrolling panels (games 16 to 18) ────────────────

// (Games 16's, 17's and 18's libraries: the up arrow at the bar's top, as high as its picture (the bar's second
// look's), the down arrow at its bottom, as high as the third look's picture, the track between; the thumb across the
// track's width, kept from the place, see barUpdate.)
Panels::BarParts Panels::barParts(const Control& c) const {
    BarParts out;
    const Rect& bar = c.at;
    const int32_t upHigh = c.more.size() > 0 ? c.more[0].source.height() : 0;
    const int32_t downHigh = c.more.size() > 1 ? c.more[1].source.height() : 0;
    out.up = {bar.left, bar.top, bar.right, bar.top + upHigh};
    out.down = {bar.left, bar.bottom - downHigh, bar.right, bar.bottom};
    out.track = {out.up.left, out.up.bottom, out.down.right, out.down.top};
    out.thumb = {out.track.left, bar.top + c.thumbTop, out.up.right, bar.top + c.thumbBottom};
    return out;
}

// (A place below the range's start, or a range no more than the page, is the start; a place whose page passes
// the end is the end less the page.)
void Panels::barCap(Control& c) {
    const int32_t page = int32_t(c.number);
    if (c.value < c.low || c.high - c.low <= page) c.value = c.low;
    else if (c.value + page > c.high) c.value = c.high - page;
}

// (With more than a page in the range, the thumb is the track's height times the page over the range, cut,
// 8 at the least, and stands down the track by the room left times the place's share of the range less the page, cut;
// the bar then tells its event 15, its place. Otherwise the thumb has no height and does not show; in games 17 and 18
// the place goes back to 0, and the event is told once as the thumb goes.)
void Panels::barUpdate(Control& c) {
    const int32_t range = c.high - c.low, page = int32_t(c.number);
    const BarParts parts = barParts(c);
    const int32_t track = parts.track.height();
    if (range > page) {
        int32_t length = track * page / range;
        if (length <= 8) length = 8;
        const int32_t top = parts.track.top - c.at.top + (track - length) * (c.value - c.low) / (range - page);
        c.thumbTop = top;
        c.thumbBottom = top + length;
        c.barLive = true;
        const std::string name = c.name;
        fire(c, kOnScroll, name);
        return;
    }
    c.thumbBottom = c.thumbTop;
    const bool was = c.barLive;
    c.barLive = false;
    if (!isAnyOf(scrollBars_, {PanelLibrary::none, PanelLibrary::stopsClicks})) {
        c.value = 0;
        if (was) {
            const std::string name = c.name;
            fire(c, kOnScroll, name);
        }
    }
}

void Panels::barScroll(Control& c, int32_t by) {
    c.value += by;
    barCap(c);
    barUpdate(c);
}

// (A bar disabled or with nothing to scroll takes no press. On the up arrow the place goes one back while it is
// past the start, on the down arrow one on while its page ends before the range's, the arrow held from the clock's
// time; on the thumb its drag begins, where it was taken kept; elsewhere across the thumb's column, the track above
// the thumb moves the place back by the page less one, below it on by as much. Each takes the focus.)
bool Panels::barPress(Control& c, int32_t x, int32_t y) {
    if (!c.enabled || !c.barLive) return false;
    const BarParts parts = barParts(c);
    const int32_t page = int32_t(c.number);
    const double now = double(clockMs_) / 1000.0;
    if (parts.up.contains(x, y) || parts.down.contains(x, y)) {
        const bool up = parts.up.contains(x, y);
        if (up && c.value > c.low) --c.value;
        if (!up && c.value + page < c.high) ++c.value;
        barUpdate(c);
        c.barHeld = up ? 1 : 2;
        c.barHeldAt = now;
        takeFocus(c);
        return true;
    }
    if (parts.thumb.contains(x, y)) {
        barDragged_ = true;
        barGrip_ = y - parts.thumb.top;
        takeFocus(c);
        return true;
    }
    if (x < parts.thumb.left || x >= parts.thumb.right) return false;
    takeFocus(c);
    if (parts.thumb.top > y && parts.track.top <= y) barScroll(c, 1 - page);
    else if (parts.thumb.bottom <= y && parts.track.bottom > y) barScroll(c, page - 1);
    return true;
}

// (The thumb dragged stands where the pointer holds it, kept within the track; the place is the start plus
// the thumb's way down the track (with half a place's room added) times the range less the page, over the room, cut;
// the bar tells its event 15 at each move.)
void Panels::barDrag(Control& c, int32_t y) {
    const BarParts parts = barParts(c);
    const int32_t length = c.thumbBottom - c.thumbTop;
    int32_t top = y - barGrip_ - c.at.top;
    if (top + c.at.top < parts.track.top) top = parts.track.top - c.at.top;
    else if (top + length + c.at.top > parts.track.bottom) top = parts.track.bottom - c.at.top - length;
    c.thumbTop = top;
    c.thumbBottom = top + length;
    const int32_t room = parts.track.height() - length, span = c.high - int32_t(c.number) - c.low;
    if (room == 0 || span == 0) return;
    c.value = (room / (2 * span) + (c.at.top + top - parts.track.top)) * span / room + c.low;
    const std::string name = c.name;
    fire(c, kOnScroll, name);
}

// (Each time the bar is drawn: an arrow held with the pointer on it steps the place once more after 0.33 s,
// then again after each 0.05 s from the last step.)
void Panels::barStep(Control& c) {
    if (c.barHeld == 0) return;
    const BarParts parts = barParts(c);
    const double now = double(clockMs_) / 1000.0;
    const bool up = parts.up.contains(pointerX_, pointerY_);
    if (!up && !parts.down.contains(pointerX_, pointerY_)) return;
    const int first = up ? 1 : 2, again = up ? 3 : 4;
    if (c.barHeld != first && c.barHeld != again) return;
    if (now - c.barHeldAt <= (c.barHeld == first ? 0.33 : 0.05)) return;
    c.barHeld = again;
    c.barHeldAt = now;
    barScroll(c, up ? -1 : 1);
}

// (Games 16's, 17's and 18's scrolling panels: 13 makes the scroll the value cut toward 0, plus half the step,
// over the step, times the step (whole numbers); then, when its sender is not the panel's bar, the bar is told
// the value: in game 16 as its range (5), in 17 as a place moved back (13), in 18 as its place (13). The controls then
// move with the scroll as drawn and pointed at.)
void Panels::scrollTo(Panel& p, double value, const std::string& sender) {
    const int32_t step = std::max<int32_t>(1, int32_t(p.scrollStep));
    p.scrolled = (int32_t(value) + step / 2) / step * step;
    layout(p, false);
    if (sender == p.scrollBar || p.scrollBar.empty()) return;
    act({kOnUse, scrollBars_ == PanelLibrary::stopsClicks ? uint32_t(kSetRange) : uint32_t(kCommit), p.scrollBar, true, value, ""}, p.name());
}

bool Panels::wheelTurned(int32_t notches) {
    // (The wheel's message goes to each panel in turn; one that scrolls, shown and taking input, the pointer
    // in it, takes it, telling its own event 15 with the notches, which it ties to its bar: the notches times its step,
    // the bar's place moved back by that (16's and 17's bar action 13, 18's 15).)
    if (scrollBars_ == PanelLibrary::none || notches == 0) return false;
    for (size_t i = panels_.size(); i-- > 0;) {
        Panel& p = panels_[i];
        if ((p.objectKind != 11 && p.objectKind != 13) || !p.visible() || !p.input || leftOut_.count(p.name()) ||
            !p.back.rect.contains(pointerX_, pointerY_)) {
            continue;
        }
        if (p.scrollBar.empty()) return true;
        const double by = double(notches) * double(std::max<int32_t>(1, int32_t(p.scrollStep)));
        act({kOnScroll, scrollBars_ == PanelLibrary::passesClicksScaledFonts ? uint32_t(kMoveBack) : uint32_t(kCommit), p.scrollBar, true, by, p.name()}, p.name());
        return true;
    }
    return false;
}

Panels::ListParts Panels::listParts(const Control& c) const {
    // (Game 18's interface library: a line is as high as the chosen look's picture less one, or, with no
    // picture, its font's height; the chosen line's box is the list's within its border (the list's first number),
    // and the text's within that by its margin (the second) at the left and right; a page is as many lines as the
    // text's box holds. The scroll bar: an arrow at each end as high as the bar is wide, the track between, and the
    // thumb, at least 8 high, only while there are more lines than a page.)
    ListParts out;
    double fontHeight = 0;
    std::string kind;
    if (!c.more.empty() && c.more[0].source.height() > 1) out.line = c.more[0].source.height() - 1;
    else if (host_ && host_->panelFont(c.element.font.name, kind, fontHeight) && fontHeight >= 1) out.line = int32_t(fontHeight);
    const int32_t border = int32_t(c.number), margin = int32_t(c.number2);
    out.choose = {c.at.left + border, c.at.top + border, c.at.right - border, c.at.bottom - border};
    out.text = {out.choose.left + margin, out.choose.top, out.choose.right - margin, out.choose.bottom};
    out.page = std::max(1, out.text.height() / std::max(1, out.line));
    if (c.parts.empty()) return out;
    const Rect& bar = c.parts[0].at;
    const int32_t w = bar.width();
    out.up = {bar.left, bar.top, bar.right, bar.top + w};
    out.down = {bar.left, bar.bottom - w, bar.right, bar.bottom};
    out.track = {bar.left, out.up.bottom, bar.right, out.down.top};
    const int32_t total = int32_t(c.items.size());
    if (total > out.page && out.track.height() > 0) {
        const int32_t th = std::max(8, out.track.height() * out.page / total);
        const int32_t room = std::max(0, out.track.height() - th);
        const int32_t top = out.track.top + int32_t(int64_t(room) * std::clamp(c.firstLine, 0, total - out.page) / (total - out.page));
        out.thumb = {bar.left, top, bar.right, top + th};
    }
    return out;
}

bool Panels::listKey(int code) {
    Panel* in = nullptr;
    Control* c = focus_.empty() ? nullptr : control(focus_, &in);
    if (!c || !in || c->kind != Kind::ListBox || !in->visible() || !c->visible || !c->enabled || c->items.empty()) return false;
    const std::string name = c->name;
    if (code == 13 || code == 32) {
        fire(*c, kOnOpen, name);
        return true;
    }
    const int32_t total = int32_t(c->items.size()), page = listParts(*c).page;
    int32_t now = 0;
    for (int32_t i = 0; i < total; ++i) {
        if (c->items[size_t(i)] == c->selected) now = i;
    }
    int32_t to = now;
    switch (code) {
        case 38: to = now - 1; break;          // Up
        case 40: to = now + 1; break;          // Down
        case 33: to = now - (page - 1); break; // Page Up
        case 34: to = now + (page - 1); break; // Page Down
        case 36: to = 0; break;                // Home
        case 35: to = total - 1; break;        // End
        default: return false;
    }
    to = std::clamp(to, 0, total - 1);
    if (to < c->firstLine) scrollList(*c, to);
    else if (to >= c->firstLine + page) scrollList(*c, to - page + 1);
    if (c->items[size_t(to)] != c->selected) {
        c->selected = c->items[size_t(to)];
        fire(*c, kOnSelect, name);
    }
    return true;
}

bool Panels::wheel(int32_t lines) {
    for (size_t i = panels_.size(); i-- > 0;) {
        Panel& p = panels_[i];
        if (!p.visible() || !p.input || leftOut_.count(p.name()) || !p.back.rect.contains(pointerX_, pointerY_)) continue;
        for (Control& c : p.children) {
            if (c.kind == Kind::ListBox && c.visible && c.at.contains(pointerX_, pointerY_)) {
                scrollList(c, c.firstLine + lines);
                return true;
            }
        }
        if (!p.back.element.texture.empty()) return false;
    }
    return false;
}

void Panels::scrollList(Control& c, int32_t to) {
    const int32_t most = std::max(0, int32_t(c.items.size()) - listParts(c).page);
    c.firstLine = std::clamp(to, 0, most);
}

int32_t Panels::heightOf(const Control& c) {
    if (c.rect.height() > 0 || !host_) return c.rect.height();
    if (c.kind == Kind::RadioGroup) {
        int32_t total = 0, shown = 0;
        for (const Control& b : c.parts) {
            if (!b.visible) continue;
            total += heightOf(b);
            ++shown;
        }
        // (The gaps between the buttons are the panel's row gap; the group is measured with none: see layout.)
        return total + std::max(shown - 1, 0) * 6;
    }
    std::string kind;
    double height = 0;
    if (c.text.empty() || !host_->panelFont(c.element.font.name, kind, height)) return 0;
    // (A check box's text is set beside its box.)
    const int32_t beside = c.kind == Kind::CheckBox && c.element.source.width() > 0 && c.element.source.width() < c.rect.width()
                               ? c.element.source.width() + c.element.source.width() / 4
                               : 0;
    if (markup_ != PanelLibrary::none) {
        const int32_t measured = int32_t(std::ceil(layOut(c.text, c.element.font, c.rect.width() - beside, c.element.font.colors[0], true).height));
        return std::max(measured, beside > 0 ? c.element.source.height() : 0);
    }
    std::string plain;
    for (size_t i = 0; i < c.text.size(); ++i) {
        if (c.text[i] == '<') {
            const size_t close = c.text.find('>', i);
            if (close != std::string::npos) {
                if (c.text.compare(i, close - i + 1, "<n>") == 0) plain += '\n';
                i = close;
                continue;
            }
        }
        plain += c.text[i];
    }
    const uint32_t none[4] = {0, 0, 0, 0};
    // (A check box's text is set beside its box.)
    const int32_t box = c.kind == Kind::CheckBox && c.element.source.width() > 0 && c.element.source.width() < c.rect.width()
                            ? c.element.source.width() + c.element.source.width() / 4
                            : 0;
    const int32_t measured = int32_t(std::ceil(host_->panelFaces().draw(nullptr, Rect{}, plain, kind, height, {0, 0, c.rect.width() - box, 10000}, -1, -1, true, none)));
    return std::max(measured, box > 0 ? c.element.source.height() : 0);
}

void Panels::setChoices(const std::string& group, const std::string& made, const std::vector<std::string>& texts) {
    Panel* in = nullptr;
    Control* g = control(group, &in);
    const auto found = templates_.find(made);
    if (!g || found == templates_.end()) return;
    g->parts.clear();
    for (size_t i = 0; i < texts.size(); ++i) {
        Control b = found->second;
        b.name = made + "#" + std::to_string(i);
        b.text = texts[i];  // (kept as given even when refused: see layOut)
        g->parts.push_back(std::move(b));
    }
    if (in) layout(*in);
}

// ── controls made, and their texts ───────────────────────────────────────

bool Panels::create(const std::string& name, const std::string& made, const std::string& panelName) {
    Panel* p = panel(panelName);
    const auto found = templates_.find(made);
    if (!p || found == templates_.end()) return false;
    Control c = found->second;
    c.name = name;
    // (A control added later has its load event sent as it is added, in games 17's and 18's libraries as in 16's.)
    askLoadText(c);
    p->children.push_back(std::move(c));
    layout(*p);
    return true;
}

// (Games 17 and 18: a dialog's load sends its load event (18) to every control as the
// panel is read and added. A control's stored text ask (see readHeader) is taken at once by Engine_Autotext, which,
// when its text tables hold the name, sets the text on the control (12); otherwise nothing answers and the control
// keeps no text. Only those asks are taken here: the other actions of event 18 are drawn ones, see drawControl.)
bool Panels::askLoadText(Control& c) {
    bool set = false;
    if (!host_) return set;
    for (const Action& a : c.actions) {
        if (a.cause != kOnDraw || a.type != kAskString) continue;
        std::string text;
        if (host_->panelTextAnswer(a, c.name, text)) {
            c.text = text;
            set = true;
        }
    }
    for (Control& part : c.parts) set = askLoadText(part) || set;
    return set;
}

void Panels::askLoadTexts() {
    for (Panel& p : panels_) {
        bool set = askLoadText(p.back);
        for (Control& t : p.back.tooltip) set = askLoadText(t) || set;
        for (Control& c : p.children) set = askLoadText(c) || set;
        if (set) layout(p);
    }
}

void Panels::destroy(const std::string& name) {
    for (Panel& p : panels_) {
        const auto it = std::find_if(p.children.begin(), p.children.end(), [&](const Control& c) { return c.name == name; });
        if (it == p.children.end()) continue;
        p.children.erase(it);
        if (over_ == name) over_.clear();
        if (pressed_ == name) pressed_.clear();
        layout(p);
        return;
    }
}

void Panels::setText(const std::string& name, const std::string& text) {
    Panel* in = nullptr;
    if (Control* c = control(name, &in)) {
        // (As the library's SetText does in games 16 to 18: the runs cleared and the text given kept as the source
        // even when refused; a refused text shows the runs laid out before the mark it refuses, see layOut.)
        c->text = text;
        if (in) layout(*in);
    }
}

Surface Panels::typeset(const std::string& text, const Font& font, int32_t width, uint32_t color) {
    const int32_t wide = std::max(width, 1);
    if (markup_ == PanelLibrary::none || text.empty()) return Surface(wide, 1, 0);
    const TextLayout& laid = layOut(text, font, wide, color, true);
    if (laid.runs.empty()) return Surface(wide, 1, 0);
    Surface out(wide, std::max(1, int32_t(std::ceil(laid.height))), 0);
    drawText(out, text, font, out.bounds(), color, out.bounds());
    return out;
}

// ── drawing ──────────────────────────────────────────────────────────────

int Panels::stateOf(const Panel& p, const Control& c) const {
    if (!c.enabled || !p.input) return 1;
    if (pressed_ == c.name && over_ == c.name) return 3;
    if (over_ == c.name) return 2;
    return 0;
}

void Panels::drawElement(Surface& screen, const std::string& texture, const Rect& source, const Rect& to, uint32_t tint, const Rect& clip,
                         bool mirrored) {
    if (texture.empty() || source.empty() || to.empty() || !host_ || (tint >> 24) == 0) return;
    if (wholeOnly_ && (to.left < clip.left || to.top < clip.top || to.right > clip.right || to.bottom > clip.bottom)) return;
    std::shared_ptr<const Surface> picture = host_->panelPicture(texture);
    if (!picture) return;
    // (Drawn as the library's sprites are: the source stretched over the area, each point's color multiplied by the
    // element's color for its state.)
    const uint32_t ta = tint >> 24, tr = (tint >> 16) & 0xFF, tg = (tint >> 8) & 0xFF, tb = tint & 0xFF;
    const Rect out = to.clipped(clip).clipped(screen.bounds());
    for (int32_t y = out.top; y < out.bottom; ++y) {
        const int32_t sy = source.top + int32_t(int64_t(y - to.top) * source.height() / to.height());
        if (sy < 0 || sy >= picture->height) continue;
        uint32_t* row = &screen.pixels[size_t(y) * screen.width];
        const uint32_t* from = &picture->pixels[size_t(sy) * picture->width];
        for (int32_t x = out.left; x < out.right; ++x) {
            const int32_t sx = source.left + int32_t(int64_t(mirrored ? to.right - 1 - x : x - to.left) * source.width() / to.width());
            if (sx < 0 || sx >= picture->width) continue;
            const uint32_t p = from[sx];
            const uint32_t a = (p >> 24) * ta / 255;
            if (a == 0) continue;
            const uint32_t r = (p & 0xFF) * tr / 255, g = ((p >> 8) & 0xFF) * tg / 255, b = ((p >> 16) & 0xFF) * tb / 255;
            const uint32_t q = row[x];
            row[x] = rgb((r * a + (q & 0xFF) * (255 - a)) / 255, (g * a + ((q >> 8) & 0xFF) * (255 - a)) / 255,
                         (b * a + ((q >> 16) & 0xFF) * (255 - a)) / 255);
        }
    }
}

namespace {

// The characters after which the library keeps its place to break a line at: a space, a hyphen, CR and LF.
bool breakChar(char c) { return c == ' ' || c == '-' || c == '\r' || c == '\n'; }

// A mark as the library reads it, at a '<': its letter, then its argument up to '>'. A space, a hyphen, CR or LF in
// the argument ends the reading there with no argument, and the text goes on from that character (so what follows,
// up to and with the '>', is plain text).
struct Mark {
    char letter = 0;
    std::string argument;
    size_t next = 0;
};
Mark readMark(const std::string& text, size_t at) {
    Mark m;
    if (at + 1 >= text.size()) {
        m.next = text.size();
        return m;
    }
    m.letter = text[at + 1];
    size_t k = at + 2;
    for (; k < text.size() && text[k] != '>'; ++k) {
        if (breakChar(text[k])) {
            m.argument.clear();
            m.next = k;
            return m;
        }
        m.argument += text[k];
    }
    m.next = k < text.size() ? k + 1 : k;
    return m;
}

// The marks the library knows: c f j n t u, e h i l o p r s w (passed over), and in game 18 b.
bool knownMark(char letter, PanelLibrary markup) {
    if (letter == 'b') return markup == PanelLibrary::passesClicksScaledFonts;
    return std::strchr("cfjntuehiloprsw", letter) != nullptr && letter != 0;
}

}  // namespace

bool Panels::refuses(const std::string& text) const {
    if (markup_ == PanelLibrary::none) return false;
    for (size_t i = 0; i < text.size();) {
        if (text[i] != '<') {
            ++i;
            continue;
        }
        const Mark m = readMark(text, i);
        if (!knownMark(m.letter, markup_)) return true;
        i = m.next;
    }
    return false;
}

const Panels::TextLayout& Panels::layOut(const std::string& text, const Font& font, int32_t width, uint32_t tint, bool wrap) const {
    std::string key = text;
    key += '\x1f';
    key += font.name + '\x1f' + std::to_string(width) + '\x1f' + std::to_string(tint) + '\x1f' + std::to_string(font.alignX) +
           (wrap ? "w" : "") + (font.upper ? "u" : "");
    if (const auto found = layouts_.find(key); found != layouts_.end()) return found->second;
    if (layouts_.size() > 512) layouts_.clear();
    TextLayout& out = layouts_[key];
    std::string kind;
    double height = 0;
    if (!host_) return out;
    const bool numbered = font.name.size() > 1 && font.name[0] == '#';
    if (numbered ? !host_->panelFontNumber(uint32_t(std::atoi(font.name.c_str() + 1)), kind, height)
                 : !host_->panelFont(font.name, kind, height)) {
        return out;
    }
    const Typefaces& faces = host_->panelFaces();
    const uint32_t none[4] = {0, 0, 0, 0};
    const auto lineOf = [&](const std::string& k, double h) {
        const double line = faces.draw(nullptr, Rect{}, "", k, h, {0, 0, 1, 1}, -1, -1, false, none);
        return line > 0 ? line : h;
    };
    // (Laid out as the library does in games 16 and 18: the text read character by character into a run, the
    // run so far measured in a box from the pen to the box's right edge with the words broken; a run that takes more
    // than one line is cut back to the last place a line may break (a space, a hyphen, CR or LF, which stays on the
    // earlier line), queued, and the text read again from just after that place on a new line at the left. Games 16 to
    // 18, by their libraries' text measure (the system's font drawing): with wrapping, the run takes more than
    // one line exactly when it holds an LF or its whole width, its trailing spaces included and CR counting nothing, is
    // more than the room; tested at every character, spaces too. At each
    // mark the run so far is queued and the pen moves to its right edge, and a quarter of its face's height further
    // when it ends in a space (the measure leaves trailing spaces out). The runs of a line share its top; a line's
    // height is the tallest face used so far, never lowered.)
    const double right = width - 1;
    TextRun pen;
    pen.kind = kind;
    pen.height = height;
    pen.line = lineOf(kind, height);
    pen.color = tint;
    pen.align = across(font.alignX);
    double lineHeight = pen.line;
    std::string run;
    int runId = 0;
    struct Saved {
        bool valid = false;
        size_t pos = 0, length = 0;
        int runId = 0;
        bool underline = false;
    } saved;
    // (Measured as the face draws: CR is not drawn; LF begins a line. The face's own breaking (at spaces only, a word
    // wider than the room staying on its line) stands for the library's; a font written with no wrapping is
    // measured unbroken, only LF then taking another line. Games 16, 17 and 18: a
    // font written with no wrapping is measured on one line, LF included, so LF stays on the line (drawn as nothing)
    // and only the <n> mark starts a new one.)
    const auto measured = [&](const std::string& s, double room, bool broken, double* widest) {
        std::string m;
        for (char c : s) {
            if (c != '\r' && !(c == '\n' && !broken && lfOnLine_)) m += c;
        }
        const double total = faces.draw(nullptr, Rect{}, m, pen.kind, pen.height, {0, 0, std::max(1, int32_t(room)), 1000000}, -1, -1, broken, none, widest);
        return int(std::lround(total / std::max(pen.line, 1.0)));
    };
    // (Games 16 to 18, with wrapping: whether the run so far takes more than one line, as their
    // measure has it (above).)
    const auto moreThanOneLine = [&](const std::string& s, double room) {
        if (s.find('\n') != std::string::npos) return true;
        double whole = 0;
        measured(s, 1000000, false, &whole);
        return whole > room;
    };
    // (Where each queued run's text begins in the source, for game 18's added parts.)
    std::vector<size_t> starts;
    size_t runStart = 0;
    const auto queue = [&]() {
        if (!run.empty()) {
            starts.push_back(runStart);
            TextRun r = pen;
            for (char c : run) {
                if (c != '\r' && c != '\n') r.text += c;
            }
            std::string trimmed = r.text;
            while (!trimmed.empty() && trimmed.back() == ' ') trimmed.pop_back();
            double w = 0;
            if (!trimmed.empty()) measured(trimmed, 1000000, false, &w);
            // (Its trailing spaces are not drawn: the library's measure leaves them out, and so does its drawing,
            // so a centered or right-aligned run is placed by its letters.)
            r.text = trimmed;
            r.x = pen.x;
            r.y = pen.y;
            r.width = w;
            out.runs.push_back(std::move(r));
            pen.x += w + (run.back() == ' ' ? pen.height / 4 : 0);
        }
        run.clear();
        ++runId;
    };
    const auto newLine = [&]() {
        pen.x = 0;
        pen.y += lineHeight;
    };
    // (Game 18's AddText: the part is added to the source and the text read again. With runs laid out, the last
    // run is taken off and its text read again from its own start, with its format, its left and its top, through the
    // added part, so the two are one run again; with none, the reading starts after the old source with the pen at the
    // box's top left. So a part refused while a run stands before the mark refused is met again at every later add,
    // and every later add is refused too.)
    bool skipping = false;
    size_t partsDone = 0;  // (the source up to here holds the added parts already met)
    uint32_t lastKnownColor = 0;  // (the parser's color buffer: see the <c> mark)
    bool haveKnownColor = false;
    for (size_t i = 0; i < text.size();) {
        if (text[i] == kAddedPart) {
            if (i < partsDone) {
                // (A part met again in the reading: the old source and the added text read on as one.)
                ++i;
                continue;
            }
            queue();
            partsDone = i + 1;
            saved.valid = false;
            skipping = false;
            out.refused = false;     // (each add is a parse of its own, refused or laid out in full)
            haveKnownColor = false;  // (each added part is parsed on its own)
            if (!out.runs.empty()) {
                const TextRun last = out.runs.back();
                i = starts.back();
                out.runs.pop_back();
                starts.pop_back();
                pen = last;
                pen.text.clear();
                pen.width = 0;
                ++runId;
                continue;
            }
            // (No run: game 18's library starts the part from the control's own format, copied afresh from
            // its element at each add, the pen at the box's top left.)
            if (markup_ == PanelLibrary::passesClicksScaledFonts) {
                pen = TextRun{};
                pen.kind = kind;
                pen.height = height;
                pen.line = lineOf(kind, height);
                pen.color = tint;
                pen.align = across(font.alignX);
            }
            pen.x = 0;
            pen.y = 0;
            lineHeight = lineOf(kind, height);
            ++i;
            continue;
        }
        if (skipping) {
            ++i;
            continue;
        }
        if (text[i] == '<') {
            const Mark m = readMark(text, i);
            if (!knownMark(m.letter, markup_)) {
                // (Refused, as the library: the runs queued before the mark stay; the run under way, queued only
                // within a known mark's case, is lost. The height for placing them down the box is the font's last
                // text laid out in full: see drawText.)
                run.clear();
                ++runId;
                out.refused = true;
                if (markup_ != PanelLibrary::passesClicksScaledFonts) break;
                skipping = true;
                i = m.next;
                continue;
            }
            queue();
            // (A font number the game's lists do not have changes nothing here: the original, in games 16 and 18 as
            // read, reads that font's height through an empty entry and faults; no released text carries one.)
            const int number = std::atoi(m.argument.c_str());
            switch (m.letter) {
                case 'c': {
                    // (The normal-state color of the game's color number N, from here on. Games 16's and 18's
                    // libraries: the entry is copied into the parser's own buffer only when N is within the
                    // list, and the buffer's color is used either way, so an unknown N takes the last known <c> of the
                    // same parse. With none before it the buffer is never set by the library (it holds whatever the
                    // stack held, so its color is not fixed): leftover memory, a
                    // color, so by DD-031 leftover.h's kColor, magenta. No released text carries
                    // such a mark.)
                    uint32_t c = 0;
                    if (host_->panelColor(uint32_t(number), 0, c)) {
                        pen.color = c;
                        lastKnownColor = c;
                        haveKnownColor = true;
                    } else {
                        pen.color = haveKnownColor ? lastKnownColor : leftover::kColor;
                    }
                    break;
                }
                case 'f':
                case 'b': {
                    // (The game's font pair N: <fN> its regular face (font N x 2), game 18's <bN> its bold one
                    // (N x 2 + 1). A taller face raises the line's height.)
                    std::string k;
                    double h = 0;
                    if (host_->panelFontNumber(uint32_t(number * 2 + (m.letter == 'b' ? 1 : 0)), k, h)) {
                        pen.kind = k;
                        pen.height = h;
                        pen.line = lineOf(k, h);
                        lineHeight = std::max(lineHeight, pen.line);
                    }
                    break;
                }
                case 'j': {
                    // (The run's alignment within the room from the pen to the right edge, from here on. Games 16's
                    // and 18's libraries (17 lays out its text as 16's): the mark's first letter, lowered, is
                    // c for centered or r for right; l, any other letter or none sets left.)
                    const char a = m.argument.empty() ? '\0' : char(std::tolower(uint8_t(m.argument[0])));
                    pen.align = a == 'c' ? 0 : a == 'r' ? 1 : -1;
                    break;
                }
                case 'n':
                    newLine();
                    break;
                case 't':
                    // (A tab character in the run, drawn with no tab expansion: the font's text shaping gives a control
                    // character no width, and it is not a place to break the line. So it adds nothing here.)
                    break;
                case 'u':
                    pen.underline = !pen.underline;
                    break;
                default:
                    break;  // (e h i l o p r s w: passed over)
            }
            i = m.next;
            continue;
        }
        if (run.empty()) runStart = i;
        const char c = text[i++];
        run += font.upper && uint8_t(c) < 0x80 ? char(std::toupper(uint8_t(c))) : c;
        // (A space never makes the face's measure take another line, so the run is measured again only after others.
        // Games 16 to 18: by their own measure, at every character; see moreThanOneLine. They mark a place to break
        // only after the run with the character has been measured, so a character that takes the run past the room
        // breaks the line at the place before it, never at itself: a hyphen or space that does not fit goes to the
        // next line, as the second hyphen of "--" can.)
        const bool ownMeasure = markup_ != PanelLibrary::none && wrap;
        if (!ownMeasure && breakChar(c)) saved = {true, i, run.size(), runId, pen.underline};
        if (saved.valid && (ownMeasure ? moreThanOneLine(run, right - pen.x) : c != ' ' && measured(run, right - pen.x, wrap, nullptr) > 1)) {
            if (saved.runId == runId) {
                run.resize(saved.length);
                queue();
            } else {
                // (The place to break at lies in a run already queued (a mark split the word at the edge): that part
                // stays, and the text is read again from the place, on a new line; the run under way is dropped.)
                run.clear();
                ++runId;
            }
            pen.underline = saved.underline;
            newLine();
            i = saved.pos;
            // (The place is used once, so the reading always moves on.)
            saved.valid = false;
        } else if (ownMeasure && breakChar(c)) {
            saved = {true, i, run.size(), runId, pen.underline};
        }
    }
    queue();
    out.height = pen.y + lineHeight;
    return out;
}

void Panels::drawText(Surface& screen, const std::string& text, const Font& font, const Rect& in, uint32_t tint, const Rect& clip, size_t state) {
    if (text.empty() || !host_) return;
    if (markup_ != PanelLibrary::none) {
        const TextLayout& laid = layOut(text, font, in.width(), tint, font.wrap);
        // (A refused text is placed by the height of the font's last text laid out in full: games 16, 17 and 18, as
        // read.)
        double height = laid.height;
        if (laid.refused) {
            const auto kept = laidHeight_.find(&font);
            height = kept != laidHeight_.end() ? kept->second : 0;
        } else {
            laidHeight_[&font] = laid.height;
        }
        if (laid.runs.empty()) return;
        // (The lines as a whole placed in the box by the font's alignment down, as the library places them.)
        const int alignY = down(font.alignY);
        const double top = alignY < 0 ? in.top : alignY > 0 ? in.bottom - height : in.top + (in.height() - height) / 2;
        const Rect within = clip.clipped(screen.bounds());
        const int32_t rightEdge = in.left + in.width() - 1;
        for (const TextRun& r : laid.runs) {
            // (A shadow's pass: every run in black at the text color's alpha; see setTextShadow.)
            const uint32_t runColor = shadowPass_ ? (tint & 0xFF000000u) : r.color;
            if ((runColor >> 24) == 0) continue;
            const uint32_t c[4] = {runColor >> 24, (runColor >> 16) & 0xFF, (runColor >> 8) & 0xFF, runColor & 0xFF};
            const int32_t left = in.left + int32_t(std::lround(r.x)), y = int32_t(std::lround(top + r.y));
            // (Drawn on one line in its box, unclipped by it: a run wider than the room left still shows whole.)
            const int32_t boxRight = std::max(rightEdge, left + int32_t(std::ceil(r.width)) + 1);
            const Rect box{left, y, boxRight, y + int32_t(std::ceil(r.line))};
            host_->panelFaces().draw(&screen, within, r.text, r.kind, r.height, box, r.align, -1, false, c);
            if (shadowPass_ || !r.underline || r.width <= 0) continue;
            // (A line under each underlined run, as the library draws it: from the run's left to its right on its
            // rectangle's bottom edge, the row just under the run's box, in the run's color; the run's rectangle is
            // its measured letters.)
            const double from = r.align < 0 ? box.left : r.align > 0 ? box.right - r.width : box.left + (box.width() - r.width) / 2;
            const int32_t ly = box.bottom;
            if (ly < within.top || ly >= within.bottom) continue;
            uint32_t* row = &screen.pixels[size_t(ly) * screen.width];
            const uint32_t a = c[0];
            for (int32_t x = std::max(within.left, int32_t(std::lround(from))); x < std::min(within.right, int32_t(std::lround(from + r.width))); ++x) {
                const uint32_t q = row[x];
                row[x] = rgb((c[1] * a + (q & 0xFF) * (255 - a)) / 255, (c[2] * a + ((q >> 8) & 0xFF) * (255 - a)) / 255,
                             (c[3] * a + ((q >> 16) & 0xFF) * (255 - a)) / 255);
            }
        }
        return;
    }
    std::string kind;
    double height = 0;
    if (!host_->panelFont(font.name, kind, height)) return;
    // (Reached by no title: games 16 to 18 lay their text out as runs, above.) The game's marks in the text: <cN>
    // sets the color to the game's color N, <n> begins a new line; others are left out. One color serves the whole
    // text, the last asked for before its first letter.
    std::string shown;
    bool started = false;
    for (size_t i = 0; i < text.size(); ++i) {
        if (text[i] == '<') {
            const size_t close = text.find('>', i);
            if (close != std::string::npos) {
                const std::string mark = text.substr(i + 1, close - i - 1);
                if (mark == "n") {
                    shown += '\n';
                } else if (!started && mark.size() >= 2 && (mark[0] == 'c' || mark[0] == 'C') && std::isdigit(static_cast<unsigned char>(mark[1]))) {
                    uint32_t c = 0;
                    if (host_->panelColor(uint32_t(std::atoi(mark.c_str() + 1)), state, c)) tint = c;
                }
                i = close;
                continue;
            }
        }
        if (text[i] != ' ') started = true;
        shown += text[i];
    }
    if ((tint >> 24) == 0) return;
    if (font.upper) std::transform(shown.begin(), shown.end(), shown.begin(), [](unsigned char ch) { return char(std::toupper(ch)); });
    const uint32_t c[4] = {tint >> 24, (tint >> 16) & 0xFF, (tint >> 8) & 0xFF, tint & 0xFF};
    host_->panelFaces().draw(&screen, clip.clipped(screen.bounds()), shown, kind, height, in, across(font.alignX), down(font.alignY), font.wrap, c);
}

uint32_t Panels::blend(std::array<double, 4>& shown, bool begun, uint32_t target, double rate) const {
    // (As the library's blend: the color now moved toward the state's by 1 - rate^(30 x the frame's seconds) of the
    // gap; a rate of 0 is at once. The first frame a control is drawn starts it at its state's color.)
    const double k = rate <= 0 ? 1.0 : 1.0 - std::pow(rate, 30.0 * frameSeconds_);
    uint32_t out = 0;
    for (int i = 0; i < 4; ++i) {
        const double want = double((target >> (24 - 8 * i)) & 0xFF);
        shown[size_t(i)] = begun ? shown[size_t(i)] + (want - shown[size_t(i)]) * k : want;
        out |= uint32_t(std::clamp(std::lround(shown[size_t(i)]), 0L, 255L)) << (24 - 8 * i);
    }
    return out;
}

bool Panels::flashStep(Control& c) const {
    // (As game 18's library steps a control's flash each time it draws it, before its colors blend: on the way to the
    // pointed-at look, the control shows pointed at until its first look's color as blended so far is that look's
    // color, then it turns back; on the way back it shows its own look until the color is the normal one, and that ends
    // a turn. The color compared is the blend's, each part rounded to 0 to 255.)
    if (c.flashTurns <= 0) return false;
    const auto reached = [&](uint32_t target) {
        // (Krolmeister draws a control other than a button at its state's color at once, so its color is always there.)
        if (!(buttonBlend_ && (c.kind == Kind::Button || c.kind == Kind::InvButton))) return true;
        uint32_t now = 0;
        for (int i = 0; i < 4; ++i) now |= uint32_t(std::clamp(std::lround(c.pictureShown[size_t(i)]), 0L, 255L)) << (24 - 8 * i);
        return c.blendBegun && now == target;
    };
    if (c.flashToOver) {
        if (!reached(c.element.colors[2])) return true;
        c.flashToOver = false;
        return false;
    }
    if (reached(c.element.colors[0])) {
        --c.flashTurns;
        c.flashToOver = true;
    }
    return false;
}

void Panels::drawControl(Surface& screen, const Panel& p, Control& c) {
    // (Games 16 to 18, as their library draws a button: pressed while it is held, wherever the pointer is, and then
    // moved by its pressed offsets; its colors blended toward its state's.)
    // (The inventory button is a button there, drawn by the button's draw.)
    const bool blended = buttonBlend_ && (c.kind == Kind::Button || c.kind == Kind::InvButton);
    int state = blended && c.enabled && p.input && pressed_ == c.name ? 3 : stateOf(p, c);
    // (Game 18's library: a flash on its way to the pointed-at look shows the control pointed at, over its pressed and
    // disabled looks; none steps while its panel takes no input, which shows it disabled.)
    if (controlActions_ == PanelLibrary::passesClicksScaledFonts && p.input && flashStep(c)) state = 2;
    // (Games 16 to 18: a button with the focus, neither pressed nor pointed at, is drawn
    // in the focus state.)
    const bool focused = blended && state == 0 && buttonFocus_ == c.name;
    const Rect clip = p.objectKind == 0 ? screen.bounds() : p.back.rect;
    Rect at = c.at;
    if (state == 3) at = at.moved(c.pressedX, c.pressedY);
    // (Every picture of a control starts white in every state, 0xC8808080 when disabled, clear when hidden; the data's
    // four colors are put over the first picture's normal, disabled, pointed-at and pressed states only. A second
    // picture (a button's, an inventory button's item) keeps the white set. The focus state is white in both; the
    // text's focus color is its normal one, as games 16's to 18's libraries set a font's colors: every state the
    // first color read, then the disabled, pointed-at and pressed ones over it.)
    const uint32_t plain = state == 1 ? 0xC8808080u : 0xFFFFFFFFu;
    uint32_t pictureColor = focused ? 0xFFFFFFFFu : c.element.colors[size_t(state)], textColor = c.element.font.colors[size_t(state)];
    uint32_t secondColor = plain;
    // (An inventory button's first text: its data's font colors are moved to the second element, the first's made
    // clear in every state but disabled, 0xC8808080 there.)
    uint32_t firstTextColor = state == 1 ? 0xC8808080u : 0;
    if (blended) {
        const double rate = state == 3 ? 0.0 : 0.8;
        pictureColor = blend(c.pictureShown, c.blendBegun, pictureColor, rate);
        secondColor = blend(c.secondShown, c.blendBegun, plain, rate);
        textColor = blend(c.textShown, c.blendBegun, textColor, 0.7);
        if (c.kind == Kind::InvButton) firstTextColor = blend(c.firstTextShown, c.blendBegun, firstTextColor, 0.7);
        c.blendBegun = true;
    }
    // What the control shows that it asks the engine for, when drawn.
    std::string text = c.text;
    for (const Action& a : c.actions) {
        if (a.cause != kOnDraw || !host_) continue;
        if (a.type == kAskText) {
            if (c.kind == Kind::Slider) c.value = int32_t(host_->panelNumber(a, c.name));
            else if (c.kind == Kind::CheckBox) c.checked = host_->panelNumber(a, c.name) != 0;
            else if (c.kind == Kind::RadioButton) setRadioChecked(c, host_->panelNumber(a, c.name) != 0);
            else text = host_->panelText(a, c.name);
        } else if (a.type == kSet) {
            if (c.kind == Kind::Slider) c.value = int32_t(host_->panelNumber(a, c.name));
            else text = host_->panelText(a, c.name);
        }
        // (A text the library refuses is kept as given; it shows the runs laid out before the mark refused.)
    }
    // (A check box whose box is smaller than it draws the box at its own size at its left, the text after it, as the
    // library's check box lays out its button and its text.)
    const Rect face = boxOf(c, at);
    const bool ownBar = scrollBars_ != PanelLibrary::none && c.kind == Kind::ScrollBar;  // (its parts drawn below)
    if (!ownBar) drawElement(screen, c.element.texture, c.element.source, face, pictureColor, clip);
    switch (c.kind) {
        case Kind::ScrollBar: {
            if (!ownBar) break;
            // (Games 16's to 18's libraries draw a bar so: an arrow held stepped first (see barStep); disabled while
            // its panel takes no input, it is disabled or there is nothing to scroll; else pointed at, then with
            // the focus (white), else normal. Its first look over the track, the second over the up arrow, the third
            // over the down arrow, the fourth over the thumb, each blended toward its state's color at the 0.8 rate, as
            // a button's picture.)
            barStep(c);
            const BarParts parts = barParts(c);
            const bool off = !p.input || !c.enabled || !c.barLive;
            const size_t look = off ? 1 : over_ == c.name ? 2 : 0;
            const bool white = !off && look == 0 && buttonFocus_ == c.name;
            const auto tint = [&](size_t part, const Element& e) {
                const uint32_t to = white ? 0xFFFFFFFFu : e.colors[look];
                return buttonBlend_ ? blend(c.barShown[part], c.blendBegun, to, 0.8) : to;
            };
            const uint32_t track = tint(0, c.element);
            const uint32_t up = c.more.size() >= 3 ? tint(1, c.more[0]) : 0, down = c.more.size() >= 3 ? tint(2, c.more[1]) : 0;
            const uint32_t thumb = c.more.size() >= 3 ? tint(3, c.more[2]) : 0;
            if (buttonBlend_) c.blendBegun = true;
            drawElement(screen, c.element.texture, c.element.source, parts.track, track, clip);
            if (c.more.size() >= 3) {
                drawElement(screen, c.more[0].texture, c.more[0].source, parts.up, up, clip);
                drawElement(screen, c.more[1].texture, c.more[1].source, parts.down, down, clip);
                drawElement(screen, c.more[2].texture, c.more[2].source, parts.thumb, thumb, clip);
            }
            break;
        }
        case Kind::Button:
            if (blended) {
                // (Games 16 to 18, as their libraries draw a button: the first element's text right after its picture,
                // then the second picture, in its own white set blended to the state at the first picture's rate, then
                // the text again in the second element's font. That element's font is never written by the button's
                // reader: its font index, format and font colors are leftover stack memory, which by DD-031
                // take the typed invalid defaults of leftover.h: the index and the format kIndex, the state
                // colors kColor, the current color kFloat (NaN, which the blend keeps NaN). The libraries' own checks
                // then run on them: the blended font alpha not 0 (its x87 compare skips the text only when equal, so a
                // NaN, unordered, passes), the index not -1 (passes), the index naming a font the dialog holds, from 0
                // to under the dialog's count, a signed 32-bit compare (fails even against the largest count,
                // kMostFonts), so the second text is skipped.)
                if (shadowed(c)) drawShadow(screen, text, c.element.font, at, textColor, clip);
                drawText(screen, text, c.element.font, at, textColor, clip);
                drawElement(screen, c.texture2, c.source2, at, secondColor, clip);
                const int32_t secondFont = leftover::kIndex;
                const double secondAlpha = leftover::kFloat;
                constexpr int32_t kMostFonts = std::numeric_limits<int32_t>::max();
                if (!(secondAlpha == 0) && secondFont != -1 && secondFont >= 0 && secondFont < kMostFonts) {
                    if (shadowed(c)) drawShadow(screen, text, c.element.font, at, leftover::kColor, clip);
                    drawText(screen, text, c.element.font, at, leftover::kColor, clip);
                }
                return;
            }
            drawElement(screen, c.texture2, c.source2, at, secondColor, clip);
            break;
        case Kind::InvButton:
            // (As the button's draw: the first text (seen only when disabled), then the item as the second picture,
            // blended as a button's; the text after it in its data's font colors, below.)
            if ((firstTextColor >> 24) != 0) drawText(screen, text, c.element.font, at, firstTextColor, clip);
            drawElement(screen, c.texture2, c.source2, at, secondColor, clip);
            break;
        case Kind::CheckBox:
        case Kind::RadioButton:
            if (c.checked) drawElement(screen, c.texture2, c.source2, face, 0xFFFFFFFFu, clip);
            break;
        case Kind::Slider: {
            // (The thumb, by the value between the ends.)
            const int32_t w = c.source2.width(), h = c.source2.height();
            if (liveSlider_ != PanelLibrary::none) {
                // (Games 16's to 18's libraries: over the track, the third picture, when the slider has one
                // named, stretched over the slider's rectangle cut at the thumb's left; when the thumb's left lies left
                // of the slider's, the sprite's width is negative: drawn mirrored from the slider's left back to the
                // thumb's (the sprite draw's own clip, which would leave it out, is never set on). Then the thumb, its
                // picture's width, the slider's height, its middle at sliderThumbAt, standing out of the slider's
                // rectangle at its ends (the place the pointer takes it, see sliderThumbHolds). Both in the white set,
                // as every picture past the first.)
                const int32_t x = at.left + sliderThumbAt(c) - w / 2;
                if (x > at.left) {
                    drawElement(screen, c.texture3, c.source3, {at.left, at.top, x, at.bottom}, plain, clip);
                } else if (x < at.left) {
                    drawElement(screen, c.texture3, c.source3, {x, at.top, at.left, at.bottom}, plain, clip, true);
                }
                drawElement(screen, c.texture2, c.source2, {x, at.top, x + w, at.bottom}, plain, clip);
            } else if (w > 0 && h > 0 && c.high > c.low) {
                const int32_t span = std::max(at.width() - w, 0);
                const int32_t x = at.left + int32_t(int64_t(std::clamp(c.value, c.low, c.high) - c.low) * span / (c.high - c.low));
                drawElement(screen, c.texture2, c.source2, {x, at.top, x + w, at.top + h}, 0xFFFFFFFFu, clip);
            }
            break;
        }
        case Kind::RadioGroup:
            // (Each button drawn as a radio button is, by the check box's drawing (see below): its draw-time ask
            // answered checks or unchecks it, as the answer the game sends back sets its value; its box at its
            // picture's size, the mark over it while checked, the text beside it.)
            for (Control& b : c.parts) {
                if (!b.visible) continue;
                for (const Action& a : b.actions) {
                    if (a.cause == kOnDraw && a.type == kAskText && host_) setRadioChecked(b, host_->panelNumber(a, b.name) != 0);
                }
                const Rect box = boxOf(b, b.at);
                drawElement(screen, b.element.texture, b.element.source, box, b.element.colors[size_t(stateOf(p, b))], clip);
                if (b.checked) drawElement(screen, b.texture2, b.source2, box, 0xFFFFFFFFu, clip);
                const Rect written = box.right < b.at.right ? Rect{box.right + box.width() / 4, b.at.top, b.at.right, b.at.bottom} : b.at;
                const uint32_t partColor = b.element.font.colors[size_t(stateOf(p, b))];
                if (shadowed(b)) drawShadow(screen, b.text, b.element.font, written, partColor, clip);
                drawText(screen, b.text, b.element.font, written, partColor, clip);
            }
            break;
        case Kind::ListBox: {
            // (As game 18's interface library draws a list: its picture over the whole box, its scroll bar, then each
            // line from the first showing while its top lies in the text box: the chosen line under the chosen look's
            // picture, across the box within its border, written in that look's color; the line under the pointer in
            // the mouse-over color.)
            const ListParts parts = listParts(c);
            drawElement(screen, c.element.texture, c.element.source, at, c.element.colors[0], clip);
            if (!c.parts.empty()) {
                const Control& bar = c.parts[0];
                drawElement(screen, bar.element.texture, bar.element.source, parts.track, bar.element.colors[0], clip);
                if (bar.more.size() >= 3) {
                    drawElement(screen, bar.more[0].texture, bar.more[0].source, parts.up, bar.more[0].colors[0], clip);
                    drawElement(screen, bar.more[1].texture, bar.more[1].source, parts.down, bar.more[1].colors[0], clip);
                    if (parts.thumb.height() > 0) drawElement(screen, bar.more[2].texture, bar.more[2].source, parts.thumb, bar.more[2].colors[0], clip);
                }
            }
            const Rect box = parts.text.clipped(clip);
            const bool overList = over_ == c.name && parts.text.contains(pointerX_, pointerY_);
            const int32_t overLine = overList ? c.firstLine + (pointerY_ - parts.text.top) / parts.line : -1;
            Rect row = parts.text;
            for (size_t n = size_t(std::max(0, c.firstLine)); n < c.items.size() && row.top < parts.text.bottom; ++n) {
                row.bottom = row.top + parts.line;
                const std::string& item = c.items[n];
                if (item == c.selected && !c.more.empty()) {
                    drawElement(screen, c.more[0].texture, c.more[0].source, {parts.choose.left, row.top, parts.choose.right, row.bottom},
                                c.more[0].colors[0], parts.choose.clipped(clip));
                    drawText(screen, item, c.more[0].font, row, c.more[0].font.colors[0], box);
                } else {
                    drawText(screen, item, c.element.font, row, c.element.font.colors[int32_t(n) == overLine ? 2 : 0], box);
                }
                row.top = row.bottom;
            }
            break;
        }
        default:
            break;
    }
    if (c.kind != Kind::ListBox && c.kind != Kind::RadioGroup) {
        const Rect written = face.right < at.right ? Rect{face.right + face.width() / 4, at.top, at.right, at.bottom} : at;
        // (The shadow first, in black at the text's alpha, one point right and down: see setTextShadow.)
        if (shadowed(c)) drawShadow(screen, text, c.element.font, written, textColor, clip);
        drawText(screen, text, c.element.font, written, textColor, clip);
    }
}

void Panels::drawShadow(Surface& screen, const std::string& text, const Font& font, const Rect& in, uint32_t tint, const Rect& clip) {
    shadowPass_ = true;
    drawText(screen, text, font, in.moved(1, 1), tint, clip);
    shadowPass_ = false;
}

bool Panels::shadowed(const Control& c) const {
    switch (c.kind) {
        case Kind::Static:
        case Kind::VarStatic:
        case Kind::CheckBox:
        case Kind::RadioButton:
            return textShadow_ == PanelLibrary::stopsClicks || (textShadow_ == PanelLibrary::passesClicks && c.element.tail != 0);
        case Kind::Button:
        case Kind::InvButton:
        case Kind::EditBox:
            return textShadow_ == PanelLibrary::passesClicks && c.element.tail != 0;
        default:
            return false;
    }
}

Rect Panels::boxOf(const Control& c, const Rect& at) const {
    // (As game 18's interface library lays a check box out: the box at its picture's own size at the control's left,
    // a quarter of its font's height below the top, or in the middle when the font has no height; the text from a
    // quarter of the box's width after it. A radio button the same: the library's radio button lays itself out and
    // draws by the check box's own code.)
    const int32_t w = c.element.source.width(), h = c.element.source.height();
    if ((c.kind != Kind::CheckBox && c.kind != Kind::RadioButton) || w <= 0 || h <= 0) return at;
    double fontHeight = 0;
    std::string kind;
    const bool high = host_ && host_->panelFont(c.element.font.name, kind, fontHeight) && fontHeight > 0;
    const int32_t top = high ? at.top + int32_t(fontHeight / 4) : at.top + (at.height() - h) / 2;
    return {at.left, top, at.left + w, top + h};
}

void Panels::setRadioChecked(Control& b, bool on) {
    if (on) {
        for (Panel& p : panels_) {
            const auto holds = [&](const Control& c) {
                if (&c == &b) return true;
                for (const Control& part : c.parts) {
                    if (&part == &b) return true;
                }
                return false;
            };
            if (!holds(p.back) && std::none_of(p.children.begin(), p.children.end(), holds)) continue;
            for (Control& c : p.children) {
                if (c.kind == Kind::RadioButton && c.group == b.group) c.checked = false;
                for (Control& part : c.parts) {
                    if (part.kind == Kind::RadioButton && part.group == b.group) part.checked = false;
                }
            }
            break;
        }
    }
    b.checked = on;
}

void Panels::draw(Surface& screen) {
    frameSeconds_ = clockMs_ >= drawnMs_ ? double(clockMs_ - drawnMs_) / 1000.0 : 0.0;
    drawnMs_ = clockMs_;
    for (Panel& p : panels_) {
        if (!p.visible() || leftOut_.count(p.name())) continue;
        // (Games 16's to 18's libraries: a scrolling panel draws a picture only when it lies wholly within the
        // panel, and its texts clipped to it.)
        wholeOnly_ = scrollBars_ != PanelLibrary::none && (p.objectKind == 11 || p.objectKind == 13);
        drawControl(screen, p, p.back);
        for (Control& c : p.children) {
            if (c.visible) drawControl(screen, p, c);
        }
        wholeOnly_ = false;
        if (!p.back.tooltip.empty()) tooltip(screen, p);
    }
}

namespace {

// A box laid over the screen in a color (alpha, red, green, blue), its alpha blending it over what is there.
void shadeBox(Surface& screen, const Rect& box, uint32_t argb) {
    const uint32_t a = argb >> 24, r = (argb >> 16) & 0xFF, g = (argb >> 8) & 0xFF, b = argb & 0xFF;
    if (a == 0) return;
    const Rect out = box.clipped(screen.bounds());
    for (int32_t y = out.top; y < out.bottom; ++y) {
        uint32_t* row = &screen.pixels[size_t(y) * screen.width];
        for (int32_t x = out.left; x < out.right; ++x) {
            const uint32_t q = row[x];
            row[x] = rgb((r * a + (q & 0xFF) * (255 - a)) / 255, (g * a + ((q >> 8) & 0xFF) * (255 - a)) / 255,
                         (b * a + ((q >> 16) & 0xFF) * (255 - a)) / 255);
        }
    }
}

}  // namespace

// ── tooltips ─────────────────────────────────────────────────────────────

// (Game 17's library: a tooltip's text set (the answer to its Autotext ask) is laid out on one line, and the
// tooltip takes the size of the text: the widest run's width and the text's height.)
void Panels::setTooltipText(Panel& p, const std::string& text) {
    const Control& tip = p.back.tooltip.front();
    p.tipShownText = text;
    int32_t width = 0, height = 0;
    if (!text.empty()) {
        const TextLayout& laid = layOut(text, tip.element.font, 0x7FFFFFFF, tip.element.font.colors[0], false);
        for (const TextRun& run : laid.runs) width = std::max(width, int32_t(std::lround(run.width)));
        height = int32_t(std::lround(laid.height));
    }
    p.tipAt = {p.tipAt.left, p.tipAt.top, p.tipAt.left + width, p.tipAt.top + height};
}

// (Game 17's library, each frame for a panel shown: the control under the pointer (the panel's
// own, as its control at the point is found: every shown, enabled panel is handed each pointer move, none taking it
// from the next) changing to another sets its rest time to 0 and looks its tooltip up: one
// with no tooltip name puts the tooltip out; otherwise Engine_Autotext is asked the text of that name (31), which, when
// the text tables hold it, becomes the tooltip's text (a name not held leaves the text as it was). The same control
// under the pointer adds the frame's seconds; none under it, after one, hides the tooltip and empties its text. While
// a control is under it, Engine_Flags is asked the tooltip's flag (30), whose answer of 1 puts every tooltip out, any
// other letting them show; the tooltip shows while its first number is below the rest time and its second above it,
// it is not put out, and the flag lets it. Coming to show, a tooltip with no size is put out; otherwise it is placed
// once, its text's left one right of the pointer and its bottom six above it, kept at least 5 from the screen's left
// and top and its far edges 7 inside the right and bottom of the screen's size the engine's handler gives, a fixed 800
// by 600 in game 17. The pointer over it puts it out. Drawn: a box from 4 left of its text and 1 above it to 2 right
// and 2 below, in its look's first color, the text in its font's first color, and a line round the box in its look's
// pressed color. Both asks are answered at once, the engine's handler handing its answer straight back to the tooltip.
// The box and the line are drawn by Krolmeister's own drawing.)
void Panels::tooltip(Surface& screen, Panel& p) {
    const Control& tip = p.back.tooltip.front();
    Control* over = p.input && host_ ? controlAt(p, pointerX_, pointerY_) : nullptr;
    if (!over && !p.tipLast.empty()) {
        p.tipOut = false;
        p.tipShown = false;
        setTooltipText(p, "");
    }
    if (over && over->name != p.tipLast) {
        p.tipSeconds = 0;
        if (over->tipText.empty()) {
            p.tipOut = true;
        } else {
            p.tipOut = false;
            std::string text;
            if (host_->panelTextAnswer({kOnShow, kAskString, "Engine_Autotext", false, 0, over->tipText}, tip.name, text)) {
                setTooltipText(p, text);
            }
        }
    } else if (over) {
        p.tipSeconds += frameSeconds_;
    }
    p.tipLast = over ? over->name : "";
    if (!over) return;
    tipsOff_ = host_->panelNumber({kOnUse, kAskText, "Engine_Flags", false, double(tip.tipWhole), ""}, tip.name) == 1;
    const bool due = tip.tipNumbers[0] < p.tipSeconds && tip.tipNumbers[1] > p.tipSeconds;
    if (!due || p.tipOut || tipsOff_) {
        p.tipShown = false;
        return;
    }
    if (!p.tipShown) {
        const int32_t w = p.tipAt.width(), h = p.tipAt.height();
        if (w == 0 || h == 0) {
            p.tipOut = true;
            return;
        }
        p.tipShown = true;
        int32_t x = std::max(5, pointerX_ + 1), y = std::max(5, pointerY_ - h - 6);
        const int32_t handlerWidth = 800, handlerHeight = 600;
        x = std::min(handlerWidth - w - 7, x);
        y = std::min(handlerHeight - h - 7, y);
        p.tipAt = {x, y, x + w, y + h};
    }
    if (p.tipAt.contains(pointerX_, pointerY_)) {
        p.tipOut = true;
        p.tipShown = false;
        return;
    }
    const Rect box{p.tipAt.left - 4, p.tipAt.top - 1, p.tipAt.right + 2, p.tipAt.bottom + 2};
    shadeBox(screen, box, tip.element.colors[0]);
    drawText(screen, p.tipShownText, tip.element.font, p.tipAt, tip.element.font.colors[0], screen.bounds());
    const uint32_t line = tip.element.colors[3];
    shadeBox(screen, {box.left, box.top, box.right + 1, box.top + 1}, line);
    shadeBox(screen, {box.left, box.bottom, box.right + 1, box.bottom + 1}, line);
    shadeBox(screen, {box.left, box.top + 1, box.left + 1, box.bottom}, line);
    shadeBox(screen, {box.right, box.top + 1, box.right + 1, box.bottom}, line);
}

// ── the pointer, presses and typing ──────────────────────────────────────

bool Panels::covers(int32_t x, int32_t y) const {
    for (const Panel& p : panels_) {
        if (p.visible() && p.input && !leftOut_.count(p.name()) && p.back.rect.contains(x, y)) return true;
    }
    return false;
}

bool Panels::pressReaches(const std::string& name) const {
    if (name.empty() || !thumbHeld_.empty() || !barHeld_.empty() || !sliderHeld_.empty()) return false;
    const Control* target = nullptr;
    for (const Panel& p : panels_) {
        for (const Control& c : p.children) {
            if (!target && c.name == name) target = &c;
        }
    }
    if (!target) return false;
    const int32_t x = (target->at.left + target->at.right) / 2, y = (target->at.top + target->at.bottom) / 2;
    const auto holds = [&](const Panel& p) {
        return p.visible() && p.input && !leftOut_.count(p.name()) && p.back.rect.contains(x, y);
    };
    // (The same walk as pointer's for a press: see there.)
    const Control* hit = nullptr;
    for (size_t i = panels_.size(); i-- > 0;) {
        const Panel& p = panels_[i];
        if (!holds(p)) continue;
        if (passDown_) {
            hit = controlAt(const_cast<Panel&>(p), x, y);
            if (hit && liveSlider_ == PanelLibrary::passesClicks && hit->kind == Kind::Slider && !hit->at.contains(x, y)) hit = nullptr;
            if (hit || p.keepsClick) break;
        } else if (topPanelTakesClick_) {
            hit = controlAt(const_cast<Panel&>(p), x, y);
            break;
        } else {
            for (const Control& c : p.children) {
                const bool inert = (c.kind == Kind::Static || c.kind == Kind::VarStatic) &&
                                   std::none_of(c.actions.begin(), c.actions.end(), [](const Action& a) { return a.cause == kOnUse; });
                if (inert && hit) continue;
                if (c.visible && c.at.contains(x, y)) hit = &c;
                if (c.kind == Kind::ListBox && c.visible && !c.parts.empty() && c.parts[0].at.contains(x, y)) hit = &c;
            }
            if (hit || !p.back.element.texture.empty()) break;
        }
    }
    return hit == target && hit->enabled;
}

Control* Panels::controlAt(Panel& p, int32_t x, int32_t y) {
    for (Control& c : p.children) {
        if (c.kind == Kind::Static || c.kind == Kind::VarStatic || !c.visible || !c.enabled) continue;
        if (c.kind == Kind::RadioGroup) {
            for (Control& b : c.parts) {
                if (b.visible && b.enabled && b.at.contains(x, y)) return &b;
            }
        } else if (c.at.contains(x, y) || (c.kind == Kind::ListBox && !c.parts.empty() && c.parts[0].at.contains(x, y)) ||
                   (c.kind == Kind::Slider && sliderThumbHolds(c, x, y))) {
            // (Games 16 to 18: a slider holds the point in its rectangle or in its thumb's,
            // which stands out of it at either end.)
            return &c;
        }
    }
    return nullptr;
}

// (Game 16's library: a panel's move test keeps the point; a panel shown and enabled whose rectangle holds it
// and that the pointer was not in marks itself in (its event 12: as the count of panels marked in leaves 0,
// Engine_Cursor the arrow, 14, as a set value); one the pointer was in that no longer holds it, or is hidden or
// disabled, marks itself out (its event 13: as the count comes back to 0, Engine_Cursor the scene's pointer, -1); then,
// unless the pointer is out of it and was before, its event 14 sends Engine_CursorHot 1 with a control of its own under
// the point that takes clicks, else 0.)
void Panels::pointerMoveTest(Panel& p, int32_t x, int32_t y) {
    p.lastX = x;
    p.lastY = y;
    const bool in = p.visible() && p.input && !leftOut_.count(p.name()) && p.back.rect.contains(x, y);
    const bool was = p.pointerIn;
    if (!in && !was) return;
    const auto entered = [this] {
        return std::count_if(panels_.begin(), panels_.end(), [](const Panel& q) { return q.pointerIn; });
    };
    if (in && !was) {
        if (entered() == 0) act({kOnUse, kCommit, "Engine_Cursor", true, 14, ""}, p.name());
        p.pointerIn = true;
    } else if (!in && was) {
        p.pointerIn = false;
        if (entered() == 0) act({kOnUse, kCommit, "Engine_Cursor", true, -1, ""}, p.name());
    }
    const Control* hit = in ? controlAt(p, x, y) : nullptr;
    act({kOnUse, kCommit, "Engine_CursorHot", true, hit ? 1.0 : 0.0, ""}, p.name());
}

bool Panels::pointer(int32_t x, int32_t y, bool pressed, bool released) {
    const bool moved = x != pointerX_ || y != pointerY_;
    pointerX_ = x;
    pointerY_ = y;
    // The topmost panel shown that holds the point, and its topmost control there. (Neither 16's rule nor 17's and
    // 18's, so reached by no title: a panel with no picture of its own and no control at the point leaves it to the
    // panels under it, down to one with a picture.)
    Panel* top = nullptr;
    Control* hit = nullptr;
    // (Games 16's, 17's and 18's libraries: a panel's control at the point is the first in its list that
    // holds the point and is shown and enabled; a text or a picture never holds one.)
    const auto controlAt = [x, y](Panel& p) -> Control* { return Panels::controlAt(p, x, y); };
    // (Game 16's library: the topmost panel shown and enabled that holds the point takes it, with a picture or
    // not.)
    for (size_t i = panels_.size(); topPanelTakesClick_ && !passDown_ && i-- > 0;) {
        Panel& p = panels_[i];
        if (!p.visible() || !p.input || leftOut_.count(p.name()) || !p.back.rect.contains(x, y)) continue;
        top = &p;
        hit = controlAt(p);
        break;
    }
    // (Games 17's and 18's libraries: a panel answers a press or a release no control of its own takes with the
    // byte after its flag (Panel::keepsClick), so the click goes on down the panels shown that hold the point, picture
    // or not, until one has a control there that takes it or one keeps it; each panel reached on the way marks a press
    // and sends its own event 1 at a release, both within it; one that keeps clicks keeps a press, and a release when
    // the press was its own.)
    std::vector<std::string> passed;
    bool kept = false;
    for (size_t i = panels_.size(); passDown_ && i-- > 0;) {
        Panel& p = panels_[i];
        if (!p.visible() || !p.input || leftOut_.count(p.name()) || !p.back.rect.contains(x, y)) continue;
        if (!top) top = &p;
        hit = controlAt(p);
        // (Game 17's library: a slider does not take a press or a release on its thumb where it stands out of
        // its rectangle, unless it is being dragged.)
        if (hit && liveSlider_ == PanelLibrary::passesClicks && (pressed || released) && sliderHeld_.empty() && hit->kind == Kind::Slider &&
            !hit->at.contains(x, y)) {
            hit = nullptr;
        }
        if (hit) {
            top = &p;
            break;
        }
        passed.push_back(p.name());
        if (p.keepsClick && (pressed || (released && pressedPanels_.count(p.name())))) {
            kept = true;
            break;
        }
    }
    for (size_t i = panels_.size(); !topPanelTakesClick_ && !passDown_ && i-- > 0;) {
        Panel& p = panels_[i];
        if (!p.visible() || !p.input || leftOut_.count(p.name()) || !p.back.rect.contains(x, y)) continue;
        if (!top) top = &p;
        for (Control& c : p.children) {
            // (A text or picture that does nothing when clicked takes no input: one over a control that does, as the
            // background of game 17's cheat menu's details over the box a scene is typed in, leaves the click to it.
            // The libraries' text control answers no point.)
            const bool inert = (c.kind == Kind::Static || c.kind == Kind::VarStatic) &&
                               std::none_of(c.actions.begin(), c.actions.end(), [](const Action& a) { return a.cause == kOnUse; });
            if (inert && hit) continue;
            if (c.visible && c.at.contains(x, y)) hit = &c;
            if (c.kind == Kind::ListBox && c.visible && !c.parts.empty() && c.parts[0].at.contains(x, y)) hit = &c;
            for (Control& b : c.parts) {
                if (c.kind == Kind::RadioGroup && c.visible && b.visible && b.at.contains(x, y)) hit = &b;
            }
        }
        if (hit || !p.back.element.texture.empty()) break;
    }
    over_ = hit ? hit->name : "";
    // (Game 16's library: a move of the mouse goes to every panel shown and enabled, from the bottom of the list to the
    // top, none taking it, so each runs its move test (see pointerMoveTest); the last Engine_CursorHot sent wins. A
    // panel whose control takes the move, here a list whose thumb is being dragged, runs no test.)
    if (cursorOverPanels_ && moved) {
        Panel* taken = nullptr;
        if (!thumbHeld_.empty()) control(thumbHeld_, &taken);
        if (!barHeld_.empty() && barDragged_) control(barHeld_, &taken);  // (a scroll bar's thumb dragged, the same)
        for (Panel& p : panels_) {
            if (&p == taken) continue;
            if (p.visible() && p.input && !leftOut_.count(p.name())) pointerMoveTest(p, x, y);
        }
    }
    // (A list's thumb, taken, follows the pointer up and down the track until the button is let go.)
    if (!thumbHeld_.empty()) {
        if (Control* list = control(thumbHeld_)) {
            const ListParts parts = listParts(*list);
            const int32_t total = int32_t(list->items.size()), room = parts.track.height() - parts.thumb.height();
            if (room > 0 && total > parts.page) scrollList(*list, int32_t(int64_t(y - thumbGrip_ - parts.track.top) * (total - parts.page) / room));
        }
        if (released) thumbHeld_.clear();
        if (released) pressed_.clear();
        return true;
    }
    // (setScrollBars: games 16's to 18's scroll bars. A bar that takes a press (see
    // barPress) has the pointer until the release, which ends the drag, sets the thumb from the place and lets the
    // arrow go; while its thumb is dragged it follows each move.)
    if (!barHeld_.empty()) {
        Control* bar = control(barHeld_);
        if (bar && barDragged_ && moved && bar->enabled && bar->barLive) barDrag(*bar, y);
        if (released) {
            barHeld_.clear();
            pressed_.clear();
            barDragged_ = false;
            if (bar) {
                bar->barHeld = 0;
                barUpdate(*bar);
            }
        }
        return true;
    }
    if (scrollBars_ != PanelLibrary::none && pressed && hit && hit->kind == Kind::ScrollBar) {
        const std::string name = hit->name;
        if (barPress(*hit, x, y)) {
            barHeld_ = name;
            pressed_ = name;
            return true;
        }
    }
    if (pressed && hit && hit->enabled && hit->kind == Kind::ListBox) {
        const ListParts parts = listParts(*hit);
        if (parts.thumb.height() > 0 && parts.thumb.contains(x, y)) {
            thumbHeld_ = hit->name;
            thumbGrip_ = y - parts.thumb.top;
            return true;
        }
    }
    // (Games 16's to 18's libraries: a slider held follows every move wherever the pointer is, the move still
    // going on to the panels' tests; a release anywhere ends the drag and sends the slider's events, as a release over
    // it does.)
    if (!sliderHeld_.empty()) {
        Control* slider = control(sliderHeld_);
        if (slider && moved) setSliderValue(*slider, sliderValueAt(*slider, sliderBase_ + x));
        if (!released) return true;
        const std::string name = sliderHeld_;
        sliderHeld_.clear();
        pressed_.clear();
        if (!slider) return true;
        fire(*slider, kOnUse, name);
        if (clickSendsControlEvent_) {
            if (Control* again = control(name)) fire(*again, sliderEvent_, name);
        }
        return true;
    }
    if (liveSlider_ != PanelLibrary::none && pressed && hit && hit->enabled && hit->kind == Kind::Slider && hit->high > hit->low && hit->at.width() > 0) {
        const std::string name = hit->name;
        const int32_t thumb = sliderThumbAt(*hit);
        if (liveSlider_ == PanelLibrary::stopsClicks) {
            // (Game 16's: a press on the thumb takes it where it was pressed; one elsewhere on the slider steps
            // the value one toward the point, and the moves after it take the value from the point's place from
            // the panel's left, the library's point being its dialog's, whose left is the panel's.)
            if (sliderThumbHolds(*hit, x, y)) {
                sliderBase_ = thumb - x;
            } else {
                Panel* in = nullptr;
                control(hit->name, &in);
                sliderBase_ = -(in ? in->back.rect.left : 0);
                if (x > hit->at.left + thumb) setSliderValue(*hit, hit->value + 1);
                else if (x < hit->at.left + thumb) setSliderValue(*hit, hit->value - 1);
            }
        } else {
            // (Games 17's and 18's: a press on it sets the value from the point and takes the thumb there; game 17's
            // press on its thumb out of its rectangle never comes here, see above.)
            setSliderValue(*hit, sliderValueAt(*hit, x - hit->at.left));
            const Control* again = control(name);
            sliderBase_ = (again ? sliderThumbAt(*again) : thumb) - x;
        }
        sliderHeld_ = name;
        pressed_ = name;
        return true;
    }
    if (pressed && hit && hit->enabled) {
        pressed_ = hit->name;
        // (Games 16 to 18: a button pressed inside it asks for the focus.)
        if (buttonBlend_ && (hit->kind == Kind::Button || hit->kind == Kind::InvButton)) takeFocus(*hit);
    }
    // (Game 16's library: a press that no control takes is taken by the topmost panel holding the point, and
    // its release there sends that panel's own event 1.)
    if (panelClickEvent_ && passDown_ && pressed) {
        pressedPanels_.clear();
        pressedPanels_.insert(passed.begin(), passed.end());
    }
    if (panelClickEvent_ && passDown_ && released) {
        const std::set<std::string> was = std::move(pressedPanels_);
        pressedPanels_.clear();
        const std::string taker = hit ? hit->name : std::string();
        bool sent = false;
        for (const std::string& name : passed) {
            if (!was.count(name)) continue;
            if (Panel* p = panel(name)) {
                fire(*p, kOnClick);
                sent = true;
            }
        }
        // (The panels' own events may have changed the controls: the one at the point is looked up again, a radio
        // button among its group's parts.)
        if (sent && hit) {
            hit = nullptr;
            for (Panel& p : panels_) {
                for (Control& c : p.children) {
                    if (!hit && c.name == taker) hit = &c;
                    for (Control& b : c.parts) {
                        if (!hit && c.kind == Kind::RadioGroup && b.name == taker) hit = &b;
                    }
                }
            }
        }
    }
    if (panelClickEvent_ && !passDown_ && pressed) pressedPanel_ = top && !hit ? top->name() : std::string();
    if (panelClickEvent_ && !passDown_ && released) {
        const std::string was = pressedPanel_;
        pressedPanel_.clear();
        if (top && !hit && !was.empty() && was == top->name()) {
            fire(*top, kOnClick);
            pressed_.clear();
            return true;
        }
    }
    if (released) {
        if (hit && hit->enabled && pressed_ == hit->name) {
            switch (hit->kind) {
                case Kind::CheckBox:
                    hit->checked = !hit->checked;
                    break;
                case Kind::RadioButton:
                    // (Game 18: a release on it clears its group, then checks it.)
                    setRadioChecked(*hit, true);
                    break;
                case Kind::Slider:
                    if (hit->high > hit->low && hit->at.width() > 0) {
                        hit->value = hit->low + int32_t(int64_t(x - hit->at.left) * (hit->high - hit->low) / hit->at.width());
                    }
                    break;
                case Kind::EditBox:
                    takeFocus(*hit);
                    break;
                case Kind::ListBox: {
                    // (As game 18's interface library: an arrow turns a line, the track above or below the thumb a page
                    // less one; a line clicked is chosen, which the list tells as a change of its chosen line.)
                    const ListParts parts = listParts(*hit);
                    const int32_t total = int32_t(hit->items.size());
                    if (parts.up.contains(x, y)) { scrollList(*hit, hit->firstLine - 1); pressed_.clear(); return true; }
                    if (parts.down.contains(x, y)) { scrollList(*hit, hit->firstLine + 1); pressed_.clear(); return true; }
                    if (parts.track.contains(x, y)) {
                        if (parts.thumb.height() > 0 && y < parts.thumb.top) scrollList(*hit, hit->firstLine - (parts.page - 1));
                        else if (parts.thumb.height() > 0 && y >= parts.thumb.bottom) scrollList(*hit, hit->firstLine + (parts.page - 1));
                        pressed_.clear();
                        return true;
                    }
                    takeFocus(*hit);
                    if (!parts.text.contains(x, y)) break;
                    const size_t line = size_t(std::max(0, hit->firstLine + (y - parts.text.top) / parts.line));
                    if (line < size_t(total) && hit->selected != hit->items[line]) {
                        hit->selected = hit->items[line];
                        const std::string name = hit->name;
                        fire(*hit, kOnSelect, name);
                        hit = control(name);
                        if (!hit) { pressed_.clear(); return true; }
                    }
                    break;
                }
                default:
                    break;
            }
            const std::string name = hit->name;
            const Kind kind = hit->kind;
            const bool box = kind == Kind::CheckBox, checked = hit->checked;
            fire(*hit, kOnUse, name);
            if (box) {
                if (Control* again = control(name)) fire(*again, checked ? kOnCheck : kOnUncheck, name);
            }
            // (Game 17's library: a button sends its event 1 on a release inside it while pressed, a check
            // box its event 3, a slider its event 7 as its drag ends. Game 18's library the same; game 16's the same
            // but for the slider, which sends 1.)
            if ((buttonClickEvent_ && kind == Kind::Button) || (clickSendsControlEvent_ && (kind == Kind::CheckBox || kind == Kind::Slider))) {
                if (Control* again = control(name)) fire(*again, kind == Kind::Button ? kOnClick : kind == Kind::CheckBox ? kOnChecked : sliderEvent_, name);
            }
        }
        pressed_.clear();
    }
    // (Games 17 and 18: no panel keeps a click by itself unless its byte says so; a click no control took is
    // the scene's, the game's message filter handing it on to the window's own handlers.)
    if (passDown_) return hit != nullptr || kept;
    return top != nullptr;
}

// (Games 16's to 18's libraries: the value at a place along the slider is its low end plus the place times
// the slider's span over its width (taken to single precision), plus a half, cut toward zero; the thumb's middle sits
// at the value less the low end, times the width, over the span, cut.)
int32_t Panels::sliderValueAt(const Control& c, int32_t along) {
    const int32_t width = std::max(c.at.width(), 1);
    const float perPixel = float(double(c.high - c.low) / double(width));
    return int32_t(double(perPixel) * double(along) + (double(c.low) + 0.5));
}

int32_t Panels::sliderThumbAt(const Control& c) {
    if (c.high <= c.low) return 0;
    return int32_t(double(c.value - c.low) * double(c.at.width()) / double(c.high - c.low));
}

// (The thumb's rectangle is the slider's, its own picture's width wide, its middle at sliderThumbAt.)
bool Panels::sliderThumbHolds(const Control& c, int32_t x, int32_t y) {
    const int32_t w = c.source2.width();
    const int32_t left = c.at.left + sliderThumbAt(c) - w / 2;
    return w > 0 && x >= left && x < left + w && y >= c.at.top && y < c.at.bottom;
}

// (The value is held within the slider's ends; a change sends the slider's event 6.)
void Panels::setSliderValue(Control& c, int32_t value) {
    value = std::min(std::max(value, c.low), c.high);
    if (value == c.value) return;
    c.value = value;
    const std::string name = c.name;
    fire(c, kOnValue, name);
}

bool Panels::press(const std::string& name) {
    Panel* in = nullptr;
    Control* c = control(name, &in);
    if (!c || !in || !in->visible() || !in->input || !c->visible || !c->enabled) return false;
    if (buttonBlend_ && (c->kind == Kind::Button || c->kind == Kind::InvButton)) takeFocus(*c);  // (as pointer)
    if (c->kind == Kind::CheckBox) c->checked = !c->checked;
    if (c->kind == Kind::RadioButton) setRadioChecked(*c, true);  // (as a release on it: see handlePointer)
    const Kind kind = c->kind;
    const bool box = kind == Kind::CheckBox, checked = c->checked;
    fire(*c, kOnUse, name);
    if (box) {
        if (Control* again = control(name)) fire(*again, checked ? kOnCheck : kOnUncheck, name);
    }
    if ((buttonClickEvent_ && kind == Kind::Button) || (clickSendsControlEvent_ && kind == Kind::CheckBox)) {
        if (Control* again = control(name)) fire(*again, kind == Kind::Button ? kOnClick : kOnChecked, name);
    }
    return true;
}

void Panels::takeFocus(const Control& c) {
    // (A scroll bar takes the focus as a button does, taking no keys: games 16's to 18's bars answer none.)
    if (c.kind == Kind::Button || c.kind == Kind::InvButton || c.kind == Kind::ScrollBar) {
        buttonFocus_ = c.name;
        focus_.clear();
    } else {
        focus_ = c.name;
        buttonFocus_.clear();
    }
}

void Panels::type(const std::string& text) {
    if (Control* c = focus_.empty() ? nullptr : control(focus_)) c->text += text;
}

void Panels::typeKey(uint8_t c) {
    Panel* in = nullptr;
    Control* box = focus_.empty() ? nullptr : control(focus_, &in);
    if (!box || !in || !in->visible() || !box->visible || !box->enabled) return;
    const std::string name = box->name;
    if (c == 13) {
        fire(*box, kOnEnter, name);
        return;
    }
    if (c == 8) {
        if (box->text.empty()) return;
        box->text.pop_back();
    } else {
        box->text += char(c);
    }
    fire(*box, kOnUse, name);
}

}  // namespace krol::game::ndui
