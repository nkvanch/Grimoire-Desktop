// CharacterViewModel, what happens at the table: hit points, rests, conditions, cards, companions, summons, marks, gifts, exploration.
#include "ui/CharacterViewModelParts.h"
#include "core/io/JsonMembers.h"

using namespace grimoire;

QVariantMap CharacterViewModel::explorationOf(const OrderedJson& entity, const OrderedJson& derived) const {
    auto words = [](const OrderedJson& list) {
        QStringList out;
        if (list.is_array())
            for (const auto& v : list)
                if (v.is_string()) out << prettify(v.get<std::string>());
        return out;
    };
    auto list = [](const std::vector<std::string>& v) {
        QStringList out;
        for (const auto& s : v) out << QString::fromStdString(s);
        return out;
    };
    QVariantMap out;
    QVariantList speeds{QVariantMap{{"type", "walk"}, {"range", derived.value("speed", 0)}}};
    if (derived.contains("movement") && derived["movement"].is_object()) {
        for (const auto& [type, range] : derived["movement"].items())
            speeds << QVariantMap{{"type", QString::fromStdString(type)}, {"range", range.is_number() ? range.get<int>() : 0}};
    }
    out["speeds"] = speeds;
    QVariantList senses;
    if (derived.contains("senses") && derived["senses"].is_array()) {
        for (const auto& s : derived["senses"]) {
            senses << QVariantMap{{"type", QString::fromStdString(textMember(s, "type"))},
                                  {"range", s.value("range", OrderedJson(0)).is_number() ? s["range"].get<int>() : 0},
                                  {"note", s.contains("note") && s["note"].is_string() ? QString::fromStdString(s["note"].get<std::string>()) : QString()}};
        }
    }
    out["senses"] = senses;
    QVariantList manualSenses, manualMovement;
    for (const auto& s : manualSensesOf(entity))
        manualSenses << QVariantMap{{"type", QString::fromStdString(s.type)}, {"range", s.range}, {"note", QString::fromStdString(s.note)}};
    for (const auto& m : manualMovementOf(entity)) manualMovement << QVariantMap{{"type", QString::fromStdString(m.type)}, {"range", m.range}};
    out["manualSenses"] = manualSenses;
    out["manualMovement"] = manualMovement;
    const OrderedJson& prof = entity.value("proficiencies", OrderedJson::object());
    out["languages"] = words(prof.value("languages", OrderedJson::array()));
    out["tools"] = words(prof.value("tools", OrderedJson::array()));
    QVariantList features;
    if (entity.contains("features") && entity["features"].is_array()) {
        for (const auto& f : entity["features"]) {
            const std::string id = textMember(f, "id");
            if (id == "manual_senses" || id == "manual_movement" || !f.value("isActive", true)) continue;
            features << QVariantMap{{"id", QString::fromStdString(id)},
                                    {"name", QString::fromStdString(f.value("name", id))},
                                    {"description", QString::fromStdString(textMember(f, "description"))},
                                    {"starred", truthyMember(f, "explorationTag")}};
        }
    }
    out["features"] = features;
    const ExplorationNotes n = explorationNotesOf(entity);
    out["notes"] = QVariantMap{{"scratch", QString::fromStdString(n.scratch)},
                               {"objectives", list(n.objectives)},
                               {"npcs", list(n.npcs)},
                               {"clues", list(n.clues)},
                               {"locations", list(n.locations)}};
    return out;
}

void CharacterViewModel::setManualSenses(const QVariantList& senses) {
    if (!document_) return;
    std::vector<ManualSense> list;
    for (const QVariant& v : senses) {
        const QVariantMap m = v.toMap();
        if (m.value("type").toString().isEmpty()) continue;
        list.push_back({m.value("type").toString().toStdString(), m.value("range").toInt(), m.value("note").toString().toStdString()});
    }
    step("Senses set by hand", "other", {}, [&](CharacterDocument& working) {
        grimoire::setManualSenses(working, list, &content());
        return grimoire::state::OperationResult{true, ""};
    });
    refresh();
}

void CharacterViewModel::setManualMovement(const QVariantList& moves) {
    if (!document_) return;
    std::vector<ManualMove> list;
    for (const QVariant& v : moves) {
        const QVariantMap m = v.toMap();
        if (m.value("type").toString().isEmpty()) continue;
        list.push_back({m.value("type").toString().toStdString(), m.value("range").toInt()});
    }
    step("Speeds set by hand", "other", {}, [&](CharacterDocument& working) {
        grimoire::setManualMovement(working, list, &content());
        return grimoire::state::OperationResult{true, ""};
    });
    refresh();
}

void CharacterViewModel::setPortrait(const QString& uri) {
    if (!document_) return;
    step(uri.isEmpty() ? "Portrait removed" : "Portrait changed", "other", {}, [&](CharacterDocument& working) {
        const bool done = grimoire::setPortrait(working, uri.toStdString());
        return grimoire::state::OperationResult{done, done ? "" : "That is not a picture."};
    });
    refresh();
}

