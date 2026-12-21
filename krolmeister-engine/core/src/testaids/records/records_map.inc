// Part of the Krolmeister Project (2019-2026).

// The test aids of chunk/records/records_map.cpp's records, for the test tools only (see KROL_ENGINE_QUERY in
// chunk/engine.h): included at that file's end, in a build with the aids.

namespace krol::game {
namespace {

void MapRecord::places(std::vector<Place>& out) const {
    for (const Hotspot& h : hotspots_) out.push_back({int32_t(h.frame), h.area, cursor});
}

}  // namespace
}  // namespace krol::game
