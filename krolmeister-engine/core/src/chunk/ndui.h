// Part of the Krolmeister Project (2019-2026).
// The interface panels of game 16: the bars, the inventory, the conversation box, the save
// and load boxes and the rest are described in the game's data as panels of controls (NDUI chunks), which the
// original's own interface library reads and draws. This file reads them as that library does and emulates its
// behavior: panels shown and hidden by count, their controls laid out in rows, actions sent from one control to
// another or to the engine ("Engine_..." names), and controls that ask the engine for what they show.
#pragma once

#include <array>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "../game/data.h"
#include "../game/gfx.h"
#include "../game/typefaces.h"
#include "features.h"

namespace krol::game::ndui {

// What a control does when something happens to it: the event it answers ("cause"), what it does ("type") and to
// whom ("victim": a panel, a control or the engine), with a number and a text.
struct Action {
    int32_t cause = -1;
    uint32_t type = 0;
    std::string victim;
    bool context = false;
    double value = 0;
    std::string text;
};

// The causes and the types of action used in the game's panels (the library's own numbers).
enum Cause : int32_t {
    kOnUse = -1,      // the control's own event: a click, a change, a choice
    // (Game 16: 0 is a panel's own event sent after its layout. In game 17's library, 1
    // is a button's click, 3 a check box's change and 7 a slider's; in game 16's, 1 is also a panel's own click.)
    kAfterLayout = 0,
    kOnClick = 1,
    kOnChecked = 3,
    kOnValue = 6,     // (games 16's to 18's libraries) a slider's value changed by the player
    kOnSlid = 7,
    kOnCheck = 4,     // a check box becoming checked, and (5) cleared: game 18's cheat page gives and takes so
    kOnUncheck = 5,
    kOnEnter = 8,     // an edit box's Enter
    kOnOpen = 10,     // a list's double click
    kOnSelect = 11,   // a list's chosen line changed
    kOnScroll = 15,   // a scroll bar moved
    kOnShow = 16,
    kOnHide = 17,
    kOnDraw = 18,     // asked each time the control is drawn: what it shows comes from the victim (the libraries' load
                      // event; game 17's and 18's text asks by name are taken at the load, see Panels::askLoadText)
    // (Game 17: a panel enabled fires its own event 19, disabled 20. Game 17's empty panel
    // ShowCellPhone enables its bar button on 19 and disables it, hiding the phone, on 20.)
    kOnEnable = 19,
    kOnDisable = 20,
};
// (Their meanings as games 17 and 18's receivers take them: 11 adds a text, 12 sets a text, 13 sets a
// value, 30 asks a value and 31 a text.)
enum ActionType : uint32_t {
    kShow = 1,
    kHide = 2,
    kToggle = 3,
    kEnable = 8,
    kDisable = 9,
    kToggleEnabled = 10,  // (games 16's to 18's controls) enabled if disabled, else disabled
    kSetRange = 5,  // (games 16's to 18's scroll bars) its range set from 0 to the number given
    kMoveBack = 15,  // (game 18's scroll bar) its place moved back by the number given
    kScroll = 11,  // a panel scrolled; on a text, the text given added to it (add text)
    kClearList = 6,  // (games 17's and 18's lists) every line removed
    kSet = 12,      // a text or a choice given to the victim (or, when drawn, a number asked of it) (set text)
    kCommit = 13,   // a value given to the victim, to act on (set value)
    kPicture = 14,  // (games 16's to 18's texts) its picture named anew, the named one asked of its maker again
    kAskText = 30,  // when drawn: a value (or a text) asked of the victim (get value)
    kAskString = 31,  // a text asked of the victim (get text)
    // (Game 18's controls: 50 begins a flash, for the number given of turns, 0 or less endless;
    // 51 ends it. See Panels::flashStep.)
    kBeginFlash = 50,
    kEndFlash = 51,
};

// How a part is drawn: a picture's area, colors by state (normal, disabled, pointed at, pressed) given as alpha,
// red, green, blue, and the text's face, alignment and colors.
struct Font {
    std::string name;
    bool upper = false;
    uint32_t alignX = 0, alignY = 0;  // the library's numbers: across 0 left, 1 right, 2 center;
                                      // down 2 middle, 3 top, 4 bottom
    bool wrap = false;
    std::array<uint32_t, 4> colors{};
};
struct Element {
    std::string texture;
    Rect source;
    std::array<uint32_t, 4> colors{};
    Font font;
    // (Games 17 and 18: a byte after the font. In their libraries, a control's first look's byte is whether
    // its text is drawn with a shadow (see Panels::setTextShadow); the other looks' is read and not used.)
    uint8_t tail = 0;
};

enum class Kind : uint32_t {
    Button = 1,
    Static = 2,
    Slider = 3,
    RadioGroup = 5,
    RadioButton = 6,
    EditBox = 7,
    ListBox = 8,
    ScrollBar = 9,
    CheckBox = 10,
    InvButton = 12,
    VarStatic = 14,
    Tooltip = 15,  // (game 17: a panel's tooltip, written after its picture)
};

struct Control {
    Kind kind = Kind::Static;
    std::string name, text;
    uint32_t state = 0;  // as written: 1 starts disabled, 2 starts hidden
    Rect rect;           // within its panel
    std::vector<Action> actions;
    Element element;
    // Their own parts, by kind:
    std::string texture2, texture3;  // a button's (or check box's, radio button's, slider's) second
                                     // picture; a slider's third
    Rect source2, source3;
    int32_t pressedX = 0, pressedY = 0;
    int32_t low = 0, high = 0, value = 0;  // a slider
    bool checked = false;
    std::string group;                 // a radio button's
    std::string selected;              // a radio group's or a list's chosen one
    std::vector<Control> parts;        // a radio group's buttons; a list's scroll bar
    std::string tipText;               // (game 17) the name of the control's tooltip text ("TTIP01"), after its text
    std::vector<Control> tooltip;      // (game 17) a panel's tooltip, kept with its picture
    // (Game 17) a panel tooltip's two numbers as written (10 and 1 in those seen) and its whole number (2349 in those
    // seen; three of game 17's four write 1 and 10). In game 17's library, a control's tooltip shows while the
    // seconds the pointer has rested on that control lie between the first number and the second, and the whole number
    // is a game flag asked of Engine_Flags each time, every tooltip put out while it is set (see Panels::tooltip).
    double tipNumbers[2] = {0, 0};
    int16_t tipWhole = 0;
    std::vector<Element> more;         // a scroll bar's other parts; a list's look for the chosen line
    std::vector<std::string> items;    // a list's lines
    int32_t firstLine = 0;             // a list's first line showing (the engine's own scrolling)
    std::array<uint32_t, 3> editColors{};
    uint32_t number = 0, number2 = 0;  // a scroll bar's, an edit box's and a list's further numbers
    int16_t invItem = -1, invCount = -4;
    uint32_t invKind = 0, invScene = 0;
    uint32_t var[2] = {0, 0};
    // As it is now:
    bool visible = true, enabled = true;
    Rect at;  // where it is on the screen
    // (Games 16 to 18) a button's picture and text colors as blended so far (alpha, red, green, blue), see
    // Panels::setButtonBlend. (An inventory button's first text, drawn before its item: see drawControl.)
    std::array<double, 4> pictureShown{}, textShown{}, secondShown{}, firstTextShown{};
    bool blendBegun = false;
    // (Game 18) its flash, as its library keeps it: the turns left (0 none) and whether the turn is on its way to the
    // pointed-at look (else back to the normal one). See Panels::flashStep.
    int32_t flashTurns = 0;
    bool flashToOver = true;
    bool flashing() const { return flashTurns > 0; }
    // (Games 16 to 18) a scroll bar of its own, as its library keeps it: its place in value, its range from low to high
    // (made 0 to 1), its page its number; whether its thumb shows (there is more than a page), the thumb's top and
    // bottom from the bar's top, the arrow held (1 the up one, 2 the down one; 3 and 4 once it has stepped again) and
    // the seconds of the clock it last stepped at. See Panels::barUpdate.
    bool barLive = false;
    int32_t thumbTop = 0, thumbBottom = 0;
    int barHeld = 0;
    double barHeldAt = 0;
    // Its four looks' colors as blended so far (track, up arrow, down arrow, thumb), as a button's (blendBegun).
    std::array<std::array<double, 4>, 4> barShown{};
};

struct Panel {
    uint32_t objectKind = 0;  // 0 a panel, 11 one that scrolls, 13 the inventory's
    uint32_t mode = 0;        // as written: 0 shown, 1 shown without input, 2 hidden
    uint32_t flow = 0;        // 0 controls where they are, 1 in rows from the left, 2 in rows from the right
    uint32_t layoutKind = 0;
    int32_t spacing = 0, rowGap = 0;
    Rect margins;
    uint32_t color = 0;
    bool flag = false;
    // (Games 17 and 18: the byte after the flag. In their libraries, whether a press on the panel that no
    // control of its own takes, and its release there, are kept from the panels and the scene under it; see
    // Panels::pointer.)
    bool keepsClick = false;
    Control back;  // its own picture and the actions on its showing and hiding
    std::vector<Control> children;
    std::string scrollBar;
    uint32_t scrollStep = 0;
    // As it is now:
    int shown = 0;
    bool input = true;
    int32_t scrolled = 0;
    // (Game 16's library, see Panels::pointerMoveTest) whether the pointer is in it, and the last point it was given
    // ((-1, -1) until it is given one, as the dialog is made).
    bool pointerIn = false;
    int32_t lastX = -1, lastY = -1;
    // (Game 17: its tooltip as the library keeps it, see Panels::tooltip) the control under the pointer last time,
    // the seconds it has been there, whether the tooltip is put out until another control comes under the pointer,
    // whether it shows, its text, and where its text stands (on the screen; its size the text's).
    std::string tipLast;
    double tipSeconds = 0;
    bool tipOut = false, tipShown = false;
    std::string tipShownText;
    Rect tipAt;
    const std::string& name() const { return back.name; }
    bool visible() const { return shown > 0; }
};

// Reads one NDUI chunk: a panel, or one control made to be copied (kept in templates).
struct Library {
    std::vector<Panel> panels;
    std::map<std::string, Control> templates;
    // (Games 17 and 18's panels: a byte more after the panel's flag, before its own picture (Panel::keepsClick), the
    // library's description version being 7.2.5.0 in both games.)
    bool byteAfterFlag = false;
};
void readObject(const Bytes& chunk, Library& into);

// What the panels need from the engine.
class Host {
public:
    virtual ~Host() = default;
    virtual std::shared_ptr<const Surface> panelPicture(const std::string& name) = 0;
    virtual const Typefaces& panelFaces() const = 0;
    // One of the game's numbered text colors (as <cN> in a text names it), for a state.
    virtual bool panelColor(uint32_t number, size_t state, uint32_t& color) const = 0;
    // A typeface of the game's font list by its name: the face's kind for Typefaces and its height.
    virtual bool panelFont(const std::string& name, std::string& kind, double& height) const = 0;
    // A typeface of the game's font list by its number (as <fN> and <bN> in a text name it): its kind and height.
    virtual bool panelFontNumber(uint32_t number, std::string& kind, double& height) const {
        (void)number, (void)kind, (void)height;
        return false;
    }
    // An action sent to the engine ("Engine_..."), from the control named.
    virtual void panelAction(const Action& action, const std::string& sender) = 0;
    // What a control drawn asks of the engine: a text, or a number.
    virtual std::string panelText(const Action& action, const std::string& sender) = 0;
    virtual double panelNumber(const Action& action, const std::string& sender) = 0;
    virtual void log(const std::string& line) = 0;
    // A picture of the engine's own (a texture the library asks of the engine's handler of that name) asked for again.
    virtual void panelPictureAsked(const std::string& name) { (void)name; }
    // (Game 17) A text asked of an engine handler that answers only when it has one (Engine_Autotext's 31: the text
    // of that name in the game's text tables, set on the sender); false when no answer comes.
    virtual bool panelTextAnswer(const Action& action, const std::string& sender, std::string& text) {
        (void)action, (void)sender, (void)text;
        return false;
    }
};

class Panels {
public:
    // Reads the panels the main interface file names, and the files those name in turn.
    void load(const std::function<Bytes(const std::string&)>& file, const std::string& main, Host& host);
    // Whether the panels are game 17's (see Library::byteAfterFlag); set before load.
    void setByteAfterFlag(bool on) { byteAfterFlag_ = on; }
    // Whether clicks are offered as game 16's library offers them (see pointer); set before load.
    void setTopPanelTakesClick(bool on) { topPanelTakesClick_ = on; }
    // Whose library sets the marked text: stopsClicks (games 16 and 17) or passesClicksScaledFonts (the runs laid out
    // as those games' libraries lay them out, game 18's adding <b>), or none (one color for the whole text). Set before
    // load.
    void setMarkup(PanelLibrary version) { markup_ = version; }
    // Whether a button's colors blend toward its state's as games 16's to 18's library blends them (each frame closing
    // 1 - rate^(30 x the frame's seconds) of the gap: 0.8 for its picture, at once while pressed, 0.7 for its text),
    // pressed while held and moved by its pressed offsets; set before load.
    void setButtonBlend(bool on) { buttonBlend_ = on; }
    // Whose library's text shadow a control's text takes (the library's own text draw: the text drawn first one
    // point right and one down in black at the text color's alpha): stopsClicks (game 16: a text, a check box and a
    // radio button always, no other), passesClicks (games 17 and 18: a text, a button, a check box, a radio button and
    // an edit box when the byte after its look's font is set, see Element::tail), or none. Set before drawing.
    void setTextShadow(PanelLibrary version) { textShadow_ = version; }
    // Whether a click also sends the control's own event as games 16's to 18's libraries do (a check box its event 3, a
    // slider, as its drag ends, the event given: 7 in games 17 and 18, 1 in game 16); set before load.
    void setClickSendsControlEvent(bool on, Cause slider = kOnSlid) {
        clickSendsControlEvent_ = on;
        sliderEvent_ = slider;
    }
    // Whether a button's event 1 is its click (on a release inside it while pressed, or its key), never sent as its
    // panel is made ready, as games 16's to 18's libraries do; set before load.
    void setButtonClickEvent(bool on) { buttonClickEvent_ = on; }
    // Whether a press no control takes is the topmost panel's there, its release sending the panel's own event 1, as
    // game 16's library does; set before load.
    void setPanelClickEvent(bool on) { panelClickEvent_ = on; }
    // Whether a click goes down the panels shown that hold the point until one has a control there that takes it, no
    // panel stopping it by its picture or its rectangle, each panel passed sending its own event 1 (with
    // setPanelClickEvent) at a release within it after a press within it, as games 17's and 18's libraries do; set
    // before load. (It overrides setTopPanelTakesClick for the choice of the control.)
    void setPassDown(bool on) { passDown_ = on; }
    // Whether the library itself sets the engine's pointer as the mouse moves over its panels, as game 16's does: the
    // arrow (Engine_Cursor 14) as it enters the first, the scene's (-1) as it leaves the last, and Engine_CursorHot lit
    // while a control that takes clicks is under it; set before load.
    void setCursorOverPanels(bool on) { cursorOverPanels_ = on; }
    // Whether a slider is live while held, as games 16's to 18's libraries make it: the value follows every move of
    // the pointer wherever it is, and a release anywhere ends the drag with the slider's events. The game's library:
    // stopsClicks (a press on the thumb takes it, one elsewhere on the slider steps the value one toward the point);
    // passesClicks (a press on the slider's rectangle sets the value from the point and takes it; one on the thumb
    // where it stands out of the rectangle is not taken); passesClicksScaledFonts (as passesClicks, the thumb's whole
    // rectangle taking the press too); none (the value set on a release over it). Set before load.
    void setLiveSlider(PanelLibrary form) { liveSlider_ = form; }
    // Whose library makes an action whose flag byte (Action::context) is clear afresh, with the value and the text the
    // sender's own handler gives for the event in place of the stored ones: stopsClicks (game 16's, with its inventory
    // panel) or passesClicks (games 17's and 18's); none hands every action over as stored. Set before load.
    void setSenderValues(PanelLibrary version) { senderValues_ = version; }
    // Whether a font written with no wrapping keeps a raw LF on its line, only the <n> mark starting a new one, as game
    // 16's library lays its text out; set before load.
    void setLfOnLine(bool on) { lfOnLine_ = on; }
    // Whether a panel's showing is counted, its hide taking it away only at zero (as game 16's library and the
    // panels of no library), or a show and a hide simply set it shown or hidden, each telling its controls again (as
    // games 17's and 18's libraries do); set before load.
    void setShowCounted(bool on) { showCounted_ = on; }
    // Whose library a list's actions follow: stopsClicks (game 16's: setting a text empties it, whatever the text) or
    // passesClicks (games 17's and 18's: action 6 empties it); either way 13 chooses the line of the number given.
    // none: neither. Set before load.
    void setListActions(PanelLibrary version) { listActions_ = version; }
    // Whose library's control actions are taken beside show, hide and enable: stopsClicks (games 16's and 17's: 10
    // turns the control's enabling over) or passesClicksScaledFonts (game 18's: that, and 50 and 51 begin and end a
    // flash); none neither. Set before load.
    void setControlActions(PanelLibrary version) { controlActions_ = version; }
    // Whose library's scroll bars and scrolling panels are taken: any library (games 16's to 18's: a bar of its own
    // with arrows, track and thumb, telling its place on its event 15; a scrolling panel moved by its action 13 to the
    // place rounded to its step, giving its bar the range of its rows after each layout, and the wheel; see
    // Panels::barUpdate and Panels::scrollTo), or none neither. Set before load.
    void setScrollBars(PanelLibrary version) { scrollBars_ = version; }
    // The game's clock, in milliseconds, as the panels are next drawn (for the blending).
    void setClock(uint32_t ms) { clockMs_ = ms; }
    // Whether the library refuses a text for a mark it does not know (its SetText then keeps the text as the source
    // and shows only the runs laid out before that mark).
    bool refuses(const std::string& text) const;
    bool loaded() const { return !panels_.empty(); }