QString CharacterViewModel::setPortraitFrom(const QUrl& file) {
    const PreparedPicture picture = preparePicture(file.isLocalFile() ? file.toLocalFile() : file.toString());
    if (!picture.ok) return picture.error;
    setPortrait(picture.iconUri);
    return {};
}

void CharacterViewModel::toggleExplorationStar(const QString& featureId) {
    if (!document_) return;
    step("Feature starred for exploration", "other", {}, [&](CharacterDocument& working) {
        const bool done = toggleExplorationTag(working, featureId.toStdString());
        return grimoire::state::OperationResult{done, done ? "" : "That feature is no longer on the sheet."};
    });
    refresh();
}

void CharacterViewModel::setExplorationNotes(const QVariantMap& notes) {
    if (!document_) return;
    auto strings = [&](const char* key) {
        std::vector<std::string> out;
        for (const QString& s : notes.value(key).toStringList()) out.push_back(s.toStdString());
        return out;
    };
    ExplorationNotes n;
    n.scratch = notes.value("scratch").toString().toStdString();
    n.objectives = strings("objectives");
    n.npcs = strings("npcs");
    n.clues = strings("clues");
    n.locations = strings("locations");
    step(
        "Exploration notes edited", "other", {},
        [&](CharacterDocument& working) {
            grimoire::setExplorationNotes(working, n);
            return grimoire::state::OperationResult{true, ""};
        },
        false);
    refresh();
}

void CharacterViewModel::damage(int amount, const QString& damageType) { damageForm(amount, damageType, false); }

void CharacterViewModel::endWildShape() {
    if (!document_) return;
    bool left = false;
    step("End Wild Shape", "combat", {"dnd5e.wild_shape"}, [&](CharacterDocument& working) {
        left = grimoire::endWildShape(working, &content());
        return grimoire::state::OperationResult{left, std::string()};
    });
    if (left) message_ = QStringLiteral("You left the beast form");
    refresh();
}

void CharacterViewModel::summonCompanion() {
    if (!document_) return;
    bool summoned = false;
    step("Companion summoned", "features", {"dnd5e.companion"}, [&](CharacterDocument& working) {
        summoned = grimoire::summonCompanion(working, &content());
        return grimoire::state::OperationResult{summoned, std::string()};
    });
    message_ = summoned ? QStringLiteral("Companion summoned.") : QStringLiteral("There is no companion to summon, or one is already active.");
    refresh();
}

void CharacterViewModel::dismissCompanion() {
    if (!document_) return;
    bool dismissed = false;
    step("Companion dismissed", "features", {"dnd5e.companion"}, [&](CharacterDocument& working) {
        dismissed = grimoire::dismissCompanion(working, &content());
        return grimoire::state::OperationResult{dismissed, std::string()};
    });
    if (dismissed) message_ = QStringLiteral("Companion dismissed.");
    refresh();
}

void CharacterViewModel::endMark(const QString& id) {
    if (!document_) return;
    bool ended = false;
    step("Mark ended", "combat", {"dnd5e.conditions"}, [&](CharacterDocument& working) {
        ended = grimoire::endMark(working, id.toStdString());
        return grimoire::state::OperationResult{ended, std::string()};
    });
    if (ended) message_ = QStringLiteral("Mark ended.");
    refresh();
}

void CharacterViewModel::setMarkTarget(const QString& id, const QString& targetName) {
    if (!document_) return;
    step("Mark target named", "combat", {"dnd5e.conditions"}, [&](CharacterDocument& working) {
        return grimoire::state::OperationResult{grimoire::setMarkTarget(working, id.toStdString(), targetName.toStdString()), std::string()};
    });
    refresh();
}

void CharacterViewModel::addMarkDamage(const QString& id, int amount) {
    if (!document_) return;
    bool added = false;
    step("Damage added to a mark", "combat", {"dnd5e.conditions"}, [&](CharacterDocument& working) {
        added = grimoire::addMarkDamage(working, id.toStdString(), amount);
        return grimoire::state::OperationResult{added, std::string()};
    });
    message_ = added ? QStringLiteral("Damage added.") : QStringLiteral("That mark is not adding up damage.");
    refresh();
}

QVariantList CharacterViewModel::giftReceivers() const {
    QVariantList out;
    if (!store_) return out;
    const std::string self = document_ ? document_->id() : std::string();
    for (const auto& summary : store_->list()) {
        if (summary.id == self) continue;
        out.push_back(QVariantMap{{"id", QString::fromStdString(summary.id)}, {"name", QString::fromStdString(summary.name)}});
    }
    return out;
}

namespace {

std::optional<CharacterDocument> storedDocument(grimoire::CharacterStore* store, const std::string& id) {
    if (!store) return std::nullopt;
    const auto text = store->load(id);
    if (!text) return std::nullopt;
    auto parsed = CharacterDocument::parse(*text);
    if (!parsed.ok()) return std::nullopt;
    return *parsed.document;
}

} // namespace

