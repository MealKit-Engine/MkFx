// Node graphs (mkfx/Graph.h): their text, what every node gives, what they do to particles, and what is said about wrong ones.
// --bench: what a step and a draw cost, without a graph and with one
#include "mkfx/Effect.h"
#include "mkfx/Graph.h"
#include "mkfx/Sim.h"

#include "GraphStarts.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>

using namespace mkfx;

namespace {

int g_failed = 0;
#define CHECK(x)                                                                 \
    do {                                                                         \
        if (!(x)) {                                                              \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #x);             \
            ++g_failed;                                                          \
        }                                                                        \
    } while (0)

bool near(float a, float b, float by = 1e-4f) { return std::fabs(a - b) <= by; }
bool near(Vec3 a, Vec3 b, float by = 1e-4f) { return near(a.x, b.x, by) && near(a.y, b.y, by) && near(a.z, b.z, by); }

Graph graphOf(const std::string& lines) {
    Graph g;
    CHECK(readGraph(g, lines));
    return g;
}

constexpr uint32_t kParticles = 64;
// What a graph's Every step gives for particle i: at (i, 2, -3), moving (0, i, 1), i/100 s of 2 s old, number i, memory 1 2 3 4, size 0.5, color 0.2 0.4 0.6, alpha 0.8
Vec3 given(const Graph& graph, GraphOutput what, uint32_t i, const std::vector<Param>& params = {}) {
    std::vector<GraphProblem> problems;
    const Program program = compile(graph, params, &problems);
    for (const GraphProblem& p : problems) std::printf("node %d: %s\n", p.node, p.message.c_str());
    CHECK(problems.empty() && program.has(GraphPhase::Step));
    const std::vector<Vec4> constants = constantsOf(program, params, {{10, 20, 30}, {1, 0, 0}, {0.0f, 0.70710678f, 0.0f, 0.70710678f}, 3.0f});
    Machine m(program, constants);
    for (uint32_t k = 0; k < kParticles; ++k) {
        const float f = static_cast<float>(k);
        m.seed[k] = k * 7919u;
        m.set(GraphInput::Position, k, Vec3{f, 2, -3}), m.set(GraphInput::Velocity, k, Vec3{0, f, 1});
        m.set(GraphInput::Age, k, f * 0.01f), m.set(GraphInput::Life, k, f * 0.005f), m.set(GraphInput::Lifetime, k, 2.0f), m.set(GraphInput::Number, k, f), m.set(GraphInput::Step, k, 0.25f);
        for (int j = 0; j < 4; ++j) m.set(static_cast<GraphInput>(static_cast<int>(GraphInput::MemoryA) + j), k, static_cast<float>(j + 1));
        m.set(GraphInput::Size, k, 0.5f), m.set(GraphInput::Color, k, Vec3{0.2f, 0.4f, 0.6f}), m.set(GraphInput::Alpha, k, 0.8f);
    }
    m.run(GraphPhase::Step, kParticles);
    return m.get3(what, i);
}

// A formula as a force, for particle 10
Vec3 formula(const std::string& text, const std::vector<Param>& params = {}) {
    Graph g = graphOf("node 1 step 0 0\nnode 2 formula 0 0\nset 2 a 3\nset 2 b 1 2 3\nlink 2.result 1.force\n");
    findNode(g, 2)->text = text;
    return given(g, GraphOutput::Force, 10, params);
}

// One output of a node with these lines for node 2
Vec3 node(const std::string& kind, const std::string& out, const std::string& set = {}, uint32_t i = 10, const std::vector<Param>& params = {}) {
    return given(graphOf("node 1 step 0 0\nnode 2 " + kind + " 0 0\n" + set + "link 2." + out + " 1.force\n"), GraphOutput::Force, i, params);
}
std::string sets(std::initializer_list<const char*> values) {
    std::string out;
    for (const char* v : values) out += std::string("set 2 ") + v + "\n";
    return out;
}

void nodes() {
    const auto all = [](float v) { return Vec3{v, v, v}; };
    CHECK(near(node("position", "position"), {10, 2, -3}) && near(node("position", "world"), {10 - 3, 22, 30 - 10}, 1e-3f)); // a quarter turn about y: x goes to -z, z to x
    CHECK(near(node("velocity", "velocity"), {0, 10, 1}) && near(node("velocity", "speed"), all(std::sqrt(101.0f)), 1e-3f));
    CHECK(near(node("age", "life"), all(0.05f)) && near(node("age", "seconds"), all(0.1f)) && near(node("age", "lifetime"), all(2.0f)));
    CHECK(near(node("number", "number"), all(10.0f)) && near(node("memory", "c"), all(3.0f)));
    CHECK(near(node("settings", "size"), all(0.5f)) && near(node("settings", "color"), {0.2f, 0.4f, 0.6f}) && near(node("settings", "alpha"), all(0.8f)));
    CHECK(near(node("effect", "place"), {10, 20, 30}) && near(node("effect", "velocity"), {0, 0, 1}) && near(node("effect", "seconds"), all(3.0f)) && near(node("effect", "step"), all(0.25f)));
    const std::vector<Param> params = {{"power", false, 2.5f, 0, 0, {}}, {"tone", true, 1, 0, 0, Color::rgb(255, 0, 51, 102)}};
    CHECK(near(node("param", "value", "set 2 text power\n", 0, params), all(2.5f)) && near(node("param", "value", "set 2 text tone\n", 0, params), {1, 0, 0.2f}) && near(node("param", "alpha", "set 2 text tone\n", 0, params), all(0.4f)));
    CHECK(near(node("value", "value", "set 2 value 7\n"), all(7.0f)) && near(node("vector", "vector", "set 2 value 1 2 3\n"), {1, 2, 3}) && near(node("color", "color", "set 2 value #FF0033\n"), {1, 0, 0.2f}));
    CHECK(near(node("curve", "value", sets({"curve 0 0, 1 2"})), all(0.1f)) && near(node("curve", "value", sets({"curve 0 0, 1 2", "x 0.75"})), all(0.1f))); // typed, but it reads the life
    CHECK(near(node("gradient", "color", sets({"gradient 0 #000000, 1 #FFFFFF00"}), 0), all(0.0f)) && near(node("gradient", "alpha", sets({"gradient 0 #000000, 1 #FFFFFF00"})), all(0.95f), 3e-3f));
    CHECK(near(node("add", "result", sets({"a 1 2 3", "b 1"})), {2, 3, 4}) && near(node("subtract", "result", sets({"a 1 2 3", "b 1"})), {0, 1, 2}));
    CHECK(near(node("multiply", "result", sets({"a 1 2 3", "b 2"})), {2, 4, 6}) && near(node("divide", "result", sets({"a 1 2 3", "b 2 0 2"})), {0.5f, 0, 1.5f}));
    CHECK(near(node("mix", "result", sets({"a 2", "b 4", "t 0.25"})), all(2.5f)) && near(node("remap", "result", sets({"x 15", "fromLow 10", "fromHigh 20", "toLow 1", "toHigh 3"})), all(2.0f)));
    CHECK(near(node("remap", "result", sets({"x 95", "fromLow 10", "fromHigh 20", "toLow 1", "toHigh 3"})), all(3.0f)));
    CHECK(near(node("min", "result", sets({"a 1 5 3", "b 2"})), {1, 2, 2}) && near(node("max", "result", sets({"a 1 5 3", "b 2"})), {2, 5, 3}) && near(node("clamp", "result", sets({"x -1 0.5 9"})), {0, 0.5f, 1}));
    CHECK(near(node("power", "result", sets({"a 3 -1 2"})), {9, 0, 4}) && near(node("abs", "result", sets({"a -3 1 0"})), {3, 1, 0}) && near(node("floor", "result", sets({"a -0.5 1.5 2"})), {-1, 1, 2}));
    CHECK(near(node("fraction", "result", sets({"a -0.25 1.5 2"})), {0.75f, 0.5f, 0}) && near(node("modulo", "result", sets({"a -1 7.5 2", "b 3"})), {2, 1.5f, 2}));
    CHECK(near(node("sine", "sine", sets({"x 0.25 0.5 1.75"})), {1, 0, -1}, 1e-3f) && near(node("sine", "cosine", sets({"x 0 0.5 1.25"})), {1, -1, 0}, 1e-3f));
    CHECK(near(node("smoothstep", "result", sets({"from 2", "to 4", "x 3"})), all(0.5f)) && near(node("smoothstep", "result", sets({"from 2", "to 2", "x 3"})), all(1.0f)));
    CHECK(near(node("if", "result", sets({"a 2", "b 1", "above 1 2 3", "else 9"})), {1, 2, 3}) && near(node("if", "result", sets({"a 1", "b 1", "above 1 2 3", "else 9"})), all(9.0f)));
    CHECK(near(node("split", "y", sets({"vector 1 2 3"})), all(2.0f)) && near(node("combine", "vector", sets({"x 1", "y 2", "z 3"})), {1, 2, 3}));
    CHECK(near(node("length", "length", sets({"vector 3 0 4"})), all(5.0f)) && near(node("length", "direction", sets({"vector 3 0 4"})), {0.6f, 0, 0.8f}) && near(node("length", "direction"), all(0.0f)));
    CHECK(near(node("dot", "result", sets({"a 1 2 3", "b 4 5 6"})), all(32.0f)) && near(node("cross", "result", sets({"a 1 0 0", "b 0 1 0"})), {0, 0, 1}));
    CHECK(near(node("pull", "force", sets({"to 10 2 7", "strength 3"})), {0, 0, 3}) && near(node("pull", "distance", sets({"to 10 2 7"})), all(10.0f)));
    CHECK(near(node("axis", "outward", sets({"center 10 0 0"})), {0, 0, -1}) && near(node("axis", "around", sets({"center 10 0 0"})), {-1, 0, 0}) && near(node("axis", "distance", sets({"center 10 0 0"})), all(3.0f)) && near(node("axis", "height", sets({"center 10 0 0"})), all(2.0f)));
    CHECK(near(node("rotate", "vector", sets({"vector 1 0 0", "turns 0.25"})), {0, 0, -1}) && near(node("fromworld", "vector", sets({"vector 1 0 0"})), {0, 0, 1}));
    // Random: between its ends, another one per node and per particle, and the same when asked again
    float mean = 0.0f;
    for (uint32_t i = 0; i < kParticles; ++i) {
        const Vec3 v = node("random", "vector", sets({"low 2", "high 4"}), i), d = node("random", "direction", {}, i);
        CHECK(v.x >= 2 && v.x <= 4 && v.x != v.y && near(d.x * d.x + d.y * d.y + d.z * d.z, 1.0f, 1e-3f));
        mean += node("random", "value", {}, i).x / kParticles;
    }
    CHECK(near(mean, 0.5f, 0.12f) && node("random", "value", {}, 3) == node("random", "value", {}, 3) && !(node("random", "value", {}, 3) == node("random", "value", {}, 4)));
    const Graph two = graphOf("node 1 step 0 0\nnode 2 random 0 0\nnode 3 random 0 0\nnode 4 subtract 0 0\nlink 2.value 4.a\nlink 3.value 4.b\nlink 4.result 1.force\n");
    CHECK(!near(given(two, GraphOutput::Force, 5).x, 0.0f, 1e-6f));
    // Noise goes on smoothly, and a swirl is what its slopes give
    const auto noise = [&](const char* out, float x) { return node("noise", out, sets({("at " + std::to_string(x) + " 0.3 0.6").c_str(), "drift 0"}) + "node 3 vector 0 0\nset 3 value " + std::to_string(x) + " 0.3 0.6\nlink 3.vector 2.at\n"); };
    for (float x = -1.0f; x < 1.0f; x += 0.1f) CHECK(std::fabs(noise("value", x).x) <= 1.0f && near(noise("vector", x), noise("vector", x + 0.01f), 0.08f));
    const auto swirl = [&](const char* more) { return node("swirl", "vector", std::string("set 2 drift 0\n") + more); };
    CHECK(!near(swirl("set 2 size 0.7\n"), all(0.0f), 1e-3f));
    for (const GraphKind& k : graphKinds()) { // every node and every output runs
        for (const GraphPin& p : k.out) {
            const Vec3 v = node(k.key, p.name, k.own == GraphOwn::Param ? "set 2 text power\n" : "", 10, params);
            CHECK(std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z));
        }
        CHECK(k.tooltip[0] && k.label[0]);
    }
}

