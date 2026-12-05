#include <Provider/ProviderLibraryEnumerator.h>

#ifdef GIRIGARA_PROVIDER_BUILD

#include <algorithm>
#include <dlfcn.h>
#include <filesystem>
#include <utility>
#include <vector>

namespace fs = std::filesystem;

namespace {

fs::path resolveTargetDirectory(std::string_view searchDir) {
    std::error_code ec;
    if (!searchDir.empty()) {
        fs::path base(searchDir);
        fs::path abiSubDir = base / "lib" / "arm64-v8a";
        if (fs::is_directory(abiSubDir, ec)) {
            return abiSubDir;
        }
        return base;
    }

    Dl_info dlInfo{};
    if (dladdr(reinterpret_cast<const void*>(&GirigaraProvider::enumerateLibraries), &dlInfo) != 0 &&
        dlInfo.dli_fname != nullptr) {
        return fs::path(dlInfo.dli_fname).parent_path();
    }

    return fs::path("lib/arm64-v8a");
}

} // namespace

namespace GirigaraProvider {

std::size_t enumerateLibraries(
    std::string_view namePrefix,
    const std::function<bool(const std::string& fullPath, const std::string& fileName)>& callback,
    std::string_view searchDir
) {
    if (!callback) {
        return 0;
    }

    const fs::path targetDir = resolveTargetDirectory(searchDir);
    std::error_code ec;
    if (!fs::is_directory(targetDir, ec)) {
        return 0;
    }

    const std::string expectedPrefix = std::string("lib") + std::string(namePrefix);
    constexpr std::string_view expectedSuffix = ".so";

    std::vector<std::pair<std::string, std::string>> matches;
    for (const auto& entry : fs::directory_iterator(targetDir, ec)) {
        if (ec) break;

        std::error_code statusEc;
        if (!entry.is_regular_file(statusEc) && !entry.is_symlink(statusEc)) {
            continue;
        }

        const std::string fileName = entry.path().filename().string();
        if (fileName.size() < expectedPrefix.size() + expectedSuffix.size()) {
            continue;
        }
        if (!fileName.starts_with(expectedPrefix) || !fileName.ends_with(expectedSuffix)) {
            continue;
        }

        matches.emplace_back(entry.path().string(), fileName);
    }

    std::sort(matches.begin(), matches.end(),
              [](const auto& a, const auto& b) { return a.second < b.second; });

    std::size_t count = 0;
    for (const auto& [fullPath, fileName] : matches) {
        ++count;
        if (!callback(fullPath, fileName)) {
            break;
        }
    }
    return count;
}

} // namespace GirigaraProvider

#endif // GIRIGARA_PROVIDER_BUILD
