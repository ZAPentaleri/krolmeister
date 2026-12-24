// Part of the Krolmeister Project (2019-2026).
// What the desktop clients share apart from their windows, dialogs and sound: see desktop.h.

#include "desktop.h"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <cstdio>
#include <strings.h>
#endif

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>

#include "base/json.h"
#include "client/opening.h"
#if KROL_NEO
#include "neo/files.h"
#endif

namespace krol::desktop {

Settings settings;
fs::path homeFolder;

// ── text and files ──────────────────────────────────────────────────────────
#ifdef _WIN32
namespace {
std::wstring wideText(const std::string& s) {
    if (s.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0);
    std::wstring out(size_t(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), out.data(), n);
    return out;
}
std::string utf8Text(const std::wstring& s) {
    if (s.empty()) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0, nullptr, nullptr);
    std::string out(size_t(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, s.data(), int(s.size()), out.data(), n, nullptr, nullptr);
    return out;
}
}  // namespace
std::string pathText(const fs::path& p) { return utf8Text(p.wstring()); }
fs::path textPath(const std::string& utf8) { return fs::path(wideText(utf8)); }
#else
std::string pathText(const fs::path& p) { return p.string(); }
fs::path textPath(const std::string& utf8) { return fs::path(utf8); }
#endif

namespace {
const char kDigits64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
}

std::string toBase64(const Bytes& in) {
    std::string out;
    out.reserve((in.size() + 2) / 3 * 4);
    for (size_t i = 0; i < in.size(); i += 3) {
        const uint32_t n = uint32_t(in[i]) << 16 | (i + 1 < in.size() ? uint32_t(in[i + 1]) << 8 : 0) | (i + 2 < in.size() ? in[i + 2] : 0);
        out.push_back(kDigits64[n >> 18 & 63]);
        out.push_back(kDigits64[n >> 12 & 63]);
        out.push_back(i + 1 < in.size() ? kDigits64[n >> 6 & 63] : '=');
        out.push_back(i + 2 < in.size() ? kDigits64[n & 63] : '=');
    }
    return out;
}

Bytes fromBase64(const std::string& in) {
    Bytes out;
    uint32_t n = 0;
    int bits = 0;
    for (char c : in) {
        const char* at = std::strchr(kDigits64, c);
        if (c == '=' || !at || !c) continue;
        n = n << 6 | uint32_t(at - kDigits64);
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out.push_back(uint8_t(n >> bits & 0xFF));
        }
    }
    return out;
}

std::string jsonText(const std::string& s) {
    std::string out = "\"";
    for (unsigned char c : s) {
        if (c == '"' || c == '\\') {
            out.push_back('\\');
            out.push_back(char(c));
        } else if (c < 0x20) {
            char e[8];
            std::snprintf(e, sizeof(e), "\\u%04x", c);
            out += e;
        } else {
            out.push_back(char(c));
        }
    }
    return out + "\"";
}

std::string savesText(const std::string& packageName, const std::vector<std::pair<std::string, std::string>>& files) {
    std::string text = "{\n \"krolmeister\": \"saves\",\n \"version\": 1,\n \"package\": " + jsonText(packageName) + ",\n \"files\": {";
    bool first = true;
    for (const auto& [name, base64] : files) {
        text += std::string(first ? "\n" : ",\n") + "  " + jsonText(name) + ": \"" + base64 + "\"";
        first = false;
    }
    text += files.empty() ? "}\n}\n" : "\n }\n}\n";
    return text;
}

bool readFile(const fs::path& p, Bytes& out) {
    std::ifstream in(p, std::ios::binary);
    if (!in) return false;
    out.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    return true;
}