void formulas() {
    const auto all = [](float v) { return Vec3{v, v, v}; };
    CHECK(near(formula("a + b * 2"), {5, 7, 9}) && near(formula("(a + b) * 2"), {8, 10, 12}) && near(formula("-a ^ 2"), all(-9.0f)) && near(formula("7 % 4 - .5"), all(2.5f)));
    CHECK(near(formula("a > 2 ? b : 0"), {1, 2, 3}) && near(formula("a < 2 ? b : b.z"), all(3.0f)) && near(formula("vec(1, a, b.y)"), {1, 3, 2}));
    CHECK(near(formula("sin(pi / 2) + cos(0) + sqrt(16) + abs(-1)"), all(7.0f), 1e-3f) && near(formula("clamp(9, 0, a) + min(1, 2) + max(1, 2)"), all(6.0f)));
    CHECK(near(formula("life + age + lifetime + number + position.y + velocity.z + time"), all(0.05f + 0.1f + 2 + 10 + 2 + 1 + 3), 1e-3f));
    CHECK(near(formula("power * 2", {{"power", false, 4.0f, 0, 0, {}}}), all(8.0f)) && near(formula("length(vec(3, 0, 4)) + dot(b, b)"), all(19.0f)));
    for (const char* bad : {"", "a +", "a b", "(a", "foo", "foo(1)", "sin(1, 2)", "a.w", "a ? 1", "1 $ 2", "clamp(1,2,3,4,5,6)"}) {
        Graph g = graphOf("node 1 step 0 0\nnode 2 formula 0 0\nlink 2.result 1.force\n");
        findNode(g, 2)->text = bad;
        std::vector<GraphProblem> problems;
        compile(g, {}, &problems);
        CHECK(problems.size() == 1 && problems[0].node == 2);
    }
    Graph deep = graphOf("node 1 step 0 0\nnode 2 formula 0 0\nlink 2.result 1.force\n");
    std::vector<GraphProblem> problems;
    findNode(deep, 2)->text = std::string(100000, '(');
    compile(deep, {}, &problems);
    CHECK(problems.size() == 1);
}

