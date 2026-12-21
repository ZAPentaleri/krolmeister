// Part of the Krolmeister Project (2019-2026).

#include "records_local.h"

#include <sstream>

namespace krol::game {

namespace {

// ── the maps ────────────────────────────────────────────────────────────

// Puts the car at a place on the driving map, facing a way (in degrees), for the next time the map is shown.
class CarPosition : public Record {
public:
    void read(In& in) override {
        x_ = in.s32();
        y_ = in.s32();
        heading_ = in.s16();
    }
    void execute(Engine& e) override {
        e.remembered("car x") = x_;
        e.remembered("car y") = y_;
        e.remembered("car heading") = heading_ * 10;  // in tenths of a degree
        e.remembered("car placed") = 1;
        done = true;
    }

private:
    int32_t x_ = 0, y_ = 0;
    int16_t heading_ = 0;
};

// Game 1's map records: 60 asks for the map
// (no data of its own read); 61 a one-frame hotspot (its frame, a rectangle) and 62 a multi-frame one (a count, then
// frame and rectangle each) that ask for it when clicked; 63 sets a place's access word (place, value), which the
// map's next opening resets; 66 is never run by the game; 67 and 68 set a word nothing reads.
class MapRecord : public Record {
public:
    enum Form { kCall, kOneFrame, kFrames, kAccess, kNothing };
    explicit MapRecord(Form form) : form_(form) {}
    void read(In& in) override {
        if (form_ == kOneFrame) {
            Hotspot h;
            h.frame = in.u16();
            h.area = in.rect();
            hotspots_.push_back(h);
        } else if (form_ == kFrames) {
            hotspots_ = readHotspots(in);
        } else if (form_ == kAccess) {
            place_ = in.u16();
            value_ = in.u16();
        }
    }
    bool clickable() const override { return form_ == kOneFrame || form_ == kFrames; }
    void execute(Engine& e) override {
        if (form_ == kOneFrame || form_ == kFrames) {
            if (state == State::Trigger) {
                e.askMap();
                done = true;
                return;
            }
            state = State::Run;
            pickHotspot(*this, hotspots_, e);
            return;
        }
        if (form_ == kCall) e.askMap();
        if (form_ == kAccess) e.setMapAccess(place_, value_);
        done = true;
    }

private:
    Form form_;
    std::vector<Hotspot> hotspots_;
    uint16_t place_ = 0, value_ = 0;
#ifdef KROL_ENGINE_QUERY
public:
    // Test aids (records/records_map.inc).
    void places(std::vector<Place>& out) const override;
#endif
};

}  // namespace

void addMapRecords(std::map<std::string, Maker>& to) {
    to.insert({
        {"car-position", made<CarPosition>},
        {"map-call/map-screen", made<MapRecord, MapRecord::kCall>},
        {"map-call:1fr/map-screen", made<MapRecord, MapRecord::kOneFrame>},
        {"map-call:frames/map-screen", made<MapRecord, MapRecord::kFrames>},
        {"map-location-access/map-screen", made<MapRecord, MapRecord::kAccess>},
        {"map-sound/map-screen", made<MapRecord, MapRecord::kNothing>},
        {"map-video-override/map-screen", made<MapRecord, MapRecord::kNothing>},
        {"map-video-override:off/map-screen", made<MapRecord, MapRecord::kNothing>},
    });
}

}  // namespace krol::game

#ifdef KROL_ENGINE_QUERY
#include "../../testaids/records/records_map.inc"
#endif
