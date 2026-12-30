// The open character's bag (CharacterBag.h): equipping, attunement, what it owns, coins, loadouts, customizing, and the equipment choices of
// creation.
#include "ui/CharacterBag.h"
#include "ui/CharacterViewModelParts.h"
#include "core/io/JsonMembers.h"

using namespace grimoire;

CharacterBag::CharacterBag(CharacterViewModel& vm) : QObject(&vm), vm_(vm) { connect(&vm, &CharacterViewModel::changed, this, &CharacterBag::changed); }

void CharacterBag::resolveEquipmentChoice(const QString& choiceId, const QString& optionId, const QStringList& itemSelections) {
    if (!vm_.document_) return;
    const ChoiceResult result =
        vm_.stepResult<ChoiceResult>("Equipment chosen", "inventory", {"dnd5e.choice_resolution"}, false, [&](CharacterDocument& working) {
            return grimoire::resolveEquipmentChoice(working, vm_.ids_, choiceId.toStdString(), optionId.toStdString(), toStdList(itemSelections),
                                                    vm_.content());
        });
    vm_.message_ = result.done ? QStringLiteral("Choice made.") : QString::fromStdString(result.note);
    vm_.refresh();
}

void CharacterBag::equip(const QString& itemId, const QString& instanceId) {
    if (!vm_.document_) return;
    const SheetResult r = vm_.stepResult<SheetResult>(
        "Equipped " + itemLabel(vm_.content().find(itemId.toStdString()), itemId).toStdString(), "inventory", {"dnd5e.equipment"}, true,
        [&](CharacterDocument& working) { return equipItem(working, vm_.ids_, itemId.toStdString(), instanceId.toStdString(), &vm_.content()); });
    // on success the note says what the new armor or shield took off ("Taken off: Chain mail."); empty when it took nothing off
    const QString equipped = QStringLiteral("Equipped %1").arg(itemLabel(vm_.content().find(itemId.toStdString()), itemId));
    vm_.message_ = !r.changed ? QString::fromStdString(r.note) : r.note.empty() ? equipped : equipped + QStringLiteral(". ") + QString::fromStdString(r.note);
    vm_.refresh();
}

void CharacterBag::unequip(const QString& itemId, const QString& instanceId) {
    if (!vm_.document_) return;
    const SheetResult r = vm_.stepResult<SheetResult>(
        "Put away " + itemLabel(vm_.content().find(itemId.toStdString()), itemId).toStdString(), "inventory", {"dnd5e.equipment"}, true,
        [&](CharacterDocument& working) { return unequipItem(working, itemId.toStdString(), instanceId.toStdString(), &vm_.content()); });
    vm_.message_ = r.changed ? QStringLiteral("Put away %1").arg(itemLabel(vm_.content().find(itemId.toStdString()), itemId)) : QString::fromStdString(r.note);
    vm_.refresh();
}

void CharacterBag::toggleAttunement(const QString& itemId, const QString& instanceId) { toggleAttunementWith(itemId, instanceId, false); }

void CharacterBag::toggleAttunementWith(const QString& itemId, const QString& instanceId, bool overrule) {
    if (!vm_.document_) return;
    mechanics::OverruleSet decision;
    if (overrule) decision.add(restriction::kAttunementFull);
    const SheetResult r = vm_.stepResult<SheetResult>(
        overrule ? "Attunement changed (overruled)" : "Attunement changed", "inventory", {"dnd5e.equipment"}, true, [&](CharacterDocument& working) {
            return grimoire::toggleAttunement(working, itemId.toStdString(), instanceId.toStdString(), &vm_.content(), decision);
        });
    vm_.message_ = r.changed ? QStringLiteral("Attunement changed") : QString::fromStdString(r.note);
    if (r.changed && !r.overruled.empty()) vm_.message_ += QStringLiteral(". Overruled: the attunement limit.");
    if (!r.changed && !r.blockedBy.empty())
        vm_.offerOverrule(r.blockedBy,
                          [this, itemId, instanceId] { toggleAttunementWith(itemId, instanceId, true); });   // offered, not done: the person decides
    vm_.refresh();
}

