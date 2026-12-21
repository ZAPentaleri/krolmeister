// Part of the Krolmeister Project (2019-2026).

// What the records' test aids share (see testaids/query.h): the facts an outcome brings about, and the points and
// outcomes their names ask for. Included by records_internal.h, in a build with the aids.
#pragma once

#include <string>
#include <vector>

#include "point_names.h"

namespace krol::game::detail {

// For planning: the scene a change leads to (anything with a `scene`), as a fact (see Fact), with `when` as its own
// further conditions; nothing for no scene.
template <class Change>
inline void sceneFact(std::vector<Fact>& out, const Change& change, const std::string& when = "") {
    if (change.scene != kNoScene) out.push_back({'s', change.scene, 1, when});
}
// The same for a flag given a value (anything with a `label` and a `value`); nothing for no flag.
template <class FlagLike>
inline void flagFact(std::vector<Fact>& out, const FlagLike& flag, const std::string& when = "") {
    if (flag.label != kNoFlag) out.push_back({'f', flag.label, flag.value, when});
}
// Both, for an outcome (anything with a `change` and a `flag`: an Outcome, a WayOut): the scene first.
template <class Result>
inline void outcomeFacts(std::vector<Fact>& out, const Result& outcome, const std::string& when = "") {
    sceneFact(out, outcome.change, when);
    flagFact(out, outcome.flag, when);
}

// For planning: what leaving a puzzle by its way out brings about. The fact is marked "exit", so that whoever
// plans with it knows it is come by through the puzzle's exit and not by solving it.
inline void exitFacts(std::vector<Fact>& out, const SceneChange& change) { sceneFact(out, change, "exit"); }
template <class Result>
inline void exitFacts(std::vector<Fact>& out, const Result& outcome) { outcomeFacts(out, outcome, "exit"); }

// The area a way-out name asks for among ways out (anything with an `area`): "exit" the first, "exit:N" the Nth;
// nullptr for any other name, or a way that is not there.
template <class Ways>
inline const Rect* wayOutNamed(const std::string& name, const Ways& ways) {
    if (name == "exit") return ways.empty() ? nullptr : &ways[0].area;
    int i = 0;
    if (numberAfter(name, "exit:", i) && size_t(i) < ways.size()) return &ways[size_t(i)].area;
    return nullptr;
}

// The same for an area that may be missing: false, and nothing given, for no area or an empty one.
inline bool middlePoint(const Rect* r, int32_t& x, int32_t& y) {
    if (!r || r->empty()) return false;
    return middlePoint(*r, x, y);
}

// Whether a name asks for an outcome (anything with a `change` and a `flag`): "for:SCENE" for the scene it changes to,
// "forflag:FLAG" for the flag it sets.
template <class Result>
inline bool namesOutcome(const std::string& name, const Result& outcome) {
    int n = 0;
    return (numberAfter(name, "for:", n) && n == int(outcome.change.scene)) ||
           (numberAfter(name, "forflag:", n) && n == outcome.flag.label);
}

// For tests and the planner: the middle of the way out leading to a scene ("exit:SCENE") or setting a flag
// ("exitflag:FLAG").
inline bool wayNamed(const std::vector<WayOut>& ways, const std::string& name, int32_t& x, int32_t& y) {
    int want = 0;
    const bool byScene = numberAfter(name, "exit:", want);
    if (!byScene && !numberAfter(name, "exitflag:", want)) return false;
    for (const WayOut& w : ways) {
        if (w.area.empty() || (byScene ? int(w.change.scene) != want : (w.flag.label != want || w.flag.value == 0))) continue;
        middlePoint(w.area, x, y);
        return true;
    }
    return false;
}

}  // namespace krol::game::detail