QString CharacterViewModel::giveResource(const QString& receiverId, const QString& resourceId, int amount) {
    if (!document_ || drafting_) return QStringLiteral("Open a kept character first.");
    std::optional<CharacterDocument> receiver = storedDocument(store_.get(), receiverId.toStdString());
    if (!receiver) return QStringLiteral("That character is not kept here.");
    const std::string receiverBefore = receiver->serialize();
    // tried on copies first, so the receiver is written only for a gift that will be taken from the giver
    {
        CharacterDocument giverCopy = *document_, receiverCopy = *receiver;
        const GiftResult dry = grimoire::giveResource(giverCopy, receiverCopy, resourceId.toStdString(), amount);
        if (!dry.ok) {
            message_ = QString::fromStdString(dry.reason);
            refresh();
            return message_;
        }
        *receiver = receiverCopy;
    }
    try {
        store_->save(receiver->id(), receiver->name(), receiver->level(), receiver->serialize());
    } catch (const std::exception& e) {
        message_ = QStringLiteral("Could not save %1: %2").arg(QString::fromStdString(receiver->name()), e.what());
        refresh();
        return message_;
    }
    auto putBack = [&](const std::string& text) {
        try {
            store_->save(receiver->id(), receiver->name(), receiver->level(), text);
        } catch (const std::exception&) {}
    };
    const CharacterDocument giverBefore = *document_;
    GiftResult gift;
    const auto result = step(
        "Resource given", "features", {},
        [&](CharacterDocument& working) {
            CharacterDocument scratch = *receiver;   // already given on the receiver's side: only the giver changes here
            scratch.entity()["receivedGifts"] = OrderedJson::array();
            gift = grimoire::giveResource(working, scratch, resourceId.toStdString(), amount);
            return grimoire::state::OperationResult{gift.ok, gift.reason};
        },
        false);
    if (!gift.ok || result.refused) {
        // the giver did not change: the receiver is put back as it was
        putBack(receiverBefore);
        message_ = QString::fromStdString(gift.reason.empty() ? std::string("The gift could not be given.") : gift.reason);
        refresh();
        return message_;
    }
    if (persistFailed_) {
        // the giver could not be written: both go back to how they were, in memory and in the store
        const QString why = message_;
        *document_ = giverBefore;
        putBack(receiverBefore);
        message_ = why;
        refresh();
        return message_;
    }
    // a gift changes two characters and is not in the history; an Undo of an earlier step would bring the given uses back, so the history starts here
    clearHistory();
    message_ = QStringLiteral("Given to %1.").arg(QString::fromStdString(receiver->name()));
    emit storedChanged();
    refresh();
    return QString();
}

void CharacterViewModel::transform(const QString& featureId, const QString& formId) {
    if (!document_) return;
    TransformResult made;
    step("Changed shape", "combat", {"dnd5e.wild_shape"}, [&](CharacterDocument& working) {
        made = startTransformation(working, featureId.toStdString(), formId.toStdString(), &content());
        return grimoire::state::OperationResult{made.ok, made.reason};
    });
    message_ = made.ok ? QStringLiteral("Changed shape.") : QString::fromStdString(made.reason);
    refresh();
}

void CharacterViewModel::summon(const QString& featureId) {
    if (!document_) return;
    SummonResult made;
    step("Summoned", "features", {"dnd5e.companion"}, [&](CharacterDocument& working) {
        made = grimoire::summonCreature(working, featureId.toStdString(), &content());
        return grimoire::state::OperationResult{made.ok, made.reason};
    });
    message_ = made.ok ? QStringLiteral("Summoned.") : QString::fromStdString(made.reason);
    refresh();
}

void CharacterViewModel::dismissSummon(const QString& summonId) {
    if (!document_) return;
    bool gone = false;
    step("Summon dismissed", "features", {"dnd5e.companion"}, [&](CharacterDocument& working) {
        gone = grimoire::dismissSummon(working, summonId.toStdString(), &content());
        return grimoire::state::OperationResult{gone, std::string()};
    });
    if (gone) message_ = QStringLiteral("Dismissed.");
    refresh();
}

void CharacterViewModel::damageSummon(const QString& summonId, int amount) {
    if (!document_) return;
    HpChange change;
    step("Summon damaged", "combat", {"dnd5e.companion"}, [&](CharacterDocument& working) {
        change = grimoire::damageSummon(working, summonId.toStdString(), amount, std::string(), &content());
        return grimoire::state::OperationResult{change.changed, change.note};
    });
    if (!change.note.empty()) message_ = QString::fromStdString(change.note);
    refresh();
}

void CharacterViewModel::healSummon(const QString& summonId, int amount) {
    if (!document_) return;
    HpChange change;
    step("Summon healed", "combat", {"dnd5e.companion"}, [&](CharacterDocument& working) {
        change = grimoire::healSummon(working, summonId.toStdString(), amount);
        return grimoire::state::OperationResult{change.changed, change.note};
    });
    if (change.changed) message_ = QString::fromStdString(change.note);
    refresh();
}

