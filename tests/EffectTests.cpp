// mkfx: .fx text of both formats (tests/data holds format 1 files the engine wrote), curves, and the particle update.
#include "Doc.h"
#include "EditNames.h"
#include "Images.h"
#include "Library.h"
#include "Templates.h"
#include "Transform.h"
#include "Model.h"
#include "ProjectFiles.h"
#include "Reaction.h"
#include "mkfx/Effect.h"
#include "mkfx/Presets.h"
#include "mkfx/Sim.h"

#include <mkcontract/Files.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

namespace {

int g_failed = 0;
#define CHECK(x)                                                                 \
    do {                                                                         \
        if (!(x)) {                                                              \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #x);             \
            ++g_failed;                                                          \
        }                                                                        \
    } while (0)

std::string readData(const char* name) {
    std::ifstream in(std::string(MKFX_TEST_DATA) + "/" + name, std::ios::binary);
    std::stringstream s;
    s << in.rdbuf();
    return s.str();
}

// Format 1, as the engine wrote it, becomes one emitter with the same values
void oldFiles() {
    mkfx::Effect blast;
    std::vector<mkfx::Problem> problems;
    CHECK(mkfx::parse(readData("blast.fx"), blast, &problems) && problems.empty() && blast.emitters.size() == 1);
    const mkfx::Emitter& b = blast.emitters[0];
    CHECK(b.name == "main" && b.count == 60 && b.lifetime == 0.55f && b.gravity == mkfx::Curve(5.0f) && b.blend == mkfx::Blend::Add);
    CHECK(b.color == (mkfx::Gradient{{0.0f, mkfx::Color::rgb(0xFF, 0xE6, 0xA0)}, {1.0f, mkfx::Color::rgb(0xFF, 0x3C, 0x0A, 0)}}));
    CHECK(b.size == (mkfx::Curve{{0.0f, 0.5f}, {1.0f, 0.05f}}));
    CHECK(b.spin == mkfx::Curve(0.0f)); // not in the file (older than the field): the default

    mkfx::Effect leaves;
    CHECK(mkfx::parse(readData("leaves.fx"), leaves, &problems) && problems.empty());
    CHECK(leaves.emitters[0].spin == mkfx::Curve(1.2f) && leaves.emitters[0].blend == mkfx::Blend::Alpha);

    // Saved: format 2, only what differs from the default, and the same effect read back
    const std::string text = mkfx::write(blast);
    CHECK(text == std::string("# ") + mkfx::kHeader + "\n@format effect 2\n\nemitter main\n  count 60\n  lifetime 0.55\n  lifetimeRandom 0.4\n  radius 0.4\n  spread 1\n"
                      "  speed 11\n  speedRandom 0.6\n  gravity 5\n  drag 3\n  size 0 0.5, 1 0.05\n  color 0 #FFE6A0, 1 #FF3C0A00\n  softness 0.5\n");
    mkfx::Effect back;
    CHECK(mkfx::parse(text, back) && back == blast);
    mkfx::Effect defaults, empty;
    CHECK(mkfx::parse("", empty) && empty == defaults); // the defaults of both formats are the same
    CHECK(mkfx::parse(mkfx::write(defaults), back) && back == defaults);
    CHECK(mkfx::versionOf(text) == 2 && mkfx::versionOf("count 3\n") == 1 && mkfx::versionOf(readData("blast.fx")) == 1);

    // Keys between start and end
    std::vector<mkfx::Problem> p;
    CHECK(mkfx::parse("sizeStart 0.2\nsizeEnd 0\nsizeKeys 0.25 1  0.5 0.6\ncolorKeys 0.5 #FFFFFF\n", back, &p) && p.empty());
    CHECK(back.emitters[0].size == (mkfx::Curve{{0.0f, 0.2f}, {0.25f, 1.0f}, {0.5f, 0.6f}, {1.0f, 0.0f}}) && back.emitters[0].color.keys.size() == 3);
    CHECK(mkfx::parse("sizeStart 0.2\nsizeEnd 0.2\n", back) && back.emitters[0].size == mkfx::Curve(0.2f)); // one size: no curve
    for (const char* bad : {"0.5", "0 1", "1 1", "0.5 1 0.4 1", "0.5 x", "0.5 1 0.5 2"}) {
        p.clear();
        CHECK(mkfx::parse(std::string("sizeKeys ") + bad + "\n", back, &p) && p.size() == 1 && back == defaults);
    }
}

void comments() { // what somebody wrote in the file stays when a tool saves it
    mkfx::Effect fx, back;
    CHECK(mkfx::parse("# MealKit particle effect. Edit it in the editor's [Feedback] panel.\n# Water\n@format effect 1\ncount 3\n# droplets\nspeed 2\n", fx));
    CHECK(fx.comment == "# Water\n# droplets\n");
    const std::string text = std::string("# ") + mkfx::kHeader + "\n# Water\n@format effect 2\nparam a 1\n\n# the big ones\nemitter main\n  count 3\n\n# the small ones\n# (many)\nemitter small\n";
    CHECK(mkfx::parse(text, fx) && fx.comment == "# Water\n" && fx.emitters[1].comment == "# the small ones\n# (many)\n" && mkfx::write(fx) == text);
    CHECK(mkfx::parse(mkfx::write(fx), back) && back == fx);
}

void format2() {
    const std::string text = std::string("# ") + mkfx::kHeader + "\n@format effect 2\nparam power 1 0 3\nparam tint #FF8800\nparam plain 2\n"
                             "\nemitter sparks\n  count 40 * power\n  delay 0.25\n  gravity 4 | 9\n  size 0 0.1, 0.3 0.4 smooth, 0.6 0.4 hold, 1 0 | 0 0.2, 1 0.1 * power\n"
                             "  color 0 #FFFFFF in, 1 #FF501400 * tint\n\nemitter smoke\n  spin 0.5\n  blend alpha\n";
    mkfx::Effect fx;
    std::vector<mkfx::Problem> p, range;
    CHECK(mkfx::parse(text, fx, &p, &range) && p.empty() && range.empty());
    CHECK(fx.params.size() == 3 && fx.params[0].hi == 3.0f && fx.params[1].isColor && fx.params[2].value == 2.0f && fx.emitters.size() == 2);
    const mkfx::Emitter& e = fx.emitters[0];
    CHECK(e.name == "sparks" && e.count == 40 && e.delay == 0.25f && e.gravity.random() && e.size.keys.size() == 4 && e.size.to.size() == 2);
    CHECK(e.size.keys[1].ease == mkfx::Ease::Smooth && e.color.keys[0].ease == mkfx::Ease::In);
    CHECK(mkfx::boundParam(e, "count") && *mkfx::boundParam(e, "count") == "power" && !mkfx::boundParam(e, "speed"));
    CHECK(fx.emitters[1].blend == mkfx::Blend::Alpha && fx.emitters[1].count == 24);
    CHECK(mkfx::write(fx) == text); // written as read: a file only changes where it was edited

    // Lines that say nothing are reported with their line
    const auto problemsOf = [](const std::string& lines, mkfx::Effect& out) {
        std::vector<mkfx::Problem> found;
        CHECK(mkfx::parse("@format effect 2\n" + lines, out, &found));
        return found;
    };
    CHECK(problemsOf("emitter a\n  count 10\n  sparkle 3\n  speed fast\n  # note\n", fx).size() == 2 && fx.emitters[0].count == 10 && fx.emitters[0].speed == 4.0f);
    p = problemsOf("count 3\nemitter a\nemitter a\nemitter b c\nparam x\nparam x 1\nparam x 2\n", fx);
    CHECK(p.size() == 5 && p[0].line == 2 && p[1].line == 4 && p[2].line == 5 && p[3].line == 6 && p[4].line == 8);
    CHECK(fx.emitters.size() == 3 && fx.emitters[1].name == "a2" && fx.emitters[2].name == "emitter" && fx.params.size() == 1);
    CHECK(problemsOf("", fx).size() == 1 && fx.emitters.empty());
    p = problemsOf("emitter a\n  count 3 * later\n  color #FFFFFF * later\n  speed 1 * none\nparam later 2\n", fx);
    CHECK(p.size() == 2 && p[0].line == 4 && p[1].line == 5); // a number can't tint; no such parameter
    for (const char* bad : {"size", "size 0 1, 0 2", "size 0.5 1, 0.2 1", "size 0 1 wobbly", "size 0 1,", "size 1 |", "size -0.1 1, 1 1", "size 0 1, 2 1", "size 1 *", "direction 0 1 0 * p",
                            "blend * p", "blend glow", "count -1", "color red", "color 0 #FFF, 1 #000000"}) {
        CHECK(problemsOf(std::string("emitter a\n  ") + bad + "\nparam p 1\n", fx).size() == 1 && fx.emitters[0] == [] { mkfx::Emitter d; d.name = "a"; return d; }());
    }
    std::vector<mkfx::Problem> kind;
    CHECK(!mkfx::parse("@format feedback 1\n", fx, &kind) && kind.size() == 1);
    kind.clear();
    CHECK(mkfx::parse("@format effect 9\nemitter a\n  count 3\n", fx, &kind) && fx.emitters[0].count == 3 && kind.size() == 1);
    CHECK(mkfx::validName("spark_2-big") && !mkfx::validName("a b") && !mkfx::validName("") && !mkfx::validName("../x"));
}

void curves() {
    const mkfx::Curve c{{0.2f, 1.0f, mkfx::Ease::Smooth}, {0.6f, 3.0f, mkfx::Ease::Hold}, {0.8f, 5.0f}};
    CHECK(mkfx::sample(c, 0.0f, 0) == 1.0f && mkfx::sample(c, 0.2f, 0) == 1.0f && std::fabs(mkfx::sample(c, 0.4f, 0) - 2.0f) < 1e-5f);
    CHECK(mkfx::sample(c, 0.7f, 0) == 3.0f && mkfx::sample(c, 0.8f, 0) == 5.0f && mkfx::sample(c, 1.0f, 0) == 5.0f);
    for (int i = 0; i < 5; ++i) {
        const mkfx::Ease ease = static_cast<mkfx::Ease>(i);
        CHECK(mkfx::eased(ease, 0.0f) == 0.0f && (ease == mkfx::Ease::Hold || mkfx::eased(ease, 1.0f) == 1.0f));
    }
    CHECK(mkfx::eased(mkfx::Ease::In, 0.5f) == 0.25f && mkfx::eased(mkfx::Ease::Out, 0.5f) == 0.75f);
    mkfx::Curve between(2.0f);
    between.to = {{0.0f, 4.0f}};
    CHECK(mkfx::sample(between, 0.3f, 0.0f) == 2.0f && mkfx::sample(between, 0.3f, 0.5f) == 3.0f && mkfx::sample(between, 0.3f, 1.0f) == 4.0f);
    const mkfx::Gradient g{{0.0f, mkfx::Color::rgb(0, 0, 0)}, {1.0f, mkfx::Color::rgb(200, 100, 0, 0)}};
    CHECK(mkfx::sample(g, 0.5f, 0) == mkfx::Color::rgb(100, 50, 0, 128));
}

void pcg() {
    // The reference PCG32 (pcg32_srandom_r(42, 54)): the engine's Pcg32 is the same generator
    mkfx::Pcg32 rng(42u, 54u);
    const uint32_t expected[] = {0xa15c02b7u, 0x7b47f409u, 0xba1d3330u, 0x83d2f293u, 0xbfa4784bu, 0xcbed606eu};
    for (uint32_t e : expected) CHECK(rng.next() == e);
}

mkfx::Effect effectOf(const std::string& body) {
    mkfx::Effect fx;
    std::vector<mkfx::Problem> p;
    CHECK(mkfx::parse("@format effect 2\n" + body, fx, &p) && p.empty());
    for (const mkfx::Problem& x : p) std::printf("  line %d: %s\n", x.line, x.message.c_str());
    return fx;
}

void particles() {
    mkfx::Effect fx;
    CHECK(mkfx::parse(readData("blast.fx"), fx));
    const mkfx::Emitter& e = fx.emitters[0];
    mkfx::Simulation a, b;
    a.spawn(a.add(fx), {0, 0, 0});
    b.spawn(b.add(fx), {0, 0, 0});
    CHECK(a.particles().size() == 60);
    for (size_t i = 0; i < a.particles().size(); ++i) {
        CHECK(a.particles()[i].position == b.particles()[i].position && a.particles()[i].velocity == b.particles()[i].velocity);
        const mkfx::Vec3 p = a.particles()[i].position;
        CHECK(std::sqrt(p.x * p.x + p.y * p.y + p.z * p.z) <= e.radius + 1e-5f); // inside the start sphere
        CHECK(a.particles()[i].lifetime <= e.lifetime && a.particles()[i].lifetime >= e.lifetime * (1.0f - e.lifetimeRandom) - 1e-5f);
    }
    mkfx::Simulation half;
    half.spawn(half.add(fx), {0, 0, 0}, 0.5f);
    CHECK(half.particles().size() == 30); // strength scales the count
    std::vector<mkfx::Drawn> drawn;
    a.step(0.1f);
    a.draw(drawn);
    CHECK(!drawn.empty() && drawn[0].blend == mkfx::Blend::Add && drawn[0].size < 0.5f && drawn[0].size > 0.05f);
    for (int i = 0; i < 10; ++i) a.step(0.05f);
    CHECK(a.particles().empty() && a.idle());
}

void emitters() {
    // Two emitters, one later: the delay doesn't depend on the frame rate
    const std::string body = "emitter a\n  count 5\n  lifetime 0.2\nemitter b\n  count 7\n  delay 0.5\n  lifetime 1\n  lifetimeRandom 0\n  radius 0\n  spread 0\n"
                             "  speedRandom 0\n  gravity 0\n  drag 0\n";
    const mkfx::Effect fx = effectOf(body);
    for (const int fps : {10, 60, 240}) {
        mkfx::Simulation sim;
        sim.spawn(sim.add(fx), {});
        CHECK(sim.particles().size() == 5);
        const float dt = 1.0f / static_cast<float>(fps);
        for (int i = 0; i < fps * 45 / 100; ++i) sim.step(dt);
        CHECK(sim.particles().empty() && !sim.idle()); // a is over, b waits
        for (int i = fps * 45 / 100; i < fps; ++i) sim.step(dt);
        CHECK(sim.particles().size() == 7 && std::fabs(sim.particles()[0].age - 0.5f) < 1e-3f && std::fabs(sim.particles()[0].position.y - 2.0f) < 1e-2f); // 0.5 s at 4 m/s
        for (int i = 0; i < fps; ++i) sim.step(dt);
        CHECK(sim.idle());
    }
    CHECK(std::fabs(mkfx::playLength(fx) - 1.5f) < 1e-5f);

    // An emitter listed first is drawn behind, also when it starts later
    {
        mkfx::Simulation late;
        const uint32_t two = late.add(effectOf("emitter smoke\n  count 2\n  delay 0.1\n  blend alpha\nemitter sparks\n  count 3\n"));
        late.spawn(two, {});
        for (int i = 0; i < 8; ++i) late.step(1.0f / 60.0f);
        late.spawn(two, {}); // over the first play
        std::vector<mkfx::Drawn> drawn;
        late.draw(drawn);
        std::string order;
        for (const mkfx::Drawn& d : drawn) order += d.blend == mkfx::Blend::Alpha ? 'a' : '+';
        CHECK(order == "aa++++++");
    }

    // Between two values: every particle its own, the same for its whole life
    mkfx::Simulation sim;
    sim.spawn(sim.add(effectOf("emitter a\n  count 200\n  lifetimeRandom 0\n  size 1 | 2\n")), {});
    std::vector<mkfx::Drawn> first, later;
    sim.draw(first);
    sim.step(0.1f);
    sim.draw(later);
    float lo = 9.0f, hi = 0.0f, sum = 0.0f;
    CHECK(first.size() == 200 && later.size() == 200);
    for (size_t i = 0; i < first.size() && i < later.size(); ++i) {
        CHECK(first[i].size == later[i].size);
        lo = std::min(lo, first[i].size), hi = std::max(hi, first[i].size), sum += first[i].size;
    }
    CHECK(lo >= 1.0f && lo < 1.05f && hi <= 2.0f && hi > 1.95f && std::fabs(sum / 200.0f - 1.5f) < 0.08f);

    // Parameters: the defaults of the effect are multiplied in
    const mkfx::Effect power = effectOf("param power 2\nparam tint #FF0000\nemitter a\n  count 10 * power\n  size 0 1, 1 2 * power\n  color #80FF80 * tint\n");
    sim.clear();
    sim.spawn(sim.add(power), {});
    first.clear();
    sim.draw(first);
    CHECK(first.size() == 20 && first[0].size == 2.0f && first[0].color == mkfx::Color::rgb(0x80, 0, 0));
    std::vector<mkfx::Param> params = power.params;
    params[0].value = 0.5f;
    CHECK(mkfx::resolved(power.emitters[0], params).count == 5 && mkfx::resolved(power.emitters[0], params).size.keys[1].value == 1.0f);

    // An edit while particles fly: they take the new look; an emitter that is gone takes its particles along
    mkfx::Simulation live;
    const uint32_t index = live.add(effectOf("emitter a\n  count 3\nemitter b\n  count 4\n"));
    live.spawn(index, {});
    CHECK(live.particles().size() == 7);
    live.set(index, effectOf("emitter a\n  size 3\n"));
    first.clear();
    live.draw(first);
    CHECK(first.size() == 3 && first[0].size == 3.0f);
    live.step(1.0f);
    CHECK(live.idle());
}

// Emission over time, the same at every frame rate
void emission() {
    const std::string still = "  lifetime 10\n  lifetimeRandom 0\n  speed 0\n  gravity 0\n  drag 0\n  radius 0\n";
    for (const int fps : {13, 60, 240}) {
        const float dt = 1.0f / static_cast<float>(fps);
        const auto after = [&](const std::string& body, float seconds, bool hold = false) {
            mkfx::Simulation sim;
            const uint32_t fx = sim.add(effectOf("emitter a\n" + still + body));
            if (hold) sim.play(fx, {});
            else sim.spawn(fx, {});
            for (int i = 0; i < static_cast<int>(std::lround(seconds / dt)); ++i) sim.step(dt);
            return sim.particles().size();
        };
        CHECK(after("  count 0\n  rate 20\n", 3.0f) == 20);                      // for its duration of 1 s
        CHECK(after("  count 5\n  rate 20\n  duration 2\n", 3.0f) == 45);
        CHECK(after("  count 1\n  bursts 0.25 3, 0.5 4\n", 0.4f) == 4);
        CHECK(after("  count 1\n  bursts 0.25 3, 0.5 4, 3 100\n", 2.0f) == 8);  // a burst after the duration never comes
        CHECK(after("  count 2\n  duration 0.5\n  loop yes\n", 2.2f, true) == 10); // rounds at 0, 0.5, 1, 1.5, 2
        CHECK(after("  count 2\n  duration 0.5\n  loop yes\n", 2.2f) == 2);       // nobody holds it: one round
        CHECK(after("  count 0\n  rate 10\n  loop yes\n  prewarm 3\n", 0.0f, true) == 30);
        CHECK(after("  count 0\n  rate 10\n  delay 0.5\n", 1.0f) == 5);
    }
    // Per meter, spread along the way
    mkfx::Simulation sim;
    const mkfx::Handle h = sim.play(sim.add(effectOf("emitter a\n" + still + "  count 0\n  distance 4\n  loop yes\n")), {});
    sim.step(0.1f);
    CHECK(sim.particles().empty()); // it didn't move
    sim.move(h, {5, 0, 0});
    sim.step(0.1f);
    CHECK(sim.particles().size() == 20 && std::fabs(sim.particles()[0].position.x - 0.25f) < 1e-3f && std::fabs(sim.particles()[19].position.x - 5.0f) < 1e-3f);
    sim.place(h, {50, 0, 0}, {});
    sim.step(0.1f);
    CHECK(sim.particles().size() == 20); // a jump leaves no trail
}

void shapes() {
    const auto starts = [](const std::string& body, mkfx::Simulation& sim) {
        sim.spawn(sim.add(effectOf("emitter a\n  count 400\n  speedRandom 0\n" + body)), {});
        return sim.particles();
    };
    mkfx::Simulation box, ring, edge, cone, mesh, none;
    for (const mkfx::Particle& p : starts("  shape box\n  shapeSize 2 0 4\n", box))
        CHECK(std::fabs(p.position.x) <= 1.0f && p.position.y == 0.0f && std::fabs(p.position.z) <= 2.0f);
    for (const mkfx::Particle& p : starts("  shape ring\n  radius 2\n", ring))
        CHECK(std::fabs(std::sqrt(p.position.x * p.position.x + p.position.z * p.position.z) - 2.0f) < 1e-4f && std::fabs(p.position.y) < 1e-5f);
    for (const mkfx::Particle& p : starts("  shape edge\n  shapeSize 4 2 0\n", edge)) CHECK(std::fabs(p.position.x - 2.0f * p.position.y) < 1e-5f && std::fabs(p.position.x) <= 2.0f);
    for (const mkfx::Particle& p : starts("  shape cone\n  spread 0.5\n  radius 1\n", cone)) {
        CHECK(p.velocity.y > 0.0f && p.velocity.x * p.position.x >= -1e-5f && p.velocity.z * p.position.z >= -1e-5f); // up and outward
    }
    mkfx::Mesh square{{{0, 1, 0}, {1, 1, 0}, {1, 1, 1}, {0, 1, 1}}, {0, 1, 2, 0, 2, 3}};
    mesh.meshes = [&](const std::string& name) { return name == "m.glb" ? &square : nullptr; };
    float sum = 0.0f;
    for (const mkfx::Particle& p : starts("  shape mesh\n  shapeMesh m.glb\n", mesh)) {
        CHECK(std::fabs(p.position.y - 1.0f) < 1e-5f && p.position.x >= 0.0f && p.position.x <= 1.0f && p.position.z >= 0.0f && p.position.z <= 1.0f);
        sum += p.position.x;
    }
    CHECK(std::fabs(sum / 400.0f - 0.5f) < 0.06f);
    CHECK(starts("  shape mesh\n  shapeMesh gone.glb\n", none).size() == 400); // a model that isn't there: still particles
}

void forces() {
    const auto one = [](const std::string& body, float seconds, mkfx::Simulation& sim) {
        sim.spawn(sim.add(effectOf("emitter a\n  count 1\n  lifetime 20\n  lifetimeRandom 0\n  spread 0\n  speedRandom 0\n  radius 0\n" + body)), {});
        for (int i = 0; i < static_cast<int>(seconds * 100.0f + 0.5f); ++i) sim.step(0.01f);
        return sim.particles().at(0);
    };
    mkfx::Simulation a, b, c, d;
    CHECK(std::fabs(one("  speed 0\n  gravity 0\n  drag 5\n  wind 3 0 0\n", 3.0f, a).velocity.x - 3.0f) < 1e-2f); // drag brings it to the wind's speed
    const mkfx::Vec3 v = one("  speed 0\n  gravity 0\n  drag 1\n  attract 5\n  attractTo 0 0 2\n", 0.3f, b).velocity;
    CHECK(v.z > 1.0f && std::fabs(v.x) < 1e-4f);
    // A vortex turns what is beside its axis
    const uint32_t ring = c.add(effectOf("emitter a\n  shape ring\n  radius 1\n  speed 0\n  gravity 0\n  drag 0\n  vortex 4\n"));
    c.spawn(ring, {});
    c.step(0.1f);
    for (const mkfx::Particle& p : c.particles()) CHECK(std::fabs(p.velocity.x * p.position.x + p.velocity.z * p.position.z) < 0.05f && p.velocity.x * p.position.z - p.velocity.z * p.position.x > 0.3f);
    // Turbulence spreads them out, without a push of its own in one direction
    d.spawn(d.add(effectOf("emitter a\n  count 2000\n  radius 8\n  lifetime 5\n  speed 0\n  gravity 0\n  drag 0\n  noise 5\n")), {});
    d.step(0.1f);
    mkfx::Vec3 mean;
    float fastest = 0.0f;
    for (const mkfx::Particle& p : d.particles()) {
        mean = {mean.x + p.velocity.x / 2000, mean.y + p.velocity.y / 2000, mean.z + p.velocity.z / 2000};
        fastest = std::max(fastest, std::fabs(p.velocity.x));
    }
    CHECK(fastest > 0.2f && std::fabs(mean.x) < 0.06f && std::fabs(mean.y) < 0.06f && std::fabs(mean.z) < 0.06f);
}

void collisions() {
    const std::string ball = "emitter a\n  count 1\n  lifetime 9\n  lifetimeRandom 0\n  spread 0\n  speedRandom 0\n  radius 0\n  speed 0\n  drag 0\n  gravity 10\n  bounce 0.5\n  friction 0\n";
    mkfx::Simulation sim;
    sim.spawn(sim.add(effectOf(ball + "  collide floor\n  floor -1\n")), {0, 5, 0});
    float lowest = 9.0f, second = 0.0f;
    for (int i = 0; i < 600; ++i) {
        sim.step(1.0f / 120.0f);
        const float y = sim.particles().at(0).position.y;
        lowest = std::min(lowest, y);
        if (i > 60 && i < 110) second = std::max(second, y);
    }
    CHECK(lowest >= 4.0f && std::fabs(second - 4.25f) < 0.04f); // half the speed: a quarter of the height
    CHECK(std::fabs(sim.particles()[0].position.y - 4.0f) < 0.02f); // and then it lies there
    // The world, as the game gives it: a wall at x = 1
    mkfx::Simulation wall;
    int asked = 0;
    wall.collider = [&](mkfx::Vec3 from, mkfx::Vec3 to, mkfx::Hit& hit) {
        ++asked;
        if (from.x > 1.0f || to.x < 1.0f) return false;
        hit = {{1.0f, from.y, from.z}, {-1, 0, 0}};
        return true;
    };
    wall.spawn(wall.add(effectOf("emitter a\n  count 1\n  lifetime 9\n  direction 1 0 0\n  spread 0\n  radius 0\n  gravity 0\n  drag 0\n  collide world\n  hitLoss 1\n")), {});
    for (int i = 0; i < 100 && !wall.idle(); ++i) wall.step(0.02f);
    CHECK(asked > 5 && wall.idle()); // hitLoss 1: gone at the wall
}

void played() {
    const std::string shot = "emitter shot\n  count 1\n  lifetime 0.5\n  lifetimeRandom 0\n  spread 0\n  speedRandom 0\n  radius 0\n  gravity 0\n  drag 0\n  speed 4\n";
    const std::string still = "  lifetime 5\n  lifetimeRandom 0\n  speed 0\n  gravity 0\n  drag 0\n  radius 0\n";
    for (const float dt : {0.05f, 0.01f}) {
        mkfx::Simulation sim;
        sim.spawn(sim.add(effectOf(shot + "emitter trail\n  from shot\n  when birth\n  count 0\n  rate 20\n" + still + "emitter boom\n  from shot\n  delay 0.2\n  count 7\n" + still)), {});
        const auto run = [&](float seconds) { for (int i = 0; i < static_cast<int>(std::lround(seconds / dt)); ++i) sim.step(dt); };
        run(0.4f);
        CHECK(sim.particles().size() == 1 + 8); // the shot and what follows it
        run(0.2f);
        CHECK(sim.particles().size() >= 9 && sim.particles().size() <= 10);
        run(0.2f);
        CHECK(sim.particles().size() >= 16 && sim.particles().size() <= 17 && std::fabs(sim.particles().back().position.y - 2.0f) < 0.25f); // where the shot ended
        CHECK(std::fabs(sim.particles()[3].position.y - sim.particles()[2].position.y - 0.2f) < 2e-3f); // evenly along the way
        run(6.0f);
        CHECK(sim.idle());
    }
    // A shot born between two steps already has the part of its trail that is due
    mkfx::Simulation between;
    between.spawn(between.add(effectOf(shot + "  delay 0.05\nemitter trail\n  from shot\n  when birth\n  count 0\n  rate 100\n" + still)), {});
    between.step(0.1f);
    CHECK(between.particles().size() == 1 + 5);
    mkfx::Simulation hit;
    hit.spawn(hit.add(effectOf("emitter drop\n  count 10\n  speed 0\n  radius 0.1\n  lifetime 2\n  lifetimeRandom 0\n  collide floor\n  floor -0.5\n  hitLoss 1\nemitter splash\n  from drop\n  when collision\n  count 3\n" + still)), {});
    for (int i = 0; i < 100; ++i) hit.step(0.02f);
    CHECK(hit.particles().size() == 30);

    // from: missing, itself or a circle is never played and is said; a rename goes along
    mkfx::Effect fx;
    std::vector<mkfx::Problem> p;
    CHECK(mkfx::parse("@format effect 2\nemitter a\nemitter b\n  from c\nemitter c\n  from b\nemitter d\n  from nobody\nemitter e\n  from a\n", fx, &p) && p.size() == 3);
    CHECK(mkfx::sourceOf(fx, 0) == -1 && !mkfx::sourceMissing(fx, 0) && mkfx::sourceMissing(fx, 1) && mkfx::sourceMissing(fx, 3) && mkfx::sourceOf(fx, 4) == 0);
    mkfx::Simulation lost;
    lost.spawn(lost.add(fx), {});
    CHECK(lost.particles().size() == 24);
    mkfx::renameEmitter(fx, 0, "first");
    CHECK(fx.emitters[4].from == "first" && mkfx::sourceOf(fx, 4) == 0);
    CHECK(std::fabs(mkfx::playLength(fx) - 1.2f) < 1e-5f); // a and then e
}

void handles() {
    const std::string stay = "  lifetime 1\n  lifetimeRandom 0\n  speed 0\n  gravity 0\n  drag 0\n  radius 0\n";
    mkfx::Simulation sim;
    const uint32_t fire = sim.add(effectOf("param power 1\nparam tint #FFFFFF\nemitter a\n  count 0\n  rate 10 * power\n  color #FFFFFF * tint\n  loop yes\n" + stay));
    const mkfx::Handle a = sim.play(fire, {}), b = sim.play(fire, {});
    CHECK(sim.alive(a) && sim.alive(b) && !(a == b) && !sim.alive({}));
    CHECK(sim.setParam(a, "power", 3.0f) && !sim.setParam(a, "nothing", 1.0f) && !sim.setParam(a, "tint", 1.0f) && sim.setParam(a, "tint", mkfx::Color::rgb(255, 0, 0)));
    for (int i = 0; i < 50; ++i) sim.step(0.02f);
    std::vector<mkfx::Drawn> drawn;
    sim.draw(drawn);
    CHECK(std::count_if(drawn.begin(), drawn.end(), [](const mkfx::Drawn& d) { return d.color == mkfx::Color::rgb(255, 0, 0); }) >= 28 && drawn.size() >= 38 && drawn.size() <= 40); // only a's
    sim.stop(a);
    sim.remove(b);
    CHECK(sim.alive(a) && !sim.alive(b));
    for (int i = 0; i < 55; ++i) sim.step(0.02f);
    CHECK(!sim.alive(a) && sim.idle());
    const mkfx::Handle c = sim.play(fire, {}); // in the place of an old one
    CHECK(sim.alive(c) && !sim.alive(a) && !sim.alive(b));
    sim.stop(b);
    CHECK(sim.alive(c));

    // Local particles go along and turn; the world's stay
    const float h = std::sqrt(0.5f);
    const mkfx::Quat quarter{0, 0, h, h}; // x to y
    for (const bool local : {false, true}) {
        mkfx::Simulation s;
        const mkfx::Handle at = s.play(s.add(effectOf(std::string("emitter a\n  count 1\n  shape edge\n  shapeSize 0 0 0\n  direction 1 0 0\n  spread 0\n  speedRandom 0\n  lifetime 5\n  gravity 0\n  drag 0\n  speed 1\n  space ") +
                                                      (local ? "local\n" : "world\n"))), {}, quarter);
        for (int i = 0; i < 10; ++i) s.step(0.1f);
        s.move(at, {10, 0, 0}, {});
        s.step(0.1f);
        drawn.clear();
        s.draw(drawn);
        const mkfx::Vec3 expected = local ? mkfx::Vec3{11.1f, 0, 0} : mkfx::Vec3{0, 1.1f, 0};
        CHECK(drawn.size() == 1 && std::fabs(drawn[0].position.x - expected.x) < 1e-3f && std::fabs(drawn[0].position.y - expected.y) < 1e-3f);
    }
    // The velocity of the effect
    mkfx::Simulation s;
    const mkfx::Handle moving = s.play(s.add(effectOf("emitter a\n  count 0\n  rate 100\n  inherit 0.5\n" + stay)), {});
    s.move(moving, {1, 0, 0});
    s.step(0.1f);
    CHECK(s.particles().size() == 10 && std::fabs(s.particles()[0].velocity.x - 5.0f) < 1e-3f);
}

void limits() {
    const auto of = [](int priority, int count) { return effectOf("priority " + std::to_string(priority) + "\nemitter a\n  lifetime 9\n  count " + std::to_string(count) + "\n"); };
    mkfx::Simulation sim;
    const uint32_t low = sim.add(of(0, 16000)), high = sim.add(of(5, 1000)), lowest = sim.add(of(-1, 100));
    sim.spawn(low, {});
    CHECK(sim.dropped() == mkfx::Dropped{});
    sim.spawn(high, {});
    CHECK(sim.particles().size() == mkfx::kMaxParticles && sim.dropped().full == 616);
    CHECK(std::count_if(sim.particles().begin(), sim.particles().end(), [](const mkfx::Particle& p) { return p.instance == 1; }) == 1000); // all of them
    sim.spawn(lowest, {});
    CHECK(sim.dropped().full == 716 && sim.particles().size() == mkfx::kMaxParticles);
    for (int i = 0; i < 100; ++i) sim.step(0.1f);
    CHECK(sim.idle());

    mkfx::Simulation capped;
    const uint32_t fx = capped.add(effectOf("cap 30\nemitter a\n  count 20\n"));
    capped.spawn(fx, {});
    capped.spawn(fx, {});
    CHECK(capped.particles().size() == 30 && capped.dropped().capped == 10 && capped.dropped().full == 0);

    mkfx::Simulation far;
    const uint32_t reach = far.add(effectOf("reach 10 30\nemitter a\n  count 100\n"));
    far.spawn(reach, {500, 0, 0});
    CHECK(far.particles().size() == 100); // nobody looks
    far.setViewer({});
    for (const auto& [x, count] : {std::pair{5.0f, 100u}, {20.0f, 50u}, {40.0f, 0u}}) {
        far.clear();
        far.spawn(reach, {x, 0, 0});
        CHECK(far.particles().size() == count);
    }
    far.clear();
    far.setQuality(0.5f);
    far.spawn(reach, {});
    far.spawn(reach, {9, 0, 0});
    CHECK(far.particles().size() == 100);
    std::vector<mkfx::Drawn> drawn;
    CHECK(far.draw(drawn, [](mkfx::Vec3 c, float r) { return c.x + r < 5.0f; }) == 50 && drawn.size() == 50); // the other play is out of the picture

    mkfx::Effect lines;
    std::vector<mkfx::Problem> p;
    const std::string text = std::string("# ") + mkfx::kHeader + "\n@format effect 2\npriority -2\ncap 500\nreach 20 60.5\n\nemitter a\n  from b\n  when collision\n  bursts 0.1 5, 0.4 10\n  loop yes\n  shape mesh\n"
                             "  shapeMesh models/my rock.glb\n  space local\n  wind 1 0 -2\n  collide world\n\nemitter b\n  collide floor\n";
    CHECK(mkfx::parse(text, lines, &p) && p.empty() && mkfx::write(lines) == text && lines.priority == -2 && lines.cap == 500 && lines.reachNone == 60.5f);
    for (const char* bad : {"priority x", "cap -1", "reach 5", "reach 9 3", "emitter a\n  bursts 1 2, 1 3", "emitter a\n  bursts 1", "emitter a\n  loop maybe", "emitter a\n  bursts 0.1 5 * p"}) {
        p.clear();
        CHECK(mkfx::parse(std::string("@format effect 2\n") + bad + (bad[0] == 'e' ? "\n" : "\nemitter a\n"), lines, &p) && p.size() == 1);
    }
    // The cost of one that loops is that of its steady state
    const mkfx::Cost cost = mkfx::measureCost(effectOf("emitter a\n  count 0\n  rate 100\n  lifetime 0.5\n  lifetimeRandom 0\n  loop yes\n"));
    CHECK(cost.endless && cost.particles >= 49 && cost.particles <= 51 && std::fabs(cost.seconds - 1.5f) < 1e-4f);
}

// An effect that starts from another one
void bases() {
    const std::string head = std::string("# ") + mkfx::kHeader + "\n@format effect 2\n";
    std::vector<std::pair<std::string, std::string>> files = {
        {"fire", head + "param heat 1 0 2\npriority 3\n\nemitter smoke\n  blend alpha\n\nemitter flames\n  count 50 * heat\n  speed 7\n\nemitter sparks\n  count 5\n"},
        {"a", head + "base b\n"}, {"b", head + "base a\n"},
        {"fire/blue", head + "base fire\n\nemitter flames\n  color #4080FF\n"},
    };
    const mkfx::FindBase find = [&](const std::string& name, std::string& text) {
        for (const auto& [n, t] : files)
            if (n == name) return text = t, true;
        return false;
    };
    std::vector<mkfx::Problem> p;
    mkfx::Effect fire, fx, back;
    CHECK(mkfx::parse(files[0].second, fire, &p));
    const std::string text = head + "tags hot big\nbase fire\nparam heat 2 0 2\ncap 40\ndrop smoke\norder sparks flames ring\n\n# taller\nemitter flames\n  speed 9\n\nemitter ring\n  shape ring\n";
    CHECK(mkfx::parse(text, fx, &p, nullptr, find) && p.empty());
    CHECK(fx.emitters.size() == 3 && fx.emitters[0].name == "sparks" && fx.emitters[1].name == "flames" && fx.emitters[2].name == "ring");
    CHECK(fx.emitters[1].count == 50 && fx.emitters[1].speed == 9.0f && fx.priority == 3 && fx.cap == 40 && fx.params.size() == 1 && fx.params[0].value == 2.0f && fx.tags.size() == 2);
    CHECK(mkfx::write(fx, &fire) == text); // only what differs from the base
    CHECK(mkfx::baseOf(text) == "fire" && mkfx::baseOf(files[0].second).empty());
    // Back to a default that the base doesn't have is written too
    fx.emitters[1].speed = 4.0f, fx.priority = 0;
    CHECK(mkfx::parse(mkfx::write(fx, &fire), back, &p, nullptr, find) && p.empty() && back == fx);
    // A base with a base; and what can't be found, or never ends
    CHECK(mkfx::parse(head + "base fire/blue\n", fx, &p, nullptr, find) && p.empty() && fx.emitters.size() == 3 && fx.emitters[1].color == mkfx::Gradient(mkfx::Color::rgb(0x40, 0x80, 0xFF)));
    for (const char* bad : {"base a\nemitter x\n", "base gone\nemitter x\n", "emitter x\nbase fire\n", "base ../x\nemitter x\n", "base fire\ndrop nobody\n", "base fire\norder sparks nobody\n", "base fire\nspeed 3\n"}) {
        p.clear();
        CHECK(mkfx::parse(head + bad, fx, &p, nullptr, find) && p.size() == 1);
    }
    // `drop` after a block: the lines below it still belong to that block's emitter
    p.clear();
    CHECK(mkfx::parse(head + "base fire\n\nemitter sparks\n  count 7\ndrop smoke\n  speed 6\n", fx, &p, nullptr, find) && p.empty());
    CHECK(fx.emitters.size() == fire.emitters.size() - 1 && fx.emitters.back().name == "sparks" && fx.emitters.back().count == 7 && fx.emitters.back().speed == 6.0f && fx.emitters[0].speed == fire.emitters[1].speed);
    p.clear();
    CHECK(mkfx::parse(head + "base gone\n\nemitter flames\n  speed 9\n", fx, &p, nullptr, find) && mkfx::write(fx) == head + "base gone\n\nemitter flames\n  speed 9\n"); // nothing lost
    CHECK(mkfx::validEffectName("fire/torch-2") && !mkfx::validEffectName("/x") && !mkfx::validEffectName("x/") && !mkfx::validEffectName("a/../b"));

    // The clipboard
    mkfx::Effect to = effectOf("param heat 5\nemitter flames\nemitter last\n");
    const std::string clip = mkfx::copyEmitters(fire, {1, 2});
    CHECK(mkfx::pasteEmitters(to, clip, 1) == 1 && to.emitters.size() == 4 && to.emitters[1].name == "flames2" && to.emitters[1].count == 50 && to.emitters[2].name == "sparks");
    CHECK(to.params.size() == 1 && to.params[0].value == 5.0f && mkfx::pasteEmitters(to, "hello", 0) == -1);
    const mkfx::Effect pair = effectOf("emitter a\nemitter b\n  from a\n");
    to = pair;
    CHECK(mkfx::pasteEmitters(to, mkfx::copyEmitters(pair, {0, 1}), 2) == 2 && to.emitters[3].name == "b2" && to.emitters[3].from == "a2");
}

void cost() {
    mkfx::Effect fx;
    mkfx::Emitter& e = fx.emitters[0];
    e.count = 10;
    e.lifetime = 1.0f;
    e.lifetimeRandom = 0.0f;
    e.size = {{0.0f, 0.0f}, {1.0f, 1.0f}};
    mkfx::Cost c = mkfx::measureCost(fx);
    CHECK(c.particles == 10 && std::fabs(c.seconds - 1.0f) < 0.03f);
    CHECK(c.worstAt > 0.9f && c.screens > 0.15f && c.screens < 10.0f / 59.0f); // ten squares of 1 m on 59.3 m2 at the end
    e.size = {{0.0f, 1000.0f}, {1.0f, 1.0f}}; // bigger than the screen: one screen each
    CHECK(std::fabs(mkfx::measureCost(fx).screens - 10.0f) < 0.01f && mkfx::measureCost(fx).worstAt == 0.0f);
    fx.emitters.push_back(e); // both count, also when one is later
    fx.emitters[1].delay = 0.5f;
    c = mkfx::measureCost(fx);
    CHECK(c.particles == 20 && std::fabs(c.seconds - 1.5f) < 0.03f);
    fx.emitters.pop_back();
    fx.emitters[0].count = 1000000;
    CHECK(mkfx::measureCost(fx).particles == mkfx::kMaxParticles);
    fx.emitters[0].count = 0;
    c = mkfx::measureCost(fx);
    CHECK(c.particles == 0 && c.screens == 0.0f && c.seconds == 0.0f);
    fx.emitters.clear();
    CHECK(mkfx::measureCost(fx).seconds == 0.0f);
    for (const mkfx::Preset& preset : mkfx::presets()) CHECK(mkfx::measureCost(preset.fx).screens < mkfx::kHeavyScreens);
}

void presets() {
    const mkfx::Effect defaults;
    CHECK(mkfx::presets().size() >= 2 && mkfx::presets()[0].fx == defaults);
    for (const mkfx::Preset& preset : mkfx::presets()) {
        mkfx::Effect back;
        std::vector<mkfx::Problem> p;
        CHECK(mkfx::validName(preset.id) && mkfx::parse(mkfx::write(preset.fx), back, &p) && p.empty() && back == preset.fx);
    }
}

// particles.golden: numbers within 1e-4 (of their size above 1), color channels within 1, every other word the same. Returns the first line that differs
bool sameWord(const std::string& a, const std::string& b) {
    if (a == b) return true;
    if (a.empty() || b.empty()) return false;
    if (a[0] == '#' && b[0] == '#' && a.size() == b.size()) {
        const unsigned long x = std::strtoul(a.c_str() + 1, nullptr, 16), y = std::strtoul(b.c_str() + 1, nullptr, 16);
        for (int shift = 0; shift < 32; shift += 8)
            if (std::abs(static_cast<int>((x >> shift) & 0xFF) - static_cast<int>((y >> shift) & 0xFF)) > 1) return false;
        return true;
    }
    char* endA = nullptr;
    char* endB = nullptr;
    const float x = std::strtof(a.c_str(), &endA), y = std::strtof(b.c_str(), &endB);
    return !*endA && !*endB && std::fabs(x - y) <= 1e-4f * std::max(1.0f, std::fabs(y));
}

std::string firstDifference(const std::string& got, const std::string& expected) {
    std::istringstream a(got), b(expected);
    std::string lineA, lineB;
    for (int number = 1;; ++number) {
        const bool moreA = static_cast<bool>(std::getline(a, lineA)), moreB = static_cast<bool>(std::getline(b, lineB));
        if (!moreA && !moreB) return {};
        std::istringstream wordsA(moreA ? lineA : ""), wordsB(moreB ? lineB : "");
        std::string wordA, wordB;
        for (;;) {
            const bool oneA = static_cast<bool>(wordsA >> wordA), oneB = static_cast<bool>(wordsB >> wordB);
            if (!oneA && !oneB) break;
            if (oneA != oneB || !sameWord(wordA, wordB)) return "line " + std::to_string(number) + ": got '" + lineA + "', expected '" + lineB + "'";
        }
    }
}

// Plays the file's cases and writes it again with what this copy of the update gives
std::string playGolden(const std::string& text) {
    std::istringstream in(text);
    std::string out, line;
    using mkfx::Vec3;
    std::string fields; // of the case, format 1: the golden also shows that a converted effect gives the same particles
    mkfx::Simulation sim;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        std::istringstream words(line);
        std::string word;
        words >> word;
        if (word == "default" || word == "particles" || word == "p") continue; // recorded lines are made again
        out += line + "\n";
        if (word == "defaults") {
            // What format 1 leaves out: reading the line changes nothing
            const mkfx::Effect defaults;
            for (size_t at = text.find("\ndefault "); at != std::string::npos; at = text.find("\ndefault ", at + 1)) {
                const std::string one = text.substr(at + 1, text.find('\n', at + 1) - at - 1);
                mkfx::Effect read;
                std::vector<mkfx::Problem> p;
                CHECK(mkfx::parse(one.substr(8), read, &p) && p.empty() && read == defaults);
                out += one + "\n";
            }
        } else if (word == "case") {
            fields.clear();
            sim = mkfx::Simulation();
        } else if (word == "fx") {
            fields += line.substr(3) + "\n";
        } else if (word == "spawn") {
            Vec3 at;
            float strength = 0.0f;
            words >> at.x >> at.y >> at.z >> strength;
            mkfx::Effect effect, saved;
            std::vector<mkfx::Problem> p;
            CHECK(mkfx::parse(fields, effect, &p) && p.empty() && mkfx::parse(mkfx::write(effect), saved, &p) && p.empty());
            sim.spawn(sim.add(saved), at, strength);
        } else if (word == "step") {
            float seconds = 0.0f;
            int times = 0;
            words >> seconds >> times;
            for (int i = 0; i < times; ++i) sim.step(seconds);
            std::vector<mkfx::Drawn> drawn;
            sim.draw(drawn);
            out += "particles " + std::to_string(drawn.size()) + "\n";
            for (size_t i = 0; i < drawn.size() && i < 12; ++i) {
                const mkfx::Drawn& d = drawn[i];
                char p[200];
                std::snprintf(p, sizeof(p), "p %.7g %.7g %.7g %.7g %.7g #%02X%02X%02X%02X %.7g %d\n", d.position.x, d.position.y, d.position.z, d.size, d.rotation, d.color.r(),
                              d.color.g(), d.color.b(), d.color.a(), d.softness, d.blend == mkfx::Blend::Add ? 1 : 0);
                out += p;
            }
        }
    }
    return out;
}

