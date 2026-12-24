// Part of the Krolmeister Project (2019-2026).
// The Linux client (DD-022: the classic view, keyboard and mouse). One program needing nothing beside it but the X
// Window System's own library (a Wayland desktop runs it through XWayland): a window of its own to choose a game and
// the client's settings, then a window showing the game. Sound goes out through PulseAudio (or PipeWire's stand-in
// for it), else ALSA, each found as the program starts; with neither, the games play silent. Files are chosen with
// zenity or kdialog where one is installed, else in the client's own window. In a build with NEO (DD-049), NEO games
// are played too, their packages chosen as any other.
//
// Saved games go, by default, into one file beside the game's package (NAME.krolsave, the browser client's own
// format, so a game saved in one goes on in another), or wherever the player chooses, for each game or for all.
// While a game is played its saves are kept as files in a working folder of the client's; that folder is packed into
// the file whenever something new is in it, and when the game is left. The settings are kept in
// $XDG_CONFIG_HOME/Krolmeister (~/.config/Krolmeister), the working folder and the log in $XDG_DATA_HOME/Krolmeister
// (~/.local/share/Krolmeister).
//
//   Krolmeister                                       the first window
//   Krolmeister PACKAGE                               straight into a game
//   Krolmeister --home FOLDER [...]                   its settings, working folder and saved games all in FOLDER,
//                                                     nothing else on the computer touched (a copy on a stick)
//   NAME beside NAME.krolpkg                          a game's own app: straight into that game, under its own title,
//                                                     its settings and saves in $XDG_DATA_HOME/NAME; leaving the game
//                                                     ends the program
//   Krolmeister --play PACKAGE SECONDS --shot FILE.png [--saves FOLDER]
//                                                     a test: the game run unseen for so long, its last picture kept
//                                                     (only in a build with the test tools, KROL_TEST_TOOLS)

#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "desktop.h"
#include "game/fonts.h"
#include "game/native_text.h"
#include "game/typefaces.h"
#ifdef KROL_TEST_TOOLS
#include "testaids/savepng.h"
#endif

#include <dlfcn.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <sys/ipc.h>
#include <sys/shm.h>
#include <sys/wait.h>
#include <unistd.h>

#include <X11/XKBlib.h>
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/Xresource.h>
#include <X11/Xutil.h>
#include <X11/extensions/XShm.h>
#include <X11/keysym.h>

#ifndef KROL_VERSION
#define KROL_VERSION "0.0.0"
#endif

namespace fs = std::filesystem;
using krol::Bytes;
using namespace krol::desktop;

// The stand-in typefaces, put into the program by the build (fonts.S, made by CMakeLists.txt): each file's name under
// third_party/fonts and its bytes, the list ending with a null name.
struct EmbeddedFont {
    const char* file;
    const uint8_t* begin;
    const uint8_t* end;
};
extern "C" const EmbeddedFont krol_embedded_fonts[];

namespace {

bool ownApp = false;  // the program is a game's own app: its package beside it, of its own name

// ── folders ─────────────────────────────────────────────────────────────────
fs::path userHome() {
    const char* home = std::getenv("HOME");
    return home && *home ? fs::path(home) : fs::path("/tmp");
}
// An XDG base folder (its variable, else its usual place under the home folder) with the client's own folder in it.
fs::path xdgFolder(const char* variable, const char* usual) {
    if (!homeFolder.empty()) return homeFolder;
    const char* given = std::getenv(variable);
    const fs::path base = given && *given == '/' ? fs::path(given) : userHome() / usual;
    return base / "Krolmeister";
}
fs::path configFolder() { return xdgFolder("XDG_CONFIG_HOME", ".config"); }
fs::path dataFolder() { return xdgFolder("XDG_DATA_HOME", ".local/share"); }

fs::path settingsFile() { return configFolder() / "krolmeister.ini"; }
void loadClientSettings() { loadSettings(settingsFile()); }
void saveClientSettings() { saveSettings(settingsFile(), "# Krolmeister's Linux client: its settings and the games played with it."); }

Bytes embeddedFont(const std::string& file) {
    for (const EmbeddedFont* f = krol_embedded_fonts; f->file; ++f) {
        if (file == f->file) return Bytes(f->begin, f->end);
    }
    return {};
}

// ── other programs ──────────────────────────────────────────────────────────
// A program on the PATH, or empty.
std::string findProgram(const std::string& name) {
    const char* path = std::getenv("PATH");
    std::string list = path ? path : "/usr/local/bin:/usr/bin:/bin";
    for (size_t from = 0; from <= list.size();) {
        const size_t colon = std::min(list.find(':', from), list.size());
        const std::string folder = list.substr(from, colon - from);
        from = colon + 1;
        if (folder.empty()) continue;
        const std::string candidate = folder + "/" + name;
        if (access(candidate.c_str(), X_OK) == 0) return candidate;
    }
    return {};
}

// Runs a program and gives what it wrote, when it ended well; nothing when it could not be run or ended otherwise.
std::optional<std::string> runForOutput(const std::vector<std::string>& args) {
    int pipeEnds[2];
    if (pipe(pipeEnds) != 0) return std::nullopt;
    const pid_t child = fork();
    if (child < 0) {
        close(pipeEnds[0]);
        close(pipeEnds[1]);
        return std::nullopt;
    }
    if (child == 0) {
        dup2(pipeEnds[1], 1);
        close(pipeEnds[0]);
        close(pipeEnds[1]);
        std::vector<char*> argv;
        for (const std::string& a : args) argv.push_back(const_cast<char*>(a.c_str()));
        argv.push_back(nullptr);
        execv(argv[0], argv.data());
        _exit(127);
    }
    close(pipeEnds[1]);
    std::string out;
    char buffer[4096];
    for (;;) {
        const ssize_t got = read(pipeEnds[0], buffer, sizeof(buffer));
        if (got < 0 && errno == EINTR) continue;
        if (got <= 0) break;
        out.append(buffer, size_t(got));
    }
    close(pipeEnds[0]);
    int status = 0;
    while (waitpid(child, &status, 0) < 0 && errno == EINTR) {
    }
    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) return std::nullopt;
    while (!out.empty() && (out.back() == '\n' || out.back() == '\r')) out.pop_back();
    return out;
}

// Starts a program and leaves it running on its own (a web link handed to the system's browser).
bool startDetached(const std::vector<std::string>& args) {
    const pid_t child = fork();
    if (child < 0) return false;
    if (child == 0) {
        // (Started from a second child that ends at once, so that the program is nobody's to wait for.)
        if (fork() == 0) {
            setsid();
            std::vector<char*> argv;
            for (const std::string& a : args) argv.push_back(const_cast<char*>(a.c_str()));
            argv.push_back(nullptr);
            execv(argv[0], argv.data());
            _exit(127);
        }
        _exit(0);
    }
    int status = 0;
    while (waitpid(child, &status, 0) < 0 && errno == EINTR) {
    }
    return true;
}

// ── the display ─────────────────────────────────────────────────────────────
struct Xd {
    Display* display = nullptr;
    int screen = 0;
    Window root = 0;
    Visual* visual = nullptr;
    int depth = 24;
    int redShift = 16, greenShift = 8, blueShift = 0;
    bool shm = false;
    XIM im = nullptr;
    Atom wmProtocols = 0, wmDelete = 0, netWmState = 0, netWmStateFullscreen = 0, netWmName = 0, utf8String = 0;
    Atom clipboard = 0, targets = 0, clipProperty = 0, netWorkarea = 0;
    Window clipWindow = 0;  // owns the clipboard for what a game copied
    std::string clipText;
    Cursor blank = 0;  // no pointer: the game draws its own
    double uiScale = 1;
} xd;

int shift(unsigned long mask) {
    int s = 0;
    while (mask && !(mask & 1)) {
        mask >>= 1;
        ++s;
    }
    return s;
}

bool openDisplay() {
    xd.display = XOpenDisplay(nullptr);
    if (!xd.display) return false;
    xd.screen = DefaultScreen(xd.display);
    xd.root = RootWindow(xd.display, xd.screen);
    xd.visual = DefaultVisual(xd.display, xd.screen);
    xd.depth = DefaultDepth(xd.display, xd.screen);
    xd.redShift = shift(xd.visual->red_mask);
    xd.greenShift = shift(xd.visual->green_mask);
    xd.blueShift = shift(xd.visual->blue_mask);
    int major = 0, minor = 0;
    Bool pixmaps = False;
    xd.shm = XShmQueryVersion(xd.display, &major, &minor, &pixmaps) == True;
    auto atom = [](const char* name) { return XInternAtom(xd.display, name, False); };
    xd.wmProtocols = atom("WM_PROTOCOLS");
    xd.wmDelete = atom("WM_DELETE_WINDOW");
    xd.netWmState = atom("_NET_WM_STATE");
    xd.netWmStateFullscreen = atom("_NET_WM_STATE_FULLSCREEN");
    xd.netWmName = atom("_NET_WM_NAME");
    xd.utf8String = atom("UTF8_STRING");
    xd.clipboard = atom("CLIPBOARD");
    xd.targets = atom("TARGETS");
    xd.clipProperty = atom("KROLMEISTER_CLIPBOARD");
    xd.netWorkarea = atom("_NET_WORKAREA");
    xd.clipWindow = XCreateSimpleWindow(xd.display, xd.root, 0, 0, 1, 1, 0, 0, 0);
    // (Keys held down repeat as presses alone, as Windows sends them, not as a release and a press each time.)
    Bool supported = False;
    XkbSetDetectableAutoRepeat(xd.display, True, &supported);
    XSetLocaleModifiers("");
    xd.im = XOpenIM(xd.display, nullptr, nullptr, nullptr);
    {
        static char none[8] = {0};
        const Pixmap empty = XCreateBitmapFromData(xd.display, xd.root, none, 8, 8);
        XColor black{};
        xd.blank = XCreatePixmapCursor(xd.display, empty, empty, &black, &black, 0, 0);
        XFreePixmap(xd.display, empty);
    }
    // (The desktop's text size, for the client's own windows: its dots to the inch over 96.)
    XrmInitialize();
    if (const char* resources = XResourceManagerString(xd.display)) {
        XrmDatabase db = XrmGetStringDatabase(resources);
        char* type = nullptr;
        XrmValue value{};
        if (db && XrmGetResource(db, "Xft.dpi", "Xft.Dpi", &type, &value) && value.addr) {
            const double dpi = std::atof(value.addr);
            if (dpi > 0) xd.uiScale = std::clamp(std::round(dpi / 96 * 4) / 4, 1.0, 4.0);
        }
        if (db) XrmDestroyDatabase(db);
    }
    return true;
}

// The part of the screen windows may take (the desktop's work area, else the whole screen).
krol::game::Rect workArea() {
    krol::game::Rect area{0, 0, DisplayWidth(xd.display, xd.screen), DisplayHeight(xd.display, xd.screen)};
    Atom type = 0;
    int format = 0;
    unsigned long count = 0, after = 0;
    unsigned char* data = nullptr;
    if (XGetWindowProperty(xd.display, xd.root, xd.netWorkarea, 0, 4, False, XA_CARDINAL, &type, &format, &count, &after, &data) == Success &&
        data && format == 32 && count >= 4) {
        const long* v = reinterpret_cast<const long*>(data);
        if (v[2] > 0 && v[3] > 0) area = {int32_t(v[0]), int32_t(v[1]), int32_t(v[0] + v[2]), int32_t(v[1] + v[3])};
    }
    if (data) XFree(data);
    return area;
}

