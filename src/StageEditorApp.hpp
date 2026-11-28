#pragma once

// Vulkan STG Stage Editor.
//
// StageEditorApp is a vstg::tools::ToolApplication: the engine owns the window,
// Vulkan swapchain, sprite renderer, asset manager, content database and ImGui
// context. This class adds a stage document, a timeline, inspector panes and a
// live deterministic GameSession preview drawn under the UI.

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "Inspectors.hpp"
#include "StageDocument.hpp"
#include "TimelineView.hpp"
#include "vstg/stg/Simulation.hpp"
#include "vstg/tools/ToolApplication.hpp"

namespace vstg::stage_editor {

class StageEditorApp final : public tools::ToolApplication {
public:
    explicit StageEditorApp(tools::ToolConfig config = {});
    ~StageEditorApp() override = default;

    StageEditorApp(const StageEditorApp&) = delete;
    StageEditorApp& operator=(const StageEditorApp&) = delete;

    // Development/CI helper: request a PNG of the next rendered frame (scene and
    // ImGui overlay) and optionally quit after it has been written. Used by the
    // documented --screenshot command and by the F12 shortcut.
    void requestScreenshot(const std::filesystem::path& path, bool quitAfter = false, int tick = -1);

    void onStart() override;
    void onUi(double deltaSeconds) override;
    void onRender(Renderer2D& renderer, double deltaSeconds) override;
    void onContentReloaded() override;
    void onShutdown() override;

private:
    friend class TimelineView;
    friend class Inspectors;

    // Layout in ImGui pixel units (the window is a fixed pane layout, panels
    // overlay the Vulkan scene).
    static constexpr float kOutlineWidth = 304.0f;
    static constexpr float kInspectorWidth = 404.0f;
    static constexpr float kTimelineHeight = 256.0f;
    static constexpr float kStatusBarHeight = 28.0f;

    struct Layout {
        float menuHeight{0.0f};
        float width{0.0f};
        float height{0.0f};
        float outlineX{0.0f};
        float outlineY{0.0f};
        float outlineW{0.0f};
        float outlineH{0.0f};
        float inspectorX{0.0f};
        float inspectorY{0.0f};
        float inspectorW{0.0f};
        float inspectorH{0.0f};
        float timelineY{0.0f};
        float timelineH{0.0f};
        float statusY{0.0f};
        float statusH{0.0f};
        float centreX{0.0f};
        float centreY{0.0f};
        float centreW{0.0f};
        float centreH{0.0f};
    };

    // --- edited documents that live outside the stage ---------------------
    struct BackgroundEdit {
        data::Background document{};
        std::string originalId{};
        bool dirty{false};
    };
    struct CharacterEdit {
        data::Character document{};
        std::string originalId{};
        bool dirty{false};
    };
    struct DialogueEdit {
        data::Dialogue document{};
        std::string originalId{};
        bool dirty{false};
    };

    enum class PendingAction {
        None,
        SelectStage,
        NewStage,
        DuplicateStage,
        ReloadContent,
        OpenContent,
        ImportStage,
        Exit,
    };

    struct PreviewState {
        std::string characterId{};
        data::Difficulty difficulty{data::Difficulty::Normal};
        std::uint64_t seed{0x853c49e6748fea9bull};
        bool playing{false};
        bool autopilot{true};
        bool previewMode{true};
        bool invulnerable{true};
        float speed{1.0f};
        int playhead{0};
        double accumulator{0.0};
        std::string error{};
        std::string seedText{"0x853c49e6748fea9b"};
    };

    // --- UI drawing -------------------------------------------------------
    [[nodiscard]] Layout computeLayout() const;
    void applyImGuiStyle();
    void drawMenuBar(const Layout& layout);
    void drawOutlinePane(const Layout& layout);
    void drawPreviewToolbarPane(const Layout& layout);
    void drawInspectorPane(const Layout& layout);
    void drawTimelinePane(const Layout& layout);
    void drawStatusBar(const Layout& layout);
    void drawEmptyContentOverlay(const Layout& layout);
    void drawModals();
    void drawAboutModal();
    void drawControlsModal();
    void drawDirtyModal();
    void drawDeleteStageModal();
    void drawSaveAsModal();
    void drawOpenContentModal();
    void drawImportStageModal();
    void drawErrorModal();
    void updatePreviewRect(const Layout& layout);

    // --- Stage library / documents ---------------------------------------
    void afterContentLoaded();
    void refreshValidation();
    [[nodiscard]] const std::vector<ValidationIssue>& validationIssues() const noexcept { return stageIssues_; }
    [[nodiscard]] int validationErrorCount() const;
    [[nodiscard]] int validationWarningCount() const;
    [[nodiscard]] bool hasUnsavedDocuments() const;
    void selectStage(const std::string& id);
    void applyStageSelection(const std::string& id);
    void createNewStage();
    void duplicateCurrentStage();
    void deleteStage(const std::string& id);
    [[nodiscard]] std::string uniqueStageId(const std::string& base);
    void saveCurrentStage();
    bool saveStageToPath(const std::filesystem::path& path);
    bool saveAllDocuments(bool announce);
    void importStage(const std::filesystem::path& path);
    void openContentPath(const std::filesystem::path& path);
    void reloadContentNow();
    void notifyDocumentEdited();
    void syncStageToDatabase();
    void applyStageRenameInDatabase(const std::string& oldId, const std::string& newId);

