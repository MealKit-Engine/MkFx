// The node graphs of emitters that the graphics card moves (mkrender shaders/GpuParticles.hlsl with MK_GRAPH) against the processor: every output of
// every node, then whole effects. No graphics card or no screen: prints SKIP and passes, like mkfx_golden.
#include "mkfx/Render.h"

#include "g_GpuParticlesGraphCS.h"

#include <SDL3/SDL.h>

#include <bit>
#include <cmath>
#include <cstdio>
#include <cstring>

using namespace mkfx;

namespace {

int g_failed = 0, g_compared = 0;

constexpr uint32_t kCount = 64, kState = 48, kGraphState = 32;
struct Push {
    uint32_t ring = 0, frame = 0, emitter = 0, state = 0, depth = 0, graph = 0, pad[2] = {};
    float viewport[4] = {0, 0, 1, 1};
};
struct One { // of the state buffer
    Vec3 position, velocity;
    float age, lifetime, rotation, memory[4], number, size, graphRotation;
    uint32_t random, color;
};

class Card {
public:
    mkrhi::Device device;
    mkrhi::Pipeline pipeline;
    SDL_Window* window = nullptr;

    bool open() {
        if (!SDL_Init(SDL_INIT_VIDEO)) return false;
        window = SDL_CreateWindow("mkfx_gpu_graph_test", 64, 64, SDL_WINDOW_HIDDEN);
        if (!window) return false;
        const SDL_PropertiesID props = SDL_GetWindowProperties(window);
        mkrhi::DeviceDesc desc;
        desc.width = desc.height = 64;
#ifdef _WIN32
        desc.window = SDL_GetPointerProperty(props, SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr);
#else
        m_xlib.display = SDL_GetPointerProperty(props, SDL_PROP_WINDOW_X11_DISPLAY_POINTER, nullptr);
        m_xlib.window = static_cast<unsigned long>(SDL_GetNumberProperty(props, SDL_PROP_WINDOW_X11_WINDOW_NUMBER, 0));
        if (!m_xlib.display) return false;
        desc.window = &m_xlib;
#endif
        if (!device.init(desc)) return false;
        pipeline = device.createComputePipeline({{g_GpuParticlesGraphCS, sizeof(g_GpuParticlesGraphCS)}});
        return static_cast<bool>(pipeline);
    }