void setTitle(Window window, const std::string& title) {
    XStoreName(xd.display, window, title.c_str());
    XChangeProperty(xd.display, window, xd.netWmName, xd.utf8String, 8, PropModeReplace,
                    reinterpret_cast<const unsigned char*>(title.data()), int(title.size()));
}

Window makeWindow(const std::string& title, int x, int y, int w, int h, long events) {
    XSetWindowAttributes attributes{};
    attributes.background_pixel = BlackPixel(xd.display, xd.screen);
    attributes.event_mask = events;
    const Window window = XCreateWindow(xd.display, xd.root, x, y, unsigned(w), unsigned(h), 0, CopyFromParent, InputOutput, CopyFromParent,
                                        CWBackPixel | CWEventMask, &attributes);
    setTitle(window, title);
    XClassHint hint{};
    char name[] = "krolmeister", kind[] = "Krolmeister";
    hint.res_name = name;
    hint.res_class = kind;
    XSetClassHint(xd.display, window, &hint);
    XSetWMProtocols(xd.display, window, &xd.wmDelete, 1);
    XSizeHints position{};
    position.flags = PPosition | PSize;
    position.x = x;
    position.y = y;
    position.width = w;
    position.height = h;
    XSetWMNormalHints(xd.display, window, &position);
    return window;
}

// Gives a window the keyboard's focus, where the window manager lets it (an error from the display is let pass).
int ignoreError(Display*, XErrorEvent*) { return 0; }
void takeFocus(Window window) {
    XSync(xd.display, False);
    auto* was = XSetErrorHandler(ignoreError);
    XSetInputFocus(xd.display, window, RevertToParent, CurrentTime);
    XSync(xd.display, False);
    XSetErrorHandler(was);
}

// ── the clipboard ───────────────────────────────────────────────────────────
// What a game copied is offered from a window of the client's own; what is pasted is asked of whoever holds it.
void toClipboard(const std::string& text) {
    xd.clipText = text;
    XSetSelectionOwner(xd.display, xd.clipboard, xd.clipWindow, CurrentTime);
}

// Answers another program asking for what the client holds on the clipboard. Gives true if the event was that.
bool clipboardEvent(const XEvent& e) {
    if (e.type == SelectionClear && e.xselectionclear.window == xd.clipWindow) {
        xd.clipText.clear();
        return true;
    }
    if (e.type != SelectionRequest || e.xselectionrequest.owner != xd.clipWindow) return false;
    const XSelectionRequestEvent& r = e.xselectionrequest;
    XSelectionEvent reply{};
    reply.type = SelectionNotify;
    reply.display = r.display;
    reply.requestor = r.requestor;
    reply.selection = r.selection;
    reply.target = r.target;
    reply.time = r.time;
    reply.property = None;
    const Atom property = r.property == None ? r.target : r.property;
    if (r.target == xd.targets) {
        const Atom offered[] = {xd.targets, xd.utf8String, XA_STRING};
        XChangeProperty(xd.display, r.requestor, property, XA_ATOM, 32, PropModeReplace, reinterpret_cast<const unsigned char*>(offered), 3);
        reply.property = property;
    } else if (r.target == xd.utf8String || r.target == XA_STRING) {
        XChangeProperty(xd.display, r.requestor, property, r.target, 8, PropModeReplace,
                        reinterpret_cast<const unsigned char*>(xd.clipText.data()), int(xd.clipText.size()));
        reply.property = property;
    }
    XSendEvent(xd.display, r.requestor, False, 0, reinterpret_cast<XEvent*>(&reply));
    XFlush(xd.display);
    return true;
}

// The clipboard's text, asked of whoever holds it (waiting at most half a second for the answer).
std::string clipboardText() {
    const Window owner = XGetSelectionOwner(xd.display, xd.clipboard);
    if (owner == None) return {};
    if (owner == xd.clipWindow) return xd.clipText;
    XDeleteProperty(xd.display, xd.clipWindow, xd.clipProperty);
    XConvertSelection(xd.display, xd.clipboard, xd.utf8String, xd.clipProperty, xd.clipWindow, CurrentTime);
    XFlush(xd.display);
    const auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds(500);
    XEvent e;
    for (;;) {
        if (XCheckTypedWindowEvent(xd.display, xd.clipWindow, SelectionNotify, &e)) break;
        if (std::chrono::steady_clock::now() > until) return {};
        pollfd wait{ConnectionNumber(xd.display), POLLIN, 0};
        poll(&wait, 1, 20);
    }
    if (e.xselection.property == None) return {};
    Atom type = 0;
    int format = 0;
    unsigned long count = 0, after = 0;
    unsigned char* data = nullptr;
    std::string text;
    if (XGetWindowProperty(xd.display, xd.clipWindow, xd.clipProperty, 0, 1 << 20, True, AnyPropertyType, &type, &format, &count, &after,
                           &data) == Success && data && format == 8)
        text.assign(reinterpret_cast<const char*>(data), count);
    if (data) XFree(data);
    return text;
}

// ── a picture in a window ───────────────────────────────────────────────────
// A window's pixels, in the display's own order of colors, put on the window through shared memory where the display
// allows it, else sent whole.
class Canvas {
public:
    ~Canvas() { release(); }
    uint32_t* pixels = nullptr;
    int width = 0, height = 0;

    void resize(int w, int h) {
        w = std::max(1, w);
        h = std::max(1, h);
        if (image_ && w == width && h == height) return;
        release();
        width = w;
        height = h;
        if (xd.shm && makeShared()) return;
        pixels = static_cast<uint32_t*>(std::calloc(size_t(w) * size_t(h), 4));
        image_ = XCreateImage(xd.display, xd.visual, unsigned(xd.depth), ZPixmap, 0, reinterpret_cast<char*>(pixels), unsigned(w), unsigned(h), 32, w * 4);
    }
    void put(Window window, GC gc) {
        if (!image_) return;
        if (shared_) XShmPutImage(xd.display, window, gc, image_, 0, 0, 0, 0, unsigned(width), unsigned(height), False);
        else XPutImage(xd.display, window, gc, image_, 0, 0, 0, 0, unsigned(width), unsigned(height));
        // (Waits until the display has drawn it, so that frames do not pile up ahead of it.)
        XSync(xd.display, False);
    }
    // A color in the display's order, from the engine's (red in the lowest byte).
    static uint32_t native(uint32_t p) {
        return (p & 0xFF) << xd.redShift | (p >> 8 & 0xFF) << xd.greenShift | (p >> 16 & 0xFF) << xd.blueShift;
    }

private:
    static int failed_;
    static int onError(Display*, XErrorEvent*) {
        failed_ = 1;
        return 0;
    }
    bool makeShared() {
        image_ = XShmCreateImage(xd.display, xd.visual, unsigned(xd.depth), ZPixmap, nullptr, &info_, unsigned(width), unsigned(height));
        if (!image_) return false;
        info_.shmid = shmget(IPC_PRIVATE, size_t(image_->bytes_per_line) * size_t(height), IPC_CREAT | 0600);
        if (info_.shmid < 0) {
            XDestroyImage(image_);
            image_ = nullptr;
            return false;
        }
        info_.shmaddr = image_->data = static_cast<char*>(shmat(info_.shmid, nullptr, 0));
        info_.readOnly = False;
        failed_ = 0;
        XSync(xd.display, False);
        auto* was = XSetErrorHandler(onError);
        XShmAttach(xd.display, &info_);
        XSync(xd.display, False);
        XSetErrorHandler(was);
        shmctl(info_.shmid, IPC_RMID, nullptr);
        if (failed_ || info_.shmaddr == reinterpret_cast<char*>(-1)) {
            // (A display that cannot share the memory, one on another computer: the pictures are sent whole from now on.)
            if (info_.shmaddr != reinterpret_cast<char*>(-1)) shmdt(info_.shmaddr);
            image_->data = nullptr;
            XDestroyImage(image_);
            image_ = nullptr;
            xd.shm = false;
            return false;
        }
        shared_ = true;
        pixels = reinterpret_cast<uint32_t*>(image_->data);
        return image_->bytes_per_line == width * 4;
    }
    void release() {
        if (!image_) return;
        if (shared_) {
            XShmDetach(xd.display, &info_);
            XSync(xd.display, False);
            image_->data = nullptr;
            XDestroyImage(image_);
            shmdt(info_.shmaddr);
        } else {
            XDestroyImage(image_);  // (frees pixels too)
        }
        image_ = nullptr;
        pixels = nullptr;
        shared_ = false;
    }
    XImage* image_ = nullptr;
    XShmSegmentInfo info_{};
    bool shared_ = false;
};
int Canvas::failed_ = 0;

// ── the client's own windows ────────────────────────────────────────────────
// Drawn by the client itself, in the system's light colors, in Tahoma's stand-in: buttons, check boxes, choices that
// drop down, lists and text. Each window's whole content is drawn again after each thing the player does, from the
// state of the page shown (an immediate-mode interface): a control answers as it is drawn.
krol::game::Typefaces& uiFaces() {
    static krol::game::Typefaces faces;
    static bool made = false;
    if (!made) {
        made = true;
        faces.set("tahoma", embeddedFont("wine-tahoma/tahoma.ttf"));
        faces.set("tahoma-bold", embeddedFont("wine-tahoma/tahomabd.ttf"));
        faces.set("verdana", embeddedFont("dejavu/DejaVuSans.ttf"));
        faces.fallbacks({"verdana"});
        faces.look(krol::game::TextLook::smoothed);
    }
    return faces;
}

constexpr uint32_t rgbOf(uint32_t hex) { return krol::game::rgb(hex >> 16 & 0xFF, hex >> 8 & 0xFF, hex & 0xFF); }

struct Box {
    double x = 0, y = 0, w = 0, h = 0;
    bool has(double px, double py) const { return px >= x && px < x + w && py >= y && py < y + h; }
};

class Ui {
public:
    krol::game::Surface surface;  // the window's content, in the engine's order of colors
    double scale = 1;
    // What the player did since the last drawing, in the window's own units (pixels over the scale).
    double mx = -1, my = -1;
    bool pressed = false, released = false, down = false, doubleClick = false;
    int wheel = 0;                 // notches turned, more than zero away from the player
    std::vector<KeySym> keys;      // keys pressed
    int active = 0;                // the control pressed on, until the button is let go
    int popup = 0;                 // the choice whose list is open
    bool popupBlocks = false;      // (this drawing: the press went to the open list)
    bool again = false;            // the window is drawn again at once (a drawing that stopped part way)

    int px(double v) const { return int(std::lround(v * scale)); }
    krol::game::Rect rect(const Box& b) const { return {px(b.x), px(b.y), px(b.x + b.w), px(b.y + b.h)}; }

    void begin(int width, int height) {
        surface.resize(width, height, rgbOf(0xF0F0F0));
        popupBlocks = false;
        popupChosen_ = -1;
        if (popup && pressed) {
            if (popupBox_.has(mx, my)) popupChosen_ = int((my - popupBox_.y) / kRow);
            else popupChosen_ = -2;
            pressed = false;
            popupBlocks = true;
        }
    }
    void end() {
        if (popup && popupChosen_ != -1) popup = 0;
        if (popup) {
            fill(popupBox_, 0xFFFFFF);
            frame(popupBox_, 0x808080);
            for (size_t i = 0; i < popupOptions_.size(); ++i) {
                const Box row{popupBox_.x + 1, popupBox_.y + double(i) * kRow, popupBox_.w - 2, kRow};
                const bool over = row.has(mx, my);
                if (over) fill(row, 0x0078D7);
                text(Box{row.x + 6, row.y, row.w - 8, row.h}, popupOptions_[i], -1, over ? 0xFFFFFF : 0x000000);
            }
        }
        if (released) active = 0;
        pressed = released = doubleClick = false;
        wheel = 0;
        keys.clear();
    }

