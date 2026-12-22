// Part of the Krolmeister Project (2019-2026).

#include "records_local.h"

#include <sstream>

namespace krol::game {

namespace {

// ── text ────────────────────────────────────────────────────────────────

// Writes a line in the caption area: one that does not wait is up until something replaces it or its time is
// over; one that waits keeps it up while a sound plays on a channel, or for a time, then takes it down.
class TextBoxWrite : public Record {
public:
    // framed: game 10's type 74, laid out as 75 (see execute).
    explicit TextBoxWrite(bool waits, bool framed = false) : waits_(waits), framed_(framed) {}
    void read(In& in) override { throw Error("text record read without an engine"); (void)in; }
    void readWith(In& in, Engine& e) override {
        if (waits_) {
            display_ = in.s16();  // (game 13: 0 by length, 1 the large text panel, 2 the text box)
            waitMode_ = in.s16();
            channel_ = in.u16();
            waitMs_ = in.u32();
        }
        text_ = readCaption(in, e);
    }
    void execute(Engine& e) override {
        // (Game 10's framed text box: its words are put up on a surface of their own at the
        // bar's caption place, the bar raised; after 15 s, which nothing shortens, they are taken down, the bar
        // lowered, and the record is done.)
        if (framed_) {
            if (state == State::Begin) {
                e.showCaption(text_, true);
                e.placeCaption(text_, Engine::CaptionPlace::Framed);
                endMs_ = e.totalTimeMs() + kFramedMs;
                state = State::Run;
                return;
            }
            if (e.totalTimeMs() >= endMs_) {
                e.takeDownText(text_);
                finish();
            }
            return;
        }
        const bool modesNeedWait = e.has(Feature::waitingTextModes), captionControl = e.has(Feature::waitingTextCaptionControl);
        if (state == State::Begin) {
            // One that does not wait puts its text up and is done.
            if (!waits_) {
                e.showCaption(text_);
                finish();
                return;
            }
            shown_ = showWaiting(e);
            endMs_ = e.totalTimeMs() + waitMs_;
            state = State::Run;
            return;
        }
        // (Games 12 to 15: with no wait (kind 0), or any kind but 1 (a sound on the channel)
        // and 2 (a time), the record never ends and its words stay up; when a wait is over, its words are taken down
        // (the tall state restored, or the text box cleared, by the place it took) and it is done. Game 11 the
        // same: words of more than two lines were put up in the text pop-up, which is closed, the
        // shorter ones on the bar, which are cleared over the next frame; the scene's clearing as each scene is loaded
        // takes both down. Games 16 to 18: kind 0 is done at once, its words left up; any kind but 0,
        // 1 and 2 never ends; when a wait of 1 or 2 is over, its words are taken down if no caption has been written
        // since (the caption's number still the last). The time is over once more than it has passed (12 to 18).)
        if ((modesNeedWait && waitMode_ != 1 && waitMode_ != 2) ||
            (captionControl && waitMode_ != 0 && waitMode_ != 1 && waitMode_ != 2)) {
            return;
        }
        const uint32_t now = e.totalTimeMs();
        const bool timeLeft = e.has(Feature::waitingTextTimeInclusive) ? now <= endMs_ : now < endMs_;
        const bool waiting = (waitMode_ == 1 && e.soundPlaying(channel_)) || (waitMode_ == 2 && timeLeft);
        if (!waiting) {
            if (shown_ && (modesNeedWait || (captionControl && waitMode_ != 0))) e.takeDownText(text_);
            finish();
        }
    }

private:
    // Puts a waiting record's words up by its display word; false when it shows none.
    bool showWaiting(Engine& e) {
        // (Games 12 to 15: the display word routes the words as a sound record's place byte
        // does (wordsPlaceByByte): 1 the tall state, 2 the text box; in games 14 and 15 the text box gets them only
        // with captions on, a blank written in their place with captions off. Any other display shows nothing. Game
        // 12's tall state is game 13's raised bar, by the same routines (see putWordsTall). Game 11: the same routing
        // and the same raised bar as game 12's; game 10 has no such record.)
        if (e.has(Feature::waitingTextRouted)) {
            const uint8_t place = wordsPlaceByByte(e, text_, display_);
            if (place == 0) return false;
            if (place == 2 && e.has(Feature::waitingTextNeedsCaptions) && !e.closedCaptions()) {
                e.showCaption("");
                return false;
            }
            e.showCaption(text_, true);
            if (place == 1) putWordsTall(e, text_);
            if (place == 2) e.placeCaption(text_, Engine::CaptionPlace::Strip);
            return true;
        }
        // (Games 16 to 18: display 3 shows nothing; any other puts the words in the
        // caption control.)
        if (e.has(Feature::waitingTextCaptionControl) && display_ == 3) return false;
        e.showCaption(text_, true);
        return true;
    }