// The engine recorded the file with format 1 (module-feedback FeedbackTests.cpp particles_golden, before this library was its runtime): the
// same effects, converted, still give the same particles
void engineParticles() {
    const std::string expected = readData("particles.golden");
    CHECK(expected.find("\nparticles ") != std::string::npos);
    const std::string different = firstDifference(playGolden(expected), expected);
    if (!different.empty()) std::printf("  particles.golden %s\n", different.c_str());
    CHECK(different.empty());
    // In a workspace with module-feedback beside this repository, its file is the one recorded last
    for (const char* checkout : {"/../../../../modules/module-feedback", "/../../../module-feedback"}) {
        std::string newest;
        if (!mkcontract::readFile(std::string(MKFX_TEST_DATA) + checkout + "/tests/data/particles.golden", newest)) continue;
        std::erase(newest, '\r');
        std::string mine = expected;
        std::erase(mine, '\r');
        if (mine != newest) std::printf("  tests/data/particles.golden is not module-feedback's: copy the newer one\n");
        CHECK(mine == newest);
    }
}

void outOfRange() {
    const auto check = [](const std::string& text) {
        mkfx::Effect fx;
        std::vector<mkfx::Problem> p, range;
        CHECK(mkfx::parse(text, fx, &p, &range) && p.empty()); // the line is read all the same
        return range;
    };
    for (const char* good : {"count 1", "count 16384", "lifetime 0.01", "lifetime 60", "spread 1", "speed -3", "gravity -9", "drag -1", "spin -2", "softDepth 65.5",
                             "sizeKeys 0.5 0", "sizeKeys", "direction 0 0 0", "@format effect 2\nemitter a\ndelay 2", "@format effect 2\nemitter a\nsize 0 0, 1 2"})
        CHECK(check(good).empty());
    for (const char* bad : {"count 0", "count 16385", "count 4294967297", "lifetime 0", "lifetimeRandom 1.5", "radius -1", "spread -0.1", "speedRandom 2", "sizeStart -1",
                            "sizeEnd -0.5", "sizeKeys 0.2 1 0.5 -1", "softness 1.01", "softDepth 66", "speed inf", "direction 0 nan 0",
                            "@format effect 2\nemitter a\nsize 0 1, 1 -1", "@format effect 2\nemitter a\nsize 1 | -1", "@format effect 2\nemitter a\ndelay -1"})
        CHECK(check(bad).size() == 1);
    const std::vector<mkfx::Problem> p = check("@format effect 1\ncount 20000\nlifetime 0\n");
    CHECK(p.size() == 2 && p[0].line == 2 && p[0].message == "count 20000 is out of range (0 to 16384)" && p[1].message == "lifetime 0 is out of range (0.01 or more)");
    CHECK(check(mkfx::write({})).empty());
    for (const mkfx::Preset& preset : mkfx::presets()) CHECK(check(mkfx::write(preset.fx)).empty());
}