    // ── drawing ──
    void fill(const Box& b, uint32_t hex) {
        const krol::game::Rect r = rect(b).clipped(surface.bounds());
        const uint32_t c = rgbOf(hex);
        for (int32_t y = r.top; y < r.bottom; ++y)
            std::fill(surface.pixels.begin() + y * surface.width + r.left, surface.pixels.begin() + y * surface.width + r.right, c);
    }
    void frame(const Box& b, uint32_t hex) {
        const double t = 1 / scale;
        fill(Box{b.x, b.y, b.w, t}, hex);
        fill(Box{b.x, b.y + b.h - t, b.w, t}, hex);
        fill(Box{b.x, b.y, t, b.h}, hex);
        fill(Box{b.x + b.w - t, b.y, t, b.h}, hex);
    }
    // Text in a box, across -1 left, 0 middle, 1 right; down in the middle unless wrapped (then from the top). Gives
    // the height it takes.
    double text(const Box& b, const std::string& s, int alignX, uint32_t hex, bool bold = false, bool wrap = false, double size = 13) {
        const uint32_t color[4] = {255, hex >> 16 & 0xFF, hex >> 8 & 0xFF, hex & 0xFF};
        const krol::game::Rect r = rect(b);
        return uiFaces().draw(&surface, r, s, bold ? "tahoma-bold" : "tahoma", size * scale, r, alignX, wrap ? -1 : 0, wrap, color) / scale;
    }
    // The height a text takes in a width.
    double measure(double width, const std::string& s, double size = 13) {
        const uint32_t color[4] = {0, 0, 0, 0};
        const krol::game::Rect r{0, 0, px(width), 100000};
        return uiFaces().draw(nullptr, r, s, "tahoma", size * scale, r, -1, -1, true, color) / scale;
    }
    void group(const Box& b, const std::string& title) {
        frame(Box{b.x, b.y + 7, b.w, b.h - 7}, 0xDCDCDC);
        const double width = std::min(b.w - 16, textWidth(title) + 8);
        fill(Box{b.x + 6, b.y, width, 15}, 0xF0F0F0);
        text(Box{b.x + 10, b.y, width, 15}, title, -1, 0x000000);
    }
    double textWidth(const std::string& s) {
        const uint32_t color[4] = {0, 0, 0, 0};
        const krol::game::Rect r{0, 0, 100000, 1000};
        double widest = 0;
        uiFaces().draw(nullptr, r, s, "tahoma", 13 * scale, r, -1, -1, false, color, &widest);
        return widest / scale;
    }

    // ── controls ──
    bool over(const Box& b) const { return !popup && b.has(mx, my); }
    bool button(int id, const Box& b, const std::string& label, bool enabled = true, bool main = false) {
        const bool on = enabled && over(b);
        if (pressed && on) active = id;
        const bool clicked = released && active == id && on;
        const bool held = active == id && down && on;
        fill(b, !enabled ? 0xF4F4F4 : held ? 0xCCE4F7 : on ? 0xE5F1FB : 0xE1E1E1);
        frame(b, !enabled ? 0xBFBFBF : held ? 0x005499 : on || main ? 0x0078D7 : 0xADADAD);
        text(b, label, 0, enabled ? 0x000000 : 0x838383);
        return clicked;
    }
    bool checkbox(int id, const Box& b, const std::string& label, bool& value) {
        const bool on = over(b);
        if (pressed && on) active = id;
        const bool clicked = released && active == id && on;
        if (clicked) value = !value;
        const Box mark{b.x, b.y + (b.h - 13) / 2, 13, 13};
        fill(mark, 0xFFFFFF);
        frame(mark, on ? 0x0078D7 : 0x333333);
        if (value) tick(mark);
        text(Box{b.x + 19, b.y, b.w - 19, b.h}, label, -1, 0x000000);
        return clicked;
    }
    bool radio(int id, const Box& b, const std::string& label, bool selected) {
        const bool on = over(b);
        if (pressed && on) active = id;
        const bool clicked = released && active == id && on;
        circle(b.x + 6.5, b.y + b.h / 2, 6.5, on ? 0x0078D7 : 0x333333);
        circle(b.x + 6.5, b.y + b.h / 2, 5.5, 0xFFFFFF);
        if (selected) circle(b.x + 6.5, b.y + b.h / 2, 3.5, 0x000000);
        text(Box{b.x + 19, b.y, b.w - 19, b.h}, label, -1, 0x000000);
        return clicked;
    }
    // A choice among options, the list dropping down when it is clicked. Gives true when the value is changed.
    bool choice(int id, const Box& b, const std::vector<std::string>& options, int& value, bool enabled = true) {
        bool changed = false;
        if (popup == id && popupChosen_ != -1) {
            if (popupChosen_ >= 0 && popupChosen_ < int(options.size()) && popupChosen_ != value) {
                value = popupChosen_;
                changed = true;
            }
        }
        const bool on = enabled && over(b);
        if (pressed && on) active = id;
        if (released && active == id && on) {
            popup = id;
            popupOptions_ = options;
            const double h = kRow * double(options.size()) + 2;
            const double below = b.y + b.h;
            popupBox_ = Box{b.x, below + h <= surface.height / scale ? below : std::max(0.0, b.y - h), b.w, h};
        }
        fill(b, enabled ? 0xFFFFFF : 0xF4F4F4);
        frame(b, !enabled ? 0xBFBFBF : on || popup == id ? 0x0078D7 : 0x808080);
        const std::string shown = value >= 0 && value < int(options.size()) ? options[size_t(value)] : "";
        if (enabled) text(Box{b.x + 6, b.y, b.w - 26, b.h}, shown, -1, 0x000000);
        // (The mark that the list drops down: a small triangle.)
        const double cx = b.x + b.w - 11, cy = b.y + b.h / 2 - 2;
        for (int row = 0; row < 4; ++row) fill(Box{cx - 4 + row, cy + row, 9 - 2.0 * row, 1}, enabled ? 0x333333 : 0xBFBFBF);
        return changed;
    }
    // A list of lines, one chosen. Gives 1 when another is chosen, 2 when one is opened (a double click).
    int list(int id, const Box& b, const std::vector<std::string>& lines, int& chosen, int& first) {
        int result = 0;
        const int shown = std::max(1, int((b.h - 2) / kRow));
        const bool on = over(b);
        if (on && wheel) first -= wheel * 3;
        first = std::clamp(first, 0, std::max(0, int(lines.size()) - shown));
        if (pressed && on) {
            active = id;
            const int at = first + int((my - b.y - 1) / kRow);
            if (at >= 0 && at < int(lines.size())) {
                if (at != chosen) result = 1;
                chosen = at;
                if (doubleClick) result = 2;
            }
        }
        fill(b, 0xFFFFFF);
        frame(b, 0x828790);
        for (int i = 0; i < shown && first + i < int(lines.size()); ++i) {
            const Box row{b.x + 1, b.y + 1 + i * kRow, b.w - 2 - (int(lines.size()) > shown ? 6 : 0), kRow};
            const bool picked = first + i == chosen;
            if (picked) fill(row, 0x0078D7);
            text(Box{row.x + 5, row.y, row.w - 8, row.h}, lines[size_t(first + i)], -1, picked ? 0xFFFFFF : 0x000000);
        }
        if (int(lines.size()) > shown) {
            const double track = b.h - 2, thumb = std::max(12.0, track * shown / double(lines.size()));
            const double at = (track - thumb) * first / double(std::max(1, int(lines.size()) - shown));
            fill(Box{b.x + b.w - 6, b.y + 1 + at, 5, thumb}, 0xC2C2C2);
        }
        return result;
    }
    // Keeps a list's chosen line in view after the keys moved it.
    static void keepInView(const Box& b, int chosen, int& first) {
        const int shown = std::max(1, int((b.h - 2) / kRow));
        if (chosen < first) first = chosen;
        if (chosen >= first + shown) first = chosen - shown + 1;
    }
    bool key(KeySym k) const { return std::find(keys.begin(), keys.end(), k) != keys.end(); }

    static constexpr double kRow = 20;

private:
    void tick(const Box& m) {
        // (A check mark: a short stroke down, then a long one up.)
        for (int i = 0; i < 3; ++i) fill(Box{m.x + 3 + i, m.y + 6 + i, 1.5, 2}, 0x000000);
        for (int i = 0; i < 6; ++i) fill(Box{m.x + 5 + i, m.y + 8 - i, 1.5, 2}, 0x000000);
    }
    void circle(double cx, double cy, double radius, uint32_t hex) {
        const uint32_t c = rgbOf(hex);
        const int x0 = px(cx - radius), x1 = px(cx + radius), y0 = px(cy - radius), y1 = px(cy + radius);
        const double r = radius * scale, mxp = cx * scale, myp = cy * scale;
        for (int y = std::max(0, y0); y <= std::min(surface.height - 1, y1); ++y) {
            for (int x = std::max(0, x0); x <= std::min(surface.width - 1, x1); ++x) {
                const double dx = x + 0.5 - mxp, dy = y + 0.5 - myp;
                if (dx * dx + dy * dy <= r * r) surface.pixels[size_t(y) * size_t(surface.width) + size_t(x)] = c;
            }
        }
    }
    int popupChosen_ = -1;  // (this drawing: the open list's line clicked, -2 a click elsewhere)
    Box popupBox_;
    std::vector<std::string> popupOptions_;
};

