// Part of the Krolmeister Project (2019-2026).

// The cell phone: a pop-up with a keypad, a directory of people to call, and
// pages from the web with a search list and e-mail. Most of the games have one, so it is a
// class of its own, shared by every game that does (DD-013).
//
// What is built emulates the behavior of game 11:
// digits are typed on the keypad, a number starting with 1 wants
// eleven digits and any other seven, and when enough are in the call is placed.
// A number in the directory leads to that person's scene; any other gets the
// "dial again" voice.
#pragma once

#include <array>
#include <string>
#include <vector>

#include "../game/data.h"
#include "../game/gfx.h"
#include "../testaids/query.h"

namespace krol::game {

class Engine;

class Phone {
public:
    static constexpr size_t kDigits = 11;
    static constexpr uint8_t kEndOfNumber = 10;  // ends a number shorter than eleven digits

    struct Contact {
        std::array<uint8_t, kDigits> digits{};
        std::string name;
        uint16_t scene = 0;   // where a call to this number leads
        uint16_t tag = 0;     // the entry's first number: 10 listed, 11 never, else a flag that
                              // lists it (see Phone::listed)
        // The entry's last six bytes: a word passed with the call's change of scene, and a flag set to a value as the
        // call connects (-1: none), in game 11.
        uint16_t sceneWord = 0;
        int16_t flag = -1, value = 0;
    };

    // Reads the phone's layout from the boot data's chunk. viewport: where the game's view is on screen.
    // withoutFontText: game 10's form of the chunk, game 11's less two words, every field from its 2499th byte on 8
    // bytes earlier.
    void load(const Bytes& chunk, const Rect& viewport, bool withoutFontText = false);
    // Whether the chunk is of the earlier form (game 10's with withoutFontText, else game 11's): its fixed part, then
    // the count of first numbers its last word gives, each entry 41 bytes, and nothing after.
    static bool isKeypadForm(const Bytes& chunk, bool withoutFontText);
    // The same for the phone with a camera, first met in game 13 (camera_phone.cpp).
    // False, with nothing kept, if the chunk is not of that form.
    bool loadCameraPhone(const Bytes& chunk, const Rect& viewport);
    bool isCameraPhone() const { return cameraPhone_; }
    // Whether the game has a phone this class can show.
    bool available() const { return !image_.empty(); }
    // Where the pop-up stands on screen, as its description gives it (its first place).
    const Rect& place() const { return place_; }

    // Adds a number to the phone's table, or changes the entry with the same digits. Kept in order of name.
    // (A person may have several entries: the number as dialed in different ways.)
    void addContact(const Contact& contact);
    const std::vector<Contact>& contacts() const { return contacts_; }
    // Something new on the phone: 1 a number, 2 a message, 4 a link. Each lasts until its list is looked at.
    uint8_t news() const { return news_; }
    void setNews(uint8_t news) { news_ = news; }
    // A low battery and no signal, as the later games' records set them (shown by game 13's phone, camera_phone.cpp;
    // kept in saved games).
    bool batteryLow() const { return batteryLow_; }
    bool noSignal() const { return noSignal_; }
    void setBatteryLow(bool low) { batteryLow_ = low; }
    void setNoSignal(bool none) { noSignal_ = none; }
    void setContacts(std::vector<Contact> contacts) { contacts_ = std::move(contacts); }
    // Puts the table back to the entries the game's data starts it with.
    void resetContacts();
    // For a new game: the later phone's first message and link, and no pictures.
    void resetCameraPhone();
    // Copies the runtime game state (contacts, news, battery, pictures, links, mail) from other
    // to this, leaving this phone's UI layout (loaded from boot data) unchanged.
    void takeStateFrom(const Phone& other);

    // The later phone's subjects for its camera: the scene, the area in the scene's picture, the flag taking it
    // sets, the flag sending it sets, and the row of the directory it must be sent to.
    struct Subject {
        int16_t scene = -1;
        Rect area;  // in the scene's picture
        int16_t takenFlag = -1, sentFlag = -1, sendTo = 0;
    };
    const std::vector<Subject>& subjects() const { return subjects_; }
    size_t mostPictures() const { return mostPictures_; }