QString CharacterViewModel::gainHeroicInspiration() {
    if (!document_) return QString();
    InspirationGain gain;
    step("Heroic Inspiration gained", "features", {}, [&](CharacterDocument& working) {
        gain = grimoire::gainHeroicInspiration(working);
        return grimoire::state::OperationResult{gain.changed, std::string()};
    });
    refresh();
    return gain.overflow ? QStringLiteral("You already have Heroic Inspiration. The extra one is lost unless you give it to a player character who lacks it.")
                         : QString();
}

QString CharacterViewModel::spendHeroicInspiration(const QString& why) {
    if (!document_) return QString();
    bool spent = false;
    step(why == QStringLiteral("give") ? "Heroic Inspiration given away" : "Heroic Inspiration spent", "features", {}, [&](CharacterDocument& working) {
        spent = grimoire::spendHeroicInspiration(working);
        return grimoire::state::OperationResult{spent, std::string()};
    });
    refresh();
    if (!spent) return QString();
    return why == QStringLiteral("give") ? QStringLiteral("Given away to another player character.")
                                         : QStringLiteral("Spent: reroll any die immediately after rolling it, and use the new roll.");
}

void CharacterViewModel::useGift(const QString& giftId) {
    if (!document_) return;
    bool used = false;
    step("Gift used", "features", {}, [&](CharacterDocument& working) {
        used = grimoire::useGift(working, giftId.toStdString());
        return grimoire::state::OperationResult{used, std::string()};
    });
    if (used) message_ = QStringLiteral("Gift used.");
    refresh();
}

QString CharacterViewModel::returnGift(const QString& giftId) {
    if (!document_ || drafting_) return QStringLiteral("Open a kept character first.");
    std::string fromId;
    for (const QVariant& g : receivedGifts_) {
        if (g.toMap().value("id").toString() == giftId) fromId = g.toMap().value("fromId").toString().toStdString();
    }
    std::optional<CharacterDocument> giver = storedDocument(store_.get(), fromId);
    if (!giver) {
        message_ = QStringLiteral("The one who gave it is not kept here any more.");
        refresh();
        return message_;
    }
    const std::string giverBefore = giver->serialize();
    {
        CharacterDocument receiverCopy = *document_, giverCopy = *giver;
        const GiftResult dry = grimoire::returnGift(receiverCopy, giverCopy, giftId.toStdString());
        if (!dry.ok) {
            message_ = QString::fromStdString(dry.reason);
            refresh();
            return message_;
        }
        *giver = giverCopy;
    }
    try {
        store_->save(giver->id(), giver->name(), giver->level(), giver->serialize());
    } catch (const std::exception& e) {
        message_ = QStringLiteral("Could not save %1: %2").arg(QString::fromStdString(giver->name()), e.what());
        refresh();
        return message_;
    }
    auto putBack = [&](const std::string& text) {
        try {
            store_->save(giver->id(), giver->name(), giver->level(), text);
        } catch (const std::exception&) {}
    };
    const CharacterDocument receiverBefore = *document_;
    bool removed = false;
    const auto result = step(
        "Gift given back", "features", {},
        [&](CharacterDocument& working) {
            OrderedJson& gifts = working.entity()["receivedGifts"];
            OrderedJson kept = OrderedJson::array();
            for (const auto& g : gifts) {
                if (textMember(g, "id") == giftId.toStdString()) removed = true;
                else kept.push_back(g);
            }
            if (kept.empty()) working.entity().erase("receivedGifts");
            else working.entity()["receivedGifts"] = kept;
            return grimoire::state::OperationResult{removed, std::string()};
        },
        false);
    if (!removed || result.refused) {
        putBack(giverBefore);
        message_ = QStringLiteral("The gift could not be given back.");
        refresh();
        return message_;
    }
    if (persistFailed_) {
        const QString why = message_;
        *document_ = receiverBefore;
        putBack(giverBefore);
        message_ = why;
        refresh();
        return message_;
    }
    clearHistory();   // as for a gift: the history of this character no longer matches the other's
    message_ = QStringLiteral("Given back to %1.").arg(QString::fromStdString(giver->name()));
    emit storedChanged();
    refresh();
    return QString();
}

void CharacterViewModel::damageCompanion(int amount, const QString& damageType) {
    if (!document_) return;
    HpChange change;
    step("Companion damaged", "combat", {"dnd5e.companion"}, [&](CharacterDocument& working) {
        change = applyCompanionDamage(working, amount, damageType.toStdString(), &content());
        return grimoire::state::OperationResult{change.changed, change.note};
    });
    if (change.changed || !change.note.empty()) message_ = QString::fromStdString(change.note);
    refresh();
}

