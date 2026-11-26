// CharacterViewModel, items: equipping, attunement, the bag, coins, loadouts, customizing, and the equipment choices of creation.
#include "ui/CharacterViewModelParts.h"
#include "core/io/JsonMembers.h"

using namespace grimoire;

void CharacterViewModel::resolveEquipmentChoice(const QString& choiceId, const QString& optionId, const QStringList& itemSelections) {
    if (!document_) return;
    const ChoiceResult result = stepResult<ChoiceResult>("Equipment chosen", "inventory", {"dnd5e.choice_resolution"}, false, [&](CharacterDocument& working) {
        return grimoire::resolveEquipmentChoice(working, ids_, choiceId.toStdString(), optionId.toStdString(), toStdList(itemSelections), content());
    });
    message_ = result.done ? QStringLiteral("Choice made.") : QString::fromStdString(result.note);
    refresh();
}

void CharacterViewModel::equip(const QString& itemId, const QString& instanceId) {
    if (!document_) return;
    const SheetResult r = stepResult<SheetResult>(
        "Equipped " + itemLabel(content().find(itemId.toStdString()), itemId).toStdString(), "inventory", {"dnd5e.equipment"}, true,
        [&](CharacterDocument& working) { return equipItem(working, ids_, itemId.toStdString(), instanceId.toStdString(), &content()); });
    // on success the note says what the new armor or shield took off ("Taken off: Chain mail."); empty when it took nothing off
    const QString equipped = QStringLiteral("Equipped %1").arg(itemLabel(content().find(itemId.toStdString()), itemId));
    message_ = !r.changed ? QString::fromStdString(r.note) : r.note.empty() ? equipped : equipped + QStringLiteral(". ") + QString::fromStdString(r.note);
    refresh();
}

void CharacterViewModel::unequip(const QString& itemId, const QString& instanceId) {
    if (!document_) return;
    const SheetResult r =
        stepResult<SheetResult>("Put away " + itemLabel(content().find(itemId.toStdString()), itemId).toStdString(), "inventory", {"dnd5e.equipment"}, true,
                                [&](CharacterDocument& working) { return unequipItem(working, itemId.toStdString(), instanceId.toStdString(), &content()); });
    message_ = r.changed ? QStringLiteral("Put away %1").arg(itemLabel(content().find(itemId.toStdString()), itemId)) : QString::fromStdString(r.note);
    refresh();
}

void CharacterViewModel::toggleAttunement(const QString& itemId, const QString& instanceId) { toggleAttunementWith(itemId, instanceId, false); }

void CharacterViewModel::toggleAttunementWith(const QString& itemId, const QString& instanceId, bool overrule) {
    if (!document_) return;
    mechanics::OverruleSet decision;
    if (overrule) decision.add(restriction::kAttunementFull);
    const SheetResult r = stepResult<SheetResult>(
        overrule ? "Attunement changed (overruled)" : "Attunement changed", "inventory", {"dnd5e.equipment"}, true,
        [&](CharacterDocument& working) { return grimoire::toggleAttunement(working, itemId.toStdString(), instanceId.toStdString(), &content(), decision); });
    message_ = r.changed ? QStringLiteral("Attunement changed") : QString::fromStdString(r.note);
    if (r.changed && !r.overruled.empty()) message_ += QStringLiteral(". Overruled: the attunement limit.");
    if (!r.changed && !r.blockedBy.empty())
        offerOverrule(r.blockedBy, [this, itemId, instanceId] { toggleAttunementWith(itemId, instanceId, true); });   // offered, not done: the person decides
    refresh();
}

void CharacterViewModel::addItem(const QString& itemId) {
    if (!document_) return;
    const ContentPermission permission = campaignPermission("item", itemId.toStdString());   // shown, never refused (decision 8)
    const SheetResult r = stepResult<SheetResult>(
        "Item added", "inventory", {}, false, [&](CharacterDocument& working) { return grimoire::addItem(working, ids_, itemId.toStdString(), &content()); });
    message_ = r.changed ? QStringLiteral("Added %1.").arg(itemLabel(content().find(itemId.toStdString()), itemId)) : QString::fromStdString(r.note);
    if (r.changed) noteNotAllowed(permission, itemLabel(content().find(itemId.toStdString()), itemId));
    refresh();
}

void CharacterViewModel::skipEquipment(const QString& choiceId) {
    if (!document_) return;
    const std::string id = choiceId.toStdString();
    const ChoiceResult r = stepResult<ChoiceResult>("Equipment choice given up", "features", {"dnd5e.choice_resolution"}, false,
                                                    [&](CharacterDocument& working) { return skipEquipmentChoice(working, id, content()); });
    message_ = r.done ? QString() : QString::fromStdString(r.note);
    refresh();
}

