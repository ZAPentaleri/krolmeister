// Part of the Krolmeister Project (2019-2026).

// Saved games kept as files in a folder: the store every shell uses where it has a folder
// to give (the Android app's own storage, the browser's file system, the Windows client's
// working folder; DD-019).
#pragma once

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <utility>
#include <vector>

#include "engine.h"

namespace krol::game {

// Saved games by name, one file each. A file is named with its game's name spelled out in
// hexadecimal, so that any name the player types is safe.
class FileSaveStore : public SaveStore {
public:
    explicit FileSaveStore(std::string folder) : folder_(std::move(folder)) {}

    std::vector<std::string> names() override {
        // (Through the standard library's file system, which every platform has: the folder's name is UTF-8.)
        std::vector<std::pair<std::filesystem::file_time_type, std::string>> found;
        std::error_code failed;
        for (const auto& entry : std::filesystem::directory_iterator(fsPath(folder_), failed)) {
            const std::string file = entry.path().filename().string();
            if (file.size() <= kEnding.size() || file.compare(file.size() - kEnding.size(), kEnding.size(), kEnding) != 0) continue;
            std::string name;
            if (!fromHex(file.substr(0, file.size() - kEnding.size()), name)) continue;
            std::error_code timeFailed;
            const auto when = entry.last_write_time(timeFailed);
            if (!timeFailed) found.emplace_back(when, name);
        }
        std::stable_sort(found.begin(), found.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
        std::vector<std::string> out;
        for (const auto& f : found) out.push_back(f.second);
        return out;
    }

    bool read(const std::string& name, Bytes& out) override {
        std::ifstream file(fsPath(path(name)), std::ios::binary);
        if (!file) return false;
        out.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
        return true;
    }

    // Written beside the old file first, so a failed write never destroys the save it replaces. (The old one is
    // then replaced; Windows will not rename over a file, so it goes first there.) A name longer than longestName()
    // is not written.
    bool write(const std::string& name, const Bytes& data) override { return writeFile(path(name), name, data); }

    // (Games 16 to 18) A save's picture: a file of its own beside the save, the same name with its own ending (as
    // long as the save's, so within longestName()); empty data removes it.
    bool writePicture(const std::string& name, const Bytes& data) override {
        if (!data.empty()) return writeFile(path(name, kPictureEnding), name, data);
        std::error_code failed;
        std::filesystem::remove(fsPath(path(name, kPictureEnding)), failed);
        return !failed;
    }
    bool readPicture(const std::string& name, Bytes& out) override {
        std::ifstream file(fsPath(path(name, kPictureEnding)), std::ios::binary);
        if (!file) return false;
        out.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
        return true;
    }

    // The file's name is the name in hexadecimal (two letters a byte) and its ending, ".new" more while it is written;
    // the file systems the shells use keep names of at most 255 bytes, so a name of at most 123 bytes.
    size_t longestName() const override { return (kMostFileName - kEnding.size() - kWriting.size()) / 2; }

    // The file's last write, carried from the file system's clock to the system's by their two readings of now.
    bool writtenAt(const std::string& name, int64_t& seconds) override {
        std::error_code failed;
        const auto when = std::filesystem::last_write_time(fsPath(path(name)), failed);
        if (failed) return false;
        const auto system = std::chrono::time_point_cast<std::chrono::system_clock::duration>(
            when - std::filesystem::file_time_type::clock::now() + std::chrono::system_clock::now());
        seconds = int64_t(std::chrono::system_clock::to_time_t(system));
        return true;
    }

    std::string folder() const override { return folder_; }

    // How many saves have been written so far. A shell whose folder has to be told to keep
    // what was written (the browser's) watches this.
    unsigned writes() const { return writes_; }

private:
    const std::string kEnding = ".sav";
    const std::string kPictureEnding = ".bmp";
    const std::string kWriting = ".new";
    static constexpr size_t kMostFileName = 255;

    bool writeFile(const std::string& file, const std::string& name, const Bytes& data) {
        if (name.size() > longestName()) return false;
        std::error_code failed;
        std::filesystem::create_directories(fsPath(folder_), failed);
        const std::filesystem::path target = fsPath(file), fresh = fsPath(file + kWriting);
        bool whole = false;
        {
            std::ofstream out(fresh, std::ios::binary | std::ios::trunc);
            if (!out) return false;
            out.write(reinterpret_cast<const char*>(data.data()), std::streamsize(data.size()));
            out.close();
            whole = bool(out);
        }
        if (!whole) {
            std::filesystem::remove(fresh, failed);
            return false;
        }
        std::filesystem::rename(fresh, target, failed);
        if (failed) {
            std::filesystem::remove(target, failed);
            std::filesystem::rename(fresh, target, failed);
        }
        if (failed) return false;
        ++writes_;
        return true;
    }

    // A UTF-8 name as the file system's own.
    static std::filesystem::path fsPath(const std::string& utf8) {
        return std::filesystem::path(std::u8string(utf8.begin(), utf8.end()));
    }
    std::string path(const std::string& name) const { return path(name, kEnding); }
    std::string path(const std::string& name, const std::string& ending) const {
        static const char digits[] = "0123456789abcdef";
        std::string hex;
        for (unsigned char c : name) {
            hex.push_back(digits[c >> 4]);
            hex.push_back(digits[c & 15]);
        }
        return folder_ + "/" + hex + ending;
    }
    static bool fromHex(const std::string& hex, std::string& out) {
        if (hex.empty() || hex.size() % 2) return false;
        auto value = [](char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1; };
        for (size_t i = 0; i < hex.size(); i += 2) {
            const int high = value(hex[i]), low = value(hex[i + 1]);
            if (high < 0 || low < 0) return false;
            out.push_back(char(high * 16 + low));
        }
        return true;
    }

    std::string folder_;
    unsigned writes_ = 0;
};

}  // namespace krol::game