void CharacterViewModel::healCompanion(int amount) {
    if (!document_) return;
    HpChange change;
    step("Companion healed", "combat", {"dnd5e.companion"}, [&](CharacterDocument& working) {
        change = grimoire::healCompanion(working, amount);
        return grimoire::state::OperationResult{change.changed, change.note};
    });
    if (change.changed) message_ = QString::fromStdString(change.note);
    refresh();
}

void CharacterViewModel::setWeaponMasteryPicks(const QStringList& ids) {
    if (!document_) return;
    std::vector<std::string> picks;
    for (const auto& id : ids) picks.push_back(id.toStdString());
    step("Weapon mastery changed", "features", {"dnd5e.weapon_mastery"}, [&](CharacterDocument& working) {
        grimoire::setWeaponMasteryPicks(working, picks, &content());
        return grimoire::state::OperationResult{true, std::string()};
    });
    refresh();
}

void CharacterViewModel::damageForm(int amount, const QString& damageType, bool nonmagical) {
    if (!document_) return;
    const std::string type = damageType.trimmed().toLower().toStdString();
    const bool deathSavesPersist = effectiveRules().deathSavesPersist;
    // in a beast form the damage goes to the form first
    const OrderedJson& state = document_->entity()["wildShapeState"];
    if (state.is_object() && state.value("active", false)) {
        HpChange change;
        step("Damage", "combat", {"dnd5e.wild_shape_damage"}, [&](CharacterDocument& working) {
            change = applyWildShapeDamage(working, amount, type, nonmagical, &content(), deathSavesPersist,
                                          damageReductionFirst(working.entity(), "dnd5e.wild_shape_damage"));
            return grimoire::state::OperationResult{true, std::string()};
        });
        message_ = QString::fromStdString(change.note.empty() ? "No damage" : change.note);
        refresh();
        return;
    }
    HpChange change;
    step("Damage", "combat", {"dnd5e.apply_damage", "dnd5e.damage_modifiers"}, [&](CharacterDocument& working) {
        change = applyDamage(working, amount, type, &content(), deathSavesPersist, damageReductionFirst(working.entity(), "dnd5e.apply_damage"));
        if (change.changed) reconcileEntity(working, &content());
        return grimoire::state::OperationResult{true, std::string()};
    });
    message_ = QString::fromStdString(change.note.empty() ? "No damage" : change.note);
    // a character who is concentrating is reminded of the check, as the phone app prompts for it
    const OrderedJson& entity = document_->entity();
    if (change.changed && change.applied > 0 && entity.contains("spellcasting") && entity["spellcasting"].is_object() &&
        entity["spellcasting"].contains("concentrating") && !entity["spellcasting"]["concentrating"].is_null()) {
        message_ += QStringLiteral(". Concentration: Constitution save, DC %1").arg(std::max(10, change.applied / 2));
    }
    refresh();
}

void CharacterViewModel::heal(int amount) {
    if (!document_) return;
    // healing has no effect on a beast form's hit points
    const OrderedJson& state = document_->entity()["wildShapeState"];
    if (state.is_object() && state.value("active", false)) {
        message_ = QStringLiteral("Healing does not restore a beast form's hit points. Leave the form to heal yourself.");
        refresh();
        return;
    }
    const bool deathSavesPersist = effectiveRules().deathSavesPersist;
    HpChange change;
    step("Healing", "combat", {"dnd5e.apply_healing"}, [&](CharacterDocument& working) {
        change = applyHealing(working, amount, deathSavesPersist);
        if (change.changed) reconcileEntity(working, &content());
        return grimoire::state::OperationResult{true, std::string()};
    });
    message_ = QString::fromStdString(change.note.empty() ? "Nothing to heal" : change.note);
    refresh();
}

void CharacterViewModel::addTempHp(int amount) {
    if (!document_) return;
    HpChange change;
    step("Temporary HP", "combat", {"dnd5e.temp_hp"}, [&](CharacterDocument& working) {
        change = applyTempHp(working, amount);
        if (change.changed) reconcileEntity(working, &content());
        return grimoire::state::OperationResult{true, std::string()};
    });
    message_ = QString::fromStdString(change.note);
    refresh();
}

void CharacterViewModel::setCustomResource(const QString& resourceId, int value) {
    if (!document_) return;
    if (!document_->entity()["resources"].contains("custom") || !document_->entity()["resources"]["custom"].is_array()) return;
    const std::string id = resourceId.toStdString();
    QString text;
    step("Resource adjusted", "other", {}, [&](CharacterDocument& working) {
        for (auto& r : working.entity()["resources"]["custom"]) {
            if (textMember(r, "id") != id) continue;
            const int clamped = std::clamp(value, 0, r.value("maximum", 0));
            r["current"] = clamped;
            text = QStringLiteral("%1 set to %2.").arg(QString::fromStdString(r.value("name", id)), QString::number(clamped));
            reconcileEntity(working, &content());
            return grimoire::state::OperationResult{true, std::string()};
        }
        return grimoire::state::OperationResult{false, std::string()};
    });
    message_ = text.isEmpty() ? QStringLiteral("That resource is not on this character.") : text;
    refresh();
}