// A window of the client's own: its controls drawn by a function, again after each thing the player does, until the
// function says it is done or the window is closed.
class Panel {
public:
    Panel(const std::string& title, double width, double height, Window over = 0) {
        ui.scale = xd.uiScale;
        const int w = ui.px(width), h = ui.px(height);
        const krol::game::Rect area = workArea();
        window = makeWindow(title, area.left + std::max(0, (area.width() - w) / 2), area.top + std::max(0, (area.height() - h) / 3), w, h,
                            ExposureMask | KeyPressMask | ButtonPressMask | ButtonReleaseMask | PointerMotionMask | StructureNotifyMask |
                                LeaveWindowMask);
        // (A fixed size, as a dialog's.)
        XSizeHints size{};
        size.flags = PMinSize | PMaxSize;
        size.min_width = size.max_width = w;
        size.min_height = size.max_height = h;
        XSetWMNormalHints(xd.display, window, &size);
        if (over) XSetTransientForHint(xd.display, window, over);
        gc_ = XCreateGC(xd.display, window, 0, nullptr);
        width_ = w;
        height_ = h;
    }
    ~Panel() {
        XFreeGC(xd.display, gc_);
        XDestroyWindow(xd.display, window);
        XFlush(xd.display);
    }
    void show() {
        XMapRaised(xd.display, window);
        XFlush(xd.display);
    }
    void hide() {
        XUnmapWindow(xd.display, window);
        XFlush(xd.display);
    }
    // Draws with frame until it gives false; a click on the window's close button is the key Escape.
    void run(const std::function<bool(Ui&)>& frame) {
        show();
        bool going = true;
        auto draw = [&] {
            ui.begin(width_, height_);
            going = frame(ui);
            ui.end();
            canvas_.resize(width_, height_);
            for (size_t i = 0; i < ui.surface.pixels.size() && i < size_t(canvas_.width) * size_t(canvas_.height); ++i)
                canvas_.pixels[i] = Canvas::native(ui.surface.pixels[i]);
            canvas_.put(window, gc_);
        };
        draw();
        while (going && std::exchange(ui.again, false)) draw();
        while (going) {
            XEvent e;
            XNextEvent(xd.display, &e);
            if (clipboardEvent(e)) continue;
            if (e.xany.window != window) continue;
            switch (e.type) {
                case Expose:
                    if (e.xexpose.count == 0) canvas_.put(window, gc_);
                    continue;
                case MapNotify:
                    // (The window takes the keyboard's focus as it is shown, as a dialog does.)
                    takeFocus(window);
                    continue;
                case ConfigureNotify:
                    if (e.xconfigure.width != width_ || e.xconfigure.height != height_) {
                        width_ = e.xconfigure.width;
                        height_ = e.xconfigure.height;
                        break;
                    }
                    continue;
                case MotionNotify: {
                    // (Only the latest of the moves waiting.)
                    XEvent next;
                    while (XCheckTypedWindowEvent(xd.display, window, MotionNotify, &next)) e = next;
                    ui.mx = e.xmotion.x / ui.scale;
                    ui.my = e.xmotion.y / ui.scale;
                    break;
                }
                case LeaveNotify:
                    ui.mx = ui.my = -1;
                    break;
                case ButtonPress:
                    ui.mx = e.xbutton.x / ui.scale;
                    ui.my = e.xbutton.y / ui.scale;
                    if (e.xbutton.button == Button4) ++ui.wheel;
                    else if (e.xbutton.button == Button5) --ui.wheel;
                    else if (e.xbutton.button == Button1) {
                        ui.pressed = ui.down = true;
                        ui.doubleClick = e.xbutton.time - lastPress_ < 500 && std::abs(e.xbutton.x - lastX_) <= 4 && std::abs(e.xbutton.y - lastY_) <= 4;
                        lastPress_ = ui.doubleClick ? 0 : e.xbutton.time;
                        lastX_ = e.xbutton.x;
                        lastY_ = e.xbutton.y;
                    } else {
                        continue;
                    }
                    break;
                case ButtonRelease:
                    if (e.xbutton.button != Button1) continue;
                    ui.mx = e.xbutton.x / ui.scale;
                    ui.my = e.xbutton.y / ui.scale;
                    ui.released = true;
                    ui.down = false;
                    break;
                case KeyPress:
                    ui.keys.push_back(XLookupKeysym(&e.xkey, 0));
                    break;
                case ClientMessage:
                    if (Atom(e.xclient.data.l[0]) != xd.wmDelete) continue;
                    ui.popup = 0;
                    ui.keys.push_back(XK_Escape);
                    break;
                default:
                    continue;
            }
            draw();
            while (going && std::exchange(ui.again, false)) draw();
        }
    }

    Window window = 0;
    Ui ui;

private:
    GC gc_ = nullptr;
    Canvas canvas_;
    int width_ = 0, height_ = 0;
    Time lastPress_ = 0;
    int lastX_ = 0, lastY_ = 0;
};

// A message in a window of its own, with buttons; gives the one pressed (Enter the first, Escape the last).
int messageBox(const std::string& text, const std::string& caption, const std::vector<std::string>& buttons = {"OK"}, Window over = 0) {
    double height = 0;
    {
        Ui measuring;
        measuring.scale = xd.uiScale;
        height = measuring.measure(400, text);
    }
    Panel panel(caption, 440, std::min(560.0, height + 80), over);
    int chosen = int(buttons.size()) - 1;
    panel.run([&](Ui& ui) {
        const double h = ui.surface.height / ui.scale;
        ui.text(Box{20, 18, 400, h - 70}, text, -1, 0x000000, false, true);
        double x = 440 - 20 - 90.0 * double(buttons.size()) + 10;
        for (size_t i = 0; i < buttons.size(); ++i, x += 90) {
            if (ui.button(int(i) + 1, Box{x, h - 40, 80, 26}, buttons[i], true, i == 0)) {
                chosen = int(i);
                return false;
            }
        }
        if (ui.key(XK_Return) || ui.key(XK_KP_Enter)) {
            chosen = 0;
            return false;
        }
        return !ui.key(XK_Escape);
    });
    return chosen;
}

// ── choosing files ──────────────────────────────────────────────────────────
enum class Choosing { Package, Folder, SaveFile };

// A file or folder chosen in the client's own window: the folders and the files of the kind looked for, one folder
// at a time. A save file is named as suggested, in the folder chosen.
fs::path browse(Choosing kind, const std::string& title, const fs::path& start, const std::string& suggested, Window over) {
    std::error_code failed;
    fs::path folder = fs::is_directory(start, failed) ? start : userHome();
    fs::path result;
    int chosen = 0, first = 0;
    std::vector<fs::path> entries;
    std::vector<std::string> lines;
    auto read = [&] {
        entries.clear();
        lines.clear();
        std::vector<fs::path> folders, files;
        for (const auto& entry : fs::directory_iterator(folder, fs::directory_options::skip_permission_denied, failed)) {
            const std::string name = pathText(entry.path().filename());
            if (name.empty() || name[0] == '.') continue;
            if (entry.is_directory(failed)) folders.push_back(entry.path());
            else if (kind == Choosing::Package && entry.path().extension() == ".krolpkg") files.push_back(entry.path());
        }
        std::sort(folders.begin(), folders.end());
        std::sort(files.begin(), files.end());
        if (folder.has_parent_path() && folder != folder.root_path()) {
            entries.push_back(folder.parent_path());
            lines.push_back("..");
        }
        for (const fs::path& p : folders) {
            entries.push_back(p);
            lines.push_back(pathText(p.filename()) + "/");
        }
        for (const fs::path& p : files) {
            entries.push_back(p);
            lines.push_back(pathText(p.filename()));
        }
        chosen = 0;
        first = 0;
    };
    read();
    Panel panel(title, 560, 480, over);
    const std::string action = kind == Choosing::Package ? "Open" : kind == Choosing::Folder ? "Use this folder" : "Save here";
    panel.run([&](Ui& ui) {
        ui.text(Box{12, 8, 536, 20}, pathText(folder), -1, 0x000000, true);
        const Box listBox{12, 32, 536, 362};
        const int clicked = ui.list(1, listBox, lines, chosen, first);
        if (ui.key(XK_Up) && chosen > 0) Ui::keepInView(listBox, --chosen, first);
        if (ui.key(XK_Down) && chosen + 1 < int(lines.size())) Ui::keepInView(listBox, ++chosen, first);
        const bool open = clicked == 2 || ui.key(XK_Return) || ui.key(XK_KP_Enter);
        if (kind == Choosing::SaveFile) ui.text(Box{12, 400, 536, 20}, "Saved as: " + suggested, -1, 0x333333);
        const bool picked = chosen >= 0 && chosen < int(entries.size());
        const bool fileChosen = picked && !fs::is_directory(entries[size_t(chosen)], failed);
        const bool home = ui.button(2, Box{12, 440, 80, 28}, "Home");
        const bool act = ui.button(3, Box{354, 440, 104, 28}, action, kind != Choosing::Package || fileChosen, true);
        const bool cancel = ui.button(4, Box{468, 440, 80, 28}, "Cancel") || ui.key(XK_Escape);
        // (What was asked is done after the whole window is drawn, so that every control is there in this drawing.)
        if (cancel) return false;
        if (open && picked) {
            const fs::path p = entries[size_t(chosen)];
            if (!fs::is_directory(p, failed)) {
                result = p;
                return false;
            }
            folder = p;
            read();
        } else if (home) {
            folder = userHome();
            read();
        } else if (act) {
            if (kind == Choosing::Package) result = entries[size_t(chosen)];
            else if (kind == Choosing::Folder) result = folder;
            else result = folder / suggested;
            return false;
        }
        return true;
    });
    return result;
}

// A file or folder chosen with zenity or kdialog where one is installed, else in the client's own window.
fs::path chooseFile(Choosing kind, const std::string& title, const fs::path& start, const std::string& suggested, Window over) {
    const std::string zenity = findProgram("zenity"), kdialog = zenity.empty() ? findProgram("kdialog") : std::string();
    const std::string from = pathText(start.empty() ? userHome() : start);
    std::optional<std::string> got;
    if (!zenity.empty()) {
        std::vector<std::string> args{zenity, "--file-selection", "--title=" + title};
        if (kind == Choosing::Package) {
            args.push_back("--file-filter=Krolmeister game packages (*.krolpkg) | *.krolpkg");
            args.push_back("--file-filter=All files | *");
            args.push_back("--filename=" + from + "/");
        } else if (kind == Choosing::Folder) {
            args.push_back("--directory");
            args.push_back("--filename=" + from + "/");
        } else {
            args.push_back("--save");
            args.push_back("--confirm-overwrite");
            args.push_back("--file-filter=Krolmeister saved games (*.krolsave) | *.krolsave");
            args.push_back("--filename=" + from + "/" + suggested);
        }
        got = runForOutput(args);
    } else if (!kdialog.empty()) {
        std::vector<std::string> args{kdialog, "--title", title};
        if (kind == Choosing::Package) args.insert(args.end(), {"--getopenfilename", from, "*.krolpkg|Krolmeister game packages"});
        else if (kind == Choosing::Folder) args.insert(args.end(), {"--getexistingdirectory", from});
        else args.insert(args.end(), {"--getsavefilename", from + "/" + suggested, "*.krolsave|Krolmeister saved games"});
        got = runForOutput(args);
    } else {
        return browse(kind, title, start, suggested, over);
    }
    if (!got || got->empty()) return {};
    fs::path chosen = textPath(*got);
    if (kind == Choosing::SaveFile && chosen.extension() != ".krolsave") chosen += ".krolsave";
    return chosen;
}

// ── sound ───────────────────────────────────────────────────────────────────
// The game's mixer is drawn on by a thread of its own and played through PulseAudio (which PipeWire serves too) or
// ALSA, whichever is found first as the program runs: 44,100 frames a second, two channels of 16 bits, in pieces of
// 1,024 frames with some 93 thousandths of a second held ahead.
class Sound {
public:
    // Gives false when no output could be opened (the mixer then takes the game's clock; see Mixer::setGameClock).
    bool start(krol::game::Mixer* mixer, std::string& said) {
        stop();
        if (!openPulse() && !openAlsa()) {
            said += "no sound output: neither PulseAudio (libpulse-simple.so.0) nor ALSA (libasound.so.2) could be opened\n";
            return false;
        }
        said += std::string("sound output: ") + (pulse_ ? "PulseAudio" : "ALSA") + "\n";
        mixer_ = mixer;
        running_ = true;
        thread_ = std::thread([this] { run(); });
        return true;
    }
    void stop() {
        running_ = false;
        if (thread_.joinable()) thread_.join();
        if (pulse_) pulseFree_(pulse_);
        if (alsa_) alsaClose_(alsa_);
        pulse_ = nullptr;
        alsa_ = nullptr;
        mixer_ = nullptr;
    }
    ~Sound() { stop(); }

private:
    static constexpr int kRate = 44100, kFrames = 1024, kAhead = 4;
    // (PulseAudio's simple interface and ALSA's, as their libraries declare them.)
    struct PulseSpec {
        int format;
        uint32_t rate;
        uint8_t channels;
    };
    struct PulseBuffer {
        uint32_t maxlength, tlength, prebuf, minreq, fragsize;
    };
    using PulseNew = void* (*)(const char*, const char*, int, const char*, const char*, const PulseSpec*, const void*, const PulseBuffer*, int*);
    using PulseWrite = int (*)(void*, const void*, size_t, int*);
    using PulseFree = void (*)(void*);
    using AlsaOpen = int (*)(void**, const char*, int, int);
    using AlsaSetParams = int (*)(void*, int, int, unsigned, unsigned, int, unsigned);
    using AlsaWrite = long (*)(void*, const void*, unsigned long);
    using AlsaRecover = int (*)(void*, int, int);
    using AlsaClose = int (*)(void*);