void text() {
    const std::string lines = "node 1 step 400 0\nnode 2 swirl 100.5 -20\nset 2 size 0.5\nnode 3 curve 0 0\nset 3 curve 0 0, 0.5 1 smooth, 1 0\nnode 7 note 5 5\nset 7 text two\\nlines \\\\ here\nlink 2.vector 1.force\nlink 3.value 2.strength\n";
    const Graph g = graphOf(lines);
    CHECK(writeGraph(g) == lines && findNode(g, 7)->text == "two\nlines \\ here" && g.links.size() == 2);
    Effect fx;
    fx.emitters[0].graph = g;
    fx.emitters[0].count = 3;
    const std::string file = write(fx);
    CHECK(file.find("  graph\n    node 1 step 400 0\n") != std::string::npos);
    Effect back;
    std::vector<Problem> problems, range;
    CHECK(parse(file, back, &problems, &range) && problems.empty() && range.empty() && back == fx);
    // An effect that starts from this one has its graph, can have another one, or none
    const FindBase base = [&](const std::string&, std::string& t) { return t = file, true; };
    Effect from;
    CHECK(parse("@format effect 2\nbase x\nemitter main\n  count 9\n", from, &problems, nullptr, base) && from.emitters[0].graph == g);
    CHECK(write(from, &back).find("graph") == std::string::npos);
    CHECK(parse("@format effect 2\nbase x\nemitter main\n  graph none\n", from, &problems, nullptr, base) && from.emitters[0].graph.empty() && problems.empty());
    CHECK(write(from, &back).find("  graph none\n") != std::string::npos);
    CHECK(parse("@format effect 2\nbase x\nemitter main\n  graph\n    node 4 look 0 0\n  count 2\n", from, &problems, nullptr, base) && from.emitters[0].graph.nodes.size() == 1 && from.emitters[0].count == 2);
    // Wrong lines are said and left out
    for (const char* bad : {"node 1 nothing 0 0", "node 0 add 0 0", "node 9 add 0", "set 9 a 1", "link 1.a 2.b", "node 1 add 0 0\n    node 1 add 0 0", "node 1 add 0 0\n    set 1 q 1", "node 1 add 0 0\n    set 1 a x",
                            "node 1 add 0 0\n    link 1.result 1.a", "node 1 look 0 0\n    node 2 look 0 0", "node 1 add nan 0", "node 1 add 0 0\n    set 1 a inf"}) {
        problems.clear();
        CHECK(parse("@format effect 2\nemitter a\n  graph\n    " + std::string(bad) + "\n", back, &problems) && problems.size() == 1);
    }
    // A graph that can't do what it says
    range.clear();
    CHECK(parse("@format effect 2\nemitter a\n  graph\n    node 1 look 0 0\n    node 2 param 0 0\n    set 2 text nobody\n    link 2.value 1.size\n", back, nullptr, &range) && range.size() == 1 && range[0].message.find("nobody") != std::string::npos);
    // Copy and paste: new numbers, links among them, not a second result
    Graph to = g;
    const std::vector<int> added = pasteNodes(to, copyNodes(g, {1, 2, 3}), 10, 20);
    CHECK(added.size() == 2 && to.nodes.size() == 6 && to.links.size() == 3 && findNode(to, added[0])->x == 110.5f && findNode(to, added[0])->in == findNode(g, 2)->in);
    CHECK(pasteNodes(to, "hello", 0, 0).empty() && copyNodes(g, {}).empty());
    // Emitters take the parameters of their graphs along
    Effect withParam;
    withParam.params = {{"power", false, 2, 0, 0, {}}, {"other", false, 2, 0, 0, {}}};
    withParam.emitters[0].graph = graphOf("node 1 param 0 0\nset 1 text power\n");
    Effect target;
    CHECK(pasteEmitters(target, copyEmitters(withParam, {0}), 1) == 1 && target.params.size() == 1 && target.emitters[1].graph == withParam.emitters[0].graph);
}

