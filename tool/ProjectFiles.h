#pragma once

// What renaming an effect changes in a project: its .fx file and the .feedback lines that name it. No window: the app, --rename and
// tests/EffectTests.cpp use it.
#include "mkfx/Effect.h"

#include <mkcontract/Write.h>

#include <string>
#include <vector>

namespace mkfx::tool {

// The project's effects by name ("fire/torch" is in a folder), in order
std::vector<std::string> effectNames(const std::string& project);
std::string effectFile(const std::string& project, const std::string& name);
// For parse(): the effects a `base` line names, as their files are
FindBase baseFiles(const std::string& project);
// The effects whose files start from this one
std::vector<std::string> projectEffectsFrom(const std::string& project, const std::string& name);

// Files under assets/ with one of these extensions (lower case), as an effect names them: "models/rock.glb"
std::vector<std::string> assetFiles(const std::string& project, const std::vector<std::string>& extensions);

// The project's particle shaders (assets/shaders/<name>.particle.hlsl), as Emitter::shader names them
std::vector<std::string> shaderNames(const std::string& project);

// Lines of the project's .feedback files (assets/, subfolders too) that name the effect
int countProjectUses(const std::string& project, const std::string& name);

struct Renamed {
    bool ok = false;
    bool taken = false;  // another effect has the new name
    std::string file;    // the file that could not be read, moved or written
    std::string message; // the system's reason, when it gave one
    int lines = 0;       // feedback lines changed
    int effects = 0;     // effects that start from it, changed too
};
// Moves assets/effects/<from>.fx (skipped when it isn't there: an effect not saved yet) and changes the lines. All or nothing: a file that
// can't be written puts back what was changed before it
Renamed renameEffect(const std::string& project, const std::string& from, const std::string& to);

// What is wrong with the text of an effect before --write puts it at assets/<file> (mkcontract/Write.h), also in the effects that start from it
std::vector<mkcontract::Finding> writeFindings(const std::string& project, const std::string& file, const std::string& text);

} // namespace mkfx::tool