    bool openPulse() {
        void* library = dlopen("libpulse-simple.so.0", RTLD_NOW | RTLD_LOCAL);
        if (!library) return false;
        auto make = reinterpret_cast<PulseNew>(dlsym(library, "pa_simple_new"));
        pulseWrite_ = reinterpret_cast<PulseWrite>(dlsym(library, "pa_simple_write"));
        pulseFree_ = reinterpret_cast<PulseFree>(dlsym(library, "pa_simple_free"));
        if (!make || !pulseWrite_ || !pulseFree_) return false;
        const PulseSpec spec{3 /* PA_SAMPLE_S16LE */, kRate, 2};
        const PulseBuffer buffer{uint32_t(-1), kFrames * kAhead * 4, uint32_t(-1), uint32_t(-1), uint32_t(-1)};
        int error = 0;
        pulse_ = make(nullptr, "Krolmeister", 1 /* PA_STREAM_PLAYBACK */, nullptr, "Game", &spec, nullptr, &buffer, &error);
        return pulse_ != nullptr;
    }
    bool openAlsa() {
        void* library = dlopen("libasound.so.2", RTLD_NOW | RTLD_LOCAL);
        if (!library) return false;
        auto open = reinterpret_cast<AlsaOpen>(dlsym(library, "snd_pcm_open"));
        auto setParams = reinterpret_cast<AlsaSetParams>(dlsym(library, "snd_pcm_set_params"));
        alsaWrite_ = reinterpret_cast<AlsaWrite>(dlsym(library, "snd_pcm_writei"));
        alsaRecover_ = reinterpret_cast<AlsaRecover>(dlsym(library, "snd_pcm_recover"));
        alsaClose_ = reinterpret_cast<AlsaClose>(dlsym(library, "snd_pcm_close"));
        if (!open || !setParams || !alsaWrite_ || !alsaRecover_ || !alsaClose_) return false;
        if (open(&alsa_, "default", 0 /* playback */, 0) < 0) {
            alsa_ = nullptr;
            return false;
        }
        // (16-bit little-endian, interleaved, resampled by ALSA where the device needs it.)
        if (setParams(alsa_, 2 /* S16_LE */, 3 /* RW_INTERLEAVED */, 2, kRate, 1, 1000000u * kFrames * kAhead / kRate) < 0) {
            alsaClose_(alsa_);
            alsa_ = nullptr;
            return false;
        }
        return true;
    }
    void run() {
        std::vector<int16_t> samples(kFrames * 2);
        while (running_) {
            std::fill(samples.begin(), samples.end(), int16_t(0));
            mixer_->mix(samples.data(), kFrames, kRate);
            if (pulse_) {
                int error = 0;
                if (pulseWrite_(pulse_, samples.data(), samples.size() * 2, &error) < 0) break;
            } else {
                const int16_t* at = samples.data();
                unsigned long left = kFrames;
                while (left && running_) {
                    const long wrote = alsaWrite_(alsa_, at, left);
                    if (wrote < 0) {
                        if (alsaRecover_(alsa_, int(wrote), 1) < 0) return;
                        continue;
                    }
                    at += wrote * 2;
                    left -= static_cast<unsigned long>(wrote);
                }
            }
        }
    }
    void* pulse_ = nullptr;
    PulseWrite pulseWrite_ = nullptr;
    PulseFree pulseFree_ = nullptr;
    void* alsa_ = nullptr;
    AlsaWrite alsaWrite_ = nullptr;
    AlsaRecover alsaRecover_ = nullptr;
    AlsaClose alsaClose_ = nullptr;
    krol::game::Mixer* mixer_ = nullptr;
    std::thread thread_;
    std::atomic<bool> running_{false};
};

// ── the keyboard ────────────────────────────────────────────────────────────
// A key by its Windows number (input/keyboard.h), from the key's own symbol (the one it shows unshifted, so that a
// key goes up as the number it went down as); 0 for a key the games do not know.
int windowsKey(KeySym k) {
    if (k >= XK_a && k <= XK_z) return int('A' + (k - XK_a));
    if (k >= XK_A && k <= XK_Z) return int('A' + (k - XK_A));
    if (k >= XK_0 && k <= XK_9) return int('0' + (k - XK_0));
    if (k >= XK_F1 && k <= XK_F1 + 23) return int(112 + (k - XK_F1));  // (F1 to F24)
    if (k >= XK_KP_0 && k <= XK_KP_9) return int(96 + (k - XK_KP_0));
    switch (k) {
        case XK_BackSpace: return 8;
        case XK_Tab: case XK_ISO_Left_Tab: return 9;
        case XK_KP_Begin: case XK_Clear: return 12;
        case XK_Return: case XK_KP_Enter: return 13;
        case XK_Shift_L: case XK_Shift_R: return 16;
        case XK_Control_L: case XK_Control_R: return 17;
        case XK_Pause: return 19;
        case XK_Caps_Lock: return 20;
        case XK_Escape: return 27;
        case XK_space: return 32;
        case XK_Prior: case XK_KP_Prior: return 33;
        case XK_Next: case XK_KP_Next: return 34;
        case XK_End: case XK_KP_End: return 35;
        case XK_Home: case XK_KP_Home: return 36;
        case XK_Left: case XK_KP_Left: return 37;
        case XK_Up: case XK_KP_Up: return 38;
        case XK_Right: case XK_KP_Right: return 39;
        case XK_Down: case XK_KP_Down: return 40;
        case XK_Print: return 44;
        case XK_Insert: case XK_KP_Insert: return 45;
        case XK_Delete: case XK_KP_Delete: return 46;
        case XK_Super_L: return 91;
        case XK_Super_R: return 92;
        case XK_Menu: return 93;
        case XK_KP_Multiply: return 106;
        case XK_KP_Add: return 107;
        case XK_KP_Separator: return 108;
        case XK_KP_Subtract: return 109;
        case XK_KP_Decimal: return 110;
        case XK_KP_Divide: return 111;
        case XK_Num_Lock: return 144;
        case XK_Scroll_Lock: return 145;
        case XK_semicolon: return 186;
        case XK_equal: return 187;
        case XK_comma: return 188;
        case XK_minus: return 189;
        case XK_period: return 190;
        case XK_slash: return 191;
        case XK_grave: return 192;
        case XK_bracketleft: return 219;
        case XK_backslash: return 220;
        case XK_bracketright: return 221;
        case XK_apostrophe: return 222;
        case XK_less: return 226;
        default: return 0;
    }
}

// The key's number for an event: its unshifted symbol, or, on the number pad with Num Lock on, its figure.
int windowsKeyOf(XKeyEvent& e) {
    KeySym k = XkbKeycodeToKeysym(xd.display, KeyCode(e.keycode), 0, 0);
    if (k >= XK_KP_Space && k <= XK_KP_Delete && (e.state & Mod2Mask)) {
        const KeySym figure = XkbKeycodeToKeysym(xd.display, KeyCode(e.keycode), 0, 1);
        if (figure >= XK_KP_0 && figure <= XK_KP_9) k = figure;
        if (figure == XK_KP_Decimal || figure == XK_KP_Separator) k = figure;
    }
    return windowsKey(k);
}

// ── the game's window ───────────────────────────────────────────────────────
struct Play {
    Session* session = nullptr;
    Window window = 0;
    GC gc = nullptr;
    XIC ic = nullptr;
    int width = 0, height = 0;
    bool open = false;
    bool fullScreen = false;
    krol::game::Rect picture{};  // where the game's picture lies in the window
    bool left = false, right = false;
    int gx = 0, gy = 0;
    bool minimized = false;
    bool inactive = false;  // the window without the focus: see Settings::background
    Canvas canvas;
} play;

// The programs' boxes over the game with the hidden DebugOutput setting on (game/program_box.h): a box of the client's
// own over the game's window with the program's caption, text and OK, as the originals show theirs. It waits until OK,
// the game's frame waiting with it, so the game is paused while it is up.
class WindowBoxes : public krol::game::BoxShower {
public:
    void show(const std::string& text, const std::string& caption, Mark) override { messageBox(text, caption, {"OK"}, play.window); }
};

// The game's picture as large as the window takes, its shape kept, in the middle (or at whole times its size).
void placePicture() {
    const auto& s = play.session->screen();
    const int cw = play.width, ch = play.height;
    if (cw <= 0 || ch <= 0 || s.width <= 0 || s.height <= 0) return;
    double scale = std::min(double(cw) / s.width, double(ch) / s.height);
    // (Whole times, where they fit and the picture is not smoothed: no point is drawn wider than another.)
    if (!settings.smooth && scale >= 1) scale = std::floor(scale);
    const int w = int(s.width * scale), h = int(s.height * scale);
    play.picture = krol::game::Rect{(cw - w) / 2, (ch - h) / 2, (cw - w) / 2 + w, (ch - h) / 2 + h};
}

void drawPicture() {
    const auto& frame = play.session->screen();
    const krol::game::Rect& p = play.picture;
    const int shownWidth = p.width(), shownHeight = p.height();
    play.canvas.resize(play.width, play.height);
    std::fill(play.canvas.pixels, play.canvas.pixels + size_t(play.canvas.width) * size_t(play.canvas.height), 0u);
    if (shownWidth <= 0 || shownHeight <= 0 || frame.width <= 0 || frame.height <= 0) {
        play.canvas.put(play.window, play.gc);
        return;
    }
    bool smooth = settings.smooth;
#if KROL_NEO
    // (A NEO game drawn smaller than its screen is always smoothed, so that its text stays whole.)
    if (play.session->neo && (shownWidth < frame.width || shownHeight < frame.height)) smooth = true;
#endif
    // (The picture at the size it is shown: with native-resolution text, DD-033, the frame with its letters left out
    // where they show and the letters drawn again at that size; see game/native_text.h. Otherwise the frame alone,
    // enlarged the same way.)
    krol::game::NativeText text;
    if (play.session->textLook == krol::game::TextLook::native) text = krol::game::nativeText(frame, frame.bounds(), shownWidth, shownHeight);
    if (text.patches.empty()) {
        text.base = frame;
        text.width = shownWidth;
        text.height = shownHeight;
        text.patches.clear();
    }
    const krol::game::Surface shown =
        shownWidth == frame.width && shownHeight == frame.height && text.patches.empty() ? frame : krol::game::composeNative(text, smooth);
    const int cw = play.canvas.width;
    for (int y = 0; y < shown.height && p.top + y < play.canvas.height; ++y) {
        if (p.top + y < 0) continue;
        const uint32_t* from = &shown.pixels[size_t(y) * size_t(shown.width)];
        uint32_t* to = play.canvas.pixels + size_t(p.top + y) * size_t(cw) + size_t(std::max(0, p.left));
        const int count = std::min(shown.width, cw - std::max(0, p.left));
        for (int x = 0; x < count; ++x) to[x] = Canvas::native(from[x]);
    }
    play.canvas.put(play.window, play.gc);
}

void askFullScreen(bool on) {
    XEvent e{};
    e.xclient.type = ClientMessage;
    e.xclient.window = play.window;
    e.xclient.message_type = xd.netWmState;
    e.xclient.format = 32;
    e.xclient.data.l[0] = on ? 1 : 0;  // (_NET_WM_STATE_ADD or _REMOVE)
    e.xclient.data.l[1] = long(xd.netWmStateFullscreen);
    e.xclient.data.l[3] = 1;
    XSendEvent(xd.display, xd.root, False, SubstructureNotifyMask | SubstructureRedirectMask, &e);
    XFlush(xd.display);
}