// What --write says about an effect's new text
void writes() {
    const std::string project = MKFX_TEST_SCRATCH + std::string("_write");
    std::error_code ec;
    std::filesystem::remove_all(mkcontract::pathOf(project), ec);
    const auto save = [&](const char* name, const std::string& text) { return mkcontract::writeFile(mkfx::tool::effectFile(project, name), text); };
    const std::string spark = "@format effect 2\nemitter main\n  count 3\n", child = "@format effect 2\nbase spark\nemitter main\n  count 9\n";
    CHECK(save("spark", spark) && save("big/spark", child));
    const auto findings = [&](const std::string& file, const std::string& text) { return mkfx::tool::writeFindings(project, file, text); };
    CHECK(findings("effects/spark.fx", spark).empty() && findings("effects/big/spark.fx", child).empty());
    const std::vector<mkcontract::Finding> typo = findings("effects/spark.fx", "@format effect 2\nemitter main\n  cuont 3\n");
    CHECK(!typo.empty() && typo[0].error && typo[0].line == 3);
    CHECK(!findings("effects/big/spark.fx", "@format effect 2\nbase gone\n").empty());
    CHECK(!findings("effects/spark.fx", "@format effect 2\nbase big/spark\n").empty()); // each from the other
    CHECK(!findings("spark.fx", spark).empty() && !findings("effects/a b.fx", spark).empty());
    std::filesystem::remove_all(mkcontract::pathOf(project), ec);
}

