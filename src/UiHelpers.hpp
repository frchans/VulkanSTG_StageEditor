#pragma once

// Small ImGui helpers shared by the stage editor panels. Kept header-only so
// both StageEditorApp.cpp and Inspectors.cpp can use them without an extra
// translation unit.

#include <algorithm>
#include <cstddef>
#include <string>
#include <vector>

#include <imgui.h>

#include "vstg/core/Math.hpp"
#include "vstg/data/Types.hpp"

namespace vstg::stage_editor::ui {

inline ImVec4 toImVec4(const Color& color) { return ImVec4(color.r, color.g, color.b, color.a); }

inline ImU32 eventColor(data::StageEventType type, float alpha = 1.0f) {
    ImVec4 color;
    switch (type) {
    case data::StageEventType::Wave: color = ImVec4(0.32f, 0.62f, 0.95f, 1.0f); break;
    case data::StageEventType::Dialogue: color = ImVec4(0.98f, 0.72f, 0.28f, 1.0f); break;
    case data::StageEventType::Boss: color = ImVec4(0.95f, 0.30f, 0.48f, 1.0f); break;
    case data::StageEventType::Clear: color = ImVec4(0.35f, 0.92f, 0.55f, 1.0f); break;
    }
    color.w *= alpha;
    return ImGui::ColorConvertFloat4ToU32(color);
}

inline void sectionLabel(const char* text) {
    ImGui::Spacing();
    ImGui::TextDisabled("%s", text);
    ImGui::Separator();
}

inline int stringResizeCallback(ImGuiInputTextCallbackData* data) {
    if (data->EventFlag == ImGuiInputTextFlags_CallbackResize) {
        auto* string = static_cast<std::string*>(data->UserData);
        string->resize(static_cast<std::size_t>(data->BufTextLen));
        data->Buf = string->data();
    }
    return 0;
}

inline bool inputString(const char* label, std::string& value, ImGuiInputTextFlags flags = 0) {
    return ImGui::InputText(label, value.data(), value.capacity() + 1,
                            flags | ImGuiInputTextFlags_CallbackResize, stringResizeCallback, &value);
}

inline bool inputStringMultiline(const char* label, std::string& value, ImVec2 size = ImVec2(0.0f, 0.0f)) {
    return ImGui::InputTextMultiline(label, value.data(), value.capacity() + 1, size,
                                     ImGuiInputTextFlags_CallbackResize, stringResizeCallback, &value);
}

// Combo box over a vector of strings. `emptyLabel` adds a leading "(none)"
// entry (disabled when emptyLabel is nullptr). Returns true when `value` changed.
inline bool comboString(const char* label, std::string& value, const std::vector<std::string>& items,
                        const char* emptyLabel = "(none)") {
    bool changed = false;
    const std::string current = value;
    const char* preview = current.empty() ? (emptyLabel != nullptr ? emptyLabel : "(none)") : current.c_str();
    if (ImGui::BeginCombo(label, preview)) {
        if (emptyLabel != nullptr) {
            const bool selected = current.empty();
            if (ImGui::Selectable(emptyLabel, selected)) {
                value.clear();
                changed = true;
            }
            if (selected) ImGui::SetItemDefaultFocus();
        }
        for (const std::string& item : items) {
            const bool selected = item == current;
            if (ImGui::Selectable(item.c_str(), selected)) {
                value = item;
                changed = true;
            }
            if (selected) ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
    }
    return changed;
}

// Same as comboString but marks the combo red when the current value is not in
// the list (a missing content reference).
inline bool comboStringChecked(const char* label, std::string& value, const std::vector<std::string>& items,
                               bool* missing, const char* emptyLabel = "(none)") {
    const bool inList = value.empty() || std::find(items.begin(), items.end(), value) != items.end();
    if (!inList) ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0.35f, 0.10f, 0.12f, 1.0f));
    const bool changed = comboString(label, value, items, emptyLabel);
    if (!inList) ImGui::PopStyleColor();
    if (missing != nullptr) *missing = !inList;
    return changed;
}

} // namespace vstg::stage_editor::ui
