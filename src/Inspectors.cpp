#include "Inspectors.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

#include <imgui.h>

#include "StageEditorApp.hpp"
#include "UiHelpers.hpp"

namespace vstg::stage_editor {
namespace {

const ImVec4 kErrorColor{1.0f, 0.42f, 0.42f, 1.0f};
const ImVec4 kWarningColor{1.0f, 0.80f, 0.35f, 1.0f};
const ImVec4 kOkColor{0.55f, 0.85f, 0.60f, 1.0f};
const ImVec4 kMutedColor{0.58f, 0.58f, 0.66f, 1.0f};

void fieldWidth(float width) { ImGui::SetNextItemWidth(width); }

void hintWrapped(const char* text) {
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
    ImGui::TextWrapped("%s", text);
    ImGui::PopStyleColor();
}

void issueLine(const ValidationIssue& issue) {
    ImVec4 color = kMutedColor;
    if (issue.severity == IssueSeverity::Error) color = kErrorColor;
    else if (issue.severity == IssueSeverity::Warning) color = kWarningColor;
    ImGui::PushStyleColor(ImGuiCol_Text, color);
    ImGui::Bullet();
    ImGui::SameLine();
    ImGui::TextWrapped("%s", issue.message.c_str());
    ImGui::PopStyleColor();
}

void issueSummary(const std::vector<ValidationIssue>& issues) {
    const int errors = countIssues(issues, IssueSeverity::Error);
    const int warnings = countIssues(issues, IssueSeverity::Warning);
    if (errors > 0) {
        ImGui::TextColored(kErrorColor, "%d error%s", errors, errors == 1 ? "" : "s");
        ImGui::SameLine();
    }
    if (warnings > 0) {
        ImGui::TextColored(kWarningColor, "%d warning%s", warnings, warnings == 1 ? "" : "s");
    } else if (errors == 0) {
        ImGui::TextColored(kOkColor, "No validation issues");
    }
}

bool patternCombo(StageEditorApp& app, const char* id, std::string& value) {
    bool missing = false;
    const bool changed = ui::comboStringChecked(id, value, app.content().patternIds(), &missing);
    if (missing) {
        ImGui::PushStyleColor(ImGuiCol_Text, kErrorColor);
        ImGui::TextWrapped("Pattern '%s' does not exist in danmaku/.", value.c_str());
        ImGui::PopStyleColor();
    }
    return changed;
}

bool dialogueCombo(StageEditorApp& app, const char* id, std::string& value) {
    bool missing = false;
    const bool changed = ui::comboStringChecked(id, value, app.content().dialogueIds(), &missing);
    if (missing && !value.empty()) {
        ImGui::PushStyleColor(ImGuiCol_Text, kErrorColor);
        ImGui::TextWrapped("Dialogue '%s' does not exist in dialogue/.", value.c_str());
        ImGui::PopStyleColor();
    }
    return changed;
}

std::vector<std::string> textureNames(StageEditorApp& app) {
    std::vector<std::string> names;
    std::error_code error;
    const std::filesystem::path directory = app.content().texturesDirectory();
    if (!std::filesystem::is_directory(directory, error)) return names;
    for (const auto& entry : std::filesystem::directory_iterator(directory, error)) {
        if (!entry.is_regular_file()) continue;
        if (entry.path().extension() != ".png" && entry.path().extension() != ".jpg") continue;
        names.push_back(entry.path().stem().string());
    }
    std::sort(names.begin(), names.end());
    names.erase(std::unique(names.begin(), names.end()), names.end());
    return names;
}

const std::vector<std::string> kDropItemValues{"point", "power", "bomb", "life", "none"};

bool colorEdit(const char* label, Color& color, ImGuiColorEditFlags flags = 0) {
    float values[4] = {color.r, color.g, color.b, color.a};
    if (ImGui::ColorEdit4(label, values,
                          ImGuiColorEditFlags_Float | ImGuiColorEditFlags_AlphaBar | flags)) {
        color = Color{values[0], values[1], values[2], values[3]};
        return true;
    }
    return false;
}

void missingTextureHint(StageEditorApp& app, const std::string& texture) {
    if (texture.empty()) return;
    if (textureExists(app.content(), texture)) return;
    ImGui::PushStyleColor(ImGuiCol_Text, kWarningColor);
    ImGui::TextWrapped("Texture '%s' is not present in textures/.", texture.c_str());
    ImGui::PopStyleColor();
}

} // namespace

// ---------------------------------------------------------------------------
// Top-level tabs
// ---------------------------------------------------------------------------

void Inspectors::draw(StageEditorApp& app) {
    const bool hasEvent = app.selectedEvent() != nullptr;
    if (ImGui::BeginTabBar("##InspectorTabs", ImGuiTabBarFlags_None)) {
        if (ImGui::BeginTabItem("Stage")) {
            drawStageTab(app);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem(hasEvent ? "Event *" : "Event")) {
            drawEventTab(app);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Background")) {
            drawBackgroundTab(app);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Character")) {
            drawCharacterTab(app);
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }

    ImGui::Separator();
    if (ImGui::Button("Save All Documents", ImVec2(-1.0f, 0.0f))) {
        app.saveAllDocuments(true);
    }
    if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip("Writes the stage, edited backgrounds, characters and dialogues to the content root.");
    }
}

// ---------------------------------------------------------------------------
// Stage tab
// ---------------------------------------------------------------------------

void Inspectors::drawStageTab(StageEditorApp& app) {
    data::Stage& stage = app.document_.stage();
    if (stage.id.empty()) {
        ImGui::TextDisabled("No stage selected.");
        if (ImGui::Button("New Stage", ImVec2(-1.0f, 0.0f))) app.createNewStage();
        return;
    }

    auto edit = [&](auto&& widget) -> bool {
        editBefore_ = app.document_.stage();
        const bool changed = widget();
        if (changed) app.commitStageEdit(editBefore_, ImGui::GetItemID());
        return changed;
    };

    ui::sectionLabel("STAGE METADATA");
    fieldWidth(-1.0f);
    edit([&] { return ui::inputString("##StageId", stage.id); });
    hintWrapped("id (saved to stages/<id>.json; game.json references are updated on save)");
    fieldWidth(-1.0f);
    edit([&] { return ui::inputString("##StageName", stage.name); });
    ImGui::TextDisabled("name");

    fieldWidth(-1.0f);
    bool missingBackground = false;
    edit([&] {
        bool changed = ui::comboStringChecked("##StageBackground", stage.background, app.content().backgroundIds(),
                                              &missingBackground);
        return changed;
    });
    ImGui::TextDisabled("background");
    if (missingBackground) {
        ImGui::PushStyleColor(ImGuiCol_Text, kErrorColor);
        ImGui::TextWrapped("Background '%s' does not exist in backgrounds/.", stage.background.c_str());
        ImGui::PopStyleColor();
    }

    fieldWidth(-1.0f);
    edit([&] { return ui::inputString("##StageMusic", stage.music); });
    hintWrapped("music (metadata; the runtime has no audio playback yet)");

    fieldWidth(170.0f);
    edit([&] {
        bool changed = ImGui::InputInt("Length (ticks)", &stage.length, 60, 600);
        if (changed) stage.length = std::max(1, stage.length);
        return changed;
    });

    float spawn[2] = {stage.playerSpawn.x, stage.playerSpawn.y};
    fieldWidth(200.0f);
    edit([&] {
        const bool changed = ImGui::DragFloat2("playerSpawn", spawn, 1.0f, -64.0f, 1024.0f, "%.1f");
        if (changed) stage.playerSpawn = Vec2f{spawn[0], spawn[1]};
        return changed;
    });

    ImGui::Spacing();
    if (ImGui::Button("Save Stage", ImVec2(130.0f, 0.0f))) app.saveCurrentStage();
    ImGui::SameLine();
    if (ImGui::Button("Save Stage As...", ImVec2(140.0f, 0.0f))) {
        app.pathInput_ = (app.content().stagesDirectory() / (stage.id + ".json")).string();
        app.showSaveAsModal_ = true;
    }
    ImGui::SameLine();
    if (ImGui::Button("Revert", ImVec2(90.0f, 0.0f))) {
        app.discardAllEdits();
        app.setStatus("Reverted unsaved edits.");
    }

    drawValidationSection(app);

    ui::sectionLabel("STAGE SUMMARY");
    ImGui::Text("events      : %zu", stage.events.size());
    ImGui::Text("length      : %d ticks (%.1f s)", stage.length, static_cast<double>(stage.length) / 60.0);
    ImGui::Text("undo / redo : %zu / %zu", app.document_.undoDepth(), app.document_.redoDepth());
    ImGui::Text("preview     : %s", app.previewStateLabel().c_str());
    if (ImGui::TreeNode("Referenced patterns")) {
        std::vector<std::string> patterns;
        for (const data::StageEvent& event : stage.events) {
            auto push = [&patterns](const std::string& id) {
                if (!id.empty() && std::find(patterns.begin(), patterns.end(), id) == patterns.end()) {
                    patterns.push_back(id);
                }
            };
            if (event.type == data::StageEventType::Wave) push(event.wave.pattern);
            if (event.type == data::StageEventType::Boss) {
                for (const data::BossPhaseSpec& phase : event.boss.phases) push(phase.pattern);
            }
        }
        if (patterns.empty()) {
            ImGui::TextDisabled("No pattern references yet.");
        } else {
            for (const std::string& id : patterns) {
                const bool exists = app.content().findPattern(id) != nullptr;
                ImGui::BulletText("%s", id.c_str());
                if (!exists) {
                    ImGui::SameLine();
                    ImGui::TextColored(kErrorColor, "(missing)");
                }
            }
        }
        ImGui::TreePop();
    }
}

void Inspectors::drawValidationSection(StageEditorApp& app) {
    ui::sectionLabel("VALIDATION");
    const std::vector<ValidationIssue>& issues = app.validationIssues();
    issueSummary(issues);
    int shown = 0;
    for (const ValidationIssue& issue : issues) {
        if (issue.severity == IssueSeverity::Info) continue;
        issueLine(issue);
        if (++shown >= 24) {
            ImGui::TextDisabled("...");
            break;
        }
    }
    if (issues.empty()) {
        ImGui::TextColored(kOkColor, "Stage references resolve and values look sane.");
    }
}

// ---------------------------------------------------------------------------
// Event tab
// ---------------------------------------------------------------------------

void Inspectors::drawEventTab(StageEditorApp& app) {
    data::StageEvent* event = app.selectedEvent();
    if (event == nullptr) {
        ImGui::TextWrapped("Select an event in the timeline, the event list or click an event box to edit its "
                           "parameters.");
        ImGui::Spacing();
        ImGui::TextDisabled("Add an event at the current playhead:");
        if (ImGui::Button("Wave")) app.addEventAt(data::StageEventType::Wave, app.preview_.playhead);
        ImGui::SameLine();
        if (ImGui::Button("Dialogue")) app.addEventAt(data::StageEventType::Dialogue, app.preview_.playhead);
        ImGui::SameLine();
        if (ImGui::Button("Boss")) app.addEventAt(data::StageEventType::Boss, app.preview_.playhead);
        ImGui::SameLine();
        if (ImGui::Button("Clear")) app.addEventAt(data::StageEventType::Clear, app.preview_.playhead);
        return;
    }

    auto edit = [&](auto&& widget) -> bool {
        editBefore_ = app.document_.stage();
        const bool changed = widget();
        if (changed) app.commitStageEdit(editBefore_, ImGui::GetItemID());
        return changed;
    };

    const ImVec4 typeColor = ImGui::ColorConvertU32ToFloat4(ui::eventColor(event->type));
    ImGui::TextColored(typeColor, "%s event", std::string(eventTypeLabel(event->type)).c_str());
    ImGui::SameLine();
    ImGui::TextDisabled("#%d of %zu", app.selectedEvent_, app.document_.stage().events.size());
    ImGui::Separator();

    fieldWidth(150.0f);
    edit([&] {
        bool changed = ImGui::InputInt("Tick", &event->tick, 1, 30);
        if (changed) event->tick = clamp(event->tick, 0, std::max(app.document_.stage().length, 1));
        return changed;
    });
    ImGui::SameLine();
    if (ImGui::Button("Seek")) app.seekPreviewTo(event->tick);
    ImGui::SameLine();
    if (ImGui::Button("Duplicate")) {
        app.duplicateSelectedEvent();
        return;
    }
    ImGui::SameLine();
    if (ImGui::Button("Delete")) {
        app.deleteSelectedEvent();
        return;
    }

    ImGui::Spacing();
    switch (event->type) {
    case data::StageEventType::Wave: drawWaveInspector(app, event->wave); break;
    case data::StageEventType::Boss: drawBossInspector(app, event->boss); break;
    case data::StageEventType::Dialogue: drawDialogueEventInspector(app, *event); break;
    case data::StageEventType::Clear: drawClearInspector(app, *event); break;
    }
}

void Inspectors::drawWaveInspector(StageEditorApp& app, data::WaveSpec& wave) {
    auto edit = [&](auto&& widget) -> bool {
        editBefore_ = app.document_.stage();
        const bool changed = widget();
        if (changed) app.commitStageEdit(editBefore_, ImGui::GetItemID());
        return changed;
    };

    ui::sectionLabel("WAVE");
    fieldWidth(-1.0f);
    edit([&] { return ui::inputString("##WaveSprite", wave.sprite); });
    ImGui::TextDisabled("enemy sprite");
    missingTextureHint(app, wave.sprite);

    fieldWidth(-1.0f);
    edit([&] { return patternCombo(app, "##WavePattern", wave.pattern); });
    ImGui::TextDisabled("danmaku pattern");

    fieldWidth(170.0f);
    edit([&] {
        bool changed = ImGui::InputInt("Count", &wave.count, 1, 10);
        if (changed) wave.count = std::max(0, wave.count);
        return changed;
    });
    fieldWidth(170.0f);
    edit([&] {
        bool changed = ImGui::InputInt("Spawn interval", &wave.spawnInterval, 1, 10);
        if (changed) wave.spawnInterval = std::max(1, wave.spawnInterval);
        return changed;
    });
    fieldWidth(170.0f);
    edit([&] {
        bool changed = ImGui::InputInt("HP", &wave.hp, 10, 100);
        if (changed) wave.hp = std::max(1, wave.hp);
        return changed;
    });

    int path = static_cast<int>(wave.path);
    fieldWidth(190.0f);
    edit([&] {
        const bool changed =
            ImGui::Combo("Path", &path, "left_to_right\0right_to_left\0top_center\0sine_left\0");
        if (changed) wave.path = static_cast<data::EnemyPath>(clamp(path, 0, 3));
        return changed;
    });

    float start[2] = {wave.start.x, wave.start.y};
    fieldWidth(210.0f);
    edit([&] {
        const bool changed = ImGui::DragFloat2("Start (x, y)", start, 1.0f, -64.0f, 1024.0f, "%.1f");
        if (changed) wave.start = Vec2f{start[0], start[1]};
        return changed;
    });
    fieldWidth(170.0f);
    edit([&] {
        bool changed = ImGui::DragFloat("Speed", &wave.speed, 0.05f, 0.01f, 30.0f, "%.2f px/tick");
        return changed;
    });

    fieldWidth(180.0f);
    std::string dropItem = wave.dropItem;
    if (ui::comboString("Drop item", dropItem, kDropItemValues, nullptr)) {
        editBefore_ = app.document_.stage();
        wave.dropItem = dropItem;
        app.commitStageEdit(editBefore_, ImGui::GetItemID());
    }
}

void Inspectors::drawBossInspector(StageEditorApp& app, data::BossSpec& boss) {
    auto edit = [&](auto&& widget) -> bool {
        editBefore_ = app.document_.stage();
        const bool changed = widget();
        if (changed) app.commitStageEdit(editBefore_, ImGui::GetItemID());
        return changed;
    };

    ui::sectionLabel("BOSS");
    fieldWidth(-1.0f);
    edit([&] { return ui::inputString("##BossSprite", boss.sprite); });
    ImGui::TextDisabled("sprite");
    missingTextureHint(app, boss.sprite);
    fieldWidth(-1.0f);
    edit([&] { return ui::inputString("##BossName", boss.name); });
    ImGui::TextDisabled("name");
    fieldWidth(170.0f);
    edit([&] {
        bool changed = ImGui::InputInt("HP", &boss.hp, 100, 500);
        if (changed) boss.hp = std::max(1, boss.hp);
        return changed;
    });

    float enter[2] = {boss.enter.x, boss.enter.y};
    fieldWidth(210.0f);
    edit([&] {
        const bool changed = ImGui::DragFloat2("Enter (x, y)", enter, 1.0f, -64.0f, 1024.0f, "%.1f");
        if (changed) boss.enter = Vec2f{enter[0], enter[1]};
        return changed;
    });

    fieldWidth(-1.0f);
    edit([&] { return dialogueCombo(app, "##BossDialogue", boss.dialogue); });
    ImGui::TextDisabled("pre-boss dialogue");
    ImGui::SameLine();
    if (ImGui::SmallButton("Edit##BossDialogueEdit")) {
        if (boss.dialogue.empty()) {
            app.setStatus("Assign a dialogue id before opening the editor.", true);
        } else {
            app.dialogueEditorId_ = boss.dialogue;
            app.dialogueEditorOpen_ = true;
        }
    }

    ui::sectionLabel("PHASES");
    int removePhase = -1;
    for (int index = 0; index < static_cast<int>(boss.phases.size()); ++index) {
        data::BossPhaseSpec& phase = boss.phases[static_cast<std::size_t>(index)];
        ImGui::PushID(index);
        ImGui::TextColored(ImVec4(0.95f, 0.55f, 0.65f, 1.0f), "Phase %d", index + 1);
        ImGui::SameLine(ImGui::GetWindowWidth() - 150.0f);
        if (ImGui::SmallButton("Up") && index > 0) {
            edit([&] {
                std::swap(boss.phases[static_cast<std::size_t>(index)],
                          boss.phases[static_cast<std::size_t>(index - 1)]);
                return true;
            });
            ImGui::PopID();
            return;
        }
        ImGui::SameLine();
        if (ImGui::SmallButton("Down") && index + 1 < static_cast<int>(boss.phases.size())) {
            edit([&] {
                std::swap(boss.phases[static_cast<std::size_t>(index)],
                          boss.phases[static_cast<std::size_t>(index + 1)]);
                return true;
            });
            ImGui::PopID();
            return;
        }
        ImGui::SameLine();
        if (ImGui::SmallButton("Remove")) removePhase = index;
        fieldWidth(150.0f);
        edit([&] {
            bool changed = ImGui::InputInt("hp", &phase.hp, 50, 500);
            if (changed) phase.hp = std::max(1, phase.hp);
            return changed;
        });
        ImGui::SameLine();
        fieldWidth(130.0f);
        edit([&] {
            bool changed = ImGui::InputInt("duration", &phase.duration, 60, 300);
            if (changed) phase.duration = std::max(1, phase.duration);
            return changed;
        });
        fieldWidth(-1.0f);
        edit([&] { return patternCombo(app, "##PhasePattern", phase.pattern); });
        ImGui::Separator();
        ImGui::PopID();
    }
    if (removePhase >= 0) {
        edit([&] {
            boss.phases.erase(boss.phases.begin() + removePhase);
            return true;
        });
    }
    if (ImGui::Button("Add Phase", ImVec2(-1.0f, 0.0f))) {
        edit([&] {
            data::BossPhaseSpec phase;
            phase.hp = std::max(1, boss.hp / 3);
            phase.duration = 1200;
            phase.pattern = app.content().patternIds().empty() ? std::string{} : app.content().patternIds().front();
            boss.phases.push_back(phase);
            return true;
        });
    }
    int phaseHp = 0;
    for (const data::BossPhaseSpec& phase : boss.phases) phaseHp += phase.hp;
    if (phaseHp != boss.hp) {
        ImGui::TextColored(kMutedColor, "Phase hp sum %d / boss hp %d", phaseHp, boss.hp);
    }
}

void Inspectors::drawDialogueEventInspector(StageEditorApp& app, data::StageEvent& event) {
    auto edit = [&](auto&& widget) -> bool {
        editBefore_ = app.document_.stage();
        const bool changed = widget();
        if (changed) app.commitStageEdit(editBefore_, ImGui::GetItemID());
        return changed;
    };

    ui::sectionLabel("DIALOGUE");
    fieldWidth(-1.0f);
    edit([&] { return dialogueCombo(app, "##DialogueId", event.dialogue); });
    ImGui::TextDisabled("dialogue document");
    if (ImGui::Button("Edit Lines...", ImVec2(150.0f, 0.0f))) {
        if (event.dialogue.empty()) {
            app.setStatus("Create or select a dialogue document first.", true);
        } else {
            app.dialogueEditorId_ = event.dialogue;
            app.dialogueEditorOpen_ = true;
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("New Dialogue", ImVec2(150.0f, 0.0f))) {
        const std::string id = app.uniqueDialogueId(app.document_.stage().id + "_dialogue");
        editBefore_ = app.document_.stage();
        event.dialogue = id;
        app.commitStageEdit(editBefore_, 0);
        app.dialogueEdit(id);
        app.dialogueEditorId_ = id;
        app.dialogueEditorOpen_ = true;
        app.setStatus("Created dialogue '" + id + "'. Add lines and press Save.");
    }
    if (const data::Dialogue* dialogue = app.content().findDialogue(event.dialogue)) {
        ImGui::Separator();
        ImGui::Text("lines: %zu", dialogue->lines.size());
        for (std::size_t index = 0; index < dialogue->lines.size() && index < 4; ++index) {
            const data::DialogueLine& line = dialogue->lines[index];
            ImGui::TextWrapped("%s: %s", line.speaker.c_str(), line.text.c_str());
        }
        if (dialogue->lines.size() > 4) ImGui::TextDisabled("...");
    }
}

void Inspectors::drawClearInspector(StageEditorApp& app, data::StageEvent& event) {
    (void)app;
    (void)event;
    ui::sectionLabel("CLEAR");
    ImGui::TextWrapped("The clear event ends the stage. It plays the stage-clear presentation and stops simulation "
                       "input.");
    ImGui::TextDisabled("Only the tick can be edited for this event type.");
}

// ---------------------------------------------------------------------------
// Background tab
// ---------------------------------------------------------------------------

void Inspectors::drawBackgroundTab(StageEditorApp& app) {
    if (app.content().backgroundIds().empty()) {
        ImGui::TextWrapped("This content root has no background documents. Add backgrounds/*.json files and reload "
                           "the content root.");
        return;
    }

    std::vector<std::string> ids = app.content().backgroundIds();
    std::string selected = app.selectedBackgroundId_;
    if (selected.empty()) selected = ids.front();
    fieldWidth(-1.0f);
    if (ui::comboString("##SelectBackground", selected, ids, nullptr)) {
        app.selectedBackgroundId_ = selected;
    }
    app.selectedBackgroundId_ = selected;
    StageEditorApp::BackgroundEdit* edit = &app.backgroundEdit(app.selectedBackgroundId_);
    bool dirty = false;
    auto mark = [&](bool changed) {
        if (changed) dirty = true;
    };

    ui::sectionLabel("IDENTITY");
    fieldWidth(-1.0f);
    mark(ui::inputString("##BackgroundId", edit->document.id));
    if (ImGui::IsItemDeactivatedAfterEdit() && edit->document.id != edit->originalId) {
        app.applyBackgroundRename(edit->originalId, edit->document.id);
        edit = &app.backgroundEdit(app.selectedBackgroundId_);
        dirty = false;
    }
    hintWrapped("id (editing renames the file and updates references)");
    data::Background& background = edit->document;
    fieldWidth(-1.0f);
    mark(ui::inputString("##BackgroundName", background.name));
    ImGui::TextDisabled("name");

    ui::sectionLabel("SKY");
    mark(colorEdit("Top color", background.topColor));
    mark(colorEdit("Bottom color", background.bottomColor));
    fieldWidth(150.0f);
    mark(ImGui::InputInt("Stars", &background.starCount, 10, 100));
    if (background.starCount < 0) background.starCount = 0;
    fieldWidth(170.0f);
    mark(ImGui::DragFloat("Star speed", &background.starSpeed, 0.5f, 0.0f, 400.0f, "%.1f px/s"));
    mark(colorEdit("Star color", background.starColor));

    ui::sectionLabel("LAYERS");
    std::vector<std::string> textures = textureNames(app);
    int removeLayer = -1;
    for (int index = 0; index < static_cast<int>(background.layers.size()); ++index) {
        data::BgLayer& layer = background.layers[static_cast<std::size_t>(index)];
        ImGui::PushID(index);
        ImGui::Text("Layer %d", index + 1);
        ImGui::SameLine(ImGui::GetWindowWidth() - 96.0f);
        if (ImGui::SmallButton("Remove")) removeLayer = index;

        fieldWidth(-1.0f);
        mark(ui::comboString("##LayerTexture", layer.texture, textures, "(none)"));
        missingTextureHint(app, layer.texture);

        float scroll[2] = {layer.scroll.x, layer.scroll.y};
        fieldWidth(210.0f);
        mark(ImGui::DragFloat2("Scroll", scroll, 0.01f, -20.0f, 20.0f, "%.2f px/tick"));
        layer.scroll = Vec2f{scroll[0], scroll[1]};
        fieldWidth(120.0f);
        mark(ImGui::Checkbox("Repeat", &layer.repeat));
        fieldWidth(150.0f);
        mark(ImGui::DragFloat("Alpha", &layer.alpha, 0.01f, 0.0f, 1.0f, "%.2f"));
        layer.alpha = clamp(layer.alpha, 0.0f, 1.0f);
        mark(colorEdit("Tint", layer.tint));
        ImGui::Separator();
        ImGui::PopID();
    }
    if (removeLayer >= 0) {
        background.layers.erase(background.layers.begin() + removeLayer);
        dirty = true;
    }
    if (ImGui::Button("Add Layer", ImVec2(-1.0f, 0.0f))) {
        data::BgLayer layer;
        layer.texture = textures.empty() ? std::string{} : textures.front();
        background.layers.push_back(layer);
        dirty = true;
    }

    if (dirty) edit->dirty = true;

    ImGui::Spacing();
    if (ImGui::Button("Save Background", ImVec2(150.0f, 0.0f))) {
        if (app.commitBackgroundEdits()) app.setStatus("Saved background '" + background.id + "'.");
    }
    ImGui::SameLine();
    if (ImGui::Button("Revert", ImVec2(90.0f, 0.0f))) {
        if (const data::Background* original = app.content().findBackground(edit->originalId)) {
            edit->document = *original;
            edit->dirty = false;
            app.setStatus("Reverted background edits.");
        }
    }

    ui::sectionLabel("VALIDATION");
    const std::vector<ValidationIssue> issues =
        validateBackground(background, app.content());
    issueSummary(issues);
    int shown = 0;
    for (const ValidationIssue& issue : issues) {
        if (issue.severity == IssueSeverity::Info) continue;
        issueLine(issue);
        if (++shown >= 12) break;
    }
}

// ---------------------------------------------------------------------------
// Character tab
// ---------------------------------------------------------------------------

void Inspectors::drawCharacterTab(StageEditorApp& app) {
    if (app.content().characterIds().empty()) {
        ImGui::TextWrapped("This content root has no character documents. Add characters/*.json files and reload "
                           "the content root.");
        return;
    }
    std::vector<std::string> ids = app.content().characterIds();
    std::string selected = app.selectedCharacterId_;
    if (selected.empty()) selected = ids.front();
    fieldWidth(-1.0f);
    if (ui::comboString("##SelectCharacter", selected, ids, nullptr)) {
        app.selectedCharacterId_ = selected;
    }
    app.selectedCharacterId_ = selected;
    StageEditorApp::CharacterEdit& edit = app.characterEdit(app.selectedCharacterId_);
    data::Character& character = edit.document;
    bool dirty = false;
    auto mark = [&](bool changed) {
        if (changed) dirty = true;
    };
    auto editField = [&](const char* label, float* value, float speed, float minimum, float maximum,
                         const char* format) {
        fieldWidth(150.0f);
        mark(ImGui::DragFloat(label, value, speed, minimum, maximum, format));
    };
    auto editInt = [&](const char* label, int* value, int minimum) {
        fieldWidth(150.0f);
        mark(ImGui::InputInt(label, value, 1, 10));
        if (*value < minimum) *value = minimum;
    };

    ui::sectionLabel("IDENTITY");
    fieldWidth(-1.0f);
    mark(ui::inputString("##CharacterName", character.name));
    ImGui::TextDisabled("name");
    fieldWidth(-1.0f);
    mark(ui::inputString("##CharacterSprite", character.sprite));
    ImGui::TextDisabled("sprite");
    missingTextureHint(app, character.sprite);
    fieldWidth(-1.0f);
    mark(ui::inputString("##CharacterFocusSprite", character.focusSprite));
    ImGui::TextDisabled("focus sprite");
    missingTextureHint(app, character.focusSprite);

    ui::sectionLabel("MOVEMENT");
    editField("Speed", &character.speed, 0.05f, 0.01f, 40.0f, "%.2f px/tick");
    editField("Focus speed", &character.focusSpeed, 0.05f, 0.01f, 40.0f, "%.2f px/tick");
    editField("Hitbox", &character.hitbox, 0.1f, 0.1f, 64.0f, "%.2f px");
    editInt("Lives", &character.lives, 0);
    editInt("Bombs", &character.bombs, 0);

    ui::sectionLabel("SHOT");
    editField("Damage", &character.shot.damage, 0.05f, 0.01f, 100.0f, "%.2f");
    editInt("Cooldown", &character.shot.cooldown, 1);
    editInt("Streams", &character.shot.streams, 1);
    editField("Spread", &character.shot.spread, 0.5f, 0.0f, 360.0f, "%.1f deg");
    editField("Shot speed", &character.shot.speed, 0.2f, 0.1f, 80.0f, "%.1f px/tick");
    fieldWidth(-1.0f);
    mark(ui::inputString("##ShotSprite", character.shot.sprite));
    ImGui::TextDisabled("shot sprite");
    mark(colorEdit("Shot color", character.shot.color));

    ui::sectionLabel("BOMB");
    editInt("Duration", &character.bomb.duration, 1);
    editField("Radius", &character.bomb.radius, 2.0f, 1.0f, 2000.0f, "%.0f px");
    mark(colorEdit("Bomb color", character.bomb.color));

    if (dirty) edit.dirty = true;

    ImGui::Spacing();
    if (ImGui::Button("Save Character", ImVec2(150.0f, 0.0f))) {
        if (app.commitCharacterEdits()) app.setStatus("Saved character '" + character.id + "'.");
    }
    ImGui::SameLine();
    if (ImGui::Button("Use in Preview", ImVec2(140.0f, 0.0f))) {
        app.preview_.characterId = character.id;
        app.buildSession();
        app.setStatus("Preview character set to '" + character.id + "'.");
    }

    ui::sectionLabel("VALIDATION");
    const std::vector<ValidationIssue> issues = validateCharacter(character, app.content());
    issueSummary(issues);
    int shown = 0;
    for (const ValidationIssue& issue : issues) {
        if (issue.severity == IssueSeverity::Info) continue;
        issueLine(issue);
        if (++shown >= 12) break;
    }
}

// ---------------------------------------------------------------------------
// Dialogue sub-editor modal
// ---------------------------------------------------------------------------

void Inspectors::drawDialogueEditorModal(StageEditorApp& app) {
    if (!app.dialogueEditorOpen_) return;
    const char* popupId = "Dialogue Editor##StageEditor";
    if (!ImGui::IsPopupOpen(popupId)) ImGui::OpenPopup(popupId);
    ImGui::SetNextWindowSize(ImVec2(880.0f, 620.0f), ImGuiCond_Appearing);
    if (!ImGui::BeginPopupModal(popupId, nullptr, ImGuiWindowFlags_NoResize)) {
        app.dialogueEditorOpen_ = false;
        return;
    }

    if (app.dialogueEditorId_.empty()) {
        ImGui::TextDisabled("No dialogue selected.");
        if (ImGui::Button("Close", ImVec2(120.0f, 0.0f))) {
            app.dialogueEditorOpen_ = false;
            ImGui::CloseCurrentPopup();
        }
    } else {
        StageEditorApp::DialogueEdit& edit = app.dialogueEdit(app.dialogueEditorId_);
        data::Dialogue& dialogue = edit.document;
        bool dirty = false;

        ImGui::Text("Dialogue '%s'", dialogue.id.c_str());
        ImGui::SameLine();
        if (edit.dirty) ImGui::TextColored(kWarningColor, "(unsaved)");
        if (app.content().findDialogue(dialogue.id) == nullptr) {
            ImGui::SameLine();
            ImGui::TextColored(kWarningColor, "(new document - will be created on save)");
        }
        ImGui::Separator();

        // Left: line list + reorder controls.
        const float listWidth = 250.0f;
        ImGui::BeginChild("##DialogueLineList", ImVec2(listWidth, 0.0f), true);
        for (int index = 0; index < static_cast<int>(dialogue.lines.size()); ++index) {
            const data::DialogueLine& line = dialogue.lines[static_cast<std::size_t>(index)];
            ImGui::PushID(index);
            std::string label = std::to_string(index + 1) + ". " + (line.speaker.empty() ? "?" : line.speaker);
            if (ImGui::Selectable(label.c_str(), index == selectedDialogueLine_)) {
                selectedDialogueLine_ = index;
            }
            if (ImGui::BeginPopupContextItem("DialogueLineContext")) {
                selectedDialogueLine_ = index;
                if (ImGui::MenuItem("Duplicate")) {
                    data::DialogueLine copy = line;
                    dialogue.lines.insert(dialogue.lines.begin() + index + 1, copy);
                    dirty = true;
                    selectedDialogueLine_ = index + 1;
                    ImGui::EndPopup();
                    ImGui::PopID();
                    break;
                }
                if (ImGui::MenuItem("Delete")) {
                    dialogue.lines.erase(dialogue.lines.begin() + index);
                    dirty = true;
                    selectedDialogueLine_ = std::max(0, index - 1);
                    ImGui::EndPopup();
                    ImGui::PopID();
                    break;
                }
                ImGui::EndPopup();
            }
            ImGui::PopID();
        }
        ImGui::EndChild();

        ImGui::SameLine();
        ImGui::BeginGroup();
        if (ImGui::Button("Add Line")) {
            data::DialogueLine line;
            line.speaker = "Reimu";
            line.portrait = "";
            line.text = "...";
            dialogue.lines.push_back(line);
            selectedDialogueLine_ = static_cast<int>(dialogue.lines.size()) - 1;
            dirty = true;
        }
        ImGui::SameLine();
        if (ImGui::Button("Remove") && !dialogue.lines.empty()) {
            selectedDialogueLine_ =
                clamp(selectedDialogueLine_, 0, static_cast<int>(dialogue.lines.size()) - 1);
            dialogue.lines.erase(dialogue.lines.begin() + selectedDialogueLine_);
            selectedDialogueLine_ =
                clamp(selectedDialogueLine_, 0, std::max(0, static_cast<int>(dialogue.lines.size()) - 1));
            dirty = true;
        }
        ImGui::SameLine();
        if (ImGui::Button("Up") && selectedDialogueLine_ > 0 &&
            selectedDialogueLine_ < static_cast<int>(dialogue.lines.size())) {
            std::swap(dialogue.lines[static_cast<std::size_t>(selectedDialogueLine_)],
                      dialogue.lines[static_cast<std::size_t>(selectedDialogueLine_ - 1)]);
            --selectedDialogueLine_;
            dirty = true;
        }
        ImGui::SameLine();
        if (ImGui::Button("Down") && selectedDialogueLine_ >= 0 &&
            selectedDialogueLine_ + 1 < static_cast<int>(dialogue.lines.size())) {
            std::swap(dialogue.lines[static_cast<std::size_t>(selectedDialogueLine_)],
                      dialogue.lines[static_cast<std::size_t>(selectedDialogueLine_ + 1)]);
            ++selectedDialogueLine_;
            dirty = true;
        }
        ImGui::Separator();

        if (dialogue.lines.empty()) {
            ImGui::TextDisabled("No lines yet. Press Add Line to start.");
        } else {
            selectedDialogueLine_ =
                clamp(selectedDialogueLine_, 0, static_cast<int>(dialogue.lines.size()) - 1);
            data::DialogueLine& line = dialogue.lines[static_cast<std::size_t>(selectedDialogueLine_)];
            ImGui::Text("Line %d / %zu", selectedDialogueLine_ + 1, dialogue.lines.size());
            ImGui::SetNextItemWidth(260.0f);
            if (ui::inputString("Speaker", line.speaker)) dirty = true;
            ImGui::SameLine();
            ImGui::SetNextItemWidth(260.0f);
            if (ui::inputString("Portrait", line.portrait)) dirty = true;
            int side = static_cast<int>(line.side);
            ImGui::SetNextItemWidth(140.0f);
            if (ImGui::Combo("Side", &side, "left\0right\0")) {
                line.side = static_cast<data::Side>(clamp(side, 0, 1));
                dirty = true;
            }
            ImGui::SameLine();
            ImGui::SetNextItemWidth(140.0f);
            if (ImGui::InputInt("Duration", &line.duration, 30, 150)) {
                line.duration = std::max(0, line.duration);
                dirty = true;
            }
            hintWrapped("duration in ticks (0 = wait for input)");
            if (ui::inputStringMultiline("Text", line.text, ImVec2(-1.0f, 140.0f))) dirty = true;
            ImGui::TextDisabled("Preview:");
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.85f, 0.88f, 1.0f, 1.0f));
            ImGui::TextWrapped("%s: %s", line.speaker.c_str(), line.text.c_str());
            ImGui::PopStyleColor();
        }
        ImGui::EndGroup();

        if (dirty) edit.dirty = true;

        ImGui::Separator();
        const std::vector<ValidationIssue> issues = validateDialogue(dialogue, app.content());
        issueSummary(issues);

        if (ImGui::Button("Save Dialogue", ImVec2(150.0f, 0.0f))) {
            edit.dirty = true;
            if (app.commitDialogueEdits()) app.setStatus("Saved dialogue '" + dialogue.id + "'.");
        }
        ImGui::SameLine();
        if (ImGui::Button("Save & Close", ImVec2(150.0f, 0.0f))) {
            edit.dirty = true;
            if (app.commitDialogueEdits()) {
                app.dialogueEditorOpen_ = false;
                ImGui::CloseCurrentPopup();
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Close", ImVec2(120.0f, 0.0f))) {
            app.dialogueEditorOpen_ = false;
            ImGui::CloseCurrentPopup();
        }
    }

    ImGui::EndPopup();
    if (!ImGui::IsPopupOpen(popupId)) app.dialogueEditorOpen_ = false;
}

} // namespace vstg::stage_editor