void CharacterBag::addItem(const QString& itemId) {
    if (!vm_.document_) return;
    const ContentPermission permission = vm_.campaignPermission("item", itemId.toStdString());   // shown, never refused (decision 8)
    const SheetResult r = vm_.stepResult<SheetResult>("Item added", "inventory", {}, false, [&](CharacterDocument& working) {
        return grimoire::addItem(working, vm_.ids_, itemId.toStdString(), &vm_.content());
    });
    vm_.message_ = r.changed ? QStringLiteral("Added %1.").arg(itemLabel(vm_.content().find(itemId.toStdString()), itemId)) : QString::fromStdString(r.note);
    if (r.changed) vm_.noteNotAllowed(permission, itemLabel(vm_.content().find(itemId.toStdString()), itemId));
    vm_.refresh();
}

void CharacterBag::skipEquipment(const QString& choiceId) {
    if (!vm_.document_) return;
    const std::string id = choiceId.toStdString();
    const ChoiceResult r = vm_.stepResult<ChoiceResult>("Equipment choice given up", "features", {"dnd5e.choice_resolution"}, false,
                                                        [&](CharacterDocument& working) { return skipEquipmentChoice(working, id, vm_.content()); });
    vm_.message_ = r.done ? QString() : QString::fromStdString(r.note);
    vm_.refresh();
}

void CharacterBag::reopenEquipment(const QString& choiceId) {
    if (!vm_.document_) return;
    const std::string id = choiceId.toStdString();
    const ChoiceResult r = vm_.stepResult<ChoiceResult>("Equipment choice taken back", "features", {"dnd5e.choice_resolution"}, false,
                                                        [&](CharacterDocument& working) { return reopenEquipmentChoice(working, id, vm_.content()); });
    vm_.message_ = r.done ? QString() : QString::fromStdString(r.note);
    vm_.refresh();
}

void CharacterBag::skipRemainingEquipmentChoices() {
    if (!vm_.document_) return;
    const ChoiceResult r = vm_.stepResult<ChoiceResult>("Remaining equipment given up", "features", {"dnd5e.choice_resolution"}, false,
                                                        [&](CharacterDocument& working) { return skipRemainingEquipment(working, vm_.content()); });
    vm_.message_ = r.done ? QString() : QString::fromStdString(r.note);
    vm_.refresh();
}

void CharacterBag::addAdditionalEquipment(const QString& itemId) {
    if (!vm_.document_) return;
    const SheetResult r = vm_.stepResult<SheetResult>("Extra item added", "inventory", {}, false, [&](CharacterDocument& working) {
        return grimoire::addAdditionalItem(working, vm_.ids_, itemId.toStdString(), &vm_.content());
    });
    vm_.message_ = r.changed ? QStringLiteral("Added %1").arg(itemLabel(vm_.content().find(itemId.toStdString()), itemId)) : QString::fromStdString(r.note);
    vm_.refresh();
}

void CharacterBag::removeAdditionalEquipment(const QString& instanceId) {
    if (!vm_.document_) return;
    const SheetResult r = vm_.stepResult<SheetResult>("Extra item taken back", "inventory", {}, false, [&](CharacterDocument& working) {
        return grimoire::removeAdditionalItem(working, instanceId.toStdString(), &vm_.content());
    });
    vm_.message_ = r.changed ? QString() : QString::fromStdString(r.note);
    vm_.refresh();
}

QVariantList CharacterBag::additionalEquipment() const {
    QVariantList out;
    if (!vm_.document_) return out;
    for (const auto& extra : additionalItems(vm_.document_->entity())) {
        const QString itemId = QString::fromStdString(extra.itemId);
        out.push_back(QVariantMap{
            {"instanceId", QString::fromStdString(extra.instanceId)}, {"itemId", itemId}, {"name", itemLabel(vm_.content().find(extra.itemId), itemId)}});
    }
    return out;
}

QString CharacterBag::createSimpleItem(const QString& name, const QString& properties, const QString& description) {
    const QString trimmed = name.trimmed();
    if (trimmed.isEmpty()) return QString();
    HomebrewStore* library = ContentService::instance().library();
    if (!library) return QString();
    const auto nowMs = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
    const OrderedJson item = simpleCustomItem(trimmed.toStdString(), properties.toStdString(), description.toStdString(), nowMs);
    library->save("item", item);
    ContentService::instance().reloadHomebrew();
    return QString::fromStdString(textMember(item, "id"));
}

