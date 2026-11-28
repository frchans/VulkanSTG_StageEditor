#include "StageDocument.hpp"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <filesystem>
#include <sstream>

#include "vstg/stg/Simulation.hpp"

namespace vstg::stage_editor {
namespace {

class Hasher {
public:
    void mixU64(std::uint64_t value) noexcept {
        for (int byte = 0; byte < 8; ++byte) {
            hash_ ^= (value >> (byte * 8)) & 0xffu;
            hash_ *= 1099511628211ull;
        }
    }
    void mixInt(int value) noexcept { mixU64(static_cast<std::uint64_t>(static_cast<std::uint32_t>(value))); }
    void mixFloat(float value) noexcept {
        std::uint32_t bits = 0;
        std::memcpy(&bits, &value, sizeof(bits));
        mixU64(static_cast<std::uint64_t>(bits));
    }
    void mixBool(bool value) noexcept { mixInt(value ? 1 : 0); }
    void mixString(std::string_view value) noexcept {
        mixU64(static_cast<std::uint64_t>(value.size()));
        for (const char ch : value) {
            hash_ ^= static_cast<unsigned char>(ch);
            hash_ *= 1099511628211ull;
        }
    }
    void mixVec(Vec2f value) noexcept {
        mixFloat(value.x);
        mixFloat(value.y);
    }
    void mixColor(const Color& value) noexcept {
        mixFloat(value.r);
        mixFloat(value.g);
        mixFloat(value.b);
        mixFloat(value.a);
    }
    [[nodiscard]] std::uint64_t value() const noexcept { return hash_; }

private:
    std::uint64_t hash_{1469598103934665603ull};
};

void addIssue(std::vector<ValidationIssue>& issues, IssueSeverity severity, std::string message) {
    issues.push_back({severity, std::move(message)});
}

std::string quoteText(std::string_view text) {
    std::string out{"'"};
    out += text;
    out += '\'';
    return out;
}

bool colorInRange(const Color& color) noexcept {
    auto valid = [](float value) { return value >= 0.0f && value <= 1.0f; };
    return valid(color.r) && valid(color.g) && valid(color.b) && valid(color.a);
}

bool isKnownDropItem(std::string_view item) {
    return item.empty() || item == "none" || item == "point" || item == "power" ||
           item == "bomb" || item == "life";
}

void hashEvent(Hasher& hasher, const data::StageEvent& event) {
    hasher.mixInt(event.tick);
    hasher.mixInt(static_cast<int>(event.type));
    hasher.mixString(event.dialogue);
    const data::WaveSpec& wave = event.wave;
    hasher.mixString(wave.sprite);
    hasher.mixString(wave.pattern);
    hasher.mixInt(wave.count);
    hasher.mixInt(wave.spawnInterval);
    hasher.mixInt(wave.hp);
    hasher.mixInt(static_cast<int>(wave.path));
    hasher.mixVec(wave.start);
    hasher.mixFloat(wave.speed);
    hasher.mixString(wave.dropItem);
    const data::BossSpec& boss = event.boss;
    hasher.mixString(boss.sprite);
    hasher.mixString(boss.name);
    hasher.mixInt(boss.hp);
    hasher.mixString(boss.dialogue);
    hasher.mixVec(boss.enter);
    hasher.mixU64(boss.phases.size());
    for (const data::BossPhaseSpec& phase : boss.phases) {
        hasher.mixInt(phase.hp);
        hasher.mixInt(phase.duration);
        hasher.mixString(phase.pattern);
    }
}

void validateWave(const data::WaveSpec& wave, std::size_t index, int tick, int stageLength,
                  const data::ContentDatabase& content, std::vector<ValidationIssue>& issues) {
    const std::string prefix = "events[" + std::to_string(index) + "] wave @ " + std::to_string(tick);
    if (wave.pattern.empty()) {
        addIssue(issues, IssueSeverity::Warning, prefix + ": no danmaku pattern assigned.");
    } else if (content.findPattern(wave.pattern) == nullptr) {
        addIssue(issues, IssueSeverity::Error,
                 prefix + ": danmaku pattern " + quoteText(wave.pattern) + " does not exist in danmaku/.");
    }
    if (wave.sprite.empty()) {
        addIssue(issues, IssueSeverity::Warning, prefix + ": enemy sprite is empty.");
    } else if (!textureExists(content, wave.sprite)) {
        addIssue(issues, IssueSeverity::Warning,
                 prefix + ": texture " + quoteText(wave.sprite) + " is not present in textures/.");
    }
    if (wave.count <= 0) addIssue(issues, IssueSeverity::Error, prefix + ": count must be at least 1.");
    if (wave.spawnInterval <= 0) addIssue(issues, IssueSeverity::Error, prefix + ": spawnInterval must be at least 1.");
    if (wave.hp <= 0) addIssue(issues, IssueSeverity::Error, prefix + ": hp must be positive.");
    if (wave.speed <= 0.0f) addIssue(issues, IssueSeverity::Warning, prefix + ": speed is not positive.");
    if (wave.start.x < -32.0f || wave.start.x > 992.0f || wave.start.y < -32.0f || wave.start.y > 752.0f) {
        addIssue(issues, IssueSeverity::Warning, prefix + ": spawn point is outside the 960x720 playfield.");
    }
    if (!isKnownDropItem(wave.dropItem)) {
        addIssue(issues, IssueSeverity::Warning,
                 prefix + ": unknown dropItem " + quoteText(wave.dropItem) +
                     " (expected point, power, bomb, life or none).");
    }
    if (tick > stageLength) addIssue(issues, IssueSeverity::Warning, prefix + ": starts after the stage length.");
}

void validateDialogueEvent(const data::StageEvent& event, std::size_t index, int stageLength,
                           const data::ContentDatabase& content, std::vector<ValidationIssue>& issues) {
    const std::string prefix = "events[" + std::to_string(index) + "] dialogue @ " + std::to_string(event.tick);
    if (event.dialogue.empty()) {
        addIssue(issues, IssueSeverity::Error, prefix + ": no dialogue document assigned.");
    } else if (content.findDialogue(event.dialogue) == nullptr) {
        addIssue(issues, IssueSeverity::Error,
                 prefix + ": dialogue " + quoteText(event.dialogue) + " does not exist in dialogue/.");
    }
    if (event.tick > stageLength) addIssue(issues, IssueSeverity::Warning, prefix + ": starts after the stage length.");
}

void validateBoss(const data::BossSpec& boss, std::size_t index, int tick, int stageLength,
                  const data::ContentDatabase& content, std::vector<ValidationIssue>& issues) {
    const std::string prefix = "events[" + std::to_string(index) + "] boss @ " + std::to_string(tick) + ": ";
    if (boss.name.empty()) addIssue(issues, IssueSeverity::Warning, prefix + "name is empty.");
    if (boss.hp <= 0) addIssue(issues, IssueSeverity::Error, prefix + "hp must be positive.");
    if (boss.sprite.empty()) {
        addIssue(issues, IssueSeverity::Warning, prefix + "sprite is empty.");
    } else if (!textureExists(content, boss.sprite)) {
        addIssue(issues, IssueSeverity::Warning,
                 prefix + "texture " + quoteText(boss.sprite) + " is not present in textures/.");
    }
    if (boss.dialogue.empty()) {
        addIssue(issues, IssueSeverity::Warning, prefix + "no pre-boss dialogue assigned.");
    } else if (content.findDialogue(boss.dialogue) == nullptr) {
        addIssue(issues, IssueSeverity::Error,
                 prefix + "dialogue " + quoteText(boss.dialogue) + " does not exist in dialogue/.");
    }
    if (boss.enter.x < -32.0f || boss.enter.x > 992.0f || boss.enter.y < -32.0f || boss.enter.y > 752.0f) {
        addIssue(issues, IssueSeverity::Warning, prefix + "enter position is outside the playfield.");
    }
    if (boss.phases.empty()) {
        addIssue(issues, IssueSeverity::Warning, prefix + "boss has no phases; it will never fire.");
    }
    int phaseHp = 0;
    for (std::size_t phaseIndex = 0; phaseIndex < boss.phases.size(); ++phaseIndex) {
        const data::BossPhaseSpec& phase = boss.phases[phaseIndex];
        const std::string phasePrefix = prefix + "phase " + std::to_string(phaseIndex + 1) + ": ";
        if (phase.hp <= 0) addIssue(issues, IssueSeverity::Error, phasePrefix + "hp must be positive.");
        if (phase.duration <= 0) addIssue(issues, IssueSeverity::Warning, phasePrefix + "duration is not positive.");
        if (phase.pattern.empty()) {
            addIssue(issues, IssueSeverity::Warning, phasePrefix + "no danmaku pattern assigned.");
        } else if (content.findPattern(phase.pattern) == nullptr) {
            addIssue(issues, IssueSeverity::Error,
                     phasePrefix + "danmaku pattern " + quoteText(phase.pattern) + " does not exist in danmaku/.");
        }
        phaseHp += phase.hp;
    }
    if (!boss.phases.empty() && phaseHp != boss.hp) {
        addIssue(issues, IssueSeverity::Info,
                 prefix + "phase hp sum (" + std::to_string(phaseHp) + ") differs from boss hp (" +
                     std::to_string(boss.hp) + ").");
    }
    if (tick > stageLength) {
        addIssue(issues, IssueSeverity::Warning, prefix + "starts after the stage length.");
    }
}

} // namespace

std::string_view toString(IssueSeverity severity) noexcept {
    switch (severity) {
    case IssueSeverity::Info: return "info";
    case IssueSeverity::Warning: return "warning";
    case IssueSeverity::Error: return "error";
    }
    return "error";
}

std::string_view eventTypeLabel(data::StageEventType type) noexcept {
    if (type == data::StageEventType::Wave) return "Wave";
    if (type == data::StageEventType::Dialogue) return "Dialogue";
    if (type == data::StageEventType::Boss) return "Boss";
    return "Clear";
}

std::string eventSummary(const data::StageEvent& event) {
    switch (event.type) {
    case data::StageEventType::Wave: {
        std::ostringstream out;
        out << (event.wave.pattern.empty() ? "(no pattern)" : event.wave.pattern) << " x"
            << event.wave.count;
        return out.str();
    }
    case data::StageEventType::Dialogue:
        return event.dialogue.empty() ? std::string("(none)") : event.dialogue;
    case data::StageEventType::Boss: {
        std::ostringstream out;
        out << (event.boss.name.empty() ? std::string("(unnamed)") : event.boss.name) << "  "
            << event.boss.phases.size() << " phases";
        return out.str();
    }
    case data::StageEventType::Clear: return "stage clear";
    }
    return "event";
}

std::string stageEventDescription(const data::StageEvent& event) {
    switch (event.type) {
    case data::StageEventType::Wave: {
        std::ostringstream out;
        out << event.wave.count << "x " << event.wave.sprite << " pattern " << event.wave.pattern << " path "
            << data::kEnemyPathNames[static_cast<std::size_t>(event.wave.path)];
        return out.str();
    }
    case data::StageEventType::Dialogue: return "dialogue " + event.dialogue;
    case data::StageEventType::Boss: return "boss " + event.boss.name + " (" + std::to_string(event.boss.hp) + " hp)";
    case data::StageEventType::Clear: return "clear";
    }
    return {};
}

bool isValidContentId(std::string_view id) noexcept {
    if (id.empty() || id.size() > 64) return false;
    for (const char ch : id) {
        const unsigned char c = static_cast<unsigned char>(ch);
        if (!std::isalnum(c) && c != '_' && c != '-' && c != '.') return false;
    }
    return true;
}

std::string sanitizeContentId(std::string_view text) {
    std::string out;
    out.reserve(text.size());
    for (const char ch : text) {
        const unsigned char c = static_cast<unsigned char>(ch);
        if (std::isalnum(c) || c == '_' || c == '-' || c == '.') {
            out.push_back(static_cast<char>(c));
        } else if (c == ' ' || c == '/') {
            out.push_back('_');
        }
    }
    if (out.empty()) out = "untitled";
    if (out.size() > 64) out.resize(64);
    return out;
}

std::uint64_t hashStage(const data::Stage& stage) noexcept {
    Hasher hasher;
    hasher.mixInt(stage.formatVersion);
    hasher.mixString(stage.id);
    hasher.mixString(stage.name);
    hasher.mixString(stage.background);
    hasher.mixString(stage.music);
    hasher.mixInt(stage.length);
    hasher.mixVec(stage.playerSpawn);
    hasher.mixU64(stage.events.size());
    for (const data::StageEvent& event : stage.events) hashEvent(hasher, event);
    return hasher.value();
}

std::uint64_t hashBackground(const data::Background& background) noexcept {
    Hasher hasher;
    hasher.mixInt(background.formatVersion);
    hasher.mixString(background.id);
    hasher.mixString(background.name);
    hasher.mixColor(background.topColor);
    hasher.mixColor(background.bottomColor);
    hasher.mixInt(background.starCount);
    hasher.mixFloat(background.starSpeed);
    hasher.mixColor(background.starColor);
    hasher.mixU64(background.layers.size());
    for (const data::BgLayer& layer : background.layers) {
        hasher.mixString(layer.texture);
        hasher.mixVec(layer.scroll);
        hasher.mixBool(layer.repeat);
        hasher.mixFloat(layer.alpha);
        hasher.mixColor(layer.tint);
    }
    return hasher.value();
}

std::uint64_t hashCharacter(const data::Character& character) noexcept {
    Hasher hasher;
    hasher.mixInt(character.formatVersion);
    hasher.mixString(character.id);
    hasher.mixString(character.name);
    hasher.mixString(character.sprite);
    hasher.mixString(character.focusSprite);
    hasher.mixFloat(character.speed);
    hasher.mixFloat(character.focusSpeed);
    hasher.mixFloat(character.hitbox);
    hasher.mixInt(character.lives);
    hasher.mixInt(character.bombs);
    hasher.mixString(character.shot.sprite);
    hasher.mixFloat(character.shot.damage);
    hasher.mixInt(character.shot.cooldown);
    hasher.mixInt(character.shot.streams);
    hasher.mixFloat(character.shot.spread);
    hasher.mixFloat(character.shot.speed);
    hasher.mixColor(character.shot.color);
    hasher.mixInt(character.bomb.duration);
    hasher.mixFloat(character.bomb.radius);
    hasher.mixColor(character.bomb.color);
    return hasher.value();
}

std::uint64_t hashDialogue(const data::Dialogue& dialogue) noexcept {
    Hasher hasher;
    hasher.mixInt(dialogue.formatVersion);
    hasher.mixString(dialogue.id);
    hasher.mixU64(dialogue.lines.size());
    for (const data::DialogueLine& line : dialogue.lines) {
        hasher.mixString(line.speaker);
        hasher.mixString(line.portrait);
        hasher.mixInt(static_cast<int>(line.side));
        hasher.mixString(line.text);
        hasher.mixInt(line.duration);
    }
    return hasher.value();
}

data::StageEvent makeEvent(data::StageEventType type, int tick, const data::ContentDatabase& content) {
    data::StageEvent event;
    event.type = type;
    event.tick = std::max(0, tick);
    const std::string firstPattern = content.patternIds().empty() ? std::string{} : content.patternIds().front();
    const std::string firstDialogue = content.dialogueIds().empty() ? std::string{} : content.dialogueIds().front();
    switch (type) {
    case data::StageEventType::Wave:
        event.wave = data::WaveSpec{};
        event.wave.pattern = firstPattern;
        break;
    case data::StageEventType::Dialogue:
        event.dialogue = firstDialogue;
        break;
    case data::StageEventType::Boss:
        event.boss = data::BossSpec{};
        event.boss.dialogue = firstDialogue;
        event.boss.phases.push_back({1000, 1200, firstPattern});
        break;
    case data::StageEventType::Clear:
        break;
    }
    return event;
}

StageDocument::StageDocument(const data::Stage& stage, bool clean) { reset(stage, clean); }

void StageDocument::reset(const data::Stage& stage, bool clean) {
    stage_ = stage;
    undoStack_.clear();
    redoStack_.clear();
    coalesceKey_ = 0;
    coalesceTime_ = -1.0e9;
    if (clean) {
        markClean();
    } else {
        markUnsaved();
    }
}

void StageDocument::markClean() noexcept {
    savedHash_ = hashStage(stage_);
    baselineValid_ = true;
}

void StageDocument::markUnsaved() noexcept {
    savedHash_ = 0;
    baselineValid_ = false;
}

void StageDocument::recordChange(const data::Stage& before, std::uint64_t coalesceKey, double now) {
    constexpr std::size_t kMaxUndoDepth = 128;
    const bool coalesce = coalesceKey != 0 && coalesceKey == coalesceKey_ && (now - coalesceTime_) < 0.75;
    if (!coalesce) {
        if (hashStage(before) != hashStage(stage_)) {
            undoStack_.push_back(before);
            if (undoStack_.size() > kMaxUndoDepth) undoStack_.erase(undoStack_.begin());
            redoStack_.clear();
        }
        coalesceKey_ = coalesceKey;
    }
    coalesceTime_ = now;
}

void StageDocument::breakCoalescing() noexcept {
    coalesceKey_ = 0;
    coalesceTime_ = -1.0e9;
}

bool StageDocument::undo() {
    if (undoStack_.empty()) return false;
    data::Stage before = std::move(undoStack_.back());
    undoStack_.pop_back();
    redoStack_.push_back(stage_);
    stage_ = std::move(before);
    breakCoalescing();
    return true;
}

bool StageDocument::redo() {
    if (redoStack_.empty()) return false;
    data::Stage after = std::move(redoStack_.back());
    redoStack_.pop_back();
    undoStack_.push_back(stage_);
    stage_ = std::move(after);
    breakCoalescing();
    return true;
}

void StageDocument::sortEvents() {
    std::stable_sort(stage_.events.begin(), stage_.events.end(), [](const data::StageEvent& a,
                                                                   const data::StageEvent& b) {
        if (a.tick != b.tick) return a.tick < b.tick;
        return static_cast<int>(a.type) < static_cast<int>(b.type);
    });
}

bool StageDocument::eventsSorted() const noexcept {
    for (std::size_t index = 1; index < stage_.events.size(); ++index) {
        const data::StageEvent& previous = stage_.events[index - 1];
        const data::StageEvent& current = stage_.events[index];
        if (previous.tick > current.tick) return false;
        if (previous.tick == current.tick && static_cast<int>(previous.type) > static_cast<int>(current.type)) {
            return false;
        }
    }
    return true;
}

int StageDocument::addEvent(const data::StageEvent& event) {
    stage_.events.push_back(event);
    sortEvents();
    return findEventLike(event);
}

bool StageDocument::removeEvent(int index) {
    if (index < 0 || index >= static_cast<int>(stage_.events.size())) return false;
    stage_.events.erase(stage_.events.begin() + index);
    return true;
}

bool StageDocument::duplicateEvent(int index) {
    if (index < 0 || index >= static_cast<int>(stage_.events.size())) return false;
    data::StageEvent copy = stage_.events[static_cast<std::size_t>(index)];
    copy.tick = std::max(0, copy.tick + 30);
    stage_.events.push_back(copy);
    sortEvents();
    return true;
}

bool StageDocument::moveEvent(int from, int to) {
    const int count = static_cast<int>(stage_.events.size());
    if (from < 0 || from >= count || to < 0 || to >= count || from == to) return false;
    data::StageEvent event = std::move(stage_.events[static_cast<std::size_t>(from)]);
    stage_.events.erase(stage_.events.begin() + from);
    stage_.events.insert(stage_.events.begin() + to, std::move(event));
    return true;
}

int StageDocument::findEventLike(const data::StageEvent& probe) const noexcept {
    for (std::size_t index = 0; index < stage_.events.size(); ++index) {
        const data::StageEvent& candidate = stage_.events[index];
        if (candidate.tick == probe.tick && candidate.type == probe.type) return static_cast<int>(index);
    }
    return -1;
}

std::vector<ValidationIssue> StageDocument::validate(const data::ContentDatabase& content) const {
    std::vector<ValidationIssue> issues;
    if (!isValidContentId(stage_.id)) {
        addIssue(issues, IssueSeverity::Error,
                 "Stage id " + quoteText(stage_.id) +
                     " is not a valid content id (letters, digits, '_', '-' and '.' only).");
    }
    if (stage_.name.empty()) addIssue(issues, IssueSeverity::Warning, "Stage name is empty.");
    if (stage_.length <= 0) {
        addIssue(issues, IssueSeverity::Error, "Stage length must be positive.");
    } else if (stage_.length > 36000) {
        addIssue(issues, IssueSeverity::Warning, "Stage is longer than 10 minutes (36000 ticks).");
    }
    if (stage_.playerSpawn.x < 0.0f || stage_.playerSpawn.x > 960.0f || stage_.playerSpawn.y < 0.0f ||
        stage_.playerSpawn.y > 720.0f) {
        addIssue(issues, IssueSeverity::Warning, "playerSpawn is outside the 960x720 playfield.");
    }
    if (stage_.background.empty()) {
        addIssue(issues, IssueSeverity::Error, "Stage has no background assigned.");
    } else if (content.findBackground(stage_.background) == nullptr) {
        addIssue(issues, IssueSeverity::Error,
                 "Background " + quoteText(stage_.background) + " does not exist in backgrounds/.");
    }
    if (stage_.music.empty()) {
        addIssue(issues, IssueSeverity::Info, "No music track assigned (metadata only for now).");
    }
    if (!eventsSorted()) {
        addIssue(issues, IssueSeverity::Warning, "Events are not sorted by tick; they are sorted on save/preview.");
    }
    if (stage_.events.empty()) {
        addIssue(issues, IssueSeverity::Warning, "Stage has no events.");
    }
    int clearCount = 0;
    for (std::size_t index = 0; index < stage_.events.size(); ++index) {
        const data::StageEvent& event = stage_.events[index];
        if (event.tick < 0) {
            addIssue(issues, IssueSeverity::Error,
                     "events[" + std::to_string(index) + "]: tick cannot be negative.");
        }
        switch (event.type) {
        case data::StageEventType::Wave: validateWave(event.wave, index, event.tick, stage_.length, content, issues); break;
        case data::StageEventType::Dialogue: validateDialogueEvent(event, index, stage_.length, content, issues); break;
        case data::StageEventType::Boss: validateBoss(event.boss, index, event.tick, stage_.length, content, issues); break;
        case data::StageEventType::Clear: ++clearCount; break;
        }
    }
    if (clearCount == 0) {
        addIssue(issues, IssueSeverity::Warning, "Stage has no clear event; it will not end gracefully.");
    } else if (clearCount > 1) {
        addIssue(issues, IssueSeverity::Warning, "Stage has more than one clear event.");
    }
    return issues;
}

bool textureExists(const data::ContentDatabase& content, std::string_view textureName) {
    if (textureName.empty()) return false;
    std::filesystem::path name{std::string(textureName)};
    if (!name.has_extension()) name += ".png";
    std::error_code error;
    return std::filesystem::exists(content.texturesDirectory() / name, error);
}

int countIssues(const std::vector<ValidationIssue>& issues, IssueSeverity severity) {
    int count = 0;
    for (const ValidationIssue& issue : issues) {
        if (issue.severity == severity) ++count;
    }
    return count;
}

std::vector<ValidationIssue> validateBackground(const data::Background& background,
                                               const data::ContentDatabase& content) {
    std::vector<ValidationIssue> issues;
    if (!isValidContentId(background.id)) {
        addIssue(issues, IssueSeverity::Error, "Background id is not a valid content id.");
    }
    if (background.name.empty()) addIssue(issues, IssueSeverity::Warning, "Background name is empty.");
    if (background.starCount < 0) addIssue(issues, IssueSeverity::Error, "Star count cannot be negative.");
    if (background.starSpeed < 0.0f) addIssue(issues, IssueSeverity::Warning, "Star speed is negative.");
    if (!colorInRange(background.topColor) || !colorInRange(background.bottomColor)) {
        addIssue(issues, IssueSeverity::Warning, "Top/bottom colors should stay inside 0..1.");
    }
    if (background.layers.empty()) addIssue(issues, IssueSeverity::Warning, "Background has no layers.");
    for (std::size_t index = 0; index < background.layers.size(); ++index) {
        const data::BgLayer& layer = background.layers[index];
        const std::string prefix = "layers[" + std::to_string(index) + "]: ";
        if (layer.texture.empty()) {
            addIssue(issues, IssueSeverity::Warning, prefix + "texture name is empty.");
        } else if (!textureExists(content, layer.texture)) {
            addIssue(issues, IssueSeverity::Warning,
                     prefix + "texture " + quoteText(layer.texture) + " is not present in textures/.");
        }
        if (layer.alpha < 0.0f || layer.alpha > 1.0f) addIssue(issues, IssueSeverity::Warning, prefix + "alpha is outside 0..1.");
        if (!colorInRange(layer.tint)) addIssue(issues, IssueSeverity::Warning, prefix + "tint should stay inside 0..1.");
    }
    return issues;
}

std::vector<ValidationIssue> validateCharacter(const data::Character& character,
                                               const data::ContentDatabase& content) {
    std::vector<ValidationIssue> issues;
    if (!isValidContentId(character.id)) addIssue(issues, IssueSeverity::Error, "Character id is not a valid content id.");
    if (character.name.empty()) addIssue(issues, IssueSeverity::Warning, "Character name is empty.");
    if (character.speed <= 0.0f) addIssue(issues, IssueSeverity::Error, "Movement speed must be positive.");
    if (character.focusSpeed <= 0.0f) addIssue(issues, IssueSeverity::Warning, "Focus speed must be positive.");
    if (character.hitbox <= 0.0f) addIssue(issues, IssueSeverity::Error, "Hitbox radius must be positive.");
    if (character.lives < 0) addIssue(issues, IssueSeverity::Error, "Lives cannot be negative.");
    if (character.bombs < 0) addIssue(issues, IssueSeverity::Error, "Bombs cannot be negative.");
    if (character.shot.cooldown < 1) addIssue(issues, IssueSeverity::Error, "Shot cooldown must be at least 1 tick.");
    if (character.shot.streams < 1) addIssue(issues, IssueSeverity::Error, "Shot needs at least one stream.");
    if (character.shot.damage <= 0.0f) addIssue(issues, IssueSeverity::Warning, "Shot damage is not positive.");
    if (character.shot.speed <= 0.0f) addIssue(issues, IssueSeverity::Warning, "Shot speed is not positive.");
    const std::pair<const char*, const std::string&> textures[] = {
        {"sprite", character.sprite},
        {"focusSprite", character.focusSprite},
        {"shot.sprite", character.shot.sprite},
    };
    for (const auto& [label, name] : textures) {
        if (name.empty()) {
            addIssue(issues, IssueSeverity::Warning, std::string(label) + " is empty.");
        } else if (!textureExists(content, name)) {
            addIssue(issues, IssueSeverity::Warning,
                     std::string(label) + " texture " + quoteText(name) + " is missing from textures/.");
        }
    }
    if (!colorInRange(character.shot.color)) addIssue(issues, IssueSeverity::Warning, "Shot color should stay inside 0..1.");
    if (character.bomb.duration <= 0) addIssue(issues, IssueSeverity::Warning, "Bomb duration should be positive.");
    if (character.bomb.radius <= 0.0f) addIssue(issues, IssueSeverity::Warning, "Bomb radius should be positive.");
    return issues;
}

std::vector<ValidationIssue> validateDialogue(const data::Dialogue& dialogue,
                                              const data::ContentDatabase& content) {
    std::vector<ValidationIssue> issues;
    if (!isValidContentId(dialogue.id)) addIssue(issues, IssueSeverity::Error, "Dialogue id is not a valid content id.");
    if (dialogue.lines.empty()) addIssue(issues, IssueSeverity::Warning, "Dialogue has no lines.");
    for (std::size_t index = 0; index < dialogue.lines.size(); ++index) {
        const data::DialogueLine& line = dialogue.lines[index];
        const std::string prefix = "lines[" + std::to_string(index) + "]: ";
        if (line.speaker.empty()) addIssue(issues, IssueSeverity::Warning, prefix + "speaker is empty.");
        if (line.text.empty()) addIssue(issues, IssueSeverity::Warning, prefix + "text is empty.");
        if (line.duration < 0) addIssue(issues, IssueSeverity::Error, prefix + "duration cannot be negative.");
        if (!line.portrait.empty() && !textureExists(content, line.portrait)) {
            addIssue(issues, IssueSeverity::Warning,
                     prefix + "portrait " + quoteText(line.portrait) + " is missing from textures/.");
        }
    }
    return issues;
}

} // namespace vstg::stage_editor
