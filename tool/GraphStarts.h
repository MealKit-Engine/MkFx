#pragma once

// Node graphs to start from: each works as it is, and is small enough to read
#include <string>
#include <vector>

namespace mkfx::tool {

struct GraphStart {
    const char *name, *tooltip; // English, through tr()
    const char* graph;          // its lines (mkfx/Graph.h readGraph)
};
const std::vector<GraphStart>& graphStarts();

} // namespace mkfx::tool