QVariantMap CharacterBag::itemForCustomizing(const QString& itemId) const {
    const OrderedJson* item = vm_.content().find(itemId.toStdString());
    if (!item) return QVariantMap{{"found", false}};
    const ItemEdits start = itemEditsOf(*item);
    QVariantList effects;
    for (const auto& e : editableEffects(*item)) {
        effects << QVariantMap{{"key", QString::fromStdString(e.key)},
                               {"label", QString::fromStdString(e.label)},
                               {"operation", QString::fromStdString(e.operation)},
                               {"value", e.value}};
    }
    // the modes: [{id, name, changes: [{ability, operation, value, minimum (an add's, or "")}]}]
    QVariantList modes;
    for (const auto& m : start.modes) {
        QVariantList changes;
        for (const auto& [ability, c] : m.abilities)
            changes << QVariantMap{{"ability", QString::fromStdString(ability)},
                                   {"operation", QString::fromStdString(c.operation)},
                                   {"value", c.value},
                                   {"minimum", c.minimum ? QVariant(*c.minimum) : QVariant(QString())}};
        modes << QVariantMap{{"id", QString::fromStdString(m.id)}, {"name", QString::fromStdString(m.name)}, {"changes", changes}};
    }
    return QVariantMap{{"found", true},
                       {"name", QString::fromStdString(start.name)},
                       {"description", QString::fromStdString(start.description)},
                       {"effects", effects},
                       {"usesMaximum", start.usesMaximum},
                       {"usesRecharge", QString::fromStdString(start.usesRecharge)},
                       {"usesEditable", usesEditable(*item)},
                       {"modes", modes}};
}

QVariantMap CharacterBag::itemChoiceOptions(const QString& instanceId) const {
    QVariantMap out{{"bases", QVariantList()}, {"weapons", QVariantList()}, {"ammoKinds", QVariantList()}, {"bonuses", QVariantList()},
                    {"baseArmor", QString()},  {"baseWeapon", QString()},   {"ammoKind", QString()},       {"magicBonus", 0}};
    if (!vm_.document_) return out;
    const OrderedJson& inv = vm_.document_->entity()["inventory"];
    for (const char* list : {"equipped", "carried"}) {
        if (!inv.contains(list) || !inv[list].is_array()) continue;
        for (const auto& i : inv[list]) {
            if (textMember(i, "id") != instanceId.toStdString()) continue;
            const OrderedJson* def = vm_.content().find(textMember(i, "itemId"));
            if (!def) return out;
            QVariantList bases, weapons, ammoKinds, bonuses;
            auto capitalised = [](const std::string& text) {
                QString label = QString::fromStdString(text);
                if (!label.isEmpty()) label[0] = label[0].toUpper();
                return label;
            };
            const dnd5e::Vocabulary vocabulary = dnd5e::dnd5eVocabulary(vm_.content());   // a pack's armor types too
            for (const auto& b : baseArmorChoices(*def, &vocabulary)) bases << QVariantMap{{"id", QString::fromStdString(b)}, {"label", capitalised(b)}};
            for (const auto& w : baseWeaponChoices(*def, &vm_.content(), textMember(vm_.document_->entity(), "rulesetId"))) {
                const OrderedJson* weapon = vm_.content().find(w);
                weapons << QVariantMap{{"id", QString::fromStdString(w)},
                                       {"label", weapon ? QString::fromStdString(textMember(*weapon, "name")) : capitalised(w)}};
            }
            for (const auto& k : ammunitionKindChoices(*def)) ammoKinds << QVariantMap{{"id", QString::fromStdString(k)}, {"label", capitalised(k)}};
            for (int b : bonusChoices(*def)) bonuses << QVariantMap{{"id", b}, {"label", QStringLiteral("+%1").arg(b)}};
            out["bases"] = bases;
            out["weapons"] = weapons;
            out["ammoKinds"] = ammoKinds;
            out["bonuses"] = bonuses;
            out["baseArmor"] = QString::fromStdString(textMember(i, "baseArmor"));
            out["baseWeapon"] = QString::fromStdString(textMember(i, "baseWeapon"));
            out["ammoKind"] = QString::fromStdString(textMember(i, "ammoKind"));
            out["magicBonus"] = i.contains("magicBonus") && i["magicBonus"].is_number_integer() ? i["magicBonus"].get<int>() : 0;
            return out;
        }
    }
    return out;
}