void renames() {
    namespace fs = std::filesystem;
    using mkfx::tool::renameEffect;
    const std::string project = MKFX_TEST_SCRATCH;
    std::error_code ec;
    fs::remove_all(mkcontract::pathOf(project), ec);
    const auto path = [&](const char* file) { return project + "/assets/" + file; };
    const auto read = [&](const char* file) {
        std::string out;
        mkcontract::readFile(path(file), out);
        return out;
    };
    const std::string first = "reaction Hit\n  effect spark\n", second = "reaction Fall\n  effect dust\n\nreaction Push\n  effect spark\n";
    CHECK(mkcontract::writeFile(project + "/mealkit.project", "name fx\n"));
    CHECK(mkcontract::writeFile(path("effects/spark.fx"), "count 3\n") && mkcontract::writeFile(path("effects/dust.fx"), "count 4\n"));
    CHECK(mkcontract::writeFile(path("game.feedback"), first) && mkcontract::writeFile(path("more/z.feedback"), second));
    CHECK(mkcontract::writeFile(project + "/app/Game.cpp", "playEffect(\"spark\");\n"));
    int maybe = 0;
    CHECK(mkfx::tool::countProjectUses(project, "spark", &maybe) == 2 && maybe == 1);

    mkfx::tool::Renamed done = renameEffect(project, "spark", "dust");
    CHECK(!done.ok && done.taken && read("effects/spark.fx") == "count 3\n" && read("effects/dust.fx") == "count 4\n" && read("game.feedback") == first);
    done = renameEffect(project, "spark", "flash");
    CHECK(done.ok && done.places == 2 && read("effects/flash.fx") == "count 3\n" && !mkcontract::pathExists(path("effects/spark.fx")));
    CHECK(read("game.feedback") == "reaction Hit\n  effect flash\n" && read("more/z.feedback").find("effect dust\n\nreaction Push\n  effect flash\n") != std::string::npos);
    // The last file can't be written: everything is as before
    fs::permissions(mkcontract::pathOf(path("more/z.feedback")), fs::perms::owner_write | fs::perms::group_write | fs::perms::others_write, fs::perm_options::remove, ec);
    done = renameEffect(project, "flash", "spark");
    CHECK(!done.ok && !done.taken && !done.message.empty());
    CHECK(mkcontract::pathExists(path("effects/flash.fx")) && !mkcontract::pathExists(path("effects/spark.fx")) && read("game.feedback") == "reaction Hit\n  effect flash\n");
    fs::permissions(mkcontract::pathOf(path("more/z.feedback")), fs::perms::owner_write, fs::perm_options::add, ec);
    // Into a folder, and the effects that start from it
    CHECK(mkcontract::writeFile(path("effects/hot.fx"), "@format effect 2\n# mine\nbase flash\nemitter more\n"));
    CHECK((mkfx::tool::projectEffectsFrom(project, "flash") == std::vector<std::string>{"hot"}));
    done = renameEffect(project, "flash", "fire/flash");
    CHECK(done.ok && done.places == 3 && read("effects/fire/flash.fx") == "count 3\n" && read("game.feedback") == "reaction Hit\n  effect fire/flash\n");
    CHECK(read("effects/hot.fx") == "@format effect 2\n# mine\nbase fire/flash\nemitter more\n");
    CHECK((mkfx::tool::effectNames(project) == std::vector<std::string>{"dust", "fire/flash", "hot"}));
    mkfx::Effect hot;
    CHECK(mkfx::parse(read("effects/hot.fx"), hot, nullptr, nullptr, mkfx::tool::baseFiles(project)) && hot.emitters.size() == 2 && hot.emitters[0].count == 3);
    done = renameEffect(project, "new_one", "newer"); // not saved yet: no file
    CHECK(done.ok && done.places == 0 && !mkcontract::pathExists(path("effects/newer.fx")));
    fs::remove_all(mkcontract::pathOf(project), ec);
}

