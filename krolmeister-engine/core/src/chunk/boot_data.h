// Part of the Krolmeister Project (2019-2026).

// What a game's boot data gives the chunk engine (BootData) and the pieces it is made of.
#pragma once

#include <array>
#include <bitset>
#include <ctime>
#include <deque>
#include <initializer_list>
#include <map>
#include <set>
#include <random>

#include "../game/audio.h"
#include "ndui.h"
#include "outline.h"
#include "exelogic.h"
#include "../game/resources.h"
#include "phone.h"
#include "../game/program_box.h"
#include "text.h"
#include "../game/typefaces.h"
#include "../game/awards.h"

#include "engine_types.h"

namespace krol::game {

// One thing a record wants drawn in the viewport this frame.
struct Drawable {
    int32_t z = 0;
    std::shared_ptr<const Surface> surface;
    Rect source;
    int32_t x = 0, y = 0;  // viewport coordinates
    // Laid on by adding light, each pixel's color scaled by its alpha and by this (0 to 255), as the original's
    // additive drawing; -1 (most) drawn over in the usual way.
    int32_t added = -1;
    // Order among those of one layer: the record that drew it (set by Engine::draw, in the order records draw), then
    // its place among that record's own parts.
    uint32_t group = 0;
    int32_t sub = 0;
    // Drawn from the scene's own picture as it is shown (source in its coordinates), in place of a surface: games 11's
    // and 12's idle clip puts the background back under its rectangle before the character.
    bool background = false;
    // Whether drawing it turns main rendering on (see Engine::render). (Games 10 to 12: a conversation line's first
    // picture, drawn before its film runs, does not.)
    bool turnsRenderingOn = true;
};

// An inventory item as the boot file describes it.
struct ItemInfo {
    std::string name;
    uint16_t keep = 0;       // what happens after use: 0 used up, 1 stays in hand, 2 goes
                             // back, 3 opens a close-up scene
    uint16_t scene = kNoScene;  // the close-up scene, for kind 3
    uint16_t frame = 0;      // (game 15) the frame the close-up scene opens at
    int16_t index = -1;      // (games 17 and 18) the table index of a kind-4 item (game 17: -4 for none)
    Rect iconAsWritten;      // (game 17) the icon's rectangle as the inventory file writes it (see syncInventoryButtons)
    Rect icon;               // in the icons picture
    Rect litIcon;            // (games 2 to 14) the icon as the pointer over it in the inventory shows it
    // What is said when a place wants this item and the player is not holding it: up to three remarks, of
    // which one is picked each time. A remark's words are in the game's text table under the sound's name;
    // the words kept here are used if they are not.
    std::array<std::string, 3> cannotSounds, cannotTexts;
    // (Games 2 to 8) each remark's sound description's own volume, which it is played at.
    std::array<uint16_t, 3> cannotVolumes{100, 100, 100};
    // (Games 7 to 9) the close-up's continue-sound word, put into the scene change that opens it.
    bool viewKeepsSound = true;
};

// A button on the bar under the viewport.
struct BarButton {
    uint32_t id = 0;         // 0 menu, 1 inventory, 2 notebook, 3 phone, 4 help
    std::string image;       // the picture holding its looks
    std::array<Rect, 4> look;  // as it rests, with the pointer over it, pressed, switched off
    Rect area;               // on screen
    Rect news;               // its look when there is something new behind it; empty if it has none
    // What is said when it is clicked while switched off: up to three remarks, played the way its own
    // click sound is played.
    std::array<std::string, 3> remark;
    std::string clickSound;  // its click sound, played the same way (channel and volume)
    uint16_t remarkChannel = 0;
    uint32_t remarkVolume = 100;
};

// One character the player can play (game 15), as the boot file lists them: the slot, the name of
// the character's interface, the name of its default look (whose boot file holds the bar and panels) and a number.
struct PlayerLook {
    uint8_t slot = 0;
    std::string character;  // (game 17) the character's own name ("Nancy", "Bess", "Tutor")
    std::string name, defaultLook;
    uint16_t id = 0;
    // (game 17) The scenes the default look's boot file (its PUIH) runs as the character is taken on and left, and
    // its text file, whose texts the switch to it adds to the game's text tables.
    std::string onBecome, onLeave, textFile;
    bool bootFile = false, head = false;  // (game 17) whether its boot file is there, and has its PUIH
};

// The layouts of the boot's INV chunk copied whole, by what its items hold (the package's inventoryChunkForm, or
// told by the item size).
enum class InventoryLayout : uint8_t {
    none = 0,                    // the chunk is not copied whole
    noRemarks = 1,               // items of 38 bytes: a name of 20, after use and an icon; no remarks
    twoRemarks = 2,              // items of 270: a lit icon and two remarks with their sound descriptions
    oneRemark = 3,               // items of 191: a lit icon and one remark with its sound description
    oneRemarkWithCloseUp = 7,    // items of 195: one remark, and a close-up scene opened from the item
    threeRemarksWithCloseUp = 9  // items of 365: a close-up scene and three remarks, each with a sound's name
};

// What the boot file says about the game as a whole.
struct BootData {
    std::string title;
    Bytes mapChunk;  // (game 1) the MAP chunk whole, 494 bytes, read where used (see Engine::openMap)
    Bytes globSound, okSound;  // (game 1) the GLOB and BUOK chunks' sound descriptions, which the map plays
    // (Game V01) the boot summary's key color index (its word at 440) and screen color index (442).
    uint8_t keyColorIndex = 1, screenColorIndex = 0;
    // (Game 6) the TABL chunk whole: the puzzle table the table-index records work on (see records_flags.cpp).
    Bytes puzzleTable;
    // (Games 3 and 6) the RCPR and RCLB chunks whole: the raycast maze's views, colors and texture names, and its
    // builder's light switch and themes (see RaycastPuzzle).
    Bytes raycastView, raycastThemes;
    SceneChange firstScene;
    uint16_t firstPalette = 0;  // (game V01) the new game's index into its first scene's palette list
    std::string commonPalette;  // (game V01) the palette file whose first 32 entries the screens share
    // (Game V01) the CLOK chunk whole (694 bytes), read where used (see Engine::tickClock); the frame's clock and
    // map buttons, the summary's rectangles at 326 and 310 (both edges inside); the objects' picture's see-through
    // palette index, the summary's word at 440. (Game 2: its own CLOK form (774 bytes), its clock button at 350 and the
    // button's lit look in the objects' picture at 494.) (Games 3 to 9: game 2's CLOK form, longer from game 5 on, its
    // button and lit look the summary's rectangles 32 before the inventory box's and 112 after it; see clickClock.)
    Bytes clockChunk;
    Rect clockButton, mapButton, clockButtonLit;
    // (Games 5 to 9) CLOK's byte at 775: the clock neither sounds nor is drawn.
    bool clockAbsent = false;
    int32_t objectsKeyIndex = -1;
    SceneChange moreScene;  // where the menu's "more" pages begin; kNoScene if the game has none
    std::string studioAddress;  // (game 15) the studio's web address, from the boot summary
                                // (see Engine::openStudioPage)
    uint32_t startMinutes = 0;        // player clock at the start, minutes after midnight
    uint32_t minuteLengthMs = 20000;  // real time per minute of player clock
    uint16_t lateNightHour = 0;
    int16_t lateNightFlag = kNoFlag;
    // Game 10's summary (the earlier form of games 10 and 11, without the late-night hour and flag): games 10 and 11
    // differ by this alone.
    bool noLateNightSummary = false;
    // (game 14's summary has, in their place, the value counting the days, the flag set at the day's
    // end, the hour it ends and the hour the player wakes.)
    uint8_t dayValue = 0;
    int16_t endOfDayFlag = kNoFlag;
    uint16_t endOfDayHour = 0, wakeHour = 0;
    // (The summary of that form goes with conditions of kind 13 that test a value of the table, not a timer.)
    bool valueConditions = false;
    // Game 15's fonts have two letters more (^ and @).
    bool fontsWithAt = false;
    std::vector<PlayerLook> players;  // the characters to play, when the game has more than one (empty otherwise)
    Rect viewport;                    // on screen
    Rect textbox;
    // The pop-ups the later games write text in, drawn over the bar (games 10 and 11 on; the conversation's and the
    // longer captions'): the picture and its part, where it goes, where the text goes in it, and the slider's
    // thumb picture and track.
    struct TextBox {
        std::string image;
        Rect source, place, text, thumbSource, track, trackSource;
        // (Game 13) the thumb's four pictures by the bar's state: normal, hovered, pressed,
        // dragged; and the bar's state as its description gives it (4: neither track nor thumb drawn).
        std::array<Rect, 4> thumbStates{};
        int32_t barState = 0;
        // (Game 13) the description's words at its 170th and 174th bytes: the hovered and the
        // pressed pictures are taken only when these are set.
        bool hoverWord = false, pressWord = false;
        bool slider = false;
    };
    TextBox conversationBox, captionBox;
    Rect frameDest;                   // where the bar's picture goes, when the boot data says (empty: see render)
    std::vector<Rect> entryMarks;     // (games 8 and 9) the list entry marks' sources in the objects' picture (MARK)
    // (Games 10 to 15) the text box description's pens: for the conversation's layout
    // the top at its 32nd byte, the room kept at the bottom at its 34th, the left at its 36th and the room kept at the
    // right at its 38th; for a caption's layout the top at its 72nd byte and the left at its 76th.
    int32_t conversationTop = 15, conversationBottomRoom = 10, conversationLeft = 10, conversationRightRoom = 3;
    int32_t captionTop = 12, captionLeft = 4;
    // (Games 13 to 15) a caption's layout's x limit: its page's right (64th byte) less the
    // room kept at the right (78th).
    int32_t captionPageRight = 577, captionRightRoom = 3;
    // (Games 10 to 12) the description's shown rows (its 4th and 12th bytes, top
    // and bottom, edges in), the page's top (20th byte), its right and bottom limits (24th, 28th: the writer's x limit
    // is the right less the room at 38, the bottom only an error check), and the conversation's normal and lit fonts
    // (words at 84 and 86).
    int32_t shownTop = 0, shownBottom = 80, pageTop = 0, pageRight = 577, pageBottom = 1000;
    size_t normalFont = 8, litFont = 9;
    // (Game 10) the size of the framed text box's own surface (type 74): across, the
    // description's 12th-byte number less its 4th, plus one; down, its 48th less its 40th, plus one.
    int32_t framedWidth = 0, framedHeight = 0;
    // (Games 12 and 13) the boot summary's rectangle of the task bar raised (its bytes 342
    // on), on the screen.
    Rect raisedTaskBar;
    uint16_t horizontalEdge = 0;      // width of the turn-left/right zones
    uint16_t verticalEdge = 0;
    uint32_t slowMoveMs = 200;
    // (Games 10 to 12) the second turning time: 66 unless the summary's byte before the two times asks for its own.
    // (Games 1 and 2, game V01) the same second time, the fast one in milliseconds (the Ctrl and arrow keys' step).
    // In those engines, 77 here turns the edge pointers the other way (17 at the left, 16 at the right).
    // (Games 6 to 9: both times are the scene's own, its summary's, unless the boot
    // summary's byte before its two times is set; see Engine::loadScene. 77 there turns its edge
    // pointers the other way.)
    int16_t fastMoveWord = 66;
    bool ownMoveTimes = false;  // the boot summary's byte before its two turning times is set
    // (Games 2 to 9, games 2 to 6) the boot's SPEC chunk: the special effect's fade steps, the ms between them
    // and the cross-fade's steps (3, 50 and 3 in games 3 to 6, the step 25 ms in game 2, as their boots give them).
    uint8_t fadeSteps = 3, crossFadeSteps = 3;
    uint16_t fadeStepMs = 50;
    // (Game 1) the boot's HINT chunk: the hints a new game starts with at each
    // difficulty (15 each in game 1).
    std::array<uint8_t, 3> hintsAtStart{};
    // (Games 1 and 2) the summary's byte at 505 (game 2: 563): not 0, a conversation's film is timed by the clock
    // even when its line is spoken (0 in both games' data; see BranchingConversation::stepClock).
    bool convoFilmByClock = false;
    // (Games 1 to 18) the makers' figures: their font, and where on the screen they start, as the summary gives them.
    int16_t figuresFont = 0, figuresX = 0, figuresY = 0;
    // (Game V01, game 1) the three summary words its version box's last line is written with (see buildLineText).
    std::array<int16_t, 3> versionNumbers{};
    uint16_t dayStartMinutes = 0, dayEndMinutes = 0;
    std::array<uint16_t, 10> timerDurations{};
    std::string frameImage;
    Rect captionArea;                 // where captions are shown, on screen
    std::vector<BarButton> buttons;
    std::vector<ItemInfo> items;
    std::string itemIcons;            // picture holding every item's icon
    std::string cannotSound, cannotText;  // the general "that does not work"
    // (Games 10 and 11: the first volume word of that sound's description, the one a disabled
    // item's own remark plays at.)
    uint16_t cannotVolume = 100;
    // (Games 1 to 9) which layout of the INV chunk was read (none where the chunk is read by its fields).
    InventoryLayout inventoryForm = InventoryLayout::none;
    // (Games 3 to 9) the INV head's word at 264: how long, in ms, a wanted item's remark's words stay up; 0 for the
    // other layouts.
    uint16_t remarkWordsMs = 0;
    // (Games 1 to 9) the inventory box on the frame: its place (the summary's), the slider's
    // source in the OB0 picture, middle and top range (the INV head's), the curtains' seven frames (left and right
    // source each), the left curtain's place and the right one's right and bottom, the curtains' step time, an empty
    // slot's source in the icons picture, and the sounds of taking an item, putting one back and the curtains.
    struct FrameInventory {
        bool read = false;
        Rect box, sliderSource, emptySource;
        int16_t sliderMiddle = 0, sliderLeast = 0, sliderMost = 0, stepMs = 0;
        // (Game V01: ten frames, the curtains drawn at every one, the open ones too; games 1 to 9 seven.)
        std::array<std::pair<Rect, Rect>, 10> curtains{};
        size_t curtainFrames = 7;
        // (Game V01) six pieces of the objects' picture drawn over the slots: each its source and its place.
        std::array<std::pair<Rect, Rect>, 6> overlays{};
        size_t overlayCount = 0;
        int32_t sliderReach = 2;  // how far beside the slider a click still takes it (game V01: 5)
        int32_t leftX = 0, leftY = 0, rightRight = 0, rightBottom = 0;
        struct Sound { std::string name; int channel = -1; uint32_t volume = 100; };
        Sound take, putBack, curtain;
    } frameInventory;
    // (Game V01; TBOX's 518-byte form, game 1's too) the text box on the frame: a page its
    // words are written on, of which a window is shown at the summary's text box rectangle, with a slider's thumb
    // beside it and fourteen pieces of the objects' picture over its edges. Every rectangle here is as the game hands
    // it to its copying, which leaves out the right column and the bottom row. See Engine::writeFrameTextBox.
    struct FrameTextBox {
        bool read = false;
        Rect place;                    // on the screen (the summary's text box rectangle)
        Rect thumbSource, window, page;  // the thumb in the objects' picture; the window's and the page's sizes
        int32_t thumbMiddle = 0, trackTop = 0, trackBottom = 0;  // the thumb's middle across, its top's range
        int32_t penTop = 0, bottomRoom = 0, left = 0, rightRoom = 0;  // the writing's first row, margins
        std::array<std::pair<Rect, Rect>, 14> ornaments{};  // each its source and its place
        int32_t color = 0;    // the color the writing begins in
        size_t indent = 0;    // the spaces <t> adds
        float pageShare = 0;  // a page step's share of the window (the TBOX word at 516, a hundredth each)
        // (Games 1 and 2) the font the writing begins in (game 1 TBOX 510; game 2 514), and the color the page is
        // filled with first (game 1 black; game 2 the three bytes at 522). Game 2 writes a second page in its lit font
        // (516) on the three bytes at 525, whose reply under the pointer is shown over the first (-1: none).
        int32_t font = -1, litFont = -1;
        std::array<uint8_t, 3> fill{}, litFill{};
        // (Games 1 and 2) the font the other records' writer begins in (TBOX 510 in both; see writeFramePlainText).
        int32_t plainFont = -1;
    } frameTextBox;
    // The inventory pop-up: its picture, where it goes, and its item slots (screen positions).
    std::string inventoryImage;
    Rect inventorySource, inventoryArea;
    std::vector<Rect> inventorySlots;
    // (Game 15: the pop-up description's byte at 1280: an item coming in while the pop-up is
    // up goes last in the row, else first.)
    bool inventoryAddLast = false;
    // A button of a pop-up's own, as its description gives it: the value it stands for, its four looks in the pop-up's
    // picture (normal, hovered, pressed, off), its place on the screen, its words for the hovered look and
    // the pointer's lit look, its press time and its click sound.
    struct PopupButton {
        int32_t value = 0;
        std::array<Rect, 4> look{};
        Rect area;
        bool hoverLook = false, pointerLook = false;
        uint32_t delayMs = 0;
        std::string sound;
        int channel = 0;
        uint32_t volume = 100;
    };
    // (Games 10 and 11) the inventory pop-up's own controls, from the same chunk:
    // its close button, up to six tab buttons (each choosing the items shown by its value), the tabs' labels in the
    // pop-up's picture with the place where the chosen tab's is drawn, the slider that pages the items sixteen at
    // a time (as the text pop-ups' slider), and two bytes: an item coming in while the pop-up is up goes last (else
    // first), and taking an item into the hand closes the pop-up.
    struct InventoryControls {
        bool read = false, closeRead = false;
        PopupButton close;
        std::vector<PopupButton> tabs;
        std::vector<Rect> labels;  // one per tab, in the tabs' order
        Rect labelPlace;
        TextBox slider;
        bool addLastWhileOpen = false, takeCloses = true;
    } inventoryControls;
    // Pointer shapes. Each kind has two pictures, plain and "over something"; the kinds
    // for the game's own purposes come first, then one per inventory item.
    struct PointerShape {
        Rect source;
        int32_t hotX = 0, hotY = 0;
    };
    std::vector<PointerShape> pointerShapes;  // two per kind (game V01 and game 1: four,
                                              // game 2: five, see pointerLooks)
    size_t pointerKinds = 0;                   // kinds before the items begin
    size_t pointerLooks = 2;                   // looks a kind has (game V01, games 1 and 2: plain,
                                               // lit, turning, moving on)
    Rect pointerViewRows;                        // (game V01) the pointer table's rectangle
                                               // of the view's rows, edges in
    Rect frameMenu, frameHelp;             // (game V01, games 1 to 9) the frame's menu and help buttons
    Rect frameMenuDown, frameHelpDown;         // (games 1 to 9) their pressed looks in the objects' picture
    Rect frameMenuLit, frameHelpLit;           // (games 2 to 9) their lit looks in the objects' picture
    std::string pointerImage, itemPointerImage;
    // (The earlier form's last 20 bytes, game 12: the viewport's rectangle, its bottom row kept as
    // the table gives it (edges in), then the place a conversation's start moves the pointer to; see pointerHold.)
    int32_t talkPointerBottom = 0;
    int32_t talkPointerX = 0, talkPointerY = 0;
    bool talkPointerRead = false;
    // The game's menu: nine buttons, each with a place and pictures for pressed, disabled and lit.
    struct MenuScreen {
        std::string image;
        Rect source;
        std::array<Rect, 9> place, down, disabled, lit;
        // (Games V01 and 1) the 16-bit form: places and pressed looks only; a click shows the pressed look, plays its
        // sound and acts after the press time (see tickScreen).
        bool pressedOnly = false;
    } menu;
    // A sound a screen plays: the menu's music, the credits' music.
    struct ScreenSound {
        std::string name;
        uint16_t channel = 0;
        uint32_t loops = 0, volume = 100;
    };
    ScreenSound menuSound;
    // (Games 1 to 15) Ctrl+V's version box: the summary's three title lines, the font it is written in and how long it
    // stays, in ms (each game's summary words, see the boot); after a win, the quotes' font and the quotes, three lines
    // each, from the boot's QUOT chunk.
    std::array<std::string, 3> versionTitles;
    uint16_t versionFont = 0, quoteFont = 0;
    uint32_t versionMs = 0;
    std::vector<std::array<std::string, 3>> quotes;
    // The credits: a tall picture of names moving up through a window over a background.
    struct CreditsScreen {
        std::string image, textImage;
        std::string textKey;  // (game 14: the names are a text of the game's own, not a picture)
        std::vector<std::string> textImages;  // (game V01: seven pictures of names, passing one after another)
        Rect source, textSource, window;
        Rect windowFromZero;  // (game V01) the window's size again, from zero: the part of a picture shown at most
        uint16_t stepMs = 20, stepPixels = 1;
        ScreenSound sound;
    } credits;
    // The game's set-up page: a slider for each kind of sound, two checkboxes, and Done.
    struct SetupScreen {
        std::string image;
        Rect source, done, doneDown, doneLit, knob, tick;
        std::array<Rect, 3> track;  // voice, music, effects
        std::array<Rect, 4> box;    // closed captioning, auto move (game V01: captions, interlaced video,
                                    // the player's speech, the characters' speech; games 1 and 2: captions,
                                    // the player's speech, the characters' speech)
        size_t boxes = 2;
        // Where each slider's knob runs: the height of its middle, and its middle's leftmost and rightmost place.
        struct Run { int32_t middleY = 0, left = 0, right = 0; };
        std::array<Run, 3> run;
        // A sound of each kind, to hear the loudness by: in games 3 to 15 played from the page's opening until it is
        // left (games 1 and 2 and game V01: when a slider is let go).
        std::array<ScreenSound, 3> trial;
        // (Game 15) The button that opens the look page: its place, pressed and lit looks.
        Rect look, lookDown, lookLit;
        // (Games 10 to 13: the SET form's part after the trial sounds) The brightness
        // part, shown only when the gamma is in force (see Engine::gammaInForce): a label (a part of the page's picture
        // and its place), a button that sets the middle value (its picture, four looks, place, press time and sound),
        // and a slider (its picture, the knob's four looks, the track's part of the picture and its place, and whether
        // the knob is drawn keyed). Rectangles as the original's control classes keep them, their
        // right and bottom inside.
        struct Gamma {
            bool read = false;
            Rect labelSource, labelPlace;
            std::string buttonImage;
            std::array<Rect, 4> buttonLook;
            Rect buttonPlace;
            uint32_t buttonPressMs = 0;
            ScreenSound buttonSound;
            std::string sliderImage;
            std::array<Rect, 4> knobLook;
            Rect trackSource, trackPlace;
            bool knobKeyed = false;
        } gamma;
    } setup;
    // (Game 15: the boot's LDSN chunk) The look page: its background and overlay pictures, the
    // two buttons' pressed and lit looks (in the overlay) and places (OK, Cancel), the rows the looks are listed in,
    // and the two fonts their titles are written in (the chosen one's second).
    struct LookPage {
        bool read = false;
        std::string background, overlay;
        std::array<Rect, 2> down, lit, place;
        std::array<Rect, 9> rows;
        uint16_t font = 0, chosenFont = 0;
        uint16_t pressMs = 0;
    } lookPage;
    // The notebook's pop-up: a journal and a list of tasks, on two tabs.
    struct Notebook {
        struct Object {
            std::array<Rect, 4> look;  // as it rests, with the pointer over it, pressed or chosen, switched off
            Rect place, track;         // on screen
        };
        std::string image;
        uint16_t prepScene = kNoScene;  // the first of the scenes whose records build the lists
        uint16_t font = 0;              // the font the lists are written in
        Rect source, place, window, headingPlace, emptyBox, tickedBox;
        Object close, slider;
        std::array<Object, 2> tab;
        // (Games 10 to 15) the close button and the tabs as pop-up buttons: the close
        // button there when the header's word says so, a tab when its own word does.
        bool closeRead = false;
        // (Games 13 to 15) the colors the journal's and the task list's text surfaces
        // are filled with before the text is written; the list is then put in the window whole (see tickNotebook).
        bool listColorsRead = false;
        std::array<uint32_t, 2> listColor{};
        PopupButton closeButton;
        std::array<bool, 2> tabThere{};
        std::array<PopupButton, 2> tabButton;
        std::array<Rect, 2> heading;
        ScreenSound click;
        std::array<std::string, 3> done, notYet;  // lines said when a task is ticked, or cannot be yet
        // Above the junior level, when this is set, the list of tasks is this one text alone.
        bool tasksAboveJunior = false;
        std::string aboveJuniorText;
    } notebook;
    // The game's Load & Save screen.
    struct LoadSaveScreen {
        struct Button {
            std::array<Rect, 4> look;  // as it rests, pressed, lit, switched off
            Rect place;
        };
        std::string image, nextPagesImage, buttonsImage, savedImage;  // nextPagesImage: behind every page but the first
        std::array<Button, 5> button;  // save, list up, list down, load, cancel
        std::array<Rect, 9> row;       // where the saved games' names are written; the first page leaves out the first
        Rect nameRow;                  // where a name is typed
        uint16_t font = 0;             // for the saved games' names
        uint16_t typingFont = 0;       // for the name being typed
        int16_t textX = 0, textY = 0;  // where a name is written in its row: from the left edge, and its
                                       // foot from the bottom edge
        Rect typingMark;               // the mark after the name being typed, in the typing font's picture
        uint16_t blinkMs = 300;        // how long the typing mark shows, and how long it is away
        // (Games 1 and 2) The screen of seven fixed slots: each with a save button (0 to 6), a load button (7 to 13)
        // and a row its name is typed in (14 to 20); then Done (21). Pressed, lit and switched-off looks are pieces of
        // the screen's own picture (game 1 has the pressed looks only). While a slot's name is typed its load button
        // is a Cancel button, with looks of its own.
        bool slots = false;
        std::string slotFile;                     // the slots' saved games are kept under this name and their number
        size_t nameLength = 22;                   // the most letters a slot's name takes (game V01: 13)
        bool blinks = true;                       // whether the typing mark blinks (game V01: steady)
        Rect source;                              // the picture's part shown
        std::array<Rect, 22> slotPlace, slotDown, slotLit, slotOff;
        uint16_t litFont = 0, offFont = 0;        // a row under the pointer, and a row switched off (game 2)
        std::array<Rect, 7> cancelLook, cancelPlace;
        Rect cancelDown, cancelLit;
        std::array<Bytes, 5> slotSounds;          // the boot's sound descriptions loaded on channels 20 to 24
        // (Games 3 to 7) The same screen in the later units: its sounds the boot's on channels 20 (save, load, typing)
        // and 23 (rows, Done); after a save the notice picture (`savedImage`, the part `savedSource`) for two seconds.
        // Games 2 to 7: a slot holding no game shows `emptyName` (games 2 to 6 the original's text, from the package;
        // game 7 its chunk's). Games 6 and 7 ask before replacing and loading; game 7 saves a slot named `emptyName`
        // under `unnamedName` and its number, takes Enter as the typed slot's save, and names of 32 letters.
        bool slotsWithNotice = false, slotAsks = false, enterSaves = false;
        std::string emptyName, unnamedName;
        Rect savedSource;
    } loadSave;
    // A question with Yes, No and Cancel, asked before something would be lost. There are three:
    // save before leaving, replace a saved game, and give up the game in play.
    struct QueryDialog {
        std::string image;
        Rect source;
        std::array<Rect, 3> place, lit, down;  // yes, no, cancel
    };
    std::array<QueryDialog, 3> query;
    // The game's help page, with its one button.
    struct HelpScreen {
        std::string image;
        Rect source, done, doneDown, doneLit;
    } help;
    // (Games 1 and 2) How long a button of the help page or the save screen shows pressed before it acts (BSUM).
    uint16_t pressMs = 0;
    // (Games 3 to 9) How long the frame's menu or help button shows pressed before it acts (BSUM; see framePress).
    uint16_t framePressMs = 0;
    std::string conversationTexts;
    std::string autotext;
    std::string fontFile = "font";  // where the typefaces are described
    std::string panelMain;  // (game 16) the interface panels' main file
    std::string firstPlayer;    // (game 17) the character played as the game begins, by name
    std::string inventoryFile;  // (game 17) the inventory's file, named in the summary
    // (game 18) The parts of the game's world (its ENVS): by the code a scene's summary names, the scene run on
    // a stream of its own as the main scene comes into that part and the one run as it leaves it. Their music is
    // in musicPlaces, by the same code.
    struct Environment {
        std::string code, display, enterScene, exitScene;  // (code: as written)
    };
    std::map<std::string, Environment> environments;
    // (game 16) The look's files that build the journal and the task list (its boot file's PUIH), and the task
    // list's sounds (its TSKL): of a task ticked off, and of one that cannot be yet.
    std::string journalPrep, tasklistPrep;
    struct PickedSound {
        std::vector<std::string> names;
        uint16_t channel = 0, volume = 100;
    };
    PickedSound taskDoneSound, taskNotYetSound;
    std::string flagsFile;          // the file listing the game's flags, where the game has one
    // Things the player has an amount of (money, fuel), in the games that have them.
    struct Resource {
        uint16_t start = 0;      // what a new game begins with
        uint16_t most = 0;       // (game 14) the most it may hold; 0 where the data gives no most
        std::string image;       // the picture its own art is in
        Rect source;             // that art
        uint16_t font = 0, decimals = 0, channel = 0, volume = 100;
        std::array<std::string, 6> sounds;
    };
    std::vector<Resource> resources;
    // Game 14's camera (the boot data's UICM): the viewfinder's picture and its part, how many pictures the
    // roll holds, the value of the game's table that counts them (255: none), the shutter's sounds, and the subjects
    // that count as photographed: each in a scene, its place in the scene's picture, the flag that says it is in a
    // picture, and a flag to set besides.
    struct Camera {
        std::string image;
        Rect view;
        uint16_t most = 0;
        uint8_t countValue = 255;
        std::vector<std::string> shutter;
        uint16_t shutterChannel = 0, shutterVolume = 100;
        uint32_t shutterLoops = 1;
        struct Subject {
            uint16_t scene = 0;
            Rect area;
            int16_t taken = -1, label = -1;
            uint8_t value = 0;
        };
        std::vector<Subject> subjects;
        bool built = false;
    } camera;
    // The scenes that hold each character's possible replies and goodbyes as records, in the games
    // that keep them in their data; the conversation record names the character by number.
    std::vector<uint16_t> replyScenes, goodbyeScenes;
    // In the games with a music table: for each part of the game's world, by its short name in lower
    // case, the pieces of music that may play there. A scene then names a part where others name a sound.
    std::map<std::string, std::vector<std::string>> musicPlaces;
    // (Games 13 and 14) The picture files (Cal files) the boot file's PCAL chunk has loaded beforehand, at most 30;
    // a conversation's sheet may name only these.
    std::vector<std::string> preloadedCals;
    // The bar's help button, and the button that only shows the money (-1: the bar has none).
    uint32_t helpButton = 4;
    int32_t purseButton = -1;
};

}  // namespace krol::game