void setFullScreen(bool on) {
    // (The game is told, so that its own options show the mode: full screen keeps whichever full-screen choice it had.)
#if KROL_EMULATION
    if (play.session && play.session->lua) {
        const int was = play.session->lua->windowMode();
        play.session->lua->setWindowMode(on ? (was == 2 ? 0 : was) : 2);
    }
    if (play.session && play.session->classic) play.session->classic->setFullScreen(on);
#endif
    if (on == play.fullScreen) return;
    play.fullScreen = on;
    askFullScreen(on);
}

// The pointer's place in the game's own points.
void pointerAt(int x, int y) {
    const auto& s = play.session->screen();
    const krol::game::Rect& p = play.picture;
    const int w = std::max(1, p.width()), h = std::max(1, p.height());
    play.gx = std::clamp(int((x - p.left) * int64_t(s.width) / w), 0, s.width - 1);
    play.gy = std::clamp(int((y - p.top) * int64_t(s.height) / h), 0, s.height - 1);
    play.session->pointer(play.gx, play.gy, play.left, play.right);
}

// A point of the game's own (the middle of that pixel) in the window, for moving the system's pointer there.
void windowPoint(int gx, int gy, int& x, int& y) {
    const auto& s = play.session->screen();
    const krol::game::Rect& p = play.picture;
    x = int(p.left + (int64_t(gx) * 2 + 1) * p.width() / (int64_t(std::max(1, s.width)) * 2));
    y = int(p.top + (int64_t(gy) * 2 + 1) * p.height() / (int64_t(std::max(1, s.height)) * 2));
}

// Games 12 to 15 hold the pointer to a conversation's pop-up and move it, as their programs do with the system's
// pointer each frame (Engine::pointerHold, takePointerMove): a move the game makes is made, and the pointer, while it is
// over the game's picture, is put back inside the pop-up. Only while the window has the focus; a pointer outside the
// picture is left free.
void holdPointer() {
#if KROL_EMULATION
    Session* session = play.session;
    if (!session || !session->classic || play.inactive || play.minimized) return;
    int32_t mx = 0, my = 0;
    if (session->classic->takePointerMove(mx, my)) {
        int x = 0, y = 0;
        windowPoint(mx, my, x, y);
        XWarpPointer(xd.display, None, play.window, 0, 0, 0, 0, x, y);
    }
    krol::game::Rect area;
    if (!session->classic->pointerHold(area)) return;
    Window rootBack = 0, child = 0;
    int rx = 0, ry = 0, wx = 0, wy = 0;
    unsigned mask = 0;
    if (!XQueryPointer(xd.display, play.window, &rootBack, &child, &rx, &ry, &wx, &wy, &mask)) return;
    const krol::game::Rect& p = play.picture;
    if (wx < p.left || wx >= p.right || wy < p.top || wy >= p.bottom) return;
    const auto& s = session->screen();
    const int w = std::max(1, p.width()), h = std::max(1, p.height());
    const int gx = int((wx - p.left) * int64_t(s.width) / w), gy = int((wy - p.top) * int64_t(s.height) / h);
    const int hx = std::clamp(gx, area.left, area.right), hy = std::clamp(gy, area.top, area.bottom);
    if (hx == gx && hy == gy) return;
    int x = 0, y = 0;
    windowPoint(hx, hy, x, y);
    XWarpPointer(xd.display, None, play.window, 0, 0, 0, 0, x, y);
#endif
}

void closeGameWindow() {
    if (!play.window) return;
    if (play.ic) XDestroyIC(play.ic);
    XFreeGC(xd.display, play.gc);
    XDestroyWindow(xd.display, play.window);
    XFlush(xd.display);
    play.ic = nullptr;
    play.gc = nullptr;
    play.window = 0;
    play.open = false;
}

// A key going down or up in the game's window: the keys the client keeps for itself (F11 and Alt+Enter, full screen
// or a window), then the key to the game, by its Windows number, and the characters it types. As on Windows, keys
// pressed with Alt held go to no game but F10.
void gameKey(XKeyEvent& e, bool down) {
    Session* session = play.session;
    const KeySym plain = XkbKeycodeToKeysym(xd.display, KeyCode(e.keycode), 0, 0);
    const bool alt = (e.state & Mod1Mask) != 0;
    if (down && plain == XK_F11) {
        setFullScreen(!play.fullScreen);
        return;
    }
    if (down && alt && (plain == XK_Return || plain == XK_KP_Enter)) {
        setFullScreen(!play.fullScreen);
        return;
    }
    if (plain == XK_Alt_L || plain == XK_Alt_R || plain == XK_Meta_L || plain == XK_Meta_R || plain == XK_ISO_Level3_Shift) return;
    if (alt && plain != XK_F10) return;
    const int code = windowsKeyOf(e);
    if (code) {
        // (A scripted game's text box may paste with Ctrl+V or Shift+Insert: it is told what the clipboard holds.)
#if KROL_EMULATION
        if (session->lua && down && (code == 'V' || code == 45)) session->lua->setClipboardText(clipboardText());
#endif
        session->keyboard.key(code, down);
        session->keysToGame();
    }
    if (!down) return;
    // Characters as typed, in the keyboard's own layout. (Backspace, Enter and other controls are typed by the keys
    // themselves.)
    char text[64] = {};
    KeySym typed = 0;
    Status status = 0;
    int length = play.ic ? Xutf8LookupString(play.ic, &e, text, int(sizeof(text)) - 1, &typed, &status)
                         : XLookupString(&e, text, int(sizeof(text)) - 1, &typed, nullptr);
    if (play.ic && status != XLookupChars && status != XLookupBoth) length = 0;
    const auto* bytes = reinterpret_cast<const uint8_t*>(text);
    for (int i = 0; i < length;) {
        uint32_t c = bytes[i];
        int more = c < 0x80 ? 0 : c < 0xE0 ? 1 : c < 0xF0 ? 2 : 3;
        if (more) c &= 0x3F >> more;
        ++i;
        for (; more > 0 && i < length; --more, ++i) c = c << 6 | (bytes[i] & 0x3F);
        if (c >= 0x20 && c != 0x7F) {
            session->keyboard.character(c);
            session->keysToGame();
        }
    }
}

void gameEvent(XEvent& e) {
    Session* session = play.session;
    switch (e.type) {
        case ConfigureNotify:
            if (e.xconfigure.width != play.width || e.xconfigure.height != play.height) {
                play.width = e.xconfigure.width;
                play.height = e.xconfigure.height;
                placePicture();
            }
            break;
        case Expose:
            break;
        case MapNotify:
            play.minimized = false;
            break;
        case UnmapNotify:
            play.minimized = true;
            break;
        case MotionNotify:
            pointerAt(e.xmotion.x, e.xmotion.y);
            break;
        case LeaveNotify:
            // (A scripted game's MouseLeave.)
#if KROL_EMULATION
            if (e.xcrossing.mode == NotifyNormal && session->lua) session->lua->pointerLeft();
#endif
            break;
        case ButtonPress:
        case ButtonRelease: {
            const bool pressedNow = e.type == ButtonPress;
            const unsigned button = e.xbutton.button;
            if (button == Button4 || button == Button5) {
                // (Three lines a notch, a turn toward the player going down the list.)
                if (pressedNow) {
                    const int delta = button == Button4 ? 120 : -120;
                    session->wheel(-delta * 3 / 120);
                    session->wheelTurned(delta, 3);
                }
                break;
            }
            if (button == Button1) play.left = pressedNow;
            else if (button == Button3) play.right = pressedNow;
            else break;
            // (A scripted game knows a double click by a time and a box: half a second and four points, the usual.)
#if KROL_EMULATION
            if (session->lua && pressedNow) session->lua->setDoubleClick(500, 4, 4);
#endif
            pointerAt(e.xbutton.x, e.xbutton.y);
            break;
        }
        case KeyPress:
            gameKey(e.xkey, true);
            break;
        case KeyRelease:
            gameKey(e.xkey, false);
            break;
        case FocusIn:
        case FocusOut: {
            if (e.xfocus.mode == NotifyGrab || e.xfocus.mode == NotifyUngrab) break;
            // (In the background, as the settings say: the game stops, or only its sound, or nothing.)
            play.inactive = e.type == FocusOut;
            if (play.ic) {
                if (play.inactive) XUnsetICFocus(play.ic);
                else XSetICFocus(play.ic);
            }
            // (Every key still down is let go: its release goes to the window that has the focus now.)
            if (play.inactive) {
                session->keyboard.releaseAll();
                session->keysToGame();
            }
            session->mixer().setPaused(play.inactive && settings.background == 0);
            session->mixer().setHeard(!(play.inactive && settings.background == 1));
            // (A scripted game is told its window's activation: game 32's "window just activated".)
#if KROL_EMULATION
            if (session->lua) session->lua->windowActive(!play.inactive);
#endif
            break;
        }
        case ClientMessage:
            if (Atom(e.xclient.data.l[0]) != xd.wmDelete) break;
            // (A scripted game is asked to be left, as its own quit button asks it; it may first ask whether to save,
            // and is left when it says so. Any other game, or none, closes at once.)
#if KROL_EMULATION
            if (session->lua && !session->quitAsked()) {
                session->lua->askToLeave();
                break;
            }
#endif
            play.open = false;
            break;
    }
}

Session::Platform linuxPlatform(const std::shared_ptr<WindowBoxes>& boxes) {
    Session::Platform platform;
    platform.typeface = embeddedFont;
    for (const char* variable : {"LC_ALL", "LC_MESSAGES", "LANG"}) {
        const char* value = std::getenv(variable);
        if (value && *value) {
            platform.language = languageTag(value);
            break;
        }
    }
    platform.openLink = [](const std::string& url) {
        const std::string opener = findProgram("xdg-open");
        return !opener.empty() && startDetached({opener, url});
    };
    platform.boxes = boxes;
    // (The question before a package with unrecognized content is opened.)
    platform.askUnrecognized = [] {
        return messageBox("This package contains executable content that Krolmeister does not recognize. Open it only if you trust where it came from.",
                          "Unrecognized content", {"Open anyway", "Cancel"}) == 0;
    };
    return platform;
}

