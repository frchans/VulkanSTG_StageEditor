// vstg_stage_editor - Stage timeline / background / dialogue / character editor
// for the Vulkan STG ecosystem.
//
// The GUI path hosts a ToolApplication (Vulkan + GLFW + ImGui). The headless
// paths (--validate-content / --self-test) never create a window, which keeps
// them usable from CI and from the build verification script.

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

#include "AppSupport.hpp"
#include "Headless.hpp"
#include "StageEditorApp.hpp"
#include "vstg/tools/ToolApplication.hpp"

#ifndef VSTG_STAGE_EDITOR_VERSION
#define VSTG_STAGE_EDITOR_VERSION "1.0.0"
#endif

namespace {

void printUsage(const char* executable) {
    std::printf(
        "vstg_stage_editor %s - Stage Editor for the Vulkan STG ecosystem\n\n"
        "Usage: %s [options]\n\n"
        "Options:\n"
        "  --content <dir>          Content root containing game.json (overrides auto-detection).\n"
        "  --validate-content [dir] Validate every content document without opening a window.\n"
        "  --self-test [dir]        Run the headless deterministic simulation + save/load check.\n"
        "  --screenshot <png>       Open the window, save one screenshot, then exit (CI/dev).\n"
        "  --screenshot-tick <n>    Seek the preview to tick <n> before the screenshot.\n"
        "  --help, -h               Show this help text.\n"
        "  --version                Print the editor version.\n\n"
        "Default content root candidates (first game.json wins):\n%s",
        VSTG_STAGE_EDITOR_VERSION, executable, vstg::stage_editor::contentRootCandidateList().c_str());
}

bool isFlag(const char* argument) { return argument != nullptr && argument[0] == '-'; }

} // namespace

int main(int argc, char** argv) {
    namespace se = vstg::stage_editor;
    const char* executable = (argc > 0 && argv[0] != nullptr) ? argv[0] : "vstg_stage_editor";

    std::filesystem::path requestedContentRoot;
    std::filesystem::path screenshotPath;
    int screenshotTick = -1;
    int headlessMode = 0; // 1 = validate, 2 = self-test
    std::filesystem::path headlessRoot;

    for (int index = 1; index < argc; ++index) {
        const char* argument = argv[index];
        if (argument == nullptr) continue;
        if (std::strcmp(argument, "--help") == 0 || std::strcmp(argument, "-h") == 0) {
            printUsage(executable);
            return 0;
        }
        if (std::strcmp(argument, "--version") == 0) {
            std::printf("vstg_stage_editor %s\n", VSTG_STAGE_EDITOR_VERSION);
            return 0;
        }
        if (std::strcmp(argument, "--content") == 0 && index + 1 < argc) {
            requestedContentRoot = std::filesystem::path(argv[++index]);
            continue;
        }
        if (std::strcmp(argument, "--validate-content") == 0) {
            headlessMode = 1;
            if (index + 1 < argc && !isFlag(argv[index + 1])) {
                headlessRoot = std::filesystem::path(argv[++index]);
            }
            continue;
        }
        if (std::strcmp(argument, "--screenshot") == 0 && index + 1 < argc) {
            screenshotPath = std::filesystem::path(argv[++index]);
            continue;
        }
        if (std::strcmp(argument, "--screenshot-tick") == 0 && index + 1 < argc) {
            screenshotTick = std::atoi(argv[++index]);
            continue;
        }
        if (std::strcmp(argument, "--self-test") == 0) {
            headlessMode = 2;
            if (index + 1 < argc && !isFlag(argv[index + 1])) {
                headlessRoot = std::filesystem::path(argv[++index]);
            }
            continue;
        }
    }

    if (!requestedContentRoot.empty()) {
        std::filesystem::path normalized = requestedContentRoot;
        if (normalized.is_relative()) normalized = std::filesystem::absolute(normalized);
        requestedContentRoot = normalized;
    }

    if (headlessMode == 1) {
        return se::runValidateContent(headlessRoot.empty() ? requestedContentRoot : headlessRoot);
    }
    if (headlessMode == 2) {
        return se::runSelfTest(headlessRoot.empty() ? requestedContentRoot : headlessRoot);
    }

    vstg::tools::ToolConfig config;
    config.title = "Vulkan STG - Stage Editor";
    config.contentRoot = requestedContentRoot.empty() ? se::defaultContentRoot() : requestedContentRoot;
    config.windowWidth = 1600;
    config.windowHeight = 1000;
    config.logicalWidth = 960;
    config.logicalHeight = 720;
    config.vsync = true;
    config.validation = true;

    se::StageEditorApp app(std::move(config));
    if (!screenshotPath.empty()) app.requestScreenshot(screenshotPath, true, screenshotTick);

    // Strip editor-only options before handing the argument list to the Engine
    // host: ToolApplication treats stray positional arguments as a content root.
    std::vector<char*> guiArguments;
    guiArguments.reserve(static_cast<std::size_t>(argc));
    if (argc > 0) guiArguments.push_back(argv[0]);
    for (int index = 1; index < argc; ++index) {
        if (std::strcmp(argv[index], "--screenshot") == 0 && index + 1 < argc) {
            ++index;
            continue;
        }
        if (std::strcmp(argv[index], "--screenshot-tick") == 0 && index + 1 < argc) {
            ++index;
            continue;
        }
        guiArguments.push_back(argv[index]);
    }
    return app.run(static_cast<int>(guiArguments.size()), guiArguments.data());
}