bool writeFile(const fs::path& p, const std::string& data) {
    fs::path part = p;
    part += ".part";
    {
        std::ofstream out(part, std::ios::binary | std::ios::trunc);
        if (!out) return false;
        out.write(data.data(), std::streamsize(data.size()));
        out.flush();
        out.close();
        if (!out) return false;
    }
#ifdef _WIN32
    const bool moved = MoveFileExW(part.c_str(), p.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != FALSE;
#else
    const bool moved = std::rename(part.c_str(), p.c_str()) == 0;
#endif
    if (!moved) {
        std::error_code failed;
        fs::remove(part, failed);
        return false;
    }
    return true;
}

// ── the client's settings ───────────────────────────────────────────────────
void loadSettings(const fs::path& file) {
    std::ifstream in(file);
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        // (A file written by another program may begin with the mark some put before UTF-8.)
        if (line.size() >= 3 && uint8_t(line[0]) == 0xEF && uint8_t(line[1]) == 0xBB && uint8_t(line[2]) == 0xBF) line.erase(0, 3);
        const size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string key = line.substr(0, eq), value = line.substr(eq + 1);
        if (key == "fullscreen") settings.fullScreen = value == "1";
        else if (key == "size") settings.size = std::clamp(std::atoi(value.c_str()), 0, 3);
        else if (key == "smooth") settings.smooth = value == "1";
        else if (key == "sound") settings.sound = value == "1";
        else if (key == "pointer") settings.gamePointer = value != "system";
        else if (key == "saves") settings.savesBeside = value != "folder";
        else if (key == "savesfolder") settings.savesFolder = textPath(value);
        else if (key == "bonus") settings.bonusEdition = value != "0";
        else if (key == "smoothtext") settings.textLook = std::clamp(std::atoi(value.c_str()), 0, 2);
        else if (key == "background") settings.background = value == "sound" ? 1 : value == "nothing" ? 2 : 0;
        else if (key == "debugoutput") settings.debugOutput = value == "1";
        else if (key == "testingmode") settings.testingMode = value == "1";
        else if (key == "sidecar") settings.sidecar = value == "1";
        else if (key == "clockformat") settings.clockFormat24 = value == "24";
        else if (key == "enablegamma") settings.enableGamma = value == "1" ? 1 : value == "0" ? 0 : -1;
        else if (key == "openanyway") {
            if (!value.empty()) settings.openAnyway.push_back(value);
        } else if (key == "game") {
            // (the package, its title, its own save file, its Bonus Edition Content, its award pictures, its set-up
            // page drift, its audio quality and its text, apart by tabs; a line may end after the third part or any
            // later one, and the parts it lacks keep their defaults)
            std::vector<std::string> parts;
            for (size_t from = 0;;) {
                const size_t tab = value.find('\t', from);
                parts.push_back(value.substr(from, tab == std::string::npos ? std::string::npos : tab - from));
                if (tab == std::string::npos) break;
                from = tab + 1;
            }
            Game g;
            g.package = textPath(parts[0]);
            if (parts.size() > 1) g.title = parts[1];
            if (parts.size() > 2) g.saveFile = textPath(parts[2]);
            if (parts.size() > 3) g.bonus = std::clamp(std::atoi(parts[3].c_str()), 0, 2);
            if (parts.size() > 4) g.awardPictures = std::clamp(std::atoi(parts[4].c_str()), 0, 3);
            if (parts.size() > 5) g.setupDrift = std::clamp(std::atoi(parts[5].c_str()), 0, 1);
            if (parts.size() > 6) g.audioQuality = std::clamp(std::atoi(parts[6].c_str()), 0, 1);
            if (parts.size() > 7) g.textLook = std::clamp(std::atoi(parts[7].c_str()), 0, 3);
            if (!g.package.empty()) settings.games.push_back(g);
        }
    }
}