    static constexpr uint32_t kFramedMs = 15000;
    bool waits_, framed_;
    int16_t display_ = 0;
    int16_t waitMode_ = 0;
    uint16_t channel_ = 0;
    uint32_t waitMs_ = 0, endMs_ = 0;
    bool shown_ = false;
    std::string text_;
};

// A block of text laid out with one of the game's fonts and shown in the
// viewport: a note, a sign, a page.
class TextPanel : public Record {
public:
    // early: games 6 to 9's autotext panels (61; 67 and 68 in games 8 and 9), as fitted to every record of theirs: 5
    // picture slots, and (the plain panel) no placement block; with none the text is drawn at its own place in the
    // viewport.
    // autotext (game 6): the panel draws nothing itself; it writes into one of the game-wide
    // autotext surfaces, which an overlay or the peephole shows (Engine::autotextPicture).
    // journalPages (game 7's autotext panel): as game 6's, but a surface word of 6 or more is the
    // journal page 3 less, written newest first, and the record's pictures are set among its lines (see writeAutotext).
    explicit TextPanel(bool fiveSlots = false, bool autotext = false, bool journalPages = false)
        : slots_(fiveSlots ? 5 : 10), placed_(!fiveSlots), autotext_(autotext), journalPages_(journalPages) {}
    void read(In& in) override { throw Error("text panel read without an engine"); (void)in; }
    void readWith(In& in, Engine& e) override {
        readCommon(in);
        if (placed_) {
            in.skip(2);  // how the panel is placed
            dest_ = in.rect();
            window_ = in.rect();
        }
        readText(in, e);
    }
    bool survivesNoArtScene() const override { return true; }
    void execute(Engine& e) override {
        if (state == State::Begin) {
            if (autotext_) writeAutotext(e);
            else build(e);
            state = State::Run;
        }
        if (surface_) e.draw({kTextZ, surface_, window_, dest_.left, dest_.top});
    }

protected:
    static constexpr int32_t kTextZ = 800;

