// Part of the Krolmeister Project (2019-2026).

#include "awards.h"

#include <algorithm>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iterator>

#include "../base/json.h"
#include "picture_files.h"

namespace krol::game {

namespace {

// The book's file in the title's folder of saves (Krolmeister's own: the originals keep no such book).
const char* const kBookFile = "awards.json";

std::filesystem::path fsPath(const std::string& utf8) { return std::filesystem::path(std::u8string(utf8.begin(), utf8.end())); }

std::string quoted(const std::string& text) {
    std::string out = "\"";
    for (unsigned char c : text) {
        if (c == '"' || c == '\\') {
            out += '\\';
            out += char(c);
        } else if (c < 0x20) {
            char code[8];
            std::snprintf(code, sizeof code, "\\u%04x", unsigned(c));
            out += code;
        } else {
            out += char(c);
        }
    }
    return out + "\"";
}

}  // namespace

void AwardBook::setFolder(const std::string& folder) {
    folder_ = folder;
    awards_.clear();
    if (folder_.empty()) return;
    std::ifstream in(fsPath(folder_ + "/" + kBookFile), std::ios::binary);
    if (!in) return;
    const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    try {
        const Json book = Json::parse(text);
        for (const Json& one : book["awards"].array) {
            Award a;
            a.id = one["id"].str();
            a.name = one["name"].str();
            a.time = one["time"].integer();
            a.picture = one["picture"].str();
            if (!a.id.empty()) awards_.push_back(std::move(a));
        }
    } catch (const std::exception&) {
        awards_.clear();  // (a book that cannot be read is begun again)
    }
}

void AwardBook::record(const std::string& id, const std::string& name, const Surface* picture, const std::string& pictureName,
                       AwardOriginalForm form) {
    if (id.empty()) return;
    auto found = std::find_if(awards_.begin(), awards_.end(), [&](const Award& a) { return a.id == id; });
    if (found == awards_.end()) {
        Award a;
        a.id = id;
        a.name = name;
        a.time = int64_t(std::time(nullptr));
        awards_.push_back(std::move(a));
        found = awards_.end() - 1;
    }
    if (picture) {
        std::string file = keepPicture(*picture, pictureName, form);
        if (!file.empty()) found->picture = std::move(file);
    }
    write();
}

std::string AwardBook::keepPicture(const Surface& picture, const std::string& pictureName, AwardOriginalForm form) {
    if (pictures_ == AwardPictures::Off || pictureName.empty() || picture.width <= 0 || picture.height <= 0) return "";
    std::string file = pictureName, bytes;
    if (pictures_ == AwardPictures::Jpeg && form == AwardOriginalForm::Bitmap) {
        file += ".BMP";
        bytes = encodeBmp(picture, 0xF8);
    } else if (pictures_ == AwardPictures::Jpeg) {
        file += ".jpg";
        bytes = encodeJpeg(picture, kAwardJpegQuality);
    } else {
        file += ".png";
        bytes = pictures_ == AwardPictures::PngLarge ? encodePng(scaledWhole(picture, kAwardPictureScale)) : encodePng(picture);
    }
    waiting_.emplace_back(file, std::move(bytes));
    return file;
}

void AwardBook::withdraw(const std::string& id) {
    const auto gone = std::remove_if(awards_.begin(), awards_.end(), [&](const Award& a) { return a.id == id; });
    if (gone == awards_.end()) return;
    awards_.erase(gone, awards_.end());
    write();
}

std::string AwardBook::json() const {
    std::string out;
    for (const Award& a : awards_) {
        if (!out.empty()) out += ",";
        out += "{\"id\":" + quoted(a.id) + ",\"name\":" + quoted(a.name) + ",\"time\":" + std::to_string(a.time) +
               ",\"picture\":" + quoted(a.picture) + "}";
    }
    return "[" + out + "]";
}

bool AwardBook::takePicture(std::string& file, std::string& bytes) {
    if (waiting_.empty()) return false;
    file = std::move(waiting_.front().first);
    bytes = std::move(waiting_.front().second);
    waiting_.pop_front();
    return true;
}

// Written beside its place and then moved there, so that a sitting cut short cannot leave half a book.
void AwardBook::write() const {
    if (folder_.empty()) return;
    const std::string text = "{\"krolmeister\":\"awards\",\"version\":1,\"awards\":" + json() + "}\n";
    std::error_code failed;
    std::filesystem::create_directories(fsPath(folder_), failed);
    const std::filesystem::path target = fsPath(folder_ + "/" + kBookFile), fresh = fsPath(folder_ + "/" + kBookFile + ".new");
    {
        std::ofstream out(fresh, std::ios::binary | std::ios::trunc);
        out.write(text.data(), std::streamsize(text.size()));
        if (!out) return;
    }
    std::filesystem::rename(fresh, target, failed);
    if (failed) {
        std::filesystem::remove(target, failed);
        std::filesystem::rename(fresh, target, failed);
    }
}

}  // namespace krol::game