void saveSettings(const fs::path& file, const std::string& firstLine) {
    std::error_code failed;
    fs::create_directories(file.parent_path(), failed);
    std::string text = firstLine + "\n";
    text += "fullscreen=" + std::string(settings.fullScreen ? "1" : "0") + "\n";
    text += "size=" + std::to_string(settings.size) + "\n";
    text += "smooth=" + std::string(settings.smooth ? "1" : "0") + "\n";
    text += "sound=" + std::string(settings.sound ? "1" : "0") + "\n";
    text += "pointer=" + std::string(settings.gamePointer ? "game" : "system") + "\n";
    text += "saves=" + std::string(settings.savesBeside ? "beside" : "folder") + "\n";
    text += "savesfolder=" + pathText(settings.savesFolder) + "\n";
    text += "bonus=" + std::string(settings.bonusEdition ? "1" : "0") + "\n";
    text += "smoothtext=" + std::to_string(settings.textLook) + "\n";
    text += "background=" + std::string(settings.background == 1 ? "sound" : settings.background == 2 ? "nothing" : "all") + "\n";
    if (settings.debugOutput) text += "debugoutput=1\n";
    if (settings.testingMode) text += "testingmode=1\n";
    if (settings.sidecar) text += "sidecar=1\n";
    if (settings.clockFormat24) text += "clockformat=24\n";
    if (settings.enableGamma >= 0) text += "enablegamma=" + std::to_string(settings.enableGamma) + "\n";
    for (const std::string& key : settings.openAnyway) text += "openanyway=" + key + "\n";
    for (const Game& g : settings.games)
        text += "game=" + pathText(g.package) + "\t" + g.title + "\t" + pathText(g.saveFile) + "\t" + std::to_string(g.bonus) + "\t" +
                std::to_string(g.awardPictures) + "\t" + std::to_string(g.setupDrift) + "\t" + std::to_string(g.audioQuality) + "\t" +
                std::to_string(g.textLook) + "\n";
    writeFile(file, text);
}

Game* gameFor(const fs::path& package) {
    for (Game& g : settings.games) {
#ifdef _WIN32
        if (_wcsicmp(g.package.c_str(), package.c_str()) == 0) return &g;
#else
        if (g.package == package) return &g;
#endif
    }
    return nullptr;
}

bool bonusFor(const fs::path& package) {
    const Game* g = gameFor(package);
    if (g && g->bonus == 1) return true;
    if (g && g->bonus == 2) return false;
    return settings.bonusEdition;
}

krol::game::TextLook textLookFor(const fs::path& package) {
    using krol::game::TextLook;
    const Game* g = gameFor(package);
    if (g && g->textLook == 1) return TextLook::smoothed;
    if (g && g->textLook == 2) return TextLook::original;
    if (g && g->textLook == 3) return TextLook::native;
    return settings.textLook == 1 ? TextLook::smoothed : settings.textLook == 2 ? TextLook::native : TextLook::original;
}

krol::game::AwardPictures awardPicturesFor(const fs::path& package) {
    const Game* g = gameFor(package);
    return krol::game::AwardPictures(g ? std::clamp(g->awardPictures, 0, 3) : 0);
}

bool setupDriftFor(const fs::path& package) {
    const Game* g = gameFor(package);
    return g && g->setupDrift == 1;
}

bool libraryOriginalFor(const fs::path& package) {
    const Game* g = gameFor(package);
    return !g || g->audioQuality == 0;
}

bool soundLibraryFor(const fs::path& package) {
    static std::map<fs::path, bool> known;
    const auto found = known.find(package);
    if (found != known.end()) return found->second;
    bool library = false;
    try {
#if KROL_EMULATION
        library = krol::game::Engine::soundLibraryGame(krol::GamePackage(krol::openFile(pathText(package))));
#endif
    } catch (const std::exception&) {
        library = false;  // (a package not there now, or not readable: no such settings shown)
    }
    known[package] = library;
    return library;
}

fs::path saveFileFor(const fs::path& package) {
    if (Game* g = gameFor(package); g && !g->saveFile.empty()) return g->saveFile;
    fs::path name = package.stem();
    name += ".krolsave";
    if (!homeFolder.empty()) return homeFolder / name;
    if (!settings.savesBeside && !settings.savesFolder.empty()) return settings.savesFolder / name;
    return package.parent_path() / name;
}

// ── Clear saved state ───────────────────────────────────────────────────────
SavedState readSavedState(const Game& g) {
    SavedState out;
    out.file = saveFileFor(g.package);
    krol::Json data;
    Bytes bytes;
    if (readFile(out.file, bytes) && !bytes.empty()) {
        data = krol::Json::parse(std::string(bytes.begin(), bytes.end()));
        if (data["krolmeister"].str() != "saves") throw krol::Error("it is not a file of saved games");
    }
    out.packageName = data["package"].str();
    std::vector<std::string> names;
    for (const auto& [name, value] : data["files"].object) {
        names.push_back(name);
        out.files.emplace_back(name, value.str());
    }
    krol::GamePackage package(krol::openFile(pathText(g.package)));
#if KROL_EMULATION
    out.kept = krol::lua::LuaGame::keptState(package, names, [&](const std::string& wanted) {
        const Bytes b = fromBase64(data["files"][wanted].str());
        return std::string(b.begin(), b.end());
    });
#endif
    return out;
}