    // The later phone's pictures, as taken with its camera: the picture, the marked subjects it shows (their
    // numbers in the game's table), and whether it has been sent.
    struct Picture {
        std::shared_ptr<const Surface> image;
        std::vector<int16_t> subjects;
        bool sent = false;
    };
    const std::vector<Picture>& pictures() const { return pictures_; }
    void setPictures(std::vector<Picture> pictures) {
        pictures_ = std::move(pictures);
        shownPicture_ = pictures_.empty() ? 0 : pictures_.size() - 1;
    }

    // A page the player has found a link to (the key of the link's text), and a message received
    // (the keys of its heading and of its text). Both are added by the game's records.
    // As in the original, each carries an event flag that is set when it is opened (-1: none), and a
    // link carries the number of its page in the table of pages (-1: not known, from an older save).
    // (Games 10 and 11: a message is marked once it has been opened while the phone's second setting was off; see
    // Phone::tickOnline.)
    struct Mail {
        std::string heading, body;
        int16_t flag = -1;
        bool opened = false;
    };
    void addLink(const std::string& key, int32_t page, int16_t flag);
    // rewrite: a message already there has its words and flag written afresh and its mark cleared (games 10 and 11,
    // game 10); otherwise it is left as it is.
    void addMail(const std::string& heading, const std::string& body, int16_t flag, bool rewrite = false);
    // The opened marks beside mail(), for a saved game.
    void setMailOpened(const std::vector<bool>& opened) {
        for (size_t i = 0; i < mail_.size() && i < opened.size(); ++i) mail_[i].opened = opened[i];
    }
    const std::vector<int32_t>& linkPages() const { return linkPage_; }
    const std::vector<int16_t>& linkFlags() const { return linkFlag_; }
    void setLinkInfo(std::vector<int32_t> pages, std::vector<int16_t> flags) {
        linkPage_ = std::move(pages);
        linkFlag_ = std::move(flags);
        linkPage_.resize(links_.size(), -1);
        linkFlag_.resize(links_.size(), -1);
    }
    const std::vector<std::string>& links() const { return links_; }
    const std::vector<Mail>& mail() const { return mail_; }
    void setOnline(std::vector<std::string> links, std::vector<Mail> mail) {
        links_ = std::move(links);
        mail_ = std::move(mail);
        linkPage_.assign(links_.size(), -1);
        linkFlag_.assign(links_.size(), -1);
    }
    // Reads the web pages' pictures from the boot data's chunk for them.
    void loadPages(const Bytes& chunk);

    // Shows the phone on its home screen.
    void open(Engine& e);
    // Opens it with a call already being put through, which the player neither dials nor can refuse:
    // it rings, then the call's scene begins. This is how the game makes the phone ring by itself.
    void openWithCall(Engine& e, uint16_t scene);
    // Puts the phone away as its close button does (also when a record opens another pop-up over it).
    void close(Engine& e);
    // One frame while the phone is showing: draws it and acts on the pointer.
    void tick(Engine& e, uint32_t deltaMs);

    // The digits typed so far.
    std::string typed() const;
#ifdef KROL_ENGINE_QUERY
    // For tests: "phone:key:N" (N a digit, "star" or "hash"), "phone:call", "phone:web",
    // "phone:directory", "phone:help", "phone:close"; and the mode the phone is in, by name.
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const;
    std::string modeName() const;
#endif

private:
    struct Key {
        std::string sound;
        Rect lit, place;  // its lit picture in the second image, and where it is on screen
    };
    struct Label {
        Rect place, picture;
    };
    // (Camera to Notice: the later phone's own.)
    enum class Mode { Home, Dialing, Ringing, NoAnswer, Directory, Online, Browser, Search, Page, MailList, Message,
                      Camera, Pictures, DeleteAsk, Notice, Help };
    // A button with two looks: as it rests and lit.
    struct Button {
        Rect rest, lit, place;
    };
    struct WebPage {
        std::string key;
        Rect picture;  // in the pages' picture; empty if the page is only text
        // (Games 10 to 13) every picture of the page: the line it is put in before (counted from 0) and its place in
        // the pages' picture (see showPage).
        std::vector<std::pair<int32_t, Rect>> pictures;
    };