    // An action as a control or a record sends it (the type, the victim, the number and the text).
    void act(const Action& action, const std::string& sender);
    Panel* panel(const std::string& name);
    Control* control(const std::string& name, Panel** in = nullptr);

    // Draws the panels shown, in the order they were read.
    void draw(Surface& screen);
    // The pointer: true if it is over a panel shown (which then takes it; with setPassDown, only when a control takes
    // it). Pressed is whether the button is down.
    bool pointer(int32_t x, int32_t y, bool pressed, bool released);
    // Whether a panel shown holds the point (a click there is the interface's, not the game's).
    bool covers(int32_t x, int32_t y) const;
    // Whether a press at the middle of the named control would reach that control now, walking the panels shown as
    // pointer walks them for a press (none while a list's thumb, a scroll bar or a slider is held).
    bool pressReaches(const std::string& name) const;
    // A click on a control by its name, as the pointer's on it would be (the modern view's controls stand for the
    // bar's buttons); false if it does not show or take clicks now.
    bool press(const std::string& name);
    // Panels neither drawn nor touched, though shown and filled as ever: the modern view draws their words itself.
    void leaveOut(std::set<std::string> names) { leftOut_ = std::move(names); }
    // The text typed into the edit box that has the keys, if any.
    void type(const std::string& text);
    // The edit box that has the keys ("" if none), and a key typed into it: a character, 8 to rub one out (each a
    // change, told to the box's own actions), or 13 for Enter (told to its Enter actions).
    const std::string& focus() const { return focus_; }
    void typeKey(uint8_t c);
    // Fills a radio group with copies of a control made to be copied, one for each text, named after it with "#" and
    // the number (the conversation's replies).
    void setChoices(const std::string& group, const std::string& made, const std::vector<std::string>& texts);
    void setText(const std::string& control, const std::string& text);
    // A marked text laid out and drawn as the library lays out a control's text (see layOut), in a font (a font named
    // "#N" being the game's typeface of number N), broken to a width, as a picture with see-through ground just tall
    // enough for it; an empty picture if no run is laid out (a text refused at its start) or the font
    // unknown. Needs the markup set.
    Surface typeset(const std::string& text, const Font& font, int32_t width, uint32_t color);
    // A copy of a control made to be copied, under a name of its own, put last among a panel's controls (as a record
    // makes one: the library's CreateObject); false if there is no such control or panel. Destroy takes it away.
    bool create(const std::string& name, const std::string& made, const std::string& panel);
    void destroy(const std::string& name);
    // (Games 17 and 18) Every control's text asked again by the name its data writes, as the library's load event
    // asks it (see askLoadText); the engine calls it when its text tables have grown, as the original's look switch
    // reads the look's text file and then loads the look's interface anew.
    void askLoadTexts();