    void readCommon(In& in) {
        firstWord_ = in.u16();  // see-through or not: the text is always drawn over what is behind it
                                // (autotext: 2 fills see-through)
        list_ = in.u16();
        font_ = in.u16();
        colorWord_ = in.u16();  // (games 6 to 9: the color the text starts in; see build)
        left_ = in.u16();
        top_ = in.u16();
        width_ = in.u16();
        height_ = in.u16();
        // The pictures set among the lines: a picture's name, how many (at most the slots), and for each the line it
        // goes before and its source in the picture.
        inlineImage_ = in.name();
        const uint16_t count = in.u16();
        inline_.clear();
        for (int i = 0; i < slots_; ++i) {
            const int16_t line = in.s16();
            const Rect source = in.rect();
            if (i < int(count)) inline_.push_back({line, source});
        }
    }
    void readText(In& in, Engine& e) {
        const bool fromTable = in.u8() != 0;
        const std::string key = in.name();
        const uint16_t size = in.u16();
        const std::string own = size ? in.pieces(size) : std::string();
        text_ = fromTable ? e.text(key) : own;
        ownText_ = own;
        key_ = key;
    }
    // (Games 8 and 9 (68 and 70; game 9's 68 by the same pair): the record's +2 word is
    // the surface, 0 to 5; another value stops the game, which no record of games 8 and 9 reaches (every one names 0
    // to 5), so here it is only logged. The text is the record's for surfaces 0 to 2 (from the text tables when its
    // from-table byte is set, else its own), else the one handed in (68: none; 70: its list page). The surface is made
    // on first use and kept, as game 6's (writeAutotext), and shows that text alone.
    // Returns whether it was written.)
    bool writeHandedAutotext(Engine& e, const std::string& handed) {
        if (list_ > 5) {
            e.log("autotext panel: surface " + std::to_string(list_) + " is not a surface");
            return false;
        }
        const std::string& words = list_ < 3 ? text_ : handed;
        std::string& kept = e.keptText("autotext surface " + std::to_string(list_));
        const size_t lineEnd = kept.find('\n');
        int32_t width = width_, height = height_ + 20;
        if (lineEnd != std::string::npos) {
            std::istringstream head(kept.substr(0, lineEnd));
            head >> width >> height;
        } else if (width_ > 0) {
            height = std::max<int32_t>(height, int32_t(words.size() * 144 / width_));
        }
        kept = std::to_string(width) + " " + std::to_string(height) + " " + std::to_string(firstWord_) + " " +
               std::to_string(font_) + " " + std::to_string(left_) + " " + std::to_string(top_) + " 0\n" + key_ + '\x1f' +
               words;
        return true;
    }
    // (Game 6: the record's +2 word is the surface, 0 to 22 (another value stops the game;
    // here it is logged and nothing is written). The surface is made on first use and kept: the record's width across,
    // and down its height plus 20 or the text's length x 144 / width if more. Surfaces 3 and up are journal pages: the
    // panel's key is added to the page's entries unless there already (399 at most), and the page shows them all;
    // surfaces 0 to 2 show the latest text alone. Kept among the kept texts, so in the saved game.)
    // (Game 7: a surface word of 6 or more is page word - 3 written newest first; 3 to 5 as game
    // 6's. A record naming a picture and a count has its pictures set among the lines as the page is written; see
    // Engine::autotextPicture. The kept head carries the order and the latest record's pictures.)
    void writeAutotext(Engine& e) {
        const bool newestFirst = journalPages_ && list_ >= 6;
        const uint16_t surface = newestFirst ? uint16_t(list_ - 3) : list_;
        if (surface > 22) {
            e.log("autotext panel: surface " + std::to_string(list_) + " is not a surface");
            return;
        }
        std::string& kept = e.keptText("autotext surface " + std::to_string(surface));
        const size_t lineEnd = kept.find('\n');
        int32_t width = width_, height = height_ + 20;
        if (lineEnd != std::string::npos) {
            std::istringstream head(kept.substr(0, lineEnd));
            head >> width >> height;
        } else if (width_ > 0) {
            height = std::max<int32_t>(height, int32_t(text_.size() * 144 / width_));
        }
        std::string entries = lineEnd == std::string::npos ? std::string() : kept.substr(lineEnd + 1);
        const std::string entry = key_ + '\x1f' + text_;
        if (surface < 3) {
            entries = entry;
        } else {
            size_t count = 0;
            bool there = false;
            for (size_t at = 0; at < entries.size();) {
                size_t end = entries.find('\x1e', at);
                if (end == std::string::npos) end = entries.size();
                const std::string one = entries.substr(at, end - at);
                if (one.substr(0, one.find('\x1f')) == key_) there = true;
                ++count;
                at = end + 1;
            }
            if (count >= 399 && !there) {
                e.log("autotext panel: page " + std::to_string(surface) + " holds 399 entries already");
                return;
            }
            if (!there) entries += (entries.empty() ? "" : "\x1e") + entry;
        }
        std::string pictures;
        if (journalPages_ && !inline_.empty() && !inlineImage_.empty()) {
            pictures = '\x1d' + inlineImage_;
            for (const InlinePicture& p : inline_) {
                pictures += '\x1d' + std::to_string(p.line) + " " + std::to_string(p.source.left) + " " +
                            std::to_string(p.source.top) + " " + std::to_string(p.source.right) + " " +
                            std::to_string(p.source.bottom);
            }
        }
        kept = std::to_string(width) + " " + std::to_string(height) + " " + std::to_string(firstWord_) + " " +
               std::to_string(font_) + " " + std::to_string(left_) + " " + std::to_string(top_) + " " +
               (newestFirst ? "1" : "0") + pictures + "\n" + entries;
    }
    void build(Engine& e) {
        if (list_ > 2 && !fromList_) {
            e.log("text panel: notebook lists are not shown yet");
            return;
        }
        const Fonts& fonts = e.fonts();
        const size_t font = std::min<size_t>(font_, fonts.count() ? fonts.count() - 1 : 0);
        const int32_t margin = (fonts.letterHeight(font) + 3) / 2 + 2;
        // (Games 6 to 9: a color word of 1 starts the text in the font's second color, as a
        // <c1> before it would; the text's own marks change it after.)
        const bool second = e.has(Feature::textSecondColor) && colorWord_ == 1;
        surface_ = std::make_shared<const Surface>(fonts.render(font, second ? "<c1>" + text_ : text_, width_ + 1,
                                                                height_ + 20, left_ + margin / 2, top_ + margin,
                                                                textHeight_));
        if (window_.empty()) window_ = surface_->bounds();
    }

