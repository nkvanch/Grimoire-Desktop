#pragma once

#include "core/io/CharacterDocument.h"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace grimoire::state {

// The state service (ADR-002, MIG-017): the one place a change to a document is made, kept, and taken back.
//
//   run   a named operation is run on a working copy of the document; if it succeeds and the result passes validation, the copy replaces the
//         document in one step, with a snapshot of how it was and a summary of what changed. Otherwise the document is exactly as it was.
//   undo  the snapshot of the step before is put back (and redo the other way); a new step ends the redo line.
//
// This is not a command log, an event bus or a replay: nothing is re-run, the document stays the authority, and the character file is
// unchanged. History is a bounded list of snapshots plus a note of what each step did. The service knows no game; what a valid document is
// comes from the validator it is given.

// What changed between two versions of a document, by path ("entity.resources.hp.current").
struct ChangeSummary {
    int added = 0;
    int removed = 0;
    int changed = 0;
    std::vector<std::string> paths;   // the first few, in document order
    bool empty() const { return added == 0 && removed == 0 && changed == 0; }
};

// What an operation reports: whether it did what was asked, and why not.
struct [[nodiscard]] OperationResult {
    bool done = false;
    std::string note;
};

struct CommitResult {
    bool committed = false;                // the document was replaced by the result
    bool refused = false;                  // the operation said no, threw, or its result failed validation; the document is untouched
    std::string note;                      // the operation's reason, or what went wrong
    std::vector<std::string> problems;     // what validation found, when it is why
    ChangeSummary summary;
};

class StateService {
public:
    using Operation = std::function<OperationResult(CharacterDocument& working)>;
    // What is wrong with a document (empty = fine). Whether the result parses again is always checked. A state validator is asked of the
    // document as it was and as it would be, and a step is refused only for a problem the result has and the document did not: a document
    // that already had a problem (it came that way) can still be edited in ways that do not add one.
    using Validator = std::function<std::vector<std::string>(const CharacterDocument& candidate)>;
    // A rule about the step itself, from the document as it was to the document as it would be; every problem it reports refuses the step
    // (an id that changed is wrong however the document looked before).
    using TransitionValidator = std::function<std::vector<std::string>(const CharacterDocument& before, const CharacterDocument& after)>;

    struct Entry {
        std::string name;
        std::string category;
        int64_t atMs = 0;
        ChangeSummary summary;   // empty for a step recorded by snapshot(): the change is made after it
    };
    using Recorder = std::function<void(const Entry&)>;
    // The execution gate (MIG-018 step 4): asked before a step that names operations runs, with the document as it is. It returns why the step may not
    // run, or nothing when it may. The service knows no game; which operations a document may run comes from the gate it is given.
    using Gate = std::function<std::string(const CharacterDocument& document, const std::vector<std::string>& operations)>;
    // Completes a step on the working copy after its operation succeeded and changed something, before the result is checked. It is part of the
    // step: validated with it, kept with it, undone with it. The ruleset uses it to name content a step brought in; it is not run for a step that
    // changed nothing or was refused.
    using Finalizer = std::function<void(CharacterDocument& working)>;

    explicit StateService(Validator validator = nullptr, size_t undoLimit = 50);

    // Validators accumulate: the kernel's invariants and the ruleset's constraints are both added (ADR-009).
    void addStateValidator(Validator validator);
    void addTransitionValidator(TransitionValidator validator);
    void setGate(Gate gate) { gate_ = std::move(gate); }
    void addFinalizer(Finalizer finalizer) { finalizers_.push_back(std::move(finalizer)); }

    // `operations` names the automatic operations the step runs (empty: a manual step, never gated). When the gate says no, the operation is not run,
    // nothing is recorded, and the document is as it was.
    CommitResult run(CharacterDocument& document, const std::string& name, const std::string& category, const Operation& operation,
                     const std::vector<std::string>& operations = {});

    // For code that still changes the document itself: takes the step first (so it can be undone), the change follows. Do not use for new code.
    void snapshot(const CharacterDocument& document, const std::string& name, const std::string& category);

    bool canUndo() const { return !undo_.empty(); }
    bool canRedo() const { return !redo_.empty(); }
    bool undo(CharacterDocument& document);   // false when there is nothing to undo
    bool redo(CharacterDocument& document);
    void clear();

    const std::vector<Entry>& history() const { return history_; }
    void setRecorder(Recorder recorder) { recorder_ = std::move(recorder); }

private:
    void push(const std::string& before, Entry entry);

    std::vector<Validator> stateValidators_;
    std::vector<TransitionValidator> transitionValidators_;
    std::vector<Finalizer> finalizers_;
    Gate gate_;
    size_t limit_;
    std::vector<std::string> undo_, redo_;   // serialized documents, oldest first
    std::vector<Entry> history_;
    Recorder recorder_;
};

// A summary as one line for a history: "2 changed, 1 added: resources.hp.current, notes" (the first three paths, without the leading "entity.").
std::string describeChange(const ChangeSummary& summary);

// Exposed for tests: what differs between two versions of a document.
ChangeSummary summarizeChange(const OrderedJson& before, const OrderedJson& after, size_t maxPaths = 20);

} // namespace grimoire::state