void CharacterViewModel::shortRest() {
    if (!document_) return;
    step("Short rest", "rest", {"dnd5e.short_rest"}, [&](CharacterDocument& working) {
        takeRest(working, RestKind::Short, &content());
        return grimoire::state::OperationResult{true, std::string()};
    });
    message_ = QStringLiteral("Short rest taken (%1). Spend hit dice to heal.").arg(shortRestLength_);
    refresh();
}

void CharacterViewModel::longRest(const QVariantList& allocation) {
    if (!document_) return;
    std::optional<std::vector<HitDiceRecovery>> choice;
    if (!allocation.isEmpty()) {
        choice = std::vector<HitDiceRecovery>{};
        for (const QVariant& v : allocation) {
            const QVariantMap m = v.toMap();
            choice->push_back({m.value("dieSize").toInt(), m.value("recover").toInt()});
        }
    }
    const bool restoreAllHitDice = effectiveRules().fullHitDiceOnLongRest;
    RestResult result;
    step("Long rest", "rest", {"dnd5e.long_rest"}, [&](CharacterDocument& working) {
        result = takeRest(working, RestKind::Long, &content(), choice, restoreAllHitDice);
        return grimoire::state::OperationResult{!result.refused, result.note};
    });
    message_ = result.refused ? QString::fromStdString(result.note)
                              : QStringLiteral("Long rest taken (%1): hit points, slots, resources and hit dice restored.").arg(longRestLength_);
    refresh();
}

void CharacterViewModel::spendHitDie(int dieSize, int roll) { spendHitDieWith(dieSize, roll, false); }

void CharacterViewModel::spendHitDieWith(int dieSize, int roll, bool overrule) {
    if (!document_) return;
    std::optional<int> size;
    if (dieSize > 0) size = dieSize;
    if (roll <= 0) {
        // roll it in the app: faces of the pool after any hit-die-tier effect
        const int faces = hitDieFaces(*document_, size, &content());
        roll = std::uniform_int_distribution<int>(1, std::max(1, faces))(rng_);
    }
    mechanics::OverruleSet decision;
    if (overrule) decision.add(restriction::kNoHitDice);
    HpChange change;
    step(overrule ? "Hit die spent (overruled)" : "Hit die spent", "rest", {"dnd5e.short_rest"}, [&](CharacterDocument& working) {
        change = grimoire::spendHitDie(working, roll, size, &content(), decision,
                                       operationRevisionAtLeast(working.entity(), "dnd5e.short_rest", kHitDieOwnConRevision));
        return grimoire::state::OperationResult{change.changed, change.note};
    });
    message_ = QString::fromStdString(change.note.empty() ? "Nothing to spend" : change.note);
    if (change.changed && !change.overruled.empty()) message_ += QStringLiteral(". Overruled: no hit dice were left.");
    if (!change.changed && !change.blockedBy.empty()) offerOverrule(change.blockedBy, [this, dieSize, roll] { spendHitDieWith(dieSize, roll, true); });
    refresh();
}

void CharacterViewModel::useCard(const QString& featureId, const QString& sourceId, const QString& optionId, const QString& payKind, const QString& payTier,
                                 const QString& contextKey, const QStringList& overruled, bool ritual) {
    if (!document_) return;
    CardUse use;
    use.featureId = featureId.toStdString();
    use.sourceId = sourceId.toStdString();
    if (!optionId.isEmpty()) use.optionId = optionId.toStdString();
    if (!payTier.isEmpty()) {
        use.payment = SlotOption{payKind == QStringLiteral("pact") ? SlotOption::Kind::Pact : SlotOption::Kind::Normal, payTier.toStdString()};
    }
    if (!contextKey.isEmpty()) use.contextKey = contextKey.toStdString();
    for (const QString& id : overruled) use.overrule.add(id.toStdString());
    use.ritual = ritual;
    use.deathSavesPersist = effectiveRules().deathSavesPersist;
    // the step's name as both apps write it: "Used <card>", ": <option>" when one was picked, " (overruled)" when something was
    QString used = featureId;
    for (const QVariant& row : actionCards_ + spellCards_) {
        const QVariantMap card = row.toMap();
        if (card.value("featureId").toString() != featureId || card.value("sourceId").toString() != sourceId) continue;
        used = card.value("name", featureId).toString();
        for (const QVariant& o : card.value("options").toList())
            if (o.toMap().value("id").toString() == optionId) used += QStringLiteral(": ") + o.toMap().value("label").toString();
        break;
    }
    CardUseResult result;
    step("Used " + used.toStdString() + (use.overrule.empty() ? "" : " (overruled)"), "other", {}, [&](CharacterDocument& working) {
        result = useActionCard(working, use, &content());
        return grimoire::state::OperationResult{result.used, result.note};
    });
    message_ = QString::fromStdString(result.note);
    if (result.used && !result.overruled.empty()) {
        QStringList reasons;
        for (const auto& r : result.overruled) reasons << QString::fromStdString(r.reason);
        message_ += (message_.isEmpty() ? QString() : QStringLiteral(" ")) + QStringLiteral("Overruled: %1").arg(reasons.join(QStringLiteral(" ")));
    }
    if (!result.used && !result.blockedBy.empty()) {   // refused for a reason the person may go past (a form chosen while in one): offered, with all that stood
        QStringList ids = overruled;
        for (const auto& b : result.blockedBy) {
            if (!ids.contains(QString::fromStdString(b.id))) ids << QString::fromStdString(b.id);
        }
        offerOverrule(result.blockedBy, [this, featureId, sourceId, optionId, payKind, payTier, contextKey, ids, ritual] {
            useCard(featureId, sourceId, optionId, payKind, payTier, contextKey, ids, ritual);
        });
    }
    refresh();
}

