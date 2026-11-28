#include "StageEditorApp.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

#include <imgui.h>

#include "AppSupport.hpp"
#include "PreviewInput.hpp"
#include "UiHelpers.hpp"
#include "vstg/render/GameRenderer.hpp"

namespace vstg::stage_editor {
namespace {

constexpr ImGuiWindowFlags kPaneFlags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                                        ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse |
                                        ImGuiWindowFlags_NoSavedSettings |
                                        ImGuiWindowFlags_NoBringToFrontOnFocus;

constexpr ImGuiWindowFlags kBarFlags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                                       ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse |
                                       ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollbar |
                                       ImGuiWindowFlags_NoScrollWithMouse;

const char* eventMenuLabel(data::StageEventType type) {
    switch (type) {
    case data::StageEventType::Wave: return "Add Wave Event";
    case data::StageEventType::Dialogue: return "Add Dialogue Event";
    case data::StageEventType::Boss: return "Add Boss Event";
    case data::StageEventType::Clear: return "Add Clear Event";
    }
    return "Add Event";
}

std::string eventRowText(const data::StageEvent& event) {
    char buffer[256]{};
    const std::string summary = eventSummary(event);
    std::snprintf(buffer, sizeof(buffer), "%6d  %-8s  %s", event.tick,
                  std::string(eventTypeLabel(event.type)).c_str(), summary.c_str());
    return buffer;
}

std::string stageRowText(const data::Stage& stage, bool selected, bool dirty) {
    std::string text = stage.name.empty() ? stage.id : stage.name;
    text += "  [" + stage.id + "]";
    if (selected && dirty) text += "  *";
    return text;
}

const char* sessionStateLabel(stg::SessionState state) {
    switch (state) {
    case stg::SessionState::Playing: return "Playing";
    case stg::SessionState::StageClear: return "Stage Clear";
    case stg::SessionState::GameOver: return "Game Over";
    }
    return "Unknown";
}

std::string secondsLabel(int tick) {
    char buffer[32]{};
    std::snprintf(buffer, sizeof(buffer), "%.2fs", static_cast<double>(tick) / 60.0);
    return buffer;
}

} // namespace

StageEditorApp::StageEditorApp(tools::ToolConfig config) : tools::ToolApplication(std::move(config)) {}

// ---------------------------------------------------------------------------
// Startup / frame lifecycle
// ---------------------------------------------------------------------------

void StageEditorApp::requestScreenshot(const std::filesystem::path& path, bool quitAfter, int tick) {
    screenshotPath_ = path;
    screenshotQuitAfter_ = quitAfter;
    screenshotTick_ = tick;
    screenshotRequested_ = false;
    screenshotRequestFrame_ = frameCounter_ + 8;
}

void StageEditorApp::onStart() {
    applyImGuiStyle();
    setWindowTitle("Vulkan STG - Stage Editor");
    setClearColor(Color{0.015f, 0.012f, 0.03f, 1.0f});
    lastContentError_ = lastError();
    contentAvailable_ = content().loaded();
    afterContentLoaded();
    if (screenshotTick_ >= 0 && contentAvailable_ && !document_.stage().id.empty()) {
        preview_.playing = false;
        seekPreviewTo(screenshotTick_);
    }
    hasEverDrawn_ = false;
}

void StageEditorApp::applyImGuiStyle() {
    ImGui::StyleColorsDark();
    ImGuiStyle& style = ImGui::GetStyle();
    style.WindowRounding = 4.0f;
    style.ChildRounding = 3.0f;
    style.FrameRounding = 3.0f;
    style.GrabRounding = 3.0f;
    style.TabRounding = 3.0f;
    style.PopupRounding = 4.0f;
    style.ScrollbarRounding = 4.0f;
    style.WindowBorderSize = 1.0f;
    style.FrameBorderSize = 0.0f;
    style.WindowPadding = ImVec2(8.0f, 6.0f);
    style.FramePadding = ImVec2(6.0f, 3.0f);
    style.ItemSpacing = ImVec2(7.0f, 5.0f);
    style.ItemInnerSpacing = ImVec2(6.0f, 4.0f);
    style.IndentSpacing = 16.0f;
    style.ScrollbarSize = 12.0f;
    style.GrabMinSize = 9.0f;

    ImVec4* colors = style.Colors;
    colors[ImGuiCol_WindowBg] = ImVec4(0.055f, 0.052f, 0.075f, 0.97f);
    colors[ImGuiCol_ChildBg] = ImVec4(0.035f, 0.035f, 0.052f, 0.70f);
    colors[ImGuiCol_PopupBg] = ImVec4(0.075f, 0.070f, 0.098f, 0.98f);
    colors[ImGuiCol_Border] = ImVec4(0.22f, 0.21f, 0.30f, 0.75f);
    colors[ImGuiCol_FrameBg] = ImVec4(0.12f, 0.12f, 0.17f, 1.00f);
    colors[ImGuiCol_FrameBgHovered] = ImVec4(0.18f, 0.18f, 0.26f, 1.00f);
    colors[ImGuiCol_FrameBgActive] = ImVec4(0.23f, 0.22f, 0.33f, 1.00f);
    colors[ImGuiCol_TitleBg] = ImVec4(0.08f, 0.07f, 0.11f, 1.00f);
    colors[ImGuiCol_TitleBgActive] = ImVec4(0.13f, 0.11f, 0.18f, 1.00f);
    colors[ImGuiCol_MenuBarBg] = ImVec4(0.075f, 0.070f, 0.100f, 1.00f);
    colors[ImGuiCol_ScrollbarBg] = ImVec4(0.04f, 0.04f, 0.06f, 0.6f);
    colors[ImGuiCol_ScrollbarGrab] = ImVec4(0.28f, 0.26f, 0.38f, 0.9f);
    colors[ImGuiCol_CheckMark] = ImVec4(0.50f, 0.85f, 0.95f, 1.00f);
    colors[ImGuiCol_SliderGrab] = ImVec4(0.46f, 0.66f, 0.95f, 1.00f);
    colors[ImGuiCol_SliderGrabActive] = ImVec4(0.58f, 0.80f, 1.00f, 1.00f);
    colors[ImGuiCol_Button] = ImVec4(0.17f, 0.17f, 0.25f, 1.00f);
    colors[ImGuiCol_ButtonHovered] = ImVec4(0.25f, 0.25f, 0.36f, 1.00f);
    colors[ImGuiCol_ButtonActive] = ImVec4(0.33f, 0.33f, 0.48f, 1.00f);
    colors[ImGuiCol_Header] = ImVec4(0.20f, 0.20f, 0.30f, 1.00f);
    colors[ImGuiCol_HeaderHovered] = ImVec4(0.27f, 0.27f, 0.40f, 1.00f);
    colors[ImGuiCol_HeaderActive] = ImVec4(0.32f, 0.32f, 0.48f, 1.00f);
    colors[ImGuiCol_Separator] = ImVec4(0.26f, 0.25f, 0.35f, 0.7f);
    colors[ImGuiCol_Tab] = ImVec4(0.13f, 0.12f, 0.18f, 1.00f);
    colors[ImGuiCol_TabHovered] = ImVec4(0.30f, 0.42f, 0.65f, 1.00f);
    colors[ImGuiCol_TabActive] = ImVec4(0.22f, 0.30f, 0.50f, 1.00f);
    colors[ImGuiCol_Text] = ImVec4(0.90f, 0.90f, 0.94f, 1.00f);
    colors[ImGuiCol_TextDisabled] = ImVec4(0.55f, 0.55f, 0.63f, 1.00f);
}

void StageEditorApp::onUi(double deltaSeconds) {
    const Layout layout = computeLayout();

    const std::uint64_t currentHash = hashStage(document_.stage());
    if (currentHash != lastObservedStageHash_) {
        lastObservedStageHash_ = currentHash;
        lastDocumentChangeTime_ = ImGui::GetTime();
        sessionStale_ = session_ != nullptr && currentHash != sessionStageHash_;
        validationHash_ = 0;
    }
    refreshValidation();
    updatePreview(deltaSeconds);

    drawMenuBar(layout);
    if (!panelsHidden_) {
        drawOutlinePane(layout);
        drawInspectorPane(layout);
        drawTimelinePane(layout);
    }
    drawPreviewToolbarPane(layout);
    if (!panelsHidden_) drawStatusBar(layout);
    updatePreviewRect(layout);

    if (!contentAvailable_ || document_.stage().id.empty()) drawEmptyContentOverlay(layout);

    drawModals();
    handleKeyboardShortcuts();

    ++frameCounter_;
    if (!screenshotPath_.empty() && !screenshotRequested_ && frameCounter_ >= screenshotRequestFrame_) {
        renderer().requestScreenshot(screenshotPath_);
        screenshotRequested_ = true;
        setStatus("Screenshot requested: " + screenshotPath_.string());
    }
    if (screenshotQuitAfter_ && screenshotRequested_ && frameCounter_ > screenshotRequestFrame_ + 2) {
        requestQuit();
    }
    hasEverDrawn_ = true;
}

void StageEditorApp::onRender(Renderer2D& renderer, double deltaSeconds) {
    (void)deltaSeconds;
    if (session_ == nullptr) {
        renderer.drawGradient(Rect{0.0f, 0.0f, 960.0f, 720.0f}, Color{0.02f, 0.015f, 0.05f, 1.0f},
                              Color{0.055f, 0.03f, 0.11f, 1.0f});
        renderer.drawText("Stage Editor - no live preview", Vec2f{250.0f, 336.0f}, 2.2f,
                          Color{0.65f, 0.62f, 0.78f, 1.0f}, true);
        renderer.drawText("Open a content root or select a stage to preview it here.", Vec2f{236.0f, 366.0f},
                          1.4f, Color{0.45f, 0.43f, 0.58f, 1.0f}, true);
        return;
    }
    render::drawSession(*session_, content(), assets(), renderer, true, true);
}

void StageEditorApp::onContentReloaded() {
    afterContentLoaded();
    if (contentAvailable_) {
        setStatus("Content reloaded: " + content().root().string());
    }
}

void StageEditorApp::onShutdown() {
    session_.reset();
}

StageEditorApp::Layout StageEditorApp::computeLayout() const {
    Layout layout;
    const ImVec2 display = ImGui::GetIO().DisplaySize;
    layout.width = std::max(320.0f, display.x);
    layout.height = std::max(240.0f, display.y);
    layout.menuHeight = ImGui::GetFrameHeight();

    float outlineWidth = kOutlineWidth;
    float inspectorWidth = kInspectorWidth;
    if (layout.width < 1180.0f) {
        outlineWidth = 244.0f;
        inspectorWidth = 336.0f;
    }
    if (layout.width < 820.0f) {
        outlineWidth = 200.0f;
        inspectorWidth = 280.0f;
    }
    float timelineHeight = kTimelineHeight;
    if (layout.height < 760.0f) timelineHeight = std::max(170.0f, layout.height * 0.26f);
    float statusHeight = kStatusBarHeight;
    if (panelsHidden_) {
        outlineWidth = 0.0f;
        inspectorWidth = 0.0f;
        timelineHeight = 0.0f;
        statusHeight = 0.0f;
    }

    const float centerHeight = std::max(120.0f, layout.height - layout.menuHeight - timelineHeight - statusHeight);
    layout.outlineX = 0.0f;
    layout.outlineY = layout.menuHeight;
    layout.outlineW = std::min(outlineWidth, layout.width * 0.34f);
    layout.outlineH = centerHeight;
    layout.inspectorW = std::min(inspectorWidth, layout.width * 0.36f);
    layout.inspectorX = layout.width - layout.inspectorW;
    layout.inspectorY = layout.menuHeight;
    layout.inspectorH = centerHeight;
    layout.timelineY = layout.menuHeight + centerHeight;
    layout.timelineH = timelineHeight;
    layout.statusY = layout.height - statusHeight;
    layout.statusH = statusHeight;
    layout.centreX = layout.outlineW;
    layout.centreY = layout.menuHeight;
    layout.centreW = std::max(64.0f, layout.inspectorX - layout.outlineW);
    layout.centreH = centerHeight;
    return layout;
}

void StageEditorApp::updatePreviewRect(const Layout& layout) {
    const tools::ScreenMapping mapping = screenMapping();
    if (mapping.scale <= 0.0001f) return;
    const float top = layout.centreY + previewToolbarHeight_ + 4.0f;
    const float bottom = layout.centreY + layout.centreH;
    const float left = layout.centreX;
    const float right = layout.centreX + layout.centreW;
    if (bottom <= top || right <= left) return;
    const Vec2f topLeft = mapping.toLogical(Vec2f{left, top});
    const Vec2f bottomRight = mapping.toLogical(Vec2f{right, bottom});
    Rect preview{topLeft.x, topLeft.y, bottomRight.x - topLeft.x, bottomRight.y - topLeft.y};
    const Rect world = mapping.logical;
    if (world.w > 0.0f && world.h > 0.0f) {
        const float x0 = std::max(preview.x, world.x);
        const float y0 = std::max(preview.y, world.y);
        const float x1 = std::min(preview.x + preview.w, world.x + world.w);
        const float y1 = std::min(preview.y + preview.h, world.y + world.h);
        preview = Rect{x0, y0, std::max(0.0f, x1 - x0), std::max(0.0f, y1 - y0)};
    }
    setPreviewRect(preview);
}

// ---------------------------------------------------------------------------
// Menu bar
// ---------------------------------------------------------------------------

void StageEditorApp::drawMenuBar(const Layout& layout) {
    (void)layout;
    if (!ImGui::BeginMainMenuBar()) return;

    const bool hasStage = contentAvailable_ && !document_.stage().id.empty();
    const bool canSave = hasStage;
    const bool canUndo = document_.canUndo();
    const bool canRedo = document_.canRedo();
    const bool eventSelected = selectedEvent_ >= 0 && selectedEvent_ < static_cast<int>(document_.stage().events.size());

    if (ImGui::BeginMenu("File")) {
        if (ImGui::MenuItem("New Stage", "Ctrl+N")) createNewStage();
        if (ImGui::MenuItem("Duplicate Stage")) duplicateCurrentStage();
        if (ImGui::MenuItem("Delete Stage...", nullptr, false, hasStage)) {
            deleteStageId_ = documentOriginalId_;
            showDeleteStageModal_ = true;
        }
        ImGui::Separator();
        if (ImGui::MenuItem("Save Stage", "Ctrl+S", false, canSave)) saveCurrentStage();
        if (ImGui::MenuItem("Save Stage As...", "Ctrl+Shift+S", false, canSave)) {
            pathInput_ = contentAvailable_
                             ? (content().stagesDirectory() / (document_.stage().id + ".json")).string()
                             : std::string{};
            showSaveAsModal_ = true;
        }
        if (ImGui::MenuItem("Save All", nullptr, false, hasStage)) saveAllDocuments(true);
        ImGui::Separator();
        if (ImGui::MenuItem("Import Stage...")) {
            pathInput_ = contentAvailable_ ? content().stagesDirectory().string() : std::string{};
            showImportModal_ = true;
        }
        if (ImGui::MenuItem("Open Content...")) {
            pathInput_ = contentRoot().string();
            showOpenContentModal_ = true;
        }
        if (ImGui::MenuItem("Reload Content", nullptr, false, contentAvailable_)) requestPendingAction(PendingAction::ReloadContent);
        ImGui::Separator();
        if (ImGui::MenuItem("Exit")) requestPendingAction(PendingAction::Exit);
        ImGui::EndMenu();
    }

    if (ImGui::BeginMenu("Edit")) {
        if (ImGui::MenuItem("Undo", "Ctrl+Z", false, canUndo)) undoStage();
        if (ImGui::MenuItem("Redo", "Ctrl+Y", false, canRedo)) redoStage();
        ImGui::Separator();
        if (ImGui::MenuItem("Duplicate Event", "Ctrl+D", false, eventSelected)) duplicateSelectedEvent();
        if (ImGui::MenuItem("Delete Event", "Delete", false, eventSelected)) deleteSelectedEvent();
        ImGui::Separator();
        if (ImGui::BeginMenu("Add Event at Playhead", hasStage)) {
            for (const data::StageEventType type :
                 {data::StageEventType::Wave, data::StageEventType::Dialogue, data::StageEventType::Boss,
                  data::StageEventType::Clear}) {
                if (ImGui::MenuItem(eventMenuLabel(type))) addEventAt(type, preview_.playhead);
            }
            ImGui::EndMenu();
        }
        if (ImGui::MenuItem("Sort Events by Tick", nullptr, false, hasStage)) {
            const data::Stage before = document_.stage();
            document_.sortEvents();
            commitStageEdit(before, 0);
            selectedEvent_ = -1;
            setStatus("Events sorted by tick.");
        }
        ImGui::EndMenu();
    }

    if (ImGui::BeginMenu("Playback")) {
        if (ImGui::MenuItem(preview_.playing ? "Pause" : "Play", "Space")) {
            if (!preview_.playing) {
                if (sessionStale_) buildSession();
                if (preview_.playhead >= document_.stage().length) seekPreviewTo(0);
                preview_.playing = session_ != nullptr;
            } else {
                preview_.playing = false;
            }
        }
        if (ImGui::MenuItem("Step 1 Tick", ".")) stepPreviewOnce();
        if (ImGui::MenuItem("Restart", "R")) restartPreview(preview_.playing);
        if (ImGui::MenuItem("Seek to Start")) seekPreviewTo(0);
        ImGui::Separator();
        if (ImGui::MenuItem("Skip Dialogue", nullptr, false, session_ && session_->dialogueActive())) {
            session_->skipDialogue();
        }
        if (ImGui::MenuItem("Autopilot", nullptr, preview_.autopilot)) {
            preview_.autopilot = !preview_.autopilot;
        }
        if (ImGui::MenuItem("Rebuild Preview")) buildSession();
        ImGui::EndMenu();
    }

    if (ImGui::BeginMenu("View")) {
        if (ImGui::MenuItem(panelsHidden_ ? "Show Editor Panels" : "Focus Preview (hide panels)", "F11")) {
            panelsHidden_ = !panelsHidden_;
        }
        ImGui::MenuItem("ImGui Demo Window", nullptr, &showImGuiDemo_);
        if (ImGui::MenuItem("Reset Timeline View")) timeline_.reset();
        ImGui::EndMenu();
    }

    if (ImGui::BeginMenu("Help")) {
        if (ImGui::MenuItem("Controls...")) showControlsModal_ = true;
        if (ImGui::MenuItem("About...")) showAboutModal_ = true;
        ImGui::EndMenu();
    }

    // Right-aligned content-root display.
    const std::string rootLabel = contentAvailable_ ? tools::ui::shortenPath(content().root(), 72)
                                                    : std::string("no content root");
    const float textWidth = ImGui::CalcTextSize(rootLabel.c_str()).x;
    const float available = ImGui::GetWindowWidth() - textWidth - 24.0f;
    if (available > ImGui::GetWindowWidth() * 0.45f) {
        ImGui::SameLine(available);
        ImGui::TextDisabled("%s", rootLabel.c_str());
    }
    ImGui::EndMainMenuBar();
}

// ---------------------------------------------------------------------------
// Left outline: stage library + event list + content status
// ---------------------------------------------------------------------------

void StageEditorApp::drawOutlinePane(const Layout& layout) {
    ImGui::SetNextWindowPos(ImVec2(layout.outlineX, layout.outlineY));
    ImGui::SetNextWindowSize(ImVec2(layout.outlineW, layout.outlineH));
    if (ImGui::Begin("##OutlinePane", nullptr, kPaneFlags)) {
        ImGui::TextUnformatted("STAGE LIBRARY");
        ImGui::SameLine();
        if (contentAvailable_) {
            ImGui::TextDisabled("(%zu)", content().stageIds().size());
        }
        ImGui::Separator();

        const int stageCount = contentAvailable_ ? static_cast<int>(content().stageIds().size()) : 0;
        const float stagesHeight =
            clamp(30.0f + static_cast<float>(std::max(1, stageCount)) * 23.0f, 56.0f,
                  std::max(56.0f, std::min(180.0f, layout.outlineH * 0.30f)));
        ImGui::BeginChild("##StageList", ImVec2(0.0f, stagesHeight), true);
        if (!contentAvailable_) {
            ImGui::TextWrapped("No content root loaded. Use File > Open Content... to choose a folder containing "
                               "game.json.");
        } else if (content().stageIds().empty()) {
            ImGui::TextWrapped("This content root contains no stage documents yet. Create a new stage below.");
        } else {
            for (const std::string& id : content().stageIds()) {
                const data::Stage* stage = content().findStage(id);
                if (stage == nullptr) continue;
                const bool selected = id == documentOriginalId_;
                const bool dirty = selected && document_.dirty();
                ImGui::PushID(id.c_str());
                if (ImGui::Selectable(stageRowText(*stage, selected, dirty).c_str(), selected)) {
                    if (!selected) requestPendingAction(PendingAction::SelectStage, id);
                }
                if (ImGui::BeginPopupContextItem("StageContext")) {
                    if (ImGui::MenuItem("Select", nullptr, false, !selected)) {
                        requestPendingAction(PendingAction::SelectStage, id);
                    }
                    if (ImGui::MenuItem("Duplicate")) {
                        requestPendingAction(PendingAction::DuplicateStage, id);
                    }
                    if (ImGui::MenuItem("Delete...", nullptr, false, !content().stageIds().empty())) {
                        deleteStageId_ = id;
                        showDeleteStageModal_ = true;
                    }
                    ImGui::EndPopup();
                }
                ImGui::PopID();
            }
        }
        ImGui::EndChild();

        const float buttonWidth = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x * 2.0f) / 3.0f;
        if (ImGui::Button("New", ImVec2(buttonWidth, 0.0f))) createNewStage();
        ImGui::SameLine();
        if (ImGui::Button("Duplicate", ImVec2(buttonWidth, 0.0f))) duplicateCurrentStage();
        ImGui::SameLine();
        if (ImGui::Button("Delete", ImVec2(buttonWidth, 0.0f)) && contentAvailable_ && !document_.stage().id.empty()) {
            deleteStageId_ = documentOriginalId_;
            showDeleteStageModal_ = true;
        }

        ImGui::Spacing();
        ImGui::TextUnformatted("EVENTS");
        ImGui::SameLine();
        if (contentAvailable_) ImGui::TextDisabled("(%zu)", document_.stage().events.size());
        ImGui::SameLine(ImGui::GetWindowWidth() - 64.0f);
        if (ImGui::Button("+ Add", ImVec2(52.0f, 0.0f))) ImGui::OpenPopup("AddEventMenu");
        if (ImGui::BeginPopup("AddEventMenu")) {
            for (const data::StageEventType type :
                 {data::StageEventType::Wave, data::StageEventType::Dialogue, data::StageEventType::Boss,
                  data::StageEventType::Clear}) {
                if (ImGui::MenuItem(eventMenuLabel(type))) {
                    addEventAt(type, preview_.playhead);
                }
            }
            ImGui::EndPopup();
        }
        ImGui::Separator();

        const float footerHeight = 84.0f;
        const float eventsHeight = std::max(60.0f, ImGui::GetContentRegionAvail().y - footerHeight);
        ImGui::BeginChild("##EventList", ImVec2(0.0f, eventsHeight), true);
        if (document_.stage().events.empty()) {
            ImGui::TextWrapped("No events. Use \"+ Add\" or the timeline context menu to add waves, dialogue, a boss "
                               "or a clear event.");
        } else {
            for (int index = 0; index < static_cast<int>(document_.stage().events.size()); ++index) {
                const data::StageEvent& event = document_.stage().events[static_cast<std::size_t>(index)];
                ImGui::PushID(index);
                ImGui::PushStyleColor(ImGuiCol_Text, ui::eventColor(event.type));
                const bool selected = index == selectedEvent_;
                if (ImGui::Selectable(eventRowText(event).c_str(), selected)) selectEvent(index);
                ImGui::PopStyleColor();
                if (ImGui::BeginPopupContextItem("EventContext")) {
                    selectedEvent_ = index;
                    if (ImGui::MenuItem("Select & Seek")) selectEvent(index);
                    if (ImGui::MenuItem("Duplicate")) {
                        selectedEvent_ = index;
                        duplicateSelectedEvent();
                    }
                    if (ImGui::MenuItem("Delete")) {
                        selectedEvent_ = index;
                        deleteSelectedEvent();
                    }
                    if (ImGui::MenuItem("Set Tick to Playhead")) {
                        const data::Stage before = document_.stage();
                        document_.stage().events[static_cast<std::size_t>(index)].tick = preview_.playhead;
                        commitStageEdit(before, 0);
                        ensureSortedAndReselect(index);
                    }
                    ImGui::EndPopup();
                }
                ImGui::PopID();
            }
        }
        ImGui::EndChild();

        ImGui::Separator();
        if (contentAvailable_) {
            ImGui::TextDisabled("Content: %s", content().manifest().title.c_str());
            ImGui::TextDisabled("%s", tools::ui::shortenPath(content().root(), 44).c_str());
        } else {
            ImGui::TextColored(ImVec4(0.95f, 0.45f, 0.45f, 1.0f), "No content loaded");
        }
        if (ImGui::Button("Open Content...", ImVec2(-1.0f, 0.0f))) {
            pathInput_ = contentRoot().string();
            showOpenContentModal_ = true;
        }
        if (ImGui::Button("Reload Content", ImVec2(-1.0f, 0.0f))) requestPendingAction(PendingAction::ReloadContent);
    }
    ImGui::End();
}