// Plays a game in a window until it is left. Gives what it had to say if it could not be opened.
std::string playGame(const fs::path& packagePath) {
    Session session;
    const auto boxes = std::make_shared<WindowBoxes>();
    const fs::path work = dataFolder() / "work" / packagePath.stem();
    try {
        session.open(packagePath, work, saveFileFor(packagePath), linuxPlatform(boxes));
    } catch (const Session::Declined&) {
        return "";
    } catch (const std::exception& ex) {
        return ex.what();
    }
    // (Remembered among the games played, with its title.)
    if (Game* g = gameFor(packagePath)) {
        g->title = session.title;
    } else {
        settings.games.insert(settings.games.begin(), Game{packagePath, session.title, {}});
    }
    saveClientSettings();

    // The window: at whole times the game's size, or fitted to most of the screen.
    const auto& s = session.screen();
    const krol::game::Rect area = workArea();
    const int aw = area.width(), ah = area.height();
    int cw = s.width, ch = s.height;
    if (settings.size == 0) {
        const double scale = std::min(aw * 0.9 / s.width, ah * 0.9 / s.height);
        cw = int(s.width * scale);
        ch = int(s.height * scale);
    } else {
        cw = s.width * settings.size;
        ch = s.height * settings.size;
#if KROL_NEO
        // (A NEO game's screen may be large: at whole times its size beyond the screen, it is fitted instead.)
        if (session.neo && (cw > aw || ch > ah)) {
            const double scale = std::min(aw * 0.9 / s.width, ah * 0.9 / s.height);
            cw = int(s.width * scale);
            ch = int(s.height * scale);
        }
#endif
    }
    play.session = &session;
    play.width = cw;
    play.height = ch;
    play.fullScreen = false;
    play.minimized = play.inactive = play.left = play.right = false;
    const std::string caption = ownApp ? session.title : "Krolmeister — " + session.title;
    play.window = makeWindow(caption, area.left + std::max(0, (aw - cw) / 2), area.top + std::max(0, (ah - ch) / 2), cw, ch,
                             ExposureMask | KeyPressMask | KeyReleaseMask | ButtonPressMask | ButtonReleaseMask | PointerMotionMask |
                                 StructureNotifyMask | FocusChangeMask | LeaveWindowMask);
    play.gc = XCreateGC(xd.display, play.window, 0, nullptr);
    // (Over the picture, the game draws its own pointer, unless the system's is chosen.)
    if (settings.gamePointer) XDefineCursor(xd.display, play.window, xd.blank);
    if (xd.im)
        play.ic = XCreateIC(xd.im, XNInputStyle, XIMPreeditNothing | XIMStatusNothing, XNClientWindow, play.window, XNFocusWindow, play.window,
                            nullptr);
    if (settings.fullScreen) {
        XChangeProperty(xd.display, play.window, xd.netWmState, XA_ATOM, 32, PropModeReplace,
                        reinterpret_cast<const unsigned char*>(&xd.netWmStateFullscreen), 1);
        play.fullScreen = true;
    }
    placePicture();
    XMapRaised(xd.display, play.window);
    XFlush(xd.display);
    play.open = true;
    if (settings.fullScreen) setFullScreen(true);

    std::error_code made;
    fs::create_directories(dataFolder(), made);
    std::ofstream log(dataFolder() / "krolmeister.log", std::ios::app);
    log << "\n== " << session.title << " (" << KROL_VERSION << ", Linux)\n";
    Sound sound;
    // (Sound off, or no output: the game's sounds play on unheard at their real length all the same.)
    session.mixer().setGameClock(!(settings.sound && sound.start(&session.mixer(), session.said)));

    // A frame every 33 thousandths of a second, as the other clients go; each is told the time really gone by.
    auto last = std::chrono::steady_clock::now();
    std::string packedMark = session.workMark();
    auto lastPackCheck = last;
    bool askedElsewhere = false;
    while (play.open) {
        while (play.open && XPending(xd.display)) {
            XEvent e;
            XNextEvent(xd.display, &e);
            if (clipboardEvent(e)) continue;
            if (XFilterEvent(&e, None)) continue;
            if (e.xany.window == play.window) gameEvent(e);
        }
        if (!play.open) break;
        const auto now = std::chrono::steady_clock::now();
        const int ms = int(std::chrono::duration_cast<std::chrono::milliseconds>(now - last).count());
        if (ms < 33) {
            pollfd wait{ConnectionNumber(xd.display), POLLIN, 0};
            poll(&wait, 1, std::max(1, 33 - ms - 1));
            continue;
        }
        last = now;
        // (Made small or without the focus, the game stops if the settings say so; made small it is not drawn.)
        if (!((play.minimized || play.inactive) && settings.background == 0)) {
            session.tick(uint32_t(std::clamp(ms, 1, 100)));
            // (What a scripted game's text box copied goes to the system's clipboard.)
#if KROL_EMULATION
            std::string copied;
            if (session.lua && session.lua->takeCopiedText(copied)) toClipboard(copied);
#endif
            holdPointer();
            if (!play.minimized) drawPicture();
        }
        if (!session.said.empty()) {
            log << session.said;
            log.flush();
            session.said.clear();
        }
        // (A window mode chosen in the game's own options: full screen, or a window.)
#if KROL_EMULATION
        if (session.lua) {
            const int chosen = session.lua->takeWindowModeChosen();
            if (chosen >= 0) setFullScreen(chosen != 2);
        }
#endif
        if (session.quitAsked()) play.open = false;
        // Every few seconds: whatever is new in the working folder goes into the save file.
        if (now - lastPackCheck > std::chrono::seconds(3)) {
            lastPackCheck = now;
            const std::string mark = session.workMark();
            if (mark != packedMark) {
                packedMark = mark;
                if (!session.pack() && !askedElsewhere) {
                    askedElsewhere = true;
                    messageBox("Your saved games could not be written to\n" + pathText(session.saveFile) +
                                   "\n\nThey are kept for now. Choose \"Elsewhere\" for this game in Krolmeister's first window to keep "
                                   "them somewhere else.",
                               "Krolmeister", {"OK"}, play.window);
                }
            }
        }
    }
    sound.stop();
    closeGameWindow();
    // (The game's program ended with a message of its own: shown, as the original shows it, before the game is closed.)
    if (!session.endMessage().empty()) messageBox(session.endMessage(), session.endCaption());
    session.keep();
    if (!session.pack()) {
        messageBox("Your saved games could not be written to\n" + pathText(session.saveFile) +
                       "\n\nThey are still in Krolmeister's working folder until this game is next opened. Choose \"Elsewhere\" for it "
                       "to keep them somewhere else.",
                   "Krolmeister");
    }
    log << session.said;
    play.session = nullptr;
    return {};
}

// ── the first window ────────────────────────────────────────────────────────
enum Control {
    kGames = 1, kOpen, kRemove, kSettings, kBeside, kElsewhere, kClear, kBonusGame, kAwards, kTextGame, kDrift, kQuality, kPlay, kClose,
    kFullScreen, kWindowSize, kSmooth, kSound, kPointerGame, kPointerSystem, kSavesBeside, kSavesFolder, kBrowse, kBonusAll, kTextAll,
    kBackground, kOk, kCancel,
};

// The client's settings (the second page of the first window); gives true when they are kept.
bool settingsPage(Window over) {
    Settings edited = settings;
    bool kept = false;
    Panel panel("Settings", 520, 600, over);
    panel.run([&](Ui& ui) {
        ui.group(Box{12, 8, 496, 104}, "Window");
        ui.checkbox(kFullScreen, Box{24, 28, 470, 20}, "Full screen (Alt+Enter or F11 changes it while playing)", edited.fullScreen);
        ui.text(Box{24, 54, 100, 24}, "Window size:", -1, 0x000000);
        ui.checkbox(kSmooth, Box{24, 84, 470, 20}, "Smooth the picture when it is enlarged", edited.smooth);
        ui.group(Box{12, 120, 496, 44}, "Sound");
        ui.checkbox(kSound, Box{24, 138, 470, 20}, "Sound on", edited.sound);
        ui.group(Box{12, 172, 496, 68}, "Pointer");
        if (ui.radio(kPointerGame, Box{24, 190, 470, 20}, "The game's own pointer", edited.gamePointer)) edited.gamePointer = true;
        if (ui.radio(kPointerSystem, Box{24, 212, 470, 20}, "The system's pointer", !edited.gamePointer)) edited.gamePointer = false;
        ui.group(Box{12, 248, 496, 100}, "Saved games, unless chosen otherwise for a game");
        if (ui.radio(kSavesBeside, Box{24, 266, 470, 20}, "Beside the game's package", edited.savesBeside)) edited.savesBeside = true;
        if (ui.radio(kSavesFolder, Box{24, 288, 470, 20}, "In this folder:", !edited.savesBeside)) edited.savesBeside = false;
        ui.fill(Box{40, 314, 366, 24}, 0xF8F8F8);
        ui.frame(Box{40, 314, 366, 24}, 0xADADAD);
        ui.text(Box{46, 314, 356, 24}, pathText(edited.savesFolder), -1, 0x333333);
        if (ui.button(kBrowse, Box{414, 312, 84, 28}, "Browse...")) {
            const fs::path folder = chooseFile(Choosing::Folder, "The folder for saved games", edited.savesFolder, "", panel.window);
            if (!folder.empty()) {
                edited.savesFolder = folder;
                edited.savesBeside = false;
            }
        }
        ui.group(Box{12, 356, 496, 44}, "Bonus Edition Content");
        ui.checkbox(kBonusAll, Box{24, 374, 470, 20}, "Bonus Edition Content in all games (unless set for a game)", edited.bonusEdition);
        ui.group(Box{12, 408, 496, 50}, "Text");
        ui.text(Box{24, 426, 250, 24}, "Text in all games (unless set for a game):", -1, 0x000000);
        ui.group(Box{12, 466, 496, 56}, "When Krolmeister is in the background");
        if (ui.button(kOk, Box{332, 560, 84, 28}, "OK", true, true) || ui.key(XK_Return) || ui.key(XK_KP_Enter)) {
            if (!ui.popup) {
                // (A folder must be chosen for the second choice to mean anything.)
                if (edited.savesFolder.empty()) edited.savesBeside = true;
                settings.fullScreen = edited.fullScreen;
                settings.size = edited.size;
                settings.smooth = edited.smooth;
                settings.sound = edited.sound;
                settings.gamePointer = edited.gamePointer;
                settings.savesBeside = edited.savesBeside;
                settings.savesFolder = edited.savesFolder;
                settings.bonusEdition = edited.bonusEdition;
                settings.textLook = edited.textLook;
                settings.background = edited.background;
                saveClientSettings();
                kept = true;
                return false;
            }
        }
        if (ui.button(kCancel, Box{424, 560, 84, 28}, "Cancel")) return false;
        // (The choices last, so that an open list is drawn over the rest.)
        ui.choice(kWindowSize, Box{128, 54, 240, 24},
                  {"Fitted to the screen", "The game's own size", "Twice the game's size", "Three times the game's size"}, edited.size);
        ui.choice(kTextAll, Box{284, 426, 180, 24}, {"Original", "Smoothed", "Native resolution"}, edited.textLook);
        ui.choice(kBackground, Box{24, 486, 300, 24}, {"Pause the game", "Pause the sound only", "Keep playing"}, edited.background);
        if (ui.key(XK_Escape)) {
            if (ui.popup) {
                ui.popup = 0;
                return true;
            }
            return false;
        }
        return true;
    });
    return kept;
}

// Clear saved state (DD-035): finds in the game's file of saved games what takes the game back to where it was last
// left (LuaGame::keptState), asks, naming exactly that, and writes the file again without it; every other file in it
// is written back as it was.
void clearSavedStateOf(const Game& g, Window over) {
    const std::string title = g.title.empty() ? pathText(g.package.filename()) : g.title;
    SavedState state;
    try {
        state = readSavedState(g);
    } catch (const std::exception& ex) {
        messageBox("The saved state of " + title + " could not be read:\n" + ex.what(), "Krolmeister", {"OK"}, over);
        return;
    }
    const std::string question = clearQuestion(title, state.kept);
    if (question.empty()) {
        messageBox("Nothing to clear: " + title + " starts fresh each time it is opened, at its own start with nobody playing. Its saved "
                   "games stay as they are.",
                   "Clear saved state", {"OK"}, over);
        return;
    }
    if (messageBox(question + "\n\nThe file changed: " + pathText(state.file), "Clear saved state", {"Yes", "No"}, over) != 0) return;
    if (!clearSavedState(state)) {
        messageBox("The saved games could not be written to\n" + pathText(state.file), "Krolmeister", {"OK"}, over);
        return;
    }
    messageBox("The saved state of " + title + " is cleared.", "Clear saved state", {"OK"}, over);
}