    // One step of an emitter, and what its particles are after it
    std::vector<One> step(mkrhi::Buffer state, const GpuEmitter& g, bool fresh) {
        mkrender::GpuParticles e = toGpu(g);
        e.capacity = kCount;
        if (fresh) e.state |= mkrender::kGpuParticlesReset;
        bool begun = false;
        for (int i = 0; i < 30 && !begun; ++i) begun = device.beginFrame();
        if (!begun) return {};
        const auto upload = [&](const void* from, size_t bytes) {
            uint64_t at = 0;
            std::memcpy(device.allocUpload(bytes, 256, &at), from, bytes);
            return static_cast<uint32_t>(at);
        };
        Push push;
        const std::vector<float> frame(256);
        push.ring = device.uploadBufferIndex(), push.frame = upload(frame.data(), frame.size() * 4), push.emitter = upload(&e, sizeof(e)), push.graph = upload(g.graph.data(), g.graph.size() * 4);
        push.state = device.storageBufferIndex(state);
        mkrhi::CommandList& cmd = device.cmd();
        cmd.bufferBarrier(state, mkrhi::BufferState::ShaderRead, mkrhi::BufferState::UnorderedAccess);
        cmd.setPipeline(pipeline);
        cmd.pushConstants(&push, sizeof(push));
        cmd.dispatch(1, 1, 1);
        cmd.bufferBarrier(state, mkrhi::BufferState::UnorderedAccess, mkrhi::BufferState::ShaderRead);
        device.endFrame(false);
        std::vector<uint32_t> bits(kCount * (kState + kGraphState) / 4);
        if (!device.readBuffer(state, 0, bits.data(), bits.size() * 4)) return {};
        std::vector<One> out(kCount);
        for (uint32_t i = 0; i < kCount; ++i) {
            const uint32_t* const at = &bits[i * kState / 4];
            const uint32_t* const more = &bits[(kCount * kState + i * kGraphState) / 4];
            const auto f = [](uint32_t v) { return std::bit_cast<float>(v); };
            out[i] = {{f(at[0]), f(at[1]), f(at[2])}, {f(at[4]), f(at[5]), f(at[6])}, f(at[3]), f(at[7]), f(at[9]), {f(more[0]), f(more[1]), f(more[2]), f(more[3])}, f(more[4]), f(more[5]), f(more[7]), at[8], more[6]};
        }
        return out;
    }

private:
    mkrhi::XlibWindow m_xlib;
};

void same(const std::string& what, float card, float processor, float by = 2e-3f) {
    ++g_compared;
    if (std::fabs(card - processor) <= by * std::max(1.0f, std::fabs(processor))) return;
    if (++g_failed <= 40) std::printf("FAIL %s: %g on the graphics card, %g on the processor\n", what.c_str(), card, processor);
}
void same(const std::string& what, Vec3 card, Vec3 processor, float by = 2e-3f) { same(what + " x", card.x, processor.x, by), same(what + " y", card.y, processor.y, by), same(what + " z", card.z, processor.z, by); }

Effect effectOf(const std::string& graph, Space space) {
    Effect fx;
    fx.params = {{"power", false, 2.5f, 0, 0, {}}};
    Emitter& e = fx.emitters[0];
    e.gpu = YesNo::Yes, e.space = space;
    e.count = kCount, e.lifetime = 2.0f, e.lifetimeRandom = 0.0f, e.gravity = Curve(0.0f), e.drag = Curve(0.0f);
    e.size = Curve{{0.0f, 0.1f}, {1.0f, 0.5f}};
    if (!readGraph(e.graph, graph)) ++g_failed, std::printf("FAIL a line of this graph is wrong:\n%s\n", graph.c_str());
    return fx;
}

// Born in a pattern by their number, so that both have the same ones
const char* const kBirth = "node 1 birth 0 0\nnode 2 number 0 0\nnode 3 formula 0 0\nset 3 text vec(a % 8 - 3.47, floor(a / 8) * 0.5 + 0.11, a * 0.05 - 1.013)\nlink 2.number 3.a\nlink 3.result 1.position\n"
                           "node 4 formula 0 0\nset 4 text vec(0.5, a * 0.1 - 2, 1)\nlink 2.number 4.a\nlink 4.result 1.velocity\nlink 2.number 1.a\n";
const Vec3 kPlace{3, 1, -2};
const Quat kTurned{0.0f, 0.38268343f, 0.0f, 0.92387953f};

// Every output of every node, with inputs that differ by particle, kept in the particles' memory
void nodes(Card& card, mkrhi::Buffer state) {
    for (const GraphKind& kind : graphKinds())
        for (const GraphPin& pin : kind.out) {
            std::string text = std::string(kBirth) + "node 10 step 0 0\nnode 11 " + kind.key + " 0 0\nnode 12 split 0 0\nlink 11." + pin.name + " 12.vector\nlink 12.x 10.b\nlink 12.y 10.c\nlink 12.z 10.d\nnode 13 position 0 0\nnode 14 memory 0 0\n";
            if (kind.own == GraphOwn::Param) text += "set 11 text power\n";
            if (kind.own == GraphOwn::Formula) text += "set 11 text a * 2 + sin(b.x) ^ 2 - c\n";
            if (kind.own == GraphOwn::Curve) text += "set 11 curve 0 0, 0.3 2 smooth, 1 -1\n";
            if (kind.own == GraphOwn::Gradient) text += "set 11 gradient 0 #FF0000, 0.5 #00FF0080, 1 #0000FF00\n";
            // The first input from where the particle is, the second from its number in the play
            if (!kind.in.empty() && std::string(kind.key) != "curve" && std::string(kind.key) != "gradient") text += std::string("link 13.position 11.") + kind.in[0].name + "\n";
            if (kind.in.size() > 1) text += std::string("node 15 multiply 0 0\nset 15 b 0.07\nlink 14.a 15.a\nlink 15.result 11.") + kind.in[1].name + "\n";
            const Effect fx = effectOf(text, Space::World);
            std::vector<GraphProblem> problems;
            const Program program = compile(fx.emitters[0].graph, fx.params, &problems);
            if (!problems.empty()) {
                ++g_failed, std::printf("FAIL %s.%s: %s\n", kind.key, pin.name, problems[0].message.c_str());
                continue;
            }
            Simulation sim;
            sim.gpu = true;
            sim.play(sim.add(fx), kPlace, kTurned);
            std::vector<GpuEmitter> out;
            sim.takeGpu(out);
            if (out.size() != 1) {
                ++g_failed, std::printf("FAIL %s.%s: not on the graphics card\n", kind.key, pin.name);
                continue;
            }
            const std::vector<One> before = card.step(state, out[0], true);
            sim.step(0.125f);
            out.clear();
            sim.takeGpu(out);
            const std::vector<One> after = card.step(state, out[0], false);
            if (before.empty() || after.empty()) {
                ++g_failed, std::printf("FAIL nothing read back\n");
                return;
            }
            // The same step here, from what the graphics card had before it
            const std::vector<Vec4> constants = constantsOf(program, fx.params, {kPlace, {}, kTurned, out[0].time});
            Machine m(program, constants);
            const Quat back{-kTurned.x, -kTurned.y, -kTurned.z, kTurned.w};
            for (uint32_t i = 0; i < kCount; ++i) {
                const One& p = before[i];
                m.seed[i] = p.random;
                const float age = p.age + 0.125f;
                m.set(GraphInput::Position, i, rotate(back, {p.position.x - kPlace.x, p.position.y - kPlace.y, p.position.z - kPlace.z})), m.set(GraphInput::Velocity, i, rotate(back, p.velocity));
                m.set(GraphInput::Age, i, age), m.set(GraphInput::Life, i, age / p.lifetime), m.set(GraphInput::Lifetime, i, p.lifetime), m.set(GraphInput::Number, i, p.number), m.set(GraphInput::Step, i, 0.125f);
                for (int k = 0; k < 4; ++k) m.set(static_cast<GraphInput>(static_cast<int>(GraphInput::MemoryA) + k), i, p.memory[k]);
                m.set(GraphInput::Size, i, 0.1f + 0.4f * p.age / p.lifetime), m.set(GraphInput::Color, i, Vec3{1, 1, 1}), m.set(GraphInput::Alpha, i, 1.0f);
                if (p.number != static_cast<float>(i)) ++g_failed;
            }
            const bool fields = std::string(kind.key) == "settings" && pin.name != std::string("size");
            m.run(GraphPhase::Step, kCount);
            for (uint32_t i = 0; i < kCount && !fields; ++i)
                same(std::string(kind.key) + "." + pin.name + " of particle " + std::to_string(i), {after[i].memory[1], after[i].memory[2], after[i].memory[3]},
                     {m.get(GraphOutput::MemoryB, i), m.get(GraphOutput::MemoryC, i), m.get(GraphOutput::MemoryD, i)});
        }
}

// A whole effect for a second, in both spaces, in an effect that stands turned somewhere
void effect(Card& card, mkrhi::Buffer state, const char* name, const std::string& graph, float by = 5e-3f) {
    for (const Space space : {Space::World, Space::Local}) {
        Effect fx = effectOf(std::string(kBirth) + graph, space);
        Simulation there, here;
        there.gpu = true;
        there.play(there.add(fx), kPlace, kTurned);
        here.play(here.add(fx), kPlace, kTurned);
        std::vector<GpuEmitter> out;
        there.takeGpu(out);
        std::vector<One> got = card.step(state, out.at(0), true);
        for (int i = 0; i < 30; ++i) {
            there.step(1.0f / 30.0f), here.step(1.0f / 30.0f);
            out.clear();
            there.takeGpu(out);
            got = card.step(state, out.at(0), false);
        }
        const auto find = [&](uint32_t number) -> const Particle* {
            for (const Particle& p : here.particles())
                if (p.number == number) return &p;
            return nullptr;
        };
        std::vector<Drawn> drawn;
        here.draw(drawn);
        for (uint32_t i = 0; i < kCount; ++i) {
            const std::string what = std::string(name) + (space == Space::Local ? " (local)" : " (world)") + " of particle " + std::to_string(i);
            const Particle* const p = find(i);
            const bool alive = got[i].age < got[i].lifetime;
            if (alive != (p != nullptr)) {
                if (++g_failed <= 40) std::printf("FAIL %s: lives only on one side\n", what.c_str());
                continue;
            }
            if (!p) continue;
            same(what + " position", got[i].position, p->position, by), same(what + " velocity", got[i].velocity, p->velocity, by), same(what + " memory", got[i].memory[1], p->memory[1], by);
            if (!out[0].graphLook) continue;
            const Drawn& d = drawn[static_cast<size_t>(p - here.particles().data())];
            same(what + " size", got[i].size, d.size, by);
            same(what + " angle", got[i].graphRotation, d.rotation, by);
            for (uint32_t k = 0; k < 4; ++k) same(what + " color", static_cast<float>((got[i].color >> (k * 8)) & 0xFFu), static_cast<float>((d.color.value >> (k * 8)) & 0xFFu), 0.02f);
        }
    }
}

} // namespace

