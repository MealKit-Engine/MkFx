#include "ProjectFiles.h"

#include "mkfx/Effect.h"

#include <mkcontract/Files.h>

#include <algorithm>
#include <filesystem>
#include <system_error>
#include <vector>

namespace mkfx::tool {
namespace fs = std::filesystem;
namespace {

std::vector<std::string> feedbackFiles(const std::string& project) {
    std::vector<std::string> files;
    std::error_code ec;
    for (fs::recursive_directory_iterator it(mkcontract::pathOf(project) / "assets", ec), end; !ec && it != end; it.increment(ec))
        if (it->path().extension() == ".feedback") files.push_back(mkcontract::utf8Of(it->path()));
    std::sort(files.begin(), files.end());
    return files;
}

} // namespace

int countProjectUses(const std::string& project, const std::string& name) {
    int count = 0;
    std::string text;
    for (const std::string& file : feedbackFiles(project))
        if (mkcontract::readFile(file, text)) count += countUses(text, name);
    return count;
}

Renamed renameEffect(const std::string& project, const std::string& from, const std::string& to) {
    Renamed result;
    struct Change {
        std::string file, before, after;
    };
    std::vector<Change> changes; // everything is read before anything is written
    for (const std::string& file : feedbackFiles(project)) {
        Change c{file, {}, {}};
        if (!mkcontract::readFile(file, c.before)) {
            result.file = file;
            return result;
        }
        c.after = c.before;
        if (const int lines = renameUses(c.after, from, to)) {
            result.lines += lines;
            changes.push_back(std::move(c));
        }
    }
    const fs::path folder = mkcontract::pathOf(project) / "assets" / kFolder;
    const fs::path source = folder / mkcontract::pathOf(from + kExtension), target = folder / mkcontract::pathOf(to + kExtension);
    std::error_code ec;
    const bool moves = fs::exists(source, ec);
    // fs::rename replaces a file that is there; the same file under another case is fine (Windows, macOS)
    if (fs::exists(target, ec) && !(moves && fs::equivalent(source, target, ec))) {
        result.taken = true;
        return result;
    }
    if (moves) {
        fs::rename(source, target, ec);
        if (ec) {
            result.file = mkcontract::utf8Of(source);
            result.message = ec.message();
            return result;
        }
    }
    for (size_t i = 0; i < changes.size(); ++i) {
        if (mkcontract::writeFile(changes[i].file, changes[i].after)) continue;
        for (size_t k = 0; k < i; ++k) mkcontract::writeFile(changes[k].file, changes[k].before);
        if (moves) fs::rename(target, source, ec);
        result.file = changes[i].file;
        return result;
    }
    result.ok = true;
    return result;
}

} // namespace mkfx::tool