    void press(Engine& e, size_t key);
    void placeCall(Engine& e);
    // While a call is being put through: the ringing, the picking up, then the call's scene. True once the phone
    // has gone away for it.
    bool callStep(Engine& e);
    const Contact* dialed(const Engine& e) const;
    size_t digitsWanted() const;
    void draw(Engine& e, const Label& label) const;
    void drawBattery(Engine& e) const;
    // (Games 10 and 11) Whether the phone's second setting, its lack of signal, is on: the home screen shows the
    // no-signal look and lines, the keypad side but the web key is dead, the online menu has no browser, and only
    // messages already marked opened are listed.
    static bool withoutSignal(const Engine& e);
    bool button(Engine& e, const Button& b, bool released) const;
    void showPage(Engine& e, const std::string& textKey, const Rect& picture);
    void showPage(Engine& e, const WebPage& page);
    // The help screen on the small screen (games 10 and 11's state 10, game 13's help page): its text laid out in
    // helpArea_, from the top, the number typed cleared.
    void openHelp(Engine& e);
    void tickOnline(Engine& e, bool released);
    bool big() const { return mode_ >= Mode::Browser && mode_ <= Mode::Message; }

    // The later phone (camera_phone.cpp).
    void tickCameraPhone(Engine& e, uint32_t deltaMs, bool released);
    void tickCamera(Engine& e, bool released);
    void takePicture(Engine& e, const Rect& shot);
    void sendPicture(Engine& e, size_t row);
    void notice(const Rect& tile, Mode then);
    void tile(Engine& e, const Rect& source) const;
    bool softKey(Engine& e, size_t which, bool released);
#ifdef KROL_ENGINE_QUERY
    bool testPointCameraPhone(const std::string& name, int32_t& x, int32_t& y) const;
#endif
    Rect cameraBox(const Engine& e) const;

    std::string image_, extraImage_;
    Rect source_, place_, closePlace_;
    std::array<Rect, 4> closeLook_;
    std::array<Key, 12> keys_;   // 1 to 9, star, 0, hash
    std::array<Key, 3> buttons_; // call, web, directory
    Rect callLit_;
    Rect batteryFirst_;  // (games 10 and 11) the battery's look while the phone's first setting is off; battery_'s while on
    Rect signalWith_;    // (games 10 and 11) the signal's look while the phone has a signal; signal_'s without one
    int32_t linesX_ = 0, linesY_ = 0;  // (games 10 and 11) where the no-signal lines are written: their left, and the row
                                       // their pens are counted from
    Label welcome_, battery_, signal_, dialLabel_, webLabel_, directoryLabel_, typeMessage_, connected_, connecting_, directoryHeading_;
    Rect connectingOther_, arrow_, screenArea_;
    std::string ringSound_, pickUpSound_, dialAgainSound_;
    uint16_t font_ = 0, webFont_ = 0;  // for the digits and the directory; for the web side's text