// ---------------------------------------------------------------------------
// Centre preview toolbar
// ---------------------------------------------------------------------------

void StageEditorApp::drawPreviewToolbarPane(const Layout& layout) {
    ImGui::SetNextWindowPos(ImVec2(layout.centreX, layout.centreY));
    ImGui::SetNextWindowSizeConstraints(ImVec2(layout.centreW, 0.0f), ImVec2(layout.centreW, 360.0f));
    if (ImGui::Begin("##PreviewControls", nullptr, kPaneFlags | ImGuiWindowFlags_NoScrollbar)) {
        const float buttonHeight = ImGui::GetFrameHeight();

        // Row 1: transport controls + tick/state.
        if (ImGui::Button(preview_.playing ? "Pause" : "Play", ImVec2(70.0f, buttonHeight))) {
            if (!preview_.playing) {
                if (sessionStale_) buildSession();
                if (session_ != nullptr &&
                    (preview_.playhead >= document_.stage().length ||
                     session_->state() != stg::SessionState::Playing)) {
                    seekPreviewTo(0);
                }
                preview_.playing = session_ != nullptr;
            } else {
                preview_.playing = false;
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Step", ImVec2(56.0f, buttonHeight))) stepPreviewOnce();
        ImGui::SameLine();
        if (ImGui::Button("Restart", ImVec2(70.0f, buttonHeight))) restartPreview(preview_.playing);
        ImGui::SameLine();
        ImGui::SetNextItemWidth(108.0f);
        int speedIndex = 2;
        const float speeds[] = {0.25f, 0.5f, 1.0f, 2.0f, 4.0f};
        for (int i = 0; i < 5; ++i) {
            if (std::fabs(preview_.speed - speeds[i]) < 0.001f) speedIndex = i;
        }
        const char* speedLabels[] = {"0.25x", "0.5x", "1x", "2x", "4x"};
        if (ImGui::Combo("##Speed", &speedIndex, speedLabels, 5)) preview_.speed = speeds[speedIndex];
        ImGui::SameLine();
        if (session_ != nullptr) {
            ImGui::Text("tick %d / %d   %s   [%s]", session_->tickCount(), document_.stage().length,
                        secondsLabel(session_->tickCount()).c_str(), sessionStateLabel(session_->state()));
        } else {
            ImGui::TextDisabled("no preview session");
        }
        if (sessionStale_) {
            ImGui::SameLine();
            ImGui::TextColored(ImVec4(1.0f, 0.72f, 0.25f, 1.0f), "stale - pause to refresh");
        }

        // Row 2: seek slider.
        const int maxTick = std::max(1, document_.stage().length);
        int seekTick = std::min(std::max(0, preview_.playhead), maxTick);
        ImGui::SetNextItemWidth(-1.0f);
        ImGui::SliderInt("##Seek", &seekTick, 0, maxTick, "seek tick %d", ImGuiSliderFlags_AlwaysClamp);
        if (ImGui::IsItemActive() && seekTick != preview_.playhead) seekPreviewTo(seekTick);

        // Row 3: seed, character, difficulty and preview flags.
        ImGui::SetNextItemWidth(190.0f);
        const bool seedEnter = ui::inputString("##Seed", preview_.seedText, ImGuiInputTextFlags_EnterReturnsTrue);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Preview seed (decimal or 0x hex). Press Enter or Apply.");
        ImGui::SameLine();
        if (ImGui::Button("Apply Seed") || seedEnter) applySeedText();
        ImGui::SameLine();
        if (ImGui::Button("Random")) randomizeSeed();

        ImGui::SameLine();
        ImGui::SetNextItemWidth(104.0f);
        int difficulty = static_cast<int>(preview_.difficulty);
        if (ImGui::Combo("##Difficulty", &difficulty, "Easy\0Normal\0Hard\0Lunatic\0")) {
            preview_.difficulty = static_cast<data::Difficulty>(difficulty);
            buildSession();
        }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Preview difficulty");

        if (contentAvailable_) {
            ImGui::SameLine();
            ImGui::SetNextItemWidth(128.0f);
            std::string character = preview_.characterId;
            if (ImGui::BeginCombo("##Character", character.empty() ? "(no character)" : character.c_str())) {
                for (const std::string& id : content().characterIds()) {
                    const bool selected = id == character;
                    if (ImGui::Selectable(id.c_str(), selected)) {
                        preview_.characterId = id;
                        buildSession();
                    }
                    if (selected) ImGui::SetItemDefaultFocus();
                }
                ImGui::EndCombo();
            }
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("Preview character");
        }

        if (ImGui::Checkbox("Autopilot", &preview_.autopilot)) {
            // No rebuild needed: input only affects future ticks.
        }
        ImGui::SameLine();
        if (ImGui::Checkbox("Invulnerable", &preview_.invulnerable)) buildSession();
        ImGui::SameLine();
        if (ImGui::Checkbox("Preview mode", &preview_.previewMode)) buildSession();
        ImGui::SameLine();
        if (ImGui::SmallButton(panelsHidden_ ? "Show Panels (F11)" : "Hide Panels (F11)")) {
            panelsHidden_ = !panelsHidden_;
        }
        ImGui::SameLine();
        if (session_ != nullptr && session_->dialogueActive()) {
            ImGui::TextColored(ImVec4(0.98f, 0.78f, 0.38f, 1.0f), "dialogue line %d%s",
                               session_->dialogueLineIndex() + 1,
                               session_->dialogueWaitingForInput() ? " (waiting)" : "");
        }

        // Row 4: HUD summary.
        if (session_ != nullptr) {
            ImGui::Separator();
            ImGui::Text("bullets %zu   score %d   lives %d   bombs %d   power %d   graze %d",
                        session_->bullets().activeCount(), session_->score(), session_->lives(), session_->bombs(),
                        session_->power(), session_->graze());
            if (session_->bossActive()) {
                ImGui::SameLine();
                ImGui::TextColored(ImVec4(0.95f, 0.45f, 0.55f, 1.0f), "   boss %.0f%% %s",
                                   static_cast<double>(session_->bossHpRatio()) * 100.0,
                                   session_->currentBossPattern().c_str());
            }
        } else if (!preview_.error.empty()) {
            ImGui::TextColored(ImVec4(0.95f, 0.45f, 0.45f, 1.0f), "Preview unavailable: %s", preview_.error.c_str());
        }
    }
    previewToolbarHeight_ = ImGui::GetWindowHeight();
    ImGui::End();
}

// ---------------------------------------------------------------------------
// Right inspector pane
// ---------------------------------------------------------------------------

void StageEditorApp::drawInspectorPane(const Layout& layout) {
    ImGui::SetNextWindowPos(ImVec2(layout.inspectorX, layout.inspectorY));
    ImGui::SetNextWindowSize(ImVec2(layout.inspectorW, layout.inspectorH));
    if (ImGui::Begin("##InspectorPane", nullptr, kPaneFlags)) {
        inspectors_.draw(*this);
    }
    ImGui::End();
}

void StageEditorApp::drawTimelinePane(const Layout& layout) {
    ImGui::SetNextWindowPos(ImVec2(0.0f, layout.timelineY));
    ImGui::SetNextWindowSize(ImVec2(layout.width, layout.timelineH));
    if (ImGui::Begin("##TimelinePane", nullptr, kPaneFlags | ImGuiWindowFlags_NoScrollWithMouse)) {
        timeline_.draw(*this);
    }
    ImGui::End();
}

// ---------------------------------------------------------------------------
// Status bar + empty content overlay
// ---------------------------------------------------------------------------

void StageEditorApp::drawStatusBar(const Layout& layout) {
    ImGui::SetNextWindowPos(ImVec2(0.0f, layout.statusY));
    ImGui::SetNextWindowSize(ImVec2(layout.width, layout.statusH));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8.0f, 4.0f));
    if (ImGui::Begin("##StatusBar", nullptr, kBarFlags)) {
        const bool hasStage = contentAvailable_ && !document_.stage().id.empty();
        if (contentAvailable_) {
            ImGui::Text("%s", content().manifest().title.c_str());
            ImGui::SameLine();
            ImGui::TextDisabled("| %s", tools::ui::shortenPath(content().root(), 52).c_str());
        } else {
            ImGui::TextColored(ImVec4(0.95f, 0.45f, 0.45f, 1.0f), "No content root loaded");
        }
        if (hasStage) {
            ImGui::SameLine();
            ImGui::Text(" | %s [%s]", document_.stage().name.c_str(), document_.stage().id.c_str());
            ImGui::SameLine();
            if (document_.dirty()) {
                ImGui::TextColored(ImVec4(1.0f, 0.78f, 0.30f, 1.0f), "* unsaved");
            } else {
                ImGui::TextColored(ImVec4(0.50f, 0.85f, 0.55f, 1.0f), "saved");
            }
            const int errors = validationErrorCount();
            const int warnings = validationWarningCount();
            ImGui::SameLine();
            if (errors > 0) {
                ImGui::TextColored(ImVec4(1.0f, 0.42f, 0.42f, 1.0f), "| %d errors", errors);
            } else {
                ImGui::TextColored(ImVec4(0.55f, 0.80f, 0.62f, 1.0f), "| valid");
            }
            if (warnings > 0) {
                ImGui::SameLine();
                ImGui::TextColored(ImVec4(1.0f, 0.80f, 0.35f, 1.0f), "%d warnings", warnings);
            }
        }
        if (session_ != nullptr) {
            ImGui::SameLine();
            ImGui::TextDisabled("| preview tick %d", session_->tickCount());
        }
        ImGui::SameLine();
        const double now = ImGui::GetTime();
        if (!statusMessage_.empty() && now - statusTime_ < 8.0) {
            ImGui::TextColored(statusIsError_ ? ImVec4(1.0f, 0.45f, 0.45f, 1.0f) : ImVec4(0.55f, 0.85f, 0.95f, 1.0f),
                               "| %s", statusMessage_.c_str());
        } else {
            ImGui::TextDisabled("| %s", hasEverDrawn_ ? "ready" : "starting up");
        }
        const char* fps = nullptr;
        char fpsBuffer[64]{};
        std::snprintf(fpsBuffer, sizeof(fpsBuffer), " %.0f fps", static_cast<double>(ImGui::GetIO().Framerate));
        fps = fpsBuffer;
        const float fpsWidth = ImGui::CalcTextSize(fps).x;
        ImGui::SameLine(ImGui::GetWindowWidth() - fpsWidth - 16.0f);
        ImGui::TextDisabled("%s", fps);
    }
    ImGui::End();
    ImGui::PopStyleVar();
}