std::string clearQuestion(const std::string& title, const KeptState& state) {
    const std::string head = "Clear the saved state of " + title + "?\n\n";
    const std::string use = "Use it when the game is stuck or keeps going wrong at the same place.\n\n";
    if (state.kind == "progress") {
        return head + "Removed: the progress Krolmeister kept when you last left the game, so it opens at its own menu without "
                      "going back to where it was. " + use + "Kept: the games you saved yourself in the game, and its settings.";
    }
    return {};
}

bool clearSavedState(const SavedState& state) {
    std::vector<std::pair<std::string, std::string>> files;
    for (const auto& [name, value] : state.files) {
        if (std::find(state.kept.files.begin(), state.kept.files.end(), name) == state.kept.files.end()) files.emplace_back(name, value);
    }
    return writeFile(state.file, savesText(state.packageName, files));
}

// ── a game being played ─────────────────────────────────────────────────────
void Session::open(const fs::path& packagePath, const fs::path& workFolder, const fs::path& saves, const Platform& platform) {
    work = workFolder;
    saveFile = saves;
    packageName = pathText(packagePath.filename());
    awardPictures = awardPicturesFor(packagePath);
    setupDrift = setupDriftFor(packagePath);
    libraryOriginal = libraryOriginalFor(packagePath);
    textLook = textLookFor(packagePath);
    package = std::make_shared<krol::GamePackage>(krol::openFile(pathText(packagePath)));
    title = package->info().title;
    const std::string unrecognized = krol::client::unrecognizedContent(package);
    if (!unrecognized.empty() &&
        std::find(settings.openAnyway.begin(), settings.openAnyway.end(), unrecognized) == settings.openAnyway.end()) {
        if (!platform.askUnrecognized || !platform.askUnrecognized()) throw Declined();
        settings.openAnyway.push_back(unrecognized);
    }
    prepareWork();
    krol::client::OpeningSettings opening;
    opening.openAnyway = unrecognized;
    opening.saveFolder = pathText(work);
    opening.awardPictures = awardPictures;
    opening.textLook = textLook;
    opening.showPointer = settings.gamePointer;
    if (platform.language && !platform.language->empty()) opening.language = platform.language;
    opening.debugOutput = settings.debugOutput;
    opening.boxes = platform.boxes;
    const auto typeface = platform.typeface;
    opening.typeface = [typeface](const krol::lua::StandInFont& face, std::string& notes) -> std::optional<Bytes> {
        Bytes bytes = typeface ? typeface(face.file) : Bytes{};
        if (bytes.empty()) {
            notes += std::string("typeface ") + face.kind + " is missing\n";
            return std::nullopt;
        }
        return bytes;
    };
    opening.testingMode = settings.testingMode;
    opening.clockFormat24 = settings.clockFormat24;
    opening.setupDrift = setupDrift;
    opening.libraryOriginal = libraryOriginal;
    opening.enableGamma = settings.enableGamma;
    opening.fullScreen = settings.fullScreen;
    opening.bonusEdition = bonusFor(packagePath);
    opening.windowMode = settings.fullScreen ? 0 : 2;
    opening.sidecar = settings.sidecar;
    // (A game's web link, Game:ShowLink: handed to the system, as the original does; only a web or mail address.)
    const auto openLink = platform.openLink;
    opening.linkOpener = [openLink](const std::string& url) {
        std::string lower = url.substr(0, 8);
        for (char& c : lower) c = char(std::tolower(static_cast<unsigned char>(c)));
        if (lower.rfind("http://", 0) != 0 && lower.rfind("https://", 0) != 0 && lower.rfind("mailto:", 0) != 0) return false;
        return openLink ? openLink(url) : false;
    };
    // (A game whose logic is in its data chunks: where it had got to, kept in the working folder.)
    std::optional<Bytes> kept;
#if KROL_EMULATION
    if (!neoPackage(*package) && !krol::lua::LuaGame::isLuaGame(*package)) {
        Bytes bytes;
        if (readFile(work / "progress.kept", bytes) && !bytes.empty()) kept = std::move(bytes);
    }
#endif
    krol::client::OpenedGame opened = krol::client::openGame(package, opening, kept, said);
#if KROL_EMULATION
    lua = std::move(opened.lua);
    classic = std::move(opened.classic);
#endif
#if KROL_NEO
    neo = std::move(opened.neo);
#endif
}

