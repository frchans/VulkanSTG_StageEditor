#pragma once

// Small platform helpers shared by main(), the editor app and the headless
// content checks: executable location, default content-root discovery and
// formatting helpers.

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace vstg::stage_editor {

// Directory containing the running executable (empty when it cannot be found).
[[nodiscard]] std::filesystem::path executableDirectory();

// Ordered candidates for the bundled demo content. The directory containing a
// game.json is preferred; the compiled-in source path is tried before the
// build-tree and current-working-directory fallbacks.
[[nodiscard]] std::vector<std::filesystem::path> contentRootCandidates();

// Returns the first existing candidate containing game.json, or the compiled-in
// source content directory when nothing is found (so error messages are useful).
[[nodiscard]] std::filesystem::path defaultContentRoot();

// True when `directory` contains a readable game.json.
[[nodiscard]] bool looksLikeContentRoot(const std::filesystem::path& directory);

// Human readable list of candidates, used by the error dialog and --help output.
[[nodiscard]] std::string contentRootCandidateList();

[[nodiscard]] std::string formatTick(int tick);            // "12.34s (740 ticks)"
[[nodiscard]] std::string formatSeed(std::uint64_t seed);  // "0x853c49e6748fea9b"
[[nodiscard]] std::string formatNumber(long long value);   // 1'234'567 grouping

} // namespace vstg::stage_editor