QString CharacterBag::setItemChoices(const QString& instanceId, const QVariantMap& values) {
    if (!vm_.document_) return QStringLiteral("No character is open.");
    const SheetResult result = vm_.stepResult<SheetResult>("Item base and bonus", "inventory", {"dnd5e.equipment"}, true, [&](CharacterDocument& working) {
        ItemChoices choices;
        choices.baseArmor = values.value("baseArmor").toString().toStdString();
        choices.baseWeapon = values.value("baseWeapon").toString().toStdString();
        choices.ammoKind = values.value("ammoKind").toString().toStdString();
        if (const int bonus = values.value("magicBonus").toInt(); bonus > 0) choices.magicBonus = bonus;
        return grimoire::setItemChoices(working, vm_.ids_, instanceId.toStdString(), choices, &vm_.content());
    });
    vm_.refresh();
    return result.changed ? QString() : QString::fromStdString(result.note);
}

QString CharacterBag::customizeItem(const QString& instanceId, const QVariantMap& values) {
    if (!vm_.document_) return QStringLiteral("No character is open.");
    if (vm_.drafting_) return QStringLiteral("Finish making the character first.");
    if (vm_.rules_->freeEditLocked()) return kHandEditLocked;   // changing what an item does is a change by hand, which a table can lock
    // which item this copy is
    std::string itemId;
    const OrderedJson& inv = vm_.document_->entity()["inventory"];
    for (const char* list : {"equipped", "carried"}) {
        if (!inv.contains(list) || !inv[list].is_array()) continue;
        for (const auto& i : inv[list]) {
            if (textMember(i, "id") == instanceId.toStdString()) itemId = textMember(i, "itemId");
        }
    }
    const OrderedJson* held = itemId.empty() ? nullptr : vm_.content().find(itemId);
    if (!held) return QStringLiteral("That item is not on this character, or is not in the library any more.");
    const OrderedJson oldDef = *held;   // the library is reloaded below, which can move what `held` points at

    ItemEdits edits = itemEditsOf(oldDef);
    edits.name = values.value("name", QString::fromStdString(edits.name)).toString().toStdString();
    edits.description = values.value("description", QString::fromStdString(edits.description)).toString().toStdString();
    const QVariantMap typed = values.value("effects").toMap();
    for (auto it = typed.cbegin(); it != typed.cend(); ++it) {
        // a number is kept to what a sheet can hold: a very large one would overflow the scores it is added to
        if (edits.effects.count(it.key().toStdString())) edits.effects[it.key().toStdString()] = std::max(-999.0, std::min(999.0, it.value().toDouble()));
    }
    edits.usesMaximum = std::max(0, std::min(999, values.value("usesMaximum", edits.usesMaximum).toInt()));
    // the modes as the form left them (absent: unchanged); a number is kept to what a sheet can hold, as above
    if (values.contains("modes")) {
        edits.modes = modesFromForm(values.value("modes").toList());
    }
    const std::string recharge = values.value("usesRecharge", QString::fromStdString(edits.usesRecharge)).toString().toStdString();
    if (recharge == "short_rest" || recharge == "long_rest" || recharge == "dawn" || recharge == "never") edits.usesRecharge = recharge;
    if (!hasEdits(oldDef, edits)) return QStringLiteral("Nothing was changed.");

    HomebrewStore* library = ContentService::instance().library();
    if (!library) return QStringLiteral("Homebrew cannot be saved on this computer.");
    // a copy of a copy is made from the original's id, so ids do not grow with every edit
    std::string base = itemId;
    const size_t mark = base.find("__custom_");
    if (mark != std::string::npos) base.resize(mark);
    const auto nowMs = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
    std::string stamp;
    for (uint64_t v = static_cast<uint64_t>(nowMs); v > 0; v /= 36) stamp.insert(stamp.begin(), "0123456789abcdefghijklmnopqrstuvwxyz"[v % 36]);
    const std::string newId = base + "__custom_" + stamp;
    // what the campaigns this character is in say of the person's own content (their package policy): told, never refused (decision 8)
    const ContentPermission permission = vm_.campaignPermission("item", newId);
    const OrderedJson copy = customizedCopy(oldDef, edits, newId);
    try {
        library->save("item", copy);
    } catch (const std::exception& e) {
        return QStringLiteral("The item could not be saved: %1").arg(e.what());
    }
    ContentService::instance().reloadHomebrew();
    vm_.resolution_ =
        ContentService::instance().resolveFor(vm_.document_->entity(), vm_.revisions());   // so that the copy is found by this character's own catalog

    const SheetResult r = vm_.stepResult<SheetResult>("Customized " + edits.name, "inventory", {"dnd5e.equipment"}, true, [&](CharacterDocument& working) {
        return grimoire::swapItem(working, instanceId.toStdString(), copy, &oldDef, &vm_.content());
    });
    if (!r.changed) {
        library->remove("item", newId);   // nothing was swapped in: the copy is not left behind
        ContentService::instance().reloadHomebrew();
        vm_.refresh();
        return r.note.empty() ? QStringLiteral("The item could not be changed.") : QString::fromStdString(r.note);
    }
    vm_.message_ = QStringLiteral("Customized %1.").arg(QString::fromStdString(textMember(copy, "name")));
    vm_.noteNotAllowed(permission, QString::fromStdString(textMember(copy, "name")));
    vm_.refresh();
    return QString();
}

