#include "TimelineView.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

#include <imgui.h>

#include "StageEditorApp.hpp"
#include "UiHelpers.hpp"

namespace vstg::stage_editor {
namespace {

constexpr float kLabelWidth = 94.0f;
constexpr float kRulerHeight = 24.0f;
constexpr float kEventHalfWidth = 7.0f;
constexpr int kLaneCount = 4;
constexpr int kSnapTicks = 30;

int snapTickValue(float tick, bool fine) {
    const int grid = fine ? 1 : kSnapTicks;
    const int snapped = static_cast<int>(std::lround(tick / static_cast<float>(grid))) * grid;
    return snapped < 0 ? 0 : snapped;
}

} // namespace

void TimelineView::reset() {
    zoom_ = 1.0f;
    viewStartTick_ = 0.0f;
    draggingPlayhead_ = false;
    draggingEvent_ = false;
    dragMoved_ = false;
    dragEventIndex_ = -1;
    dragGrabTickOffset_ = 0;
    dragUndoCaptured_ = false;
    contextTick_ = 0;
    contextEvent_ = -1;
    initialised_ = true;
}

void TimelineView::draw(StageEditorApp& app) {
    if (!app.contentAvailable_ || app.document_.stage().id.empty()) {
        ImGui::TextDisabled("No stage loaded - the timeline will appear when a stage is selected.");
        return;
    }
    if (!initialised_) reset();

    data::Stage& stage = app.document_.stage();
    const int stageLength = std::max(1, stage.length);
    auto visibleTicksFor = [stageLength](float zoom) {
        if (zoom <= 1.0f) return static_cast<float>(stageLength);
        return std::max(30.0f, static_cast<float>(stageLength) / zoom);
    };

    // --- toolbar -----------------------------------------------------------
    if (ImGui::Button("Fit")) {
        zoom_ = 1.0f;
        viewStartTick_ = 0.0f;
    }
    ImGui::SameLine();
    const float oldVisible = visibleTicksFor(zoom_);
    const float centreTick = viewStartTick_ + oldVisible * 0.5f;
    if (ImGui::Button("Zoom -")) {
        zoom_ = std::max(1.0f, zoom_ / 1.3f);
        viewStartTick_ = centreTick - visibleTicksFor(zoom_) * 0.5f;
    }
    ImGui::SameLine();
    if (ImGui::Button("Zoom +")) {
        zoom_ = std::min(64.0f, zoom_ * 1.3f);
        viewStartTick_ = centreTick - visibleTicksFor(zoom_) * 0.5f;
    }
    ImGui::SameLine();
    ImGui::Text("zoom %.2fx", static_cast<double>(zoom_));
    ImGui::SameLine();
    ImGui::TextDisabled("| snap %d ticks (Shift = 1)", kSnapTicks);
    ImGui::SameLine();
    ImGui::TextDisabled("| length %d ticks (%.1fs)", stage.length, static_cast<double>(stage.length) / 60.0);
    ImGui::SameLine();
    if (ImGui::Button("Center Playhead")) {
        viewStartTick_ = static_cast<float>(app.preview_.playhead) - visibleTicksFor(zoom_) * 0.5f;
    }
    ImGui::SameLine();
    ImGui::Text("| playhead %d", app.preview_.playhead);
    ImGui::SameLine();
    if (ImGui::Button("Events...")) ImGui::OpenPopup("TimelineAddMenu");
    if (ImGui::BeginPopup("TimelineAddMenu")) {
        for (const data::StageEventType type :
             {data::StageEventType::Wave, data::StageEventType::Dialogue, data::StageEventType::Boss,
              data::StageEventType::Clear}) {
            if (ImGui::MenuItem(eventTypeLabel(type).data())) {
                app.addEventAt(type, app.preview_.playhead);
            }
        }
        ImGui::EndPopup();
    }

    // --- canvas ------------------------------------------------------------
    const ImVec2 canvasPos = ImGui::GetCursorScreenPos();
    ImVec2 available = ImGui::GetContentRegionAvail();
    available.x = std::max(available.x, 220.0f);
    available.y = std::max(available.y, 110.0f);
    ImGui::InvisibleButton("##TimelineCanvas", available,
                           ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
    const bool hovered = ImGui::IsItemHovered();
    const ImVec2 mouse = ImGui::GetIO().MousePos;
    const bool fineSnap = ImGui::GetIO().KeyShift;

    const float toolbarBottom = canvasPos.y;
    const float timelineLeft = canvasPos.x + kLabelWidth;
    const float timelineWidth = std::max(40.0f, available.x - kLabelWidth);
    const float timelineRight = timelineLeft + timelineWidth;
    const float laneTop = toolbarBottom + kRulerHeight;
    const float laneAreaHeight = std::max(40.0f, available.y - kRulerHeight);
    const float laneHeight = laneAreaHeight / static_cast<float>(kLaneCount);

    // Wheel: ctrl zooms around the mouse, plain wheel pans.
    if (hovered && ImGui::GetIO().MouseWheel != 0.0f) {
        float visible = visibleTicksFor(zoom_);
        if (ImGui::GetIO().KeyCtrl) {
            const float anchorFraction =
                clamp((mouse.x - timelineLeft) / timelineWidth, 0.0f, 1.0f);
            const float anchorTick = viewStartTick_ + anchorFraction * visible;
            zoom_ = clamp(zoom_ * std::pow(1.2f, ImGui::GetIO().MouseWheel), 1.0f, 64.0f);
            visible = visibleTicksFor(zoom_);
            viewStartTick_ = anchorTick - anchorFraction * visible;
        } else {
            viewStartTick_ -= ImGui::GetIO().MouseWheel * visible * 0.08f;
        }
        viewStartTick_ = clamp(viewStartTick_, 0.0f,
                               std::max(0.0f, static_cast<float>(stageLength) - visible));
    }

    const float visibleTicks = visibleTicksFor(zoom_);
    viewStartTick_ = clamp(viewStartTick_, 0.0f,
                           std::max(0.0f, static_cast<float>(stageLength) - visibleTicks));
    const float pixelsPerTick = timelineWidth / std::max(1.0f, visibleTicks);
    const float viewEndTick = viewStartTick_ + visibleTicks;

    auto tickToX = [&](float tick) { return timelineLeft + (tick - viewStartTick_) * pixelsPerTick; };
    auto xToTick = [&](float x) { return viewStartTick_ + (x - timelineLeft) / pixelsPerTick; };
    auto eventLane = [](data::StageEventType type) { return static_cast<int>(type); };

    auto eventAtMouse = [&]() -> int {
        if (mouse.x < timelineLeft || mouse.x > timelineRight || mouse.y < laneTop) return -1;
        const int lane = clamp(static_cast<int>((mouse.y - laneTop) / laneHeight), 0, kLaneCount - 1);
        int best = -1;
        float bestDistance = 9.0f;
        for (int index = 0; index < static_cast<int>(stage.events.size()); ++index) {
            const data::StageEvent& event = stage.events[static_cast<std::size_t>(index)];
            if (eventLane(event.type) != lane) continue;
            const float x = tickToX(static_cast<float>(event.tick));
            const float distance = std::fabs(mouse.x - x);
            if (distance < bestDistance) {
                bestDistance = distance;
                best = index;
            }
        }
        return best;
    };

    // --- interaction -------------------------------------------------------
    if (hovered && ImGui::IsItemClicked(ImGuiMouseButton_Left)) {
        const int hit = eventAtMouse();
        if (hit >= 0) {
            app.selectedEvent_ = hit;
            const int eventTick = stage.events[static_cast<std::size_t>(hit)].tick;
            app.seekPreviewTo(eventTick);
            draggingEvent_ = true;
            dragMoved_ = false;
            dragEventIndex_ = hit;
            dragUndoCaptured_ = false;
            dragGrabTickOffset_ = snapTickValue(xToTick(mouse.x), fineSnap) - eventTick;
        } else {
            draggingPlayhead_ = true;
            app.seekPreviewTo(snapTickValue(xToTick(mouse.x), fineSnap));
        }
    }
    if (hovered && ImGui::IsItemClicked(ImGuiMouseButton_Right)) {
        contextTick_ = clamp(snapTickValue(xToTick(mouse.x), fineSnap), 0, stageLength);
        contextEvent_ = eventAtMouse();
        if (contextEvent_ >= 0) app.selectedEvent_ = contextEvent_;
        ImGui::OpenPopup("TimelineContext");
    }

    if (draggingEvent_ && ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
        if (dragEventIndex_ >= 0 && dragEventIndex_ < static_cast<int>(stage.events.size())) {
            data::StageEvent& event = stage.events[static_cast<std::size_t>(dragEventIndex_)];
            int targetTick =
                snapTickValue(xToTick(mouse.x), fineSnap) - dragGrabTickOffset_;
            targetTick = clamp(targetTick, 0, stageLength);
            if (targetTick != event.tick) {
                if (!dragUndoCaptured_) {
                    dragUndoBefore_ = app.document_.stage();
                    dragUndoCaptured_ = true;
                }
                event.tick = targetTick;
                dragMoved_ = true;
                app.notifyDocumentEdited();
            }
        }
    }
    if (draggingPlayhead_ && ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
        const int targetTick = clamp(snapTickValue(xToTick(mouse.x), fineSnap), 0, stageLength);
        if (targetTick != app.preview_.playhead) app.seekPreviewTo(targetTick);
    }
    if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
        if (draggingEvent_) {
            if (dragMoved_ && dragUndoCaptured_) {
                app.document_.recordChange(dragUndoBefore_, 0, ImGui::GetTime());
                app.notifyDocumentEdited();
                const int movedIndex = dragEventIndex_;
                app.ensureSortedAndReselect(movedIndex);
                if (movedIndex >= 0 && movedIndex < static_cast<int>(stage.events.size())) {
                    app.setStatus("Moved event to tick " +
                                  std::to_string(stage.events[static_cast<std::size_t>(movedIndex)].tick) + ".");
                }
            }
            draggingEvent_ = false;
            dragEventIndex_ = -1;
            dragMoved_ = false;
            dragUndoCaptured_ = false;
        }
        if (draggingPlayhead_) draggingPlayhead_ = false;
    }

    // --- draw --------------------------------------------------------------
    ImDrawList* drawList = ImGui::GetWindowDrawList();
    const ImU32 background = ImGui::GetColorU32(ImVec4(0.035f, 0.033f, 0.050f, 1.0f));
    const ImU32 laneAlternate = ImGui::GetColorU32(ImVec4(0.055f, 0.052f, 0.075f, 1.0f));
    const ImU32 labelBackground = ImGui::GetColorU32(ImVec4(0.070f, 0.066f, 0.092f, 1.0f));
    const ImU32 rulerBackground = ImGui::GetColorU32(ImVec4(0.085f, 0.080f, 0.110f, 1.0f));
    const ImU32 gridColor = ImGui::GetColorU32(ImVec4(0.16f, 0.15f, 0.22f, 0.75f));
    const ImU32 majorGridColor = ImGui::GetColorU32(ImVec4(0.27f, 0.25f, 0.36f, 0.85f));
    const ImU32 textDisabled = ImGui::GetColorU32(ImGuiCol_TextDisabled);

    drawList->AddRectFilled(ImVec2(canvasPos.x, canvasPos.y), ImVec2(timelineRight, laneTop), rulerBackground);
    for (int lane = 0; lane < kLaneCount; ++lane) {
        const float y0 = laneTop + lane * laneHeight;
        const float y1 = y0 + laneHeight;
        drawList->AddRectFilled(ImVec2(timelineLeft, y0), ImVec2(timelineRight, y1),
                                lane % 2 == 0 ? background : laneAlternate);
        drawList->AddRectFilled(ImVec2(canvasPos.x, y0), ImVec2(timelineLeft, y1), labelBackground);
        drawList->AddLine(ImVec2(canvasPos.x, y1), ImVec2(timelineRight, y1), gridColor, 1.0f);

        const data::StageEventType type = static_cast<data::StageEventType>(lane);
        int count = 0;
        for (const data::StageEvent& event : stage.events) {
            if (eventLane(event.type) == lane) ++count;
        }
        const std::string label = std::string(eventTypeLabel(type)) + "  (" + std::to_string(count) + ")";
        const ImVec2 labelSize = ImGui::CalcTextSize(label.c_str());
        drawList->AddText(ImVec2(canvasPos.x + 8.0f, y0 + (laneHeight - labelSize.y) * 0.5f),
                          ui::eventColor(type), label.c_str());
    }

    // Tick grid + ruler labels.
    int gridStep = 30;
    while (gridStep * pixelsPerTick < 13.0f && gridStep < 100000) gridStep *= 2;
    int labelStep = gridStep;
    while (labelStep * pixelsPerTick < 52.0f && labelStep < 100000) labelStep *= 2;
    const int firstGrid = static_cast<int>(std::floor(viewStartTick_ / gridStep)) * gridStep;
    for (int tick = firstGrid; tick <= static_cast<int>(std::ceil(viewEndTick)); tick += gridStep) {
        if (tick < 0) continue;
        const float x = tickToX(static_cast<float>(tick));
        if (x < timelineLeft - 1.0f || x > timelineRight + 1.0f) continue;
        const bool major = (tick % labelStep) == 0;
        drawList->AddLine(ImVec2(x, laneTop), ImVec2(x, laneTop + laneAreaHeight),
                          major ? majorGridColor : gridColor, major ? 1.0f : 1.0f);
        if (major) {
            char label[32]{};
            std::snprintf(label, sizeof(label), "%d", tick);
            const ImVec2 size = ImGui::CalcTextSize(label);
            const float labelX = clamp(x + 3.0f, timelineLeft, timelineRight - size.x - 2.0f);
            drawList->AddText(ImVec2(labelX, canvasPos.y + 6.0f), textDisabled, label);
        }
    }

    // Stage end marker.
    {
        const float endX = tickToX(static_cast<float>(stageLength));
        if (endX >= timelineLeft && endX <= timelineRight) {
            drawList->AddLine(ImVec2(endX, canvasPos.y), ImVec2(endX, laneTop + laneAreaHeight),
                              ImGui::GetColorU32(ImVec4(0.55f, 0.50f, 0.75f, 0.9f)), 1.5f);
        }
    }

    // Event boxes (clipped to the timeline area so tick 0 does not paint over the
    // lane labels).
    int hoveredEvent = -1;
    drawList->PushClipRect(ImVec2(timelineLeft, canvasPos.y), ImVec2(timelineRight, laneTop + laneAreaHeight),
                           true);
    for (int index = 0; index < static_cast<int>(stage.events.size()); ++index) {
        const data::StageEvent& event = stage.events[static_cast<std::size_t>(index)];
        const int lane = eventLane(event.type);
        const float x = tickToX(static_cast<float>(event.tick));
        if (x < timelineLeft - 12.0f || x > timelineRight + 12.0f) continue;
        const float y0 = laneTop + lane * laneHeight + 3.0f;
        const float y1 = y0 + laneHeight - 7.0f;
        const ImU32 color = ui::eventColor(event.type);
        const bool selected = index == app.selectedEvent_;
        drawList->AddRectFilled(ImVec2(x - kEventHalfWidth, y0), ImVec2(x + kEventHalfWidth, y1), color, 3.0f);
        if (selected) {
            drawList->AddRect(ImVec2(x - kEventHalfWidth - 2.0f, y0 - 2.0f),
                              ImVec2(x + kEventHalfWidth + 2.0f, y1 + 2.0f),
                              ImGui::GetColorU32(ImVec4(1.0f, 0.96f, 0.78f, 1.0f)), 3.0f, 0, 2.0f);
            drawList->AddLine(ImVec2(x, laneTop), ImVec2(x, laneTop + laneAreaHeight),
                              ImGui::GetColorU32(ImVec4(1.0f, 0.96f, 0.78f, 0.22f)), 1.0f);
        }
        if (hovered && ImGui::IsMouseHoveringRect(ImVec2(x - kEventHalfWidth, y0),
                                                  ImVec2(x + kEventHalfWidth, y1))) {
            hoveredEvent = index;
            ImGui::SetTooltip("%s event at tick %d\n%s", std::string(eventTypeLabel(event.type)).c_str(), event.tick,
                              stageEventDescription(event).c_str());
        }
    }
    drawList->PopClipRect();

    // Playhead.
    {
        const float playheadX = tickToX(static_cast<float>(app.preview_.playhead));
        if (playheadX >= timelineLeft - 1.0f && playheadX <= timelineRight + 1.0f) {
            drawList->AddLine(ImVec2(playheadX, canvasPos.y), ImVec2(playheadX, laneTop + laneAreaHeight),
                              ImGui::GetColorU32(ImVec4(0.98f, 0.30f, 0.36f, 1.0f)), 2.0f);
            const ImVec2 tip(playheadX, canvasPos.y + kRulerHeight - 2.0f);
            drawList->AddTriangleFilled(ImVec2(tip.x - 6.0f, canvasPos.y + 3.0f),
                                        ImVec2(tip.x + 6.0f, canvasPos.y + 3.0f), tip,
                                        ImGui::GetColorU32(ImVec4(0.98f, 0.30f, 0.36f, 1.0f)));
        }
    }

    // Hovered event summary at the bottom of the lanes.
    if (hoveredEvent >= 0) {
        const data::StageEvent& event = stage.events[static_cast<std::size_t>(hoveredEvent)];
        drawList->AddText(ImVec2(timelineLeft + 4.0f, laneTop + laneAreaHeight - 15.0f),
                          ImGui::GetColorU32(ImVec4(0.85f, 0.83f, 0.95f, 0.85f)), eventSummary(event).c_str());
    }

    // Context menu.
    if (ImGui::BeginPopup("TimelineContext")) {
        if (contextEvent_ >= 0 && contextEvent_ < static_cast<int>(stage.events.size())) {
            const data::StageEvent& event = stage.events[static_cast<std::size_t>(contextEvent_)];
            ImGui::TextDisabled("%s event at tick %d", std::string(eventTypeLabel(event.type)).c_str(), event.tick);
            ImGui::Separator();
            if (ImGui::MenuItem("Duplicate Event")) {
                app.selectedEvent_ = contextEvent_;
                app.duplicateSelectedEvent();
            }
            if (ImGui::MenuItem("Delete Event")) {
                app.selectedEvent_ = contextEvent_;
                app.deleteSelectedEvent();
            }
            if (ImGui::MenuItem("Set Tick to Playhead")) {
                const data::Stage before = app.document_.stage();
                stage.events[static_cast<std::size_t>(contextEvent_)].tick = app.preview_.playhead;
                app.commitStageEdit(before, 0);
                app.selectedEvent_ = contextEvent_;
                app.ensureSortedAndReselect(contextEvent_);
            }
            ImGui::Separator();
        }
        ImGui::TextDisabled("Add event at tick %d", contextTick_);
        for (const data::StageEventType type :
             {data::StageEventType::Wave, data::StageEventType::Dialogue, data::StageEventType::Boss,
              data::StageEventType::Clear}) {
            if (ImGui::MenuItem(eventTypeLabel(type).data())) {
                app.addEventAt(type, contextTick_);
            }
        }
        ImGui::Separator();
        if (ImGui::MenuItem("Select / scrub here")) app.seekPreviewTo(contextTick_);
        ImGui::EndPopup();
    }
}

} // namespace vstg::stage_editor
