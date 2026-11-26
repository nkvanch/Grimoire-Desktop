// CharacterViewModel, spells: adding, removing and replacing them, preparing, slots, and the lists the pickers show.
#include "ui/CharacterViewModelParts.h"
#include "core/io/JsonMembers.h"

#include <QSet>

#include <algorithm>

using namespace grimoire;

// a character that has spellcasting at all: a spell can be added to one that does
bool CharacterViewModel::canCast() const {
    if (!document_) return false;
    const OrderedJson& e = document_->entity();
    return e.contains("spellcasting") && e["spellcasting"].is_object();
}

QString CharacterViewModel::addSpell(const QString& spellId) {
    if (!document_) return QStringLiteral("No character is open.");
    const ContentPermission permission = campaignPermission("spell", spellId.toStdString());   // told, never refused (decision 8)
    const std::string id = spellId.toStdString();
    OrderedJson& entity = document_->entity();
    const OrderedJson* spell = content().findSpell(id, textMember(entity, "rulesetId"));
    if (!spell) return QStringLiteral("That spell is not in the library for this character's ruleset.");
    const QString spellName = QString::fromStdString(spell->value("name", id));
    const QString who = QString::fromStdString(document_->name());
    if (!canCast()) return QStringLiteral("%1 has no spellcasting yet, so there is nowhere to put %2.").arg(who, spellName);

    const int level = spell->value("level", 0);
    const OrderedJson& sc = entity["spellcasting"];
    auto has = [&](const char* list) {
        if (!sc.contains(list) || !sc[list].is_array()) return false;
        for (const auto& v : sc[list]) {
            if (v.is_string() && v.get<std::string>() == id) return true;
        }
        return false;
    };
    if (level == 0 ? has("cantrips") : (has("known") || has("prepared"))) {
        return QStringLiteral("%1 already has %2.").arg(who, spellName);
    }

    // the way the phone app adds a spell by hand: a manual grant, and a leveled spell is prepared as well
    step(
        "Spell added", "spells", {"dnd5e.spell_access"},
        [&](CharacterDocument& working) {
            OrderedJson& target = working.entity();
            grantEntitlement(target, OrderedJson{{"kind", level == 0 ? "cantrip_access" : "spell_access"}, {"key", id}, {"sourceKind", "manual"}}, &content());
            if (level > 0) {
                OrderedJson& spellcasting = target["spellcasting"];
                if (!spellcasting.contains("prepared") || !spellcasting["prepared"].is_array()) spellcasting["prepared"] = OrderedJson::array();
                spellcasting["prepared"].push_back(id);
            }
            reconcileEntity(working, &content());
            return grimoire::state::OperationResult{true, std::string()};
        },
        false);
    message_ = QStringLiteral("Added %1 to %2.").arg(spellName, who);
    noteNotAllowed(permission, spellName);
    refresh();
    return {};
}

QString CharacterViewModel::removeSpell(const QString& spellId) {
    if (!document_) return QStringLiteral("No character is open.");
    const std::string id = spellId.toStdString();
    const OrderedJson* spell = content().findSpell(id, textMember(document_->entity(), "rulesetId"));
    const QString spellName = spell ? QString::fromStdString(spell->value("name", id)) : prettify(id);
    const QString who = QString::fromStdString(document_->name());
    auto held = [&](const OrderedJson& entity) {
        const OrderedJson& sc = entity.value("spellcasting", OrderedJson());
        if (!sc.is_object()) return false;
        for (const char* list : {"cantrips", "known", "prepared"})
            for (const auto& v : sc.value(list, OrderedJson::array()))
                if (v.is_string() && v.get<std::string>() == id) return true;
        return false;
    };
    if (!held(document_->entity())) return QStringLiteral("%1 does not have %2.").arg(who, spellName);
    bool stays = false;
    const auto result = step("Spell removed", "spells", {"dnd5e.spell_access"}, [&](CharacterDocument& working) {
        if (!forgetSpell(working.entity(), id, &content())) return grimoire::state::OperationResult{false, std::string()};
        reconcileEntity(working, &content());
        stays = held(working.entity());   // a spell a feature gives is written back by the reconcile: there is nothing to remove
        if (stays) return grimoire::state::OperationResult{false, std::string()};
        return grimoire::state::OperationResult{true, std::string()};
    });
    if (stays) return QStringLiteral("%1 comes from a feature of %2, so it stays as long as the feature does.").arg(spellName, who);
    if (!result.committed) return QStringLiteral("%1 could not be removed.").arg(spellName);
    message_ = QStringLiteral("Removed %1 from %2").arg(spellName, who);
    refresh();
    return {};
}