// Edit, save, undo: the undone value is an unsaved edit of the file as saved, not the file from before the save
void undoAfterSave() {
    using mkfx::tool::Doc;
    Doc doc;
    doc.name = "spark";
    doc.onDisk = true;
    doc.time = 100;
    std::vector<Doc> docs{doc};
    const std::vector<Doc> step = docs; // what undo goes back to
    docs[0].fx.emitters[0].count = 99;
    docs[0].saved = docs[0].fx; // saved
    docs[0].time = 200;
    const std::vector<Doc> before = docs;
    docs = step;
    CHECK(!docs[0].dirty()); // the snapshot alone looks saved
    mkfx::tool::keepFileState(docs, before);
    CHECK(docs[0].fx == step[0].fx);
    CHECK(docs[0].saved.emitters[0].count == 99 && docs[0].time == 200 && docs[0].dirty());
    // An effect the step brings back has no newer state to take
    std::vector<Doc> back{doc};
    mkfx::tool::keepFileState(back, {});
    CHECK(back[0].time == 100);
}

// An open effect shows the edits of the one it starts from, and keeps its own; a chain and a circle end
void openBases() {
    using namespace mkfx::tool;
    const auto doc = [](const char* name, const char* base) {
        Doc d;
        d.name = name;
        d.onDisk = true;
        d.fx.base = base;
        if (*base) d.fx.emitters.clear();
        d.saved = d.fx;
        return d;
    };
    std::vector<Doc> docs{doc("a", "b"), doc("b", "c"), doc("c", "")};
    CHECK(followBases(docs) && docs[0].fx.emitters.size() == 1 && docs[1].fx.emitters.size() == 1 && !docs[0].dirty() && !docs[1].dirty());
    CHECK(!followBases(docs));
    docs[0].fx.emitters[0].speed = 9.0f; // its own
    docs[2].fx.emitters[0].count = 99;
    docs[2].fx.emitters[0].speed = 1.0f;
    CHECK(followBases(docs) && docs[0].fx.emitters[0].count == 99 && docs[0].fx.emitters[0].speed == 9.0f && docs[1].fx.emitters[0].speed == 1.0f);
    CHECK(docs[0].dirty() && !docs[1].dirty() && docs[2].dirty());
    CHECK(textOf(docs[0]).find("count") == std::string::npos && textOf(docs[0]).find("speed 9") != std::string::npos);
    CHECK(startsFrom(docs, "a", "c") && !startsFrom(docs, "c", "a"));
    // The base passes an own value on its way, and rests on it: the value stays the effect's own, unsaved or not
    docs[0].saved = docs[0].fx, docs[0].savedBase = docs[0].base;
    for (const float speed : {5.0f, 9.0f, 12.0f}) {
        docs[2].fx.emitters[0].speed = speed;
        followBases(docs);
    }
    CHECK(docs[1].fx.emitters[0].speed == 12.0f && docs[0].fx.emitters[0].speed == 9.0f && docs[0].saved.emitters[0].speed == 9.0f && !docs[0].dirty());
    docs[0].fx.emitters[0].speed = 3.0f; // edited since: the new value is its own
    docs[2].fx.emitters[0].speed = 13.0f;
    followBases(docs);
    CHECK(docs[0].fx.emitters[0].speed == 3.0f);
    // Its base is gone: the values stay
    docs.erase(docs.begin() + 2);
    followBases(docs);
    CHECK(docs[1].fx.emitters.size() == 1 && docs[1].fx.emitters[0].count == 99);
    std::vector<Doc> circle{doc("a", "b"), doc("b", "a")};
    CHECK(!followBases(circle));
}

// However bursts are dragged and added, the file reads them again
void burstEdits() {
    using namespace mkfx::tool;
    const auto kept = [](const mkfx::Emitter& e) {
        mkfx::Effect fx, back;
        fx.emitters = {e};
        std::vector<mkfx::Problem> problems;
        return mkfx::parse(mkfx::write(fx), back, &problems) && problems.empty() && back.emitters[0].bursts == e.bursts;
    };
    mkfx::Emitter e;
    e.duration = 0.3f;
    for (int i = 0; i < 40; ++i) { // more than fit into the duration
        addBurst(e, 10);
        CHECK(e.bursts.size() == static_cast<size_t>(i) + 1 && kept(e));
    }
    e.bursts = {{0.1f, 1}, {0.2f, 2}, {0.3f, 3}};
    CHECK(moveBurst(e, 1, 0.3f) && e.bursts[1].at < 0.3f && kept(e));
    CHECK(moveBurst(e, 1, 0.0f) && e.bursts[1].at > 0.1f && kept(e));
    CHECK(moveBurst(e, 2, 0.0f) && kept(e) && moveBurst(e, 0, 9.0f) == false && kept(e));
    CHECK(moveBurst(e, 2, 9.0f) && e.bursts[2].at == 0.3f && kept(e));
}

// Looks beyond the round spot: what the renderer gets of each kind
bool near(float a, float b, float off) { return std::fabs(a - b) <= off; }

void looks() {
    mkfx::Effect e;
    std::vector<mkfx::Problem> problems, range;
    const std::string text = "@format effect 2\n\nemitter flame\n  count 4\n  lifetime 1\n  lifetimeRandom 0\n  draw stretched\n  stretch 0.2\n  texture fx/flame.png\n  columns 4\n  rows 2\n"
                             "  fps 8\n  frameBlend yes\n  lit yes\n  shader heat\n  blend multiply\n  sort distance\n  light 2\n  lightRange 5\n";
    CHECK(mkfx::parse(text, e, &problems, &range) && problems.empty() && range.empty());
    mkfx::Effect again;
    CHECK(mkfx::parse(mkfx::write(e), again) && again == e);
    CHECK(mkfx::hasLook(e.emitters[0]) && !mkfx::hasLook(mkfx::Emitter{}));
    const std::vector<mkfx::UsedFile> files = mkfx::usedFiles(e);
    CHECK(files.size() == 2 && files[0].file == "fx/flame.png" && files[1].file == "shaders/heat.particle.hlsl");

    mkfx::Simulation sim;
    e.emitters[0].drag = {0.0f}, e.emitters[0].gravity = {0.0f}, e.emitters[0].speedRandom = 0.0f, e.emitters[0].speed = 2.0f;
    sim.setViewer({0.0f, 0.0f, -10.0f});
    sim.spawn(sim.add(e), {});
    sim.step(0.3125f); // cell 2.5
    std::vector<mkfx::Drawn> drawn;
    sim.draw(drawn);
    CHECK(drawn.size() == 4);
    for (const mkfx::Drawn& d : drawn) {
        const float half = std::sqrt(d.axis.x * d.axis.x + d.axis.y * d.axis.y + d.axis.z * d.axis.z);
        CHECK(d.look && near(half, d.size * 0.5f + 0.2f, 1e-3f) && !d.segment);
        CHECK(near(d.cell[0], 0.5f, 1e-5f) && near(d.cell[1], 0.0f, 1e-5f) && near(d.cell[3], 0.5f, 1e-5f) && near(d.next[0], 0.75f, 1e-5f) && near(d.cellMix, 0.5f, 1e-3f));
        CHECK(near(d.life, 0.3125f, 1e-3f));
    }
    for (size_t i = 1; i < drawn.size(); ++i) CHECK(drawn[i - 1].position.z >= drawn[i].position.z - 0.3f); // the nearest last, about
    std::vector<mkfx::Light> lights;
    sim.lights(lights, 3);
    CHECK(lights.size() == 3 && lights[0].range == 5.0f && lights[0].strength > 0.0f && lights[0].strength <= 2.0f);

    // A ribbon: the pieces follow each other and take on size and color
    CHECK(mkfx::parse("@format effect 2\nemitter band\n  count 0\n  rate 10\n  draw ribbon\n  speed 0\n  radius 0\n  gravity 0\n  lifetime 1\n  lifetimeRandom 0\n  size 0 0.4, 1 0\n  loop yes\n", e, &problems) && problems.empty());
    mkfx::Simulation ribbon;
    const mkfx::Handle hold = ribbon.play(ribbon.add(e), {});
    for (int i = 1; i <= 40; ++i) ribbon.move(hold, {static_cast<float>(i) * 0.1f, 0.0f, 0.0f}), ribbon.step(0.05f);
    drawn.clear();
    ribbon.draw(drawn);
    CHECK(drawn.size() + 1 == ribbon.particles().size() && drawn.size() >= 8);
    for (size_t i = 0; i < drawn.size(); ++i) {
        CHECK(drawn[i].segment && near(drawn[i].startWay.x, 1.0f, 1e-3f) && drawn[i].size < drawn[i].sizeEnd); // the older end is thinner
        if (i) CHECK(near(drawn[i - 1].position.x + drawn[i - 1].axis.x, drawn[i].position.x - drawn[i].axis.x, 1e-4f) && near(drawn[i - 1].cell[1] - std::floor(drawn[i - 1].cell[1]), drawn[i].cell[3] - std::floor(drawn[i].cell[3]), 1e-3f));
    }

    // Trails: each spark has a band of its own
    CHECK(mkfx::parse("@format effect 2\nemitter spark\n  count 3\n  lifetime 1\n  lifetimeRandom 0\n\nemitter trail\n  from spark\n  when birth\n  count 0\n  rate 40\n  draw ribbon\n  speed 0\n  radius 0\n  lifetime 0.5\n  lifetimeRandom 0\n", e, &problems) &&
          problems.empty());
    mkfx::Simulation trails;
    trails.spawn(trails.add(e), {});
    for (int i = 0; i < 12; ++i) trails.step(1.0f / 60.0f);
    size_t points = 0;
    for (const mkfx::Particle& p : trails.particles()) points += p.emitter == 1;
    drawn.clear();
    trails.draw(drawn);
    size_t pieces = 0;
    for (const mkfx::Drawn& d : drawn) pieces += d.segment;
    CHECK(points >= 15 && pieces + 3 == points);

    // A beam ends where the effect says, or where the game aims it, and strays in between
    CHECK(mkfx::parse("@format effect 2\nemitter beam\n  count 1\n  draw beam\n  beamTo 0 5 0\n  beamParts 6\n  beamNoise 0.2\n  speed 0\n  radius 0\n  gravity 0\n  lifetime 1\n", e, &problems) && problems.empty());
    mkfx::Simulation beams;
    const mkfx::Handle beam = beams.play(beams.add(e), {1.0f, 0.0f, 0.0f});
    beams.step(0.1f);
    drawn.clear();
    beams.draw(drawn);
    CHECK(drawn.size() == 6 && near(drawn[5].position.y + drawn[5].axis.y, 5.0f, 1e-4f) && near(drawn[5].position.x + drawn[5].axis.x, 1.0f, 1e-4f));
    CHECK(std::fabs(drawn[2].position.x - 1.0f) + std::fabs(drawn[2].position.z) > 1e-3f);
    beams.aim(beam, {4.0f, 0.0f, 0.0f});
    drawn.clear();
    beams.draw(drawn);
    CHECK(drawn.size() == 6 && near(drawn[5].position.x + drawn[5].axis.x, 4.0f, 1e-4f));

    // Mistakes that a check tells
    range.clear();
    CHECK(mkfx::parse("@format effect 2\nemitter a\n  draw mesh\nemitter b\n  gpu yes\n  count 100000\nemitter c\n  gpu yes\n  draw ribbon\nemitter d\n  count 100000\nemitter e\n  shader ../x\n", e, &problems, &range));
    CHECK(range.size() == 4 && range[1].message.find("no model") != std::string::npos);
}

