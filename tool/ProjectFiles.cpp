#include "ProjectFiles.h"

#include <mkcontract/Files.h>

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <string_view>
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

std::vector<std::string> effectNames(const std::string& project) {
    std::vector<std::string> names;
    const fs::path folder = mkcontract::pathOf(project) / "assets" / kFolder;
    std::error_code ec;
    for (fs::recursive_directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec)) {
        std::error_code ignored;
        if (!it->is_regular_file(ignored) || it->path().extension() != kExtension) continue;
        fs::path name = it->path().lexically_relative(folder);
        std::string text = mkcontract::utf8Of(name.replace_extension());
        std::replace(text.begin(), text.end(), '\\', '/');
        names.push_back(std::move(text));
    }
    std::sort(names.begin(), names.end());
    return names;
}

std::string effectFile(const std::string& project, const std::string& name) {
    return mkcontract::joinPath(project, std::string("assets/") + kFolder + "/" + name + kExtension);
}

std::vector<std::string> assetFiles(const std::string& project, const std::vector<std::string>& extensions) {
    std::vector<std::string> names;
    const fs::path folder = mkcontract::pathOf(project) / "assets";
    std::error_code ec;
    for (fs::recursive_directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec)) {
        std::string extension = mkcontract::utf8Of(it->path().extension());
        std::transform(extension.begin(), extension.end(), extension.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (std::find(extensions.begin(), extensions.end(), extension) == extensions.end()) continue;
        std::string text = mkcontract::utf8Of(it->path().lexically_relative(folder));
        std::replace(text.begin(), text.end(), '\\', '/');
        names.push_back(std::move(text));
    }
    std::sort(names.begin(), names.end());
    return names;
}

std::vector<std::string> shaderNames(const std::string& project) {
    std::vector<std::string> names;
    std::error_code ec;
    for (fs::directory_iterator it(mkcontract::pathOf(project) / "assets" / "shaders", ec), end; !ec && it != end; it.increment(ec)) {
        const std::string file = mkcontract::utf8Of(it->path().filename());
        if (file.ends_with(kShaderSuffix)) names.push_back(file.substr(0, file.size() - std::string_view(kShaderSuffix).size()));
    }
    std::sort(names.begin(), names.end());
    return names;
}

FindBase baseFiles(const std::string& project) {
    return [project](const std::string& name, std::string& text) { return mkcontract::readFile(effectFile(project, name), text); };
}

std::vector<std::string> projectEffectsFrom(const std::string& project, const std::string& name) {
    std::vector<std::string> out;
    std::string text;
    for (const std::string& effect : effectNames(project))
        if (mkcontract::readFile(effectFile(project, effect), text) && baseOf(text) == name) out.push_back(effect);
    return out;
}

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
    for (const std::string& effect : projectEffectsFrom(project, from)) {
        Change c{effectFile(project, effect), {}, {}};
        if (!mkcontract::readFile(c.file, c.before)) {
            result.file = c.file;
            return result;
        }
        c.after = c.before;
        result.effects += renameBase(c.after, from, to);
        changes.push_back(std::move(c));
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
        fs::create_directories(target.parent_path(), ec); // a new name may have a new folder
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

std::vector<mkcontract::Finding> writeFindings(const std::string& project, const std::string& file, const std::string& text) {
    std::vector<mkcontract::Finding> out;
    const std::string folder = std::string(kFolder) + "/", ending = kExtension;
    if (!file.starts_with(folder) || !file.ends_with(ending) || !validEffectName(file.substr(folder.size(), file.size() - folder.size() - ending.size())))
        return {{true, 0, "effects are assets/" + folder + "<name>" + ending + ", a name has letters, digits, _ and - only, and / after a folder"}};
    const std::string name = file.substr(folder.size(), file.size() - folder.size() - ending.size());
    const FindBase saved = baseFiles(project), now = [&](const std::string& base, std::string& read) {
        if (base != name) return saved(base, read);
        read = text;
        return true;
    };
    const auto check = [&](const std::string& effect, const std::string& of) {
        Effect fx;
        std::vector<Problem> problems, outOfRange;
        const bool ok = parse(of, fx, &problems, &outOfRange, now);
        problems.insert(problems.end(), outOfRange.begin(), outOfRange.end());
        if (!ok && problems.empty()) problems.push_back({0, "not an effect"});
        std::stable_sort(problems.begin(), problems.end(), [](const Problem& a, const Problem& b) { return a.line < b.line; });
        for (const Problem& p : problems)
            out.push_back(effect == name ? mkcontract::Finding{true, p.line, p.message} : mkcontract::Finding{true, 0, "in " + effect + ", which starts from it: " + p.message});
    };
    check(name, text);
    for (const std::string& effect : projectEffectsFrom(project, name)) {
        std::string other;
        if (effect != name && mkcontract::readFile(effectFile(project, effect), other)) check(effect, other);
    }
    return out;
}

} // namespace mkfx::tool
