// Broken effect files and models: nothing may crash, and what was read must come out the same after it was written and read again.
// Options in mkcontract/Fuzz.h
#include "Doc.h"
#include "Model.h"
#include "Reaction.h"
#include "mkfx/Effect.h"
#include "mkfx/Sim.h"

#include <mkcontract/Files.h>
#include <mkcontract/Fuzz.h>

#include <cstdio>
#include <cstdlib>
#include <string>

using namespace mkfx;

namespace {

void must(bool ok, const char* what) {
    if (ok) return;
    std::fprintf(stderr, "wrong: %s\n", what);
    std::abort();
}

std::string file(const char* path) {
    std::string text;
    must(mkcontract::readFile(path, text), path);
    return text;
}

void readEffect(std::string_view in) {
    Effect fx, again;
    std::vector<Problem> problems, range;
    const FindBase base = [&](const std::string& name, std::string& text) { return name == "leaves" ? (text = file(MKFX_TEST_DATA "/leaves.fx"), true) : name == "self" && (text = in, true); };
    if (!parse(in, fx, &problems, &range, base)) return;
    const Effect whole = tool::standalone(fx);
    const std::string text = write(whole);
    must(parse(text, again), "a written effect can't be read");
    must(write(again) == text, "a written effect reads as another one");
    // What the game does with it
    Simulation sim;
    sim.spawn(sim.add(whole), {});
    for (int i = 0; i < 3; ++i) sim.step(0.1f);
}

void readModel(std::string_view in) {
    const std::string path = "fuzz_model.glb";
    must(mkcontract::writeFile(path, in), "cannot write the model");
    tool::Model model;
    std::string error;
    tool::loadModel(path, model, error);
}

} // namespace

std::vector<mkcontract::fuzz::Target> mkcontract::fuzz::targets() {
    const std::string all = "@format effect 2\ntags a b\nparam power 1 0 3\nparam tone #FF8800\npriority 2\ncap 4\nreach 10 40\nemitter sparks\n  count 40 * power\n  bursts 0.1 5, 0.5 9\n  size 0 0.1, 0.3 0.4 smooth, 1 0 | 0 1, 1 2\n"
                            "  gravity 4 | 9\n  color 0 #FFF0C0, 1 #FF501400 * tone\n  collide floor\n  shape box\n  shapeSize 1 2 3\n  loop yes\n  rate 20\n  noise 3\n  attract 2\n  light 1\nemitter puffs\n  from sparks\n  when collision\n  draw ribbon\n"
                            "  graph\n    node 1 step 40 0\n    node 2 formula 20 0\n    set 2 text a * sin(b) + vec(0, 1, 0)\n    node 3 curve 0 0\n    set 3 curve 0 1, 1 2 hold\n    node 4 look 40 9\n    node 5 gradient 20 9\n"
                            "    set 5 gradient 0 #FF0000, 1 #00FF00\n    node 6 age 0 9\n    link 6.life 5.x\n    link 5.color 4.color\n    link 3.value 2.a\n    link 2.result 1.force\n    node 7 birth 40 20\n    set 7 lifetime 2\n";
    return {{"effect", readEffect, {all, "@format effect 2\nbase leaves\ndrop none\norder main\nemitter main\n  count 3\n", "base self\nemitter a\n", file(MKFX_TEST_DATA "/leaves.fx"), file(MKFX_TEST_DATA "/blast.fx"),
                                    "count 10\nsizeStart 0.2\nsizeKeys 0.5 0.3\nsizeEnd 0\ncolorStart #FFFFFF\ncolorKeys 0.5 #FF0000\ncolorEnd #00000000\n"}},
            {"reactions", [](std::string_view in) { tool::readReactions(in); }, {"@format feedback 1\nrow hit\neffect spark\nsound hit\nshake 0.4\n"}},
            {"model", readModel, {file(MKFX_TEST_DATA "/../golden/assets/models/shard.glb")}}};
}

MKCONTRACT_FUZZ_MAIN