void CharacterViewModel::stopConcentrating() {
    if (!document_) return;
    bool stopped = false;
    step(
        "Stopped concentrating", "spells", {},
        [&](CharacterDocument& working) {
            stopped = endConcentration(working, &content());
            return grimoire::state::OperationResult{stopped, std::string()};
        },
        false);
    if (stopped) message_ = QStringLiteral("You stopped concentrating");
    refresh();
}

QVariantMap CharacterViewModel::applyRequestedChanges(const QVariantList& changes) {
    QVariantMap out;
    out["ok"] = false;
    if (!document_) {
        out["error"] = QStringLiteral("No character is open to apply this to.");
        return out;
    }
    OrderedJson json;
    try {
        json = OrderedJson::parse(QJsonDocument::fromVariant(changes).toJson(QJsonDocument::Compact).toStdString());
    } catch (const std::exception&) {
        out["error"] = QStringLiteral("That change could not be understood.");
        return out;
    }
    step("Change accepted from the DM", "other", {}, [&](CharacterDocument& working) {
        grimoire::applyRequestedChanges(working, json, &content());
        return grimoire::state::OperationResult{true, std::string()};
    });
    refresh();
    out["ok"] = true;
    return out;
}

void CharacterViewModel::newDay() {
    if (!document_) return;
    RestResult result;
    step("New day", "rest", {"dnd5e.dawn_recharge"}, [&](CharacterDocument& working) {
        result = takeDawn(working, rng_, &content());
        return grimoire::state::OperationResult{result.changed, result.note};
    });
    message_ = result.changed ? QStringLiteral("A new day begins: dawn resources are renewed") : QStringLiteral("No resource recharges at dawn");
    refresh();
}

QVariantList CharacterViewModel::previewShortRest() const {
    if (!document_) return {};
    const SimulationResult result = simulate(*document_, &content(), [&](CharacterDocument& doc) { takeRest(doc, RestKind::Short, &content()); });
    return toVariantRows(buildRestPreviewRows(result));
}

QVariantList CharacterViewModel::previewLongRest(const QVariantList& allocation) const {
    if (!document_) return {};
    std::optional<std::vector<HitDiceRecovery>> choice;
    if (!allocation.isEmpty()) {
        choice = std::vector<HitDiceRecovery>{};
        for (const QVariant& v : allocation) {
            const QVariantMap m = v.toMap();
            choice->push_back({m.value("dieSize").toInt(), m.value("recover").toInt()});
        }
    }
    const bool restoreAllHitDice = effectiveRules().fullHitDiceOnLongRest;
    const SimulationResult result =
        simulate(*document_, &content(), [&](CharacterDocument& doc) { takeRest(doc, RestKind::Long, &content(), choice, restoreAllHitDice); });
    return toVariantRows(buildRestPreviewRows(result));
}

QString CharacterViewModel::setMode(const QString& key, const QString& modeId) {
    if (!document_) return QStringLiteral("No character is open.");
    const std::string k = key.toStdString(), mode = modeId.toStdString();
    // the feature the key names: `instanceId/featureId` for an owned item's, else the character's own
    auto featureOf = [&](const OrderedJson& entity) -> OrderedJson {
        const auto slash = k.find('/');
        if (slash == std::string::npos) {
            for (const auto& f : entity.value("features", OrderedJson::array()))
                if (textMember(f, "id") == k) return f;
            return nullptr;
        }
        const std::string inst = k.substr(0, slash), featureId = k.substr(slash + 1);
        for (const char* side : {"equipped", "carried"})
            for (const auto& it : entity["inventory"].value(side, OrderedJson::array())) {
                if (textMember(it, "id") != inst) continue;
                if (const OrderedJson* def = content().find(textMember(it, "itemId")))
                    for (const auto& f : def->value("features", OrderedJson::array()))
                        if (textMember(f, "id") == featureId) return f;
            }
        return nullptr;
    };
    const OrderedJson feature = featureOf(document_->entity());
    if (!feature.is_object()) return QStringLiteral("That feature is not on this character.");
    QString label = modeId;
    for (const auto& m : feature.value("modes", OrderedJson::array()))
        if (textMember(m, "id") == mode) label = QString::fromStdString(m.value("name", mode));
    const auto result = step("Mode: " + label.toStdString(), "features", {}, [&](CharacterDocument& working) {
        if (!grimoire::setFeatureMode(working.entity(), feature, k, mode)) return grimoire::state::OperationResult{false, std::string()};
        reconcileEntity(working, &content());
        return grimoire::state::OperationResult{true, std::string()};
    });
    if (!result.committed) return QStringLiteral("%1 is already in force.").arg(label);
    message_ = QStringLiteral("%1: %2").arg(QString::fromStdString(textMember(feature, "name")), label);
    refresh();
    return {};
}

