#pragma once

#include "core/io/CharacterDocument.h"

#include <map>
#include <optional>
#include <string>
#include <vector>

namespace grimoire {

// A player's own version of an item they hold: its name, description, the numbers in its stat effects (a Belt of Giant Strength that sets Strength
// to 22) and its uses. The result is an ordinary item under a new id, so equipping, attunement, saving and packages treat it like any homebrew item and
// the item it was made from is never changed. The caller saves the copy to the homebrew library and puts it in the character's hands with swapItem
// (core/ruleset/dnd5e/rules/Sheet.h).

struct EditableEffect {
    std::string key;         // "<feature>.<effect>", the place of the number in the item
    std::string label;       // "Strength", "Armor Class", "DEX save"
    std::string operation;   // "set", "add", ...
    double value = 0;
};

// The numbers in the item's stat effects that can be changed.
std::vector<EditableEffect> editableEffects(const OrderedJson& item);

// One ability change a mode makes (the phone app's AbilityChange): "set" (a floor, as the item's own sets) or "add", and an add's `minimum` ("down by 10,
// never below 4"), a floor after it.
struct AbilityChange {
    std::string operation = "add";
    double value = 0;
    std::optional<double> minimum;
};
// A mode of the item (core/ruleset/dnd5e/rules/FeatureModes): its name and its own ability changes, on top of the item's; kept on the item's first feature, as the phone
// app keeps it.
struct ModeEdits {
    std::string id;
    std::string name;
    std::map<std::string, AbilityChange> abilities;   // "str".."cha"
};

// The modes as a feature keeps them ([{id, name, effects}], the phone app's shape); a mode left unnamed gets "Mode N". Shared by every form that
// makes modes: an item made one's own, and a feature added by hand.
OrderedJson modesJson(const std::vector<ModeEdits>& modes);

struct ItemEdits {
    std::string name;
    std::string description;   // the text of the item's first feature, the one the bag shows
    std::map<std::string, double> effects;   // by EditableEffect::key
    int usesMaximum = 0;   // 0: no counted uses
    std::string usesRecharge = "long_rest";   // "short_rest" | "long_rest" | "dawn" | "never"
    std::vector<ModeEdits> modes;   // empty: the item has no modes
};

// What the form starts with: the item as it is.
ItemEdits itemEditsOf(const OrderedJson& item);

// Whether the item's uses can be changed as a plain number. A pool that grows with the level, the proficiency bonus or an ability (or follows a formula) is
// made in the homebrew builder; a number typed here would be ignored by it, so such an item's uses are left as they are.
bool usesEditable(const OrderedJson& item);

// Whether the edits differ from the item. A blank name is not an edit (the copy keeps the item's own name).
bool hasEdits(const OrderedJson& item, const ItemEdits& edits);

// A copy of `item` with the edits made, under `newId`: the feature ids and sources follow the new id, the copy is marked "customized" and is not part of the
// SRD, and the builder's draft is dropped. Each pool of uses gets an id of its own (`<newId>_uses`, `<newId>_uses2`...) and what spends a pool follows it, so
// the copy and the item it was made from never share charges; the pools are touched only when the uses were edited. A number that was changed is changed in
// the descriptions too, in one pass and only where it is clear which number is meant: a number that two effects share, or that is part of a die or an
// ordinal ("1d6", "1st"), is left alone, and the person can say it in the description.
OrderedJson customizedCopy(const OrderedJson& item, const ItemEdits& edits, const std::string& newId);

}   // namespace grimoire
