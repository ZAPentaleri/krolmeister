// Part of the Krolmeister Project (2019-2026).

// A game package: one uncompressed ZIP made by krolmeister-package (DD-009), or a NEO game's package (format
// "krolmeister-neo", docs/spec/neo-package-format.md) in a build with NEO (KROL_NEO).
#pragma once

#include <functional>
#include <map>

#include "ciftree.h"
#include "../base/json.h"
#include "zip.h"

namespace krol {

struct GameInfo {
    std::string id;     // for example "nd11-curse-of-blackmoor-manor"
    std::string title;
    int number = 0;     // position in the main series, 0 if none
    // The canonical number, for putting titles in order where they are listed: "11", "D01", "V01". Empty in a
    // package whose manifest has none.
    std::string canonical;
    int year = 0;
    std::string createdBy;
};

class GamePackage {
public:
    // Manifest versions this engine reads. Version 2 added the game program; version 3
    // added the names of the mechanics behind each record type, which running a game needs.
    static constexpr int kOldestManifestVersion = 1;
    static constexpr int kManifestVersion = 3;

    // Throws Error with a message fit to show the player if the file is not
    // a package this engine understands.
    explicit GamePackage(ReaderPtr file);

    // What the packager recognized the game as. Empty for a game it did not
    // know; the engine never depends on it (DD-011).
    const GameInfo& info() const { return info_; }
    const Json& manifest() const { return manifest_; }
    const ZipArchive& zip() const { return zip_; }

    // Paths of the members directly inside a package folder such as "ciftree" or "sound".
    std::vector<std::string> list(const std::string& folder) const;
    ReaderPtr open(const std::string& path) const { return zip_.open(path); }

    // Opens an archive inside the package. Archives stay open once used.
    std::shared_ptr<const CifTree> tree(const std::string& path);

private:
    ZipArchive zip_;
    GameInfo info_;
    Json manifest_;
    std::map<std::string, std::shared_ptr<const CifTree>> trees_;
};

// A text the original keeps in one of its programs, placed by the packager (the manifest's "program_texts": a group's
// piece by name, [start, length] in the program, which is the group's own file where "group_files" names one). A third
// element "utf-16" marks a text kept as UTF-16, given in single bytes with a character beyond them as a question mark;
// "dialog" marks a dialog resource, given whole as its bytes where `dialogs` is set. Each program is read once, into
// `programs` by its file; `onUnreadable` is called with a program's file when it cannot be read. "" when the
// package does not place the text.
std::string placedProgramText(const GamePackage& package, std::map<std::string, std::string>& programs,
                              const std::string& group, const std::string& name, bool dialogs,
                              const std::function<void(const std::string&)>& onUnreadable = {});

// Platform file access for systems with POSIX file descriptors.
ReaderPtr openFileDescriptor(int fd, bool closeWhenDone);
ReaderPtr openFile(const std::string& path);

}  // namespace krol
