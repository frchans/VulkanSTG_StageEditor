#include "Headless.hpp"

#include <cstdio>
#include <exception>
#include <string>
#include <utility>
#include <vector>

#include "AppSupport.hpp"
#include "PreviewInput.hpp"
#include "StageDocument.hpp"
#include "vstg/data/ContentDatabase.hpp"
#include "vstg/stg/Simulation.hpp"

namespace vstg::stage_editor {
namespace {

const char* severityTag(IssueSeverity severity) {
    switch (severity) {
    case IssueSeverity::Info: return "INFO";
    case IssueSeverity::Warning: return "WARN";
    case IssueSeverity::Error: return "ERROR";
    }
    return "ERROR";
}

int printIssues(const std::vector<ValidationIssue>& issues, const std::string& scope) {
    int errors = 0;
    for (const ValidationIssue& issue : issues) {
        if (issue.severity == IssueSeverity::Error) ++errors;
        std::printf("  %-5s %s: %s\n", severityTag(issue.severity), scope.c_str(), issue.message.c_str());
    }
    return errors;
}

void printLoadedSummary(const data::ContentDatabase& content) {
    const data::GameManifest& manifest = content.manifest();
    std::printf("manifest     : %s \"%s\" (logical %dx%d @ %d Hz)\n", manifest.id.c_str(), manifest.title.c_str(),
                manifest.logicalWidth, manifest.logicalHeight, manifest.tickRate);
    std::printf("documents    : %zu characters, %zu backgrounds, %zu dialogue, %zu patterns, %zu stages\n",
                content.characterIds().size(), content.backgroundIds().size(), content.dialogueIds().size(),
                content.patternIds().size(), content.stageIds().size());
}

int validateManifestReferences(const data::ContentDatabase& content) {
    int errors = 0;
    for (const std::string& id : content.manifest().characters) {
        if (content.findCharacter(id) == nullptr) {
            std::printf("  ERROR manifest: character '%s' is listed in game.json but missing in characters/.\n",
                        id.c_str());
            ++errors;
        }
    }
    for (const std::string& id : content.manifest().stages) {
        if (content.findStage(id) == nullptr) {
            std::printf("  ERROR manifest: stage '%s' is listed in game.json but missing in stages/.\n", id.c_str());
            ++errors;
        }
    }
    return errors;
}

const char* sessionStateName(stg::SessionState state) {
    switch (state) {
    case stg::SessionState::Playing: return "Playing";
    case stg::SessionState::StageClear: return "StageClear";
    case stg::SessionState::GameOver: return "GameOver";
    }
    return "Unknown";
}

struct SessionSummary {
    int tick{0};
    std::uint32_t hash{0};
    int score{0};
    std::size_t bullets{0};
    stg::SessionState state{stg::SessionState::Playing};
    bool bossActive{false};
};

bool simulate(const data::ContentDatabase& content, const stg::SessionConfig& config, int ticks,
              SessionSummary& summary, std::string& error) {
    if (content.findStage(config.stageId) == nullptr) {
        error = "stage '" + config.stageId + "' is not loaded";
        return false;
    }
    if (content.findCharacter(config.characterId) == nullptr) {
        error = "character '" + config.characterId + "' is not loaded";
        return false;
    }
    try {
        stg::GameSession session(content, config);
        for (int tick = 0; tick < ticks; ++tick) {
            const InputFrame input = autopilotInput(tick, session.dialogueWaitingForInput());
            session.tick(input);
        }
        summary.tick = session.tickCount();
        summary.hash = session.stateHash();
        summary.score = session.score();
        summary.bullets = session.bullets().activeCount();
        summary.state = session.state();
        summary.bossActive = session.bossActive();
    } catch (const std::exception& exception) {
        error = std::string("simulation threw: ") + exception.what();
        return false;
    }
    return true;
}

std::string chooseStageId(const data::ContentDatabase& content) {
    if (!content.manifest().stages.empty()) return content.manifest().stages.front();
    return content.stageIds().empty() ? std::string{} : content.stageIds().front();
}

std::string chooseCharacterId(const data::ContentDatabase& content) {
    if (!content.manifest().characters.empty()) return content.manifest().characters.front();
    return content.characterIds().empty() ? std::string{} : content.characterIds().front();
}

} // namespace

int runValidateContent(const std::filesystem::path& contentRoot) {
    const std::filesystem::path root = contentRoot.empty() ? defaultContentRoot() : contentRoot;
    std::printf("== Vulkan STG Stage Editor content validation ==\n");
    std::printf("content root : %s\n", root.string().c_str());
    if (!looksLikeContentRoot(root)) {
        std::printf("ERROR: no game.json found. Tried:\n%s", contentRootCandidateList().c_str());
        return 1;
    }
    data::ContentDatabase content;
    std::string error;
    const bool loaded = content.load(root, &error);
    if (!loaded) {
        std::printf("ERROR: content load reported problems: %s\n", error.c_str());
    }
    if (!content.loaded()) {
        std::printf("ERROR: content database could not be initialized.\n");
        return 1;
    }
    printLoadedSummary(content);

    int errors = validateManifestReferences(content);
    const bool loadHadErrors = !loaded;
    if (loadHadErrors) ++errors;
    int warnings = 0;
    int documents = 0;

    for (const std::string& id : content.stageIds()) {
        const data::Stage* stage = content.findStage(id);
        if (stage == nullptr) continue;
        ++documents;
        const StageDocument document(*stage);
        const std::vector<ValidationIssue> issues = document.validate(content);
        errors += printIssues(issues, "stage/" + id);
        warnings += countIssues(issues, IssueSeverity::Warning);
    }
    for (const std::string& id : content.backgroundIds()) {
        const data::Background* background = content.findBackground(id);
        if (background == nullptr) continue;
        ++documents;
        const std::vector<ValidationIssue> issues = validateBackground(*background, content);
        errors += printIssues(issues, "background/" + id);
        warnings += countIssues(issues, IssueSeverity::Warning);
    }
    for (const std::string& id : content.characterIds()) {
        const data::Character* character = content.findCharacter(id);
        if (character == nullptr) continue;
        ++documents;
        const std::vector<ValidationIssue> issues = validateCharacter(*character, content);
        errors += printIssues(issues, "character/" + id);
        warnings += countIssues(issues, IssueSeverity::Warning);
    }
    for (const std::string& id : content.dialogueIds()) {
        const data::Dialogue* dialogue = content.findDialogue(id);
        if (dialogue == nullptr) continue;
        ++documents;
        const std::vector<ValidationIssue> issues = validateDialogue(*dialogue, content);
        errors += printIssues(issues, "dialogue/" + id);
        warnings += countIssues(issues, IssueSeverity::Warning);
    }

    std::printf("checked      : %d documents, %d validation errors, %d warnings\n", documents, errors, warnings);
    if (errors > 0) {
        std::printf("VALIDATION FAILED\n");
        return 1;
    }
    std::printf("VALIDATION OK\n");
    return 0;
}

int runSelfTest(const std::filesystem::path& contentRoot) {
    const std::filesystem::path root = contentRoot.empty() ? defaultContentRoot() : contentRoot;
    std::printf("== Vulkan STG Stage Editor self-test ==\n");
    std::printf("content root : %s\n", root.string().c_str());
    if (!looksLikeContentRoot(root)) {
        std::printf("ERROR: no game.json found. Tried:\n%s", contentRootCandidateList().c_str());
        return 1;
    }
    data::ContentDatabase content;
    std::string error;
    const bool loaded = content.load(root, &error);
    if (!loaded || !content.loaded()) {
        std::printf("ERROR: failed to load content: %s\n", error.c_str());
        return 1;
    }
    printLoadedSummary(content);

    const int validationErrors = validateManifestReferences(content);
    if (validationErrors > 0) {
        std::printf("ERROR: game.json references missing documents (%d errors).\n", validationErrors);
        return 1;
    }

    const std::string stageId = chooseStageId(content);
    const std::string characterId = chooseCharacterId(content);
    if (stageId.empty() || content.findStage(stageId) == nullptr) {
        std::printf("ERROR: content contains no usable stage.\n");
        return 1;
    }
    if (characterId.empty() || content.findCharacter(characterId) == nullptr) {
        std::printf("ERROR: content contains no usable character.\n");
        return 1;
    }
    const data::Stage& sourceStage = *content.findStage(stageId);
    std::printf("stage        : %s \"%s\" (%d ticks, %zu events)\n", sourceStage.id.c_str(),
                sourceStage.name.c_str(), sourceStage.length, sourceStage.events.size());
    std::printf("character    : %s\n", characterId.c_str());

    StageDocument document(sourceStage);
    const std::vector<ValidationIssue> issues = document.validate(content);
    const int documentErrors = countIssues(issues, IssueSeverity::Error);
    const int documentWarnings = countIssues(issues, IssueSeverity::Warning);
    std::printf("validation   : %d errors, %d warnings\n", documentErrors, documentWarnings);
    if (documentErrors > 0) {
        printIssues(issues, "stage/" + stageId);
        std::printf("SELF-TEST FAILED (invalid demo content)\n");
        return 1;
    }

    stg::SessionConfig config;
    config.characterId = characterId;
    config.stageId = stageId;
    config.difficulty = data::Difficulty::Normal;
    config.seed = 0x853c49e6748fea9bull;
    config.previewMode = true;
    config.invulnerable = true;
    std::printf("preview      : difficulty=Normal seed=%s previewMode=true invulnerable=true\n",
                formatSeed(config.seed).c_str());

    SessionSummary first;
    if (!simulate(content, config, 900, first, error)) {
        std::printf("ERROR: %s\n", error.c_str());
        return 1;
    }
    std::printf("run          : 900 fixed ticks, deterministic autopilot input\n");
    std::printf("tick         : %d\n", first.tick);
    std::printf("state        : %s\n", sessionStateName(first.state));
    std::printf("score        : %d\n", first.score);
    std::printf("bullets      : %zu\n", first.bullets);
    std::printf("boss         : %s\n", first.bossActive ? "active" : "inactive");
    std::printf("state hash   : 0x%08x\n", first.hash);

    SessionSummary second;
    if (!simulate(content, config, 900, second, error)) {
        std::printf("ERROR: determinism re-run failed: %s\n", error.c_str());
        return 1;
    }
    if (second.hash != first.hash) {
        std::printf("SELF-TEST FAILED: state hash mismatch between two identical runs (0x%08x vs 0x%08x).\n",
                    first.hash, second.hash);
        return 1;
    }
    std::printf("determinism  : ok (re-run hash 0x%08x matches)\n", second.hash);

    // Stage save/reload round-trip through a temporary file.
    std::error_code fileError;
    const std::filesystem::path tempDirectory =
        std::filesystem::temp_directory_path(fileError) / "vstg_stage_editor_selftest";
    if (fileError) {
        std::printf("ERROR: no temporary directory available: %s\n", fileError.message().c_str());
        return 1;
    }
    std::filesystem::create_directories(tempDirectory, fileError);
    const std::filesystem::path stageFile = tempDirectory / (stageId + "_selftest.json");
    std::filesystem::remove(stageFile, fileError);
    if (!data::ContentDatabase::saveStageFile(stageFile, document.stage(), &error)) {
        std::printf("ERROR: stage save failed: %s\n", error.c_str());
        return 1;
    }
    data::Stage reloaded;
    if (!data::ContentDatabase::loadStageFile(stageFile, reloaded, &error)) {
        std::printf("ERROR: stage reload failed: %s\n", error.c_str());
        return 1;
    }
    if (hashStage(reloaded) != hashStage(document.stage())) {
        std::printf("SELF-TEST FAILED: stage hash changed across save/reload.\n");
        return 1;
    }
    std::printf("stage file   : round-trip ok (%s, %zu events)\n", stageFile.string().c_str(),
                reloaded.events.size());
    std::filesystem::remove_all(tempDirectory, fileError);

    // Undo/redo and sorting on a scratch copy of the document.
    StageDocument scratch(sourceStage);
    const data::Stage beforeEdit = scratch.stage();
    scratch.stage().name += " (edited)";
    scratch.recordChange(beforeEdit, 1, 0.0);
    if (!scratch.dirty() || !scratch.canUndo()) {
        std::printf("SELF-TEST FAILED: edit did not mark the document dirty or record undo.\n");
        return 1;
    }
    if (!scratch.undo() || scratch.stage().name != sourceStage.name || scratch.dirty()) {
        std::printf("SELF-TEST FAILED: undo did not restore the clean document.\n");
        return 1;
    }
    if (!scratch.redo() || !scratch.dirty()) {
        std::printf("SELF-TEST FAILED: redo did not restore the edit.\n");
        return 1;
    }
    scratch.stage().events.push_back(makeEvent(data::StageEventType::Wave, 0, content));
    scratch.sortEvents();
    if (!scratch.eventsSorted()) {
        std::printf("SELF-TEST FAILED: event sorting is not stable/in order.\n");
        return 1;
    }
    std::printf("undo/redo    : ok (dirty tracking + event sorting verified)\n");
    std::printf("SELF-TEST OK\n");
    return 0;
}

} // namespace vstg::stage_editor
