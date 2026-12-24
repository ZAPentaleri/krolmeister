// Part of the Krolmeister Project (2019-2026).
// The Windows client (DD-022: the classic view, keyboard and mouse). One program, needing nothing beside it: a
// plain Windows dialog to choose a game and the client's settings, then a window showing the game. Built by
// build.cmd with Microsoft's compiler; nothing from outside but Windows itself. In a build with NEO (DD-049), NEO
// games are played too, their packages chosen as any other.
//
// Saved games go, by default, into one file beside the game's package (NAME.krolsave, the browser client's own
// format, so a game saved in one goes on in the other), or wherever the player chooses, for each game or for
// all. While a game is played its saves are kept as files in a working folder of the client's; that folder is
// packed into the file whenever something new is in it, and when the game is left.
//
//   Krolmeister.exe                                   the dialog
//   Krolmeister.exe PACKAGE                           straight into a game
//   Krolmeister.exe --home FOLDER [...]               its settings, working folder and saved games all in FOLDER,
//                                                     nothing else on the computer touched (a copy on a stick)
//   NAME.exe beside NAME.krolpkg                      a game's own app (exported from the NEO editor or by
//                                                     tools/neo_export.py): straight into that game, under its own
//                                                     title and icon, its settings and saves in %APPDATA%\NAME; leaving
//                                                     the game ends the program
//   Krolmeister.exe --play PACKAGE SECONDS --shot FILE.png [--saves FOLDER]
//                                                     a test: the game run unseen for so long, its last picture kept
//                                                     (only in a build with the test tools, KROL_TEST_TOOLS)

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <mmsystem.h>
#include <shellapi.h>
#include <shlobj.h>
#include <windowsx.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#if KROL_EMULATION
#include "chunk/engine.h"
#endif
#include "client/opening.h"
#include "input/keyboard.h"
#include "base/json.h"
#include "game/fonts.h"
#include "game/native_text.h"
#if KROL_EMULATION
#include "lua/luagame.h"
#endif
#if KROL_NEO
#include "neo/files.h"
#include "neo/neogame.h"
#endif
#include "archive/package.h"
#ifdef KROL_TEST_TOOLS
#include "testaids/savepng.h"
#endif
#include "resource.h"
#include "desktop.h"

#ifndef KROL_VERSION
#define KROL_VERSION "0.0.0"
#endif

using krol::Bytes;

using namespace krol::desktop;

