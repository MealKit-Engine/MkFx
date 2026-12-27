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
    return mkkit::checkStrings(TOOL_SOURCE_DIR, &mkfx::tool::hasTranslation, 10) || missing;
}
