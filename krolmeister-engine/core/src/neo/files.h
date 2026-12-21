// Part of the Krolmeister Project (2019-2026).
// Where a NEO game's files are read from: its package (an uncompressed ZIP whose manifest has the format
// "krolmeister-neo") or a folder holding the same files (a maker's working copy). Paths are the package's own, with
// "/" between folders; case is ignored in a package and kept as the system has it in a folder.
#pragma once

#include <memory>
#include <optional>
#include <string>

#include "../archive/package.h"
#include "../base/bytes.h"

namespace krol::neo {

class Files {
public:
    virtual ~Files() = default;
    // A file's bytes; nothing when there is no such file.
    virtual std::optional<Bytes> read(const std::string& path) const = 0;
    // What the files are, for messages: the package's or folder's path, or its title.
    virtual std::string where() const = 0;
};

// Whether a package holds a NEO game.
bool isNeoPackage(const GamePackage& package);

// The files of a package already opened.
std::shared_ptr<Files> packageFiles(std::shared_ptr<GamePackage> package);
// The files of a package file or of a folder (one holding manifest.json). Throws Error when it is neither.
std::shared_ptr<Files> openFiles(const std::string& path);

}  // namespace krol::neo