// Emitters for the graphics card are counted, not simulated; without one they are like any other
void graphicsCard() {
    mkfx::Effect e;
    std::vector<mkfx::Problem> problems;
    CHECK(mkfx::parse("@format effect 2\nemitter many\n  gpu yes\n  count 20000\n  rate 1000\n  duration 0.5\n  lifetime 1\n  lifetimeRandom 0\n\nemitter few\n  count 5\n", e, &problems) && problems.empty());
    mkfx::Simulation sim;
    sim.gpu = true;
    const uint32_t index = sim.add(e);
    sim.spawn(index, {1.0f, 2.0f, 3.0f});
    std::vector<mkfx::GpuEmitter> gpu;
    sim.takeGpu(gpu);
    CHECK(sim.particles().size() == 5 && gpu.size() == 1 && gpu[0].births == 20000 && gpu[0].firstBirth == 0 && gpu[0].dt == 0.0f && gpu[0].position.y == 2.0f);
    CHECK(gpu[0].capacity >= 20500 && gpu[0].capacity <= 65536);
    const uint64_t key = gpu[0].key;
    uint32_t births = 20000;
    float seconds = 0.0f;
    for (int i = 0; i < 200 && !sim.idle(); ++i) {
        sim.step(1.0f / 60.0f), sim.step(1.0f / 60.0f); // two steps a frame count together
        gpu.clear();
        sim.takeGpu(gpu);
        if (gpu.empty()) continue;
        CHECK(gpu[0].key == key && gpu[0].firstBirth == births && near(gpu[0].dt, 1.0f / 30.0f, 1e-5f));
        births += gpu[0].births, seconds += gpu[0].dt;
    }
    CHECK(sim.idle() && births >= 20499 && births <= 20501 && seconds > 1.4f && seconds < 1.6f);
    mkfx::Simulation plain;
    plain.spawn(plain.add(e), {});
    CHECK(plain.particles().size() == mkfx::kMaxParticles);
    const mkfx::Cost cost = mkfx::measureCost(e);
    CHECK(cost.particles > 18000 && cost.particles < 22000);
}

// The tool's side: pictures, models and reactions
void pictures() {
    using namespace mkfx::tool;
    const auto frame = [](uint32_t w, uint32_t h, uint8_t value) {
        Image i{w, h, {}};
        i.rgba.assign(static_cast<size_t>(w) * h * 4, value);
        return i;
    };
    const auto pixel = [](const Image& i, uint32_t x, uint32_t y) { return i.rgba[(static_cast<size_t>(y) * i.width + x) * 4]; };
    Packed p;
    std::string error;
    CHECK(packFlipbook({frame(8, 8, 10), frame(8, 8, 20), frame(8, 8, 30), frame(8, 8, 40), frame(8, 8, 50)}, {}, p, error));
    CHECK(p.columns == 3 && p.rows == 2 && p.cells == 5 && p.image.width == 24 && p.image.height == 16);
    CHECK(pixel(p.image, 4, 4) == 10 && pixel(p.image, 20, 4) == 30 && pixel(p.image, 12, 12) == 50 && pixel(p.image, 20, 12) == 0); // row by row, the last one empty
    PackOptions options;
    options.columns = 5;
    CHECK(packFlipbook({frame(8, 8, 10), frame(8, 8, 20)}, options, p, error) && p.columns == 2 && p.rows == 1); // not more than there are
    CHECK(!packFlipbook({}, {}, p, error) && !error.empty());

    // From files, in the order people expect
    const std::string folder = std::string(MKFX_TEST_SCRATCH) + "/pictures";
    std::error_code ec;
    std::filesystem::create_directories(folder, ec);
    const auto file = [&](int i) { return folder + "/smoke_" + std::to_string(i) + ".png"; };
    std::vector<std::string> files;
    for (const int i : {10, 2, 1}) {
        CHECK(saveImage(file(i), frame(4, 4, static_cast<uint8_t>(i))));
        files.push_back(file(i));
    }
    options.columns = 3;
    CHECK(packFiles(files, options, p, error) && pixel(p.image, 1, 1) == 1 && pixel(p.image, 5, 1) == 2 && pixel(p.image, 9, 1) == 10);
    CHECK(pictureName(files) == "smoke" && pictureName({"/x/My Fire 3.png"}) == "My_Fire_3" && pictureName({"1.png", "2.png"}) == "picture");
    options.blackIsClear = true;
    CHECK(packFiles({file(10)}, options, p, error) && p.cells == 1 && p.image.rgba[3] < 255);
    CHECK(!packFiles({folder + "/none.png"}, {}, p, error) && error.find("none.png") != std::string::npos);
    Image back;
    CHECK(loadImage(file(2), back, error) && back == frame(4, 4, 2));

    uint8_t heat[3];
    heatColor(0, heat);
    CHECK(heat[0] == 0 && heat[2] == 0);
    heatColor(8, heat);
    CHECK(heat[1] == 180);
    heatColor(1000, heat);
    CHECK(heat[0] == 255 && heat[2] == 255);
}

void projectParts() {
    using namespace mkfx::tool;
    const std::string golden = MKFX_GOLDEN;
    CHECK(shaderNames(golden) == std::vector<std::string>{"rings"});
    CHECK(shaderNames(golden + "/none").empty());
    Model model;
    std::string error;
    CHECK(loadModel(golden + "/assets/models/shard.glb", model, error) && !model.indices.empty() && model.indices.size() % 3 == 0);
    for (const uint32_t i : model.indices) CHECK(i < model.vertices.size());
    CHECK(!loadModel(golden + "/assets/textures/flame.png", model, error) && !error.empty());
    ShapeMeshes shapes;
    shapes.setProject(golden);
    const mkfx::Mesh* mesh = shapes.get("models/shard.glb");
    CHECK(mesh && !mesh->positions.empty() && shapes.get("models/shard.glb") == mesh && !shapes.get("models/none.glb"));

    // What a .feedback file plays with an effect, as the engine reads it
    const std::vector<Reaction> list = readReactions("@format feedback 1\nreaction hit\n  event game.Hit\n  effect sparks\n  sound hit\n  positionFrom\n  shake 0.5\n"
                                                     "  light 4\n  lightColor #FF0000\n  shake much\n  hitStop 0.1\n\n# no\nreaction fall\n  effect dust\n");
    CHECK(list.size() == 2 && list[0].name == "hit" && list[0].effect == "sparks" && list[0].sound == "hit" && list[0].shake == 0.5f && list[0].positionFrom.empty());
    if (list.size() != 2) return;
    CHECK(list[1].positionFrom == "position" && list[1].shake == 0.0f);
    ReactionPlayer player;
    player.play(list[0], {1, 0, 0}, 1.0f);
    CHECK(player.stopped() && !player.idle());
    ReactionFrame f = player.frame({});
    CHECK(f.lights.size() == 1 && f.lights[0].color.x == 4.0f && f.lights[0].color.y == 0.0f && f.lights[0].position.x == 1.0f);
    player.step(0.11f);
    CHECK(!player.stopped() && player.frame({}).lights.size() == 1 && player.frame({}).lights[0].color.x < 4.0f); // it fades
    player.step(1.0f);
    CHECK(player.idle() && player.frame({}).lights.empty() && player.frame({}).shake == mkfx::Vec3{});
}

void upright() {
    mkfx::Effect fx;
    fx.emitters.resize(1);
    mkfx::Simulation turned, straight;
    turned.play(turned.add(fx), {});
    fx.emitters[0].upright = mkfx::YesNo::Yes;
    straight.play(straight.add(fx), {});
    turned.step(0.1f), straight.step(0.1f);
    std::vector<mkfx::Drawn> a, b;
    turned.draw(a), straight.draw(b);
    CHECK(!a.empty() && a.size() == b.size());
    for (size_t i = 0; i < a.size(); ++i) CHECK(b[i].rotation == 0.0f && a[i].rotation != 0.0f && a[i].position == b[i].position); // all else is the same
}

} // namespace

// The names in the History panel
void editNames() {
    using mkfx::tool::Doc;
    using mkfx::tool::editName;
    const auto doc = [](const char* name) {
        Doc d;
        d.name = name;
        d.fx.emitters.resize(2);
        d.fx.emitters[0].name = "sparks", d.fx.emitters[1].name = "smoke";
        return d;
    };
    const std::vector<Doc> one = {doc("fire")};
    std::vector<Doc> two = {doc("fire"), doc("ice")};
    CHECK(editName(one, two) == "+ ice" && editName(two, one) == "- ice" && editName(one, one).empty());
    std::vector<Doc> edited = two;
    edited[1].fx.emitters[1].drag = mkfx::Curve(3.0f);
    CHECK(editName(two, edited) == "ice  smoke: + drag 3");
    two = edited;
    edited[1].fx.emitters[1].drag = mkfx::Curve(4.0f);
    CHECK(editName(two, edited) == "ice  smoke: drag 3 → 4");
    // An effect that only follows the one it starts from isn't what the step was about
    two[0].fx.base = "ice", edited[0].fx.base = "ice";
    two[0].base = mkfx::tool::standalone(two[1].fx), edited[0].base = mkfx::tool::standalone(edited[1].fx);
    two[0].fx.emitters = two[1].fx.emitters, edited[0].fx.emitters = edited[1].fx.emitters;
    CHECK(editName(two, edited) == "ice  smoke: drag 3 → 4");
}

