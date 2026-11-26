#pragma once

#include "core/ruleset/dnd5e/content/Items.h"
#include "core/io/CharacterDocument.h"

#include <string>

namespace grimoire {

// A character as text a person can read, send or print (phone features, Task 3; the phone's io/exportText.ts): identity, the numbers the sheet shows
// (final ability scores, armor class, hit points, speed, proficiency bonus), saving throws, skills, equipment, features and spells. Not importable.
std::string characterMarkdown(const CharacterDocument& character, const ItemCatalog& catalog);

// The same without Markdown: headings in capitals, no bold or italics, tables as spaced columns, links as their label.
std::string stripMarkdown(const std::string& markdown);

std::string characterText(const CharacterDocument& character, const ItemCatalog& catalog);

// What a printed sheet shows, as data for the PDF (the phone's buildSheetModel): {name, meta, prof, abilities [{key, label, score, mod, save, saveProf}],
// skills [{name, ability, mod, prof, expert}], passive, ac, initiative, speed, hpMax, hitDice, attacks [{name, hit, damage, kind}],
// casting {ability, dc, attack, cantrips [names], spells [names]} or null, features [{name, text}], items [{name, qty}], coins {pp, gp, ep, sp, cp}, profs [{label, text}], notes}.
OrderedJson characterSheetModel(const CharacterDocument& character, const ItemCatalog& catalog);
// What a resource is for, shown when its name is clicked (the phone app's resourceDescription): the features named like it (Ki, Channel Divinity), or
// else every feature that spends it (Action Surge's pool), each as {name, text}. Empty when nothing on the character says.
OrderedJson resourceDescription(const OrderedJson& entity, const std::string& resourceId, const std::string& resourceName);

}   // namespace grimoire
