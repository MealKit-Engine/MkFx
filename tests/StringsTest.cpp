// Every tr("...")/trf("...")/trn("...") text and panel title in tool/*.cpp, and the names the library gives its fields and presets, have
// their Korean line in tool/Strings.cpp (engine docs/TOOL_DESIGN.md section 4: every visible string goes through tr())
#include "Strings.h"
#include "mkfx/Effect.h"
#include "mkfx/Presets.h"

#include <mkkit/StringsTest.h>

int main() {
    int missing = 0;
    const auto need = [&](const char* text) {
        if (mkfx::tool::hasTranslation(text)) return;
        std::printf("  FAIL mkfx: no Korean for \"%s\"\n", text);
        ++missing;
    };
    for (const mkfx::Field& f : mkfx::fields()) need(f.label), need(f.tooltip), need(f.group);
    for (const mkfx::Preset& p : mkfx::presets()) need(p.name);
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
    return mkkit::checkStrings(TOOL_SOURCE_DIR, &mkfx::tool::hasTranslation, 10) || missing;
}
