#include "AppSupport.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <sstream>

#if defined(_WIN32)
#include <windows.h>
#elif defined(__APPLE__)
#include <mach-o/dyld.h>
#endif

#ifndef VSTG_STAGE_EDITOR_SOURCE_CONTENT_DIR
#define VSTG_STAGE_EDITOR_SOURCE_CONTENT_DIR ""
#endif

namespace vstg::stage_editor {

std::filesystem::path executableDirectory() {
    std::error_code error;
#if defined(_WIN32)
    wchar_t buffer[32768]{};
    const DWORD length = GetModuleFileNameW(nullptr, buffer, static_cast<DWORD>(sizeof(buffer) / sizeof(buffer[0])));
    if (length > 0 && length < static_cast<DWORD>(sizeof(buffer) / sizeof(buffer[0]))) {
        return std::filesystem::path(buffer).parent_path();
    }
#elif defined(__APPLE__)
    std::uint32_t size = 0;
    _NSGetExecutablePath(nullptr, &size);
    std::string buffer(size > 0 ? size : 4096, '\0');
    if (_NSGetExecutablePath(buffer.data(), &size) == 0) {
        std::filesystem::path path = std::filesystem::weakly_canonical(buffer.c_str(), error);
        if (!error) return path.parent_path();
    }
#elif defined(__linux__)
    const std::filesystem::path self = std::filesystem::read_symlink("/proc/self/exe", error);
    if (!error) return self.parent_path();
#endif
    (void)error;
    return {};
}

std::vector<std::filesystem::path> contentRootCandidates() {
    std::vector<std::filesystem::path> candidates;

    const std::filesystem::path exeDir = executableDirectory();
    const std::filesystem::path cwd = std::filesystem::current_path();

#if defined(VSTG_STAGE_EDITOR_SOURCE_CONTENT_DIR)
    const std::filesystem::path compiledSource{VSTG_STAGE_EDITOR_SOURCE_CONTENT_DIR};
    if (!compiledSource.empty()) candidates.push_back(compiledSource);
#endif

    if (!exeDir.empty()) {
        candidates.push_back(exeDir / "assets" / "content");
        candidates.push_back(exeDir.parent_path() / "assets" / "content");
        candidates.push_back(exeDir.parent_path().parent_path() / "assets" / "content");
        candidates.push_back(exeDir.parent_path().parent_path().parent_path() / "assets" / "content");
        candidates.push_back(exeDir.parent_path() / "share" / "vstg_stage_editor" / "content");
        candidates.push_back(exeDir / ".." / "share" / "vstg_stage_editor" / "content");
    }
    candidates.push_back(cwd / "assets" / "content");
    candidates.push_back(cwd / "VulknaSTG_StageEditor" / "assets" / "content");
    candidates.push_back(cwd.parent_path() / "assets" / "content");
    candidates.push_back(cwd.parent_path() / "VulknaSTG_StageEditor" / "assets" / "content");
    return candidates;
}

bool looksLikeContentRoot(const std::filesystem::path& directory) {
    if (directory.empty()) return false;
    std::error_code error;
    return std::filesystem::is_regular_file(directory / "game.json", error);
}

std::filesystem::path defaultContentRoot() {
    const std::vector<std::filesystem::path> candidates = contentRootCandidates();
    for (const std::filesystem::path& candidate : candidates) {
        if (looksLikeContentRoot(candidate)) return candidate;
    }
    return candidates.empty() ? std::filesystem::path{} : candidates.front();
}

std::string contentRootCandidateList() {
    std::ostringstream out;
    for (const std::filesystem::path& candidate : contentRootCandidates()) {
        out << "  - " << candidate.string() << '\n';
    }
    return out.str();
}

std::string formatTick(int tick) {
    if (tick < 0) tick = 0;
    const double seconds = static_cast<double>(tick) / 60.0;
    char buffer[64]{};
    std::snprintf(buffer, sizeof(buffer), "%.2fs (%d ticks)", seconds, tick);
    return buffer;
}

std::string formatSeed(std::uint64_t seed) {
    char buffer[32]{};
    std::snprintf(buffer, sizeof(buffer), "0x%016llx", static_cast<unsigned long long>(seed));
    return buffer;
}

std::string formatNumber(long long value) {
    std::string digits = std::to_string(value < 0 ? -value : value);
    std::string grouped;
    int counter = 0;
    for (auto iterator = digits.rbegin(); iterator != digits.rend(); ++iterator) {
        if (counter != 0 && counter % 3 == 0) grouped.push_back(',');
        grouped.push_back(*iterator);
        ++counter;
    }
    if (value < 0) grouped.push_back('-');
    std::reverse(grouped.begin(), grouped.end());
    return grouped;
}

} // namespace vstg::stage_editor