void CharacterViewModel::addCondition(const QString& conditionId, int rounds) {
    if (!document_) return;
    std::optional<ConditionDuration> duration;
    if (rounds > 0) duration = ConditionDuration{"rounds", rounds};
    const SheetResult r = stepResult<SheetResult>("Condition added", "combat", {"dnd5e.conditions"}, true, [&](CharacterDocument& working) {
        return grimoire::applyCondition(working, conditionId.toStdString(), duration, &content());
    });
    message_ = r.changed ? QStringLiteral("%1 applied").arg(prettify(conditionId.toStdString())) : QString::fromStdString(r.note);
    refresh();
}

void CharacterViewModel::removeCondition(const QString& conditionId) {
    if (!document_) return;
    const SheetResult r = stepResult<SheetResult>("Condition removed", "combat", {"dnd5e.conditions"}, true, [&](CharacterDocument& working) {
        return grimoire::removeCondition(working, conditionId.toStdString(), &content());
    });
    message_ = r.changed ? QStringLiteral("%1 removed").arg(prettify(conditionId.toStdString())) : QString();
    refresh();
}

void CharacterViewModel::lowerExhaustion() {
    if (!document_) return;
    const SheetResult r = stepResult<SheetResult>("Exhaustion reduced", "combat", {"dnd5e.conditions"}, true,
                                                  [&](CharacterDocument& working) { return grimoire::reduceExhaustion(working, &content()); });
    message_ = r.changed ? QStringLiteral("One level of exhaustion removed") : QStringLiteral("No exhaustion to remove");
    refresh();
}

void CharacterViewModel::endTurn() {
    if (!document_) return;
    grimoire::RestResult recharge;
    step("Turn ended", "combat", {"dnd5e.dawn_recharge"}, [&](CharacterDocument& working) {
        grimoire::tickDurations(working, &content());
        recharge = grimoire::tickTurnRecharge(working, rng_, &content());
        grimoire::resetTurnEconomy(working.entity());
        return grimoire::state::OperationResult{true, std::string()};
    });
    message_ = recharge.changed ? QStringLiteral("Turn ended: timed conditions count down, ") + QString::fromStdString(recharge.note)
                                : QStringLiteral("Turn ended: timed conditions count down");
    refresh();
}

void CharacterViewModel::deathSave(bool success) {
    if (!document_) return;
    const SheetResult r = stepResult<SheetResult>("Death save", "combat", {"dnd5e.death_saves"}, true,
                                                  [&](CharacterDocument& working) { return recordDeathSave(working, success, &content()); });
    message_ = r.changed ? (success ? QStringLiteral("Death save succeeded") : QStringLiteral("Death save failed")) : QString::fromStdString(r.note);
    refresh();
}

void CharacterViewModel::setDeathSaves(int successes, int failures) {
    if (!document_) return;
    step("Death saves set", "combat", {"dnd5e.death_saves"}, [&](CharacterDocument& working) {
        grimoire::setDeathSaves(working, std::clamp(successes, 0, 3), std::clamp(failures, 0, 3), &content());
        return grimoire::state::OperationResult{true, std::string()};
    });
    message_.clear();
    refresh();
}

void CharacterViewModel::rollSkill(const QString& skillId) {
    if (!document_) return;
    for (const QVariant& v : skills_) {
        const QVariantMap row = v.toMap();
        if (row.value("id").toString() != skillId) continue;
        std::uniform_int_distribution<int> d20(1, 20);
        const int first = d20(rng_);
        const QString state = row.value("state").toString();
        const int bonus = row.value("bonus").toString().toInt();
        int kept = first;
        QString dice = QString::number(first);
        if (state != QStringLiteral("straight")) {
            const int second = d20(rng_);
            kept = state == QStringLiteral("advantage") ? std::max(first, second) : std::min(first, second);
            dice = QStringLiteral("%1, %2 (%3)").arg(first).arg(second).arg(state);
        }
        message_ =
            QStringLiteral("%1 check: %2 %3 %4 = %5").arg(row.value("name").toString(), dice, bonus >= 0 ? "+" : "-").arg(std::abs(bonus)).arg(kept + bonus);
        emit changed();
        return;
    }
}
