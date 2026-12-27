#pragma once

// A glTF model (.glb, .gltf) as the preview needs it: the triangles of its scene in one piece, colors and color pictures of its materials. Skins stay
// in their bind pose; the renderer of the game knows more kinds of materials.
#include "Images.h"
#include "mkfx/Sim.h"

#include <map>
#include <string>
#include <vector>

namespace mkfx::tool {

struct Model {
    struct Vertex {
        Vec3 position, normal;
        float u = 0.0f, v = 0.0f;
        uint32_t material = 0;
    };
    struct Material {
        float color[4] = {1, 1, 1, 1}, glow[3] = {}, metallic = 0.0f, roughness = 1.0f;
        bool twoSided = false;
        Image picture; // of the color, empty: none
    };
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices; // front faces as the engine has them
    std::vector<Material> materials;
};

bool loadModel(const std::string& path, Model& out, std::string& error);

// The models that emitters start on (Simulation::meshes), read once
class ShapeMeshes {
public:
    void setProject(const std::string& project) { m_project = project, m_meshes.clear(); }
    const Mesh* get(const std::string& file); // relative to assets. Null: it can't be read

private:
    std::string m_project;
    std::map<std::string, Mesh> m_meshes;
};

} // namespace mkfx::tool
