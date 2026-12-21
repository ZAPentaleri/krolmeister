// Part of the Krolmeister Project (2019-2026).
// The title's launcher (game V01): its dialog, its opening clip and its keys.

#include "../engine.h"
#include "engine_internal.h"
#include "dialog_sheet.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <sstream>

namespace krol::game {

// ── the launcher (game V01) ─────────────────────────────────────────────
// The title's launcher, the program the player starts first: a dialog of its
// own (one of its dialog resources, centered on the screen) with three buttons:
//  - the first, the default: starts the game itself, with no arguments, and closes the launcher. Here the game's
//    start-up screens follow.
//  - the second: hides the dialog, makes sure the first disc is in (its id file, read from the drive the INI names;
//    the package holds every disc, so the launcher's box asking for it is never needed here) and plays the opening
//    clip, by the name the launcher keeps, from that disc's video folder (the folder the installer writes into the
//    installed INI; the copy of the clip packaged), in a window of its own centered on the screen with no
//    controls. The clip's end, or a press of the left button anywhere while it plays, closes it and shows the dialog
//    again, the focus back on the button that had it. A clip that will not play: the launcher's message box (its words
//    from the package, its caption the launcher's file name, as the framework takes it) and the launcher closes, ending
//    the title.
//  - the third: closes the launcher, ending the title.
// The buttons act only while no clip plays. The dialog's keys are the system's (see dialogKey): Tab, Enter, the space
// bar; Escape shuts the dialog, which the launcher opens again at once, its focus on the first button. Drawn by
// Krolmeister as the makers' sheet is, in the dialog's own words, each control where its units put it, the default
// button with a heavier frame and the focus with a frame inside.
namespace {

SheetLayout launcherLayout(const Surface& out, int32_t width, int32_t height) {
    SheetLayout l;
    const int32_t w = int32_t(std::max(width, 1) * l.sx), h = int32_t(std::max(height, 1) * l.sy);
    const int32_t left = (out.width - w) / 2, top = (out.height - h - 20) / 2;
    l.frame = Rect{left, top, left + w, top + 20 + h};
    l.page = Rect{left, top + 20, left + w, top + 20 + h};
    return l;
}

}  // namespace

bool Engine::openLauncher(bool canContinue) {
    launcherSeen_ = true;
    DialogPage page;
    if (!parseDialog(placedText("launcher", "d102"), page) || page.controls.empty()) return false;
    launcherPage_ = page;
    launcherOpen_ = true;
    launcherCanContinue_ = canContinue;
    launcherPressed_ = 0;
    launcherCommand_ = 0;
    dialogFocusFirst(launcherPage_, launcherFocus_);
    launcherClip_.reset();
    log("the launcher");
    render();
    return true;
}

void Engine::stopLauncherClip() {
    if (!launcherClip_) return;
    launcherClip_.reset();
    launcherFrame_ = Surface();
    mixer_.stop(kScreenChannel);
}

void Engine::tickLauncher(uint32_t deltaMs) {
    const bool pressed = !pointerWasDown_ && pointerDown_;
    const bool released = pointerWasDown_ && !pointerDown_;
    pointerWasDown_ = pointerDown_;
    rightWasDown_ = rightDown_;
    if (launcherClip_) {
        launcherCommand_ = 0;  // (the dialog hidden: its keys do not reach it)
        launcherClipMs_ += deltaMs;
        const uint32_t each = std::max<uint32_t>(launcherClip_->frameTimeMs(), 1);
        const uint32_t count = launcherClip_->frameCount();
        if (pressed || count == 0 || launcherClipMs_ >= count * each) {
            stopLauncherClip();  // (the clip's end, or the left button: the dialog again)
            log("the launcher: the clip closed");
        } else if (drawing_) {
            try {
                launcherFrame_ = toSurface(launcherClip_->frame(std::min(launcherClipMs_ / each, count - 1)), false);
            } catch (const Error& ex) {
                log(std::string("the launcher's clip frame could not be decoded: ") + ex.what());
            }
        }
        render();
        return;
    }
    const Surface& out = panels_.loaded() ? panelScreen_ : screen_;
    const SheetLayout l = launcherLayout(out, launcherPage_.width, launcherPage_.height);
    const int32_t x = panels_.loaded() ? panelX_ : pointerX_, y = panels_.loaded() ? panelY_ : pointerY_;
    uint16_t under = 0;
    for (const DialogControl& c : launcherPage_.controls) {
        if (c.kind == kPush && devVisible(c) && l.place(c.at).contains(x, y)) under = c.id;
    }
    if (pressed) {
        launcherPressed_ = under;
        if (under != 0) launcherFocus_ = DialogFocus{under, 0};  // (a button pressed takes the focus)
    }
    uint16_t chosen = 0;
    if (released) {
        chosen = launcherPressed_ == under ? under : 0;
        launcherPressed_ = 0;
    }
    if (chosen == 0) chosen = launcherCommand_;
    launcherCommand_ = 0;
    if (chosen == 2) {
        // (Escape: Cancel shuts the dialog and the launcher opens it again at once, as new.)
        log("the launcher: the dialog again");
        launcherPressed_ = 0;
        dialogFocusFirst(launcherPage_, launcherFocus_);
    }
    if (chosen != 0) {
        if (chosen == 1000) {
            log("the launcher: the game");
            launcherOpen_ = false;
            openStartMenu(launcherCanContinue_);
            return;
        }
        if (chosen == 1) {
            log("the launcher: closed");
            launcherOpen_ = false;
            gameUnderWay_ = false;
            unsaved_ = false;
            quitAsked_ = true;
            return;
        }
        if (chosen == 1143) {
            const std::string clip = placedText("launcher", "clip");
            try {
                if (!clip.empty() && resources_.hasVideo(clip)) launcherClip_ = resources_.video(clip);
            } catch (const Error& ex) {
                log(std::string("the launcher's clip could not be opened: ") + ex.what());
                launcherClip_.reset();
            }
            if (!launcherClip_) {
                // (The launcher's box, then the launcher closes; its caption the framework's,
                // the launcher's file name.)
                std::string caption = package_->manifest()["program_texts"]["group_files"]["launcher"].str();
                caption = caption.substr(caption.find_last_of('/') + 1);
                caption = caption.substr(0, caption.find('.'));
                launcherOpen_ = false;
                endProgramWithMessage(placedText("launcher", "play_error"), caption);
                return;
            }
            launcherClipMs_ = 0;
            launcherFrame_ = Surface();
            if (std::shared_ptr<const Sound> sound = resources_.videoSound(clip)) mixer_.play(kScreenChannel, sound, 1, 100);
            log("the launcher: the clip");
        }
    }
    render();
}

void Engine::renderLauncher() {
    Surface& out = panels_.loaded() ? panelScreen_ : screen_;
    fill(out, out.bounds(), rgb(0, 0, 0));
    if (launcherClip_) {
        if (launcherFrame_.width > 0) {
            blit(out, (out.width - launcherFrame_.width) / 2, (out.height - launcherFrame_.height) / 2, launcherFrame_,
                 launcherFrame_.bounds(), out.bounds());
        }
        if (pointerShown_) withoutPointer_ = screen();
        renderPointer();
        return;
    }
    const SheetLayout l = launcherLayout(out, launcherPage_.width, launcherPage_.height);
    const uint32_t white[4] = {0xFF, 0xFF, 0xFF, 0xFF};
    // (The dialog's face, as its template names it, is MS Sans Serif at 8 points: at 96 dots an inch a cell 13 high,
    // the base units 6 by 13 the layout's 1.5 and 1.625 a unit come from. Its words are set in the Tahoma stand-in,
    // the stand-in nearest it, at that cell's height.)
    const auto write = [&](const std::string& text, const Rect& at, int alignX, bool wrap) {
        if (text.empty() || at.width() <= 0) return;
        typefaces_.draw(&out, at, text, "tahoma", 13, at, alignX, wrap ? -1 : 0, wrap, white);
    };
    fill(out, l.frame, argbColor(kSheetGround));
    fill(out, Rect{l.frame.left, l.frame.top, l.frame.right, l.frame.top + 20}, argbColor(kSheetBar));
    write(launcherPage_.title, Rect{l.frame.left + 6, l.frame.top, l.frame.right - 6, l.frame.top + 20}, -1, false);
    const uint16_t defaultButton = dialogDefaultButton(launcherPage_, launcherFocus_);
    for (const DialogControl& c : launcherPage_.controls) {
        if (!devVisible(c)) continue;
        const Rect at = l.place(c.at);
        if (c.kind == kPush) {
            const bool in = c.id == launcherPressed_ || c.id == launcherFocus_.spaceHeld;
            fill(out, at, argbColor(in ? kSheetLit : kSheetBox));
            frameLines(out, at, kSheetLine);
            if (c.id == defaultButton) frameLines(out, Rect{at.left + 1, at.top + 1, at.right - 1, at.bottom - 1}, kSheetLine);
            if (c.id == launcherFocus_.focus) frameLines(out, Rect{at.left + 4, at.top + 4, at.right - 4, at.bottom - 4}, kSheetLine);
            write(c.text, at, 0, false);
        } else if (c.kind == kStatic) {
            // (A static's alignment by its style: centered, right or left; its words broken into lines as they fit.)
            const uint32_t align = c.style & 0x3;
            write(c.text, Rect{at.left, at.top, at.right, at.bottom + 16}, align == 1 ? 0 : align == 2 ? 1 : -1, true);
        }
    }
    if (pointerShown_) withoutPointer_ = screen();
    renderPointer();
}

}  // namespace krol::game
