// mkfx: .fx text read and written like the engine (tests/data holds files the engine wrote), and the particle update.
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

// The same numbers as module-feedback FeedbackTests.cpp effect_keys
void overLife() {
    mkfx::Effect fx;
    CHECK(mkfx::parse("sizeStart 0.2\nsizeEnd 0\ncolorStart #000000\ncolorEnd #C8640000\n", fx));
    CHECK(std::fabs(mkfx::sizeOverLife(fx, 0.5f) - 0.1f) < 1e-6f);
    CHECK(mkfx::colorOverLife(fx, 0.5f) == mkfx::Color::rgb(100, 50, 0, 128));
    std::vector<mkfx::Problem> p;
    CHECK(mkfx::parse("sizeKeys 0.25 1  0.5 0.6\ncolorKeys 0.5 #FFFFFF\n", fx, &p) && p.empty() && fx.sizeKeys.size() == 2 && fx.colorKeys.size() == 1);
    CHECK(mkfx::sizeOverLife(fx, 0.0f) == 0.2f && mkfx::sizeOverLife(fx, 0.25f) == 1.0f && mkfx::sizeOverLife(fx, 1.0f) == 0.0f);
    CHECK(std::fabs(mkfx::sizeOverLife(fx, 0.375f) - 0.8f) < 1e-6f && std::fabs(mkfx::sizeOverLife(fx, 0.75f) - 0.3f) < 1e-6f);
    CHECK(mkfx::colorOverLife(fx, 0.5f) == mkfx::Color::rgb(255, 255, 255) && mkfx::colorOverLife(fx, 1.0f) == fx.colorEnd);
    const std::string text = mkfx::write(fx);
    CHECK(text.find("\nsizeKeys 0.25 1 0.5 0.6\n") != std::string::npos && text.find("\ncolorKeys 0.5 #FFFFFF\n") != std::string::npos);
    mkfx::Effect back;
    CHECK(mkfx::parse(text, back) && back == fx);
    for (const char* bad : {"0.5", "0 1", "1 1", "0.5 1 0.4 1", "0.5 x", "0.5 1 0.5 2"}) {
        p.clear();
        CHECK(mkfx::parse(std::string("sizeKeys ") + bad + "\n", fx, &p) && p.size() == 1 && fx.sizeKeys.size() == 2);
    }
    CHECK(mkfx::parse("softDepth 0.4\nsizeKeys\n", fx) && fx.softDepth == 0.4f && fx.sizeKeys.empty()); // a key without a value: no keys
    CHECK(mkfx::write(fx).find("\nsoftDepth 0.4\n") != std::string::npos);
}

void cost() {
    mkfx::Effect fx;
    fx.count = 10;
    fx.lifetime = 1.0f;
    fx.lifetimeRandom = 0.0f;
    fx.sizeStart = 0.0f;
    fx.sizeEnd = 1.0f;
    mkfx::Cost c = mkfx::measureCost(fx);
    CHECK(c.particles == 10 && std::fabs(c.seconds - 1.0f) < 0.03f);
    CHECK(c.worstAt > 0.9f && c.screens > 0.15f && c.screens < 10.0f / 59.0f); // ten squares of 1 m on 59.3 m2 at the end
    fx.sizeStart = 1000.0f; // bigger than the screen: one screen each
    CHECK(std::fabs(mkfx::measureCost(fx).screens - 10.0f) < 0.01f && mkfx::measureCost(fx).worstAt == 0.0f);
    fx.count = 1000000;
    CHECK(mkfx::measureCost(fx).particles == mkfx::kMaxParticles);
    fx.count = 0;
    c = mkfx::measureCost(fx);
    CHECK(c.particles == 0 && c.screens == 0.0f && c.seconds == 0.0f);
    for (const mkfx::Preset& preset : mkfx::presets()) CHECK(mkfx::measureCost(preset.fx).screens < mkfx::kHeavyScreens);
}