void library() { // the pictures MkFx brings along, and the templates that use them
    for (const mkfx::tool::LibraryPicture& p : mkfx::tool::libraryPictures()) {
        const mkfx::tool::Image image = mkfx::tool::drawLibraryPicture(p.id);
        CHECK(image.width == 128 * p.columns && image.height == 128 * p.rows && image.rgba.size() == static_cast<size_t>(image.width) * image.height * 4);
        size_t covered = 0;
        bool border = false;
        for (uint32_t y = 0; y < image.height; ++y)
            for (uint32_t x = 0; x < image.width; ++x) {
                const uint8_t alpha = image.rgba[(static_cast<size_t>(y) * image.width + x) * 4 + 3];
                covered += alpha > 32;
                border |= alpha > 16 && (x % 128 == 0 || x % 128 == 127 || y % 128 == 0 || y % 128 == 127);
            }
        CHECK(covered > 100);
        CHECK(!border); // nothing is cut off, and cells don't bleed into each other
        if (covered <= 100 || border) std::printf("  picture %s\n", p.id);
        CHECK(mkfx::tool::libraryPictureOf(mkfx::tool::libraryFile(p.id)) == &p);
    }
    for (const mkfx::tool::TemplateText& t : mkfx::tool::templateTexts()) {
        mkfx::Effect fx;
        std::vector<mkfx::Problem> problems, range;
        CHECK(mkfx::parse(t.text, fx, &problems, &range));
        CHECK(problems.empty() && range.empty());
        for (const mkfx::Problem& p : problems) std::printf("  %s line %d: %s\n", t.id, p.line, p.message.c_str());
        for (const mkfx::Problem& p : range) std::printf("  %s line %d: %s\n", t.id, p.line, p.message.c_str());
        for (const mkfx::UsedFile& used : mkfx::usedFiles(fx)) CHECK(mkfx::tool::libraryPictureOf(used.file));
        for (size_t i = 0; i < fx.emitters.size(); ++i) CHECK(!mkfx::sourceMissing(fx, i));
        const mkfx::Cost cost = mkfx::measureCost(fx);
        CHECK(cost.particles > 0 && cost.particles < 3000);
        CHECK(cost.screens < 8.0f);
        if (cost.screens >= 3.0f) std::printf("  note: %s is %.1f screens\n", t.id, static_cast<double>(cost.screens));
    }
    const std::filesystem::path project = std::filesystem::path(MKFX_TEST_SCRATCH) / "library";
    std::filesystem::remove_all(project);
    std::filesystem::create_directories(project / "assets");
    mkfx::Effect fx;
    fx.emitters[0].texture = mkfx::tool::libraryFile("star");
    std::vector<std::string> written;
    std::string error;
    CHECK(mkfx::tool::addLibraryPictures(project.string(), fx, written, error) && written.size() == 1);
    CHECK(std::filesystem::exists(project / "assets/textures/mkfx/star.png"));
    written.clear();
    CHECK(mkfx::tool::addLibraryPictures(project.string(), fx, written, error) && written.empty()); // there already: left as it is
}

// Where the particles are after a while
std::vector<mkfx::Drawn> played(const mkfx::Effect& fx, float seconds, int steps) {
    mkfx::Simulation sim;
    sim.play(sim.add(fx), {});
    for (int i = 0; i < steps; ++i) sim.step(seconds / static_cast<float>(steps));
    std::vector<mkfx::Drawn> out;
    sim.draw(out);
    return out;
}

void transforms() {
    mkfx::Effect fx;
    mkfx::Emitter& e = fx.emitters[0];
    e.count = 30, e.lifetime = 1.0f, e.speed = 5.0f, e.gravity = 9.0f, e.vortex = 3.0f, e.attract = 2.0f, e.noise = 4.0f, e.radius = 0.3f, e.wind = {1, 0, 0};
    const std::vector<mkfx::Drawn> before = played(fx, 0.5f, 30);
    mkfx::Effect big = fx;
    mkfx::tool::resize(big, 3.0f);
    const std::vector<mkfx::Drawn> larger = played(big, 0.5f, 30);
    CHECK(before.size() == larger.size() && !before.empty());
    float off = 0.0f;
    for (size_t i = 0; i < std::min(before.size(), larger.size()); ++i)
        off = std::max({off, std::fabs(larger[i].position.x - 3 * before[i].position.x), std::fabs(larger[i].position.y - 3 * before[i].position.y),
                        std::fabs(larger[i].size - 3 * before[i].size)});
    CHECK(off < 0.02f);
    // Twice as fast: at half the time, in twice the steps' length, everything is where it was. (Swirls drift by the clock, so without them)
    fx.emitters[0].noise = 0.0f;
    mkfx::Effect fast = fx;
    mkfx::tool::retime(fast, 2.0f);
    const std::vector<mkfx::Drawn> slow = played(fx, 0.5f, 30), quick = played(fast, 0.25f, 30);
    CHECK(slow.size() == quick.size());
    off = 0.0f;
    for (size_t i = 0; i < std::min(slow.size(), quick.size()); ++i)
        off = std::max({off, std::fabs(slow[i].position.x - quick[i].position.x), std::fabs(slow[i].position.y - quick[i].position.y)});
    CHECK(off < 0.02f);
    mkfx::Effect same = fx;
    mkfx::tool::resize(same, -1.0f);
    mkfx::tool::retime(same, 0.0f);
    CHECK(same == fx); // nothing to do with such a factor
}

// Offset, arc, shell, speed over life, orbit and radial speed
void shapedMotion() {
    mkfx::Effect fx;
    mkfx::Emitter& e = fx.emitters[0];
    e.count = 200, e.lifetime = 2.0f, e.lifetimeRandom = 0.0f, e.radius = 1.0f, e.speed = 0.0f, e.gravity = 0.0f, e.drag = 0.0f;
    e.offset = {0.0f, 3.0f, 0.0f};
    for (const mkfx::Drawn& d : played(fx, 0.1f, 1)) CHECK(std::hypot(d.position.x, d.position.y - 3.0f, d.position.z) <= 1.001f);
    e.shell = 1.0f;
    for (const mkfx::Drawn& d : played(fx, 0.1f, 1)) CHECK(std::fabs(std::hypot(d.position.x, d.position.y - 3.0f, d.position.z) - 1.0f) < 1e-3f);
    // An arc: all on one side. The main direction is up, so the arc goes around it
    e.shell = 0.0f, e.arc = 90.0f;
    for (const mkfx::Shape shape : {mkfx::Shape::Sphere, mkfx::Shape::Ring, mkfx::Shape::Cone}) {
        e.shape = shape;
        mkfx::Vec3 direction, u, v;
        mkfx::shapeAxes(e, direction, u, v);
        const std::vector<mkfx::Drawn> part = played(fx, 0.1f, 1);
        CHECK(part.size() == 200);
        for (const mkfx::Drawn& d : part) {
            const float a = d.position.x * u.x + d.position.z * u.z, b = d.position.x * v.x + d.position.z * v.z;
            CHECK(a >= -1e-3f && b >= -1e-3f);
        }
    }
    // Orbit: a quarter of a turn about the main direction keeps height and distance
    e.shape = mkfx::Shape::Ring, e.arc = 360.0f, e.count = 1, e.orbit = mkfx::Curve(0.25f);
    const std::vector<mkfx::Drawn> start = played(fx, 1e-4f, 1), turned = played(fx, 1.0f, 60);
    CHECK(start.size() == 1 && turned.size() == 1);
    CHECK(std::fabs(turned[0].position.y - 3.0f) < 1e-3f && std::fabs(std::hypot(turned[0].position.x, turned[0].position.z) - 1.0f) < 1e-3f);
    CHECK(std::fabs(turned[0].position.x * start[0].position.x + turned[0].position.z * start[0].position.z) < 0.01f); // at a right angle to where it was
    // Radial speed: out at 0.5 m/s; inward it stops at the middle
    e.orbit = mkfx::Curve(0.0f), e.radial = mkfx::Curve(0.5f);
    const std::vector<mkfx::Drawn> out = played(fx, 1.0f, 60);
    CHECK(std::fabs(std::hypot(out[0].position.x, out[0].position.z) - 1.5f) < 0.01f);
    e.radial = mkfx::Curve(-9.0f);
    const std::vector<mkfx::Drawn> in = played(fx, 1.0f, 60);
    CHECK(std::hypot(in[0].position.x, in[0].position.z) < 1e-3f);
    // Speed over life: none of the velocity moves it
    e.radial = mkfx::Curve(0.0f), e.shape = mkfx::Shape::Sphere, e.radius = 0.0f, e.speed = 4.0f, e.speedRandom = 0.0f, e.spread = 0.0f;
    e.speedScale = mkfx::Curve(0.0f);
    CHECK(std::fabs(played(fx, 1.0f, 60)[0].position.y - 3.0f) < 1e-3f);
    e.speedScale = mkfx::Curve(0.5f);
    CHECK(std::fabs(played(fx, 1.0f, 60)[0].position.y - 5.0f) < 0.01f);
    // The file keeps them, and the graphics card leaves them to the processor
    e.arc = 120.0f, e.shell = 0.5f, e.orbit = mkfx::Curve{{0.0f, 1.0f}, {1.0f, 0.0f}}, e.radial = mkfx::Curve(2.0f);
    mkfx::Effect back;
    std::vector<mkfx::Problem> problems, range;
    CHECK(mkfx::parse(mkfx::write(fx), back, &problems, &range) && problems.empty() && range.empty() && back == fx);
    e.gpu = mkfx::YesNo::Yes;
    CHECK(mkfx::gpuProblem(fx, 0));
}

void flatParticles() {
    mkfx::Effect fx;
    mkfx::Emitter& e = fx.emitters[0];
    e.count = 4, e.facing = mkfx::Facing::Flat, e.speed = 0.0f, e.gravity = 0.0f;
    for (const mkfx::Drawn& d : played(fx, 0.1f, 1)) CHECK(d.flat && d.look && d.axis.y > 0.999f);
    mkfx::Effect back;
    CHECK(mkfx::parse(mkfx::write(fx), back) && back == fx && mkfx::write(fx).find("facing flat") != std::string::npos);
    e.gpu = mkfx::YesNo::Yes;
    CHECK(mkfx::gpuProblem(fx, 0));
    e.gpu = mkfx::YesNo::No, e.draw = mkfx::Draw::Stretched; // only sprites lie flat
    for (const mkfx::Drawn& d : played(fx, 0.1f, 1)) CHECK(!d.flat);
}

// A rate curve and bursts that repeat or come by chance
void emissionOverTime() {
    const std::string still = "  lifetime 10\n  lifetimeRandom 0\n  speed 0\n  gravity 0\n  drag 0\n  radius 0\n  count 0\n";
    for (const int fps : {13, 60, 240}) {
        const float dt = 1.0f / static_cast<float>(fps);
        const auto after = [&](const std::string& body, float seconds, bool hold = false) {
            mkfx::Simulation sim;
            const uint32_t fx = sim.add(effectOf("emitter a\n" + still + body));
            if (hold) sim.play(fx, {});
            else sim.spawn(fx, {});
            for (int i = 0; i < static_cast<int>(std::lround(seconds / dt)); ++i) sim.step(dt);
            return static_cast<int>(sim.particles().size());
        };
        CHECK(after("  rate 40\n  rateOverTime 0 1 hold, 0.5 0\n", 2.0f) == 20);
        CHECK(std::abs(after("  rate 40\n  rateOverTime 0 1, 0.5 0\n", 2.0f) - 10) <= 1);
        CHECK(std::abs(after("  rate 40\n  rateOverTime 0 0, 1 1\n", 2.0f) - 20) <= 1); // half of 40 in all
        CHECK(after("  rate 40\n  rateOverTime 0.5\n", 2.0f) == 20);
        CHECK(after("  rate 40\n  rateOverTime 0\n", 2.0f) == 0);
        CHECK(after("  bursts 0.1 2 every 0.25\n", 2.0f) == 8);      // 0.1, 0.35, 0.6, 0.85
        CHECK(after("  bursts 0 2 every 0.25\n", 2.0f) == 8);        // not one at the very end
        CHECK(after("  bursts 0.1 2 every 0.25 x3\n", 2.0f) == 6);
        CHECK(after("  bursts 0 1 every 0.5\n  loop yes\n", 2.2f, true) == 5); // 0, .5, 1, 1.5, 2
        CHECK(after("  bursts 0.5 3 0%\n", 2.0f) == 0);
        CHECK(after("  bursts 0.5 3 100%\n", 2.0f) == 3);
    }
    // By chance: about that share, and the same again in another simulation at another frame rate
    const auto many = [](float dt) {
        mkfx::Simulation sim;
        sim.play(sim.add(effectOf("emitter a\n  count 0\n  lifetime 100\n  lifetimeRandom 0\n  loop yes\n  duration 10\n  bursts 0 1 every 0.1 25%\n")), {});
        for (int i = 0; i < static_cast<int>(std::lround(95.0f / dt)); ++i) sim.step(dt);
        return static_cast<int>(sim.particles().size());
    };
    const int quarter = many(1.0f / 60.0f);
    CHECK(quarter > 180 && quarter < 300 && std::abs(many(1.0f / 30.0f) - quarter) <= 1);
    // A chance takes no random number: the other effects' particles stay where they were
    const auto places = [](const char* extra) {
        mkfx::Simulation sim;
        const uint32_t gate = sim.add(effectOf(std::string("emitter a\n  count 0\n") + extra));
        const uint32_t other = sim.add(effectOf("emitter b\n  count 8\n"));
        sim.spawn(gate, {});
        sim.spawn(other, {});
        sim.step(0.1f);
        std::vector<float> out;
        for (const mkfx::Particle& p : sim.particles()) out.push_back(p.position.x);
        return out;
    };
    CHECK(places("") == places("  bursts 0 5 0%\n"));

    // The file keeps them, and refuses what says nothing
    const mkfx::Effect fx = effectOf("emitter a\n  rate 3\n  rateOverTime 0 0, 1 2\n  bursts 0 5 every 0.5 x3 40%, 0.7 2 every 0.1, 0.9 1 12.5%\n");
    CHECK(fx.emitters[0].bursts == (std::vector<mkfx::Burst>{{0.0f, 5, 0.5f, 3, 40.0f}, {0.7f, 2, 0.1f}, {0.9f, 1, 0.0f, 0, 12.5f}}));
    mkfx::Effect back;
    std::vector<mkfx::Problem> problems;
    CHECK(mkfx::parse(mkfx::write(fx), back, &problems) && problems.empty() && back == fx);
    for (const char* bad : {"0 1 every 0", "0 1 every", "0 1 x2", "0 1 every 1 x0", "0 1 101%", "0 1 50% every 1", "0 1 soon"}) {
        mkfx::Effect none;
        std::vector<mkfx::Problem> why;
        mkfx::parse(std::string("@format effect 2\n\nemitter a\n  bursts ") + bad + "\n", none, &why);
        CHECK(!why.empty() && none.emitters[0].bursts.empty());
    }
    CHECK(mkfx::burstFirings({0.0f, 1, 0.25f}, 1.0f) == 4 && mkfx::burstFirings({1.0f, 1, 0.25f}, 1.0f) == 1 && mkfx::burstFirings({2.0f, 1}, 1.0f) == 0);

    // A trail behind a living particle follows the curve too
    mkfx::Simulation sim;
    sim.spawn(sim.add(effectOf("emitter head\n" + std::string("  lifetime 2\n  lifetimeRandom 0\n  count 1\n") +
                               "emitter tail\n  from head\n  when birth\n  lifetime 10\n  lifetimeRandom 0\n  count 0\n  rate 40\n  rateOverTime 0 1 hold, 0.5 0\n")), {});
    for (int i = 0; i < 90; ++i) sim.step(1.0f / 60.0f);
    CHECK(sim.particles().size() == 21); // the head and 20
}