bool Session::neoPackage(const krol::GamePackage& p) {
#if KROL_NEO
    return krol::neo::isNeoPackage(p);
#else
    (void)p;
    return false;
#endif
}

#if KROL_EMULATION && KROL_NEO
const krol::game::Surface& Session::screen() const { return neo ? neo->screen() : lua ? lua->screen() : classic->screen(); }
krol::game::Mixer& Session::mixer() { return neo ? neo->mixer() : lua ? lua->mixer() : classic->mixer(); }
bool Session::quitAsked() const { return neo ? neo->quitAsked() : lua ? lua->quitAsked() : classic->quitAsked(); }
const std::string& Session::endMessage() const { return neo ? neo->endMessage() : lua ? lua->endMessage() : classic->endMessage(); }
const std::string& Session::endCaption() const { return neo ? neo->endCaption() : lua ? lua->endCaption() : classic->endCaption(); }
#elif KROL_EMULATION
const krol::game::Surface& Session::screen() const { return lua ? lua->screen() : classic->screen(); }
krol::game::Mixer& Session::mixer() { return lua ? lua->mixer() : classic->mixer(); }
bool Session::quitAsked() const { return lua ? lua->quitAsked() : classic->quitAsked(); }
const std::string& Session::endMessage() const { return lua ? lua->endMessage() : classic->endMessage(); }
const std::string& Session::endCaption() const { return lua ? lua->endCaption() : classic->endCaption(); }
#else
const krol::game::Surface& Session::screen() const { return neo->screen(); }
krol::game::Mixer& Session::mixer() { return neo->mixer(); }
bool Session::quitAsked() const { return neo->quitAsked(); }
const std::string& Session::endMessage() const { return neo->endMessage(); }
const std::string& Session::endCaption() const { return neo->endCaption(); }
#endif

void Session::tick(uint32_t ms) {
    try {
#if KROL_NEO
        if (neo) neo->tick(ms);
#endif
#if KROL_EMULATION
        if (lua) lua->tick(ms);
        if (classic) classic->tick(ms);
#endif
    } catch (const std::exception& ex) {
        said += std::string("the game stopped: ") + ex.what() + "\n";
    }
#if KROL_NEO
    if (neo) {
        for (const std::string& line : neo->takeLog()) said += line + "\n";
        return;
    }
#endif
#if KROL_EMULATION
    for (const std::string& line : lua ? lua->takeLog() : classic->takeLog()) said += line + "\n";
    // (A picture of the screen the player took (game 18's cheat-mode P): kept as a numbered PNG in the folder the saved
    // games are kept in, after the last there.)
    std::string name, png;
    while (classic && classic->takePicture(name, png)) {
        const fs::path folder = saveFile.parent_path();
        fs::path file;
        for (int n = 1; n < 100000; ++n) {
            file = folder / ("Screenshot" + std::to_string(n) + ".png");
            if (!fs::exists(file)) break;
        }
        std::ofstream out(file, std::ios::binary);
        out.write(png.data(), std::streamsize(png.size()));
        said += (out ? "picture kept as " : "a picture could not be kept as ") + pathText(file) + "\n";
    }
    // (An award's picture, where the player chose to have the game's award pictures written: in a folder of the title's
    // own beside its saved games, named for the save file, a file of the same name replaced as the original replaces it.)
    std::string bytes;
    while ((lua ? lua->awards() : classic->awards()).takePicture(name, bytes)) {
        fs::path folderName = saveFile.stem();
        folderName += " awards";
        const fs::path folder = saveFile.parent_path() / folderName;
        std::error_code failed;
        fs::create_directories(folder, failed);
        const fs::path file = folder / textPath(name);
        said += (writeFile(file, bytes) ? "award picture kept as " : "an award picture could not be kept as ") + pathText(file) + "\n";
    }
#endif
}