QVariantList CharacterViewModel::replaceableSpellChoices() const {
    QVariantList out;
    if (!document_) return out;
    const OrderedJson& entity = document_->entity();
    const std::string ruleset = textMember(entity, "rulesetId").empty() ? std::string("dnd5e-2014") : textMember(entity, "rulesetId");
    if (!entity.contains("choices") || !entity["choices"].is_array()) return out;
    for (const auto& c : entity["choices"]) {
        if (!c.value("resolved", false)) continue;
        if (!c.contains("definition") || !c["definition"].is_object() || textMember(c["definition"], "kind") != "spell") continue;
        if (!c.contains("selections") || !c["selections"].is_array()) continue;
        const std::string choiceId = textMember(c, "id");
        for (const auto& sel : c["selections"]) {
            if (!sel.is_string()) continue;
            const std::string spellId = sel.get<std::string>();
            const OrderedJson* spell = content().findSpell(spellId, ruleset);
            QVariantMap row;
            row["choiceId"] = QString::fromStdString(choiceId);
            row["spellId"] = QString::fromStdString(spellId);
            row["label"] = spell ? QString::fromStdString(spell->value("name", spellId)) : prettify(spellId);
            out.push_back(row);
        }
    }
    return out;
}

QVariantList CharacterViewModel::findSpells(const QString& query) const {
    QVariantList out;
    if (!document_) return out;
    const std::string ruleset = textMember(document_->entity(), "rulesetId").empty() ? std::string("dnd5e-2014") : textMember(document_->entity(), "rulesetId");
    const QString needle = query.trimmed().toLower();
    for (const OrderedJson* spell : content().spellsFor(ruleset)) {
        const std::string id = spell->value("id", std::string());
        const QString name =
            spell->contains("name") && (*spell)["name"].is_string() ? QString::fromStdString((*spell)["name"].get<std::string>()) : prettify(id);
        if (!needle.isEmpty() && !name.toLower().contains(needle)) continue;
        QVariantMap row;
        row["id"] = QString::fromStdString(id);
        row["name"] = name;
        row["level"] = spell->value("level", 0);
        out.push_back(row);
        if (out.size() >= 60) break;
    }
    return out;
}

QStringList CharacterViewModel::spellsTaken(const QString& exceptChoiceId) const {
    QStringList out;
    if (!document_) return out;
    const OrderedJson& entity = document_->entity();
    QSet<QString> seen;
    auto add = [&](const OrderedJson& v) {
        if (!v.is_string()) return;
        const QString id = QString::fromStdString(v.get<std::string>());
        if (!seen.contains(id)) {
            seen.insert(id);
            out << id;
        }
    };
    if (entity.contains("spellcasting") && entity["spellcasting"].is_object()) {
        for (const char* list : {"cantrips", "known", "prepared"}) {
            const OrderedJson& sc = entity["spellcasting"];
            if (sc.contains(list) && sc[list].is_array())
                for (const auto& v : sc[list]) add(v);
        }
    }
    if (entity.contains("entitlements") && entity["entitlements"].is_array()) {
        for (const auto& e : entity["entitlements"]) {
            const std::string kind = textMember(e, "kind");
            if ((kind == "spell_access" || kind == "cantrip_access") && e.contains("key")) add(e["key"]);
        }
    }
    // the choice's own picks stay pickable in it
    if (!exceptChoiceId.isEmpty() && entity.contains("choices") && entity["choices"].is_array()) {
        for (const auto& c : entity["choices"]) {
            if (textMember(c, "id") != exceptChoiceId.toStdString() || !c.contains("selections") || !c["selections"].is_array()) continue;
            for (const auto& s : c["selections"])
                if (s.is_string()) out.removeAll(QString::fromStdString(s.get<std::string>()));
        }
    }
    return out;
}

QVariantList CharacterViewModel::spellsChosen() const {
    QVariantList out;
    if (!document_) return out;
    const std::string ruleset = textMember(document_->entity(), "rulesetId").empty() ? std::string("dnd5e-2014") : textMember(document_->entity(), "rulesetId");
    for (const QString& id : spellsTaken()) {
        const OrderedJson* spell = content().findSpell(id.toStdString(), ruleset);
        const QString name = spell && spell->contains("name") && (*spell)["name"].is_string() ? QString::fromStdString((*spell)["name"].get<std::string>())
                                                                                              : prettify(id.toStdString());
        out << QVariantMap{{"id", id}, {"name", name}, {"level", spell ? spell->value("level", 0) : 0}};
    }
    std::sort(out.begin(), out.end(), [](const QVariant& a, const QVariant& b) {
        const QVariantMap x = a.toMap(), y = b.toMap();
        if (x.value("level").toInt() != y.value("level").toInt()) return x.value("level").toInt() < y.value("level").toInt();
        return x.value("name").toString() < y.value("name").toString();
    });
    return out;
}