Effect effectWith(const std::string& graph, uint32_t count = 200) {
    Effect fx;
    Emitter& e = fx.emitters[0];
    e.count = count, e.lifetime = 2.0f, e.lifetimeRandom = 0.0f, e.gravity = Curve(0.0f), e.drag = Curve(0.0f);
    e.graph = graphOf(graph);
    return fx;
}
std::vector<Drawn> played(const Effect& fx, int steps, float dt, Vec3 at = {}, Quat turn = {}, Simulation* keep = nullptr) {
    Simulation own, &sim = keep ? *keep : own;
    const uint32_t index = sim.add(fx);
    sim.play(index, at, turn);
    for (int i = 0; i < steps; ++i) sim.step(dt);
    std::vector<Drawn> out;
    sim.draw(out);
    return out;
}

void particles() {
    const float dt = 1.0f / 60.0f;
    const Quat quarter{0.0f, 0.70710678f, 0.0f, 0.70710678f};
    // A graph with nothing connected changes nothing at all: not even what the particles are by chance, for an emitter that has random values anyway
    Effect plain = effectWith("");
    plain.emitters[0].spin = Curve{{0.0f, 1.0f}};
    plain.emitters[0].spin.to = {{0.0f, 2.0f}};
    Effect idle = plain;
    idle.emitters[0].graph = graphOf("node 1 step 0 0\nnode 2 look 0 0\n");
    const std::vector<Drawn> a = played(plain, 30, dt), b = played(idle, 30, dt);
    CHECK(a.size() == 200 && b.size() == 200);
    for (size_t i = 0; i < a.size(); ++i) CHECK(a[i].position == b[i].position && a[i].size == b[i].size && a[i].rotation == b[i].rotation);

    // A force: the same as gravity the other way. More particles than one batch
    Effect lifted = effectWith("node 1 step 0 0\nnode 2 vector 0 0\nset 2 value 0 3 0\nlink 2.vector 1.force\n");
    Effect up = effectWith("");
    up.emitters[0].gravity = Curve(-3.0f);
    lifted.emitters[0].size = up.emitters[0].size = Curve(0.1f);
    const std::vector<Drawn> c = played(lifted, 60, dt), d = played(up, 60, dt);
    float sum[2] = {};
    for (const Drawn& p : c) sum[0] += p.position.y / 200;
    for (const Drawn& p : d) sum[1] += p.position.y / 200;
    CHECK(c.size() == 200 && near(sum[0], sum[1], 0.25f)); // other random numbers: the mean

    // At birth in rows, by number; they stay there
    const std::string row = "node 1 birth 0 0\nnode 2 number 0 0\nnode 3 combine 0 0\nlink 2.number 3.x\nlink 3.vector 1.position\nnode 4 vector 0 0\nset 4 value 0 0 1\nlink 4.vector 1.velocity\n";
    for (const Space space : {Space::World, Space::Local}) {
        Effect fx = effectWith(row);
        fx.emitters[0].space = space;
        const std::vector<Drawn> out = played(fx, 60, dt, {5, 0, 0}, quarter); // x goes to -z, z to x
        CHECK(out.size() == 200);
        for (size_t i = 0; i < out.size(); ++i) CHECK(near(out[i].position, {6.0f, 0.0f, -static_cast<float>(i)}, 2e-3f));
    }
    // A circle as a path: on it whatever the frame rate, and for both spaces. The velocity follows
    const std::string circle = "node 1 step 0 0\nnode 2 age 0 0\nnode 3 sine 0 0\nlink 2.seconds 3.x\nnode 4 combine 0 0\nlink 3.cosine 4.x\nlink 3.sine 4.z\nlink 4.vector 1.position\n";
    for (const Space space : {Space::World, Space::Local})
        for (const int rate : {30, 144}) {
            Effect fx = effectWith(circle, 3);
            fx.emitters[0].space = space, fx.emitters[0].draw = Draw::Stretched;
            const std::vector<Drawn> out = played(fx, rate, 1.0f / static_cast<float>(rate), {5, 1, 0}, quarter); // after a whole turn: at x 1 of the effect
            CHECK(out.size() == 3 && near(out[0].position, {5.0f, 1.0f, -1.0f}, 2e-3f) && std::fabs(out[0].axis.x) > 10.0f * std::fabs(out[0].axis.y));
        }
    // Memory counts steps, kill ends a particle, and its death plays another emitter
    Effect dying = effectWith("node 1 step 0 0\nnode 2 memory 0 0\nnode 3 add 0 0\nset 3 b 1\nlink 2.a 3.a\nlink 3.result 1.a\nnode 4 formula 0 0\nset 4 text a > 9 ? 1 : 0\nlink 2.a 4.a\nlink 4.result 1.kill\n", 100);
    dying.emitters.resize(2);
    dying.emitters[1].name = "after", dying.emitters[1].from = "main", dying.emitters[1].count = 2;
    Simulation sim;
    played(dying, 10, dt, {}, {}, &sim);
    CHECK(sim.particles().size() == 100 && sim.particles()[0].memory[0] == 10.0f);
    sim.step(dt);
    CHECK(sim.particles().size() == 200 && sim.particles()[0].emitter == 1);
    // Lifetime at birth: never longer than the setting
    Effect life = effectWith("node 1 birth 0 0\nnode 2 random 0 0\nset 2 high 9\nlink 2.value 1.lifetime\n");
    Simulation lives;
    played(life, 0, dt, {}, {}, &lives);
    for (const Particle& p : lives.particles()) CHECK(p.lifetime >= 0.01f && p.lifetime <= 2.0f);
    // The look: size, color, alpha and angle, also for a light; nothing where the numbers are none
    Effect look = effectWith("node 1 look 0 0\nnode 2 settings 0 0\nnode 3 multiply 0 0\nset 3 b 3\nlink 2.size 3.a\nlink 3.result 1.size\nnode 4 color 0 0\nset 4 value #FF0033\nlink 4.color 1.color\nnode 5 value 0 0\nset 5 value 0.4\nlink 5.value 1.alpha\nnode 6 value 0 0\nset 6 value 90\nlink 6.value 1.angle\n", 1);
    look.emitters[0].size = Curve(0.2f), look.emitters[0].light = 1.0f;
    Simulation looks;
    const std::vector<Drawn> shown = played(look, 6, dt, {}, {}, &looks);
    CHECK(shown.size() == 1 && near(shown[0].size, 0.6f) && shown[0].color == Color::rgb(255, 0, 51, 102) && near(shown[0].rotation, 1.5707963f, 1e-3f));
    std::vector<Light> lights;
    looks.lights(lights, 4);
    CHECK(lights.size() == 1 && near(lights[0].strength, 0.4f));
    // A parameter that the game sets while it plays
    Effect param = effectWith("node 1 look 0 0\nnode 2 param 0 0\nset 2 text big\nlink 2.value 1.size\n", 1);
    param.params = {{"big", false, 0.5f, 0, 0, {}}};
    Simulation set;
    const uint32_t index = set.add(param);
    const Handle h = set.play(index, {});
    std::vector<Drawn> out;
    set.draw(out);
    CHECK(out.size() == 1 && out[0].size == 0.5f && set.setParam(h, "big", 2.0f));
    out.clear();
    set.draw(out);
    CHECK(out[0].size == 2.0f);
    // An edit while it plays, to none and back
    Effect none = param;
    none.emitters[0].graph = {};
    set.set(index, none);
    set.step(dt);
    set.set(index, param);
    set.step(dt);
    CHECK(set.particles().size() == 1);
    // For the graphics card: the same program, and births counted there
    Effect card = effectWith(circle);
    card.emitters[0].gpu = YesNo::Yes;
    Simulation there;
    there.gpu = true;
    there.play(there.add(card), {});
    std::vector<GpuEmitter> emitters;
    there.takeGpu(emitters);
    CHECK(emitters.size() == 1 && emitters[0].births == 200 && !emitters[0].graph.empty() && !emitters[0].graphLook && there.particles().empty());
}