void StageEditorApp::drawEmptyContentOverlay(const Layout& layout) {
    ImGui::SetNextWindowPos(ImVec2(layout.centreX + 24.0f, layout.centreY + 160.0f));
    ImGui::SetNextWindowSize(ImVec2(std::min(560.0f, layout.centreW - 48.0f), 0.0f));
    ImGui::SetNextWindowSizeConstraints(ImVec2(280.0f, 0.0f), ImVec2(640.0f, 420.0f));
    if (ImGui::Begin("##EmptyContent", nullptr,
                     kPaneFlags | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoScrollbar)) {
        if (!contentAvailable_) {
            ImGui::TextColored(ImVec4(1.0f, 0.55f, 0.45f, 1.0f), "No content root is loaded.");
            if (!lastContentError_.empty()) {
                ImGui::Spacing();
                ImGui::TextWrapped("%s", lastContentError_.c_str());
            }
            ImGui::Spacing();
            ImGui::TextWrapped("Choose the folder that contains game.json. The bundled demo content is copied next "
                               "to the executable by the build.");
            if (ImGui::Button("Open Content...", ImVec2(160.0f, 0.0f))) {
                pathInput_ = contentRoot().string();
                showOpenContentModal_ = true;
            }
            ImGui::SameLine();
            if (ImGui::Button("Use Default Content", ImVec2(180.0f, 0.0f))) {
                openContentPath(defaultContentRoot());
            }
        } else {
            ImGui::TextColored(ImVec4(1.0f, 0.78f, 0.30f, 1.0f), "This content root has no stage documents.");
            ImGui::Spacing();
            ImGui::TextWrapped("Create a stage to start editing, or pick another content root.");
            if (ImGui::Button("New Stage", ImVec2(140.0f, 0.0f))) createNewStage();
            ImGui::SameLine();
            if (ImGui::Button("Open Content...", ImVec2(160.0f, 0.0f))) {
                pathInput_ = contentRoot().string();
                showOpenContentModal_ = true;
            }
        }
    }
    ImGui::End();
}

