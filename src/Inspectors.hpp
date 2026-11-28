#pragma once

// Right-hand inspector panes: stage metadata + validation, per-event editors
// (wave / boss / dialogue / clear), background editor, character editor and the
// dialogue sub-editor modal.

#include <cstdint>
#include <string>

#include "vstg/data/Types.hpp"

namespace vstg::stage_editor {

class StageEditorApp;

class Inspectors {
public:
    void draw(StageEditorApp& app);

    // Modal that edits a dialogue document line by line. Called from
    // StageEditorApp::drawModals(); it owns its visibility state.
    void drawDialogueEditorModal(StageEditorApp& app);

private:
    void drawStageTab(StageEditorApp& app);
    void drawEventTab(StageEditorApp& app);
    void drawBackgroundTab(StageEditorApp& app);
    void drawCharacterTab(StageEditorApp& app);
    void drawValidationSection(StageEditorApp& app);

    void drawWaveInspector(StageEditorApp& app, data::WaveSpec& wave);
    void drawBossInspector(StageEditorApp& app, data::BossSpec& boss);
    void drawDialogueEventInspector(StageEditorApp& app, data::StageEvent& event);
    void drawClearInspector(StageEditorApp& app, data::StageEvent& event);

    // Snapshot taken before a stage widget draws; committed as one undo entry.
    data::Stage editBefore_{};
    int selectedDialogueLine_{0};
};

} // namespace vstg::stage_editor