void CharacterBag::infusionStep(const char* label, const std::function<SheetResult(CharacterDocument&, const ItemCatalog*)>& change) {
    if (!vm_.document_) return;
    const SheetResult r =
        vm_.stepResult<SheetResult>(label, "inventory", {"dnd5e.equipment"}, true, [&](CharacterDocument& working) { return change(working, &vm_.content()); });
    vm_.message_ = QString::fromStdString(r.note);
    vm_.refresh();
}

void CharacterBag::learnInfusion(const QString& infusionId) {
    infusionStep("Infusion learned",
                 [&](CharacterDocument& c, const ItemCatalog* items) { return grimoire::learnInfusion(c, infusionId.toStdString(), items); });
}

void CharacterBag::forgetInfusion(const QString& infusionId) {
    infusionStep("Infusion forgotten",
                 [&](CharacterDocument& c, const ItemCatalog* items) { return grimoire::forgetInfusion(c, infusionId.toStdString(), items); });
}

void CharacterBag::swapInfusion(const QString& infusionId, const QString& otherId) {
    infusionStep("Infusion swapped", [&](CharacterDocument& c, const ItemCatalog* items) {
        return grimoire::swapInfusion(c, infusionId.toStdString(), otherId.toStdString(), items);
    });
}

QStringList CharacterBag::fittingItems(const QString& itemType) const {
    const dnd5e::Vocabulary vocabulary = dnd5e::dnd5eVocabulary(vm_.content());
    QStringList out;
    for (const QVariant& v : inventory_) {
        const QVariantMap row = v.toMap();
        if (infusionFits(itemType.toStdString(), vm_.content().find(row["itemId"].toString().toStdString()), &vocabulary)) out << row["instanceId"].toString();
    }
    return out;
}

void CharacterBag::infuseItem(const QString& instanceId, const QString& infusionId, const QString& damageType) {
    infusionStep("Item infused", [&](CharacterDocument& c, const ItemCatalog* items) {
        return grimoire::infuseItem(c, instanceId.toStdString(), infusionId.toStdString(), damageType.toStdString(), items);
    });
}

void CharacterBag::takeInfusionOff(const QString& instanceId) {
    infusionStep("Infusion taken off",
                 [&](CharacterDocument& c, const ItemCatalog* items) { return grimoire::takeInfusionOff(c, instanceId.toStdString(), items); });
}

void CharacterBag::removeItem(const QString& itemId, const QString& instanceId) {
    if (!vm_.document_) return;
    const SheetResult r = vm_.stepResult<SheetResult>("Item removed", "inventory", {}, false, [&](CharacterDocument& working) {
        return grimoire::removeItem(working, itemId.toStdString(), instanceId.toStdString(), &vm_.content());
    });
    vm_.message_ = r.changed ? QStringLiteral("Removed %1").arg(itemLabel(vm_.content().find(itemId.toStdString()), itemId)) : QString::fromStdString(r.note);
    vm_.refresh();
}