void Session::pointer(int x, int y, bool left, bool right) {
#if KROL_NEO
    if (neo) neo->pointer(x, y, left, right);
#endif
#if KROL_EMULATION
    if (lua) lua->pointer(x, y, left, right);
    if (classic) {
        using Engine = krol::game::Engine;
        classic->pointer(x, y, (left ? uint32_t(Engine::kLeftButton) : 0u) | (right ? uint32_t(Engine::kRightButton) : 0u));
    }
#endif
}

void Session::wheel(int lines) {
#if KROL_EMULATION
    if (classic) classic->wheel(lines);
#else
    (void)lines;
#endif
}

void Session::wheelTurned(int units, int systemLines) {
#if KROL_NEO
    if (neo) neo->wheel(units);
#endif
#if KROL_EMULATION
    if (lua) {
        lua->setWheelLines(systemLines);
        lua->wheel(units);
    }
    if (classic) classic->wheelTurned(units);
#else
    (void)systemLines;
#endif
}

void Session::keysToGame() {
    const auto actions = keyboard.take();
#if KROL_NEO
    if (neo) neo->keyboard(actions);
#endif
#if KROL_EMULATION
    if (lua) lua->keyboard(actions);
    if (classic) krol::input::deliver(*classic, actions);
#endif
}

void Session::keep() {
#if KROL_EMULATION
    if (!classic || !classic->gameUnderWay()) return;
    try {
        const Bytes bytes = classic->save();
        writeFile(work / "progress.kept", std::string(bytes.begin(), bytes.end()));
    } catch (const std::exception& ex) {
        said += std::string("the game could not be kept: ") + ex.what() + "\n";
    }
#endif
}

std::string Session::workMark() const {
    std::string mark;
    std::error_code failed;
    for (const auto& entry : fs::directory_iterator(work, failed)) {
        if (!entry.is_regular_file(failed) || entry.path().extension() == ".part") continue;
        mark += pathText(entry.path().filename()) + ":" + std::to_string(entry.file_size(failed)) + ":" +
                std::to_string(entry.last_write_time(failed).time_since_epoch().count()) + ";";
    }
    return mark;
}

bool Session::pack() {
    std::vector<std::pair<std::string, fs::path>> files;
    std::error_code failed;
    for (const auto& entry : fs::directory_iterator(work, failed)) {
        const fs::path ext = entry.path().extension();
        if (!entry.is_regular_file(failed) || ext == ".part" || ext == ".new") continue;
        files.emplace_back(pathText(entry.path().filename()), entry.path());
    }
    std::sort(files.begin(), files.end());
    std::vector<std::pair<std::string, std::string>> packed;
    for (const auto& [name, path] : files) {
        Bytes bytes;
        if (!readFile(path, bytes)) continue;
        packed.emplace_back(name, toBase64(bytes));
    }
    return writeFile(saveFile, savesText(packageName, packed));
}

void Session::prepareWork() {
    std::error_code failed;
    fs::create_directories(work, failed);
    for (const auto& entry : fs::directory_iterator(work, failed)) {
        if (entry.is_regular_file(failed)) fs::remove(entry.path(), failed);
    }
    Bytes text;
    if (!readFile(saveFile, text) || text.empty()) return;
    try {
        const krol::Json data = krol::Json::parse(std::string(text.begin(), text.end()));
        if (data["krolmeister"].str() != "saves") throw krol::Error("it is not a file of saved games");
        for (const auto& [name, value] : data["files"].object) {
            // (Only plain file names: nothing in the file may write outside the folder.)
            if (name.empty() || name.find_first_of("/\\:") != std::string::npos || name == "." || name == "..") continue;
            const Bytes bytes = fromBase64(value.str());
            writeFile(work / textPath(name), std::string(bytes.begin(), bytes.end()));
        }
    } catch (const std::exception& ex) {
        said += "the saved games in " + pathText(saveFile) + " could not be read: " + ex.what() + "\n";
    }
}

std::string languageTag(const std::string& locale) {
    std::string tag;
    for (char c : locale) {
        if (c == '.' || c == '@') break;
        tag += c == '_' ? '-' : c;
    }
    if (tag == "C" || tag == "POSIX") return {};
    return tag;
}

}  // namespace krol::desktop
