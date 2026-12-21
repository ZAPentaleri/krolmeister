// Part of the Krolmeister Project (2019-2026).
// Where a NEO game's files are read from (see files.h).
#include "files.h"

#include <filesystem>
#include <fstream>
#include <iterator>

namespace krol::neo {

namespace {

std::filesystem::path fromUtf8(const std::string& text) { return std::filesystem::path(std::u8string(text.begin(), text.end())); }
std::string toUtf8(const std::filesystem::path& p) {
    const std::u8string text = p.u8string();
    return std::string(text.begin(), text.end());
}

class PackageFiles final : public Files {
public:
    explicit PackageFiles(std::shared_ptr<GamePackage> package) : package_(std::move(package)) {}
    std::optional<Bytes> read(const std::string& path) const override {
        const ZipArchive::Member* member = package_->zip().find(path);
        if (!member) return std::nullopt;
        return package_->zip().open(*member)->readAll();
    }
    std::string where() const override { return package_->info().title; }

private:
    std::shared_ptr<GamePackage> package_;
};

class FolderFiles final : public Files {
public:
    explicit FolderFiles(std::filesystem::path folder) : folder_(std::move(folder)) {}
    std::optional<Bytes> read(const std::string& path) const override {
        // (Only paths inside the folder: none that climbs out of it.)
        if (path.empty() || path.find("..") != std::string::npos || path[0] == '/' || path[0] == '\\') return std::nullopt;
        std::ifstream in(folder_ / fromUtf8(path), std::ios::binary);
        if (!in) return std::nullopt;
        return Bytes(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    }
    std::string where() const override { return toUtf8(folder_); }

private:
    std::filesystem::path folder_;
};

}  // namespace

bool isNeoPackage(const GamePackage& package) { return package.manifest()["format"].str() == "krolmeister-neo"; }

std::shared_ptr<Files> packageFiles(std::shared_ptr<GamePackage> package) {
    return std::make_shared<PackageFiles>(std::move(package));
}

std::shared_ptr<Files> openFiles(const std::string& path) {
    const std::filesystem::path p = fromUtf8(path);
    std::error_code failed;
    if (std::filesystem::is_directory(p, failed)) {
        if (!std::filesystem::exists(p / "manifest.json", failed)) throw Error("This folder holds no NEO game (it has no manifest.json).");
        return std::make_shared<FolderFiles>(p);
    }
    auto package = std::make_shared<GamePackage>(openFile(path));
    if (!isNeoPackage(*package)) throw Error("This package holds no NEO game.");
    return packageFiles(std::move(package));
}

}  // namespace krol::neo