    struct InlinePicture {
        int16_t line = 0;
        Rect source;
    };
    int slots_ = 10;
    bool placed_ = true, autotext_ = false, journalPages_ = false;
    bool fromList_ = false;  // (games 8 and 9's 70) the text is a notebook list's page (see TextScroll)
    uint16_t firstWord_ = 0, list_ = 0, font_ = 0, colorWord_ = 0, left_ = 0, top_ = 0, width_ = 0, height_ = 0;
    std::string inlineImage_;
    std::vector<InlinePicture> inline_;
    std::string text_, key_, ownText_;
    Rect dest_, window_;
    std::shared_ptr<const Surface> surface_;
    int32_t textHeight_ = 0;
};

// Text too long for its window, with arrow buttons that scroll it while held.
class TextScroll : public TextPanel {
public:
    // early: games 8 and 9's (68): 5 picture slots; written to an autotext surface and shown by a
    // peephole made in its place, as in game 8 (see execute).
    // fromList: games 8 and 9's list page (70, `text-panel:list-scroll`): the record's +2
    // word names a notebook list, and the page is built once from it: newest first when the order word is 0, else
    // oldest first; each entry's text by its key, joined with nothing between; with the marks byte 1, an entry with a
    // mark is preceded by the mark in decimal between the game's two mark texts (from the package). The page then
    // goes to 68's writer (writeHandedAutotext) and is shown by a peephole (see execute).
    explicit TextScroll(bool fiveSlots = false, bool fromList = false) : TextPanel(fiveSlots) { fromList_ = fromList; }
    void readWith(In& in, Engine& e) override {
        readCommon(in);
        listOrder_ = in.u16();
        listMarks_ = in.u8();
        buttonsImage_ = in.name();
        window_ = in.rect();
        dest_ = in.rect();
        for (Rect& r : buttonDest_) r = in.rect();
        for (Rect& r : buttonOn_) r = in.rect();
        for (Rect& r : buttonOff_) r = in.rect();
        pixelsPerSecond_ = in.u8();
        // (Games 8 and 9: the list page's record ends with the speed, 402 bytes; it has no
        // text part, its page being built from the list.)
        if (!fromList_) readText(in, e);
    }
    void execute(Engine& e) override {
        if (state == State::Begin) {
            if (fromList_) {
                const auto entries = e.listEntries(list_);
                const std::string open = e.programText("list_page", "mark_open"), close = e.programText("list_page", "mark_close");
                text_.clear();
                pageTexts_.clear();
                pageEntry_.clear();
                for (size_t i = 0; i < entries.size(); ++i) {
                    const size_t at = listOrder_ == 0 ? entries.size() - 1 - i : i;
                    const auto& entry = entries[at];
                    std::string one;
                    // (Games 8 and 9: the mark goes in as a mark tag, which the page's writer draws as its picture.)
                    if (listMarks_ == 1 && entry.second != 0 && e.has(Feature::listEntryMarks)) {
                        one += "<" + std::to_string(entry.second) + ">";
                    } else if (listMarks_ == 1 && entry.second != 0) {
                        one += open + std::to_string(entry.second) + close;
                    }
                    one += e.text(entry.first);
                    text_ += one;
                    pageTexts_.push_back(one);
                    pageEntry_.push_back(at);
                }
            }
            if (slots_ == 5) {
                // (Games 8 and 9 (game 9's 68 by the same pair): 68 and 70 write their
                // autotext surface (68 with no text of its own, 70 its list page), then the record is replaced in its
                // slot by a peephole record showing that surface: the picture named for list page (surface - 2), the
                // buttons' picture, the see-through word from the record's first word, the view's size, the window
                // and its place, the buttons' places and their two pictures' sources and the speed, each from the
                // record's tail where the peephole lays it out. So it is drawn and scrolled
                // by the peephole; its way out is empty.)
                if (writeHandedAutotext(e, fromList_ ? text_ : std::string())) startPeephole(e);
                state = State::Run;
                return;
            }
            build(e);
            if (!buttonsImage_.empty() && e.resources().has(buttonsImage_)) buttons_ = e.resources().image(buttonsImage_);
            lastMs_ = e.totalTimeMs();
            state = State::Run;
        }
        if (slots_ == 5) {
            if (peephole_) peephole_->execute(e);
            return;
        }
        if (!surface_) return;
        const Rect inner{0, 0, surface_->width, std::max(textHeight_ + 4, window_.height())};
        // Up, down, left, right. A button works only while there is further to go that way.
        const bool can[4] = {window_.top > inner.top, window_.bottom < inner.bottom, window_.left > inner.left,
                             window_.right < inner.right};
        int32_t px = 0, py = 0;
        const bool inside = e.pointerInViewport(px, py);
        int held = -1;
        for (int i = 0; i < 4; ++i) {
            if (can[i] && inside && e.pointerPressed() && buttonDest_[i].contains(px, py)) held = i;
        }
        const uint32_t now = e.totalTimeMs();
        if (held != heldButton_) {
            heldButton_ = held;
            carryMs_ = 0;
        } else if (held != -1 && pixelsPerSecond_) {
            carryMs_ += now - lastMs_;
            const uint32_t perPixel = 1000 / pixelsPerSecond_;
            const int32_t move = perPixel ? int32_t(carryMs_ / perPixel) : 0;
            if (perPixel) carryMs_ %= perPixel;
            int32_t dx = held == 2 ? -move : held == 3 ? move : 0;
            int32_t dy = held == 0 ? -move : held == 1 ? move : 0;
            dx = std::clamp(dx, inner.left - window_.left, std::max(inner.right - window_.right, 0));
            dy = std::clamp(dy, inner.top - window_.top, std::max(inner.bottom - window_.bottom, 0));
            window_ = window_.moved(dx, dy);
        }
        lastMs_ = now;
        e.draw({kTextZ, surface_, window_, dest_.left, dest_.top});
        if (buttons_) {
            for (int i = 0; i < 4; ++i) {
                const Rect& src = can[i] ? buttonOn_[i] : buttonOff_[i];
                if (!src.empty()) e.draw({kTextZ + 1, buttons_, src, buttonDest_[i].left, buttonDest_[i].top});
            }
        }
    }