    std::vector<Panel>& all() { return panels_; }
    const std::vector<Panel>& all() const { return panels_; }
    // The panels put back as given (as they stood once read, say), with nothing pointed at, pressed or typed into.
    void putBack(const std::vector<Panel>& panels) {
        panels_ = panels;
        over_.clear();
        pressed_.clear();
        focus_.clear();
        buttonFocus_.clear();
        barHeld_.clear();
        barDragged_ = false;
    }
    const std::map<std::string, Control>& templates() const { return templates_; }

private:
    bool byteAfterFlag_ = false;
    bool topPanelTakesClick_ = false;
    PanelLibrary markup_ = PanelLibrary::none;
    bool buttonBlend_ = false, clickSendsControlEvent_ = false, buttonClickEvent_ = false;
    PanelLibrary textShadow_ = PanelLibrary::none;  // (setTextShadow)
    bool shadowPass_ = false;  // (drawText draws a shadow: every run in black at the tint's alpha)
    bool shadowed(const Control& c) const;
    void drawShadow(Surface& screen, const std::string& text, const Font& font, const Rect& in, uint32_t tint, const Rect& clip);
    Cause sliderEvent_ = kOnSlid;
    bool panelClickEvent_ = false;
    bool passDown_ = false;
    bool cursorOverPanels_ = false;  // (setCursorOverPanels)
    // (setCursorOverPanels) one panel's move test at a point, as game 16's library runs it on a move and on the panel's
    // showing, hiding, enabling and disabling, at the last point it was given ((-1, -1) before any); no panel is moved
    // here, so a panel's move runs none.
    void pointerMoveTest(Panel& p, int32_t x, int32_t y);
    void retestPointerMove(Panel& p) {
        if (cursorOverPanels_) pointerMoveTest(p, p.lastX, p.lastY);
    }
    // A panel's control at a point, as games 16's to 18's libraries find it: the first in its list that holds the point
    // and is shown and enabled, a text or a picture never.
    static Control* controlAt(Panel& p, int32_t x, int32_t y);
    std::set<std::string> pressedPanels_;  // (setPassDown) the panels a press no control took was within
    PanelLibrary senderValues_ = PanelLibrary::none;
    bool lfOnLine_ = false;
    bool showCounted_ = true;  // (setShowCounted)
    PanelLibrary listActions_ = PanelLibrary::none;
    PanelLibrary controlActions_ = PanelLibrary::none;  // (setControlActions)
    // (Game 18) a control's flash stepped as it is drawn, before its colors blend: whether it shows pointed at now.
    bool flashStep(Control& c) const;
    std::string pressedPanel_;
    uint32_t clockMs_ = 0, drawnMs_ = 0;
    double frameSeconds_ = 0;  // since the panels were last drawn
    uint32_t blend(std::array<double, 4>& shown, bool begun, uint32_t target, double rate) const;
    // Marked text laid out as the library lays it out: runs on lines, each with its own face, color, alignment and
    // underline, placed within a box of the width given (from its left and its top). Refused, it has no runs.
    struct TextRun {
        std::string text, kind;
        double height = 0, line = 0;  // the face's height and the height of one of its lines
        uint32_t color = 0;
        int align = -1;
        bool underline = false;
        double x = 0, y = 0, width = 0;
    };
    struct TextLayout {
        std::vector<TextRun> runs;
        double height = 0;
        bool refused = false;
    };
    const TextLayout& layOut(const std::string& text, const Font& font, int32_t width, uint32_t color, bool wrap) const;
    mutable std::map<std::string, TextLayout> layouts_;  // (laid out once for each text, face, width and color)
    // (Game 16's library: a font keeps the height of the last text it laid out in full; a refused text is
    // placed down its box by that, 0 for a font never laid out.) By the font's place in its control.
    std::map<const Font*, double> laidHeight_;
    void show(Panel& p, bool on);
    void clearList(Control& c);
    void fire(Panel& p, int32_t cause);
    void fire(Control& c, int32_t cause, const std::string& sender, bool panelOwn = false);
    // (setSenderValues) the value and the text the sender's own handler gives for an event.
    void senderValue(const Control& c, int32_t cause, bool panelOwn, const std::string& sender, double& value, std::string& text) const;
    // (tie: with setScrollBars, a scrolling panel shown then gives its bar its range, as the library's layout does.)
    void layout(Panel& p, bool tie = true);
public:
    void relayout(Panel& p) { layout(p); }
    // (Game 18's library: SetFontSize gives each font marked to scale its new height and makes it afresh, then
    // the dialogs shown are laid out again.) The laid-out texts are forgotten, and the panels shown laid out again.
    void fontsChanged() {
        layouts_.clear();
        laidHeight_.clear();
        for (Panel& p : panels_) {
            if (p.shown) layout(p);
        }
    }
private:
    // (setScrollBars) Games 16's to 18's scroll bars, as their libraries keep them: the parts (the arrows each its
    // picture's height at the ends, the track between, the thumb), the place held within the range, the thumb set from
    // the place (the bar's event 15 told), a press, the thumb's drag, an arrow held as each draw steps it, and a place
    // moved by a number.
    struct BarParts {
        Rect up, down, track, thumb;
    };
    BarParts barParts(const Control& c) const;
    void barCap(Control& c);
    void barUpdate(Control& c);
    bool barPress(Control& c, int32_t x, int32_t y);
    void barDrag(Control& c, int32_t y);
    void barStep(Control& c);
    void barScroll(Control& c, int32_t by);
    // A scrolling panel's action 13: its scroll the value rounded to its step, and the bar told when another sent it.
    void scrollTo(Panel& p, double value, const std::string& sender);
    PanelLibrary scrollBars_ = PanelLibrary::none;
    std::string barHeld_;   // the bar pressed (its arrow held or its thumb dragged) until the release
    bool barDragged_ = false;
    int32_t barGrip_ = 0;   // where on the thumb it was taken
    bool wholeOnly_ = false;  // (drawElement) a picture drawn only when wholly within the clip, as a scrolling panel's
    // A control's (and its parts') stored text asks of its load event taken; whether any text was set.
    bool askLoadText(Control& c);
    void drawControl(Surface& screen, const Panel& p, Control& c);
    Rect boxOf(const Control& c, const Rect& at) const;
    // (Games 16's to 18's libraries: a radio button checked first clears every radio button of its
    // group on its panel, itself too; unchecked, only itself.)
    void setRadioChecked(Control& b, bool on);
    // (mirrored: the source laid right to left over the area, as the library's sprite with a negative width draws it.)
    void drawElement(Surface& screen, const std::string& texture, const Rect& source, const Rect& to, uint32_t color, const Rect& clip,
                     bool mirrored = false);
    void drawText(Surface& screen, const std::string& text, const Font& font, const Rect& in, uint32_t color, const Rect& clip, size_t state = 0);
    int stateOf(const Panel& p, const Control& c) const;
    // A control's height: as written, or, where written as nothing, the height its text takes at its width.
    int32_t heightOf(const Control& c);
    // A list's parts, as the interface library lays them out: its line height, the box its lines are written in, how
    // many lines a page holds, and its scroll bar's arrows, track and thumb (the thumb empty when all lines show).
    struct ListParts {
        int32_t line = 16, page = 1;
        Rect choose, text, up, down, track, thumb;
    };
    ListParts listParts(const Control& c) const;
    void scrollList(Control& c, int32_t to);

public:
    // (As game 18's interface library: the list with the keys (the one last clicked) takes Up, Down, Page Up, Page
    // Down, Home and End, which move its chosen line and bring it into view, and Enter or Space, which open it; the
    // wheel turns the list under the pointer by the lines given. Each answers whether a list took it.)
    bool listKey(int code);
    bool wheel(int32_t lines);
    // (setScrollBars: as games 16's to 18's libraries) the wheel's notches (more than zero turned away) taken by the
    // topmost scrolling panel shown, taking input, that holds the pointer: its bar moved back by the notches times its
    // step. Whether one took it.
    bool wheelTurned(int32_t notches);

private:

    Host* host_ = nullptr;
    std::vector<Panel> panels_;
    std::map<std::string, Control> templates_;
    std::string over_, pressed_, focus_;  // the control pointed at, the one pressed, the edit box with the keys
    // (Games 16 to 18, as their library: a button takes the focus when pressed, until another control takes it; the
    // edit box or list with the keys then loses them, and a button's focus goes when one of those takes the keys.)
    std::string buttonFocus_;
    void takeFocus(const Control& c);
    int32_t pointerX_ = -1, pointerY_ = -1;
    std::string thumbHeld_;          // a list whose scroll bar's thumb is being dragged
    int32_t thumbGrip_ = 0;          // where on the thumb it was taken
    PanelLibrary liveSlider_ = PanelLibrary::none;  // (setLiveSlider)
    std::string sliderHeld_;         // a slider being dragged
    int32_t sliderBase_ = 0;         // added to the pointer's x for the place along the slider its value is taken from
    // (Games 16's to 18's libraries) A slider's value from a place along it (from its left), and the value
    // set, sending the slider's event 6 when it changes.
    static int32_t sliderValueAt(const Control& c, int32_t along);
    static int32_t sliderThumbAt(const Control& c);
    // Whether the slider's thumb (its own width, centered on sliderThumbAt, the slider's height) holds the point.
    static bool sliderThumbHolds(const Control& c, int32_t x, int32_t y);
    void setSliderValue(Control& c, int32_t value);
    std::set<std::string> leftOut_;
    // (Game 17) A panel's tooltip, its control kept with the panel's picture: looked up, timed and drawn each time
    // the panels are drawn, as game 17's library does (see the definition); tipsOff_ is the answer to the tooltip's
    // flag, one for every panel as in the library.
    void tooltip(Surface& screen, Panel& p);
    void setTooltipText(Panel& p, const std::string& text);
    bool tipsOff_ = false;
};

}  // namespace krol::game::ndui
