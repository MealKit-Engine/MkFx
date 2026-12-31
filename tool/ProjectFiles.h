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

std::string effectAsset(const std::string& name); // "effects/<name>.fx"

// Places in the project that name the effect (mkcontract/References.h), except the effects that start from it.
// maybe: also how many have the same word without saying that it is an effect, such as a text in game code. A rename leaves those
int countProjectUses(const std::string& project, const std::string& name, int* maybe = nullptr);

struct Renamed {
    bool ok = false;
    bool taken = false;  // another effect has the new name
    std::string message; // why not, otherwise
    int places = 0;      // changed in other files
};
// Moves assets/effects/<from>.fx and changes every place that names it, all or nothing. An effect not saved yet has no file: nothing to do
Renamed renameEffect(const std::string& project, const std::string& from, const std::string& to);

// What is wrong with the text of an effect before --write puts it at assets/<file> (mkcontract/Write.h), also in the effects that start from it.
// alone (--check-files): not in those, they are checked too
std::vector<mkcontract::Finding> writeFindings(const std::string& project, const std::string& file, const std::string& text, bool alone = false);

} // namespace mkfx::tool