QVariantList CharacterViewModel::spellListChoices() const {
    QVariantList out;
    if (!document_) return out;
    const std::string ruleset = textMember(document_->entity(), "rulesetId").empty() ? std::string("dnd5e-2014") : textMember(document_->entity(), "rulesetId");
    for (const OrderedJson* list : content().recordsFor("spellList", ruleset)) {
        out.push_back(QVariantMap{{"id", QString::fromStdString(list->value("id", std::string()))},
                                  {"label", QString::fromStdString(list->value("name", std::string()))}});
    }
    return out;
}

QVariantList CharacterViewModel::spellOptions(const QString& choiceId, const QString& listId) const {
    if (!document_) return {};
    // a group's members offer the same spells: the first one's are the group's
    return toVariant(spellChoiceOptions(*document_, choiceGroupMembersIn(*document_, choiceId.toStdString()).front(), listId.toStdString(), content()))
        .toList();
}

QVariantMap CharacterViewModel::preparedSummary() const {
    QVariantMap out{{"applies", false}, {"prepared", 0}, {"limit", 0}, {"over", false}, {"line", QString()}};
    if (!document_) return out;
    const PreparedStatus status = preparedStatus(*document_, content());
    if (!status.applies) return out;
    out["applies"] = true;
    out["prepared"] = status.prepared;
    out["limit"] = status.limit;
    out["over"] = status.prepared > status.limit;
    out["line"] = QStringLiteral("Prepared %1 of %2").arg(status.prepared).arg(status.limit);
    return out;
}

namespace {

std::vector<std::string> toIds(const QStringList& list) {
    std::vector<std::string> out;
    for (const QString& s : list) out.push_back(s.toStdString());
    return out;
}

} // namespace

std::string CharacterViewModel::spellRuleset() const {
    const std::string ruleset = document_ ? textMember(document_->entity(), "rulesetId") : std::string();
    return ruleset.empty() ? std::string("dnd5e-2014") : ruleset;
}

QVariantMap CharacterViewModel::spellDetail(const QString& spellId) const {
    return toVariant(grimoire::spellDetail(spellId.toStdString(), spellRuleset(), content(), document_ ? &document_->entity() : nullptr)).toMap();
}

QVariantMap CharacterViewModel::spellFacets(const QStringList& spellIds) const {
    return toVariant(grimoire::spellFacets(toIds(spellIds), spellRuleset(), content())).toMap();
}

QStringList CharacterViewModel::filterSpells(const QStringList& spellIds, const QVariantMap& filter) const {
    SpellFilter f;
    f.text = filter.value("text").toString().toStdString();
    for (const QVariant& l : filter.value("levels").toList()) f.levels.insert(l.toInt());
    for (const QVariant& s : filter.value("schools").toList()) f.schools.insert(s.toString().toStdString());
    if (filter.contains("concentration")) f.concentration = filter.value("concentration").toInt();
    if (filter.contains("ritual")) f.ritual = filter.value("ritual").toInt();
    f.classId = filter.value("classId").toString().toStdString();
    for (const QVariant& t : filter.value("castingTimes").toList()) f.castingTimes.insert(t.toString().toStdString());
    QStringList out;
    for (const auto& id : grimoire::filterSpells(toIds(spellIds), f, spellRuleset(), content())) out << QString::fromStdString(id);
    return out;
}

QVariantList CharacterViewModel::preparedClasses() const {
    if (!document_) return {};
    return toVariant(preparedClassRows(*document_, content())).toList();
}

QVariantList CharacterViewModel::preparableSpells(const QString& classId) const {
    if (!document_) return {};
    return toVariant(classPreparePicker(*document_, classId.toStdString(), content())).toList();
}