// Those MkFx offers: nothing in them is wrong, and each does something
void starts() {
    for (const tool::GraphStart& s : tool::graphStarts()) {
        Graph g;
        std::vector<GraphProblem> problems;
        CHECK(readGraph(g, s.graph));
        const Program program = compile(g, {}, &problems);
        CHECK(problems.empty() && !program.empty());
        for (const GraphProblem& p : problems) std::printf("%s, node %d: %s\n", s.name, p.node, p.message.c_str());
        const std::vector<Drawn> with = played(effectWith(s.graph), 20, 1.0f / 30.0f), without = played(effectWith(""), 20, 1.0f / 30.0f);
        bool same = with.size() == without.size();
        for (size_t i = 0; same && i < with.size(); ++i) same = with[i].position == without[i].position && with[i].color == without[i].color;
        CHECK(!same);
    }
}

void limits() {
    // Too long: it says so, and the particles do as without a graph
    Graph g = graphOf("node 1 step 0 0\nnode 2 number 0 0\n");
    findNode(g, 1);
    int last = 2;
    for (int i = 0; i < 250; ++i) {
        const int id = addNode(g, "formula", 0, 0);
        findNode(g, id)->text = "(a + 1.5) * 1.25";
        CHECK(connect(g, {last, 0, id, 0}));
        last = id;
    }
    connect(g, {last, 0, 1, 0});
    std::vector<GraphProblem> problems;
    CHECK(compile(g, {}, &problems).empty() && problems.size() == 1);
    Effect fx = effectWith("");
    fx.emitters[0].graph = g;
    CHECK(played(fx, 10, 0.01f).size() == 200);
    while (addNode(g, "add", 0, 0)) {}
    CHECK(g.nodes.size() == kMaxGraphNodes);
    // Values that overflow never reach a particle
    Effect wild = effectWith("node 1 step 0 0\nnode 2 formula 0 0\nset 2 text (1e30 * 1e30) * vec(1, -1, 0)\nlink 2.result 1.force\nlink 2.result 1.position\nlink 2.result 1.a\nnode 3 look 0 0\nlink 2.result 3.size\n");
    for (const Drawn& d : played(wild, 10, 0.01f)) CHECK(std::isfinite(d.position.x) && std::isfinite(d.size) && std::fabs(d.position.x) < 100.0f);
}