    int32_t partShape(int32_t x, int32_t y) const override { return peephole_ ? peephole_->partShape(x, y) : -1; }
    bool tap(Engine& e, int32_t x, int32_t y) override { return peephole_ ? peephole_->tap(e, x, y) : false; }
    Rect exitArea() const override { return peephole_ ? peephole_->exitArea() : Rect{}; }
#ifdef KROL_ENGINE_QUERY
    // Test aids: the peephole's own points.
    bool testPoint(const std::string& name, int32_t& x, int32_t& y) const override { return peephole_ && peephole_->testPoint(name, x, y); }
#endif

private:
    // The peephole record games 8 and 9 make in this record's place (see execute), laid out as the
    // peephole's own record (PeepholePuzzle): the picture's name, the buttons' picture's name, the see-through word,
    // the view's bounds (the record's width and height), the window and its place, the buttons' places, their down and
    // disabled sources, the speed; the rest (the way out) left empty.
    void startPeephole(Engine& e) {
        Bytes body;
        const auto name = [&](const std::string& s) {
            for (size_t i = 0; i < 33; ++i) body.push_back(i < s.size() ? uint8_t(s[i]) : 0);
        };
        const auto u16 = [&](uint32_t v) {
            body.push_back(uint8_t(v));
            body.push_back(uint8_t(v >> 8));
        };
        const auto s32 = [&](int32_t v) {
            u16(uint32_t(v) & 0xffff);
            u16(uint32_t(v) >> 16);
        };
        const auto rect = [&](const Rect& r) {
            const bool any = r.right > r.left && r.bottom > r.top;  // (back to the records' inclusive form)
            s32(r.left);
            s32(r.top);
            s32(any ? r.right - 1 : r.right);
            s32(any ? r.bottom - 1 : r.bottom);
        };
        name(e.placedText("autotext", "listpage") + std::to_string(int(list_) - 2));
        name(buttonsImage_);
        u16(firstWord_);
        s32(0);
        s32(0);
        s32(width_);
        s32(height_);
        rect(window_);
        rect(dest_);
        for (const Rect& r : buttonDest_) rect(r);
        for (const Rect& r : buttonOn_) rect(r);
        for (const Rect& r : buttonOff_) rect(r);
        body.push_back(pixelsPerSecond_);
        body.resize(body.size() + 64, 0);
        peephole_ = makeMechanic("peephole");
        if (!peephole_) return;
        try {
            In in(body);
            peephole_->readWith(in, e);
        } catch (const Error& ex) {
            e.log("list page: its peephole could not be made: " + std::string(ex.what()));
            peephole_.reset();
            return;
        }
        // (Game 9: each entry, in the list's order, whose word after its mark names a scene (9999 none) leads there
        // when its place on the page is clicked; see Engine::autotextEntryRects.)
        if (fromList_ && e.has(Feature::listPageLinks)) {
            const std::vector<Rect> rects = e.autotextEntryRects(int(list_), pageTexts_);
            const std::vector<int16_t> words = e.listEntryWords(list_);
            std::vector<std::pair<Rect, uint16_t>> links;
            for (size_t at = 0; at < words.size(); ++at) {
                if (words[at] < 0 || words[at] == 9999) continue;
                const auto page = std::find(pageEntry_.begin(), pageEntry_.end(), at);
                if (page == pageEntry_.end()) continue;
                links.emplace_back(rects[size_t(page - pageEntry_.begin())], uint16_t(words[at]));
            }
            peephole_->takeSceneLinks(links);
        }
    }
    std::vector<std::string> pageTexts_;  // (game 9) the list page's entries' texts, in the page's order
    std::vector<size_t> pageEntry_;       // and each one's place in the list