int main() {
    Card card;
    if (!card.open()) {
        std::printf("SKIP mkfx_gpu_graph_test: no graphics card (%s)\n", card.window ? card.device.initError().c_str() : SDL_GetError());
        return 0;
    }
    const mkrhi::Buffer state = card.device.createStorageBuffer(kCount * (kState + kGraphState));
    nodes(card, state);
    effect(card, state, "a force", "node 10 step 0 0\nnode 11 pull 0 0\nset 11 to 0 1 0\nset 11 strength 4\nlink 11.force 10.force\n");
    effect(card, state, "a swirl", "node 10 step 0 0\nnode 11 swirl 0 0\nset 11 strength 3\nlink 11.vector 10.force\n", 0.02f);
    effect(card, state, "a path", "node 10 step 0 0\nnode 11 age 0 0\nnode 12 sine 0 0\nlink 11.seconds 12.x\nnode 13 combine 0 0\nlink 12.cosine 13.x\nlink 12.sine 13.z\nnode 14 number 0 0\nlink 14.number 13.y\nlink 13.vector 10.position\n", 0.02f);
    effect(card, state, "a velocity", "node 10 step 0 0\nnode 11 velocity 0 0\nnode 12 rotate 0 0\nset 12 turns 0.02\nlink 11.velocity 12.vector\nlink 12.vector 10.velocity\n");
    effect(card, state, "memory and kill", "node 10 step 0 0\nnode 11 memory 0 0\nnode 12 add 0 0\nset 12 b 1\nlink 11.b 12.a\nlink 12.result 10.b\nnode 13 formula 0 0\nset 13 text b > a * 0.5 + 9 ? 1 : 0\nlink 11.a 13.a\nlink 11.b 13.b\nlink 13.result 10.kill\n");
    effect(card, state, "a look", "node 10 look 0 0\nnode 11 settings 0 0\nnode 12 formula 0 0\nset 12 text a * (1 + sin(number + age * 9) * 0.5)\nlink 11.size 12.a\nlink 12.result 10.size\nnode 13 gradient 0 0\nset 13 gradient 0 #FF8000, 1 #2040FF20\nlink 13.color 10.color\nlink 13.alpha 10.alpha\nnode 14 value 0 0\nset 14 value 45\nlink 14.value 10.angle\n");
    card.device.waitIdle();
    card.device.destroyBuffer(state);
    card.device.shutdown();
    SDL_DestroyWindow(card.window);
    SDL_Quit();
    std::printf("mkfx_gpu_graph_test: %d numbers compared on %s, %d failed\n", g_compared, mkrhi::backendName(), g_failed);
    return g_failed ? 1 : 0;
}
