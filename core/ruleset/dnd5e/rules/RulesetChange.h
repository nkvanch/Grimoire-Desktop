#pragma once
// Changing a character's ruleset (phone features, Task 6; the phone's engine/rulesetChange.ts): pick another ruleset of the same game, see what would change
// and what would not resolve, then confirm. Switching changes which content the character's pickers and checks look in, not its numbers: nothing the
// character already has is removed or replaced, and what no longer fits is listed, never silently swapped.
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/io/CharacterDocument.h"
#include "core/ruleset/dnd5e/rules/CharacterDiagnostics.h"
#include "core/ruleset/dnd5e/rules/Simulate.h"

#include <string>
#include <vector>

namespace grimoire {

struct KnownRuleset {
    std::string id;
    std::string label;
    std::string gameId;       // rulesets of one game can be switched between; across games they cannot
    std::string gameLabel;
    bool playable = true;     // false: a record can be tagged with it, but this build runs no characters of it
};

struct RulesetChangeItem {
    std::string type;         // race | subrace | class | subclass | background | feat | spell | item | condition
    std::string id;
    std::string name;
    std::string category;     // "compatible" | "incompatible" (it exists, for another ruleset) | "unresolved" (not installed at all)
};

struct RulesetChoiceNote {
    std::string id;
    std::string prompt;
    std::string reason;       // for an invalidated choice
};

struct RulesetChangePreview {
    bool sameRuleset = false;          // nothing to do
    bool blocked = false;              // not a ruleset this app knows, or of another game; never applied
    std::string blockedReason;
    std::string current, target;
    std::vector<RulesetChangeItem> content;       // every content reference the character carries, sorted by how it fares
    std::vector<Issue> issues;                    // validateCharacter on the result, plus feats and conditions that no longer resolve
    std::vector<PreviewRow> changes;              // armor class, speed and the like, when switching moves them (usually none)
    std::vector<RulesetChoiceNote> pendingChoices;       // already waiting: switching makes no new ones
    std::vector<RulesetChoiceNote> invalidatedChoices;   // answered with something that no longer resolves
};

// the rulesets of the character's own game that this app can run characters in, the current one first (what the picker offers); a character with no
// ruleset is read as the 2014 edition, as everywhere else
std::vector<KnownRuleset> sameGameRulesets(const std::vector<KnownRuleset>& known, const std::string& currentRulesetId);

RulesetChangePreview simulateRulesetChange(const CharacterDocument& character, const std::string& targetRulesetId, const std::vector<KnownRuleset>& known,
                                           const ItemCatalog& catalog);

// false for the same ruleset and for a blocked switch
bool canApplyRulesetChange(const RulesetChangePreview& preview);

// Sets the ruleset when the preview allows it; the character is otherwise left as it is. `why` says what stopped it.
bool applyRulesetChange(CharacterDocument& character, const std::string& targetRulesetId, const std::vector<KnownRuleset>& known, const ItemCatalog& catalog,
                        std::string* why = nullptr);

} // namespace grimoire
