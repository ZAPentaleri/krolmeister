// Part of the Krolmeister Project (2019-2026).
// Opening a game, the same in every client (see opening.h).
#include "opening.h"

#include <exception>
#include <utility>

#if KROL_EMULATION
#include "../chunk/saves.h"
#include "../lua/script_check.h"
#endif

namespace krol::client {

namespace {

// Gives a game each stand-in typeface the client can read.
template <typename Game>
void giveTypefaces(Game& game, const OpeningSettings& settings, std::string& said) {
    for (const lua::StandInFont& face : lua::kStandInFonts) {
        std::optional<Bytes> bytes = settings.typeface(face, said);
        if (bytes) game.setFont(face.kind, std::move(*bytes));
    }
}

#if KROL_EMULATION
// The player's settings for a game whose logic is in its data chunks (see OpeningSettings).
void giveSettings(game::Engine& engine, const OpeningSettings& settings, std::string& said) {
    engine.awards().setPictures(settings.awardPictures);
    engine.setDebugOutput(settings.debugOutput);
    engine.setBoxShower(settings.boxes);
    engine.setTestingMode(settings.testingMode);
    engine.setClockFormat24(settings.clockFormat24);
    engine.setSetupDrift(settings.setupDrift);
    engine.setLibraryAudio(settings.libraryOriginal);
    engine.setTextLook(settings.textLook);
    // (Games 10 to 13 offer their brightness only full screen, as the originals do.)
    if (settings.enableGamma) engine.setEnableGamma(*settings.enableGamma);
    if (settings.fullScreen) engine.setFullScreen(*settings.fullScreen);
    // (Games 16 to 18 set their interface's texts and captions in the stand-in typefaces, as the Lua games do, and
    // game V01 its launcher's dialog; see Engine::wantsTypefaces.)
    if (settings.typeface && engine.wantsTypefaces()) giveTypefaces(engine, settings, said);
}

// A game whose logic is in its data chunks, made ready: its saves' folder, its pointer and the player's settings,
// all given before any kept progress is put back.
std::unique_ptr<game::Engine> readied(const std::shared_ptr<GamePackage>& package, const OpeningSettings& settings, std::string& said) {
    auto made = std::make_unique<game::Engine>(package);
    if (settings.saveFolder) made->setSaveStore(std::make_shared<game::FileSaveStore>(*settings.saveFolder));
    if (settings.showPointer) made->showPointer(*settings.showPointer);
    giveSettings(*made, settings, said);
    return made;
}
#endif

}  // namespace

std::string unrecognizedContent(const std::shared_ptr<GamePackage>& package) {
#if KROL_EMULATION
#if KROL_NEO
    if (neo::isNeoPackage(*package)) return "";
#endif
    if (!lua::LuaGame::isLuaGame(*package)) return "";
    return lua::checkScripts(*package).key();
#else
    (void)package;
    return "";
#endif
}

OpenedGame openGame(const std::shared_ptr<GamePackage>& package, const OpeningSettings& settings, const std::optional<Bytes>& kept,
                    std::string& said) {
    OpenedGame opened;
#if KROL_NEO
    // (A NEO game: its typefaces and the player's settings that apply to it; it keeps its progress in its saves.)
    if (neo::isNeoPackage(*package)) {
        opened.neo = std::make_unique<neo::NeoGame>(neo::packageFiles(package));
        neo::NeoGame& game = *opened.neo;
        if (settings.saveFolder) game.setSaveFolder(*settings.saveFolder);
        if (settings.showPointer) game.showPointer(*settings.showPointer);
        if (settings.language) game.setLanguage(*settings.language);
        if (settings.typeface) giveTypefaces(game, settings, said);
        game.start();
        return opened;
    }
#endif
#if !KROL_EMULATION
    (void)kept;
    throw Error("This edition of Krolmeister plays NEO games only; this package holds another kind of game.");
#else
    if (!lua::LuaGame::isLuaGame(*package)) {
        opened.classic = readied(package, settings, said);
        if (kept) {
            try {
                opened.classic->restore(*kept);
                opened.restored = true;
            } catch (const std::exception& ex) {
                // (What was kept cannot be read by this build: a new game is readied instead.)
                opened.keptTrouble = ex.what();
                said += std::string("the game kept from last time could not be read: ") + ex.what() + "\n";
                opened.classic = readied(package, settings, said);
            }
        }
        if (!opened.restored) opened.classic->start();
        opened.classic->openStartMenu(opened.restored);
        return opened;
    }
    const std::string unrecognized = lua::checkScripts(*package).key();
    if (!unrecognized.empty() && unrecognized != settings.openAnyway) throw UnrecognizedContent(unrecognized);
    opened.lua = std::make_unique<lua::LuaGame>(package);
    lua::LuaGame& game = *opened.lua;
    game.setOpenUnrecognized(!unrecognized.empty());
    if (settings.saveFolder) game.setSaveFolder(*settings.saveFolder);
    game.awards().setPictures(settings.awardPictures);
    if (settings.showPointer) game.showPointer(*settings.showPointer);
    game.setBonusEdition(settings.bonusEdition);
    game.setTextLook(settings.textLook);
    if (settings.seedChanceFromClock) game.seedChanceFromClock();
    if (settings.windowMode) game.setWindowMode(*settings.windowMode);
    game.setDebugOutput(settings.debugOutput);
    game.setBoxShower(settings.boxes);
    game.setSidecar(settings.sidecar);
    if (settings.linkOpener) game.setLinkOpener(settings.linkOpener);
    if (settings.typeface) giveTypefaces(game, settings, said);
    game.start();
    return opened;
#endif
}

}  // namespace krol::client
