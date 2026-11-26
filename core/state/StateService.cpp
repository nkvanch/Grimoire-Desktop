#include "core/state/StateService.h"

#include <algorithm>
#include <chrono>
#include <exception>

namespace grimoire::state {

namespace {

int64_t nowMs() {
    return static_cast<int64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count());
}

void note(ChangeSummary& summary, const std::string& path, size_t maxPaths) {
    if (summary.paths.size() < maxPaths) summary.paths.push_back(path);
}

void diff(const OrderedJson& before, const OrderedJson& after, const std::string& path, ChangeSummary& summary, size_t maxPaths) {
    if (before.is_object() && after.is_object()) {
        for (auto it = before.begin(); it != before.end(); ++it) {
            const std::string child = path.empty() ? it.key() : path + "." + it.key();
            const auto other = after.find(it.key());
            if (other == after.end()) {
                ++summary.removed;
                note(summary, child, maxPaths);
            } else {
                diff(it.value(), *other, child, summary, maxPaths);
            }
        }
        for (auto it = after.begin(); it != after.end(); ++it) {
            if (before.find(it.key()) != before.end()) continue;
            ++summary.added;
            note(summary, path.empty() ? it.key() : path + "." + it.key(), maxPaths);
        }
        return;
    }
    if (before.is_array() && after.is_array() && before.size() == after.size()) {
        for (size_t i = 0; i < before.size(); ++i) diff(before[i], after[i], path + "[" + std::to_string(i) + "]", summary, maxPaths);
        return;
    }
    if (before != after) {
        ++summary.changed;
        note(summary, path, maxPaths);
    }
}

} // namespace

ChangeSummary summarizeChange(const OrderedJson& before, const OrderedJson& after, size_t maxPaths) {
    ChangeSummary summary;
    diff(before, after, std::string(), summary, maxPaths);
    return summary;
}

std::string describeChange(const ChangeSummary& summary) {
    if (summary.empty()) return std::string();
    std::string out;
    auto add = [&](int n, const char* word) {
        if (n <= 0) return;
        out += (out.empty() ? "" : ", ") + std::to_string(n) + " " + word;
    };
    add(summary.changed, "changed");
    add(summary.added, "added");
    add(summary.removed, "removed");
    std::string paths;
    for (size_t i = 0; i < summary.paths.size() && i < 3; ++i) {
        std::string path = summary.paths[i];
        if (path.rfind("entity.", 0) == 0) path = path.substr(7);
        paths += (paths.empty() ? "" : ", ") + path;
    }
    return paths.empty() ? out : out + ": " + paths;
}

StateService::StateService(Validator validator, size_t undoLimit) : limit_(undoLimit) {
    if (validator) stateValidators_.push_back(std::move(validator));
}

void StateService::addStateValidator(Validator validator) {
    if (validator) stateValidators_.push_back(std::move(validator));
}

void StateService::addTransitionValidator(TransitionValidator validator) {
    if (validator) transitionValidators_.push_back(std::move(validator));
}

void StateService::push(const std::string& before, Entry entry) {
    undo_.push_back(before);
    if (undo_.size() > limit_) undo_.erase(undo_.begin());
    redo_.clear();
    history_.push_back(entry);
    if (history_.size() > limit_) history_.erase(history_.begin());
    if (recorder_) recorder_(entry);
}

CommitResult StateService::run(CharacterDocument& document, const std::string& name, const std::string& category, const Operation& operation,
                               const std::vector<std::string>& operations) {
    CommitResult result;
    if (gate_ && !operations.empty()) {
        const std::string why = gate_(document, operations);
        if (!why.empty()) {
            result.refused = true;
            result.note = why;
            return result;
        }
    }
    const std::string before = document.serialize();
    CharacterDocument working = document;   // the operation changes this copy, never the document

    OperationResult outcome;
    try {
        outcome = operation(working);
    } catch (const std::exception& e) {
        result.refused = true;
        result.note = std::string("It could not be completed: ") + e.what();
        return result;
    }
    if (!outcome.done) {
        result.refused = true;
        result.note = outcome.note;
        return result;
    }

    // a step that changed something is completed by the finalizers (content it brought in is named), as part of the same step
    if (!finalizers_.empty() && working.serialize() != before) {
        try {
            for (const auto& finalize : finalizers_) finalize(working);
        } catch (const std::exception& e) {
            result.refused = true;
            result.note = std::string("It could not be completed: ") + e.what();
            return result;
        }
    }
    // the result must read back as a document, and pass the ruleset's own checks
    const std::string after = working.serialize();
    auto reread = CharacterDocument::parse(after);
    if (!reread.ok()) {
        result.refused = true;
        result.note = "The result was not a valid document.";
        return result;
    }
    // a state validator's problem counts only if the document did not already have it; a transition validator's always does
    for (const auto& validate : stateValidators_) {
        const std::vector<std::string> already = validate(document);
        for (const auto& problem : validate(*reread.document)) {
            if (std::find(already.begin(), already.end(), problem) == already.end()) result.problems.push_back(problem);
        }
    }
    for (const auto& validate : transitionValidators_) {
        for (const auto& problem : validate(document, *reread.document)) result.problems.push_back(problem);
    }
    if (!result.problems.empty()) {
        result.refused = true;
        result.note = result.problems.front();
        return result;
    }

    result.note = outcome.note;
    if (after == before) return result;   // done, and nothing to keep

    result.summary = summarizeChange(document.envelope(), working.envelope());
    document = std::move(working);
    result.committed = true;
    Entry entry;
    entry.name = name;
    entry.category = category;
    entry.atMs = nowMs();
    entry.summary = result.summary;
    push(before, entry);
    return result;
}

void StateService::snapshot(const CharacterDocument& document, const std::string& name, const std::string& category) {
    Entry entry;
    entry.name = name;
    entry.category = category;
    entry.atMs = nowMs();
    push(document.serialize(), entry);
}

bool StateService::undo(CharacterDocument& document) {
    if (undo_.empty()) return false;
    auto parsed = CharacterDocument::parse(undo_.back());
    if (!parsed.ok()) return false;
    redo_.push_back(document.serialize());
    undo_.pop_back();
    document = std::move(*parsed.document);
    return true;
}

bool StateService::redo(CharacterDocument& document) {
    if (redo_.empty()) return false;
    auto parsed = CharacterDocument::parse(redo_.back());
    if (!parsed.ok()) return false;
    undo_.push_back(document.serialize());
    redo_.pop_back();
    document = std::move(*parsed.document);
    return true;
}

void StateService::clear() {
    undo_.clear();
    redo_.clear();
    history_.clear();
}

} // namespace grimoire::state