void CharacterBag::changeQuantity(const QString& itemId, int delta, const QString& instanceId) {
    if (!vm_.document_) return;
    const SheetResult r = vm_.stepResult<SheetResult>("Quantity changed", "inventory", {}, false, [&](CharacterDocument& working) {
        return adjustQuantity(working, itemId.toStdString(), delta, instanceId.toStdString(), &vm_.content());
    });
    vm_.message_ = r.changed ? QString() : QString::fromStdString(r.note);
    vm_.refresh();
}

void CharacterBag::setCoin(const QString& kind, int amount) {
    if (!vm_.document_) return;
    Coins coins;
    const OrderedJson& inv = vm_.document_->entity()["inventory"];
    auto current = [&](const char* k) { return intMember(memberOrNull(inv, "currency"), k); };
    coins.pp = current("pp");
    coins.gp = current("gp");
    coins.ep = current("ep");
    coins.sp = current("sp");
    coins.cp = current("cp");
    const int value = std::max(0, amount);
    if (kind == QStringLiteral("pp")) coins.pp = value;
    else if (kind == QStringLiteral("gp")) coins.gp = value;
    else if (kind == QStringLiteral("ep")) coins.ep = value;
    else if (kind == QStringLiteral("sp")) coins.sp = value;
    else if (kind == QStringLiteral("cp")) coins.cp = value;
    else return;
    vm_.step(
        "Coins changed", "inventory", {},
        [&](CharacterDocument& working) {
            grimoire::setCurrency(working, coins, &vm_.content());
            return grimoire::state::OperationResult{true, std::string()};
        },
        false);
    vm_.message_.clear();
    vm_.refresh();
}

void CharacterBag::saveLoadout(const QString& name) {
    if (!vm_.document_ || name.trimmed().isEmpty()) return;
    vm_.step("Loadout saved", "inventory", {}, [&](CharacterDocument& working) {
        captureLoadout(working, vm_.ids_, name.trimmed().toStdString());
        return grimoire::state::OperationResult{true, std::string()};
    });
    vm_.message_ = QStringLiteral("Saved \"%1\".").arg(name.trimmed());
    vm_.refresh();
}

QVariantList CharacterBag::loadouts() const {
    QVariantList out;
    if (!vm_.document_) return out;
    const OrderedJson& entity = vm_.document_->entity();
    if (!entity.contains("loadouts") || !entity["loadouts"].is_array()) return out;
    for (const auto& l : entity["loadouts"]) {
        QVariantMap row;
        row["id"] = QString::fromStdString(textMember(l, "id"));
        row["name"] = QString::fromStdString(textMember(l, "name"));
        row["itemCount"] =
            l.contains("equippedItemInstanceIds") && l["equippedItemInstanceIds"].is_array() ? static_cast<int>(l["equippedItemInstanceIds"].size()) : 0;
        row["spellCount"] = l.contains("preparedSpellIds") && l["preparedSpellIds"].is_array() ? static_cast<int>(l["preparedSpellIds"].size()) : 0;
        row["createdAt"] = QDateTime::fromMSecsSinceEpoch(longMember(l, "createdAt")).toString(QStringLiteral("yyyy-MM-dd HH:mm"));
        out.push_back(row);
    }
    return out;
}

void CharacterBag::applyLoadout(const QString& loadoutId) {
    if (!vm_.document_) return;
    const SheetResult r = vm_.stepResult<SheetResult>("Loadout applied", "inventory", {"dnd5e.equipment"}, true, [&](CharacterDocument& working) {
        return grimoire::applyLoadout(working, vm_.ids_, loadoutId.toStdString(), &vm_.content());
    });
    vm_.message_ = QString::fromStdString(r.note);
    vm_.refresh();
}

void CharacterBag::deleteLoadout(const QString& loadoutId) {
    if (!vm_.document_) return;
    bool deleted = false;
    vm_.step("Loadout deleted", "inventory", {}, [&](CharacterDocument& working) {
        deleted = grimoire::deleteLoadout(working, loadoutId.toStdString());
        return grimoire::state::OperationResult{deleted, std::string()};
    });
    vm_.message_ = deleted ? QStringLiteral("Loadout deleted.") : QStringLiteral("That loadout no longer exists.");
    vm_.refresh();
}