    std::unique_ptr<Record> peephole_;
    std::string buttonsImage_;
    std::array<Rect, 4> buttonDest_{}, buttonOn_{}, buttonOff_{};
    uint8_t pixelsPerSecond_ = 0;
    uint16_t listOrder_ = 0;
    uint8_t listMarks_ = 0;
    std::shared_ptr<const Surface> buttons_;
    int heldButton_ = -1;
    uint32_t lastMs_ = 0, carryMs_ = 0;
};

// Games 16-18: texts of the game's text table moved through an area of the view (the credits), or held in it (game
// 17's pages), in one of the game's typefaces by number; once every text has gone through, it sets its flag. Games 16
// and 17 have no record that wins them: the credits scroll is the end, so for planning this is the win. (In
// games 16, 17 and 18: the first number, the area, the ticks between texts, the points a tick, the
// typeface and a further number, the keys and the flag; see advanceBlocks.)
class CreditsScroll : public Record {
public:
    // counted: game 18's type 199: its layer before the rest (12 in its records). Game 18's
    // type 197 has the layer 10. In game 16, its text scroll is one of its puzzles, and every puzzle's
    // drawing interface gives layer 10, so game 16 draws it at 10 too; in game 17, its text
    // scroll's drawing interface gives 10 as well.
    explicit CreditsScroll(bool counted = false) : counted_(counted) {}
    void readWith(In& in, Engine& e) override {
        won_ = e.has(Feature::textScrollWins);
        if (e.has(Feature::textScrollLayer10)) z_ = 10;
        read(in);
    }
    void read(In& in) override {
        if (counted_) z_ = int32_t(in.u32());
        rest_ = in.s32();  // (385 in the credits; see advanceBlocks)
        area_.left = in.s32();
        area_.top = in.s32();
        area_.right = in.s32();
        area_.bottom = in.s32();
        const uint32_t speedBits = in.u32(), startBits = in.u32();
        std::memcpy(&speed_, &speedBits, sizeof speed_);
        std::memcpy(&start_, &startBits, sizeof start_);
        font_ = in.u32();
        // (Games 16 to 18: the text's color, a number of the interface library's color table
        // whose first color the text is written in.)
        color_ = in.u32();
        // (The texts: a count and that many keys; every record has one. Several would each
        // be a block of their own, one interval apart: see advanceBlocks.)
        keys_.resize(in.u16());
        for (std::string& k : keys_) k = in.name();
        flag_.label = in.s16();
        flag_.value = in.u8();
    }
    void execute(Engine& e) override { advanceBlocks(e); }

private:
    // Games 16's, 17's and 18's (the same in each): in ticks of 20 ms, the first number is
    // where each text's top starts in the view (the area's top less it is the block's starting offset, and the text
    // is drawn at the area's top less the offset), the first fraction the seconds between texts and the second the
    // points a second each moves (up when below zero, held when zero: game 17's pages, which stay where they start
    // and so never set the flag). Each text of the record is a block of its own, the first started at once and each
    // next one the time between later; a block ends once it has moved wholly out of the area (past its foot when not
    // moving up, above its top when not moving down), and the flag is set when every block has started and ended.
    // Each block fades in from clear as it starts: every tick its text's color goes 1 - 0.7^(30 x 0.02) of the way
    // toward its own, as the game blends a font's colors.
    void advanceBlocks(Engine& e) {
        if (state == State::Begin) {
            blocks_.clear();
            for (const std::string& k : keys_) {
                blocks_.push_back(std::make_shared<Surface>(e.typesetText(e.text(k), font_, area_.width(), 0, false,
                                                                          int32_t(color_))));
            }
            faded_.assign(blocks_.size(), Faded{});
            startMs_ = e.totalTimeMs();
            state = State::Run;
            if (won_ && !stays()) e.wonInPlace(e.has(Feature::winKeepsScene));
        }
        const int32_t gapTicks = int32_t(speed_ * 50.0f);
        const double perTick = double(start_) / 50.0;
        const int64_t ticks = int64_t(e.totalTimeMs() - startMs_) / 20;
        bool over = true;
        for (size_t k = 0; k < blocks_.size(); ++k) {
            const int64_t own = ticks - int64_t(gapTicks) * int64_t(k);
            if (own < 0) {
                over = false;
                continue;
            }
            const Surface& block = *blocks_[k];
            // (The block's offset, cut toward zero as the game takes it, and the text's top from it.)
            const int32_t offset = int32_t(double(area_.top - rest_) - double(own) * perTick);
            const int32_t y = area_.top - offset;
            const bool gone = (perTick <= 0 && y + block.height < area_.top) || (perTick >= 0 && y > area_.bottom);
            if (gone) continue;
            over = false;
            const int32_t top = std::max(y, area_.top);
            const Rect source{0, top - y, block.width, std::min(block.height, area_.bottom - y)};
            if (!source.empty() && source.height() > 0) e.draw({z_, fadedBlock(k, own), source, area_.left, top});
        }
        if (over && !done) {
            e.setFlag(flag_);
            done = true;
        }
    }
    // A block as drawn after so many of its own ticks: its colors the blend's after that many steps from
    // clear (every part of the color, alpha with the rest, as the game blends them).
    std::shared_ptr<Surface> fadedBlock(size_t k, int64_t own) {
        const double kept = std::pow(0.7, 30.0 * 0.02 * double(own + 1));
        const uint32_t alpha = uint32_t(std::lround(255.0 * (1.0 - kept)));
        if (alpha >= 255) return blocks_[k];
        Faded& f = faded_[k];
        if (!f.surface || f.alpha != alpha) {
            f.surface = std::make_shared<Surface>(*blocks_[k]);
            for (uint32_t& p : f.surface->pixels) {
                uint32_t out = 0;
                for (int shift = 0; shift < 32; shift += 8) out |= (((p >> shift) & 0xFFu) * alpha / 255) << shift;
                p = out;
            }
            f.alpha = alpha;
        }
        return f.surface;
    }
    struct Faded {
        uint32_t alpha = 256;
        std::shared_ptr<Surface> surface;
    };
    std::vector<Faded> faded_;
    std::vector<std::shared_ptr<Surface>> blocks_;
    // (A text that does not move: game 17's pages, its car catalog and its quiz's answers, held where they start.)
    bool stays() const { return start_ == 0.0f; }
    static constexpr int32_t kZ = 1000;
    int32_t z_ = kZ;
    bool counted_ = false;
    // (Games 16 and 17: the credits scrolling are the game's end. Game 17's credits scene, once its scroll has set
    // its flag, only goes back into itself. Not so in game 18, whose credits lead on to other scenes (to 6482): there
    // the scroll is no win.)
    bool won_ = false;
    std::vector<std::string> keys_;
    Rect area_;
    int32_t rest_ = 0;
    float speed_ = 4, start_ = 0;
    uint32_t font_ = 0, color_ = 0;
    Flag flag_;
    uint32_t startMs_ = 0;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (records/records_text.inc).
    void facts(std::vector<Fact>& out) const override;
#endif
};

// Game 18's typewriter text (type 209), as the original runs it: a text of the game's text table typed out
// over an area of the view in one of the game's typefaces, a key sound as letters come, and a flag set once all is
// typed. Time is counted in ticks of 20 ms, one count for every typewriter; each step adds the whole letters the
// count gives at its rate (letters a second), the count starting again whenever letters were added, so that the
// fractions are lost. A part between < and > (the text's marks) comes with the letter before it, uncounted. Drawn at
// layer 10. (The first whole number is the typeface and the second its color, as the interface library's text call
// takes them.)
class TypewriterText : public Record {
public:
    void read(In& in) override {
        key_ = in.name();
        area_ = in.rect();
        const uint32_t lo = in.u32(), hi = in.u32();
        const uint64_t bits = (uint64_t(hi) << 32) | lo;
        std::memcpy(&rate_, &bits, sizeof rate_);
        font_ = in.u32();
        color_ = in.u32();
        keys_.read(in);
        flag_.label = in.s16();
        flag_.value = in.u8();
    }
    void execute(Engine& e) override {
        if (state == State::Begin) {
            text_ = e.text(key_);
            if (text_.empty()) e.log("typewriter text: " + key_ + " is not in the game's texts");
            lastMs_ = e.totalTimeMs();
            state = State::Run;
        }
        // (The puzzle's ticks since its last step, the remainder carried, as the original counts them.)
        const uint32_t now = e.totalTimeMs();
        const uint32_t ticks = (now - lastMs_) / kTickMs;
        lastMs_ = now - (now - lastMs_) % kTickMs;
        ticks_ += ticks;
        const int64_t letters = int64_t(double(ticks_) * rate_ / 50.0);
        if (letters > 0 && shown_ < text_.size()) {
            bool inMark = false;
            int64_t added = 0;
            while ((added < letters || inMark) && shown_ < text_.size()) {
                const char c = text_[shown_];
                if (c == '<') inMark = true;
                else if (c == '>') inMark = false;
                ++shown_;
                ++added;
            }
            ticks_ = 0;
            // (One of the key sounds, picked by chance, unless the channel still plays one: as the original plays it.)
            if (!keys_.playing(e)) keys_.play(e);
            surface_ = std::make_shared<Surface>(e.typesetText(text_.substr(0, shown_), font_, area_.width(), 0, false, int32_t(color_)));
        }
        if (shown_ >= text_.size() && !flagged_) {
            e.setFlag(flag_);
            flagged_ = true;
        }
        if (surface_ && surface_->width > 0) {
            const Rect source{0, 0, surface_->width, std::min(surface_->height, area_.height())};
            if (!source.empty()) e.draw({kZ, surface_, source, area_.left, area_.top});
        }
    }

private:
    static constexpr int32_t kZ = 10;
    static constexpr uint32_t kTickMs = 20;
    static inline uint32_t ticks_ = 0;  // (one count for every typewriter, as the original keeps it)
    std::string key_, text_;
    Rect area_;
    double rate_ = 60;
    uint32_t font_ = 0, color_ = 0;
    SpokenSoundBlock keys_;
    Flag flag_;
    uint32_t lastMs_ = 0;
    size_t shown_ = 0;
    bool flagged_ = false;
    std::shared_ptr<Surface> surface_;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (records/records_text.inc).
    void facts(std::vector<Fact>& out) const override;
#endif
};

// Game 2's text box write (75): a signed size word (500 in all of game 2's records), then that
// many bytes of text; the record's conditions follow. Run: the box cleared and the text written with its markup (<n> a
// new line, <e> the end), and the record is done.
class TextBoxInline : public Record {
public:
    void read(In& in) override {
        const int16_t size = in.s16();
        text_ = in.pieces(size_t(std::max<int16_t>(size, 0)));
    }
    void execute(Engine& e) override {
        // (Game 2: written on the text box by its other records' writer, whatever the captions;
        // see Engine::writeFramePlainText.)
        if (!e.writeFramePlainText(text_)) e.showCaption(text_);
        finish();
    }

private:
    std::string text_;
};

// The text box's words taken down (AT_TEXTBOX_CLEAR, type 76 of games 3 to 9; records in games 4 and 5), as
// games 4 and 5 load it: one byte, never read; the words the text box shows go, and the record is done.
class TextBoxClear : public Record {
public:
    void read(In& in) override { in.skip(1); }
    void execute(Engine& e) override {
        e.showCaption("");
        done = true;
    }
};

// One line written over the scene: a text from the game's table, or one of the game's kept numbers. Game 14's
// keeps only the number's last few digits, and may draw them with digits from a picture of its own, each on the
// line's foot and each a set gap after the one before. (Its layout and the digits are game 14's; the
// record lengths agree for all of the game's records.)
class TextLine : public Record {
public:
    explicit TextLine(bool digitForm = false) : digitForm_(digitForm) {}
    void read(In& in) override { throw Error("text line read without an engine"); (void)in; }
    void readWith(In& in, Engine& e) override {
        font_ = in.u16();
        second_ = in.u16() != 0;  // which of the font's two colors
        x_ = in.s32();
        y_ = in.s32();
        text_ = e.text(in.name());
        value_ = in.s16();
        if (!digitForm_) return;
        digits_ = in.s16();
        digitImage_ = in.name();
        if (digitImage_.empty() || digitImage_ == "NO_FILE") {
            digitImage_.clear();
            return;
        }
        digitGap_ = in.u16();
        for (Rect& r : digitArt_) r = in.rect();
    }
    void execute(Engine& e) override {
        state = State::Run;
        std::string text = text_;
        if (text.empty()) {
            const double v = e.value(size_t(std::max<int16_t>(value_, 0)));
            if (digitForm_) {
                // (Games 14 and 15: the number is cut toward zero, and is
                // always shown as the remainder after division by ten to the digits, so with no digits it shows 0.)
                const bool cut = e.has(Feature::numberShownCut);
                // (none is shown as zero)
                int64_t shown = v == kNoValue ? 0 : cut ? int64_t(std::trunc(v)) : int64_t(std::llround(v));
                int64_t modulus = 1;
                for (int16_t i = 0; i < digits_; ++i) modulus *= 10;
                if (digits_ > 0 || cut) shown %= modulus;
                text = std::to_string(shown);
            } else if (e.has(Feature::numberShownWhole)) {
                // (Game 12: a value never set shows 0; numbers are cut toward zero.)
                text = v == kNoValue ? "0" : std::to_string(int64_t(std::trunc(v)));
            } else {
                text = v == kNoValue ? "" : std::to_string(int64_t(std::llround(v)));
            }
        }
        if (text.empty()) return;
        if (!digitImage_.empty()) {
            drawDigits(e, text);
            return;
        }
        if (font_ >= e.fonts().count()) return;
        if (text != shown_ || !picture_) {
            shown_ = text;
            int32_t used = 0;
            const Fonts& fonts = e.fonts();
            const std::string marked = second_ ? "<c1>" + text : text;
            picture_ = std::make_shared<Surface>(
                fonts.render(font_, marked, fonts.width(font_, text) + 4, fonts.lineHeight(font_), 0, 0, used));
        }
        e.draw({kLineZ, picture_, picture_->bounds(), x_, y_ - e.fonts().lineHeight(font_) + 1});
    }

private:
    void drawDigits(Engine& e, const std::string& text) {
        if (!e.resources().has(digitImage_)) return;
        if (!digitPicture_) digitPicture_ = e.resources().image(digitImage_);
        int32_t x = x_;
        for (char c : text) {
            if (c < '0' || c > '9') continue;
            const Rect& art = digitArt_[size_t(c - '0')];
            e.draw({kLineZ, digitPicture_, art, x, y_ - art.height()});
            x += art.width() + int32_t(digitGap_);
        }
    }

