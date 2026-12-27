#pragma once

// What renaming an effect changes in a project: its .fx file and the .feedback lines that name it. No window: the app, --rename and
// tests/EffectTests.cpp use it.
#include <string>

namespace mkfx::tool {

// Lines of the project's .feedback files (assets/, subfolders too) that name the effect
int countProjectUses(const std::string& project, const std::string& name);

struct Renamed {
    bool ok = false;
    bool taken = false;  // another effect has the new name
    std::string file;    // the file that could not be read, moved or written
    std::string message; // the system's reason, when it gave one
    int lines = 0;       // feedback lines changed
};
// Moves assets/effects/<from>.fx (skipped when it isn't there: an effect not saved yet) and changes the lines. All or nothing: a file that
// can't be written puts back what was changed before it
Renamed renameEffect(const std::string& project, const std::string& from, const std::string& to);

} // namespace mkfx::tool