    // --- Event helpers ----------------------------------------------------
    [[nodiscard]] data::StageEvent* selectedEvent();
    [[nodiscard]] const data::StageEvent* selectedEvent() const;
    [[nodiscard]] data::StageEvent* eventAt(int index);
    void selectEvent(int index);
    void addEventAt(data::StageEventType type, int tick);
    void deleteSelectedEvent();
    void duplicateSelectedEvent();
    void ensureSortedAndReselect(int preferredIndex);
    void commitStageEdit(const data::Stage& before, std::uint64_t coalesceKey);
    void undoStage();
    void redoStage();

    // --- Preview ----------------------------------------------------------
    void setupPreviewDefaults();
    bool buildSession();
    void restartPreview(bool keepPlaying);
    void stepPreviewOnce();
    void seekPreviewTo(int tick);
    void updatePreview(double deltaSeconds);
    void clampPlayheadToStage();
    [[nodiscard]] std::string previewStateLabel() const;
    [[nodiscard]] bool previewIsStale() const noexcept { return sessionStale_; }
    void applySeedText();
    void randomizeSeed();

    // --- Background / character / dialogue edit caches --------------------
    BackgroundEdit& backgroundEdit(const std::string& id);
    CharacterEdit& characterEdit(const std::string& id);
    DialogueEdit& dialogueEdit(const std::string& id);
    void ensureSelectionForStage();
    bool commitBackgroundEdits();
    bool commitCharacterEdits();
    bool commitDialogueEdits();
    void syncEditCachesAfterSave();
    void discardAllEdits();
    void applyBackgroundRename(const std::string& oldId, const std::string& requestedId);
    void propagateBackgroundRename(const std::string& oldId, const std::string& newId);
    [[nodiscard]] std::string uniqueDialogueId(const std::string& base);

    // --- Dialogs / status --------------------------------------------------
    void setStatus(std::string message, bool error = false);
    void showError(std::string title, std::string message);
    void requestPendingAction(PendingAction action, std::string payload = {});
    void performPendingAction();
    void handleKeyboardShortcuts();
    [[nodiscard]] bool anyModalOpen() const;

    // --- Data --------------------------------------------------------------
    StageDocument document_{};
    std::string documentOriginalId_{};
    std::string dbStageKey_{};
    std::string lastContentError_{};
    int selectedEvent_{-1};
    std::vector<ValidationIssue> stageIssues_{};
    std::uint64_t validationHash_{0};
    bool contentAvailable_{false};

    std::unordered_map<std::string, BackgroundEdit> backgroundEdits_{};
    std::string selectedBackgroundId_{};
    std::unordered_map<std::string, CharacterEdit> characterEdits_{};
    std::string selectedCharacterId_{};
    std::unordered_map<std::string, DialogueEdit> dialogueEdits_{};
    std::string dialogueEditorId_{};
    bool dialogueEditorOpen_{false};

    // --- Preview state -------------------------------------------------------
    PreviewState preview_{};
    std::unique_ptr<stg::GameSession> session_{};
    std::uint64_t sessionStageHash_{0};
    std::uint64_t lastObservedStageHash_{0};
    double lastDocumentChangeTime_{-1.0e9};
    bool sessionStale_{false};

    // --- Panels / transient UI ----------------------------------------------
    TimelineView timeline_{};
    Inspectors inspectors_{};
    std::string statusMessage_{};
    bool statusIsError_{false};
    double statusTime_{-1.0e9};
    bool showAboutModal_{false};
    bool showControlsModal_{false};
    bool showErrorModal_{false};
    std::string errorTitle_{};
    std::string errorMessage_{};
    bool showSaveAsModal_{false};
    bool showOpenContentModal_{false};
    bool showImportModal_{false};
    bool showDeleteStageModal_{false};
    bool showDirtyModal_{false};
    std::string deleteStageId_{};
    std::string pathInput_{};
    std::string pendingOpenContentPath_{};
    PendingAction pendingAction_{PendingAction::None};
    std::string pendingPayload_{};
    bool hasEverDrawn_{false};
    bool panelsHidden_{false};
    float previewToolbarHeight_{132.0f};
    std::filesystem::path screenshotPath_{};
    bool screenshotQuitAfter_{false};
    bool screenshotRequested_{false};
    int screenshotRequestFrame_{-1};
    int screenshotTick_{-1};
    int frameCounter_{0};
};

} // namespace vstg::stage_editor