    std::vector<Contact> contacts_, firstContacts_;
    std::vector<size_t> listed(const Engine& e) const;  // the entries the directory shows
    Mode mode_ = Mode::Home;
    uint8_t news_ = 0;
    bool batteryLow_ = false, noSignal_ = false;
    bool cameraPhone_ = false;
    Rect viewport_;
    Label camLabel_, dialingLabel_, menuLabel_, dirLabel_, delLabel_, sendLabel_, yesLabel_, noLabel_;
    Rect lcd_, plainTile_, callTile_, welcomeTile_, sentTile_, noPicturesTile_, fullTile_, deleteTile_, deletedTile_;
    Rect noAnswerTile_;  // (games 13 to 15) shown while the dial-again voice is said
    Rect pictureArea_;  // where a picture shows, within the screen
    Rect signalLow_, batteryLowLook_, listArrow_;
    Rect helpArea_;  // (games 10 and 11, game 13) where the help page's text is laid out on the small screen
    // (Games 13 to 15) the small screen's text area as stored (before game 13's help page moves its top), and
    // the list arrow's place for the directory's first row, from which the rows are laid out (see the directory
    // in camera_phone.cpp); and whether the arrow stands a pixel lower, as it does from the list's opening
    // until the choice is moved.
    Rect textArea_, listCursor_;
    int32_t arrowNudge_ = 0;
    // (Games 13 to 15) the colors the help page's, the web page's and the e-mail
    // message's text surfaces are filled with, each put in its area without a see-through color (see fillTextArea).
    std::array<uint32_t, 3> textColors_{};
    bool textColorsRead_ = false;
    void fillTextArea(Engine& e, const Rect& area, size_t which) const;
    Label helpHeading_;  // (games 10 and 11) the help screen's heading
    Button helpButton_, smallBack_, listUp_, listDown_, viewPictures_;
    std::string cameraImage_, cameraSound_, helpSound_, helpText_;
    std::array<std::string, 3> noSignalLines_;
    size_t mostPictures_ = 10;
    std::vector<Subject> subjects_;
    std::vector<Picture> pictures_;
    size_t shownPicture_ = 0;
    bool sending_ = false;  // the directory is up to choose whom a picture goes to
    Rect noticeTile_;
    Mode afterNotice_ = Mode::Home;
    std::string firstMail_[2], firstLink_;
    int32_t firstLinkPage_ = -1;
    std::shared_ptr<const Surface> cameraLook_;
    int32_t cameraX_ = 0, cameraY_ = 0;
    int32_t typedX_ = 0, typedY_ = 0;  // where the digits typed are written
    bool rightReleased_ = false;       // in this frame: a press of the right button ended
    std::vector<std::pair<size_t, Rect>> rowsShown_;  // the directory's rows as last drawn: the entry and its place
    std::vector<uint8_t> typed_;
    uint32_t modeMs_ = 0;
    bool pickedUp_ = false;      // while a call is being put through: the ringing is over and
                                 // the other end has picked up
    bool callBack_ = false;      // (games 10 and 11) back stays shown while the call is put through
                                 // (placed from directory or help)
    size_t answering_ = SIZE_MAX;  // (games 10 and 11) the entry found as the ring ended, which answers
    // (Games 10 and 11) Leaves a call the player put through: no entry picked or answering, back no longer shown.
    void dropCall();
    size_t lastWanted_ = 0;      // (games 10 and 11) the digits the number last typed wanted; 0 before any is typed
    uint16_t callScene_ = 9999;  // the scene of a call the game put through; 9999 when the player dialed
    size_t chosen_ = 0;  // in the directory
    size_t listScroll_ = 0, listRow_ = 0;  // (games 10 and 11) the directory's first row shown, and the row lit
    void chooseListed(const std::vector<size_t>& shown, size_t at);
    // A directory entry's number put where typing puts digits (in place of what was typed).
    void typeNumberOf(size_t contact);
    // The directory entry being called, when the call was placed from the directory (none otherwise): that entry
    // answers, though another of the same number may be listed first.
    size_t calling_ = SIZE_MAX;
    std::shared_ptr<const Surface> picture_, extra_;

    // The web side.
    Rect bigSource_, bigArea_;
    Label onlineHeading_, browserHeading_, searchHeading_, mailHeading_;
    Button back_, mailButton_, browserButton_, searchButton_, bigBack_, bigHome_, scrollUp_, scrollDown_;
    Rect mailIcon_, mailOpenedIcon_;
    int opening_ = -1;         // the message whose envelope is showing opened, before it opens
    uint32_t openingAtMs_ = 0;
    uint32_t onlineMs_ = 0;    // runs while the web side shows
    std::string pagesImage_;
    std::vector<WebPage> pages_;  // the first is the browser's home page
    std::vector<std::string> links_;
    std::vector<int32_t> linkPage_;  // beside links_
    std::vector<int16_t> linkFlag_;  // beside links_
    std::vector<Mail> mail_;
    std::shared_ptr<const Surface> pagesPicture_, pageText_;
    Rect pagePicture_;
    int32_t pageHeight_ = 0, pageScroll_ = 0;
    bool pageWritten_ = false;  // (games 10 to 13) the page laid out as the game's text writer lays
                                // it out, pictures and all
    size_t bigListTop_ = 0;  // (game 13) the first line shown of the e-mail or search list
    Mode pageCameFrom_ = Mode::Browser;
};

}  // namespace krol::game