// A sprite's height apart from its width, how a mesh particle is turned, and the shapes in the way
void heights() {
    mkfx::Effect fx;
    mkfx::Emitter& e = fx.emitters[0];
    e.count = 3, e.speed = 0.0f, e.gravity = 0.0f, e.size = 0.4f, e.radius = 0.0f, e.lifetime = 10.0f, e.lifetimeRandom = 0.0f;
    CHECK(!mkfx::hasLook(e) && !mkfx::hasHeight(e));
    e.aspect = 3.0f;
    CHECK(mkfx::hasLook(e));
    for (const mkfx::Drawn& d : played(fx, 0.1f, 1)) CHECK(d.tall && d.look && near(d.size, 0.4f, 1e-4f) && near(d.sizeEnd, 1.2f, 1e-4f));
    mkfx::Effect back;
    std::vector<mkfx::Problem> problems, range;
    CHECK(mkfx::write(fx).find("aspect 3") != std::string::npos && mkfx::parse(mkfx::write(fx), back, &problems, &range) && problems.empty() && range.empty() && back == fx);
    CHECK(mkfx::parse("@format effect 2\nemitter a\n  aspect -1\n", back, &problems, &range) && !range.empty());
    e.gpu = mkfx::YesNo::Yes;
    CHECK(mkfx::gpuProblem(fx, 0));
    e.gpu = mkfx::YesNo::No, e.draw = mkfx::Draw::Stretched; // only sprites
    for (const mkfx::Drawn& d : played(fx, 0.1f, 1)) CHECK(!d.tall);
}

// Where a turn takes a direction
mkfx::Vec3 turned(const mkfx::Drawn& d, mkfx::Vec3 v) { return mkfx::rotate(d.turn, v); }

void meshTurns() {
    mkfx::Effect fx;
    mkfx::Emitter& e = fx.emitters[0];
    e.count = 4, e.draw = mkfx::Draw::Mesh, e.model = "rock.glb", e.speed = 2.0f, e.speedRandom = 0.0f, e.gravity = 0.0f, e.drag = 0.0f, e.spread = 0.0f;
    e.direction = {1.0f, 0.0f, 0.0f};
    const auto is = [](mkfx::Vec3 a, mkfx::Vec3 b) { return near(a.x, b.x, 1e-3f) && near(a.y, b.y, 1e-3f) && near(a.z, b.z, 1e-3f); };
    // Along its way: the model's up points where it goes
    e.orient = mkfx::Orient::Velocity, e.upright = mkfx::YesNo::Yes;
    for (const mkfx::Drawn& d : played(fx, 0.1f, 1)) CHECK(is(turned(d, {0, 1, 0}), {1, 0, 0}));
    e.direction = {0.0f, -1.0f, 0.0f};
    for (const mkfx::Drawn& d : played(fx, 0.1f, 1)) CHECK(is(turned(d, {0, 1, 0}), {0, -1, 0}));
    // Fixed, upright: exactly the model's angle. About x by 90 brings up to z
    e.orient = mkfx::Orient::Fixed, e.meshAngle = {90.0f, 0.0f, 0.0f};
    for (const mkfx::Drawn& d : played(fx, 0.1f, 1)) CHECK(is(turned(d, {0, 1, 0}), {0, 0, 1}));
    e.meshAngle = {90.0f, 90.0f, 0.0f}; // then about y: z goes to x
    for (const mkfx::Drawn& d : played(fx, 0.1f, 1)) CHECK(is(turned(d, {0, 1, 0}), {1, 0, 0}));
    // Not upright: each is turned about the effect's up by chance, so its up stays up
    e.upright = mkfx::YesNo::No, e.meshAngle = {};
    const std::vector<mkfx::Drawn> spun = played(fx, 0.1f, 1);
    for (const mkfx::Drawn& d : spun) CHECK(is(turned(d, {0, 1, 0}), {0, 1, 0}));
    CHECK(spun.size() == 4 && !(spun[0].turn == spun[1].turn));
    mkfx::Effect back;
    e.meshAngle = {0.0f, 45.0f, 0.0f};
    CHECK(mkfx::write(fx).find("orient fixed") != std::string::npos && mkfx::parse(mkfx::write(fx), back) && back == fx);
    // Left as it is: the tumble of before
    const mkfx::Emitter plain;
    CHECK(plain.orient == mkfx::Orient::Tumble && plain.meshAngle == mkfx::Vec3{});
}

void colliders() {
    mkfx::Effect fx;
    mkfx::Emitter& e = fx.emitters[0];
    e.count = 1, e.speed = 4.0f, e.speedRandom = 0.0f, e.gravity = 0.0f, e.drag = 0.0f, e.spread = 0.0f, e.radius = 0.0f, e.direction = {1.0f, 0.0f, 0.0f};
    e.lifetime = 10.0f, e.lifetimeRandom = 0.0f, e.bounce = 1.0f, e.friction = 0.0f;
    const auto one = [&](mkfx::Collider::Shape shape, mkfx::Vec3 at, mkfx::Vec3 size, bool kill) { e.colliders = {{shape, at, size, kill}}; };
    // Without one it is 4 m away after a second; off a wall at 2 m it is back where it started
    using Shape = mkfx::Collider::Shape;
    for (const Shape shape : {Shape::Plane, Shape::Sphere, Shape::Box}) {
        const mkfx::Vec3 at{shape == Shape::Plane ? 2.0f : 2.5f, 0.0f, 0.0f};
        const mkfx::Vec3 size = shape == Shape::Plane ? mkfx::Vec3{-1, 0, 0} : shape == Shape::Sphere ? mkfx::Vec3{0.5f, 0, 0} : mkfx::Vec3{1, 1, 1};
        one(shape, at, size, false);
        const std::vector<mkfx::Drawn> off = played(fx, 1.0f, 60);
        CHECK(off.size() == 1 && near(off[0].position.x, 0.0f, 0.1f) && near(off[0].position.y, 0.0f, 1e-3f));
        one(shape, at, size, true);
        CHECK(played(fx, 0.4f, 24).size() == 1 && played(fx, 0.6f, 36).empty());
        // A fast one doesn't go through a thin one
        e.speed = 400.0f;
        one(shape, at, shape == Shape::Plane ? size : shape == Shape::Sphere ? mkfx::Vec3{0.02f, 0, 0} : mkfx::Vec3{0.02f, 1, 1}, true);
        CHECK(played(fx, 0.1f, 2).empty());
        e.speed = 4.0f;
    }
    // Born inside: a kill volume takes it at once, a solid one lets it out
    one(Shape::Box, {0, 0, 0}, {2, 2, 2}, true);
    CHECK(played(fx, 0.1f, 1).empty());
    one(Shape::Box, {0, 0, 0}, {2, 2, 2}, false);
    CHECK(near(played(fx, 1.0f, 60)[0].position.x, 4.0f, 0.01f));
    // Falling onto a box it comes to rest on top
    e.direction = {0.0f, -1.0f, 0.0f}, e.speed = 0.0f, e.gravity = 10.0f, e.bounce = 0.0f;
    one(Shape::Box, {0, -1.0f, 0}, {1, 1, 1}, false);
    CHECK(near(played(fx, 3.0f, 180)[0].position.y, -0.5f, 0.02f));
    one(Shape::Sphere, {0, -1.0f, 0}, {0.5f, 0, 0}, false);
    CHECK(near(played(fx, 3.0f, 180)[0].position.y, -0.5f, 0.02f));
    // They are from the effect's place and turn with it, for both spaces
    e.direction = {1.0f, 0.0f, 0.0f}, e.speed = 4.0f, e.gravity = 0.0f;
    one(Shape::Plane, {2, 0, 0}, {-1, 0, 0}, true);
    for (const mkfx::Space space : {mkfx::Space::World, mkfx::Space::Local}) {
        e.space = space;
        mkfx::Simulation sim;
        const uint32_t index = sim.add(fx);
        sim.play(index, {10.0f, 0.0f, 0.0f}, {0.0f, 0.70710678f, 0.0f, 0.70710678f}); // a quarter turn about y: x goes to -z
        for (int i = 0; i < 24; ++i) sim.step(1.0f / 60.0f);
        CHECK(sim.particles().size() == 1);
        for (int i = 0; i < 12; ++i) sim.step(1.0f / 60.0f);
        CHECK(sim.particles().empty());
    }
    e.space = mkfx::Space::World;
    // The file keeps them, and what is not one is said
    e.colliders = {{Shape::Plane, {0, -1, 0}, {0, 1, 0}, false}, {Shape::Sphere, {1, 2, 3}, {0.5f, 0, 0}, true}, {Shape::Box, {0, 0, 0}, {1, 2, 3}, false}};
    const std::string text = mkfx::write(fx);
    CHECK(text.find("colliders plane 0 -1 0 0 1 0, sphere 1 2 3 0.5 kill, box 0 0 0 1 2 3\n") != std::string::npos);
    mkfx::Effect back;
    std::vector<mkfx::Problem> problems;
    CHECK(mkfx::parse(text, back, &problems) && problems.empty() && back == fx);
    for (const char* bad : {"plane 0 0 0 0 0 0", "sphere 0 0 0 -1", "box 0 0 0 1 1", "cylinder 0 0 0 1", "sphere 0 0 0 1 dead"}) {
        problems.clear();
        CHECK(mkfx::parse("@format effect 2\nemitter a\n  colliders " + std::string(bad) + "\n", back, &problems) && !problems.empty() && back.emitters[0].colliders.empty());
    }
    e.gpu = mkfx::YesNo::Yes;
    CHECK(mkfx::gpuProblem(fx, 0));
    e.gpu = mkfx::YesNo::No;
    // Bounce is theirs too; a hit plays what waits for one
    CHECK(mkfx::shown(e, *mkfx::findField("bounce")) && !mkfx::shown(e, *mkfx::findField("floor")));
    fx.emitters.resize(2);
    mkfx::Emitter& first = fx.emitters[0];
    first.colliders = {{Shape::Plane, {2, 0, 0}, {-1, 0, 0}, true}};
    mkfx::Emitter& splash = fx.emitters[1];
    splash.name = "splash", splash.from = "main", splash.when = mkfx::When::Collision, splash.count = 5, splash.speed = 0.0f, splash.lifetime = 10.0f, splash.lifetimeRandom = 0.0f;
    std::vector<mkfx::Problem> range;
    CHECK(mkfx::parse(mkfx::write(fx), back, &problems, &range) && range.empty());
    CHECK(played(fx, 1.0f, 60).size() == 5);
    // Resize moves and grows them; a plane keeps its direction
    mkfx::Effect big = fx;
    big.emitters[0].colliders = {{Shape::Plane, {1, 0, 0}, {0, 1, 0}, false}, {Shape::Sphere, {1, 0, 0}, {0.5f, 0, 0}, false}};
    mkfx::tool::resize(big, 2.0f);
    CHECK(big.emitters[0].colliders[0].at.x == 2.0f && big.emitters[0].colliders[0].size.y == 1.0f && big.emitters[0].colliders[1].size.x == 1.0f);
}

int main() {
    heights();
    meshTurns();
    colliders();
    editNames();
    oldFiles();
    comments();
    format2();
    curves();
    pcg();
    particles();
    emitters();
    emission();
    emissionOverTime();
    shapes();
    forces();
    collisions();
    played();
    handles();
    limits();
    bases();
    cost();
    presets();
    pictures();
    projectParts();
    upright();
    undoAfterSave();
    openBases();
    burstEdits();
    looks();
    graphicsCard();
    engineParticles();
    outOfRange();
    renames();
    writes();
    library();
    transforms();
    shapedMotion();
    flatParticles();
    std::printf(g_failed ? "mkfx_tests: %d failed\n" : "mkfx_tests: ok\n", g_failed);
    return g_failed ? 1 : 0;
}
