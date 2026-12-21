// Part of the Krolmeister Project (2019-2026).

#include "engine_internal.h"

#include <tuple>
#include <fstream>
#include <sstream>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cctype>
#include <cstring>
#include <ctime>

#include "../../game/picture_files.h"
#include "../records/records.h"

namespace krol::game {

// ── films by name, game 15's loose films, film volume ────────────────────

bool Engine::clipShowing(std::string& name, uint32_t& frame, Rect& area) const {
    for (const std::unique_ptr<Record>& r : records_) {
        if (!r->done && r->clipShowing(name, frame, area)) return true;
    }
    return false;
}

bool Engine::controlMovieByName(const std::string& name, int command) {
    bool found = false;
    for (const std::unique_ptr<Record>& r : records_) {
        if (!r->done && r->namedMovieControl(*this, name, command)) found = true;
    }
    if (controlLooseFilm(name, command)) found = true;
    return found;
}

namespace {
constexpr int kLooseFilmChannel = 100;    // (the films' sound channel, as records_movies.cpp's)
constexpr uint8_t kLooseFilmVolume = 100;  // (game 15: no volume is set as it is made; Bink's own, full)
}  // namespace

// (Game 15: a 2 naming a film not running makes that film and starts it with no place to
// draw it: its sound plays, its picture is drawn nowhere. The films' manager keeps it, not the record.)
bool Engine::startLooseFilm(const std::string& name) {
    auto film = std::make_unique<LooseFilm>();
    film->name = name;
    try {
        Resources::ReadyVideo ready = resources_.readyVideo(name);
        film->video = std::move(ready.video);
        film->sound = ready.sound;
    } catch (const Error& ex) {
        log("movie " + name + " could not be opened: " + ex.what());
        return false;
    }
    if (!film->video) return false;
    film->volume = kLooseFilmVolume;
    mixer_.play(kLooseFilmChannel, film->sound, 1, kLooseFilmVolume);
    film->startMs = totalTimeMs_;
    looseFilms_.push_back(std::move(film));
    return true;
}

// (Game 15: a film record's stop lets the films' manager drop its film only for play style 1;
// a film of style 2 stays with the manager, which goes on stepping it each frame as it steps every film it holds that
// plays, its sound with it; the record's drawing of it is taken away. So it plays on, drawn nowhere, until a film
// record of its name takes it over (see looseFrame) or a control ends it. Every one of the game's 38 such records
// plays its whole film over and over, with no scene to go to, so the manager's film needs no count of plays here.)
void Engine::keepLooseFilm(const std::string& name, std::unique_ptr<Video> video, std::shared_ptr<const Sound> sound,
                             uint32_t frame, bool held, int atEnd, uint32_t volume, int32_t word) {
    if (!video) return;
    if (LooseFilm* old = looseFilm(name)) {
        looseFilms_.erase(std::find_if(looseFilms_.begin(), looseFilms_.end(), [&](const auto& f) { return f.get() == old; }));
    }
    auto film = std::make_unique<LooseFilm>();
    film->name = name;
    film->sound = std::move(sound);
    film->held = held;
    film->atEnd = atEnd;
    film->volume = volume;
    film->word = word;
    const uint32_t frameMs = std::max<uint32_t>(video->frameTimeMs(), 1);
    film->startMs = totalTimeMs_ - frame * frameMs;
    film->heldAtMs = totalTimeMs_;
    film->video = std::move(video);
    log("film " + name + " left with the films' manager on frame " + std::to_string(frame) + (held ? ", held" : ""));
    looseFilms_.push_back(std::move(film));
}

// (Game 15: the films' manager drops all its films at a change of the character played (a
// record naming the new one's film) and at the game's reset, which a new game and a saved game's load run.)
void Engine::dropLooseFilms() {
    if (looseFilms_.empty()) return;
    mixer_.stop(kLooseFilmChannel);
    looseFilms_.clear();
}

Engine::LooseFilm* Engine::looseFilm(const std::string& name) const {
    const std::string wanted = lowerAscii(name);
    for (const std::unique_ptr<LooseFilm>& film : looseFilms_) {
        if (lowerAscii(film->name) == wanted) return film.get();
    }
    return nullptr;
}

int64_t Engine::looseFrame(const std::string& name, bool& paused) const {
    const LooseFilm* film = looseFilm(name);
    if (film == nullptr || !film->video) return -1;
    paused = film->held;
    const uint32_t count = film->video->frameCount();
    const uint32_t frame = ((film->held ? film->heldAtMs : totalTimeMs_) - film->startMs) / std::max<uint32_t>(film->video->frameTimeMs(), 1);
    return count ? int64_t(std::min(frame, count - 1)) : 0;
}

bool Engine::controlLooseFilm(const std::string& name, int command) {
    LooseFilm* film = looseFilm(name);
    if (film == nullptr) return false;
    if (command == 0) {
        mixer_.stop(kLooseFilmChannel);
        looseFilms_.erase(std::find_if(looseFilms_.begin(), looseFilms_.end(), [&](const auto& f) { return f.get() == film; }));
    } else if (command == 1 && !film->held) {
        film->held = true;
        film->heldAtMs = totalTimeMs_;
        mixer_.setVolume(kLooseFilmChannel, 0);
    } else if (command == 2 && film->held) {
        film->held = false;
        film->startMs += totalTimeMs_ - film->heldAtMs;
        mixer_.setVolume(kLooseFilmChannel, film->volume);
    } else if (command == 3 || command == 4) {
        film->atEnd = command;
    }
    return true;
}

// Each frame: a film record of the name that has begun takes the film over (its own start plays it on the same
// channel); otherwise the film runs on, from its first frame again at its end (its count of plays 0, no end), its
// sound with it, unless a 3 ends it or a 4 holds it there.
void Engine::stepLooseFilms() {
    for (size_t i = 0; i < looseFilms_.size();) {
        LooseFilm* film = looseFilms_[i].get();
        bool drop = filmRecordRunning(film->name);
        if (!drop && !film->held && film->video) {
            const uint64_t length = uint64_t(film->video->frameCount()) * std::max<uint32_t>(film->video->frameTimeMs(), 1);
            if (totalTimeMs_ - film->startMs >= length) {
                if (film->atEnd == 4) {
                    film->atEnd = 0;
                    film->held = true;
                    film->heldAtMs = totalTimeMs_;
                } else if (film->atEnd == 3) {
                    mixer_.stop(kLooseFilmChannel);
                    drop = true;
                } else {
                    film->startMs += uint32_t(length);
                    if (totalTimeMs_ - film->startMs >= length) film->startMs = totalTimeMs_;
                    if (film->sound) playFilmTrack(kLooseFilmChannel, film->sound, film->volume, film->word);
                }
            }
        }
        if (drop) looseFilms_.erase(looseFilms_.begin() + std::ptrdiff_t(i));
        else ++i;
    }
}

bool Engine::filmRecordRunning(const std::string& name) const {
    const std::string wanted = lowerAscii(name);
    for (const std::unique_ptr<Record>& r : records_) {
        if (!r->done && r->state != Record::State::Begin && lowerAscii(r->videoName()) == wanted) return true;
    }
    return false;
}

void Engine::controlRandomMovies(int command) {
    for (const std::unique_ptr<Record>& r : records_) {
        if (!r->done) r->randomMovieControl(*this, command);
    }
}

void Engine::setFilmVolume(const std::string& name, uint8_t volume) {
    for (const std::unique_ptr<Record>& r : records_) {
        if (!r->done) r->filmVolume(*this, name, volume);
    }
}

}  // namespace krol::game
