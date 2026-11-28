#pragma once

// Headless content checks used by `vstg_stage_editor --validate-content` and
// `--self-test`. These never create a window, Vulkan instance or ImGui context;
// they only link the runtime data/simulation libraries.

#include <cstdint>
#include <filesystem>

namespace vstg::stage_editor {

// Loads a content root, validates every document and checks manifest
// references. Returns 0 when no validation errors were found, 1 otherwise.
int runValidateContent(const std::filesystem::path& contentRoot);

// Loads content, runs a deterministic 900-tick GameSession with autopilot
// input, round-trips a stage through a temporary file, exercises undo/redo and
// prints tick/state/hash/score. Returns 0 on success, 1 on failure.
int runSelfTest(const std::filesystem::path& contentRoot);

} // namespace vstg::stage_editor