// ---------------------------------------------------------------------------
// Modals
// ---------------------------------------------------------------------------

void StageEditorApp::drawModals() {
    drawAboutModal();
    drawControlsModal();
    drawDirtyModal();
    drawDeleteStageModal();
    drawSaveAsModal();
    drawOpenContentModal();
    drawImportStageModal();
    drawErrorModal();
    inspectors_.drawDialogueEditorModal(*this);
}

void StageEditorApp::drawAboutModal() {
    if (showAboutModal_) ImGui::OpenPopup("About Stage Editor");
    if (ImGui::BeginPopupModal("About Stage Editor", &showAboutModal_, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextUnformatted("Vulkan STG - Stage Editor");
        ImGui::TextDisabled("Stage timeline, background, dialogue and character editor.");
        ImGui::Separator();
        ImGui::Text("Target        : vstg_stage_editor");
        ImGui::Text("Engine        : vstg::engine_tools (Vulkan + GLFW + Dear ImGui)");
        ImGui::Text("Content root  : %s", contentRoot().string().c_str());
        ImGui::Text("Active stage  : %s", document_.stage().id.c_str());
        ImGui::Text("Undo / redo   : %zu / %zu", document_.undoDepth(), document_.redoDepth());
        ImGui::Separator();
        ImGui::TextWrapped("All simulation is deterministic and 60 Hz. The preview uses the same GameSession and "
                           "GameRenderer as the game runtime; replays are supported by the engine and can be recorded "
                           "there. Press F1 or Help > Controls for keyboard shortcuts.");
        ImGui::Spacing();
        if (ImGui::Button("Close", ImVec2(120.0f, 0.0f))) {
            showAboutModal_ = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
}

void StageEditorApp::drawControlsModal() {
    if (showControlsModal_) ImGui::OpenPopup("Controls");
    if (ImGui::BeginPopupModal("Controls", &showControlsModal_, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextUnformatted("Timeline");
        ImGui::Separator();
        ImGui::Text("Left click      select event / scrub playhead");
        ImGui::Text("Drag event      move tick (30-tick grid, Shift for fine)");
        ImGui::Text("Drag playhead   scrub preview");
        ImGui::Text("Right click     event context menu / add event at tick");
        ImGui::Text("Ctrl + wheel    zoom timeline (centred on mouse)");
        ImGui::Text("Wheel           pan timeline; Fit resets");
        ImGui::Spacing();
        ImGui::TextUnformatted("Keyboard");
        ImGui::Separator();
        ImGui::Text("Space           play / pause preview");
        ImGui::Text(".               step one tick");
        ImGui::Text("R               restart preview");
        ImGui::Text("Ctrl+S          save stage");
        ImGui::Text("Ctrl+Shift+S    save stage as...");
        ImGui::Text("Ctrl+Z / Ctrl+Y undo / redo stage");
        ImGui::Text("Ctrl+D          duplicate selected event");
        ImGui::Text("Delete          delete selected event");
        ImGui::Text("F11             focus preview (hide/show panels)");
        ImGui::Spacing();
        if (ImGui::Button("Close", ImVec2(120.0f, 0.0f))) {
            showControlsModal_ = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
}

void StageEditorApp::drawDirtyModal() {
    if (showDirtyModal_) ImGui::OpenPopup("Unsaved Changes");
    if (ImGui::BeginPopupModal("Unsaved Changes", &showDirtyModal_, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextColored(ImVec4(1.0f, 0.78f, 0.30f, 1.0f), "There are unsaved edits.");
        ImGui::Spacing();
        ImGui::TextWrapped("Stage %s has unsaved changes and there may be unsaved background, character or dialogue "
                           "documents. Save before continuing?",
                           document_.stage().id.c_str());
        ImGui::Spacing();
        if (ImGui::Button("Save All & Continue", ImVec2(180.0f, 0.0f))) {
            if (saveAllDocuments(false)) {
                showDirtyModal_ = false;
                ImGui::CloseCurrentPopup();
                performPendingAction();
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Discard Changes", ImVec2(160.0f, 0.0f))) {
            showDirtyModal_ = false;
            ImGui::CloseCurrentPopup();
            discardAllEdits();
            performPendingAction();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(100.0f, 0.0f))) {
            showDirtyModal_ = false;
            pendingAction_ = PendingAction::None;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
}

void StageEditorApp::drawDeleteStageModal() {
    if (showDeleteStageModal_) ImGui::OpenPopup("Delete Stage");
    if (ImGui::BeginPopupModal("Delete Stage", &showDeleteStageModal_, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.45f, 1.0f), "Delete stage \"%s\"?", deleteStageId_.c_str());
        ImGui::Spacing();
        ImGui::TextWrapped("The stage JSON file is removed from the content root. If game.json lists this stage, the "
                           "reference is removed as well; all other stage ids are preserved.");
        ImGui::Spacing();
        ImGui::TextColored(ImVec4(1.0f, 0.78f, 0.30f, 1.0f),
                           "Any unsaved edits in this stage document will be lost.");
        ImGui::Spacing();
        if (ImGui::Button("Delete", ImVec2(120.0f, 0.0f))) {
            const std::string id = deleteStageId_;
            showDeleteStageModal_ = false;
            ImGui::CloseCurrentPopup();
            deleteStage(id);
            deleteStageId_.clear();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(120.0f, 0.0f))) {
            showDeleteStageModal_ = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
}

void StageEditorApp::drawSaveAsModal() {
    if (showSaveAsModal_) ImGui::OpenPopup("Save Stage As");
    if (ImGui::BeginPopupModal("Save Stage As", &showSaveAsModal_, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextUnformatted("Write the current stage document to a JSON path:");
        ImGui::SetNextItemWidth(560.0f);
        const bool enter = ui::inputString("##SaveAsPath", pathInput_, ImGuiInputTextFlags_EnterReturnsTrue);
        if (ImGui::Button("Save", ImVec2(120.0f, 0.0f)) || enter) {
            if (saveStageToPath(pathInput_)) {
                showSaveAsModal_ = false;
                ImGui::CloseCurrentPopup();
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(120.0f, 0.0f))) {
            showSaveAsModal_ = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
}

void StageEditorApp::drawOpenContentModal() {
    if (showOpenContentModal_) ImGui::OpenPopup("Open Content Root");
    if (ImGui::BeginPopupModal("Open Content Root", &showOpenContentModal_, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextUnformatted("Folder containing game.json:");
        ImGui::SetNextItemWidth(560.0f);
        const bool enter = ui::inputString("##ContentPath", pathInput_, ImGuiInputTextFlags_EnterReturnsTrue);
        ImGui::TextDisabled("Current: %s", contentRoot().string().c_str());
        if (ImGui::Button("Open", ImVec2(120.0f, 0.0f)) || enter) {
            if (pathInput_.empty()) {
                showError("Open Content Root", "Enter a folder path first.");
            } else {
                pendingOpenContentPath_ = pathInput_;
                showOpenContentModal_ = false;
                ImGui::CloseCurrentPopup();
                requestPendingAction(PendingAction::OpenContent, pathInput_);
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(120.0f, 0.0f))) {
            showOpenContentModal_ = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
}

void StageEditorApp::drawImportStageModal() {
    if (showImportModal_) ImGui::OpenPopup("Import Stage");
    if (ImGui::BeginPopupModal("Import Stage", &showImportModal_, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextUnformatted("Load a stage JSON file into the staged content root:");
        ImGui::SetNextItemWidth(560.0f);
        const bool enter = ui::inputString("##ImportPath", pathInput_, ImGuiInputTextFlags_EnterReturnsTrue);
        if (ImGui::Button("Import", ImVec2(120.0f, 0.0f)) || enter) {
            if (pathInput_.empty()) {
                showError("Import Stage", "Enter a JSON file path first.");
            } else {
                const std::string path = pathInput_;
                showImportModal_ = false;
                ImGui::CloseCurrentPopup();
                requestPendingAction(PendingAction::ImportStage, path);
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(120.0f, 0.0f))) {
            showImportModal_ = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
}

void StageEditorApp::drawErrorModal() {
    const char* popupId = "Error##StageEditor";
    if (showErrorModal_) ImGui::OpenPopup(popupId);
    if (ImGui::BeginPopupModal(popupId, &showErrorModal_, ImGuiWindowFlags_AlwaysAutoResize)) {
        if (!errorTitle_.empty()) {
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.55f, 0.45f, 1.0f));
            ImGui::TextWrapped("%s", errorTitle_.c_str());
            ImGui::PopStyleColor();
            ImGui::Spacing();
        }
        ImGui::TextWrapped("%s", errorMessage_.c_str());
        ImGui::Spacing();
        if (ImGui::Button("OK", ImVec2(120.0f, 0.0f))) {
            showErrorModal_ = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
}

// ---------------------------------------------------------------------------
// Status / errors / pending actions / shortcuts
// ---------------------------------------------------------------------------

void StageEditorApp::setStatus(std::string message, bool error) {
    statusMessage_ = std::move(message);
    statusIsError_ = error;
    statusTime_ = ImGui::GetTime();
}

void StageEditorApp::showError(std::string title, std::string message) {
    errorTitle_ = std::move(title);
    errorMessage_ = std::move(message);
    showErrorModal_ = true;
    setStatus(errorMessage_, true);
}

void StageEditorApp::handleKeyboardShortcuts() {
    if (anyModalOpen()) return;
    ImGuiIO& io = ImGui::GetIO();
    if (io.WantTextInput || ImGui::IsAnyItemActive()) return;
    const bool ctrl = io.KeyCtrl;
    const bool shift = io.KeyShift;

    if (ctrl && ImGui::IsKeyPressed(ImGuiKey_S)) {
        if (shift) {
            pathInput_ = contentAvailable_
                             ? (content().stagesDirectory() / (document_.stage().id + ".json")).string()
                             : std::string{};
            showSaveAsModal_ = true;
        } else {
            saveCurrentStage();
        }
    }
    if (ctrl && ImGui::IsKeyPressed(ImGuiKey_Z)) {
        if (shift) {
            redoStage();
        } else {
            undoStage();
        }
    }
    if (ctrl && ImGui::IsKeyPressed(ImGuiKey_Y)) redoStage();
    if (ctrl && ImGui::IsKeyPressed(ImGuiKey_N)) createNewStage();
    if (ctrl && ImGui::IsKeyPressed(ImGuiKey_D)) duplicateSelectedEvent();
    if (ImGui::IsKeyPressed(ImGuiKey_Delete)) deleteSelectedEvent();

    if (!ctrl && ImGui::IsKeyPressed(ImGuiKey_Space)) {
        if (!preview_.playing) {
            if (sessionStale_) buildSession();
            if (session_ != nullptr &&
                (preview_.playhead >= document_.stage().length ||
                 session_->state() != stg::SessionState::Playing)) {
                seekPreviewTo(0);
            }
            preview_.playing = session_ != nullptr;
        } else {
            preview_.playing = false;
        }
    }
    if (!ctrl && (ImGui::IsKeyPressed(ImGuiKey_Period) || ImGui::IsKeyPressed(ImGuiKey_KeypadDecimal))) {
        stepPreviewOnce();
    }
    if (!ctrl && ImGui::IsKeyPressed(ImGuiKey_R)) restartPreview(preview_.playing);
    if (ImGui::IsKeyPressed(ImGuiKey_F1)) showControlsModal_ = true;
    if (ImGui::IsKeyPressed(ImGuiKey_F11)) panelsHidden_ = !panelsHidden_;
    if (ImGui::IsKeyPressed(ImGuiKey_F12)) {
        screenshotPath_ = std::filesystem::current_path() / "stage_editor_screenshot.png";
        screenshotRequested_ = false;
        screenshotRequestFrame_ = frameCounter_ + 2;
        screenshotQuitAfter_ = false;
        setStatus("Screenshot requested: " + screenshotPath_.string());
    }
}

bool StageEditorApp::anyModalOpen() const {
    return showAboutModal_ || showControlsModal_ || showErrorModal_ || showSaveAsModal_ || showOpenContentModal_ ||
           showImportModal_ || showDeleteStageModal_ || showDirtyModal_ || dialogueEditorOpen_;
}

} // namespace vstg::stage_editor