// The numbers of the operations, inputs and outputs stand a second time in the shader that runs them
void shader() {
    std::ifstream in(MKFX_GRAPH_SHADER, std::ios::binary);
    std::stringstream s;
    s << in.rdbuf();
    const std::string file = s.str();
    const auto has = [&](const std::string& name, uint32_t value) { return file.find(name + " = " + std::to_string(value) + "u") != std::string::npos; };
    CHECK(has("kOpCount", static_cast<uint32_t>(GraphOp::Count)) && has("kOpSwirl", static_cast<uint32_t>(GraphOp::Swirl)) && has("kOpGradientAlpha", static_cast<uint32_t>(GraphOp::GradientAlpha)) && has("kOpChoose", static_cast<uint32_t>(GraphOp::Choose)) && has("kOpRandom", static_cast<uint32_t>(GraphOp::Random)));
    CHECK(has("kInStep", static_cast<uint32_t>(GraphInput::Step)) && has("kInSize", static_cast<uint32_t>(GraphInput::Size)) && has("kOutKill", static_cast<uint32_t>(GraphOutput::Kill)) && has("kOutAlpha", static_cast<uint32_t>(GraphOutput::Alpha)) && has("kGraphRegisters", kGraphRegisters));
}

void bench() {
    const auto run = [](const char* name, const std::string& graph) {
        Effect fx = effectWith("", 16000);
        fx.emitters[0].lifetime = 100.0f;
        if (!graph.empty()) fx.emitters[0].graph = graphOf(graph);
        Simulation sim;
        sim.play(sim.add(fx), {});
        double step = 1e9, draw = 1e9;
        std::vector<Drawn> out;
        for (int i = 0; i < 200; ++i) {
            const auto t0 = std::chrono::steady_clock::now();
            sim.step(0.001f);
            const auto t1 = std::chrono::steady_clock::now();
            out.clear();
            sim.draw(out);
            const auto t2 = std::chrono::steady_clock::now();
            step = std::min(step, std::chrono::duration<double, std::milli>(t1 - t0).count()), draw = std::min(draw, std::chrono::duration<double, std::milli>(t2 - t1).count());
        }
        std::printf("%-28s step %.3f ms, draw %.3f ms (16000 particles)\n", name, step, draw);
    };
    run("no graph", "");
    run("a constant force", "node 1 step 0 0\nnode 2 vector 0 0\nlink 2.vector 1.force\n");
    run("circle around an axis", "node 1 step 0 0\nnode 2 axis 0 0\nnode 3 formula 0 0\nset 3 text a * 4 - b * (c - 1) * 8\nlink 2.around 3.a\nlink 2.outward 3.b\nlink 2.distance 3.c\nlink 3.result 1.force\n");
    run("swirl", "node 1 step 0 0\nnode 2 swirl 0 0\nlink 2.vector 1.force\n");
    run("look", "node 1 look 0 0\nnode 2 settings 0 0\nnode 3 formula 0 0\nset 3 text a * (1 + 0.5 * sin(age * 20))\nlink 2.size 3.a\nlink 3.result 1.size\nnode 4 gradient 0 0\nlink 4.color 1.color\nlink 4.alpha 1.alpha\n");
}

} // namespace

int main(int argc, char** argv) {
    if (argc > 1 && std::string(argv[1]) == "--bench") return bench(), 0;
    nodes();
    formulas();
    text();
    particles();
    starts();
    limits();
    shader();
    std::printf(g_failed ? "mkfx_graph_tests: %d failed\n" : "mkfx_graph_tests: ok\n", g_failed);
    return g_failed ? 1 : 0;
}