namespace {

// ── text ────────────────────────────────────────────────────────────────────
std::wstring wide(const std::string& s) {
    if (s.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0);
    std::wstring out(size_t(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), out.data(), n);
    return out;
}
std::string utf8(const std::wstring& s) {
    if (s.empty()) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0, nullptr, nullptr);
    std::string out(size_t(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, s.data(), int(s.size()), out.data(), n, nullptr, nullptr);
    return out;
}

// The system's clipboard, as text (for a scripted game's text boxes: see LuaGame::setClipboardText).
std::string clipboardText() {
    std::string text;
    if (!OpenClipboard(nullptr)) return text;
    if (HANDLE data = GetClipboardData(CF_UNICODETEXT)) {
        if (const wchar_t* chars = static_cast<const wchar_t*>(GlobalLock(data))) {
            text = utf8(chars);
            GlobalUnlock(data);
        }
    }
    CloseClipboard();
    return text;
}
void toClipboard(HWND owner, const std::string& text) {
    const std::wstring chars = wide(text);
    if (!OpenClipboard(owner)) return;
    EmptyClipboard();
    if (HGLOBAL data = GlobalAlloc(GMEM_MOVEABLE, (chars.size() + 1) * sizeof(wchar_t))) {
        if (void* to = GlobalLock(data)) {
            std::memcpy(to, chars.c_str(), (chars.size() + 1) * sizeof(wchar_t));
            GlobalUnlock(data);
            if (!SetClipboardData(CF_UNICODETEXT, data)) GlobalFree(data);
        } else {
            GlobalFree(data);
        }
    }
    CloseClipboard();
}

bool ownApp = false;  // the program is a game's own app: its package beside it, of its own name

fs::path knownFolder(REFKNOWNFOLDERID id) {
    if (!homeFolder.empty()) return homeFolder;
    PWSTR found = nullptr;
    fs::path out;
    if (SUCCEEDED(SHGetKnownFolderPath(id, KF_FLAG_CREATE, nullptr, &found))) out = found;
    CoTaskMemFree(found);
    return out / L"Krolmeister";
}

// ── the client's settings ───────────────────────────────────────────────────
// Kept as plain text, a setting to a line, in the player's application data (desktop.h).
fs::path settingsFile() { return knownFolder(FOLDERID_RoamingAppData) / L"krolmeister.ini"; }
void loadClientSettings() { loadSettings(settingsFile()); }
void saveClientSettings() { saveSettings(settingsFile(), "# Krolmeister's Windows client: its settings and the games played with it."); }

// ── a game being played ─────────────────────────────────────────────────────
// (The typefaces the Lua-engine games use, put into the program as resources named for their files, every character
// but a letter, a digit or "_" as "_": the names CMakeLists.txt gives them, by CMake's MAKE_C_IDENTIFIER.)
Bytes fontResource(const std::string& file) {
    std::string name = file;
    for (char& c : name) {
        if (!std::isalnum(static_cast<unsigned char>(c))) c = '_';
    }
    if (!name.empty() && std::isdigit(static_cast<unsigned char>(name[0]))) name.insert(name.begin(), '_');
    HRSRC found = FindResourceW(nullptr, wide(name).c_str(), MAKEINTRESOURCEW(10));  // RT_RCDATA
    if (!found) return {};
    HGLOBAL loaded = LoadResource(nullptr, found);
    const auto* data = static_cast<const uint8_t*>(LockResource(loaded));
    return data ? Bytes(data, data + SizeofResource(nullptr, found)) : Bytes{};
}

// The programs' boxes over the game with the hidden DebugOutput setting on (game/program_box.h): a message box on the
// game's window with the program's caption, text and mark and OK, as the originals show theirs. It waits until OK,
// the game's frame waiting with it, so the game is paused while it is up. (See show, after the game's window.)
class WindowBoxes : public krol::game::BoxShower {
public:
    void show(const std::string& text, const std::string& caption, Mark mark) override;
};

// The question before a package with unrecognized content is opened: true to open it.
bool askUnrecognized() {
    const TASKDIALOG_BUTTON buttons[] = {{IDOK, L"Open anyway"}, {IDCANCEL, L"Cancel"}};
    TASKDIALOGCONFIG config{sizeof config};
    config.hwndParent = GetActiveWindow();
    config.dwFlags = TDF_ALLOW_DIALOG_CANCELLATION | TDF_POSITION_RELATIVE_TO_WINDOW;
    config.pszWindowTitle = L"Krolmeister";
    config.pszMainIcon = TD_WARNING_ICON;
    config.pszMainInstruction = L"Unrecognized content";
    config.pszContent = L"This package contains executable content that Krolmeister does not recognize. Open it only if you trust where it came from.";
    config.pButtons = buttons;
    config.cButtons = UINT(std::size(buttons));
    config.nDefaultButton = IDCANCEL;
    int chosen = IDCANCEL;
    if (FAILED(TaskDialogIndirect(&config, &chosen, nullptr, nullptr))) return false;
    return chosen == IDOK;
}

// What a game of this client's is given of its own (desktop.h): the typefaces put into the program, the system's
// language, web links handed to the system, and the DebugOutput boxes.
Session::Platform windowsPlatform(const std::shared_ptr<WindowBoxes>& boxes) {
    Session::Platform platform;
    platform.typeface = fontResource;
    wchar_t locale[LOCALE_NAME_MAX_LENGTH] = {};
    if (GetUserDefaultLocaleName(locale, LOCALE_NAME_MAX_LENGTH) > 0) {
        std::string tag;
        for (const wchar_t* c = locale; *c; ++c) tag += char(*c < 128 ? *c : '?');
        platform.language = tag;
    }
    platform.openLink = [](const std::string& url) {
        return INT_PTR(ShellExecuteW(nullptr, L"open", wide(url).c_str(), nullptr, nullptr, SW_SHOWNORMAL)) > 32;
    };
    platform.boxes = boxes;
    platform.askUnrecognized = askUnrecognized;
    return platform;
}

// ── sound ───────────────────────────────────────────────────────────────────
// The game's mixer is drawn on by a thread of its own and played through Windows' wave output: 44,100 frames a
// second, two channels of 16 bits, in four buffers of 1,024 frames (some 93 thousandths of a second in all).
class Sound {
public:
    // Gives false when no output could be opened (the mixer then takes the game's clock; see Mixer::setGameClock).
    bool start(krol::game::Mixer* mixer) {
        stop();
        mixer_ = mixer;
        event_ = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        WAVEFORMATEX format{};
        format.wFormatTag = WAVE_FORMAT_PCM;
        format.nChannels = 2;
        format.nSamplesPerSec = kRate;
        format.wBitsPerSample = 16;
        format.nBlockAlign = 4;
        format.nAvgBytesPerSec = kRate * 4;
        if (waveOutOpen(&out_, WAVE_MAPPER, &format, DWORD_PTR(event_), 0, CALLBACK_EVENT) != MMSYSERR_NOERROR) {
            out_ = nullptr;
            CloseHandle(event_);
            event_ = nullptr;
            mixer_ = nullptr;
            return false;
        }
        for (int i = 0; i < kBuffers; ++i) {
            samples_[i].assign(kFrames * 2, 0);
            headers_[i] = WAVEHDR{};
            headers_[i].lpData = reinterpret_cast<LPSTR>(samples_[i].data());
            headers_[i].dwBufferLength = kFrames * 4;
            waveOutPrepareHeader(out_, &headers_[i], sizeof(WAVEHDR));
            headers_[i].dwFlags |= WHDR_DONE;
        }
        running_ = true;
        thread_ = std::thread([this] { run(); });
        return true;
    }
    void stop() {
        if (!out_) return;
        running_ = false;
        SetEvent(event_);
        if (thread_.joinable()) thread_.join();
        waveOutReset(out_);
        for (int i = 0; i < kBuffers; ++i) waveOutUnprepareHeader(out_, &headers_[i], sizeof(WAVEHDR));
        waveOutClose(out_);
        CloseHandle(event_);
        out_ = nullptr;
        event_ = nullptr;
        mixer_ = nullptr;
    }
    ~Sound() { stop(); }

private:
    static constexpr int kRate = 44100, kBuffers = 4, kFrames = 1024;
    void run() {
        while (running_) {
            for (int i = 0; i < kBuffers && running_; ++i) {
                if (!(headers_[i].dwFlags & WHDR_DONE)) continue;
                std::fill(samples_[i].begin(), samples_[i].end(), int16_t(0));
                mixer_->mix(samples_[i].data(), kFrames, kRate);
                headers_[i].dwFlags &= ~WHDR_DONE;
                waveOutWrite(out_, &headers_[i], sizeof(WAVEHDR));
            }
            WaitForSingleObject(event_, 50);
        }
    }
    HWAVEOUT out_ = nullptr;
    HANDLE event_ = nullptr;
    krol::game::Mixer* mixer_ = nullptr;
    std::vector<int16_t> samples_[kBuffers];
    WAVEHDR headers_[kBuffers]{};
    std::thread thread_;
    std::atomic<bool> running_{false};
};

// ── the game's window ───────────────────────────────────────────────────────
struct Play {
    Session* session = nullptr;
    HWND window = nullptr;
    bool fullScreen = false;
    WINDOWPLACEMENT placement{sizeof(WINDOWPLACEMENT)};
    RECT picture{};  // where the game's picture lies in the window
    bool left = false, right = false;
    int gx = 0, gy = 0;
    bool minimized = false;
    bool inactive = false;  // the window without the focus: see Settings::background
    bool tracking = false;  // the system is asked to tell when the pointer leaves the window
    wchar_t highSurrogate = 0;
    std::vector<uint32_t> pixels;  // the picture in Windows' order of colors
    // (Native-resolution text: the picture at the size it is shown, the game's letters drawn over it at that size.)
    HBITMAP larger = nullptr;
    uint32_t* largerBits = nullptr;
    int largerWidth = 0, largerHeight = 0;
} play;

void WindowBoxes::show(const std::string& text, const std::string& caption, Mark mark) {
    MessageBoxW(play.window, wide(text).c_str(), wide(caption).c_str(), MB_OK | (mark == Mark::Stop ? MB_ICONSTOP : MB_ICONWARNING));
}

// The game's picture as large as the window takes, its shape kept, in the middle (or at whole times its size).
void placePicture() {
    RECT client{};
    GetClientRect(play.window, &client);
    const auto& s = play.session->screen();
    const int cw = client.right, ch = client.bottom;
    if (cw <= 0 || ch <= 0 || s.width <= 0 || s.height <= 0) return;
    double scale = std::min(double(cw) / s.width, double(ch) / s.height);
    // (Whole times, where they fit and the picture is not smoothed: no point is drawn wider than another.)
    if (!settings.smooth && scale >= 1) scale = std::floor(scale);
    const int w = int(s.width * scale), h = int(s.height * scale);
    play.picture = RECT{(cw - w) / 2, (ch - h) / 2, (cw - w) / 2 + w, (ch - h) / 2 + h};
}

void drawPicture(HDC dc) {
    const auto& frame = play.session->screen();
    // (Native-resolution text, DD-033: the frame with its letters left out where they show, and the letters drawn
    // again at the size the picture is shown; see game/native_text.h.)
    const RECT& shownAt = play.picture;
    const int shownWidth = shownAt.right - shownAt.left, shownHeight = shownAt.bottom - shownAt.top;
    const bool native = play.session->textLook == krol::game::TextLook::native && shownWidth > 0 && shownHeight > 0;
    krol::game::NativeText text;
    if (native) text = krol::game::nativeText(frame, frame.bounds(), shownWidth, shownHeight);
    const auto& s = native ? text.base : frame;
    play.pixels.resize(size_t(s.width) * size_t(s.height));
    // (The engine's points are red, green, blue in that order of bytes; Windows wants blue first.)
    for (size_t i = 0; i < play.pixels.size(); ++i) {
        const uint32_t p = s.pixels[i];
        play.pixels[i] = (p & 0xFF) << 16 | (p & 0xFF00) | (p >> 16 & 0xFF);
    }
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = s.width;
    info.bmiHeader.biHeight = -s.height;  // the first row at the top
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    RECT client{};
    GetClientRect(play.window, &client);
    // The bands about the picture, black.
    const RECT& p = play.picture;
    HBRUSH black = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
    RECT band{0, 0, client.right, p.top};
    FillRect(dc, &band, black);
    band = RECT{0, p.bottom, client.right, client.bottom};
    FillRect(dc, &band, black);
    band = RECT{0, p.top, p.left, p.bottom};
    FillRect(dc, &band, black);
    band = RECT{p.right, p.top, client.right, p.bottom};
    FillRect(dc, &band, black);
    bool smooth = settings.smooth;
#if KROL_NEO
    // (A NEO game drawn smaller than its screen is always smoothed, so that its text stays whole.)
    if (play.session->neo && (p.right - p.left < s.width || p.bottom - p.top < s.height)) smooth = true;
#endif
    if (native && !text.patches.empty()) {
        if (!play.larger || play.largerWidth != shownWidth || play.largerHeight != shownHeight) {
            if (play.larger) DeleteObject(play.larger);
            BITMAPINFO larger = info;
            larger.bmiHeader.biWidth = shownWidth;
            larger.bmiHeader.biHeight = -shownHeight;
            void* bits = nullptr;
            play.larger = CreateDIBSection(dc, &larger, DIB_RGB_COLORS, &bits, nullptr, 0);
            play.largerBits = static_cast<uint32_t*>(bits);
            play.largerWidth = play.larger ? shownWidth : 0;
            play.largerHeight = play.larger ? shownHeight : 0;
        }
        if (play.larger) {
            HDC memory = CreateCompatibleDC(dc);
            HGDIOBJ was = SelectObject(memory, play.larger);
            SetStretchBltMode(memory, smooth ? HALFTONE : COLORONCOLOR);
            SetBrushOrgEx(memory, 0, 0, nullptr);
            StretchDIBits(memory, 0, 0, shownWidth, shownHeight, 0, 0, s.width, s.height, play.pixels.data(), &info, DIB_RGB_COLORS, SRCCOPY);
            GdiFlush();
            krol::game::layPatches(text, play.largerBits, shownWidth, true);
            BitBlt(dc, p.left, p.top, shownWidth, shownHeight, memory, 0, 0, SRCCOPY);
            SelectObject(memory, was);
            DeleteDC(memory);
            return;
        }
    }
    SetStretchBltMode(dc, smooth ? HALFTONE : COLORONCOLOR);
    SetBrushOrgEx(dc, 0, 0, nullptr);
    StretchDIBits(dc, p.left, p.top, p.right - p.left, p.bottom - p.top, 0, 0, s.width, s.height, play.pixels.data(), &info,
                  DIB_RGB_COLORS, SRCCOPY);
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
    if (on) {
        GetWindowPlacement(play.window, &play.placement);
        MONITORINFO monitor{sizeof(MONITORINFO)};
        GetMonitorInfoW(MonitorFromWindow(play.window, MONITOR_DEFAULTTONEAREST), &monitor);
        SetWindowLongPtrW(play.window, GWL_STYLE, WS_POPUP | WS_VISIBLE);
        const RECT& m = monitor.rcMonitor;
        SetWindowPos(play.window, HWND_TOP, m.left, m.top, m.right - m.left, m.bottom - m.top, SWP_FRAMECHANGED);
    } else {
        SetWindowLongPtrW(play.window, GWL_STYLE, WS_OVERLAPPEDWINDOW | WS_VISIBLE);
        SetWindowPlacement(play.window, &play.placement);
        SetWindowPos(play.window, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED);
    }
    placePicture();
}

// The pointer's place in the game's own points.
void pointerAt(int x, int y) {
    const auto& s = play.session->screen();
    const RECT& p = play.picture;
    const int w = std::max(1L, p.right - p.left), h = std::max(1L, p.bottom - p.top);
    play.gx = std::clamp(int((x - p.left) * int64_t(s.width) / w), 0, s.width - 1);
    play.gy = std::clamp(int((y - p.top) * int64_t(s.height) / h), 0, s.height - 1);
    play.session->pointer(play.gx, play.gy, play.left, play.right);
}

// A point of the game's own (the middle of that pixel) on the screen, for moving the system's pointer there.
POINT screenPoint(int gx, int gy) {
    const auto& s = play.session->screen();
    const RECT& p = play.picture;
    POINT at{LONG(p.left + (int64_t(gx) * 2 + 1) * (p.right - p.left) / (int64_t(std::max(1, s.width)) * 2)),
             LONG(p.top + (int64_t(gy) * 2 + 1) * (p.bottom - p.top) / (int64_t(std::max(1, s.height)) * 2))};
    ClientToScreen(play.window, &at);
    return at;
}

// Games 12 to 15 hold the pointer to a conversation's pop-up and move it, as their programs do with the system's
// pointer each frame (Engine::pointerHold, takePointerMove): a move the game makes is made, and the pointer, while it
// is over the game's picture, is put back inside the pop-up. Only while the window is the active one; a pointer outside
// the picture (the title bar, other windows) is left free, so the window's own buttons stay within reach.
void holdPointer() {
#if KROL_EMULATION
    Session* session = play.session;
    if (!session || !session->classic || play.inactive || play.minimized || GetForegroundWindow() != play.window) return;
    int32_t mx = 0, my = 0;
    if (session->classic->takePointerMove(mx, my)) {
        const POINT to = screenPoint(mx, my);
        SetCursorPos(to.x, to.y);
    }
    krol::game::Rect area;
    if (!session->classic->pointerHold(area)) return;
    POINT now{};
    if (!GetCursorPos(&now)) return;
    POINT inWindow = now;
    ScreenToClient(play.window, &inWindow);
    const RECT& p = play.picture;
    if (inWindow.x < p.left || inWindow.x >= p.right || inWindow.y < p.top || inWindow.y >= p.bottom) return;
    const auto& s = session->screen();
    const int w = std::max(1L, p.right - p.left), h = std::max(1L, p.bottom - p.top);
    const int gx = int((inWindow.x - p.left) * int64_t(s.width) / w), gy = int((inWindow.y - p.top) * int64_t(s.height) / h);
    const int hx = std::clamp(gx, area.left, area.right), hy = std::clamp(gy, area.top, area.bottom);
    if (hx == gx && hy == gy) return;
    const POINT to = screenPoint(hx, hy);
    SetCursorPos(to.x, to.y);
#endif
}

LRESULT CALLBACK gameWindow(HWND window, UINT message, WPARAM w, LPARAM l) {
    Session* session = play.session;
    switch (message) {
        case WM_SIZE:
            play.minimized = w == SIZE_MINIMIZED;
            if (session) {
                placePicture();
                InvalidateRect(window, nullptr, FALSE);
            }
            return 0;
        case WM_PAINT: {
            PAINTSTRUCT paint;
            HDC dc = BeginPaint(window, &paint);
            if (session) drawPicture(dc);
            EndPaint(window, &paint);
            return 0;
        }
        case WM_ERASEBKGND:
            return 1;
        case WM_SETCURSOR:
            // (Over the picture, the game draws its own pointer, unless the system's is chosen.)
            if (LOWORD(l) == HTCLIENT && settings.gamePointer) {
                SetCursor(nullptr);
                return TRUE;
            }
            break;
        case WM_MOUSEMOVE:
            // (The system asked to tell when the pointer leaves the window: a scripted game's MouseLeave.)
            if (!play.tracking) {
                TRACKMOUSEEVENT track{sizeof(TRACKMOUSEEVENT), TME_LEAVE, window, 0};
                play.tracking = TrackMouseEvent(&track) != FALSE;
            }
            if (session) pointerAt(GET_X_LPARAM(l), GET_Y_LPARAM(l));
            return 0;
        case WM_MOUSELEAVE:
            play.tracking = false;
#if KROL_EMULATION
            if (session && session->lua) session->lua->pointerLeft();
#endif
            return 0;
        case WM_MOUSEWHEEL:
            // (Lines as the system's setting gives a notch: a turn toward the user goes down the list.)
            if (session) {
                UINT perNotch = 3;
                SystemParametersInfoW(SPI_GETWHEELSCROLLLINES, 0, &perNotch, 0);
                const int systemLines = int(perNotch);
                if (perNotch == WHEEL_PAGESCROLL) perNotch = 3;
                session->wheel(-GET_WHEEL_DELTA_WPARAM(w) * int(perNotch) / WHEEL_DELTA);
                session->wheelTurned(GET_WHEEL_DELTA_WPARAM(w), systemLines);
            }
            return 0;
        case WM_LBUTTONDOWN:
        case WM_LBUTTONUP:
        case WM_RBUTTONDOWN:
        case WM_RBUTTONUP:
            if (message == WM_LBUTTONDOWN) play.left = true;
            if (message == WM_LBUTTONUP) play.left = false;
            if (message == WM_RBUTTONDOWN) play.right = true;
            if (message == WM_RBUTTONUP) play.right = false;
            if (play.left || play.right) SetCapture(window); else ReleaseCapture();
            // (A scripted game knows a double click by the player's own double-click time and box, as the originals'
            // windows are given the double-click message by them: read at each press.)
#if KROL_EMULATION
            if (session && session->lua && (message == WM_LBUTTONDOWN || message == WM_RBUTTONDOWN))
                session->lua->setDoubleClick(int(GetDoubleClickTime()), GetSystemMetrics(SM_CXDOUBLECLK), GetSystemMetrics(SM_CYDOUBLECLK));
#endif
            if (session) pointerAt(GET_X_LPARAM(l), GET_Y_LPARAM(l));
            return 0;
        case WM_SYSKEYDOWN:
            // Alt+Enter: full screen or a window.
            if (w == VK_RETURN && (l & (1 << 29))) {
                setFullScreen(!play.fullScreen);
                return 0;
            }
            if (w == VK_F10 && session) {  // (F10 is a "system" key to Windows; to the games it is a key)
                session->keyboard.key(VK_F10, true);
                session->keysToGame();
                return 0;
            }
            break;
        case WM_SYSKEYUP:
            if (w == VK_F10 && session) {
                session->keyboard.key(VK_F10, false);
                session->keysToGame();
                return 0;
            }
            break;
        case WM_KEYDOWN:
        case WM_KEYUP:
            if (w == VK_F11 && message == WM_KEYDOWN) {
                setFullScreen(!play.fullScreen);
                return 0;
            }
            if (session) {
                // (A scripted game's text box may paste with Ctrl+V or Shift+Insert: it is told what the clipboard
                // holds.)
#if KROL_EMULATION
                if (session->lua && message == WM_KEYDOWN && (w == 'V' || w == VK_INSERT)) session->lua->setClipboardText(clipboardText());
#endif
                session->keyboard.key(int(w), message == WM_KEYDOWN);
                session->keysToGame();
            }
            return 0;
        case WM_CHAR: {
            // Characters as typed, in the keyboard's own layout. (Backspace, Enter and other controls are typed
            // by the keys themselves; a character beyond the first plane comes in two halves.)
            const wchar_t c = wchar_t(w);
            if (c >= 0xD800 && c < 0xDC00) {
                play.highSurrogate = c;
                return 0;
            }
            uint32_t code = c;
            if (c >= 0xDC00 && c < 0xE000 && play.highSurrogate) code = 0x10000 + ((play.highSurrogate - 0xD800) << 10) + (c - 0xDC00);
            play.highSurrogate = 0;
            if (session && code >= 0x20 && code != 0x7F) {
                session->keyboard.character(code);
                session->keysToGame();
            }
            return 0;
        }
        case WM_ACTIVATE:
            // (In the background, as the settings say: the game stops, or only its sound, or nothing.)
            play.inactive = LOWORD(w) == WA_INACTIVE;
            // (Every key still down is let go: its release goes to the window that has the focus now.)
            if (session && play.inactive) {
                session->keyboard.releaseAll();
                session->keysToGame();
            }
            // (Its sound only: the game goes on and so do its sounds, unheard.)
            if (session) session->mixer().setPaused(play.inactive && settings.background == 0);
            if (session) session->mixer().setHeard(!(play.inactive && settings.background == 1));
            // (A scripted game is told its window's activation: game 32's "window just activated".)
#if KROL_EMULATION
            if (session && session->lua) session->lua->windowActive(!play.inactive);
#endif
            break;
        case WM_CLOSE:
            // (A scripted game is asked to be left, as its own quit button asks it; it may first ask whether to
            // save, and is left when it says so. Any other game, or none, closes at once.)
#if KROL_EMULATION
            if (session && session->lua && !session->quitAsked()) {
                session->lua->askToLeave();
                return 0;
            }
#endif
            DestroyWindow(window);
            return 0;
        case WM_DESTROY:
            play.window = nullptr;
            return 0;
    }
    return DefWindowProcW(window, message, w, l);
}

// Plays a game in a window until it is left. Gives what it had to say if it could not be opened.
std::string playGame(const std::wstring& packagePath) {
    Session session;
    const auto boxes = std::make_shared<WindowBoxes>();  // (the DebugOutput boxes, both families)
    const fs::path work = knownFolder(FOLDERID_LocalAppData) / L"work" / fs::path(packagePath).stem();
    try {
        session.open(packagePath, work, saveFileFor(packagePath), windowsPlatform(boxes));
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

    static bool registered = false;
    if (!registered) {
        WNDCLASSEXW kind{sizeof(WNDCLASSEXW)};
        kind.lpfnWndProc = gameWindow;
        kind.hInstance = GetModuleHandleW(nullptr);
        kind.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        // (The program's own icon where it has one, as a game's own app does: its first icon group.)
        kind.hIcon = LoadIconW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(1));
        if (!kind.hIcon) kind.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
        kind.lpszClassName = L"KrolmeisterGame";
        RegisterClassExW(&kind);
        registered = true;
    }
    // The window: at whole times the game's size, or fitted to most of the screen.
    const auto& s = session.screen();
    RECT area{};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &area, 0);
    const int aw = area.right - area.left, ah = area.bottom - area.top;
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
    RECT frame{0, 0, cw, ch};
    AdjustWindowRectEx(&frame, WS_OVERLAPPEDWINDOW, FALSE, 0);
    const int fw = frame.right - frame.left, fh = frame.bottom - frame.top;
    play = Play{};
    play.session = &session;
    const std::wstring caption = ownApp ? wide(session.title) : L"Krolmeister — " + wide(session.title);
    play.window = CreateWindowExW(0, L"KrolmeisterGame", caption.c_str(), WS_OVERLAPPEDWINDOW, area.left + std::max(0, (aw - fw) / 2),
                                  area.top + std::max(0, (ah - fh) / 2), fw, fh, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    placePicture();
    ShowWindow(play.window, SW_SHOW);
    if (settings.fullScreen) setFullScreen(true);

    Sound sound;
    // (Sound off, or no output: the game's sounds play on unheard at their real length all the same.)
    session.mixer().setGameClock(!(settings.sound && sound.start(&session.mixer())));

    // A frame every 33 thousandths of a second, as the other clients go; each is told the time really gone by.
    timeBeginPeriod(1);
    auto last = std::chrono::steady_clock::now();
    std::string packedMark = session.workMark();
    auto lastPackCheck = last;
    bool askedElsewhere = false;
    std::ofstream log(knownFolder(FOLDERID_LocalAppData) / L"krolmeister.log", std::ios::app);
    log << "\n== " << session.title << " (" << KROL_VERSION << ")\n";
    while (play.window) {
        MSG message;
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
            if (message.message == WM_QUIT) {
                PostQuitMessage(int(message.wParam));
                if (play.window) DestroyWindow(play.window);
                break;
            }
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
        if (!play.window) break;
        const auto now = std::chrono::steady_clock::now();
        const int ms = int(std::chrono::duration_cast<std::chrono::milliseconds>(now - last).count());
        if (ms < 33) {
            Sleep(DWORD(std::max(1, 33 - ms - 1)));
            continue;
        }
        last = now;
        // (Made small or without the focus, the game stops if the settings say so; made small it is not drawn.)
        if (!((play.minimized || play.inactive) && settings.background == 0)) {
            session.tick(uint32_t(std::clamp(ms, 1, 100)));
            // (What a scripted game's text box copied goes to the system's clipboard.)
#if KROL_EMULATION
            std::string copied;
            if (session.lua && session.lua->takeCopiedText(copied)) toClipboard(play.window, copied);
#endif
            holdPointer();
            if (!play.minimized) {
                HDC dc = GetDC(play.window);
                drawPicture(dc);
                ReleaseDC(play.window, dc);
            }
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
        if (session.quitAsked()) DestroyWindow(play.window);
        // Every few seconds: whatever is new in the working folder goes into the save file.
        if (now - lastPackCheck > std::chrono::seconds(3)) {
            lastPackCheck = now;
            const std::string mark = session.workMark();
            if (mark != packedMark) {
                packedMark = mark;
                if (!session.pack() && !askedElsewhere) {
                    askedElsewhere = true;
                    MessageBoxW(play.window, (L"Your saved games could not be written to\n" + session.saveFile.wstring() +
                                              L"\n\nThey are kept for now. Choose \"Elsewhere\" for this game in Krolmeister's first window "
                                              L"to keep them somewhere else.").c_str(),
                                L"Krolmeister", MB_OK | MB_ICONWARNING);
                }
            }
        }
    }
    timeEndPeriod(1);
    sound.stop();
    // (The game's program ended with a message of its own: shown, as the original shows it, before the game is closed.)
    if (!session.endMessage().empty()) {
        MessageBoxW(nullptr, wide(session.endMessage()).c_str(), wide(session.endCaption()).c_str(), MB_OK | MB_ICONWARNING);
    }
    session.keep();
    if (!session.pack()) {
        MessageBoxW(nullptr, (L"Your saved games could not be written to\n" + session.saveFile.wstring() +
                              L"\n\nThey are still in Krolmeister's working folder until this game is next opened. Choose "
                              L"\"Elsewhere\" for it to keep them somewhere else.").c_str(),
                    L"Krolmeister", MB_OK | MB_ICONWARNING);
    }
    log << session.said;
    play = Play{};
    return {};
}

// ── the dialogs ─────────────────────────────────────────────────────────────
std::wstring chooseFolder(HWND owner, const wchar_t* title) {
    BROWSEINFOW info{};
    info.hwndOwner = owner;
    info.lpszTitle = title;
    info.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
    PIDLIST_ABSOLUTE chosen = SHBrowseForFolderW(&info);
    if (!chosen) return {};
    wchar_t path[MAX_PATH * 4]{};
    SHGetPathFromIDListEx(chosen, path, DWORD(std::size(path)), GPFIDL_DEFAULT);
    CoTaskMemFree(chosen);
    return path;
}

INT_PTR CALLBACK settingsDialog(HWND dialog, UINT message, WPARAM w, LPARAM) {
    switch (message) {
        case WM_INITDIALOG: {
            CheckDlgButton(dialog, IDC_FULLSCREEN, settings.fullScreen ? BST_CHECKED : BST_UNCHECKED);
            HWND size = GetDlgItem(dialog, IDC_WINDOWSIZE);
            for (const wchar_t* choice : {L"Fitted to the screen", L"The game's own size", L"Twice the game's size", L"Three times the game's size"})
                SendMessageW(size, CB_ADDSTRING, 0, LPARAM(choice));
            SendMessageW(size, CB_SETCURSEL, WPARAM(settings.size), 0);
            CheckDlgButton(dialog, IDC_SMOOTH, settings.smooth ? BST_CHECKED : BST_UNCHECKED);
            CheckDlgButton(dialog, IDC_SOUND, settings.sound ? BST_CHECKED : BST_UNCHECKED);
            CheckRadioButton(dialog, IDC_PTRGAME, IDC_PTRSYSTEM, settings.gamePointer ? IDC_PTRGAME : IDC_PTRSYSTEM);
            CheckRadioButton(dialog, IDC_DEFBESIDE, IDC_DEFFOLDER, settings.savesBeside ? IDC_DEFBESIDE : IDC_DEFFOLDER);
            SetDlgItemTextW(dialog, IDC_FOLDERPATH, settings.savesFolder.c_str());
            CheckDlgButton(dialog, IDC_BONUSALL, settings.bonusEdition ? BST_CHECKED : BST_UNCHECKED);
            HWND text = GetDlgItem(dialog, IDC_TEXTLOOKALL);
            for (const wchar_t* choice : {L"Original", L"Smoothed", L"Native resolution"}) SendMessageW(text, CB_ADDSTRING, 0, LPARAM(choice));
            SendMessageW(text, CB_SETCURSEL, WPARAM(settings.textLook), 0);
            HWND background = GetDlgItem(dialog, IDC_BACKGROUND);
            for (const wchar_t* choice : {L"Pause the game", L"Pause the sound only", L"Keep playing"})
                SendMessageW(background, CB_ADDSTRING, 0, LPARAM(choice));
            SendMessageW(background, CB_SETCURSEL, WPARAM(settings.background), 0);
            return TRUE;
        }
        case WM_COMMAND:
            switch (LOWORD(w)) {
                case IDC_BROWSE: {
                    const std::wstring folder = chooseFolder(dialog, L"The folder for saved games");
                    if (!folder.empty()) {
                        SetDlgItemTextW(dialog, IDC_FOLDERPATH, folder.c_str());
                        CheckRadioButton(dialog, IDC_DEFBESIDE, IDC_DEFFOLDER, IDC_DEFFOLDER);
                    }
                    return TRUE;
                }
                case IDOK: {
                    settings.fullScreen = IsDlgButtonChecked(dialog, IDC_FULLSCREEN) == BST_CHECKED;
                    settings.size = int(SendDlgItemMessageW(dialog, IDC_WINDOWSIZE, CB_GETCURSEL, 0, 0));
                    if (settings.size < 0) settings.size = 0;
                    settings.smooth = IsDlgButtonChecked(dialog, IDC_SMOOTH) == BST_CHECKED;
                    settings.sound = IsDlgButtonChecked(dialog, IDC_SOUND) == BST_CHECKED;
                    settings.gamePointer = IsDlgButtonChecked(dialog, IDC_PTRGAME) == BST_CHECKED;
                    wchar_t folder[MAX_PATH * 4]{};
                    GetDlgItemTextW(dialog, IDC_FOLDERPATH, folder, int(std::size(folder)));
                    settings.savesFolder = folder;
                    // (A folder must be chosen for the second choice to mean anything.)
                    settings.savesBeside = IsDlgButtonChecked(dialog, IDC_DEFBESIDE) == BST_CHECKED || settings.savesFolder.empty();
                    settings.bonusEdition = IsDlgButtonChecked(dialog, IDC_BONUSALL) == BST_CHECKED;
                    settings.textLook = std::clamp(int(SendDlgItemMessageW(dialog, IDC_TEXTLOOKALL, CB_GETCURSEL, 0, 0)), 0, 2);
                    settings.background = std::clamp(int(SendDlgItemMessageW(dialog, IDC_BACKGROUND, CB_GETCURSEL, 0, 0)), 0, 2);
                    saveClientSettings();
                    EndDialog(dialog, IDOK);
                    return TRUE;
                }
                case IDCANCEL:
                    EndDialog(dialog, IDCANCEL);
                    return TRUE;
            }
            break;
    }
    return FALSE;
}

HFONT smallFont = nullptr;

void fillGames(HWND dialog, int choose) {
    HWND list = GetDlgItem(dialog, IDC_GAMES);
    SendMessageW(list, LB_RESETCONTENT, 0, 0);
    for (const Game& g : settings.games) {
        const std::wstring line = (g.title.empty() ? g.package.filename().wstring() : wide(g.title)) + L"    (" + g.package.wstring() + L")";
        SendMessageW(list, LB_ADDSTRING, 0, LPARAM(line.c_str()));
    }
    if (!settings.games.empty()) SendMessageW(list, LB_SETCURSEL, WPARAM(std::clamp(choose, 0, int(settings.games.size()) - 1)), 0);
}

int chosenGame(HWND dialog) { return int(SendDlgItemMessageW(dialog, IDC_GAMES, LB_GETCURSEL, 0, 0)); }

// Clear saved state (DD-035): finds in the game's file of saved games what takes the game back to where it was last
// left (LuaGame::keptState), asks, naming exactly that, and writes the file again without it; every other file in it
// is written back as it was.
void clearSavedState(HWND dialog, const Game& g) {
    const std::wstring title = wide(g.title.empty() ? pathText(g.package.filename()) : g.title);
    SavedState state;
    try {
        state = readSavedState(g);
    } catch (const std::exception& ex) {
        MessageBoxW(dialog, (L"The saved state of " + title + L" could not be read:\n" + wide(ex.what())).c_str(), L"Krolmeister",
                    MB_OK | MB_ICONWARNING);
        return;
    }
    const std::wstring question = wide(clearQuestion(utf8(title), state.kept));
    if (question.empty()) {
        MessageBoxW(dialog, (L"Nothing to clear: " + title + L" starts fresh each time it is opened, at its own start with "
                             L"nobody playing. Its saved games stay as they are.").c_str(),
                    L"Clear saved state", MB_OK | MB_ICONINFORMATION);
        return;
    }
    if (MessageBoxW(dialog, (question + L"\n\nThe file changed: " + state.file.wstring()).c_str(), L"Clear saved state",
                    MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) != IDYES) return;
    if (!krol::desktop::clearSavedState(state)) {
        MessageBoxW(dialog, (L"The saved games could not be written to\n" + state.file.wstring()).c_str(), L"Krolmeister", MB_OK | MB_ICONWARNING);
        return;
    }
    MessageBoxW(dialog, (L"The saved state of " + title + L" is cleared.").c_str(), L"Clear saved state", MB_OK | MB_ICONINFORMATION);
}

void showSavePlace(HWND dialog) {
    const int i = chosenGame(dialog);
    const bool any = i >= 0 && i < int(settings.games.size());
    std::wstring text = any ? L"In " + saveFileFor(settings.games[size_t(i)].package).wstring() : L"(no game chosen)";
    SetDlgItemTextW(dialog, IDC_SAVEPLACE, text.c_str());
    for (int id : {IDOK, IDC_REMOVE, IDC_SAVEBESIDE, IDC_SAVEELSEWHERE, IDC_CLEARSTATE, IDC_BONUSGAME, IDC_AWARDPICTURES, IDC_TEXTLOOKGAME}) EnableWindow(GetDlgItem(dialog, id), any);
    // (The chosen game's own settings: its Bonus Edition Content, DD-025, as for all games, on, or off; and its award
    // pictures, off, JPEG as the original, PNG or PNG made larger.)
    SendDlgItemMessageW(dialog, IDC_BONUSGAME, CB_SETCURSEL, WPARAM(any ? settings.games[size_t(i)].bonus : 0), 0);
    SendDlgItemMessageW(dialog, IDC_AWARDPICTURES, CB_SETCURSEL, WPARAM(any ? settings.games[size_t(i)].awardPictures : 0), 0);
    // (Its text, DD-033: as for all games, the original look, smoothed, or native resolution.)
    SendDlgItemMessageW(dialog, IDC_TEXTLOOKGAME, CB_SETCURSEL, WPARAM(any ? kTextLookShown[std::clamp(settings.games[size_t(i)].textLook, 0, 3)] : 0), 0);
    // (Games 1, 2 and V01 alone, DD-032: the set-up page's volume drift and the audio quality, shown only for them.)
    const bool library = any && soundLibraryFor(settings.games[size_t(i)].package);
    for (int id : {IDC_SETUPDRIFT, IDC_SETUPDRIFTLABEL, IDC_AUDIOQUALITY, IDC_AUDIOQUALITYLABEL})
        ShowWindow(GetDlgItem(dialog, id), library ? SW_SHOW : SW_HIDE);
    SendDlgItemMessageW(dialog, IDC_SETUPDRIFT, CB_SETCURSEL, WPARAM(any ? settings.games[size_t(i)].setupDrift : 0), 0);
    SendDlgItemMessageW(dialog, IDC_AUDIOQUALITY, CB_SETCURSEL, WPARAM(any ? settings.games[size_t(i)].audioQuality : 0), 0);
}

INT_PTR CALLBACK startDialog(HWND dialog, UINT message, WPARAM w, LPARAM) {
    switch (message) {
        case WM_INITDIALOG: {
            const std::wstring version = L"Krolmeister " + wide(KROL_VERSION);
            SetDlgItemTextW(dialog, IDC_VERSION, version.c_str());
            // (The version in small type, as the other clients show it.)
            HDC dc = GetDC(dialog);
            if (!smallFont) {
                smallFont = CreateFontW(-MulDiv(7, GetDeviceCaps(dc, LOGPIXELSY), 72), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                        OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
            }
            ReleaseDC(dialog, dc);
            SendDlgItemMessageW(dialog, IDC_VERSION, WM_SETFONT, WPARAM(smallFont), TRUE);
            for (const wchar_t* choice : {L"As for all games", L"On", L"Off"}) SendDlgItemMessageW(dialog, IDC_BONUSGAME, CB_ADDSTRING, 0, LPARAM(choice));
            for (const wchar_t* choice : {L"As for all games", L"Original", L"Smoothed", L"Native resolution"})
                SendDlgItemMessageW(dialog, IDC_TEXTLOOKGAME, CB_ADDSTRING, 0, LPARAM(choice));
            {
                const std::wstring larger = L"PNG, " + std::to_wstring(krol::game::kAwardPictureScale) + L" times larger";
                // (The faithful value writes each game's own form, a JPEG or a BMP by the game: no form named here,
                // where the game is not running to report it.)
                for (const std::wstring& choice : {std::wstring(L"Off"), std::wstring(L"As the original"), std::wstring(L"PNG"), larger})
                    SendDlgItemMessageW(dialog, IDC_AWARDPICTURES, CB_ADDSTRING, 0, LPARAM(choice.c_str()));
            }
            for (const wchar_t* choice : {L"Off", L"On, as the original"})
                SendDlgItemMessageW(dialog, IDC_SETUPDRIFT, CB_ADDSTRING, 0, LPARAM(choice));
            for (const wchar_t* choice : {L"As the original", L"Cleaner"})
                SendDlgItemMessageW(dialog, IDC_AUDIOQUALITY, CB_ADDSTRING, 0, LPARAM(choice));
            fillGames(dialog, 0);
            showSavePlace(dialog);
            return TRUE;
        }
        case WM_COMMAND:
            switch (LOWORD(w)) {
                case IDC_GAMES:
                    if (HIWORD(w) == LBN_SELCHANGE) showSavePlace(dialog);
                    if (HIWORD(w) == LBN_DBLCLK) SendMessageW(dialog, WM_COMMAND, IDOK, 0);
                    return TRUE;
                case IDC_OPEN: {
                    wchar_t file[MAX_PATH * 4]{};
                    OPENFILENAMEW open{sizeof(OPENFILENAMEW)};
                    open.hwndOwner = dialog;
                    open.lpstrFilter = L"Krolmeister game packages (*.krolpkg)\0*.krolpkg\0All files\0*.*\0";
                    open.lpstrFile = file;
                    open.nMaxFile = DWORD(std::size(file));
                    open.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_EXPLORER;
                    if (!GetOpenFileNameW(&open)) return TRUE;
                    if (!gameFor(file)) {
                        std::string title;
                        try {
                            title = krol::GamePackage(krol::openFile(utf8(file))).info().title;
                        } catch (const std::exception& ex) {
                            MessageBoxW(dialog, (L"This is not a game package Krolmeister can open:\n" + wide(ex.what())).c_str(), L"Krolmeister",
                                        MB_OK | MB_ICONWARNING);
                            return TRUE;
                        }
                        settings.games.insert(settings.games.begin(), Game{file, title, {}});
                        saveClientSettings();
                    }
                    int at = 0;
                    for (size_t i = 0; i < settings.games.size(); ++i) {
                        if (_wcsicmp(settings.games[i].package.c_str(), file) == 0) at = int(i);
                    }
                    fillGames(dialog, at);
                    showSavePlace(dialog);
                    return TRUE;
                }
                case IDC_REMOVE: {
                    // (Only taken off the list: the package and its saved games are left where they are.)
                    const int i = chosenGame(dialog);
                    if (i < 0 || i >= int(settings.games.size())) return TRUE;
                    settings.games.erase(settings.games.begin() + i);
                    saveClientSettings();
                    fillGames(dialog, i);
                    showSavePlace(dialog);
                    return TRUE;
                }
                case IDC_SAVEBESIDE:
                case IDC_SAVEELSEWHERE: {
                    const int i = chosenGame(dialog);
                    if (i < 0 || i >= int(settings.games.size())) return TRUE;
                    Game& g = settings.games[size_t(i)];
                    if (LOWORD(w) == IDC_SAVEBESIDE) {
                        g.saveFile.clear();
                        const bool was = settings.savesBeside;
                        settings.savesBeside = true;
                        const fs::path beside = saveFileFor(g.package);
                        settings.savesBeside = was;
                        g.saveFile = beside.wstring();
                    } else {
                        wchar_t file[MAX_PATH * 4]{};
                        const std::wstring suggested = saveFileFor(g.package).filename().wstring();
                        wcsncpy_s(file, suggested.c_str(), _TRUNCATE);
                        OPENFILENAMEW save{sizeof(OPENFILENAMEW)};
                        save.hwndOwner = dialog;
                        save.lpstrFilter = L"Krolmeister saved games (*.krolsave)\0*.krolsave\0";
                        save.lpstrDefExt = L"krolsave";
                        save.lpstrFile = file;
                        save.nMaxFile = DWORD(std::size(file));
                        save.Flags = OFN_PATHMUSTEXIST | OFN_EXPLORER;
                        if (!GetSaveFileNameW(&save)) return TRUE;
                        g.saveFile = file;
                    }
                    saveClientSettings();
                    showSavePlace(dialog);
                    return TRUE;
                }
                case IDC_CLEARSTATE: {
                    const int i = chosenGame(dialog);
                    if (i < 0 || i >= int(settings.games.size())) return TRUE;
                    clearSavedState(dialog, settings.games[size_t(i)]);
                    return TRUE;
                }
                case IDC_BONUSGAME: {
                    if (HIWORD(w) != CBN_SELCHANGE) return TRUE;
                    const int i = chosenGame(dialog);
                    if (i < 0 || i >= int(settings.games.size())) return TRUE;
                    const int chosen = int(SendDlgItemMessageW(dialog, IDC_BONUSGAME, CB_GETCURSEL, 0, 0));
                    settings.games[size_t(i)].bonus = std::clamp(chosen, 0, 2);
                    saveClientSettings();
                    return TRUE;
                }
                case IDC_TEXTLOOKGAME: {
                    if (HIWORD(w) != CBN_SELCHANGE) return TRUE;
                    const int i = chosenGame(dialog);
                    if (i < 0 || i >= int(settings.games.size())) return TRUE;
                    const int chosen = int(SendDlgItemMessageW(dialog, IDC_TEXTLOOKGAME, CB_GETCURSEL, 0, 0));
                    settings.games[size_t(i)].textLook = kTextLookShown[std::clamp(chosen, 0, 3)];
                    saveClientSettings();
                    return TRUE;
                }
                case IDC_AWARDPICTURES: {
                    if (HIWORD(w) != CBN_SELCHANGE) return TRUE;
                    const int i = chosenGame(dialog);
                    if (i < 0 || i >= int(settings.games.size())) return TRUE;
                    const int chosen = int(SendDlgItemMessageW(dialog, IDC_AWARDPICTURES, CB_GETCURSEL, 0, 0));
                    settings.games[size_t(i)].awardPictures = std::clamp(chosen, 0, 3);
                    saveClientSettings();
                    return TRUE;
                }
                case IDC_SETUPDRIFT:
                case IDC_AUDIOQUALITY: {
                    if (HIWORD(w) != CBN_SELCHANGE) return TRUE;
                    const int i = chosenGame(dialog);
                    if (i < 0 || i >= int(settings.games.size())) return TRUE;
                    const int chosen = std::clamp(int(SendDlgItemMessageW(dialog, LOWORD(w), CB_GETCURSEL, 0, 0)), 0, 1);
                    if (LOWORD(w) == IDC_SETUPDRIFT) settings.games[size_t(i)].setupDrift = chosen;
                    else settings.games[size_t(i)].audioQuality = chosen;
                    saveClientSettings();
                    return TRUE;
                }
                case IDC_SETTINGS:
                    DialogBoxW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(IDD_SETTINGS), dialog, settingsDialog);
                    showSavePlace(dialog);
                    return TRUE;
                case IDOK: {
                    const int i = chosenGame(dialog);
                    if (i < 0 || i >= int(settings.games.size())) return TRUE;
                    const std::wstring package = settings.games[size_t(i)].package;
                    ShowWindow(dialog, SW_HIDE);
                    const std::string trouble = playGame(package);
                    ShowWindow(dialog, SW_SHOW);
                    SetForegroundWindow(dialog);
                    if (!trouble.empty()) {
                        MessageBoxW(dialog, (L"The game could not be opened:\n" + wide(trouble)).c_str(), L"Krolmeister", MB_OK | MB_ICONWARNING);
                    }
                    int at = 0;
                    for (size_t k = 0; k < settings.games.size(); ++k) {
                        if (settings.games[k].package == package) at = int(k);
                    }
                    fillGames(dialog, at);
                    showSavePlace(dialog);
                    return TRUE;
                }
                case IDCANCEL:
                    EndDialog(dialog, IDCANCEL);
                    return TRUE;
            }
            break;
    }
    return FALSE;
}

// ── the test ────────────────────────────────────────────────────────────────
// A game run unseen, frame by frame of 33 thousandths, for so long; its log to the console and its last picture
// to a file. The saves go to a folder given, or a new one under the system's temporary folder. Only in a build
// with the test tools (KROL_TEST_TOOLS); never in a client for players.
#ifdef KROL_TEST_TOOLS
int test(const std::vector<std::wstring>& args) {
    if (AttachConsole(ATTACH_PARENT_PROCESS)) {
        FILE* stream = nullptr;
        freopen_s(&stream, "CONOUT$", "w", stdout);
        freopen_s(&stream, "CONOUT$", "w", stderr);
    }
    std::wstring package, shot, saves;
    double seconds = 10;
    for (size_t i = 0; i < args.size(); ++i) {
        if (args[i] == L"--play" && i + 2 < args.size()) {
            package = args[i + 1];
            seconds = _wtof(args[i + 2].c_str());
            i += 2;
        } else if (args[i] == L"--shot" && i + 1 < args.size()) {
            shot = args[++i];
        } else if (args[i] == L"--saves" && i + 1 < args.size()) {
            saves = args[++i];
        }
    }
    if (saves.empty()) {
        wchar_t temp[MAX_PATH]{};
        GetTempPathW(MAX_PATH, temp);
        saves = (fs::path(temp) / (L"krolwin-test-" + std::to_wstring(GetCurrentProcessId()))).wstring();
    }
    Session session;
    try {
        session.open(package, fs::path(saves) / L"work", fs::path(saves) / L"test.krolsave", windowsPlatform(std::make_shared<WindowBoxes>()));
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
    if (!shot.empty()) krol::tools::savePng(utf8(shot), session.screen());
    std::printf("ok: %d frames%s\n", frames, packed ? "" : " (the saves could not be packed)");
    std::fflush(stdout);
    return 0;
}
#endif  // KROL_TEST_TOOLS

}  // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    int count = 0;
    wchar_t** given = CommandLineToArgvW(GetCommandLineW(), &count);
    std::vector<std::wstring> args(given + std::min(count, 1), given + count);
    LocalFree(given);
    if (args.size() >= 2 && args[0] == L"--home") {
        homeFolder = fs::absolute(args[1]);
        std::error_code failed;
        fs::create_directories(homeFolder, failed);
        args.erase(args.begin(), args.begin() + 2);
    }
    // (A game's own app: NAME.exe with NAME.krolpkg beside it, started with nothing given. Its settings and saves are
    // its own, in %APPDATA%\NAME, unless --home names a folder.)
    fs::path ownPackage;
    if (args.empty()) {
        wchar_t self[MAX_PATH * 4]{};
        GetModuleFileNameW(nullptr, self, DWORD(std::size(self)));
        const fs::path program(self);
        const fs::path beside = program.parent_path() / (program.stem().wstring() + L".krolpkg");
        std::error_code missing;
        if (fs::is_regular_file(beside, missing)) {
            ownApp = true;
            ownPackage = beside;
            if (homeFolder.empty()) {
                homeFolder = knownFolder(FOLDERID_RoamingAppData).parent_path() / program.stem();
                fs::create_directories(homeFolder, missing);
            }
        }
    }
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    loadClientSettings();
#ifdef KROL_TEST_TOOLS
    if (!args.empty() && args[0] == L"--play") return test(args);
#endif
    if (ownApp) {
        const std::string trouble = playGame(ownPackage.wstring());
        if (!trouble.empty()) MessageBoxW(nullptr, (L"The game could not be opened:\n" + wide(trouble)).c_str(), ownPackage.stem().c_str(), MB_OK | MB_ICONWARNING);
        CoUninitialize();
        return 0;
    }
    // A package given (as Windows gives a file opened with the program): straight into its game.
    if (!args.empty() && fs::exists(args[0])) {
        const std::string trouble = playGame(fs::absolute(args[0]).wstring());
        if (!trouble.empty()) MessageBoxW(nullptr, (L"The game could not be opened:\n" + wide(trouble)).c_str(), L"Krolmeister", MB_OK | MB_ICONWARNING);
        return 0;
    }
    DialogBoxW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(IDD_START), nullptr, startDialog);
    if (smallFont) DeleteObject(smallFont);
    CoUninitialize();
    return 0;
}