QVariantList CharacterBag::previewEquip(const QString& itemId, const QString& instanceId) const {
    if (!vm_.document_) return {};
    const std::string id = itemId.toStdString(), inst = instanceId.toStdString();
    grimoire::CountingIds previewIds;   // the preview's copy is thrown away: its ids are never kept
    const SimulationResult result =
        simulate(*vm_.document_, &vm_.content(), [&](CharacterDocument& doc) { equipItem(doc, previewIds, id, inst, &vm_.content()); });
    return toVariantRows(buildEquipmentPreviewRows(result, &vm_.content()));
}

QVariantList CharacterBag::previewUnequip(const QString& itemId, const QString& instanceId) const {
    if (!vm_.document_) return {};
    const std::string id = itemId.toStdString(), inst = instanceId.toStdString();
    const SimulationResult result = simulate(*vm_.document_, &vm_.content(), [&](CharacterDocument& doc) { unequipItem(doc, id, inst, &vm_.content()); });
    return toVariantRows(buildEquipmentPreviewRows(result, &vm_.content()));
}

QVariantList CharacterBag::findItems(const QString& query) const {
    QVariantList out;
    if (!vm_.document_) return out;
    const std::string ruleset =
        textMember(vm_.document_->entity(), "rulesetId").empty() ? std::string("dnd5e-2014") : textMember(vm_.document_->entity(), "rulesetId");
    const QString needle = query.trimmed().toLower();
    const dnd5e::Vocabulary vocabulary = dnd5e::dnd5eVocabulary(vm_.content());   // a pack's weapon types too
    for (const OrderedJson* item : vm_.content().itemsFor(ruleset)) {
        const std::string id = textMember(*item, "id");
        const QString name = item->contains("name") && (*item)["name"].is_string() ? QString::fromStdString((*item)["name"].get<std::string>()) : prettify(id);
        if (!needle.isEmpty() && !name.toLower().contains(needle)) continue;
        const ItemEntry entry = itemEntryOf(*item);
        QString kind = QStringLiteral("Gear");
        if (isShield(entry)) kind = QStringLiteral("Shield");
        else if (armorWeightOf(entry, &vocabulary) != ArmorWeight::None) kind = QStringLiteral("Armor");
        else if (isWeapon(entry, &vocabulary)) kind = QStringLiteral("Weapon");
        QVariantMap row;
        row["id"] = QString::fromStdString(id);
        row["name"] = name;
        row["kind"] = kind;
        row["cost"] = QString::fromStdString(textMember(*item, "cost"));
        out.push_back(row);
    }
    return out;
}

QVariantList CharacterBag::findItemsMatching(const QString& category, const QString& weaponClass, const QString& weaponRange, const QString& query) const {
    QVariantList out;
    if (!vm_.document_) return out;
    const std::string ruleset =
        textMember(vm_.document_->entity(), "rulesetId").empty() ? std::string("dnd5e-2014") : textMember(vm_.document_->entity(), "rulesetId");
    const ItemConstraint constraint{category.toStdString(), weaponClass.toStdString(), weaponRange.toStdString()};
    const QString needle = query.trimmed().toLower();
    for (const OrderedJson* item : vm_.content().itemsMatching(ruleset, constraint)) {
        const std::string id = textMember(*item, "id");
        const QString name = item->contains("name") && (*item)["name"].is_string() ? QString::fromStdString((*item)["name"].get<std::string>()) : prettify(id);
        if (!needle.isEmpty() && !name.toLower().contains(needle)) continue;
        QVariantMap row;
        row["id"] = QString::fromStdString(id);
        row["name"] = name;
        row["cost"] = QString::fromStdString(textMember(*item, "cost"));
        out.push_back(row);
    }
    return out;
}