void firstWindow() {
    Panel panel("Krolmeister", 600, 540);
    int chosen = 0, first = 0;
    auto lines = [] {
        std::vector<std::string> out;
        for (const Game& g : settings.games)
            out.push_back((g.title.empty() ? pathText(g.package.filename()) : g.title) + "    (" + pathText(g.package) + ")");
        return out;
    };
    auto indexOf = [](const fs::path& package) {
        for (size_t i = 0; i < settings.games.size(); ++i) {
            if (settings.games[i].package == package) return int(i);
        }
        return 0;
    };
    const std::string larger = "PNG, " + std::to_string(krol::game::kAwardPictureScale) + " times larger";
    panel.run([&](Ui& ui) {
        chosen = std::clamp(chosen, 0, std::max(0, int(settings.games.size()) - 1));
        const bool any = !settings.games.empty();
        Game* g = any ? &settings.games[size_t(chosen)] : nullptr;
        ui.text(Box{12, 6, 300, 20}, "Games:", -1, 0x000000);
        const Box listBox{12, 26, 448, 196};
        const int listed = ui.list(kGames, listBox, lines(), chosen, first);
        if (ui.key(XK_Up) && chosen > 0) Ui::keepInView(listBox, --chosen, first);
        if (ui.key(XK_Down) && chosen + 1 < int(settings.games.size())) Ui::keepInView(listBox, ++chosen, first);
        bool playNow = any && (listed == 2 || ((ui.key(XK_Return) || ui.key(XK_KP_Enter)) && !ui.popup));
        if (ui.button(kOpen, Box{468, 26, 120, 28}, "Open game package...")) {
            const fs::path start = g ? g->package.parent_path() : fs::path();
            fs::path file = chooseFile(Choosing::Package, "Open a game package", start, "", panel.window);
            if (!file.empty()) {
                std::error_code failed;
                file = fs::absolute(file, failed);
                if (!gameFor(file)) {
                    std::string title;
                    try {
                        title = krol::GamePackage(krol::openFile(pathText(file))).info().title;
                        settings.games.insert(settings.games.begin(), Game{file, title, {}});
                        saveClientSettings();
                    } catch (const std::exception& ex) {
                        messageBox(std::string("This is not a game package Krolmeister can open:\n") + ex.what(), "Krolmeister", {"OK"}, panel.window);
                        file.clear();
                    }
                }
                if (!file.empty()) {
                    chosen = indexOf(file);
                    Ui::keepInView(listBox, chosen, first);
                }
            }
            ui.again = true;
            return true;
        }
        if (ui.button(kRemove, Box{468, 60, 120, 28}, "Remove from list", any)) {
            // (Only taken off the list: the package and its saved games are left where they are.)
            settings.games.erase(settings.games.begin() + chosen);
            saveClientSettings();
            ui.again = true;
            return true;
        }
        if (ui.button(kSettings, Box{468, 194, 120, 28}, "Settings...")) {
            settingsPage(panel.window);
            ui.again = true;
            return true;
        }
        ui.group(Box{12, 232, 576, 84}, "Saved games of the chosen game");
        ui.text(Box{24, 252, 552, 20}, g ? "In " + pathText(saveFileFor(g->package)) : "(no game chosen)", -1, 0x000000);
        if (ui.button(kBeside, Box{24, 278, 150, 28}, "Beside the package", any)) {
            g->saveFile.clear();
            const bool was = settings.savesBeside;
            settings.savesBeside = true;
            const fs::path beside = saveFileFor(g->package);
            settings.savesBeside = was;
            g->saveFile = beside;
            saveClientSettings();
        }
        if (ui.button(kElsewhere, Box{182, 278, 120, 28}, "Elsewhere...", any)) {
            const fs::path now = saveFileFor(g->package);
            const fs::path file = chooseFile(Choosing::SaveFile, "Where the saved games of " + g->title + " go", now.parent_path(),
                                             pathText(now.filename()), panel.window);
            if (!file.empty()) {
                g->saveFile = file;
                saveClientSettings();
            }
            ui.again = true;
            return true;
        }
        if (ui.button(kClear, Box{426, 278, 150, 28}, "Clear saved state...", any)) {
            clearSavedStateOf(*g, panel.window);
            ui.again = true;
            return true;
        }
        ui.group(Box{12, 326, 576, 160}, "Settings of the chosen game");
        const bool library = g && soundLibraryFor(g->package);
        ui.text(Box{24, 346, 150, 24}, "Bonus Edition Content:", -1, any ? 0x000000 : 0x838383);
        ui.text(Box{24, 372, 150, 24}, "Award pictures:", -1, any ? 0x000000 : 0x838383);
        ui.text(Box{24, 398, 150, 24}, "Text:", -1, any ? 0x000000 : 0x838383);
        if (library) {
            ui.text(Box{24, 424, 150, 24}, "Volume drift:", -1, 0x000000);
            ui.text(Box{24, 450, 150, 24}, "Audio quality:", -1, 0x000000);
        }
        if (ui.button(kPlay, Box{412, 500, 84, 28}, "Play", any, true)) playNow = true;
        if (ui.button(kClose, Box{504, 500, 84, 28}, "Close")) return false;
        ui.text(Box{12, 500, 300, 28}, std::string("Krolmeister ") + KROL_VERSION, -1, 0x838383, false, false, 10);
        // (The chosen game's own settings: its Bonus Edition Content, DD-025, as for all games, on, or off; its award
        // pictures, DD-037; its text, DD-033; and, for games 1, 2 and V01 alone, DD-032, the set-up page's volume drift
        // and the audio quality. The choices last, so that an open list is drawn over the rest.)
        int bonus = g ? g->bonus : 0, awards = g ? g->awardPictures : 0, text = g ? kTextLookShown[std::clamp(g->textLook, 0, 3)] : 0;
        int drift = g ? g->setupDrift : 0, quality = g ? g->audioQuality : 0;
        if (library) {
            if (ui.choice(kQuality, Box{180, 450, 240, 24}, {"As the original", "Cleaner"}, quality, any)) {
                g->audioQuality = quality;
                saveClientSettings();
            }
            if (ui.choice(kDrift, Box{180, 424, 240, 24}, {"Off", "On, as the original"}, drift, any)) {
                g->setupDrift = drift;
                saveClientSettings();
            }
        }
        if (ui.choice(kTextGame, Box{180, 398, 240, 24}, {"As for all games", "Original", "Smoothed", "Native resolution"}, text, any)) {
            g->textLook = kTextLookShown[std::clamp(text, 0, 3)];
            saveClientSettings();
        }
        // (The faithful value writes each game's own form, a JPEG or a BMP by the game: no form named here, where the
        // game is not running to report it.)
        if (ui.choice(kAwards, Box{180, 372, 240, 24}, {"Off", "As the original", "PNG", larger}, awards, any)) {
            g->awardPictures = awards;
            saveClientSettings();
        }
        if (ui.choice(kBonusGame, Box{180, 346, 240, 24}, {"As for all games", "On", "Off"}, bonus, any)) {
            g->bonus = bonus;
            saveClientSettings();
        }
        if (playNow && g) {
            const fs::path package = g->package;
            panel.hide();
            const std::string trouble = playGame(package);
            panel.show();
            if (!trouble.empty()) messageBox("The game could not be opened:\n" + trouble, "Krolmeister", {"OK"}, panel.window);
            chosen = indexOf(package);
            Ui::keepInView(listBox, chosen, first);
            ui.again = true;
            return true;
        }
        if (ui.key(XK_Escape)) {
            if (ui.popup) {
                ui.popup = 0;
                return true;
            }
            return false;
        }
        return true;
    });
}

// ── the test ────────────────────────────────────────────────────────────────
// A game run unseen, frame by frame of 33 thousandths, for so long; its log to the console and its last picture to a
// file. The saves go to a folder given, or a new one under the system's temporary folder. Only in a build with the
// test tools (KROL_TEST_TOOLS); never in a client for players.
#ifdef KROL_TEST_TOOLS
int test(const std::vector<std::string>& args) {
    std::string package, shot, saves;
    double seconds = 10;
    for (size_t i = 0; i < args.size(); ++i) {
        if (args[i] == "--play" && i + 2 < args.size()) {
            package = args[i + 1];
            seconds = std::atof(args[i + 2].c_str());
            i += 2;
        } else if (args[i] == "--shot" && i + 1 < args.size()) {
            shot = args[++i];
        } else if (args[i] == "--saves" && i + 1 < args.size()) {
            saves = args[++i];
        }
    }
    if (saves.empty()) saves = (fs::temp_directory_path() / ("krollinux-test-" + std::to_string(getpid()))).string();
    Session session;
    try {
        session.open(package, fs::path(saves) / "work", fs::path(saves) / "test.krolsave", linuxPlatform(std::make_shared<WindowBoxes>()));
        // (No output in a test run: the game's sounds play on unheard at their real length all the same.)
        session.mixer().setGameClock(true);
    } catch (const std::exception& ex) {
        std::printf("FAILED: %s\n", ex.what());
        return 1;
    }
    std::printf("%s\n", session.title.c_str());
    const int frames = int(seconds * 1000 / 33);
    for (int f = 0; f < frames; ++f) {
        session.tick(33);
        if (!session.said.empty()) {
            std::fputs(session.said.c_str(), stdout);
            session.said.clear();
        }
    }
    session.keep();
    const bool packed = session.pack();
    if (!shot.empty()) krol::tools::savePng(shot, session.screen());
    std::printf("ok: %d frames%s\n", frames, packed ? "" : " (the saves could not be packed)");
    std::fflush(stdout);
    return 0;
}
#endif  // KROL_TEST_TOOLS

}  // namespace

int main(int argc, char** argv) {
    std::vector<std::string> args(argv + std::min(argc, 1), argv + argc);
    // (Writing to a pipe whose reader has gone, as a file chooser's may have, is not a reason to end.)
    signal(SIGPIPE, SIG_IGN);
    if (args.size() >= 2 && args[0] == "--home") {
        std::error_code failed;
        homeFolder = fs::absolute(args[1], failed);
        fs::create_directories(homeFolder, failed);
        args.erase(args.begin(), args.begin() + 2);
    }
    // (A game's own app: NAME with NAME.krolpkg beside it, started with nothing given. Its settings and saves are its
    // own, in $XDG_DATA_HOME/NAME, unless --home names a folder.)
    fs::path ownPackage;
    if (args.empty()) {
        std::error_code missing;
        const fs::path program = fs::read_symlink("/proc/self/exe", missing);
        fs::path beside = program.parent_path() / program.stem();
        beside += ".krolpkg";
        if (!missing && fs::is_regular_file(beside, missing)) {
            ownApp = true;
            ownPackage = beside;
            if (homeFolder.empty()) {
                homeFolder = dataFolder().parent_path() / program.stem();
                fs::create_directories(homeFolder, missing);
            }
        }
    }
    loadClientSettings();
#ifdef KROL_TEST_TOOLS
    if (!args.empty() && args[0] == "--play") return test(args);
#endif
    if (!openDisplay()) {
        std::fprintf(stderr, "Krolmeister: no display could be opened (DISPLAY is \"%s\"). It runs on an X desktop, or a Wayland "
                             "desktop through XWayland.\n",
                     std::getenv("DISPLAY") ? std::getenv("DISPLAY") : "");
        return 1;
    }
    if (ownApp) {
        const std::string trouble = playGame(ownPackage);
        if (!trouble.empty()) messageBox("The game could not be opened:\n" + trouble, pathText(ownPackage.stem()));
        return 0;
    }
    // A package given (as a file manager gives a file opened with the program): straight into its game.
    std::error_code missing;
    if (!args.empty() && fs::exists(args[0], missing)) {
        const std::string trouble = playGame(fs::absolute(args[0], missing));
        if (!trouble.empty()) messageBox("The game could not be opened:\n" + trouble, "Krolmeister");
        return 0;
    }
    firstWindow();
    XCloseDisplay(xd.display);
    return 0;
}
