// Part of the Krolmeister Project (2019-2026).

#include "package.h"

#include "../base/json.h"

namespace krol {

GamePackage::GamePackage(ReaderPtr file) : zip_(std::move(file)) {
    const ZipArchive::Member* member = zip_.find("manifest.json");
    if (!member) throw Error("This file is not a Krolmeister game package (it has no manifest).");
    const Bytes raw = zip_.open(*member)->readAll();
    manifest_ = Json::parse(std::string(raw.begin(), raw.end()));
    const Json& manifest = manifest_;
    // (A NEO game's package: its manifest names the game at its top level; see docs/spec/neo-package-format.md.)
    if (manifest["format"].str() == "krolmeister-neo") {
#if KROL_NEO
        info_.id = manifest["id"].str();
        info_.title = manifest["title"].str();
        info_.year = int(manifest["year"].integer(0));
        info_.createdBy = manifest["maker"].str();
        return;
#else
        throw Error("This file is a NEO game, which this edition of Krolmeister does not play.");
#endif
    }
    if (manifest["format"].str() != "krolmeister-package") {
        throw Error("This file is not a Krolmeister game package.");
    }
    const int64_t version = manifest["version"].integer(-1);
    if (version < kOldestManifestVersion || version > kManifestVersion) {
        throw Error("This package was made in format version " + std::to_string(version) +
                    ", and this app reads up to version " + std::to_string(kManifestVersion) +
                    ". Make the package again with a matching krolmeister-package.");
    }
    const Json& game = manifest["game"];
    info_.id = game["id"].str();
    info_.title = game["title"].str();
    info_.number = int(game["number"].integer(0));
    info_.canonical = game["canonical"].str();
    info_.year = int(game["year"].integer(0));
    info_.createdBy = manifest["created_by"].str();
}

std::vector<std::string> GamePackage::list(const std::string& folder) const {
    const std::string prefix = lowerAscii(folder) + "/";
    std::vector<std::string> out;
    for (const ZipArchive::Member& m : zip_.members()) {
        if (m.path.size() > prefix.size() && lowerAscii(m.path.substr(0, prefix.size())) == prefix &&
            m.path.find('/', prefix.size()) == std::string::npos) {
            out.push_back(m.path);
        }
    }
    return out;
}

std::shared_ptr<const CifTree> GamePackage::tree(const std::string& path) {
    const std::string key = lowerAscii(path);
    auto it = trees_.find(key);
    if (it != trees_.end()) return it->second;
    auto tree = std::make_shared<const CifTree>(zip_.open(path));
    trees_[key] = tree;
    return tree;
}

std::string placedProgramText(const GamePackage& package, std::map<std::string, std::string>& programs,
                              const std::string& group, const std::string& name, bool dialogs,
                              const std::function<void(const std::string&)>& onUnreadable) {
    const Json& texts = package.manifest()["program_texts"];
    const Json& piece = texts["pieces"][group][name];
    const bool wide = piece.array.size() == 3 && piece.array[2].str() == "utf-16";
    const bool whole = dialogs && piece.array.size() == 3 && piece.array[2].str() == "dialog";
    if (piece.array.size() != 2 && !wide && !whole) return {};
    const std::string groupFile = texts["group_files"][group].str();
    const std::string file = groupFile.empty() ? texts["file"].str() : groupFile;
    auto read = programs.find(file);
    if (read == programs.end()) {
        read = programs.emplace(file, std::string()).first;
        try {
            const Bytes all = package.open(file)->readAll();
            read->second.assign(all.begin(), all.end());
        } catch (const std::exception&) {
            if (onUnreadable) onUnreadable(file);
        }
    }
    const std::string& program = read->second;
    const size_t at = size_t(piece.array[0].integer()), length = size_t(piece.array[1].integer());
    if (at > program.size() || length > program.size() - at) return {};
    if (!wide) return program.substr(at, length);
    std::string out;
    for (size_t i = 0; i + 1 < length; i += 2) {
        const uint32_t unit = uint8_t(program[at + i]) | (uint32_t(uint8_t(program[at + i + 1])) << 8);
        out += unit < 256 ? char(unit) : '?';
    }
    return out;
}

}  // namespace krol