QString CharacterViewModel::prepareClassSpells(const QString& classId, const QStringList& spellIds, bool anyway) {
    if (!document_) return QStringLiteral("No character is open.");
    std::vector<std::string> ids;
    for (const QString& id : spellIds) ids.push_back(id.toStdString());
    const ChoiceResult result = stepResult<ChoiceResult>("Spells prepared", "spells", {"dnd5e.spell_access"}, true, [&](CharacterDocument& working) {
        return grimoire::setPreparedFromClassList(working, classId.toStdString(), ids, content(),
                                                  anyway ? mechanics::OverruleSet::of({restriction::kPreparedLimit}) : mechanics::OverruleSet());
    });
    message_ = result.done ? QStringLiteral("Spells prepared.") : QString::fromStdString(result.note);
    refresh();
    return result.done ? QString() : QString::fromStdString(result.note);
}

void CharacterViewModel::spendSlot(const QString& tier) {
    if (!document_) return;
    bool spent = false;
    step("Spell slot spent", "spells", {"dnd5e.spell_slots"}, [&](CharacterDocument& working) {
        spent = spendSpellSlot(working, SlotOption{SlotOption::Kind::Normal, tier.toStdString()});
        if (spent) reconcileEntity(working, &content());
        return grimoire::state::OperationResult{spent, std::string()};
    });
    message_ = spent ? QStringLiteral("Spent a level %1 slot").arg(tier) : QStringLiteral("No level %1 slot left").arg(tier);
    refresh();
}

void CharacterViewModel::restoreSlot(const QString& tier) {
    if (!document_) return;
    bool restored = false;
    step("Spell slot restored", "spells", {"dnd5e.spell_slots"}, [&](CharacterDocument& working) {
        restored = restoreSpellSlot(working, SlotOption{SlotOption::Kind::Normal, tier.toStdString()});
        if (restored) reconcileEntity(working, &content());
        return grimoire::state::OperationResult{restored, std::string()};
    });
    if (restored) message_ = QStringLiteral("Restored a level %1 slot").arg(tier);
    refresh();
}

QString CharacterViewModel::replaceSpellChoice(const QString& choiceId, const QString& oldSpellId, const QString& newSpellId) {
    if (!document_) return QStringLiteral("No character is open.");
    const ChoiceResult result = stepResult<ChoiceResult>("Spell replaced", "spells", {"dnd5e.spell_access"}, true, [&](CharacterDocument& working) {
        return grimoire::replaceSpellChoiceSelection(working, choiceId.toStdString(), oldSpellId.toStdString(), newSpellId.toStdString(), content());
    });
    message_ = result.done ? QStringLiteral("Spell replaced.") : QString::fromStdString(result.note);
    refresh();
    return result.done ? QString() : QString::fromStdString(result.note);
}

void CharacterViewModel::toggleFavorite(const QString& featureId, const QString& sourceId) {
    if (!document_) return;
    // the card as the sheet has it now, for its name and whether an item gives it
    QVariantMap row;
    for (const QVariantList* list : {&actionCards_, &spellCards_})
        for (const QVariant& c : *list)
            if (c.toMap().value("featureId").toString() == featureId && c.toMap().value("sourceId").toString() == sourceId) row = c.toMap();
    if (row.isEmpty()) return;
    const OrderedJson card{
        {"featureId", featureId.toStdString()}, {"sourceId", sourceId.toStdString()}, {"sourceKind", row.value("sourceKind").toString().toStdString()}};
    const QString name = row.value("name").toString();
    const bool starring = !row.value("favorite").toBool();
    step((starring ? "Starred " : "Unstarred ") + name.toStdString(), "features", {}, [&](CharacterDocument& working) {
        toggleFavoriteCard(working.entity(), card);
        return grimoire::state::OperationResult{true, std::string()};
    });
    message_ = starring ? QStringLiteral("%1 is a favorite.").arg(name) : QStringLiteral("%1 is no longer a favorite.").arg(name);
    refresh();
}

void CharacterViewModel::togglePrepared(const QString& spellId) {
    if (!document_) return;
    const SheetResult r = stepResult<SheetResult>("Spell preparation changed", "spells", {"dnd5e.spell_access"}, false, [&](CharacterDocument& working) {
        return grimoire::togglePrepared(working, spellId.toStdString(), &content());
    });
    const std::string id = spellId.toStdString();
    const OrderedJson* spell = content().findSpell(id, textMember(document_->entity(), "rulesetId"));
    const QString name =
        spell && spell->contains("name") && (*spell)["name"].is_string() ? QString::fromStdString((*spell)["name"].get<std::string>()) : prettify(id);
    message_ = r.changed ? QStringLiteral("%1 %2").arg(r.note == "prepared" ? "Prepared" : "No longer prepared", name) : QString::fromStdString(r.note);
    refresh();
}
