#pragma once

// The name of an undo step in the History panel: what changed between two states of the open effects. No window (tests/EffectTests.cpp).
#include "Doc.h"

#include <mkkit/TextChange.h>

#include <string>
#include <vector>

namespace mkfx::tool {

// "fire  sparks: speed 1 2 → 1 3", "+ smoke" (a new effect), "- smoke" (deleted). In the words of the file. "" when nothing changed
inline std::string editName(const std::vector<Doc>& before, const std::vector<Doc>& after) {
    for (const Doc& d : after)
        if (!findDoc(before, d.name)) return "+ " + d.name;
    for (const Doc& d : before)
        if (!findDoc(after, d.name)) return "- " + d.name;
    std::string followed; // an effect that only took over what the one it starts from got: named when nothing else changed
    for (const Doc& d : after) {
        const Doc& old = *findDoc(before, d.name);
        if (old.fx == d.fx) continue;
        if (const std::string change = mkkit::describeTextChange(textOf(old), textOf(d), {"emitter"}); !change.empty()) return d.name + "  " + change;
        followed = d.name;
    }
    return followed;
}

} // namespace mkfx::tool
