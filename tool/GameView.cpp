#include "GameView.h"
#include "Strings.h"

#if MKFX_HAS_RENDERER
#include "Model.h"
#include "mkfx/Render.h"

#include <mkcontract/Files.h>
#include <mkrender/DrawList.h>
#include <mkrender/Renderer.h>

#include <SDL3/SDL.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <iterator>
#include <map>
#include <sstream>
#include <thread>
#include <utility>

namespace mkfx::tool {
namespace fs = std::filesystem;
namespace {

constexpr size_t kMostLights = 16; // of particles, like the engine (feedback::Player::kMaxParticleLights)
constexpr double kLookEvery = 0.5; // seconds between two looks at the time of a file

long long fileTime(const std::string& path) {
    std::error_code ec;
    const auto t = fs::last_write_time(mkcontract::pathOf(path), ec);
    return ec ? 0 : static_cast<long long>(t.time_since_epoch().count());
}

double now() { return static_cast<double>(SDL_GetTicksNS()) * 1e-9; }

uint32_t halfOf(float value) {
    uint32_t bits;
    std::memcpy(&bits, &value, 4);
    const uint32_t sign = bits >> 16 & 0x8000u;
    const int exponent = static_cast<int>(bits >> 23 & 0xFFu) - 127 + 15;
    if (exponent <= 0) return sign;
    return exponent >= 31 ? sign | 0x7C00u : sign | static_cast<uint32_t>(exponent) << 10 | (bits >> 13 & 0x3FFu);
}

// The light that mkrender's tone mapping (Post.hlsl: AgX, punchy) shows as this gray, 0..1 of sRGB: a background looks like the color that was chosen
float beforeToneMapping(float shown) {
    const float linear = shown <= 0.04045f ? shown / 12.92f : std::pow((shown + 0.055f) / 1.055f, 2.4f);
    const float want = std::pow(linear, 1.0f / 2.2f / 1.35f);
    float lo = 0.0f, hi = 1.0f;
    for (int i = 0; i < 20; ++i) {
        const float x = (lo + hi) * 0.5f, x2 = x * x, x4 = x2 * x2;
        const float y = 15.5f * x4 * x2 - 40.14f * x4 * x + 31.96f * x4 - 6.868f * x2 * x + 0.4298f * x2 + 0.1191f * x - 0.00232f;
        (y < want ? lo : hi) = x;
    }
    return std::exp2(lo * 16.499999f - 12.47393f);
}

mkrender::Vertex vertexOf(mkrender::Vec3 position, mkrender::Vec3 normal, uint32_t material) {
    mkrender::Vertex v;
    v.position = position, v.normal = normal, v.material = static_cast<mkrender::u16>(material);
    return v;
}

// A quad of two edges from a corner; its front is where cross(u, v) points
void addQuad(mkrender::MeshData& mesh, mkrender::Vec3 corner, mkrender::Vec3 u, mkrender::Vec3 v, uint32_t material) {
    const uint32_t base = static_cast<uint32_t>(mesh.vertices.size());
    const mkrender::Vec3 n = mkrender::normalize(mkrender::cross(u, v));
    for (const mkrender::Vec3 p : {corner, corner + u, corner + u + v, corner + v}) mesh.vertices.push_back(vertexOf(p, n, material));
    mesh.indices.insert(mesh.indices.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
}

mkrender::MeshData boxMesh() {
    mkrender::MeshData mesh;
    const mkrender::Vec3 axes[3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    for (int i = 0; i < 3; ++i)
        for (const float side : {-1.0f, 1.0f}) {
            const mkrender::Vec3 n = axes[i] * side, u = axes[(i + 1) % 3], v = axes[(i + 2) % 3] * side;
            addQuad(mesh, n * 0.5f - u * 0.5f - v * 0.5f, u, v, 0);
        }
    return mesh;
}

// The lines of the ground, 1 m apart and 10 m across, in the middle thicker
mkrender::MeshData gridMesh(uint32_t material) {
    mkrender::MeshData mesh;
    for (int i = -5; i <= 5; ++i) {
        const float half = i ? 0.006f : 0.012f, at = static_cast<float>(i);
        addQuad(mesh, {at - half, 0, -5}, {0, 0, 10}, {2 * half, 0, 0}, material);
        addQuad(mesh, {-5, 0, at - half}, {0, 0, 2 * half}, {10, 0, 0}, material);
    }
    return mesh;
}

// A quaternion after another
mkrender::Quat after(mkrender::Quat b, mkrender::Quat a) {
    return {b.w * a.x + b.x * a.w + b.y * a.z - b.z * a.y, b.w * a.y - b.x * a.z + b.y * a.w + b.z * a.x, b.w * a.z + b.x * a.y - b.y * a.x + b.z * a.w,
            b.w * a.w - b.x * a.x - b.y * a.y - b.z * a.z};
}

// What a .scene file (modules/scene of the engine) has that stands still: its boxes and models, sun, sky and fog
struct SceneFile {
    struct Thing {
        uint32_t id = 0, parent = 0, color = 0xFFC8C8C8u, flags = 0;
        std::string kind = "solid", model;
        mkrender::Vec3 position, scale{1, 1, 1};
        mkrender::Quat rotation;
    };
    std::vector<Thing> things;
    mkrender::FrameParams light;
};

bool readScene(const std::string& path, SceneFile& out) {
    std::string text;
    if (!mkcontract::readFile(path, text)) return false;
    std::istringstream lines(text);
    SceneFile::Thing* thing = nullptr;
    for (std::string line; std::getline(lines, line);) {
        std::istringstream in(line);
        std::string key;
        if (!(in >> key) || key[0] == '#') continue;
        const auto vector = [&](mkrender::Vec3& to) {
            mkrender::Vec3 v;
            if (in >> v.x >> v.y >> v.z) to = v;
        };
        if (key == "entity") {
            thing = &out.things.emplace_back();
            continue;
        }
        if (key == "end") thing = nullptr;
        if (!thing) {
            if (key == "sun") vector(out.light.sunDirection);
            else if (key == "sunColor") vector(out.light.sunColor);
            else if (key == "sky") vector(out.light.skyColor);
            else if (key == "groundColor") vector(out.light.groundColor);
            else if (key == "fog") vector(out.light.fogColor), in >> out.light.fogDensity;
            continue;
        }
        if (key == "id") in >> thing->id;
        else if (key == "parent") in >> thing->parent;
        else if (key == "kind") in >> thing->kind;
        else if (key == "position") vector(thing->position);
        else if (key == "scale") vector(thing->scale);
        else if (key == "flags") in >> thing->flags;
        else if (key == "rotation") {
            mkrender::Quat q;
            if (in >> q.x >> q.y >> q.z >> q.w) thing->rotation = q;
        } else if (key == "model") {
            std::getline(in >> std::ws, thing->model);
            while (!thing->model.empty() && (thing->model.back() == '\r' || thing->model.back() == ' ')) thing->model.pop_back();
        } else if (key == "color") {
            std::string hex;
            in >> hex;
            const bool sharp = !hex.empty() && hex[0] == '#';
            const uint32_t v = static_cast<uint32_t>(std::strtoul(hex.c_str() + sharp, nullptr, 16));
            thing->color = !sharp ? v : hex.size() > 7 ? (v >> 24) | (v >> 8 & 0xFF00u) | (v << 8 & 0xFF0000u) | v << 24 : (v >> 16) | (v & 0xFF00u) | (v << 16 & 0xFF0000u) | 0xFF000000u;
        }
    }
    // Into the world: a child is placed from its parent
    std::map<uint32_t, size_t> places;
    for (size_t i = 0; i < out.things.size(); ++i) places.emplace(out.things[i].id, i);
    const std::vector<SceneFile::Thing> local = out.things;
    for (SceneFile::Thing& t : out.things) {
        uint32_t up = t.parent;
        for (size_t steps = 0; up && steps < local.size(); ++steps) {
            const auto it = places.find(up);
            if (it == places.end()) break;
            const SceneFile::Thing& p = local[it->second];
            t.position = p.position + mkrender::rotate(p.rotation, {t.position.x * p.scale.x, t.position.y * p.scale.y, t.position.z * p.scale.z});
            t.scale = {t.scale.x * p.scale.x, t.scale.y * p.scale.y, t.scale.z * p.scale.z};
            t.rotation = after(p.rotation, t.rotation);
            up = p.parent;
        }
    }
    return true;
}

// DXC of this PC: the one this build was made with, else what MealKit downloaded. Empty: none, project shaders aren't shown
std::string compilerPath() {
    std::vector<std::string> places;
    if (const char* own = SDL_getenv("MKFX_DXC")) places.push_back(own);
    places.push_back(MKFX_DXC_PATH);
#ifdef _WIN32
    if (const char* data = SDL_getenv("LOCALAPPDATA")) places.push_back(std::string(data) + "/MealKit/tools/dxc-" MKFX_DXC_VERSION "/bin/x64/dxc.exe");
#else
    if (const char* home = SDL_getenv("HOME")) places.push_back(std::string(home) + "/.local/share/MealKit/tools/dxc-" MKFX_DXC_VERSION "/bin/dxc");
#endif
    for (const std::string& p : places)
        if (!p.empty() && mkcontract::pathExists(p)) return p;
    return {};
}

// mkrender's shaders, which a project's includes: beside the program, else where this build has them
std::string shaderFolder() {
    const char* base = SDL_GetBasePath();
    const std::string beside = base ? std::string(base) + "shaders" : std::string();
    return !beside.empty() && mkcontract::pathExists(beside + "/ParticleLook.hlsl") ? beside : std::string(MKFX_SHADER_DIR);
}

} // namespace

struct GameView::Impl {
    SDL_Window* window = nullptr;
    std::unique_ptr<mkrender::Renderer> renderer;
#ifdef __linux__
    mkrhi::XlibWindow xlib;
#endif
    uint32_t width = 0, height = 0;
    std::string project, scratch, problem;
    ParticleDrawer drawer;
    mkrender::DrawList list;
    std::vector<mkrender::PointLight> lights;
    std::vector<Light> particleLights;
    mkrender::MeshId box = mkrender::kNoMesh, grid = mkrender::kNoMesh;
    uint32_t frames = 0;

    template <class T>
    struct Loaded {
        T value{};
        long long time = -1;
        double looked = -1e9;
        std::string error;
        bool used = false; // by this draw
    };
    std::map<std::string, Loaded<uint32_t>> textures; // by file; ~0: none
    std::map<std::string, Loaded<mkrender::MeshId>> models;
    std::map<std::string, Loaded<SceneFile>> scenes;
    struct Shader {
        uint32_t id = 0;
        long long time = -1;
        double looked = -1e9;
        bool used = false;
        std::string error, bytes;
        std::thread work;
        std::atomic<bool> done{false};
    };
    std::map<std::string, std::unique_ptr<Shader>> shaders;
    bool waiting = false; // draw's `wait`
    std::string compiler = compilerPath(), shaderDir = shaderFolder();

    std::string asset(const std::string& file) const { return mkcontract::joinPath(project, "assets/" + file); }

    // Is it time to look, and is the file another one than before?
    template <class T>
    bool changed(T& l, const std::string& path) {
        l.used = true;
        if (const double t = now(); t - l.looked >= kLookEvery) l.looked = t;
        else return false;
        const long long time = fileTime(path);
        return std::exchange(l.time, time) != time;
    }

    uint32_t textureOfFile(const std::string& file) {
        Loaded<uint32_t>& l = textures.try_emplace(file, Loaded<uint32_t>{~0u, -1, -1e9, {}, false}).first->second;
        if (changed(l, asset(file))) {
            Image image;
            l.error.clear();
            if (l.value != ~0u) renderer->destroyTexture(std::exchange(l.value, ~0u));
            if (loadImage(asset(file), image, l.error)) l.value = upload(image);
        }
        return l.value;
    }
    uint32_t upload(const Image& image) {
        mkrhi::TextureInit init;
        const std::vector<uint8_t> bytes = textureOf(image, init.mipLevels);
        init.width = image.width, init.height = image.height, init.format = mkrhi::Format::Rgba8Srgb, init.data = bytes.data();
        return renderer->createTexture(init);
    }

    mkrender::MeshId modelOfFile(const std::string& file) {
        Loaded<mkrender::MeshId>& l = models.try_emplace(file, Loaded<mkrender::MeshId>{mkrender::kNoMesh, -1, -1e9, {}, false}).first->second;
        if (!changed(l, asset(file))) return l.value;
        Model model;
        l.error.clear();
        if (!loadModel(asset(file), model, l.error)) return l.value = mkrender::kNoMesh;
        mkrender::MeshData mesh;
        std::vector<uint32_t> materials;
        for (const Model::Material& m : model.materials) {
            mkrender::MaterialData d;
            std::copy_n(m.color, 4, d.baseColor), std::copy_n(m.glow, 3, d.emissive);
            d.metallic = m.metallic, d.roughness = m.roughness;
            if (m.twoSided) d.features |= mkrender::kMaterialDoubleSided;
            if (!m.picture.empty()) d.baseColorTexture = upload(m.picture);
            materials.push_back(renderer->createMaterial(d));
        }
        for (const Model::Vertex& v : model.vertices) {
            mkrender::Vertex to = vertexOf(toRender(v.position), toRender(v.normal), materials[v.material]);
            to.uv = halfOf(v.u) | halfOf(v.v) << 16;
            mesh.vertices.push_back(to);
        }
        mesh.indices = std::move(model.indices);
        if (l.value == mkrender::kNoMesh) l.value = renderer->createMesh(mesh);
        else renderer->replaceMesh(l.value, mesh);
        return l.value;
    }

    const SceneFile& sceneOfFile(const std::string& file) {
        Loaded<SceneFile>& l = scenes[file];
        if (changed(l, asset(file))) {
            l.value = {};
            l.error = readScene(asset(file), l.value) ? std::string() : "cannot read " + file;
        }
        return l.value;
    }

    // ParticleLook.hlsl with the project's surfParticle(), as the engine compiles it (module-render ShaderReload.cpp compileParticleFile)
    static void compile(Shader& s, const std::string& compiler, const std::string& shaderDir, const std::string& file, const std::string& scratch) {
        const std::string wrapper = scratch + ".hlsl", binary = scratch + ".bin";
        std::istringstream flags(MKFX_SHADER_FLAGS);
        std::vector<std::string> words = {compiler, "-nologo", "-T", "ps_6_6", "-E", "PSLook"};
        words.insert(words.end(), std::istream_iterator<std::string>(flags), std::istream_iterator<std::string>());
        if (std::find(words.begin(), words.end(), "-spirv") != words.end()) words.push_back("-fspv-entrypoint-name=PSMain");
        words.insert(words.end(), {"-I", shaderDir, "-Fo", binary, wrapper});
        std::vector<const char*> args;
        for (const std::string& w : words) args.push_back(w.c_str());
        args.push_back(nullptr);
        std::error_code ec;
        fs::remove(mkcontract::pathOf(binary), ec); // what an earlier run left
        s.bytes.clear(), s.error.clear();
        if (!mkcontract::writeFile(wrapper, "#include \"ParticleSurface.hlsli\"\n#include \"" + file + "\"\n#define MK_PARTICLE_FILE 1\n#include \"ParticleLook.hlsl\"\n")) {
            s.error = "cannot write " + wrapper;
            return;
        }
        const SDL_PropertiesID props = SDL_CreateProperties();
        SDL_SetPointerProperty(props, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, args.data());
        SDL_SetNumberProperty(props, SDL_PROP_PROCESS_CREATE_STDOUT_NUMBER, SDL_PROCESS_STDIO_APP);
        SDL_SetBooleanProperty(props, SDL_PROP_PROCESS_CREATE_STDERR_TO_STDOUT_BOOLEAN, true);
        SDL_Process* process = SDL_CreateProcessWithProperties(props);
        SDL_DestroyProperties(props);
        if (!process) {
            s.error = std::string("cannot run the shader compiler: ") + SDL_GetError();
            return;
        }
        size_t size = 0;
        int code = 0;
        char* said = static_cast<char*>(SDL_ReadProcess(process, &size, &code));
        SDL_DestroyProcess(process);
        if (code != 0 || !mkcontract::readFile(binary, s.bytes)) {
            const std::string text = said ? std::string(said, size) : std::string();
            const size_t at = text.find("error"); // its line
            const size_t from = at == std::string::npos ? 0 : text.rfind('\n', at) + 1;
            s.error = text.substr(from, text.find('\n', from) - from);
            if (s.error.empty()) s.error = "does not compile";
            s.bytes.clear();
        }
        SDL_free(said);
        fs::remove(mkcontract::pathOf(wrapper), ec), fs::remove(mkcontract::pathOf(binary), ec);
    }

    uint32_t shaderOfName(const std::string& name) {
        std::unique_ptr<Shader>& s = shaders[name];
        if (!s) s = std::make_unique<Shader>();
        const std::string file = asset("shaders/" + name + kShaderSuffix);
        s->used = true;
        if (!s->work.joinable() && changed(*s, file)) {
            if (!s->time) s->error = "no assets/shaders/" + name + kShaderSuffix;
            else if (compiler.empty()) s->error = "assets/shaders/" + name + kShaderSuffix + " isn't shown: no DXC on this PC (build the engine once, or set MKFX_DXC)";
            else {
                s->done = false;
                s->work = std::thread([&shader = *s, compiler = compiler, dir = shaderDir, file, to = scratch + "-" + name] {
                    compile(shader, compiler, dir, file, to);
                    shader.done = true;
                });
            }
        }
        if (s->work.joinable() && (waiting || s->done)) {
            s->work.join();
            const mkrhi::ShaderCode code{s->bytes.data(), s->bytes.size()};
            if (!s->bytes.empty() && !(s->id ? renderer->updateParticleShader(s->id, code) : (s->id = renderer->createParticleShader(code)) != 0))
                s->error = "the graphics driver refuses " + name + kShaderSuffix;
        }
        return s->id;
    }

    void addBehind(const ViewSettings& settings, mkrender::FrameParams& frame) {
        const auto place = [](mkrender::Vec3 at, mkrender::Vec3 scale, uint32_t color, uint32_t flags = 0) {
            mkrender::InstanceData i;
            i.position = at, i.scale = scale, i.color = color, i.flags = flags;
            return i;
        };
        const float y = settings.ground;
        if (settings.behind == ViewSettings::Behind::Nothing) {
            if (settings.grid) list.add(grid, place({0, y, 0}, {1, 1, 1}, 0xFFFFFFFFu));
            return;
        }
        if (settings.behind == ViewSettings::Behind::Floor) {
            list.add(box, place({0, y - 0.25f, 0}, {24, 0.5f, 24}, 0xFFA0A0A0u, mkrender::kInstanceChecker));
            list.add(box, place({-2.1f, y + 0.5f, -0.4f}, {1, 1, 1}, 0xFFC88C6Eu)); // something to stand beside and to fade against
            list.add(box, place({0.5f, y + 0.9f, -2.2f}, {0.5f, 1.8f, 0.5f}, 0xFF78A0B4u));
            return;
        }
        if (settings.file.ends_with(".scene")) {
            const SceneFile& scene = sceneOfFile(settings.file);
            frame.sunDirection = scene.light.sunDirection, frame.sunColor = scene.light.sunColor;
            frame.skyColor = scene.light.skyColor, frame.groundColor = scene.light.groundColor;
            frame.fogColor = scene.light.fogColor, frame.fogDensity = scene.light.fogDensity + settings.fog;
            for (const SceneFile::Thing& t : scene.things) {
                if (t.kind != "solid" && t.kind != "decoration") continue;
                mkrender::InstanceData i = place(t.position + mkrender::Vec3{0, y, 0}, t.scale, t.color, t.flags & mkrender::kInstanceChecker);
                i.rotation = t.rotation;
                list.add(t.model.empty() ? box : modelOfFile(t.model), i);
            }
        } else if (!settings.file.empty()) {
            list.add(box, place({0, y - 0.25f, 0}, {24, 0.5f, 24}, 0xFFA0A0A0u, mkrender::kInstanceChecker));
            list.add(modelOfFile(settings.file), place({0, y, 0}, {1, 1, 1}, 0xFFFFFFFFu));
        }
    }

    bool size(uint32_t w, uint32_t h) {
        if (w == width && h == height) return true;
        int pw = 0, ph = 0, ww = 0, wh = 0; // window units may not be pixels
        SDL_GetWindowSizeInPixels(window, &pw, &ph), SDL_GetWindowSize(window, &ww, &wh);
        const float density = ww > 0 && pw > 0 ? static_cast<float>(pw) / static_cast<float>(ww) : 1.0f;
        SDL_SetWindowSize(window, static_cast<int>(std::lround(static_cast<float>(w) / density)), static_cast<int>(std::lround(static_cast<float>(h) / density)));
        SDL_SyncWindow(window);
        renderer->resize(w, h);
        width = w, height = h;
        return true;
    }

    void noteProblems() {
        problem.clear();
        const auto add = [&](const std::string& error) {
            if (!error.empty() && problem.find(error) == std::string::npos) problem += (problem.empty() ? "" : "\n") + error;
        };
        const auto each = [&](auto& files) {
            for (auto& [file, l] : files)
                if (std::exchange(l.used, false)) add(l.error);
        };
        each(textures), each(models), each(scenes);
        for (auto& [name, s] : shaders)
            if (std::exchange(s->used, false) && !s->work.joinable()) add(s->error);
    }
};

GameView::GameView() = default;
GameView::~GameView() { shutdown(); }

bool GameView::ready() const { return m != nullptr; }
std::string GameView::device() const { return m ? std::string(mkrhi::backendName()) + ", " + m->renderer->adapterName() : std::string(); }
bool GameView::gpuParticles() const { return m && m->renderer->gpuParticlesSupported(); }
const std::string& GameView::problem() const {
    static const std::string none;
    return m ? m->problem : none;
}

bool GameView::init(std::string& why) {
    if (m) return true;
    auto view = std::make_unique<Impl>();
    mkrhi::setLog([](mkrhi::LogLevel level, const char* text, void*) {
        if (level != mkrhi::LogLevel::Info) SDL_Log("%s", text);
    });
    view->width = 640, view->height = 360;
    view->window = SDL_CreateWindow("MkFx preview", 640, 360, SDL_WINDOW_HIDDEN | SDL_WINDOW_UTILITY | SDL_WINDOW_NOT_FOCUSABLE);
    if (!view->window) {
        why = std::string("no window: ") + SDL_GetError();
        return false;
    }
    mkrender::RendererDesc desc;
    const SDL_PropertiesID props = SDL_GetWindowProperties(view->window);
#if defined(_WIN32)
    desc.window = SDL_GetPointerProperty(props, SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr);
#elif defined(__linux__)
    view->xlib.display = SDL_GetPointerProperty(props, SDL_PROP_WINDOW_X11_DISPLAY_POINTER, nullptr);
    view->xlib.window = static_cast<unsigned long>(SDL_GetNumberProperty(props, SDL_PROP_WINDOW_X11_WINDOW_NUMBER, 0));
    view->xlib.waylandDisplay = SDL_GetPointerProperty(props, SDL_PROP_WINDOW_WAYLAND_DISPLAY_POINTER, nullptr);
    view->xlib.waylandSurface = SDL_GetPointerProperty(props, SDL_PROP_WINDOW_WAYLAND_SURFACE_POINTER, nullptr);
    if (view->xlib.display || view->xlib.waylandDisplay) desc.window = &view->xlib;
#else
    (void)props;
#endif
    int pw = 640, ph = 360;
    SDL_GetWindowSizeInPixels(view->window, &pw, &ph);
    desc.width = view->width = static_cast<uint32_t>(pw), desc.height = view->height = static_cast<uint32_t>(ph);
    desc.vsync = false;
    desc.debugViews = true;
    view->renderer = std::make_unique<mkrender::Renderer>();
    if (!desc.window || !view->renderer->init(desc)) {
        why = desc.window ? view->renderer->initError() : trn("the renderer needs an X11 or Wayland window");
        view->renderer.reset();
        SDL_DestroyWindow(view->window);
        return false;
    }
    m = std::move(view);
    mkrender::Renderer& r = *m->renderer;
    m->scratch = mkcontract::utf8Of(fs::temp_directory_path() / ("mkfx-" + std::to_string(SDL_GetTicksNS() ^ static_cast<Uint64>(reinterpret_cast<uintptr_t>(m.get())))));
    m->box = r.createMesh(boxMesh());
    mkrender::MaterialData line;
    line.baseColor[0] = line.baseColor[1] = line.baseColor[2] = 0.0f;
    line.emissive[0] = line.emissive[1] = line.emissive[2] = 0.05f;
    line.features = mkrender::kMaterialDoubleSided;
    m->grid = r.createMesh(gridMesh(r.createMaterial(line)));
    m->drawer.setRenderer(&r);
    m->drawer.texture = [impl = m.get()](const std::string& file) { return impl->textureOfFile(file); };
    m->drawer.shader = [impl = m.get()](const std::string& name) { return impl->shaderOfName(name); };
    m->drawer.model = [impl = m.get()](mkrender::DrawList& out, const std::string& file, Vec3 position, Quat turn, float size, Color color) {
        mkrender::InstanceData i;
        i.position = toRender(position), i.rotation = {turn.x, turn.y, turn.z, turn.w}, i.scale = {size, size, size}, i.color = color.value;
        out.add(impl->modelOfFile(file), i);
    };
    if (r.beginFrame(mkrender::FrameParams{})) r.endFrame(); // from now on the *Supported questions have their answers
    return true;
}

void GameView::shutdown() {
    if (!m) return;
    for (auto& [name, s] : m->shaders)
        if (s->work.joinable()) s->work.join();
    m->renderer->waitIdle();
    m->drawer.setRenderer(nullptr);
    m->renderer->shutdown();
    m->renderer.reset();
    SDL_DestroyWindow(m->window);
    m.reset();
}

void GameView::setProject(const std::string& project) {
    std::error_code ec; // absolute: the shader compiler looks from another folder
    const std::string folder = mkcontract::utf8Of(fs::absolute(mkcontract::pathOf(project), ec));
    if (!m || m->project == folder) return;
    m->project = folder;
    for (auto& [name, s] : m->shaders)
        if (s->work.joinable()) s->work.join();
    // The same names are other files now: looked at again, what they had is used on
    for (auto& [file, l] : m->textures) l.time = -1, l.looked = -1e9;
    for (auto& [file, l] : m->models) l.time = -1, l.looked = -1e9;
    m->scenes.clear();
    for (auto& [name, s] : m->shaders) s->time = -1, s->looked = -1e9;
}

bool GameView::draw(Simulation& particles, const View& view, uint32_t width, uint32_t height, const ViewSettings& settings, const ReactionFrame& reaction, Image& out, bool wait) {
    if (!m || width < 8 || height < 8) return false;
    Impl& v = *m;
    mkrender::Renderer& r = *v.renderer;
    v.waiting = wait;
    v.size(width, height);
    r.setSoftParticles(settings.softFade && r.softParticlesSupported());
    mkrender::ShadowSettings shadows = r.shadows();
    if (shadows.enabled != settings.shadows) shadows.enabled = settings.shadows, r.setShadows(shadows);

    mkrender::FrameParams frame;
    const mkrender::Vec3 forward = toRender(view.forward), eye = toRender(view.eye) + toRender(reaction.shake);
    frame.viewProj = mkrender::lookAtLH(eye, eye + forward, {0, 1, 0}) *
                     mkrender::perspectiveReversedZ(kFov, static_cast<float>(width) / static_cast<float>(height), 0.05f, 300.0f);
    frame.cameraPos = eye, frame.cameraForward = forward;
    const auto channel = [&](uint8_t c) {
        const float v = static_cast<float>(c) / 255.0f;
        return settings.toneMapping ? beforeToneMapping(v) : std::pow(v, 2.2f);
    };
    frame.fogColor = {channel(settings.background.r()), channel(settings.background.g()), channel(settings.background.b())};
    frame.skyColor = frame.fogColor; // one color all over; a scene has its own
    frame.fogDensity = settings.fog;
    frame.post.exposure = settings.exposure + reaction.exposure;
    frame.post.bloomIntensity += reaction.bloom;
    frame.post.toneMapping = settings.toneMapping;
    if (settings.bare) frame.post.exposure = frame.post.bloomIntensity = 0.0f;
    frame.tintColor = toRender(reaction.tint), frame.tintAmount = reaction.tintAmount;
    if (settings.overdraw) { // only the particles are counted
        frame.debugView = mkrender::DebugView::Overdraw;
        frame.post.exposure = frame.post.bloomIntensity = 0.0f;
        frame.tintAmount = frame.fogDensity = 0.0f;
    }

    v.list.clear();
    if (!settings.overdraw) v.addBehind(settings, frame);
    v.drawer.add(particles, v.list);
    for (const ReactionFrame::Ring& ring : reaction.rings) {
        mkrender::Distortion d;
        d.position = toRender(ring.position), d.radius = ring.radius, d.strength = ring.strength, d.thickness = ring.width;
        v.list.addDistortion(d);
    }
    v.lights.clear(), v.particleLights.clear();
    const auto light = [&](Vec3 position, mkrender::Vec3 color, float range) {
        mkrender::PointLight l;
        l.position = toRender(position), l.color = color, l.range = range;
        v.lights.push_back(l);
    };
    for (const ReactionFrame::Light& l : reaction.lights) light(l.position, toRender(l.color), l.range);
    particles.lights(v.particleLights, kMostLights);
    for (const Light& l : v.particleLights) light(l.position, toRender(linearColor(l.color)) * l.strength, l.range);
    frame.lights = v.lights.data(), frame.lightCount = static_cast<uint32_t>(v.lights.size());
    v.noteProblems();

    bool done = false;
    if (!r.beginFrame(frame)) return false;
    v.list.submit(r);
    r.beginOverlay();
    struct Taken {
        Image& image;
        bool& done;
    } taken{out, done};
    r.requestCapture(
        [](const mkrender::Image& image, void* user) {
            Taken& t = *static_cast<Taken*>(user);
            t.image.width = image.width, t.image.height = image.height;
            t.image.rgba.assign(image.rgba.begin(), image.rgba.end());
            t.done = true;
        },
        &taken);
    r.endFrame();
    if (done && settings.overdraw) { // its red is 0.02 (linear) per layer
        uint8_t heat[256][3];
        for (int i = 0; i < 256; ++i) {
            const float s = static_cast<float>(i) / 255.0f;
            heatColor((s <= 0.04045f ? s / 12.92f : std::pow((s + 0.055f) / 1.055f, 2.4f)) / 0.02f, heat[i]);
        }
        for (size_t i = 0; i + 3 < out.rgba.size(); i += 4) std::copy_n(heat[out.rgba[i]], 3, &out.rgba[i]);
    }
    return done;
}

} // namespace mkfx::tool

#else // built without mkrender (no DXC, or macOS): the app draws its simple preview

namespace mkfx::tool {
struct GameView::Impl {};
GameView::GameView() = default;
GameView::~GameView() = default;
bool GameView::init(std::string& why) {
    why = trn("this build has no renderer (it was made without DXC)");
    return false;
}
bool GameView::ready() const { return false; }
std::string GameView::device() const { return {}; }
void GameView::shutdown() {}
void GameView::setProject(const std::string&) {}
bool GameView::gpuParticles() const { return false; }
bool GameView::draw(Simulation&, const View&, uint32_t, uint32_t, const ViewSettings&, const ReactionFrame&, Image&, bool) { return false; }
const std::string& GameView::problem() const {
    static const std::string none;
    return none;
}
} // namespace mkfx::tool
#endif
