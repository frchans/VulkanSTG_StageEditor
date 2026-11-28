#pragma once

// Deterministic "gentle autopilot" input shared by the live stage preview and
// the headless self-test. Keeping it in one header guarantees both paths feed
// the simulation exactly the same byte stream for a given tick, so the
// self-test hash is reproducible.

#include <cmath>

#include "vstg/core/Input.hpp"

namespace vstg::stage_editor {

inline InputFrame autopilotInput(int tick, bool dialogueWaitingForInput) {
    InputFrame input;
    const float t = static_cast<float>(tick);
    const float sideways = std::sin(t * 0.035f);
    if (sideways > 0.25f) {
        input.press(Button::Right);
        input.axisX = 1;
    } else if (sideways < -0.25f) {
        input.press(Button::Left);
        input.axisX = -1;
    }
    const float vertical = std::sin(t * 0.017f + 0.9f);
    if (vertical > 0.85f) {
        input.press(Button::Down);
        input.axisY = 1;
    } else if (vertical < -0.85f) {
        input.press(Button::Up);
        input.axisY = -1;
    }
    input.press(Button::Shot);
    // Focus in the second half of every six-second cycle so both sprites and
    // the focus hitbox are visible in the preview.
    if ((tick % 360) >= 240) input.press(Button::Slow);
    if (dialogueWaitingForInput) input.press(Button::Ok);
    return input;
}

} // namespace vstg::stage_editor