void presets() {
    CHECK(mkfx::presets().size() >= 2 && mkfx::presets()[0].fx == mkfx::Effect{});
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
    mkfx::Effect effect;
    mkfx::Emitter emitter;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        std::istringstream words(line);
        std::string word;
        words >> word;
        if (word == "default" || word == "particles" || word == "p") continue; // recorded lines are made again
        out += line + "\n";
        if (word == "defaults") {
            for (const mkfx::Field& f : mkfx::fields()) {
                const std::string value = mkfx::formatValue(mkfx::Effect{}, f);
                out += std::string("default ") + f.key + (value.empty() ? "" : " " + value) + "\n";
            }
        } else if (word == "case") {
            effect = {};
            emitter = mkfx::Emitter();
        } else if (word == "fx") {
            std::vector<mkfx::Problem> p;
            CHECK(mkfx::parse(line.substr(3), effect, &p) && p.empty());
        } else if (word == "spawn") {
            Vec3 at;
            float strength = 0.0f;
            words >> at.x >> at.y >> at.z >> strength;
            emitter.spawn(effect, at, strength);
        } else if (word == "step") {
            float seconds = 0.0f;
            int times = 0;
            words >> seconds >> times;
            for (int i = 0; i < times; ++i) emitter.step(effect, seconds);
            std::vector<mkfx::Drawn> drawn;
            emitter.draw(effect, drawn);
            out += "particles " + std::to_string(drawn.size()) + "\n";
            for (size_t i = 0; i < drawn.size() && i < 12; ++i) {
                const mkfx::Drawn& d = drawn[i];
                char p[200];
                std::snprintf(p, sizeof(p), "p %.7g %.7g %.7g %.7g %.7g #%02X%02X%02X%02X %.7g %d\n", d.position.x, d.position.y, d.position.z, d.size, d.rotation, d.color.r(),
                              d.color.g(), d.color.b(), d.color.a(), d.softness, d.additive ? 1 : 0);
                out += p;
            }
        }
    }
    return out;
}

// The engine recorded the file (module-feedback FeedbackTests.cpp particles_golden): the preview gives the same particles, and an effect has
// the same fields, in the same order, with the same defaults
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
        if (mine != newest) std::printf("  tests/data/particles.golden is not module-feedback's: copy it here and change src/Sim.cpp the same way\n");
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
                             "sizeKeys 0.5 0", "sizeKeys", "direction 0 0 0"})
        CHECK(check(good).empty());
    for (const char* bad : {"count 0", "count 16385", "count 4294967297", "lifetime 0", "lifetimeRandom 1.5", "radius -1", "spread -0.1", "speedRandom 2", "sizeStart -1",
                            "sizeEnd -0.5", "sizeKeys 0.2 1 0.5 -1", "softness 1.01", "softDepth 66", "speed inf", "direction 0 nan 0"})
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
    docs[0].fx.count = 99;
    docs[0].saved = docs[0].fx; // saved
    docs[0].time = 200;
    const std::vector<Doc> before = docs;
    docs = step;
    CHECK(!docs[0].dirty()); // the snapshot alone looks saved
    mkfx::tool::keepFileState(docs, before);
    CHECK(docs[0].fx.count == step[0].fx.count);
    CHECK(docs[0].saved.count == 99 && docs[0].time == 200 && docs[0].dirty());
    // An effect the step brings back has no newer state to take
    std::vector<Doc> back{doc};
    mkfx::tool::keepFileState(back, {});
    CHECK(back[0].time == 100);
}

} // namespace

int main() {
    engineFiles();
    problems();
    uses();
    pcg();
    particles();
    overLife();
    cost();
    presets();
    undoAfterSave();
    engineParticles();
    outOfRange();
    renames();
    std::printf(g_failed ? "mkfx_tests: %d failed\n" : "mkfx_tests: ok\n", g_failed);
    return g_failed ? 1 : 0;
}