void CharacterViewModel::reopenEquipment(const QString& choiceId) {
    if (!document_) return;
    const std::string id = choiceId.toStdString();
    const ChoiceResult r = stepResult<ChoiceResult>("Equipment choice taken back", "features", {"dnd5e.choice_resolution"}, false,
                                                    [&](CharacterDocument& working) { return reopenEquipmentChoice(working, id, content()); });
    message_ = r.done ? QString() : QString::fromStdString(r.note);
    refresh();
}

void CharacterViewModel::skipRemainingEquipmentChoices() {
    if (!document_) return;
    const ChoiceResult r = stepResult<ChoiceResult>("Remaining equipment given up", "features", {"dnd5e.choice_resolution"}, false,
                                                    [&](CharacterDocument& working) { return skipRemainingEquipment(working, content()); });
    message_ = r.done ? QString() : QString::fromStdString(r.note);
    refresh();
}

void CharacterViewModel::addAdditionalEquipment(const QString& itemId) {
    if (!document_) return;
    const SheetResult r = stepResult<SheetResult>("Extra item added", "inventory", {}, false, [&](CharacterDocument& working) {
        return grimoire::addAdditionalItem(working, ids_, itemId.toStdString(), &content());
    });
    message_ = r.changed ? QStringLiteral("Added %1").arg(itemLabel(content().find(itemId.toStdString()), itemId)) : QString::fromStdString(r.note);
    refresh();
}

void CharacterViewModel::removeAdditionalEquipment(const QString& instanceId) {
    if (!document_) return;
    const SheetResult r = stepResult<SheetResult>("Extra item taken back", "inventory", {}, false, [&](CharacterDocument& working) {
        return grimoire::removeAdditionalItem(working, instanceId.toStdString(), &content());
    });
    message_ = r.changed ? QString() : QString::fromStdString(r.note);
    refresh();
}

QVariantList CharacterViewModel::additionalEquipment() const {
    QVariantList out;
    if (!document_) return out;
    for (const auto& extra : additionalItems(document_->entity())) {
        const QString itemId = QString::fromStdString(extra.itemId);
        out.push_back(QVariantMap{
            {"instanceId", QString::fromStdString(extra.instanceId)}, {"itemId", itemId}, {"name", itemLabel(content().find(extra.itemId), itemId)}});
    }
    return out;
}

