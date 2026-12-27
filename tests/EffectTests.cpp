// mkfx: .fx text of both formats (tests/data holds format 1 files the engine wrote), curves, and the particle update.
#include "Doc.h"
#include "ProjectFiles.h"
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

void uses() {
    const char* text = "@format feedback 1\n\nreaction Hit\n  sound spark\n  effect spark\r\n  effect  spark \n  effect sparkle\n# effect spark\n  effectspark\n effect spark";
    CHECK(mkfx::countUses(text, "spark") == 3);
    CHECK(mkfx::countUses(text, "sparkle") == 1);
    CHECK(mkfx::countUses(text, "dust") == 0 && mkfx::countUses("", "spark") == 0);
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
    CHECK(p.size() == 2 && p[0].line == 2 && p[0].message == "count 20000 is out of range (1 to 16384)" && p[1].message == "lifetime 0 is out of range (0.01 or more)");
    CHECK(check(mkfx::write({})).empty());
    for (const mkfx::Preset& preset : mkfx::presets()) CHECK(check(mkfx::write(preset.fx)).empty());
}

void renames() {
    std::string text = "# effect spark\nreaction Hit\r\n  effect spark\r\n\teffect  spark \n  effect sparkle\n  sound spark\n  effect spark";
    CHECK(mkfx::renameUses(text, "spark", "big_spark") == 3);
    CHECK(text == "# effect spark\nreaction Hit\r\n  effect big_spark\r\n\teffect  big_spark \n  effect sparkle\n  sound spark\n  effect big_spark");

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
    CHECK(mkcontract::writeFile(path("effects/spark.fx"), "count 3\n") && mkcontract::writeFile(path("effects/dust.fx"), "count 4\n"));
    CHECK(mkcontract::writeFile(path("game.feedback"), first) && mkcontract::writeFile(path("more/z.feedback"), second));
    CHECK(mkfx::tool::countProjectUses(project, "spark") == 2);

    mkfx::tool::Renamed done = renameEffect(project, "spark", "dust");
    CHECK(!done.ok && done.taken && read("effects/spark.fx") == "count 3\n" && read("effects/dust.fx") == "count 4\n" && read("game.feedback") == first);
    done = renameEffect(project, "spark", "flash");
    CHECK(done.ok && done.lines == 2 && read("effects/flash.fx") == "count 3\n" && !mkcontract::pathExists(path("effects/spark.fx")));
    CHECK(read("game.feedback") == "reaction Hit\n  effect flash\n" && read("more/z.feedback").find("effect dust\n\nreaction Push\n  effect flash\n") != std::string::npos);
    // The last file can't be written: everything is as before
    fs::permissions(mkcontract::pathOf(path("more/z.feedback")), fs::perms::owner_write | fs::perms::group_write | fs::perms::others_write, fs::perm_options::remove, ec);
    done = renameEffect(project, "flash", "spark");
    CHECK(!done.ok && !done.taken && !done.file.empty());
    CHECK(mkcontract::pathExists(path("effects/flash.fx")) && !mkcontract::pathExists(path("effects/spark.fx")) && read("game.feedback") == "reaction Hit\n  effect flash\n");
    fs::permissions(mkcontract::pathOf(path("more/z.feedback")), fs::perms::owner_write, fs::perm_options::add, ec);
    done = renameEffect(project, "new_one", "newer"); // not saved yet: no file, only lines (none here)
    CHECK(done.ok && done.lines == 0 && !mkcontract::pathExists(path("effects/newer.fx")));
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

} // namespace

int main() {
    oldFiles();
    comments();
    format2();
    curves();
    uses();
    pcg();
    particles();
    emitters();
    cost();
    presets();
    undoAfterSave();
    engineParticles();
    outOfRange();
    renames();
    std::printf(g_failed ? "mkfx_tests: %d failed\n" : "mkfx_tests: ok\n", g_failed);
    return g_failed ? 1 : 0;
}