    static constexpr int32_t kLineZ = 800;
    bool digitForm_ = false;
    uint16_t font_ = 0;
    bool second_ = false;
    int32_t x_ = 0, y_ = 0;
    int16_t value_ = 0, digits_ = 0;
    uint16_t digitGap_ = 0;
    std::string text_, shown_, digitImage_;
    std::array<Rect, 10> digitArt_{};
    std::shared_ptr<Surface> picture_;
    std::shared_ptr<const Surface> digitPicture_;
};

}  // namespace

void addTextRecords(std::map<std::string, Maker>& to) {
    to.insert({
        {"text-box", made<TextBoxWrite, false>},
        {"text-box:wait", made<TextBoxWrite, true>},
        {"text-box:framed/inventory-controls", made<TextBoxWrite, false, true>},
        {"text-panel", made<TextPanel>},
        {"text-panel:scroll", made<TextScroll>},
        {"text-panel/index-table", made<TextPanel, true>},
        {"text-panel:autotext/index-table", made<TextPanel, true, true>},
        {"text-panel:scroll/index-table", made<TextScroll, true>},
        {"text-panel:list-scroll", made<TextScroll, true, true>},
        {"text-panel:autotext-journal/index-table", made<TextPanel, true, true, true>},
        {"text-scroll", made<CreditsScroll>},
        {"text-scroll:counted", made<CreditsScroll, true>},
        {"typewriter-text", made<TypewriterText>},
        {"text-box/clicking-clock", made<TextBoxInline>},
        {"text-box:clear", made<TextBoxClear>},
        {"text-line", made<TextLine>},
        {"text-line/standalone-camera", made<TextLine, true>},
    });
}

}  // namespace krol::game

#ifdef KROL_ENGINE_QUERY
#include "../../testaids/records/records_text.inc"
#endif
