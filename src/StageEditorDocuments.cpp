#include "StageEditorApp.hpp"

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <functional>
#include <iterator>
#include <random>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#include <imgui.h>

#include "AppSupport.hpp"
#include "PreviewInput.hpp"
#include "UiHelpers.hpp"
#include "vstg/data/ContentDatabase.hpp"

namespace vstg::stage_editor {
namespace {

// Rewrites the stages array in game.json through the public manifest helpers.
// New ids are appended and renamed ids replaced, so every other id referenced
// by the game manifest is preserved.
bool rewriteManifestStages(data::ContentDatabase& content,
                           const std::function<void(std::vector<std::string>&)>& mutate, std::string* error) {
    const std::filesystem::path manifestPath = content.root() / "game.json";
    data::GameManifest manifest;
    if (!data::parseGameManifest(manifestPath, manifest, error)) return false;
    std::vector<std::string> before = manifest.stages;
    mutate(manifest.stages);
    if (before == manifest.stages) return true;
    return data::saveGameManifest(manifestPath, manifest, error);
}

template <typename Container>
bool contains(const Container& values, const std::string& value) {
    return std::find(values.begin(), values.end(), value) != values.end();
}

std::string stageNextIdBase(const std::string& id) { return id.empty() ? "stage" : id; }

} // namespace

// ---------------------------------------------------------------------------
// Content + stage library
// ---------------------------------------------------------------------------

void StageEditorApp::afterContentLoaded() {
    contentAvailable_ = content().loaded();
    lastContentError_ = lastError();

    session_.reset();
    sessionStageHash_ = 0;
    lastObservedStageHash_ = hashStage(document_.stage());
    validationHash_ = 0;
    sessionStale_ = false;
    selectedEvent_ = -1;
    pendingAction_ = PendingAction::None;
    backgroundEdits_.clear();
    characterEdits_.clear();
    dialogueEdits_.clear();
    selectedBackgroundId_.clear();
    selectedCharacterId_.clear();
    dialogueEditorId_.clear();
    dialogueEditorOpen_ = false;
    preview_.playing = false;
    preview_.playhead = 0;
    preview_.accumulator = 0.0;
    preview_.error.clear();
    timeline_.reset();

    if (!contentAvailable_) {
        data::Stage blank;
        blank.id.clear();
        blank.name.clear();
        blank.length = 5400;
        document_.reset(blank, false);
        documentOriginalId_.clear();
        dbStageKey_.clear();
        preview_.characterId.clear();
        stageIssues_.clear();
        setupPreviewDefaults();
        return;
    }

    setupPreviewDefaults();

    std::string initialStage;
    for (const std::string& id : content().manifest().stages) {
        if (content().findStage(id) != nullptr) {
            initialStage = id;
            break;
        }
    }
    if (initialStage.empty() && !content().stageIds().empty()) initialStage = content().stageIds().front();

    if (!initialStage.empty()) {
        applyStageSelection(initialStage);
    } else {
        data::Stage blank;
        blank.id.clear();
        blank.name.clear();
        blank.length = 5400;
        document_.reset(blank, false);
        documentOriginalId_.clear();
        dbStageKey_.clear();
        preview_.characterId = content().characterIds().empty() ? std::string{} : content().characterIds().front();
        stageIssues_.clear();
        setStatus("Content root contains no stages. Use New Stage to create one.", true);
    }
}

void StageEditorApp::setupPreviewDefaults() {
    if (preview_.seedText.empty()) preview_.seedText = formatSeed(preview_.seed);
    if (!contentAvailable_) return;
    const bool characterValid = !preview_.characterId.empty() && content().findCharacter(preview_.characterId) != nullptr;
    if (!characterValid) {
        preview_.characterId.clear();
        for (const std::string& id : content().manifest().characters) {
            if (content().findCharacter(id) != nullptr) {
                preview_.characterId = id;
                break;
            }
        }
        if (preview_.characterId.empty() && !content().characterIds().empty()) {
            preview_.characterId = content().characterIds().front();
        }
    }
    const int difficulty = static_cast<int>(preview_.difficulty);
    if (difficulty < 0 || difficulty > 3) preview_.difficulty = data::Difficulty::Normal;
}

void StageEditorApp::ensureSelectionForStage() {
    if (!contentAvailable_) {
        selectedBackgroundId_.clear();
        selectedCharacterId_.clear();
        return;
    }
    if (selectedBackgroundId_.empty() || content().findBackground(selectedBackgroundId_) == nullptr) {
        if (!document_.stage().background.empty() && content().findBackground(document_.stage().background) != nullptr) {
            selectedBackgroundId_ = document_.stage().background;
        } else if (!content().backgroundIds().empty()) {
            selectedBackgroundId_ = content().backgroundIds().front();
        } else {
            selectedBackgroundId_.clear();
        }
    }
    if (selectedCharacterId_.empty() || content().findCharacter(selectedCharacterId_) == nullptr) {
        if (!preview_.characterId.empty() && content().findCharacter(preview_.characterId) != nullptr) {
            selectedCharacterId_ = preview_.characterId;
        } else if (!content().characterIds().empty()) {
            selectedCharacterId_ = content().characterIds().front();
        } else {
            selectedCharacterId_.clear();
        }
    }
}

void StageEditorApp::selectStage(const std::string& id) {
    if (id.empty()) return;
    if (contentAvailable_ && id == documentOriginalId_ && !document_.dirty()) return;
    requestPendingAction(PendingAction::SelectStage, id);
}

void StageEditorApp::applyStageSelection(const std::string& id) {
    if (!contentAvailable_) {
        showError("Select Stage", "No content root is loaded.");
        return;
    }
    const data::Stage* stage = content().findStage(id);
    if (stage == nullptr) {
        showError("Select Stage", "Stage '" + id + "' was not found in the content database.");
        return;
    }
    document_.reset(*stage, true);
    documentOriginalId_ = id;
    dbStageKey_ = id;
    selectedEvent_ = -1;
    preview_.playing = false;
    preview_.playhead = 0;
    preview_.accumulator = 0.0;
    preview_.error.clear();
    sessionStale_ = false;
    sessionStageHash_ = 0;
    lastObservedStageHash_ = hashStage(document_.stage());
    ensureSelectionForStage();
    validationHash_ = 0;
    refreshValidation();
    buildSession();
    setStatus("Loaded stage '" + (stage->name.empty() ? stage->id : stage->name) + "'.");
}

void StageEditorApp::createNewStage() { requestPendingAction(PendingAction::NewStage); }

void StageEditorApp::duplicateCurrentStage() { requestPendingAction(PendingAction::DuplicateStage); }

std::string StageEditorApp::uniqueStageId(const std::string& base) {
    std::string root = sanitizeContentId(stageNextIdBase(base));
    if (!contentAvailable_ || content().stages().find(root) == content().stages().end()) return root;
    for (int suffix = 2; suffix < 10000; ++suffix) {
        const std::string candidate = root + "_" + std::to_string(suffix);
        if (content().stages().find(candidate) == content().stages().end()) return candidate;
    }
    return root + "_" + std::to_string(static_cast<unsigned long long>(std::random_device{}()));
}

std::string StageEditorApp::uniqueDialogueId(const std::string& base) {
    std::string root = sanitizeContentId(base.empty() ? "dialogue" : base);
    if (!contentAvailable_ || content().dialogues().find(root) == content().dialogues().end()) return root;
    for (int suffix = 2; suffix < 10000; ++suffix) {
        const std::string candidate = root + "_" + std::to_string(suffix);
        if (content().dialogues().find(candidate) == content().dialogues().end()) return candidate;
    }
    return root + "_new";
}

void StageEditorApp::deleteStage(const std::string& id) {
    if (!contentAvailable_ || id.empty()) return;
    auto iterator = content().stages().find(id);
    if (iterator == content().stages().end()) {
        showError("Delete Stage", "Stage '" + id + "' is not loaded.");
        return;
    }
    std::vector<std::string> previousIds = content().stageIds();
    const auto position = std::find(previousIds.begin(), previousIds.end(), id);
    const int previousIndex = position == previousIds.end() ? 0 : static_cast<int>(position - previousIds.begin());

    const bool wasCurrent = id == documentOriginalId_;
    content().stages().erase(iterator);
    content().refreshIdLists();

    std::error_code fileError;
    std::filesystem::remove(content().stagesDirectory() / (id + ".json"), fileError);
    std::string manifestError;
    rewriteManifestStages(
        content(), [&id](std::vector<std::string>& stages) { stages.erase(std::remove(stages.begin(), stages.end(), id), stages.end()); },
        &manifestError);

    if (wasCurrent) {
        if (!content().stageIds().empty()) {
            const int nextIndex =
                std::min(previousIndex, static_cast<int>(content().stageIds().size()) - 1);
            applyStageSelection(content().stageIds()[std::max(0, nextIndex)]);
        } else {
            documentOriginalId_.clear();
            dbStageKey_.clear();
            data::Stage blank;
            blank.id.clear();
            blank.name.clear();
            blank.length = 5400;
            document_.reset(blank, false);
            selectedEvent_ = -1;
            preview_.playing = false;
            preview_.playhead = 0;
            session_.reset();
            preview_.error = "No stage selected";
            stageIssues_.clear();
        }
    }
    if (!manifestError.empty()) {
        setStatus("Deleted stage '" + id + "' but game.json could not be updated: " + manifestError, true);
    } else {
        setStatus("Deleted stage '" + id + "'.");
    }
    validationHash_ = 0;
}

// ---------------------------------------------------------------------------
// Saving
// ---------------------------------------------------------------------------

void StageEditorApp::syncStageToDatabase() {
    if (!contentAvailable_ || document_.stage().id.empty()) return;
    data::Stage copy = document_.stage();
    copy.events.erase(std::remove_if(copy.events.begin(), copy.events.end(),
                                     [](const data::StageEvent& event) { return event.tick < 0; }),
                      copy.events.end());
    std::stable_sort(copy.events.begin(), copy.events.end(),
                     [](const data::StageEvent& a, const data::StageEvent& b) {
                         if (a.tick != b.tick) return a.tick < b.tick;
                         return static_cast<int>(a.type) < static_cast<int>(b.type);
                     });
    const std::string key = documentOriginalId_.empty() ? document_.stage().id : documentOriginalId_;
    // While an unsaved id rename is pending the database keeps the original key,
    // so the live preview can still resolve the stage.
    copy.id = key;
    const bool newKey = content().stages().find(key) == content().stages().end();
    content().stages()[key] = std::move(copy);
    dbStageKey_ = key;
    if (newKey) content().refreshIdLists();
}

void StageEditorApp::commitStageEdit(const data::Stage& before, std::uint64_t coalesceKey) {
    document_.recordChange(before, coalesceKey, ImGui::GetTime());
    notifyDocumentEdited();
}

void StageEditorApp::notifyDocumentEdited() {
    validationHash_ = 0;
    lastDocumentChangeTime_ = ImGui::GetTime();
    const std::uint64_t current = hashStage(document_.stage());
    lastObservedStageHash_ = current;
    sessionStale_ = session_ != nullptr && current != sessionStageHash_;
}

void StageEditorApp::saveCurrentStage() {
    if (!contentAvailable_) {
        showError("Save Stage", "No content root is loaded.");
        return;
    }
    // Events are always persisted in tick order; keep the selection on the same
    // event when the automatic sort moves it.
    if (!document_.eventsSorted()) {
        const bool hadSelection = selectedEvent_ >= 0 && selectedEvent_ < static_cast<int>(document_.stage().events.size());
        data::StageEvent probe{};
        if (hadSelection) probe = document_.stage().events[static_cast<std::size_t>(selectedEvent_)];
        document_.sortEvents();
        if (hadSelection) selectedEvent_ = document_.findEventLike(probe);
        notifyDocumentEdited();
    }
    const data::Stage& stage = document_.stage();
    if (stage.id.empty()) {
        showError("Save Stage", "The stage has no id.");
        return;
    }
    if (!isValidContentId(stage.id)) {
        showError("Save Stage",
                  "Stage id '" + stage.id + "' is not valid. Use letters, digits, '_', '-' or '.' only.");
        return;
    }
    const std::string oldId = documentOriginalId_;
    const std::string newId = stage.id;
    if (newId != oldId && !oldId.empty()) {
        auto collision = content().stages().find(newId);
        if (collision != content().stages().end() && newId != dbStageKey_) {
            showError("Save Stage", "Cannot rename stage to '" + newId + "': a stage with that id already exists.");
            return;
        }
    }

    std::string error;
    data::Stage toSave = stage;
    if (!content().saveStage(toSave, &error)) {
        showError("Save Stage", "Could not write the stage document:\n" + error);
        return;
    }

    // Re-key the in-memory database after a successful write.
    if (!oldId.empty()) content().stages().erase(oldId);
    content().stages()[newId] = std::move(toSave);
    dbStageKey_ = newId;
    content().refreshIdLists();

    if (!oldId.empty() && oldId != newId) {
        std::error_code fileError;
        std::filesystem::remove(content().stagesDirectory() / (oldId + ".json"), fileError);
    }

    std::string manifestError;
    rewriteManifestStages(
        content(),
        [&oldId, &newId](std::vector<std::string>& stages) {
            bool replaced = false;
            if (!oldId.empty()) {
                for (std::string& entry : stages) {
                    if (entry == oldId) {
                        entry = newId;
                        replaced = true;
                    }
                }
            }
            if (!replaced && !contains(stages, newId)) stages.push_back(newId);
        },
        &manifestError);

    documentOriginalId_ = newId;
    document_.markClean();
    validationHash_ = 0;
    if (manifestError.empty()) {
        setStatus("Saved stage '" + newId + "' to " + content().stagesDirectory().string());
    } else {
        setStatus("Saved stage '" + newId + "' but game.json could not be updated: " + manifestError, true);
    }
}

bool StageEditorApp::saveStageToPath(const std::filesystem::path& path) {
    if (!contentAvailable_) {
        showError("Save Stage As", "No content root is loaded.");
        return false;
    }
    if (!document_.eventsSorted()) {
        const bool hadSelection = selectedEvent_ >= 0 && selectedEvent_ < static_cast<int>(document_.stage().events.size());
        data::StageEvent probe{};
        if (hadSelection) probe = document_.stage().events[static_cast<std::size_t>(selectedEvent_)];
        document_.sortEvents();
        if (hadSelection) selectedEvent_ = document_.findEventLike(probe);
        notifyDocumentEdited();
    }
    if (path.empty()) {
        showError("Save Stage As", "Enter a destination path.");
        return false;
    }
    std::filesystem::path target = path;
    if (!target.has_extension()) target += ".json";
    if (!isValidContentId(document_.stage().id)) {
        showError("Save Stage As", "The stage id is not valid; fix it before saving.");
        return false;
    }
    std::string error;
    if (!data::ContentDatabase::saveStageFile(target, document_.stage(), &error)) {
        showError("Save Stage As", "Could not write '" + target.string() + "':\n" + error);
        return false;
    }

    std::error_code pathError;
    const std::filesystem::path stagesDir = std::filesystem::weakly_canonical(content().stagesDirectory(), pathError);
    const std::filesystem::path parent = std::filesystem::weakly_canonical(target.parent_path(), pathError);
    const bool inContent = !pathError && !stagesDir.empty() && stagesDir == parent;
    if (inContent) {
        const std::string id = document_.stage().id;
        content().stages()[id] = document_.stage();
        dbStageKey_ = id;
        documentOriginalId_ = id;
        content().refreshIdLists();
        std::string manifestError;
        rewriteManifestStages(
            content(),
            [&id](std::vector<std::string>& stages) {
                if (!contains(stages, id)) stages.push_back(id);
            },
            &manifestError);
        if (!manifestError.empty()) {
            setStatus("Saved stage to " + target.string() + " but game.json could not be updated: " + manifestError, true);
            return false;
        }
    }
    document_.markClean();
    validationHash_ = 0;
    setStatus("Saved stage copy to " + target.string());
    return true;
}

bool StageEditorApp::saveAllDocuments(bool announce) {
    bool okay = true;
    if (contentAvailable_ && !document_.stage().id.empty()) {
        saveCurrentStage();
        okay = !document_.dirty() && okay;
    }
    okay = commitBackgroundEdits() && okay;
    okay = commitCharacterEdits() && okay;
    okay = commitDialogueEdits() && okay;
    syncEditCachesAfterSave();
    if (announce) {
        setStatus(okay ? "Saved all modified documents." : "Some documents could not be saved.", !okay);
    }
    return okay;
}

void StageEditorApp::syncEditCachesAfterSave() {
    for (auto iterator = backgroundEdits_.begin(); iterator != backgroundEdits_.end();) {
        iterator = iterator->second.dirty ? std::next(iterator) : backgroundEdits_.erase(iterator);
    }
    for (auto iterator = characterEdits_.begin(); iterator != characterEdits_.end();) {
        iterator = iterator->second.dirty ? std::next(iterator) : characterEdits_.erase(iterator);
    }
    for (auto iterator = dialogueEdits_.begin(); iterator != dialogueEdits_.end();) {
        iterator = iterator->second.dirty ? std::next(iterator) : dialogueEdits_.erase(iterator);
    }
}

void StageEditorApp::importStage(const std::filesystem::path& path) {
    if (!contentAvailable_) {
        showError("Import Stage", "No content root is loaded.");
        return;
    }
    if (path.empty()) {
        showError("Import Stage", "Enter a JSON file path.");
        return;
    }
    data::Stage stage;
    std::string error;
    if (!data::ContentDatabase::loadStageFile(path, stage, &error)) {
        showError("Import Stage", "Could not load '" + path.string() + "':\n" + error);
        return;
    }
    if (!isValidContentId(stage.id)) {
        stage.id = uniqueStageId(stage.id.empty() ? path.stem().string() : stage.id);
    } else if (content().stages().find(stage.id) != content().stages().end()) {
        stage.id = uniqueStageId(stage.id);
    }
    if (stage.name.empty()) stage.name = "Imported Stage";
    std::sort(stage.events.begin(), stage.events.end(),
              [](const data::StageEvent& a, const data::StageEvent& b) { return a.tick < b.tick; });
    if (!content().saveStage(stage, &error)) {
        showError("Import Stage", "Imported stage could not be written to the content root:\n" + error);
        return;
    }
    content().stages()[stage.id] = stage;
    content().refreshIdLists();
    std::string manifestError;
    rewriteManifestStages(
        content(),
        [&stage](std::vector<std::string>& stages) {
            if (!contains(stages, stage.id)) stages.push_back(stage.id);
        },
        &manifestError);
    applyStageSelection(stage.id);
    if (!manifestError.empty()) {
        setStatus("Imported stage '" + stage.id + "' but game.json could not be updated: " + manifestError, true);
    } else {
        setStatus("Imported stage '" + stage.id + "'.");
    }
}

// ---------------------------------------------------------------------------
// Content root switching
// ---------------------------------------------------------------------------

void StageEditorApp::openContentPath(const std::filesystem::path& path) {
    if (path.empty()) return;
    std::string error;
    if (!openContent(path, &error)) {
        std::string detail = error;
        if (detail.empty()) detail = lastError();
        showError("Open Content Root",
                  "Could not load '" + path.string() + "'.\n\n" + (detail.empty() ? "Unknown error." : detail) +
                      "\n\nDefault candidates:\n" + contentRootCandidateList());
        return;
    }
    contentAvailable_ = content().loaded();
    lastContentError_ = lastError();
    setStatus("Opened content root " + content().root().string());
    if (!contentAvailable_) {
        showError("Open Content Root", "The content root loaded but the database is empty.\n\n" + lastContentError_);
    }
}

void StageEditorApp::reloadContentNow() {
    if (!contentAvailable_) {
        showError("Reload Content", "No content root is loaded. Use File > Open Content... first.");
        return;
    }
    std::string error;
    if (!reloadContent(&error)) {
        showError("Reload Content", "Reload failed:\n" + (error.empty() ? lastError() : error));
        return;
    }
    contentAvailable_ = content().loaded();
    lastContentError_ = lastError();
    setStatus("Content reloaded from " + content().root().string());
}

void StageEditorApp::requestPendingAction(PendingAction action, std::string payload) {
    pendingAction_ = action;
    pendingPayload_ = std::move(payload);
    if (hasUnsavedDocuments()) {
        showDirtyModal_ = true;
        return;
    }
    performPendingAction();
}

void StageEditorApp::performPendingAction() {
    const PendingAction action = pendingAction_;
    pendingAction_ = PendingAction::None;
    switch (action) {
    case PendingAction::None:
        return;
    case PendingAction::SelectStage:
        applyStageSelection(pendingPayload_);
        return;
    case PendingAction::NewStage: {
        if (!contentAvailable_) {
            showError("New Stage", "No content root is loaded.");
            return;
        }
        const std::string id = uniqueStageId("stage");
        data::Stage stage = data::ContentDatabase::makeDefaultStage(id);
        stage.name = "New Stage";
        stage.length = 5400;
        stage.playerSpawn = Vec2f{480.0f, 640.0f};
        stage.background = content().backgroundIds().empty() ? std::string{} : content().backgroundIds().front();
        stage.events.clear();
        stage.events.push_back(makeEvent(data::StageEventType::Wave, 240, content()));
        stage.events.push_back(makeEvent(data::StageEventType::Clear, std::max(60, stage.length - 200), content()));
        content().stages()[id] = stage;
        content().refreshIdLists();
        document_.reset(stage, false);
        documentOriginalId_.clear();
        dbStageKey_ = id;
        selectedEvent_ = -1;
        preview_.playhead = 0;
        preview_.playing = false;
        ensureSelectionForStage();
        saveCurrentStage();
        buildSession();
        setStatus("Created stage '" + id + "'.");
        return;
    }
    case PendingAction::DuplicateStage: {
        if (!contentAvailable_) {
            showError("Duplicate Stage", "No content root is loaded.");
            return;
        }
        const std::string id = uniqueStageId(document_.stage().id.empty() ? "stage_copy" : document_.stage().id + "_copy");
        data::Stage copy = document_.stage();
        copy.id = id;
        copy.name = (copy.name.empty() ? std::string("Stage") : copy.name) + " copy";
        content().stages()[id] = copy;
        content().refreshIdLists();
        document_.reset(copy, false);
        documentOriginalId_.clear();
        dbStageKey_ = id;
        selectedEvent_ = -1;
        preview_.playhead = 0;
        preview_.playing = false;
        ensureSelectionForStage();
        saveCurrentStage();
        buildSession();
        setStatus("Duplicated stage as '" + id + "'.");
        return;
    }
    case PendingAction::ReloadContent:
        reloadContentNow();
        return;
    case PendingAction::OpenContent:
        openContentPath(pendingPayload_);
        return;
    case PendingAction::ImportStage:
        importStage(pendingPayload_);
        return;
    case PendingAction::Exit:
        session_.reset();
        requestQuit();
        return;
    }
}

bool StageEditorApp::hasUnsavedDocuments() const {
    if (contentAvailable_ && !document_.stage().id.empty() && document_.dirty()) return true;
    for (const auto& entry : backgroundEdits_) {
        if (entry.second.dirty) return true;
    }
    for (const auto& entry : characterEdits_) {
        if (entry.second.dirty) return true;
    }
    for (const auto& entry : dialogueEdits_) {
        if (entry.second.dirty) return true;
    }
    return false;
}

void StageEditorApp::discardAllEdits() {
    backgroundEdits_.clear();
    characterEdits_.clear();
    dialogueEdits_.clear();
    dialogueEditorId_.clear();
    dialogueEditorOpen_ = false;
    selectedEvent_ = -1;
    preview_.playing = false;
    preview_.playhead = 0;
    sessionStale_ = false;
    sessionStageHash_ = 0;

    if (contentAvailable_ && !documentOriginalId_.empty()) {
        data::Stage fresh;
        std::string error;
        const std::filesystem::path stagePath = content().stagesDirectory() / (documentOriginalId_ + ".json");
        if (data::ContentDatabase::loadStageFile(stagePath, fresh, &error)) {
            document_.reset(fresh, true);
            content().stages()[documentOriginalId_] = fresh;
        } else {
            const data::Stage* cached = content().findStage(documentOriginalId_);
            if (cached != nullptr) document_.reset(*cached, true);
        }
        ensureSelectionForStage();
        buildSession();
    } else {
        data::Stage blank;
        blank.id.clear();
        blank.name.clear();
        blank.length = 5400;
        document_.reset(blank, false);
        session_.reset();
    }
    validationHash_ = 0;
    lastObservedStageHash_ = hashStage(document_.stage());
}

// ---------------------------------------------------------------------------
// Validation
// ---------------------------------------------------------------------------

void StageEditorApp::refreshValidation() {
    if (!contentAvailable_) {
        stageIssues_.clear();
        validationHash_ = hashStage(document_.stage());
        return;
    }
    const std::uint64_t hash = hashStage(document_.stage());
    if (hash == validationHash_) return;
    validationHash_ = hash;
    stageIssues_ = document_.validate(content());
}

int StageEditorApp::validationErrorCount() const { return countIssues(stageIssues_, IssueSeverity::Error); }

int StageEditorApp::validationWarningCount() const { return countIssues(stageIssues_, IssueSeverity::Warning); }

// ---------------------------------------------------------------------------
// Events
// ---------------------------------------------------------------------------

data::StageEvent* StageEditorApp::selectedEvent() { return eventAt(selectedEvent_); }

const data::StageEvent* StageEditorApp::selectedEvent() const {
    if (selectedEvent_ < 0 || selectedEvent_ >= static_cast<int>(document_.stage().events.size())) return nullptr;
    return &document_.stage().events[static_cast<std::size_t>(selectedEvent_)];
}

data::StageEvent* StageEditorApp::eventAt(int index) {
    if (index < 0 || index >= static_cast<int>(document_.stage().events.size())) return nullptr;
    return &document_.stage().events[static_cast<std::size_t>(index)];
}

void StageEditorApp::selectEvent(int index) {
    const data::StageEvent* event = eventAt(index);
    if (event == nullptr) {
        selectedEvent_ = -1;
        return;
    }
    selectedEvent_ = index;
    seekPreviewTo(event->tick);
}

void StageEditorApp::addEventAt(data::StageEventType type, int tick) {
    if (!contentAvailable_ || document_.stage().id.empty()) return;
    const data::Stage before = document_.stage();
    data::StageEvent event = makeEvent(type, tick, content());
    const int index = document_.addEvent(event);
    selectedEvent_ = index;
    commitStageEdit(before, 0);
    seekPreviewTo(event.tick);
    setStatus(std::string("Added ") + std::string(eventTypeLabel(type)) + " event at tick " +
              std::to_string(event.tick) + ".");
}

void StageEditorApp::deleteSelectedEvent() {
    if (selectedEvent_ < 0 || selectedEvent_ >= static_cast<int>(document_.stage().events.size())) return;
    const data::Stage before = document_.stage();
    document_.removeEvent(selectedEvent_);
    selectedEvent_ = std::min(selectedEvent_, static_cast<int>(document_.stage().events.size()) - 1);
    commitStageEdit(before, 0);
    setStatus("Deleted event.");
}

void StageEditorApp::duplicateSelectedEvent() {
    if (selectedEvent_ < 0 || selectedEvent_ >= static_cast<int>(document_.stage().events.size())) return;
    const data::StageEvent original = document_.stage().events[static_cast<std::size_t>(selectedEvent_)];
    const data::Stage before = document_.stage();
    document_.duplicateEvent(selectedEvent_);
    data::StageEvent probe = original;
    probe.tick = std::max(0, original.tick + 30);
    selectedEvent_ = document_.findEventLike(probe);
    commitStageEdit(before, 0);
    setStatus("Duplicated event at tick " + std::to_string(probe.tick) + ".");
}

void StageEditorApp::ensureSortedAndReselect(int preferredIndex) {
    const data::StageEvent* preferred = eventAt(preferredIndex);
    if (preferred == nullptr) {
        document_.sortEvents();
        return;
    }
    const data::StageEvent probe = *preferred;
    document_.sortEvents();
    selectedEvent_ = document_.findEventLike(probe);
    notifyDocumentEdited();
}

void StageEditorApp::undoStage() {
    if (!document_.undo()) {
        setStatus("Nothing to undo.");
        return;
    }
    selectedEvent_ = std::min(selectedEvent_, static_cast<int>(document_.stage().events.size()) - 1);
    validationHash_ = 0;
    lastObservedStageHash_ = hashStage(document_.stage());
    setStatus("Undo.");
}

void StageEditorApp::redoStage() {
    if (!document_.redo()) {
        setStatus("Nothing to redo.");
        return;
    }
    selectedEvent_ = std::min(selectedEvent_, static_cast<int>(document_.stage().events.size()) - 1);
    validationHash_ = 0;
    lastObservedStageHash_ = hashStage(document_.stage());
    setStatus("Redo.");
}

// ---------------------------------------------------------------------------
// Background / character / dialogue edit caches
// ---------------------------------------------------------------------------

StageEditorApp::BackgroundEdit& StageEditorApp::backgroundEdit(const std::string& id) {
    auto iterator = backgroundEdits_.find(id);
    if (iterator != backgroundEdits_.end()) return iterator->second;
    BackgroundEdit edit;
    edit.originalId = id;
    if (contentAvailable_) {
        if (const data::Background* background = content().findBackground(id)) {
            edit.document = *background;
        } else {
            edit.document = data::Background{};
            edit.document.id = id;
        }
    } else {
        edit.document = data::Background{};
        edit.document.id = id;
    }
    auto inserted = backgroundEdits_.emplace(id, std::move(edit));
    return inserted.first->second;
}

StageEditorApp::CharacterEdit& StageEditorApp::characterEdit(const std::string& id) {
    auto iterator = characterEdits_.find(id);
    if (iterator != characterEdits_.end()) return iterator->second;
    CharacterEdit edit;
    edit.originalId = id;
    if (contentAvailable_) {
        if (const data::Character* character = content().findCharacter(id)) {
            edit.document = *character;
        } else {
            edit.document = data::Character{};
            edit.document.id = id;
        }
    } else {
        edit.document = data::Character{};
        edit.document.id = id;
    }
    auto inserted = characterEdits_.emplace(id, std::move(edit));
    return inserted.first->second;
}

StageEditorApp::DialogueEdit& StageEditorApp::dialogueEdit(const std::string& id) {
    auto iterator = dialogueEdits_.find(id);
    if (iterator != dialogueEdits_.end()) return iterator->second;
    DialogueEdit edit;
    edit.originalId = id;
    if (contentAvailable_) {
        if (const data::Dialogue* dialogue = content().findDialogue(id)) {
            edit.document = *dialogue;
        } else {
            edit.document = data::ContentDatabase::makeDefaultDialogue(id);
        }
    } else {
        edit.document = data::ContentDatabase::makeDefaultDialogue(id);
    }
    auto inserted = dialogueEdits_.emplace(id, std::move(edit));
    return inserted.first->second;
}

bool StageEditorApp::commitBackgroundEdits() {
    if (!contentAvailable_) return true;
    std::vector<std::string> keys;
    keys.reserve(backgroundEdits_.size());
    for (const auto& entry : backgroundEdits_) {
        if (entry.second.dirty) keys.push_back(entry.first);
    }
    bool okay = true;
    for (const std::string& key : keys) {
        auto iterator = backgroundEdits_.find(key);
        if (iterator == backgroundEdits_.end()) continue;
        if (iterator->second.document.id != key) {
            const std::string requested = iterator->second.document.id;
            applyBackgroundRename(key, requested);
            iterator = backgroundEdits_.find(requested);
            if (iterator == backgroundEdits_.end()) iterator = backgroundEdits_.find(key);
            if (iterator == backgroundEdits_.end()) continue;
        }
        BackgroundEdit& edit = iterator->second;
        std::string error;
        if (!content().saveBackground(edit.document, &error)) {
            showError("Save Background", "Could not save background '" + edit.document.id + "':\n" + error);
            okay = false;
            continue;
        }
        content().backgrounds()[edit.document.id] = edit.document;
        edit.dirty = false;
        edit.originalId = edit.document.id;
    }
    if (!keys.empty()) {
        content().refreshIdLists();
        validationHash_ = 0;
    }
    return okay;
}

bool StageEditorApp::commitCharacterEdits() {
    if (!contentAvailable_) return true;
    std::vector<std::string> keys;
    keys.reserve(characterEdits_.size());
    bool changed = false;
    for (const auto& entry : characterEdits_) {
        if (entry.second.dirty) keys.push_back(entry.first);
    }
    bool okay = true;
    for (const std::string& key : keys) {
        auto iterator = characterEdits_.find(key);
        if (iterator == characterEdits_.end()) continue;
        CharacterEdit& edit = iterator->second;
        std::string error;
        if (!content().saveCharacter(edit.document, &error)) {
            showError("Save Character", "Could not save character '" + edit.document.id + "':\n" + error);
            okay = false;
            continue;
        }
        content().characters()[edit.document.id] = edit.document;
        edit.dirty = false;
        changed = true;
    }
    if (changed) {
        content().refreshIdLists();
        buildSession();
    }
    return okay;
}

bool StageEditorApp::commitDialogueEdits() {
    if (!contentAvailable_) return true;
    std::vector<std::string> keys;
    keys.reserve(dialogueEdits_.size());
    for (const auto& entry : dialogueEdits_) {
        if (entry.second.dirty) keys.push_back(entry.first);
    }
    bool okay = true;
    bool changed = false;
    for (const std::string& key : keys) {
        auto iterator = dialogueEdits_.find(key);
        if (iterator == dialogueEdits_.end()) continue;
        DialogueEdit& edit = iterator->second;
        std::string error;
        if (!content().saveDialogue(edit.document, &error)) {
            showError("Save Dialogue", "Could not save dialogue '" + edit.document.id + "':\n" + error);
            okay = false;
            continue;
        }
        content().dialogues()[edit.document.id] = edit.document;
        edit.dirty = false;
        changed = true;
    }
    if (changed) {
        content().refreshIdLists();
        validationHash_ = 0;
    }
    return okay;
}

void StageEditorApp::propagateBackgroundRename(const std::string& oldId, const std::string& newId) {
    if (!contentAvailable_) return;
    std::vector<std::string> stagesToSave;
    for (auto& entry : content().stages()) {
        data::Stage& stage = entry.second;
        if (stage.background != oldId) continue;
        stage.background = newId;
        if (entry.first != dbStageKey_) stagesToSave.push_back(entry.first);
    }
    if (document_.stage().background == oldId) {
        const data::Stage before = document_.stage();
        document_.stage().background = newId;
        commitStageEdit(before, 0);
    }
    for (const std::string& id : stagesToSave) {
        auto iterator = content().stages().find(id);
        if (iterator == content().stages().end()) continue;
        std::string error;
        if (!content().saveStage(iterator->second, &error)) {
            setStatus("Background renamed, but stage '" + id + "' could not be updated on disk: " + error, true);
        }
    }
}

void StageEditorApp::applyBackgroundRename(const std::string& oldId, const std::string& requestedId) {
    auto iterator = backgroundEdits_.find(oldId);
    if (iterator == backgroundEdits_.end()) return;
    BackgroundEdit& edit = iterator->second;
    const std::string newId = requestedId;
    if (newId == oldId) {
        edit.document.id = oldId;
        return;
    }
    if (!isValidContentId(newId)) {
        edit.document.id = oldId;
        showError("Rename Background", "Background id '" + newId + "' is not valid.");
        return;
    }
    if (contentAvailable_ && content().backgrounds().find(newId) != content().backgrounds().end()) {
        edit.document.id = oldId;
        showError("Rename Background", "A background with id '" + newId + "' already exists.");
        return;
    }
    data::Background document = edit.document;
    document.id = newId;
    std::string error;
    if (!contentAvailable_ || !content().saveBackground(document, &error)) {
        edit.document.id = oldId;
        showError("Rename Background", "Could not write the renamed background:\n" + error);
        return;
    }
    std::error_code fileError;
    std::filesystem::remove(content().backgroundsDirectory() / (oldId + ".json"), fileError);
    content().backgrounds().erase(oldId);
    content().backgrounds()[newId] = document;
    content().refreshIdLists();

    BackgroundEdit moved;
    moved.document = document;
    moved.originalId = newId;
    moved.dirty = false;
    backgroundEdits_.erase(iterator);
    backgroundEdits_.emplace(newId, std::move(moved));
    if (selectedBackgroundId_ == oldId) selectedBackgroundId_ = newId;
    propagateBackgroundRename(oldId, newId);
    validationHash_ = 0;
    setStatus("Renamed background '" + oldId + "' to '" + newId + "'.");
}

// ---------------------------------------------------------------------------
// Preview
// ---------------------------------------------------------------------------

bool StageEditorApp::buildSession() {
    if (!contentAvailable_) {
        session_.reset();
        preview_.error = "No content root loaded";
        return false;
    }
    if (document_.stage().id.empty()) {
        session_.reset();
        preview_.error = "No stage selected";
        return false;
    }
    syncStageToDatabase();
    session_.reset();
    preview_.error.clear();

    const std::string key = documentOriginalId_.empty() ? document_.stage().id : documentOriginalId_;
    const data::Stage* stage = content().findStage(key);
    if (stage == nullptr) {
        preview_.error = "Stage '" + key + "' is not in the content database";
        return false;
    }
    if (preview_.characterId.empty() || content().findCharacter(preview_.characterId) == nullptr) {
        setupPreviewDefaults();
    }
    const data::Character* character = content().findCharacter(preview_.characterId);
    if (character == nullptr) {
        preview_.error = "No character document available";
        return false;
    }
    (void)character;

    preview_.playhead = clamp(preview_.playhead, 0, std::max(0, stage->length));
    stg::SessionConfig config;
    config.characterId = preview_.characterId;
    config.stageId = stage->id;
    config.difficulty = preview_.difficulty;
    config.seed = preview_.seed;
    config.previewMode = preview_.previewMode;
    config.invulnerable = preview_.invulnerable;
    try {
        session_ = std::make_unique<stg::GameSession>(content(), config);
    } catch (const std::exception& exception) {
        session_.reset();
        preview_.error = std::string("GameSession failed: ") + exception.what();
        return false;
    }
    if (session_ == nullptr) {
        preview_.error = "GameSession could not be created";
        return false;
    }
    try {
        session_->seekToTick(preview_.playhead);
    } catch (const std::exception& exception) {
        session_.reset();
        preview_.error = std::string("Seek failed: ") + exception.what();
        return false;
    }
    sessionStageHash_ = hashStage(document_.stage());
    sessionStale_ = false;
    preview_.accumulator = 0.0;
    return true;
}

void StageEditorApp::restartPreview(bool keepPlaying) {
    preview_.playing = false;
    preview_.playhead = 0;
    if (!contentAvailable_ || document_.stage().id.empty()) {
        session_.reset();
        return;
    }
    if (buildSession()) preview_.playing = keepPlaying;
}

void StageEditorApp::seekPreviewTo(int tick) {
    const int maxTick = std::max(0, document_.stage().length);
    preview_.playhead = clamp(tick, 0, maxTick);
    preview_.accumulator = 0.0;
    if (!contentAvailable_ || document_.stage().id.empty()) return;
    if (session_ == nullptr || sessionStale_) {
        buildSession();
        return;
    }
    try {
        session_->seekToTick(preview_.playhead);
    } catch (const std::exception& exception) {
        preview_.error = std::string("Seek failed: ") + exception.what();
        session_.reset();
    }
}

void StageEditorApp::stepPreviewOnce() {
    preview_.playing = false;
    preview_.accumulator = 0.0;
    if (sessionStale_ || session_ == nullptr) buildSession();
    if (session_ == nullptr) return;
    const InputFrame input =
        preview_.autopilot ? autopilotInput(session_->tickCount(), session_->dialogueWaitingForInput()) : InputFrame{};
    session_->tick(input);
    preview_.playhead = session_->tickCount();
    if (session_->state() != stg::SessionState::Playing) {
        setStatus(std::string("Preview finished: ") + (session_->state() == stg::SessionState::StageClear
                                                           ? "stage clear"
                                                           : "game over") +
                  ".");
    }
}

void StageEditorApp::updatePreview(double deltaSeconds) {
    const ImVec2 display = ImGui::GetIO().DisplaySize;
    if (display.x < 2.0f || display.y < 2.0f) return; // window hidden/minimised: never tick

    if (sessionStale_ && !preview_.playing) {
        if (ImGui::GetTime() - lastDocumentChangeTime_ > 0.25) buildSession();
    }
    if (!preview_.playing || session_ == nullptr) return;

    preview_.accumulator += std::min(deltaSeconds, 0.2) * std::max(0.05f, preview_.speed);
    constexpr double kTickSeconds = 1.0 / 60.0;
    int steps = 0;
    while (preview_.accumulator >= kTickSeconds && steps < 12) {
        if (session_->state() != stg::SessionState::Playing) {
            preview_.playing = false;
            setStatus(std::string("Preview finished: ") + (session_->state() == stg::SessionState::StageClear
                                                               ? "stage clear"
                                                               : "game over") +
                      ".");
            break;
        }
        const InputFrame input = preview_.autopilot
                                     ? autopilotInput(session_->tickCount(), session_->dialogueWaitingForInput())
                                     : InputFrame{};
        session_->tick(input);
        preview_.accumulator -= kTickSeconds;
        ++steps;
        if (session_->tickCount() > document_.stage().length + 900) {
            preview_.playing = false;
            break;
        }
    }
    if (steps >= 12) preview_.accumulator = 0.0;
    preview_.playhead = session_->tickCount();
    clampPlayheadToStage();
}

void StageEditorApp::clampPlayheadToStage() {
    const int maxTick = std::max(0, document_.stage().length);
    if (preview_.playhead > maxTick && session_ == nullptr) preview_.playhead = maxTick;
    if (preview_.playhead < 0) preview_.playhead = 0;
}

std::string StageEditorApp::previewStateLabel() const {
    if (session_ == nullptr) return "unavailable";
    switch (session_->state()) {
    case stg::SessionState::Playing: return "Playing";
    case stg::SessionState::StageClear: return "Stage Clear";
    case stg::SessionState::GameOver: return "Game Over";
    }
    return "unavailable";
}

void StageEditorApp::applySeedText() {
    const char* text = preview_.seedText.c_str();
    char* end = nullptr;
    errno = 0;
    const unsigned long long value = std::strtoull(text, &end, 0);
    if (end == text || *end != '\0' || errno == ERANGE) {
        setStatus("Invalid seed '" + preview_.seedText + "'. Use a decimal or 0x-hex 64-bit value.", true);
        return;
    }
    preview_.seed = static_cast<std::uint64_t>(value);
    preview_.seedText = formatSeed(preview_.seed);
    buildSession();
    setStatus("Preview seed set to " + preview_.seedText + ".");
}

void StageEditorApp::randomizeSeed() {
    std::uint64_t seed = 0;
    try {
        std::random_device device;
        const std::uint64_t high = static_cast<std::uint64_t>(device()) << 32u;
        const std::uint64_t low = static_cast<std::uint64_t>(device());
        seed = high ^ low;
    } catch (...) {
        seed = 0;
    }
    if (seed == 0) {
        seed = static_cast<std::uint64_t>(
            std::chrono::high_resolution_clock::now().time_since_epoch().count());
    }
    preview_.seed = seed;
    preview_.seedText = formatSeed(seed);
    buildSession();
    setStatus("Randomized preview seed: " + preview_.seedText);
}

} // namespace vstg::stage_editor
