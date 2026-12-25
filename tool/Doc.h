#pragma once

// The documents of MkFx. No window, so tests/EffectTests.cpp uses it too.
#include "mkfx/Effect.h"

#include <algorithm>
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
    bool dirty() const { return !onDisk || !(fx == saved); }
    bool operator==(const Doc& o) const { return name == o.name && fx == o.fx && saved == o.saved && onDisk == o.onDisk; }
};

// After an undo or redo step: a step goes back in the edits, not on disk, so what the files hold (as of `before`, the documents just
// before the step) stays. Without this a step over a save looked saved, with an old file time, and the next poll read the file over it
inline void keepFileState(std::vector<Doc>& docs, const std::vector<Doc>& before) {
    for (Doc& d : docs) {
        const auto b = std::find_if(before.begin(), before.end(), [&](const Doc& x) { return x.name == d.name; });
        if (b == before.end()) continue;
        d.saved = b->saved;
        d.time = b->time;
        d.problems = b->problems;
    }
}

} // namespace mkfx::tool
