// Part of the Krolmeister Project (2019-2026).

#include "resources.h"

#include "data.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>

namespace krol::game {

namespace {

constexpr size_t kImageCacheSize = 24;
constexpr size_t kSoundCacheSize = 8;

std::string stem(const std::string& path) {
    const size_t slash = path.find_last_of('/');
    const size_t start = slash == std::string::npos ? 0 : slash + 1;
    const size_t dot = path.find_last_of('.');
    return lowerAscii(path.substr(start, dot == std::string::npos || dot < start ? std::string::npos : dot - start));
}

std::string extension(const std::string& path) {
    const size_t dot = path.find_last_of('.');
    return dot == std::string::npos ? "" : lowerAscii(path.substr(dot + 1));
}

}  // namespace

Resources::Resources(std::shared_ptr<GamePackage> package) : package_(std::move(package)) {
    // Archives first, the main one last so that its entries win over the
    // others; then standalone files, which win over every archive.
    std::vector<std::string> trees, loose;
    for (const std::string& path : package_->list("ciftree")) {
        const std::string ext = extension(path);
        if (ext == "dat" || ext == "cal") {
            trees.push_back(path);
        } else if (ext == "cif") {
            loose.push_back(path);
        }
    }
    std::stable_sort(trees.begin(), trees.end(), [](const std::string& a, const std::string& b) {
        return (stem(a) == "ciftree") < (stem(b) == "ciftree");
    });
    for (const std::string& path : trees) {
        std::shared_ptr<const CifTree> tree = package_->tree(path);
        trees_[stem(path)] = tree;
        const auto& entries = tree->entries();
        for (size_t i = 0; i < entries.size(); ++i) {
            index_[lowerAscii(entries[i].name)] = Location{tree, i, ""};
        }
    }
    for (const std::string& path : loose) index_[stem(path)] = Location{nullptr, 0, path};
    // (The earliest form of the engine keeps no archive: it opens each chunk file from its iff folder, each
    // picture and palette from its art folder and each font strip from its font folder, by name with the folder's
    // ending. They are found here by name as the archive's entries are; no name is in two of the folders but the two
    // font strips the art folder also holds, the same files.)
    for (const char* folder : {"font", "art", "iff"}) {
        for (const std::string& path : package_->list(folder)) index_[stem(path)] = Location{nullptr, 0, path, true};
    }
    // (A film wins its name over another file of the folder with the same stem: game 2 keeps sf4x.F00 and sf4x.P00
    // beside the film SF4X.avf, scene 1570's art, which would otherwise be opened as one of them.)
    for (const std::string& path : package_->list("video")) {
        const std::string ending = extension(path);
        const bool film = ending == "avf" || ending == "bik" || ending == "bk2" || ending == "avi";
        if (film || !videos_.count(stem(path))) videos_[stem(path)] = path;
    }
    // (So does a sound of the engine's own form, as the games open a sound by its name and ".his" (game
    // 7; V01's DiamondWare files the same): game 7 keeps RKB04.wav beside RKB04.HIS.)
    for (const std::string& path : package_->list("sound")) {
        const std::string ending = extension(path);
        if (ending == "his" || ending == "dwd" || !sounds_.count(stem(path))) sounds_[stem(path)] = path;
    }
}

const Resources::Location* Resources::find(const std::string& name) const {
    // (An empty name asks for nothing: game 14's archive has an entry without a name, which is no picture.)
    if (name.empty()) return nullptr;
#ifdef KROL_TEST_TOOLS
    testhooks::asked("entry", name);
#endif
    auto it = index_.find(lowerAscii(name));
    if (it == index_.end()) {
        // (A name with an ending is looked for without it. Not in game 16, which looks a name up whole,
        // upper-cased, and draws nothing for a picture not found: its "LOB_Ia_OVL." is so not found.)
        const size_t dot = name.find('.');
        if (dot != std::string::npos && dot > 0 && !exactNames_) it = index_.find(lowerAscii(name.substr(0, dot)));
    }
    return it == index_.end() ? nullptr : &it->second;
}

bool Resources::has(const std::string& name) const { return find(name) != nullptr; }

Bytes Resources::looseFile(const std::string& fileName) const {
#ifdef KROL_TEST_TOOLS
    testhooks::asked("loose", fileName);
#endif
    const std::string wanted = lowerAscii(fileName);
    for (const std::string& path : package_->list("ciftree")) {
        const size_t slash = path.find_last_of('/');
        if (lowerAscii(slash == std::string::npos ? path : path.substr(slash + 1)) == wanted) return package_->open(path)->readAll();
    }
    return {};
}

Bytes Resources::load(const Location& where, CifEntry& entry) const {
    if (where.tree) {
        entry = where.tree->entries()[where.index];
        return where.tree->load(entry);
    }
    if (where.plain) {
        entry = CifEntry{};
        entry.name = stem(where.path);
        return package_->open(where.path)->readAll();
    }
    CifFile file = loadCifFile(*package_->open(where.path), stem(where.path));
    entry = file.entry;
    return std::move(file.data);
}

bool Resources::standalone(const std::string& name) const {
    const Location* where = find(name);
    return where && !where->tree;
}

Bytes Resources::dataFrom(const std::string& archive, const std::string& name) const {
#ifdef KROL_TEST_TOOLS
    testhooks::asked("entry", name);
#endif
    const auto found = trees_.find(lowerAscii(archive));
    if (found == trees_.end()) return {};
    const CifEntry* entry = found->second->find(name);
    return entry ? found->second->load(*entry) : Bytes{};
}

std::vector<std::string> Resources::archiveNames(const std::string& archive, uint32_t type) const {
    std::vector<std::string> out;
    const auto found = trees_.find(lowerAscii(archive));
    if (found == trees_.end()) return out;
    for (const CifEntry& e : found->second->entries()) {
        if (e.type == type) out.push_back(e.name);
    }
    return out;
}

std::vector<std::string> Resources::looseNames() const {
    std::vector<std::string> out;
    for (const std::string& path : package_->list("ciftree")) {
        const std::string ext = extension(path);
        if (ext == "dat" || ext == "cal") continue;
        const size_t slash = path.find_last_of("/\\");
        out.push_back(slash == std::string::npos ? path : path.substr(slash + 1));
    }
    return out;
}

std::shared_ptr<const Surface> Resources::imageFrom(const std::string& archive, const std::string& name) {
#ifdef KROL_TEST_TOOLS
    testhooks::asked("entry", name);
#endif
    const auto found = trees_.find(lowerAscii(archive));
    if (found == trees_.end()) return nullptr;
    const CifEntry* entry = found->second->find(name);
    if (!entry) return nullptr;
    // (Kept with the others, under a name no entry can have.)
    const std::string key = lowerAscii(archive) + ":" + lowerAscii(name);
    for (size_t i = 0; i < images_.size(); ++i) {
        if (images_[i].first == key) {
            auto hit = images_[i];
            images_.erase(images_.begin() + i);
            images_.push_back(hit);
            return hit.second;
        }
    }
    auto surface = std::make_shared<const Surface>(toSurface(decodeImage(*entry, found->second->load(*entry)), keyed_));
    images_.emplace_back(key, surface);
    trimImages();
    return surface;
}

// The oldest pictures kept are let go: beyond a count of them or, where a measure in bytes has been set (a game
// that draws many pictures in every frame would otherwise decode them over and over), beyond that measure.
void Resources::trimImages() {
    if (imageBudget_ == 0) {
        if (images_.size() > kImageCacheSize) images_.erase(images_.begin());
        return;
    }
    size_t held = 0;
    for (const auto& kept : images_) held += kept.second->pixels.size() * sizeof(uint32_t);
    while (held > imageBudget_ && images_.size() > kImageCacheSize) {
        held -= images_.front().second->pixels.size() * sizeof(uint32_t);
        images_.erase(images_.begin());
    }
}

Bytes Resources::data(const std::string& name) const {
    const Location* where = find(name);
    if (!where) throw Error("The game data has no entry named " + name + ".");
    CifEntry entry;
    return load(*where, entry);
}

std::shared_ptr<const Surface> Resources::image(const std::string& name, bool keyed) {
    // (Kept with the others; one keyed otherwise than the game's own setting under a name no entry can have.)
    const std::string key = lowerAscii(name) + (keyed == keyed_ ? "" : keyed ? "\x01k" : "\x01u");
    for (size_t i = 0; i < images_.size(); ++i) {
        if (images_[i].first == key) {
            auto hit = images_[i];
            images_.erase(images_.begin() + i);
            images_.push_back(hit);
            return hit.second;
        }
    }
    const Location* where = find(name);
    if (!where) throw Error("The game data has no picture named " + name + ".");
    CifEntry entry;
    const Bytes raw = load(*where, entry);
    auto surface = std::make_shared<const Surface>(toSurface(decodePicture(entry, raw), keyed));
    images_.emplace_back(key, surface);
    trimImages();
    return surface;
}

// (Game V01: a loose BMP picture is matched to the palette in force as it loads and drawn through it; before any
// palette is in force, in its own colors.)
Image Resources::decodePicture(const CifEntry& entry, const Bytes& raw) const {
    if (raw.size() >= 2 && raw[0] == 'B' && raw[1] == 'M') {
        if (paletted_) return drawIndexed(decodeBmp(raw, palette_), palette_);
        return decodeBmpOwnColors(raw);
    }
    return decodeImage(entry, raw);
}

bool Resources::applyPalette(const std::string& name, unsigned first, unsigned count) {
    const Location* where = find(name);
    if (!where) return false;
    CifEntry entry;
    Palette from;
    if (!readBmpPalette(load(*where, entry), from)) return false;
    setPaletteEntries(palette_, from, first, count);
    paletted_ = true;
    images_.clear();
    for (const auto& film : *openFilms_) {
        if (film->film) film->film->setPalette(palette_);
    }
    return true;
}

void Resources::setPalette(const Palette& palette) {
    palette_ = palette;
    paletted_ = true;
    images_.clear();
    for (const auto& film : *openFilms_) {
        if (film->film) film->film->setPalette(palette_);
    }
}

std::shared_ptr<const Surface> Resources::imageKeyedByIndex(const std::string& name, uint8_t keyIndex) const {
    const Location* where = find(name);
    if (!where) throw Error("The game data has no picture named " + name + ".");
    CifEntry entry;
    const Bytes raw = load(*where, entry);
    const IndexedImage indexed = decodeBmp(raw, palette_);
    Surface s = toSurface(drawIndexed(indexed, palette_), false);
    for (size_t i = 0; i < s.pixels.size() && i < indexed.pixels.size(); ++i) {
        if (indexed.pixels[i] == keyIndex) s.pixels[i] = 0;
    }
    return std::make_shared<const Surface>(std::move(s));
}

uint16_t Resources::archiveFlags(const std::string& archive) const {
    const auto found = trees_.find(lowerAscii(archive));
    return found == trees_.end() ? 0 : found->second->flags();
}

bool Resources::placement(const std::string& name, Rect& place) const {
    const Location* where = find(name);
    if (!where || where->plain) return false;
    CifEntry entry;
    const Bytes raw = load(*where, entry);
    if (!entry.flat || entry.type != uint32_t(CifType::Overlay) || raw.size() < 16) return false;
    const uint8_t* p = raw.data() + raw.size() - 16;
    place = Rect{int32_t(le32(p)), int32_t(le32(p + 4)), int32_t(le32(p + 8)), int32_t(le32(p + 12))};
    return true;
}

Picture Resources::picture(const std::string& name, bool keyed) const {
    const Location* where = find(name);
    if (!where) throw Error("The game data has no picture named " + name + ".");
    CifEntry entry;
    const Bytes raw = load(*where, entry);
    Picture out;
    out.surface = std::make_shared<const Surface>(toSurface(decodePicture(entry, raw), keyed));
    const auto rect = [](const int32_t* r) {
        return r[2] > r[0] && r[3] > r[1] ? Rect{r[0], r[1], r[2] + 1, r[3] + 1} : Rect{};
    };
    out.source = rect(entry.sourceRect);
    out.dest = rect(entry.destRect);
    if (out.source.empty()) out.source = out.surface->bounds();
    return out;
}

namespace {

#ifndef KROL_NO_THREADS
// A film whose next frame is decoded ahead, on a thread of its own, while the one asked for is shown: films are
// mostly played frame after frame, so the game takes a frame that is ready and does not wait on the decoding
// (which, done in the game's own step, holds the whole picture up now and then, a stutter on phones). A frame asked
// for out of turn is decoded at once. The decoder is used by one side at a time.
class AheadVideo : public Video {
public:
    explicit AheadVideo(std::unique_ptr<Video> inner) : inner_(std::move(inner)) {}
    ~AheadVideo() override {
        if (next_.valid()) next_.wait();
    }
    uint32_t width() const override { return inner_->width(); }
    uint32_t height() const override { return inner_->height(); }
    uint32_t frameCount() const override { return inner_->frameCount(); }
    uint32_t frameTimeMs() const override { return inner_->frameTimeMs(); }
    bool rate(uint32_t& num, uint32_t& den) const override { return inner_->rate(num, den); }
    bool hasAlpha() const override { return inner_->hasAlpha(); }
    // (A frame decoded ahead was drawn through the palette then in force: it is let go.)
    void setPalette(const Palette& palette) override {
        if (next_.valid()) next_.wait();
        next_ = std::future<Image>();
        nextAt_ = -1;
        inner_->setPalette(palette);
    }
    // (Likewise for the key index.)
    bool setKeyIndex(int index) override {
        if (next_.valid()) next_.wait();
        next_ = std::future<Image>();
        nextAt_ = -1;
        return inner_->setKeyIndex(index);
    }
    Image frame(uint32_t n) override {
        if (next_.valid()) {
            const int64_t coming = nextAt_;
            nextAt_ = -1;
            Image ready;
            bool got = false;
            try {
                ready = next_.get();
                got = coming == int64_t(n);
            } catch (const std::exception&) {
                got = false;  // (decoded again below, which reports what is wrong)
            }
            if (got) {
                ahead(n + 1);
                return ready;
            }
        }
        Image now = inner_->frame(n);
        ahead(n + 1);
        return now;
    }

private:
    void ahead(uint32_t n) {
        if (n >= inner_->frameCount()) return;
        nextAt_ = n;
        next_ = std::async(std::launch::async, [video = inner_.get(), n]() { return video->frame(n); });
    }
    std::unique_ptr<Video> inner_;
    std::future<Image> next_;
    int64_t nextAt_ = -1;
};
#endif

std::unique_ptr<Video> decodedAhead(std::unique_ptr<Video> video) {
#ifndef KROL_NO_THREADS
    if (video) return std::make_unique<AheadVideo>(std::move(video));
#endif
    return video;
}

}  // namespace

namespace {
// A film as opened, noted among those open while it lasts.
class NotedFilm final : public Video {
public:
    NotedFilm(std::unique_ptr<Video> inner, const std::string& name, std::shared_ptr<std::vector<std::shared_ptr<Resources::OpenFilm>>> open)
        : inner_(std::move(inner)), noted_(std::make_shared<Resources::OpenFilm>()), open_(std::move(open)) {
        noted_->name = name;
        noted_->film = this;
        open_->push_back(noted_);
    }
    ~NotedFilm() override {
        const auto at = std::find(open_->begin(), open_->end(), noted_);
        if (at != open_->end()) open_->erase(at);
    }
    uint32_t width() const override { return inner_->width(); }
    uint32_t height() const override { return inner_->height(); }
    uint32_t frameCount() const override { return inner_->frameCount(); }
    uint32_t frameTimeMs() const override { return inner_->frameTimeMs(); }
    bool rate(uint32_t& num, uint32_t& den) const override { return inner_->rate(num, den); }
    bool hasAlpha() const override { return inner_->hasAlpha(); }
    void setHeld(bool held) override { noted_->held = held; }
    void setPalette(const Palette& palette) override { inner_->setPalette(palette); }
    bool setKeyIndex(int index) override { return inner_->setKeyIndex(index); }
    Image frame(uint32_t n) override {
        noted_->frame = n;
        return inner_->frame(n);
    }

private:
    std::unique_ptr<Video> inner_;
    std::shared_ptr<Resources::OpenFilm> noted_;
    std::shared_ptr<std::vector<std::shared_ptr<Resources::OpenFilm>>> open_;
};
}  // namespace

bool Resources::hasVideo(const std::string& name) const {
#ifdef KROL_TEST_TOOLS
    testhooks::asked("film", name);
#endif
    return videos_.count(lowerAscii(name)) != 0;
}

bool Resources::filmPlace(const std::string& name, Rect& place) const {
    auto it = videos_.find(lowerAscii(name));
    if (it == videos_.end()) return false;
    const std::string& path = it->second;
    if (path.size() < 4 || lowerAscii(path.substr(path.size() - 4)) != ".bk2") return false;
    ReaderPtr file = package_->open(path);
    if (!file || file->size() < 16) return false;
    uint8_t tail[16];
    file->readAt(file->size() - 16, tail, sizeof tail);
    const auto at = [&](int i) {
        return int32_t(uint32_t(tail[i]) | uint32_t(tail[i + 1]) << 8 | uint32_t(tail[i + 2]) << 16 | uint32_t(tail[i + 3]) << 24);
    };
    place = Rect{at(0), at(4), at(8), at(12)};
    return true;
}

bool Resources::installedSetting(const std::string& key, int& value) const {
    for (const std::string& path : package_->list("config")) {
        if (path.size() < 4 || lowerAscii(path.substr(path.size() - 4)) != ".ini") continue;
        const Bytes bytes = package_->open(path)->readAll();
        size_t at = 0;
        while (at < bytes.size()) {
            size_t end = at;
            while (end < bytes.size() && bytes[end] != '\n') ++end;
            const std::string line(bytes.begin() + ptrdiff_t(at), bytes.begin() + ptrdiff_t(end));
            at = end + 1;
            const size_t equals = line.find('=');
            if (equals == std::string::npos || line.substr(0, equals) != key) continue;
            value = std::atoi(line.c_str() + equals + 1);
            return true;
        }
    }
    return false;
}

std::unique_ptr<Video> Resources::video(const std::string& name) const {
#ifdef KROL_TEST_TOOLS
    testhooks::asked("film", name);
#endif
    auto it = videos_.find(lowerAscii(name));
    if (it == videos_.end()) return nullptr;
    std::unique_ptr<Video> opened = openVideo(filmFile(it->second), bink2Library_);
    if (opened && shortFramePixel_ >= 0) opened->setShortFramePixel(uint16_t(shortFramePixel_));
    std::unique_ptr<Video> film = decodedAhead(std::move(opened));
    if (!film) return nullptr;
    if (paletted_) film->setPalette(palette_);  // (game V01: a film of palette indices, drawn
                                                // through the one in force)
    return std::make_unique<NotedFilm>(std::move(film), name, openFilms_);
}

std::vector<Resources::OpenFilm> Resources::openFilms() const {
    std::vector<OpenFilm> out;
    for (const auto& f : *openFilms_) out.push_back(*f);
    return out;
}

ReaderPtr Resources::filmFile(const std::string& path) const {
    for (size_t i = 0; i < filmCache_.size(); ++i) {
        if (filmCache_[i].first != path) continue;
        std::rotate(filmCache_.begin() + ptrdiff_t(i), filmCache_.begin() + ptrdiff_t(i) + 1, filmCache_.end());
        return filmCache_.back().second;
    }
    ReaderPtr file = package_->open(path);
    if (file->size() > kFilmInMemory) return file;  // (a long film, as a cinematic, is read as it plays)
    ReaderPtr whole = memoryReader(file->readAll());
    filmCache_.emplace_back(path, whole);
    uint64_t kept = 0;
    for (const auto& [name, reader] : filmCache_) kept += reader->size();
    while (kept > kFilmsKept && filmCache_.size() > 1) {
        kept -= filmCache_.front().second->size();
        filmCache_.erase(filmCache_.begin());
    }
    return whole;
}

namespace {

// A silent sound as long as the given one, at a thousand samples a second.
std::shared_ptr<const Sound> silentCopy(const Sound& sound) {
    Sound quiet;
    quiet.sampleRate = 1000;
    quiet.channels = 1;
    if (sound.channels != 0 && sound.sampleRate != 0) {
        quiet.samples.assign(size_t(uint64_t(sound.samples.size() / sound.channels) * 1000 / sound.sampleRate) + 1, 0);
    }
    return std::make_shared<const Sound>(std::move(quiet));
}

}  // namespace

std::shared_ptr<const Sound> Resources::videoSound(const std::string& name) const {
#ifdef KROL_TEST_TOOLS
    testhooks::asked("film", name);
#endif
    const std::string key = lowerAscii(name);
    auto it = videos_.find(key);
    // (A Bink film's sound track, or an AVI's (the earliest form's opening clip, its PCM track).)
    const std::string ending = it == videos_.end() ? std::string() : extension(it->second);
    if (ending != "bik" && ending != "avi") return nullptr;
    if (silent_) {
        const auto kept = silentSounds_.find("video:" + key);
        if (kept != silentSounds_.end()) return kept->second;
    }
    Sound sound = ending == "avi" ? decodeAviAudio(filmFile(it->second)) : decodeBink1Audio(filmFile(it->second));
    if (silent_) {
        std::shared_ptr<const Sound> quiet = sound.samples.empty() ? nullptr : silentCopy(sound);
        silentSounds_["video:" + key] = quiet;
        return quiet;
    }
    if (sound.samples.empty()) return nullptr;
    return std::make_shared<const Sound>(std::move(sound));
}

void Resources::prepareVideo(const std::string& name) {
#ifdef KROL_NO_THREADS
    // A build without a second thread: the clip is opened when it is asked for instead.
    (void)name;
#else
    const std::string key = lowerAscii(name);
    auto it = videos_.find(key);
    if (it == videos_.end() || key == preparingName_ || silent_) return;
    if (preparing_.valid()) {
        // One at a time: an earlier one that was never asked for is dropped once it is done.
        if (preparing_.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
        preparing_.get();
    }
    preparingName_ = key;
    // The worker reads the package through its own readers and touches nothing else of ours.
    preparing_ = std::async(std::launch::async, [package = package_, path = it->second, bink2 = bink2Library_,
                                                 shortPixel = shortFramePixel_]() {
        ReadyVideo ready;
        try {
            // (Loaded whole here, on this thread, as Resources::filmFile would.)
            ReaderPtr file = package->open(path);
            if (file->size() <= kFilmInMemory) file = memoryReader(file->readAll());
            std::unique_ptr<Video> opened = openVideo(file, bink2);
            if (opened && shortPixel >= 0) opened->setShortFramePixel(uint16_t(shortPixel));
            ready.video = decodedAhead(std::move(opened));
            if (extension(path) == "bik" || extension(path) == "avi") {
                Sound sound = extension(path) == "avi" ? decodeAviAudio(file) : decodeBink1Audio(file);
                if (!sound.samples.empty()) ready.sound = std::make_shared<const Sound>(std::move(sound));
            }
        } catch (const std::exception&) {
            ready = ReadyVideo();  // opened again in the ordinary way, which reports what is wrong
        }
        return ready;
    });
#endif
}

Resources::ReadyVideo Resources::readyVideo(const std::string& name) {
    if (preparing_.valid() && lowerAscii(name) == preparingName_) {
        ReadyVideo ready = preparing_.get();
        preparingName_.clear();
        if (ready.video && paletted_) ready.video->setPalette(palette_);
        if (ready.video) return ready;
    }
    ReadyVideo ready;
    ready.video = video(name);
    if (ready.video) ready.sound = videoSound(name);
    return ready;
}

std::shared_ptr<const Sound> Resources::sound(const std::string& name) {
#ifdef KROL_TEST_TOOLS
    testhooks::asked("sound", name);
#endif
    const std::string key = lowerAscii(name);
    if (silent_) {
        const auto kept = silentSounds_.find(key);
        if (kept != silentSounds_.end()) return kept->second;
        auto found = sounds_.find(key);
        if (found == sounds_.end()) return nullptr;
        const Bytes file = package_->open(found->second)->readAll();
        return silentSounds_[key] = silentCopy(extension(found->second) == "dwd" ? decodeDwd(file) : decodeHis(file));
    }
    for (size_t i = 0; i < soundCache_.size(); ++i) {
        if (soundCache_[i].first == key) return soundCache_[i].second;
    }
    auto it = sounds_.find(key);
    if (it == sounds_.end()) return nullptr;
    // (Game V01's sounds are DiamondWare files, every other engine's HIS.)
    const Bytes file = package_->open(it->second)->readAll();
    auto sound = std::make_shared<const Sound>(extension(it->second) == "dwd" ? decodeDwd(file) : decodeHis(file));
    soundCache_.emplace_back(key, sound);
    if (soundCache_.size() > kSoundCacheSize) soundCache_.erase(soundCache_.begin());
    return sound;
}

#ifdef KROL_TEST_TOOLS
std::string Resources::soundName(const Sound* sound) const {
    for (const auto& [name, kept] : silentSounds_) {
        if (kept.get() == sound) return name;
    }
    for (const auto& [name, kept] : soundCache_) {
        if (kept.get() == sound) return name;
    }
    return std::string();
}

std::shared_ptr<const Sound> Resources::soundNamed(const std::string& name) {
    if (name.rfind("video:", 0) == 0) return videoSound(name.substr(6));
    return sound(name);
}
#endif

Bytes Resources::soundHead(const std::string& name, size_t n) const {
#ifdef KROL_TEST_TOOLS
    testhooks::asked("sound", name);
#endif
    const auto it = sounds_.find(lowerAscii(name));
    if (it == sounds_.end()) return {};
    const ReaderPtr file = package_->open(it->second);
    return file->read(0, size_t(std::min<uint64_t>(n, file->size())));
}


namespace {

// A file's chunks, each with its place in the order: its own chunks are 0, 1, 2 and so on; a record a USE chunk
// brings in takes the USE chunk's place plus a tenth of its place in its own file, and goes after every chunk of a
// place no greater. So the records of a file of ten chunks or more fall among the chunks after the USE chunk.
// (So game 14 does.) Only the included files' records (ACT) come in.
std::vector<std::pair<double, Chunk>> keyedChunks(const Resources& r, const std::string& name, int depth,
                                                   std::vector<std::pair<std::string, std::string>>* unopened) {
    std::vector<std::pair<double, Chunk>> out;
    const std::vector<Chunk> own = parseChunks(r.data(name));
    for (size_t i = 0; i < own.size(); ++i) out.emplace_back(double(i), own[i]);
    if (depth >= 8) {
        KROL_FALLBACK("game.resources.include_depth", name);
        return out;
    }
    std::vector<std::pair<double, Chunk>> added;
    for (size_t i = 0; i < own.size(); ++i) {
        if (own[i].tag != "USE") continue;
        In in(own[i].data);
        const uint16_t count = in.remaining() >= 2 ? in.u16() : 0;
        for (uint16_t k = 0; k < count && in.remaining() >= 33; ++k) {
            const std::string include = in.name();
            if (include.empty() || !r.has(include)) {
                KROL_FALLBACK("game.resources.include_missing", include + " in " + name);
                if (unopened) unopened->emplace_back(include, name);
                continue;
            }
            std::vector<std::pair<double, Chunk>> theirs;
            try {
                theirs = keyedChunks(r, include, depth + 1, unopened);
            } catch (const Error&) {
                KROL_FALLBACK("game.resources.include_unreadable", include + " in " + name);
                if (unopened) unopened->emplace_back(include, name);
                continue;
            }
            for (auto& [key, chunk] : theirs) {
                if (chunk.tag == "ACT") added.emplace_back(key * 0.1 + double(i), std::move(chunk));
            }
        }
    }
    out.insert(out.end(), std::make_move_iterator(added.begin()), std::make_move_iterator(added.end()));
    std::stable_sort(out.begin(), out.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    return out;
}

}  // namespace

std::vector<Chunk> Resources::chunksWithIncludes(const std::string& name,
                                                std::vector<std::pair<std::string, std::string>>* unopened) const {
    std::vector<Chunk> out;
    for (auto& [key, chunk] : keyedChunks(*this, name, 0, unopened)) out.push_back(std::move(chunk));
    return out;
}

}  // namespace krol::game
