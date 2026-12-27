#include "Model.h"

#include <mkcontract/Files.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>

#if defined(_MSC_VER)
#pragma warning(push, 0)
#endif
#define CGLTF_IMPLEMENTATION
#include <cgltf.h>
#if defined(_MSC_VER)
#pragma warning(pop)
#endif

namespace mkfx::tool {
namespace {

// Through mkcontract, so that folder names of any language work
cgltf_result readFile(const cgltf_memory_options*, const cgltf_file_options*, const char* path, cgltf_size* size, void** data) {
    std::string bytes;
    if (!mkcontract::readFile(path, bytes)) return cgltf_result_file_not_found;
    void* buffer = std::malloc(std::max<size_t>(bytes.size(), 1));
    if (!buffer) return cgltf_result_out_of_memory;
    std::memcpy(buffer, bytes.data(), bytes.size());
    *size = bytes.size(), *data = buffer;
    return cgltf_result_success;
}
void freeFile(const cgltf_memory_options*, const cgltf_file_options*, void* data) { std::free(data); }

Vec3 minus(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
Vec3 plus(Vec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
Vec3 cross(Vec3 a, Vec3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
float dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
Vec3 unit(Vec3 v) {
    const float l = std::sqrt(dot(v, v));
    return l > 1e-12f ? Vec3{v.x / l, v.y / l, v.z / l} : Vec3{0.0f, 1.0f, 0.0f};
}

struct Reader {
    Model& out;
    std::string path;
    std::vector<const cgltf_material*> materials;

    void primitive(const cgltf_primitive& p, const float m[16]) {
        if (p.type != cgltf_primitive_type_triangles) return;
        const cgltf_accessor *positions = nullptr, *normals = nullptr, *uvs = nullptr;
        for (cgltf_size i = 0; i < p.attributes_count; ++i) {
            const cgltf_attribute& a = p.attributes[i];
            if (a.type == cgltf_attribute_type_position) positions = a.data;
            else if (a.type == cgltf_attribute_type_normal) normals = a.data;
            else if (a.type == cgltf_attribute_type_texcoord && a.index == 0) uvs = a.data;
        }
        if (!positions) return;
        const auto known = std::find(materials.begin(), materials.end(), p.material);
        const uint32_t material = static_cast<uint32_t>(known - materials.begin()), base = static_cast<uint32_t>(out.vertices.size());
        if (known == materials.end()) materials.push_back(p.material);
        // glTF looks along -z with x to the left of the engine: z turns around
        const Vec3 ax{m[0], m[1], m[2]}, ay{m[4], m[5], m[6]}, az{m[8], m[9], m[10]};
        const Vec3 nx = cross(ay, az), ny = cross(az, ax), nz = cross(ax, ay); // the inverse transposed, but for its length
        for (cgltf_size i = 0; i < positions->count; ++i) {
            float v[3] = {}, n[3] = {}, uv[2] = {};
            cgltf_accessor_read_float(positions, i, v, 3);
            if (normals) cgltf_accessor_read_float(normals, i, n, 3);
            if (uvs) cgltf_accessor_read_float(uvs, i, uv, 2);
            Model::Vertex to;
            to.position = {ax.x * v[0] + ay.x * v[1] + az.x * v[2] + m[12], ax.y * v[0] + ay.y * v[1] + az.y * v[2] + m[13], -(ax.z * v[0] + ay.z * v[1] + az.z * v[2] + m[14])};
            if (normals) to.normal = unit({nx.x * n[0] + ny.x * n[1] + nz.x * n[2], nx.y * n[0] + ny.y * n[1] + nz.y * n[2], -(nx.z * n[0] + ny.z * n[1] + nz.z * n[2])});
            to.u = uv[0], to.v = uv[1], to.material = material;
            out.vertices.push_back(to);
        }
        const bool mirrored = dot(cross(ax, ay), az) < 0.0f;
        const cgltf_size count = p.indices ? p.indices->count : positions->count, first = out.indices.size();
        for (cgltf_size i = 0; i + 2 < count; i += 3) {
            uint32_t t[3];
            for (cgltf_size k = 0; k < 3; ++k) t[k] = base + static_cast<uint32_t>(p.indices ? cgltf_accessor_read_index(p.indices, i + k) : i + k);
            if (!mirrored) std::swap(t[1], t[2]);
            out.indices.insert(out.indices.end(), t, t + 3);
        }
        if (normals) return;
        for (size_t i = first; i + 2 < out.indices.size(); i += 3) {
            Model::Vertex &a = out.vertices[out.indices[i]], &b = out.vertices[out.indices[i + 1]], &c = out.vertices[out.indices[i + 2]];
            const Vec3 n = cross(minus(b.position, a.position), minus(c.position, a.position));
            a.normal = plus(a.normal, n), b.normal = plus(b.normal, n), c.normal = plus(c.normal, n);
        }
        for (size_t i = base; i < out.vertices.size(); ++i) out.vertices[i].normal = unit(out.vertices[i].normal);
    }

    void node(const cgltf_node& n, int depth) {
        if (depth > 256) return;
        if (n.mesh) {
            float world[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
            if (!n.skin) cgltf_node_transform_world(&n, world); // a skin's vertices are in the place of its bind pose already
            for (cgltf_size i = 0; i < n.mesh->primitives_count; ++i) primitive(n.mesh->primitives[i], world);
        }
        for (cgltf_size i = 0; i < n.children_count; ++i) node(*n.children[i], depth + 1);
    }

    void picture(const cgltf_texture_view& view, Image& to) const {
        const cgltf_image* image = view.texture ? view.texture->image : nullptr;
        if (!image) return;
        if (image->buffer_view && image->buffer_view->buffer->data) {
            decodeImage(static_cast<const char*>(image->buffer_view->buffer->data) + image->buffer_view->offset, image->buffer_view->size, to);
        } else if (image->uri && std::strncmp(image->uri, "data:", 5) != 0) {
            std::string uri = image->uri, error;
            uri.resize(cgltf_decode_uri(uri.data()));
            loadImage(mkcontract::utf8Of(mkcontract::pathOf(path).parent_path() / mkcontract::pathOf(uri)), to, error);
        }
    }
};

} // namespace

bool loadModel(const std::string& path, Model& out, std::string& error) {
    out = {};
    cgltf_options options{};
    options.file.read = readFile;
    options.file.release = freeFile;
    cgltf_data* data = nullptr;
    cgltf_result result = cgltf_parse_file(&options, path.c_str(), &data);
    if (result == cgltf_result_success) result = cgltf_load_buffers(&options, data, path.c_str());
    if (result == cgltf_result_success) result = cgltf_validate(data);
    if (result != cgltf_result_success) {
        if (data) cgltf_free(data);
        error = path + ": not a glTF model that can be read";
        return false;
    }
    Reader reader{out, path, {}};
    if (const cgltf_scene* scene = data->scene ? data->scene : data->scenes_count ? data->scenes : nullptr) {
        for (cgltf_size i = 0; i < scene->nodes_count; ++i) reader.node(*scene->nodes[i], 0);
    } else {
        for (cgltf_size i = 0; i < data->nodes_count; ++i)
            if (!data->nodes[i].parent) reader.node(data->nodes[i], 0);
    }
    for (const cgltf_material* m : reader.materials) {
        Model::Material to;
        if (m) {
            const cgltf_pbr_metallic_roughness& pbr = m->pbr_metallic_roughness;
            if (m->has_pbr_metallic_roughness) {
                std::copy_n(pbr.base_color_factor, 4, to.color);
                to.metallic = pbr.metallic_factor, to.roughness = pbr.roughness_factor;
                reader.picture(pbr.base_color_texture, to.picture);
            }
            std::copy_n(m->emissive_factor, 3, to.glow);
            to.twoSided = m->double_sided != 0;
        }
        out.materials.push_back(std::move(to));
    }
    cgltf_free(data);
    if (out.indices.empty()) error = path + ": no triangles in it";
    return !out.indices.empty();
}

const Mesh* ShapeMeshes::get(const std::string& file) {
    const auto [at, isNew] = m_meshes.try_emplace(file);
    Model model;
    std::string error;
    if (isNew && loadModel(mkcontract::joinPath(m_project, "assets/" + file), model, error)) {
        for (const Model::Vertex& v : model.vertices) at->second.positions.push_back(v.position);
        at->second.indices = std::move(model.indices);
    }
    return at->second.indices.empty() ? nullptr : &at->second;
}

} // namespace mkfx::tool
