#pragma once

// The documents of MkFx. No window, so tests/EffectTests.cpp uses it too.
#include "mkfx/Effect.h"

#include <algorithm>
#include <cmath>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace mkfx::tool {

// The lines an effect that starts from another one has of its own, and the values they were taken from (see followBases)
struct OwnLines {
    std::string text;
    Effect fx;
    std::optional<Effect> base;
};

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
    OwnLines own, savedOwn; // of fx and saved; not part of the comparison: it follows from the edits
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

// The effect these lines give on a base that holds this now
inline Effect onBase(const std::string& lines, const std::optional<Effect>& now) {
    Effect out;
    parse(lines, out, nullptr, nullptr, [&](const std::string&, std::string& text) {
        if (now) text = write(*now);
        return now.has_value();
    });
    return out;
}

// An effect on another base, with the lines it had of its own: before: what its base held until now
inline Effect rebased(const Effect& fx, const std::optional<Effect>& before, const std::optional<Effect>& now) {
    return onBase(write(fx, before ? &*before : nullptr), now);
}

// Brings effects up to date with the edits of the ones they start from. An effect whose base is gone keeps its values. True: something changed.
// Its own lines are taken once and kept until the effect itself is edited: a base that passes an own value on its way (a slider) would
// otherwise make that value look like the base's, and take it along
inline bool followBases(std::vector<Doc>& docs) {
    bool any = false;
    const auto follow = [&](const Doc& d, Effect& fx, std::optional<Effect>& base, OwnLines& own) {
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
        if (own.text.empty() || !(own.fx == fx) || !(own.base == base)) own.text = write(fx, base ? &*base : nullptr);
        fx = onBase(own.text, now);
        base = now;
        own.fx = fx, own.base = base;
        return true;
    };
    for (size_t step = 0; step <= docs.size(); ++step) { // one more round for every base that has a base
        bool changed = false;
        for (Doc& d : docs) {
            changed |= follow(d, d.fx, d.base, d.own);
            changed |= follow(d, d.saved, d.savedBase, d.savedOwn);
        }
        if (!changed) break;
        any = true;
    }
    return any;
}

// Bursts stand in the file one after the other, never two at the same time (parse() reads none of them then), and hundredths of a second apart here
inline constexpr float kBurstStep = 0.01f;

// Where burst k may go: between its neighbors, the last one up to the end. hi < lo: no room to move
inline std::pair<float, float> burstRoom(const Emitter& e, size_t k) {
    return {k ? e.bursts[k - 1].at + kBurstStep : 0.0f, k + 1 < e.bursts.size() ? e.bursts[k + 1].at - kBurstStep : std::max(e.duration, e.bursts[k].at)};
}

// Moves burst k as near to `to` as its neighbors let it. True: it moved
inline bool moveBurst(Emitter& e, size_t k, float to) {
    const auto [lo, hi] = burstRoom(e, k);
    if (hi < lo) return false;
    to = std::clamp(to, lo, hi);
    if (to == e.bursts[k].at) return false;
    e.bursts[k].at = to;
    return true;
}

// One more burst: a little after the last one; at the end of the duration in the middle of the widest gap, and with no gap left behind the last one
inline void addBurst(Emitter& e, uint32_t count) {
    std::vector<Burst>& list = e.bursts;
    if (list.empty()) return list.push_back({0.0f, count});
    const float last = list.back().at, next = std::min(last + 0.1f, e.duration);
    if (next >= last + kBurstStep) return list.push_back({next, count});
    size_t place = 0;
    float widest = 0.0f, at = 0.0f;
    for (size_t i = 0; i < list.size(); ++i) {
        const float from = i ? list[i - 1].at : 0.0f, gap = list[i].at - from;
        if (gap > widest) widest = gap, place = i, at = std::round((from + gap * 0.5f) * 100.0f) / 100.0f;
    }
    if (widest >= 3.0f * kBurstStep) list.insert(list.begin() + static_cast<std::ptrdiff_t>(place), {at, count});
    else list.push_back({last + kBurstStep, count});
}

// After an undo or redo step: a step goes back in the edits, not on disk, so what the files hold (as of `before`, the documents just
// before the step) stays. Without this a step over a save looked saved, with an old file time, and the next poll read the file over it
inline void keepFileState(std::vector<Doc>& docs, const std::vector<Doc>& before) {
    for (Doc& d : docs) {
        const auto b = std::find_if(before.begin(), before.end(), [&](const Doc& x) { return x.name == d.name; });
        if (b == before.end()) continue;
        d.saved = b->saved;
        d.savedBase = b->savedBase;
        d.savedOwn = b->savedOwn;
        d.time = b->time;
        d.problems = b->problems;
    }
}

} // namespace mkfx::tool
