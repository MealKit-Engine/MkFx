#pragma once

// The documents of MkFx. No window, so tests/EffectTests.cpp uses it too.
#include "mkfx/Effect.h"

#include <algorithm>
#include <optional>
#include <string>
#include <vector>

namespace mkfx::tool {

// One effect file and its edits
struct Doc {
    std::string name;          // file name without .fx
    Effect fx;                 // what is edited
    Effect saved;              // what the file holds (equal to fx: no unsaved changes)
    bool onDisk = false;       // false: new, not saved yet
    long long time = 0;        // the file's write time when read or saved
    std::vector<Problem> problems;
    // What the effect named by fx.base (saved.base) held when fx (saved) was made from it; none: it wasn't there. See followBases
    std::optional<Effect> base, savedBase;
    bool dirty() const { return !onDisk || !(fx == saved); }
    bool operator==(const Doc& o) const { return name == o.name && fx == o.fx && saved == o.saved && onDisk == o.onDisk && base == o.base && savedBase == o.savedBase; }
};

inline const Doc* findDoc(const std::vector<Doc>& docs, const std::string& name) {
    const auto at = std::find_if(docs.begin(), docs.end(), [&](const Doc& d) { return d.name == name; });
    return at == docs.end() ? nullptr : &*at;
}

// Whether `name` starts from `other`, over any number of steps, or is it
inline bool startsFrom(const std::vector<Doc>& docs, std::string name, const std::string& other) {
    for (size_t step = 0; step <= docs.size() && !name.empty(); ++step) {
        if (name == other) return true;
        const Doc* d = findDoc(docs, name);
        name = d ? d->fx.base : std::string();
    }
    return false;
}

// The effect without its base: all values its own
inline Effect standalone(Effect fx) {
    fx.base.clear();
    return fx;
}

// The text of the file: what differs from the base
inline std::string textOf(const Doc& d) { return write(d.fx, d.base ? &*d.base : nullptr); }

// An effect on another base, with the lines it had of its own: before: what its base held until now
inline Effect rebased(const Effect& fx, const std::optional<Effect>& before, const std::optional<Effect>& now) {
    Effect out;
    parse(write(fx, before ? &*before : nullptr), out, nullptr, nullptr, [&](const std::string&, std::string& text) {
        if (now) text = write(*now);
        return now.has_value();
    });
    return out;
}

// Brings effects up to date with the edits of the ones they start from. An effect whose base is gone keeps its values. True: something changed
inline bool followBases(std::vector<Doc>& docs) {
    bool any = false;
    const auto follow = [&](const Doc& d, Effect& fx, std::optional<Effect>& base) {
        if (fx.base.empty()) {
            base.reset();
            return false;
        }
        const Doc* from = findDoc(docs, fx.base);
        if (!from || startsFrom(docs, fx.base, d.name)) {
            base.reset();
            return false;
        }
        const Effect now = standalone(from->fx);
        if (base && *base == now) return false;
        fx = rebased(fx, base, now);
        base = now;
        return true;
    };
    for (size_t step = 0; step <= docs.size(); ++step) { // one more round for every base that has a base
        bool changed = false;
        for (Doc& d : docs) {
            changed |= follow(d, d.fx, d.base);
            changed |= follow(d, d.saved, d.savedBase);
        }
        if (!changed) break;
        any = true;
    }
    return any;
}

// After an undo or redo step: a step goes back in the edits, not on disk, so what the files hold (as of `before`, the documents just
// before the step) stays. Without this a step over a save looked saved, with an old file time, and the next poll read the file over it
inline void keepFileState(std::vector<Doc>& docs, const std::vector<Doc>& before) {
    for (Doc& d : docs) {
        const auto b = std::find_if(before.begin(), before.end(), [&](const Doc& x) { return x.name == d.name; });
        if (b == before.end()) continue;
        d.saved = b->saved;
        d.savedBase = b->savedBase;
        d.time = b->time;
        d.problems = b->problems;
    }
}

} // namespace mkfx::tool
