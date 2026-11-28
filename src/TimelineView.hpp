#pragma once

// Horizontal stage timeline: tick ruler, playhead, per-type event lanes and
// event drag/context-menu editing. Drawing is done with ImGui's draw lists; the
// widget state (zoom, pan, drag) lives here so StageEditorApp stays readable.

#include <cstdint>

#include "vstg/data/Types.hpp"

namespace vstg::stage_editor {

class StageEditorApp;

class TimelineView {
public:
    void draw(StageEditorApp& app);

    void reset();

    [[nodiscard]] float zoom() const noexcept { return zoom_; }
    [[nodiscard]] float viewStartTick() const noexcept { return viewStartTick_; }

private:
    // Persistent view state.
    float zoom_{1.0f};              // 1.0 = whole stage fits; larger = zoomed in
    float viewStartTick_{0.0f};     // leftmost visible tick (fractional)
    bool draggingPlayhead_{false};
    bool draggingEvent_{false};
    bool dragMoved_{false};
    int dragEventIndex_{-1};
    int dragGrabTickOffset_{0};
    bool dragUndoCaptured_{false};
    data::Stage dragUndoBefore_{};
    int contextTick_{0};
    int contextEvent_{-1};
    bool initialised_{false};
};

} // namespace vstg::stage_editor