QString CharacterViewModel::createSimpleItem(const QString& name, const QString& properties, const QString& description) {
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

QVariantMap CharacterViewModel::itemForCustomizing(const QString& itemId) const {
    const OrderedJson* item = content().find(itemId.toStdString());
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

QVariantMap CharacterViewModel::itemChoiceOptions(const QString& instanceId) const {
    QVariantMap out{{"bases", QVariantList()}, {"weapons", QVariantList()}, {"ammoKinds", QVariantList()}, {"bonuses", QVariantList()},
                    {"baseArmor", QString()},  {"baseWeapon", QString()},   {"ammoKind", QString()},       {"magicBonus", 0}};
    if (!document_) return out;
    const OrderedJson& inv = document_->entity()["inventory"];
    for (const char* list : {"equipped", "carried"}) {
        if (!inv.contains(list) || !inv[list].is_array()) continue;
        for (const auto& i : inv[list]) {
            if (textMember(i, "id") != instanceId.toStdString()) continue;
            const OrderedJson* def = content().find(textMember(i, "itemId"));
            if (!def) return out;
            QVariantList bases, weapons, ammoKinds, bonuses;
            auto capitalised = [](const std::string& text) {
                QString label = QString::fromStdString(text);
                if (!label.isEmpty()) label[0] = label[0].toUpper();
                return label;
            };
            for (const auto& b : baseArmorChoices(*def)) bases << QVariantMap{{"id", QString::fromStdString(b)}, {"label", capitalised(b)}};
            for (const auto& w : baseWeaponChoices(*def, &content(), textMember(document_->entity(), "rulesetId"))) {
                const OrderedJson* weapon = content().find(w);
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

QString CharacterViewModel::setItemChoices(const QString& instanceId, const QVariantMap& values) {
    if (!document_) return QStringLiteral("No character is open.");
    const SheetResult result = stepResult<SheetResult>("Item base and bonus", "inventory", {"dnd5e.equipment"}, true, [&](CharacterDocument& working) {
        ItemChoices choices;
        choices.baseArmor = values.value("baseArmor").toString().toStdString();
        choices.baseWeapon = values.value("baseWeapon").toString().toStdString();
        choices.ammoKind = values.value("ammoKind").toString().toStdString();
        if (const int bonus = values.value("magicBonus").toInt(); bonus > 0) choices.magicBonus = bonus;
        return grimoire::setItemChoices(working, ids_, instanceId.toStdString(), choices, &content());
    });
    refresh();
    return result.changed ? QString() : QString::fromStdString(result.note);
}

QString CharacterViewModel::customizeItem(const QString& instanceId, const QVariantMap& values) {
    if (!document_) return QStringLiteral("No character is open.");
    if (drafting_) return QStringLiteral("Finish making the character first.");
    if (freeEditLocked_) return kHandEditLocked;   // changing what an item does is a change by hand, which a table can lock
    // which item this copy is
    std::string itemId;
    const OrderedJson& inv = document_->entity()["inventory"];
    for (const char* list : {"equipped", "carried"}) {
        if (!inv.contains(list) || !inv[list].is_array()) continue;
        for (const auto& i : inv[list]) {
            if (textMember(i, "id") == instanceId.toStdString()) itemId = textMember(i, "itemId");
        }
    }
    const OrderedJson* held = itemId.empty() ? nullptr : content().find(itemId);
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
    const ContentPermission permission = campaignPermission("item", newId);
    const OrderedJson copy = customizedCopy(oldDef, edits, newId);
    try {
        library->save("item", copy);
    } catch (const std::exception& e) {
        return QStringLiteral("The item could not be saved: %1").arg(e.what());
    }
    ContentService::instance().reloadHomebrew();
    resolution_ = ContentService::instance().resolveFor(document_->entity(), revisions());   // so that the copy is found by this character's own catalog

    const SheetResult r = stepResult<SheetResult>("Customized " + edits.name, "inventory", {"dnd5e.equipment"}, true, [&](CharacterDocument& working) {
        return grimoire::swapItem(working, instanceId.toStdString(), copy, &oldDef, &content());
    });
    if (!r.changed) {
        library->remove("item", newId);   // nothing was swapped in: the copy is not left behind
        ContentService::instance().reloadHomebrew();
        refresh();
        return r.note.empty() ? QStringLiteral("The item could not be changed.") : QString::fromStdString(r.note);
    }
    message_ = QStringLiteral("Customized %1.").arg(QString::fromStdString(textMember(copy, "name")));
    noteNotAllowed(permission, QString::fromStdString(textMember(copy, "name")));
    refresh();
    return QString();
}

void CharacterViewModel::removeItem(const QString& itemId, const QString& instanceId) {
    if (!document_) return;
    const SheetResult r = stepResult<SheetResult>("Item removed", "inventory", {}, false, [&](CharacterDocument& working) {
        return grimoire::removeItem(working, itemId.toStdString(), instanceId.toStdString(), &content());
    });
    message_ = r.changed ? QStringLiteral("Removed %1").arg(itemLabel(content().find(itemId.toStdString()), itemId)) : QString::fromStdString(r.note);
    refresh();
}

void CharacterViewModel::changeQuantity(const QString& itemId, int delta, const QString& instanceId) {
    if (!document_) return;
    const SheetResult r = stepResult<SheetResult>("Quantity changed", "inventory", {}, false, [&](CharacterDocument& working) {
        return adjustQuantity(working, itemId.toStdString(), delta, instanceId.toStdString(), &content());
    });
    message_ = r.changed ? QString() : QString::fromStdString(r.note);
    refresh();
}

void CharacterViewModel::setCoin(const QString& kind, int amount) {
    if (!document_) return;
    Coins coins;
    const OrderedJson& inv = document_->entity()["inventory"];
    auto current = [&](const char* k) { return inv.is_object() && inv.contains("currency") && inv["currency"].is_object() ? inv["currency"].value(k, 0) : 0; };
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
    step(
        "Coins changed", "inventory", {},
        [&](CharacterDocument& working) {
            grimoire::setCurrency(working, coins, &content());
            return grimoire::state::OperationResult{true, std::string()};
        },
        false);
    message_.clear();
    refresh();
}

void CharacterViewModel::saveLoadout(const QString& name) {
    if (!document_ || name.trimmed().isEmpty()) return;
    step("Loadout saved", "inventory", {}, [&](CharacterDocument& working) {
        captureLoadout(working, ids_, name.trimmed().toStdString());
        return grimoire::state::OperationResult{true, std::string()};
    });
    message_ = QStringLiteral("Saved \"%1\".").arg(name.trimmed());
    refresh();
}

QVariantList CharacterViewModel::loadouts() const {
    QVariantList out;
    if (!document_) return out;
    const OrderedJson& entity = document_->entity();
    if (!entity.contains("loadouts") || !entity["loadouts"].is_array()) return out;
    for (const auto& l : entity["loadouts"]) {
        QVariantMap row;
        row["id"] = QString::fromStdString(textMember(l, "id"));
        row["name"] = QString::fromStdString(textMember(l, "name"));
        row["itemCount"] =
            l.contains("equippedItemInstanceIds") && l["equippedItemInstanceIds"].is_array() ? static_cast<int>(l["equippedItemInstanceIds"].size()) : 0;
        row["spellCount"] = l.contains("preparedSpellIds") && l["preparedSpellIds"].is_array() ? static_cast<int>(l["preparedSpellIds"].size()) : 0;
        row["createdAt"] = QDateTime::fromMSecsSinceEpoch(l.value("createdAt", 0LL)).toString(QStringLiteral("yyyy-MM-dd HH:mm"));
        out.push_back(row);
    }
    return out;
}

void CharacterViewModel::applyLoadout(const QString& loadoutId) {
    if (!document_) return;
    const SheetResult r = stepResult<SheetResult>("Loadout applied", "inventory", {"dnd5e.equipment"}, true, [&](CharacterDocument& working) {
        return grimoire::applyLoadout(working, ids_, loadoutId.toStdString(), &content());
    });
    message_ = QString::fromStdString(r.note);
    refresh();
}

void CharacterViewModel::deleteLoadout(const QString& loadoutId) {
    if (!document_) return;
    bool deleted = false;
    step("Loadout deleted", "inventory", {}, [&](CharacterDocument& working) {
        deleted = grimoire::deleteLoadout(working, loadoutId.toStdString());
        return grimoire::state::OperationResult{deleted, std::string()};
    });
    message_ = deleted ? QStringLiteral("Loadout deleted.") : QStringLiteral("That loadout no longer exists.");
    refresh();
}

QVariantList CharacterViewModel::previewEquip(const QString& itemId, const QString& instanceId) const {
    if (!document_) return {};
    const std::string id = itemId.toStdString(), inst = instanceId.toStdString();
    grimoire::CountingIds previewIds;   // the preview's copy is thrown away: its ids are never kept
    const SimulationResult result = simulate(*document_, &content(), [&](CharacterDocument& doc) { equipItem(doc, previewIds, id, inst, &content()); });
    return toVariantRows(buildEquipmentPreviewRows(result, &content()));
}

QVariantList CharacterViewModel::previewUnequip(const QString& itemId, const QString& instanceId) const {
    if (!document_) return {};
    const std::string id = itemId.toStdString(), inst = instanceId.toStdString();
    const SimulationResult result = simulate(*document_, &content(), [&](CharacterDocument& doc) { unequipItem(doc, id, inst, &content()); });
    return toVariantRows(buildEquipmentPreviewRows(result, &content()));
}

QVariantList CharacterViewModel::findItems(const QString& query) const {
    QVariantList out;
    if (!document_) return out;
    const std::string ruleset = textMember(document_->entity(), "rulesetId").empty() ? std::string("dnd5e-2014") : textMember(document_->entity(), "rulesetId");
    const QString needle = query.trimmed().toLower();
    for (const OrderedJson* item : content().itemsFor(ruleset)) {
        const std::string id = item->value("id", std::string());
        const QString name = item->contains("name") && (*item)["name"].is_string() ? QString::fromStdString((*item)["name"].get<std::string>()) : prettify(id);
        if (!needle.isEmpty() && !name.toLower().contains(needle)) continue;
        const ItemEntry entry = itemEntryOf(*item);
        QString kind = QStringLiteral("Gear");
        if (isShield(entry)) kind = QStringLiteral("Shield");
        else if (armorWeightOf(entry) != ArmorWeight::None) kind = QStringLiteral("Armor");
        else if (isWeapon(entry)) kind = QStringLiteral("Weapon");
        QVariantMap row;
        row["id"] = QString::fromStdString(id);
        row["name"] = name;
        row["kind"] = kind;
        row["cost"] = QString::fromStdString(item->value("cost", std::string()));
        out.push_back(row);
        if (out.size() >= 60) break;
    }
    return out;
}

QVariantList CharacterViewModel::findItemsMatching(const QString& category, const QString& weaponClass, const QString& weaponRange,
                                                   const QString& query) const {
    QVariantList out;
    if (!document_) return out;
    const std::string ruleset = textMember(document_->entity(), "rulesetId").empty() ? std::string("dnd5e-2014") : textMember(document_->entity(), "rulesetId");
    const ItemConstraint constraint{category.toStdString(), weaponClass.toStdString(), weaponRange.toStdString()};
    const QString needle = query.trimmed().toLower();
    for (const OrderedJson* item : content().itemsMatching(ruleset, constraint)) {
        const std::string id = item->value("id", std::string());
        const QString name = item->contains("name") && (*item)["name"].is_string() ? QString::fromStdString((*item)["name"].get<std::string>()) : prettify(id);
        if (!needle.isEmpty() && !name.toLower().contains(needle)) continue;
        QVariantMap row;
        row["id"] = QString::fromStdString(id);
        row["name"] = name;
        row["cost"] = QString::fromStdString(item->value("cost", std::string()));
        out.push_back(row);
        if (out.size() >= 60) break;
    }
    return out;
}
