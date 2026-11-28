#pragma once

// Copy-on-edit stage document used by the Stage Editor.
//
// The document owns a mutable copy of a data::Stage, a snapshot-based undo/redo
// history (drags are coalesced into one entry), and helpers that validate the
// document against a loaded ContentDatabase. It is deliberately independent of
// ImGui and Vulkan so it can also be exercised from the headless self-test.

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "vstg/data/ContentDatabase.hpp"
#include "vstg/data/Types.hpp"

namespace vstg::stage_editor {

enum class IssueSeverity { Info, Warning, Error };

struct ValidationIssue {
    IssueSeverity severity{IssueSeverity::Error};
    std::string message;
};

[[nodiscard]] std::string_view toString(IssueSeverity severity) noexcept;
[[nodiscard]] std::string_view eventTypeLabel(data::StageEventType type) noexcept;
[[nodiscard]] std::string eventSummary(const data::StageEvent& event);
[[nodiscard]] std::string stageEventDescription(const data::StageEvent& event);

[[nodiscard]] bool isValidContentId(std::string_view id) noexcept;
[[nodiscard]] std::string sanitizeContentId(std::string_view text);

// Stable FNV-1a hashes of authored documents. Used for dirty tracking and to
// coalesce undo transactions; they are never written to disk.
[[nodiscard]] std::uint64_t hashStage(const data::Stage& stage) noexcept;
[[nodiscard]] std::uint64_t hashBackground(const data::Background& background) noexcept;
[[nodiscard]] std::uint64_t hashCharacter(const data::Character& character) noexcept;
[[nodiscard]] std::uint64_t hashDialogue(const data::Dialogue& dialogue) noexcept;

// Builds a sensible default event of `type` at `tick`, referencing the first
// pattern / dialogue document available in `content` where applicable.
[[nodiscard]] data::StageEvent makeEvent(data::StageEventType type, int tick,
                                         const data::ContentDatabase& content);

class StageDocument {
public:
    StageDocument() = default;
    explicit StageDocument(const data::Stage& stage, bool clean = true);

    // Replaces the document. `clean == false` marks it as never-saved.
    void reset(const data::Stage& stage, bool clean = true);

    [[nodiscard]] data::Stage& stage() noexcept { return stage_; }
    [[nodiscard]] const data::Stage& stage() const noexcept { return stage_; }

    // --- Dirty tracking ---------------------------------------------------
    [[nodiscard]] bool dirty() const noexcept { return !baselineValid_ || savedHash_ != hashStage(stage_); }
    void markClean() noexcept;
    void markUnsaved() noexcept;

    // --- Undo / redo ------------------------------------------------------
    // Pushes `before` unless the change is part of the currently open drag.
    // `coalesceKey` is normally ImGui::GetItemID(); pass 0 for one-shot edits.
    // `now` is normally ImGui::GetTime().
    void recordChange(const data::Stage& before, std::uint64_t coalesceKey, double now);
    void breakCoalescing() noexcept;
    bool undo();
    bool redo();
    [[nodiscard]] bool canUndo() const noexcept { return !undoStack_.empty(); }
    [[nodiscard]] bool canRedo() const noexcept { return !redoStack_.empty(); }
    [[nodiscard]] std::size_t undoDepth() const noexcept { return undoStack_.size(); }
    [[nodiscard]] std::size_t redoDepth() const noexcept { return redoStack_.size(); }

    // --- Events -----------------------------------------------------------
    // Stable sort by tick then event type (wave < dialogue < boss < clear).
    void sortEvents();
    [[nodiscard]] bool eventsSorted() const noexcept;
    // Inserts and sorts a new event, returning its index after sorting.
    int addEvent(const data::StageEvent& event);
    bool removeEvent(int index);
    bool duplicateEvent(int index);
    // Moves an event to a new index keeping its tick, e.g. for drag/reorder.
    bool moveEvent(int from, int to);
    // Finds the index of an event with the same tick and type as `probe`.
    [[nodiscard]] int findEventLike(const data::StageEvent& probe) const noexcept;

    // --- Validation -------------------------------------------------------
    [[nodiscard]] std::vector<ValidationIssue> validate(const data::ContentDatabase& content) const;

private:
    data::Stage stage_{};
    std::uint64_t savedHash_{0};
    bool baselineValid_{true};
    std::vector<data::Stage> undoStack_{};
    std::vector<data::Stage> redoStack_{};
    std::uint64_t coalesceKey_{0};
    double coalesceTime_{-1.0e9};
};

[[nodiscard]] std::vector<ValidationIssue> validateBackground(const data::Background& background,
                                                             const data::ContentDatabase& content);
[[nodiscard]] std::vector<ValidationIssue> validateCharacter(const data::Character& character,
                                                             const data::ContentDatabase& content);
[[nodiscard]] std::vector<ValidationIssue> validateDialogue(const data::Dialogue& dialogue,
                                                            const data::ContentDatabase& content);

[[nodiscard]] bool textureExists(const data::ContentDatabase& content, std::string_view textureName);
[[nodiscard]] int countIssues(const std::vector<ValidationIssue>& issues, IssueSeverity severity);

} // namespace vstg::stage_editor
