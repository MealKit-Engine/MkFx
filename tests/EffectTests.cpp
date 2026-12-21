// mkfx: .fx text read and written like the engine (tests/data holds files the engine wrote), and the particle update.
#include "mkfx/Effect.h"
#include "mkfx/Sim.h"

#include <cmath>
#include <cstdio>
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

void engineFiles() {
    mkfx::Effect blast;
    std::vector<mkfx::Problem> problems;
    CHECK(mkfx::parse(readData("blast.fx"), blast, &problems));
    CHECK(problems.empty());
    CHECK(blast.count == 60);
    CHECK(blast.lifetime == 0.55f);
    CHECK(blast.colorStart.value == mkfx::Color::rgb(0xFF, 0xE6, 0xA0).value);
    CHECK(blast.colorEnd.value == mkfx::Color::rgb(0xFF, 0x3C, 0x0A, 0).value);
    CHECK(blast.spin == 0.0f); // not in the file (older than the field): the default
    CHECK(blast.additive);

    mkfx::Effect leaves;
    CHECK(mkfx::parse(readData("leaves.fx"), leaves, &problems) && problems.empty());
    CHECK(leaves.spin == 1.2f && !leaves.additive);

    // Written like the engine's saveTextFile: every field, shortest floats, #RRGGBB when opaque
    const std::string text = mkfx::write(blast);
    CHECK(text.find("@format effect 1\n") != std::string::npos);
    CHECK(text.find("\nlifetime 0.55\n") != std::string::npos);
    CHECK(text.find("\ndirection 0 1 0\n") != std::string::npos);
    CHECK(text.find("\ncolorStart #FFE6A0\n") != std::string::npos);
    CHECK(text.find("\ncolorEnd #FF3C0A00\n") != std::string::npos);
    CHECK(text.find("\nspin 0\n") != std::string::npos);
    mkfx::Effect back;
    CHECK(mkfx::parse(text, back) && back == blast);
    mkfx::Effect defaults, readDefaults;
    CHECK(mkfx::parse(mkfx::write(defaults), readDefaults) && readDefaults == defaults);
}

void problems() {
    mkfx::Effect fx;
    std::vector<mkfx::Problem> p;
    CHECK(mkfx::parse("@format effect 1\ncount 10\nsparkle 3\nspeed fast\n  # note\n", fx, &p));
    CHECK(fx.count == 10 && fx.speed == 4.0f);
    CHECK(p.size() == 2 && p[0].line == 3 && p[1].line == 4);
    p.clear();
    CHECK(!mkfx::parse("@format feedback 1\n", fx, &p) && p.size() == 1);
    p.clear();
    CHECK(mkfx::parse("@format effect 2\ncount 3\n", fx, &p) && fx.count == 3 && p.size() == 1);
    CHECK(mkfx::validName("spark_2-big") && !mkfx::validName("a b") && !mkfx::validName("") && !mkfx::validName("../x"));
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

void particles() {
    mkfx::Effect fx;
    CHECK(mkfx::parse(readData("blast.fx"), fx));
    mkfx::Emitter a, b;
    a.spawn(fx, {0, 0, 0}, 1.0f);
    b.spawn(fx, {0, 0, 0}, 1.0f);
    CHECK(a.sparks().size() == 60);
    for (size_t i = 0; i < a.sparks().size(); ++i) {
        CHECK(a.sparks()[i].position.x == b.sparks()[i].position.x);
        CHECK(a.sparks()[i].velocity.y == b.sparks()[i].velocity.y);
        const mkfx::Vec3 p = a.sparks()[i].position;
        CHECK(std::sqrt(p.x * p.x + p.y * p.y + p.z * p.z) <= fx.radius + 1e-5f); // inside the start sphere
        CHECK(a.sparks()[i].lifetime <= fx.lifetime && a.sparks()[i].lifetime >= fx.lifetime * (1.0f - fx.lifetimeRandom) - 1e-5f);
    }
    mkfx::Emitter half;
    half.spawn(fx, {0, 0, 0}, 0.5f);
    CHECK(half.sparks().size() == 30); // strength scales the count
    // Gravity pulls down; all are gone after the longest lifetime
    std::vector<mkfx::Drawn> drawn;
    a.step(fx, 0.1f);
    a.draw(fx, drawn);
    CHECK(!drawn.empty() && drawn[0].additive && drawn[0].size < fx.sizeStart && drawn[0].size > fx.sizeEnd);
    for (int i = 0; i < 10; ++i) a.step(fx, 0.05f);
    CHECK(a.sparks().empty());
    CHECK(mkfx::mixColor(fx.colorStart, fx.colorEnd, 0.0f) == fx.colorStart.value);
    CHECK(mkfx::mixColor(fx.colorStart, fx.colorEnd, 1.0f) == fx.colorEnd.value);
}

} // namespace

int main() {
    engineFiles();
    problems();
    uses();
    pcg();
    particles();
    std::printf(g_failed ? "mkfx_tests: %d failed\n" : "mkfx_tests: ok\n", g_failed);
    return g_failed ? 1 : 0;
}
