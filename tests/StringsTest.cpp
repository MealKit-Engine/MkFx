// Every tr("...")/trf("...")/trn("...") text and panel title in tool/*.cpp, and the names the library gives its fields and presets, have
// their line in every strings/<code>.txt (engine docs/TOOL_DESIGN.md section 4: every visible string goes through tr())
#include "mkfx/Effect.h"
#include "mkfx/Presets.h"
#include "mkfx/Graph.h"
#include "GraphStarts.h"
#include "Library.h"
#include "Templates.h"

#include <mkkit/StringsTest.h>

int main() {
    mkkit::loadStrings({STRINGS_DIR});
    int missing = 0;
    const auto need = [&](const char* text) { missing += mkkit::checkText(text, "mkfx"); };
    for (const mkfx::Field& f : mkfx::fields()) need(f.label), need(f.tooltip), need(f.group);
    for (const mkfx::Preset& p : mkfx::tool::builtinPresets()) need(p.name);
    for (const mkfx::tool::LibraryPicture& p : mkfx::tool::libraryPictures()) need(p.name);
    for (const mkfx::GraphKind& k : mkfx::graphKinds()) need(k.label), need(k.tooltip), need(k.group);
    for (const mkfx::tool::GraphStart& s : mkfx::tool::graphStarts()) need(s.name), need(s.tooltip);
    // What the inspector says about an emitter the graphics card can't move
    const auto reason = [&](void (*edit)(mkfx::Effect&)) {
        mkfx::Effect fx;
        fx.emitters.resize(2);
        fx.emitters[0].name = "a", fx.emitters[1].name = "b", fx.emitters[0].gpu = mkfx::YesNo::Yes;
        edit(fx);
        const char* why = mkfx::gpuProblem(fx, 0);
        if (why) need(why);
        else ++missing, std::printf("  FAIL mkfx: gpuProblem has nothing to say\n");
    };
    reason([](mkfx::Effect& fx) { fx.emitters[0].from = "b"; });
    reason([](mkfx::Effect& fx) { fx.emitters[1].from = "a"; });
    reason([](mkfx::Effect& fx) { fx.emitters[0].draw = mkfx::Draw::Ribbon; });
    reason([](mkfx::Effect& fx) { fx.emitters[0].shape = mkfx::Shape::Mesh; });
    reason([](mkfx::Effect& fx) { fx.emitters[0].prewarm = 1.0f; });
    reason([](mkfx::Effect& fx) { fx.emitters[0].light = 1.0f; });
    reason([](mkfx::Effect& fx) { fx.emitters[0].sort = mkfx::Sort::Distance; });
    reason([](mkfx::Effect& fx) { fx.emitters[0].arc = 90.0f; });
    reason([](mkfx::Effect& fx) { fx.emitters[0].facing = mkfx::Facing::Flat; });
    reason([](mkfx::Effect& fx) { fx.emitters[0].orbit = mkfx::Curve(1.0f); });
    reason([](mkfx::Effect& fx) { fx.emitters[0].aspect = mkfx::Curve(2.0f); });
    reason([](mkfx::Effect& fx) { fx.emitters[0].colliders.resize(1); });
    return mkkit::checkStrings(TOOL_SOURCE_DIR, STRINGS_DIR, 10) || missing;
}