namespace {

QVariantMap infusionRow(const KnownInfusion& k) {
    return {{"id", QString::fromStdString(k.id)},
            {"name", QString::fromStdString(k.name)},
            {"description", QString::fromStdString(k.description)},
            {"level", k.minLevel},
            {"itemType", QString::fromStdString(k.itemType)},
            {"homebrew", k.homebrew},
            {"applied", k.applied},
            {"asksDamageType", k.asksDamageType}};
}

QVariantMap describeInfusions(const OrderedJson& entity, const ItemCatalog& catalog) {
    const int capacity = infusionCapacity(entity, &catalog), level = infusionLevel(entity, &catalog);
    QVariantList known, learnable;
    for (const KnownInfusion& k : knownInfusions(entity, &catalog)) {
        QVariantMap row = infusionRow(k);
        row["instanceId"] = QString::fromStdString(k.instanceId);
        row["place"] = k.itemId.empty() ? QString() : itemLabel(catalog.find(k.itemId), QString::fromStdString(k.itemId));
        row["ready"] = k.minLevel <= level;
        known.push_back(row);
    }
    for (const KnownInfusion& k : learnableInfusions(entity, catalog)) learnable.push_back(infusionRow(k));
    bool choosing = false;
    for (const auto& c : arrayOrEmpty(entity, "choices"))
        choosing = choosing || (!truthyMember(c, "resolved") && textMember(objectOrEmpty(c, "definition"), "kind") == "infusion");
    return {{"shown", !known.isEmpty() || capacity > 0},
            {"infused", infusedItemCount(entity)},
            {"capacity", capacity},
            {"limit", infusionLimit(entity)},
            {"choosing", choosing},
            {"known", known},
            {"learnable", learnable}};
}

} // namespace

// the bag and the coin
void CharacterBag::refresh(const OrderedJson& entity) {
    inventory_.clear();
    auto nameOf = [&](const std::string& itemId, const OrderedJson* def) {
        return def && def->contains("name") && (*def)["name"].is_string() ? QString::fromStdString((*def)["name"].get<std::string>()) : prettify(itemId);
    };
    const OrderedJson& inv = entity["inventory"];
    const dnd5e::Vocabulary vocabulary = dnd5e::dnd5eVocabulary(vm_.content());   // a pack's weapon types too
    for (const char* side : {"equipped", "carried"}) {
        if (!inv.is_object() || !inv.contains(side) || !inv[side].is_array()) continue;
        for (const auto& inst : inv[side]) {
            const std::string itemId = textMember(inst, "itemId");
            const OrderedJson* def = vm_.content().find(itemId);
            QString kind = QStringLiteral("Gear");
            bool needsAttunement = flagMember(inst, "requiresAttunement", false);
            if (def) {
                const ItemEntry entry = itemEntryOf(*def);
                if (isShield(entry)) kind = QStringLiteral("Shield");
                else if (armorWeightOf(entry, &vocabulary) != ArmorWeight::None) kind = QStringLiteral("Armor");
                else if (isWeapon(entry, &vocabulary)) kind = QStringLiteral("Weapon");
                needsAttunement = needsAttunement || itemRequiresAttunement(*def);
            }
            QVariantMap row;
            row["instanceId"] = QString::fromStdString(textMember(inst, "id"));
            row["itemId"] = QString::fromStdString(itemId);
            row["name"] = nameOf(itemId, def);
            row["pinnedUnavailable"] = std::any_of(vm_.resolution_.issues.begin(), vm_.resolution_.issues.end(), [&](const auto& i) {
                return i.kind != grimoire::ResolutionIssueKind::NotPinned && i.key == "item:" + itemId;
            });
            row["kind"] = kind;
            row["quantity"] = intMember(inst, "quantity", 1);
            row["worn"] = std::string(side) == "equipped";
            row["attuned"] = flagMember(inst, "attuned", false);
            row["needsAttunement"] = needsAttunement;
            // a homebrew item may carry a picture (a data: URI); the packs' items never do
            const std::string infusedWith = textMember(inst, "infusedWith");
            const OrderedJson* infusion = infusedWith.empty() ? nullptr : vm_.content().findInfusion(infusedWith);
            row["infusion"] = QString::fromStdString(infusion ? textMember(*infusion, "name", infusedWith) : infusedWith);
            row["imageUri"] = def ? pictureIn(*def, "imageUri") : QString();
            row["stackable"] = kind == QStringLiteral("Gear") && !needsAttunement && !(def && def->contains("features") && !(*def)["features"].empty());
            row["modes"] = def ? modeSwitchesOf(arrayOrEmpty(*def, "features"), entity, textMember(inst, "id")) : QVariantList();
            inventory_.push_back(row);
        }
    }
    attunedCount_ = countAttuned(entity);
    attunementLimit_ = attunementCap(entity, &vm_.content());

    infusions_ = describeInfusions(entity, vm_.content());

    coins_.clear();
    for (const char* kind : {"pp", "gp", "ep", "sp", "cp"}) {
        coins_[kind] = intMember(memberOrNull(inv, "currency"), kind);
    }
}
