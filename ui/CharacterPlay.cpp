// What happens to the open character at the table (CharacterPlay.h): hit points, rests, cards, conditions, companions, summons, marks, gifts.
#include "ui/CharacterPlay.h"
#include "ui/CharacterViewModelParts.h"
#include "core/io/JsonMembers.h"
#include "core/io/JsonParse.h"

using namespace grimoire;

CharacterPlay::CharacterPlay(CharacterViewModel& vm) : QObject(&vm), vm_(vm) { connect(&vm, &CharacterViewModel::changed, this, &CharacterPlay::changed); }

void CharacterPlay::damage(int amount, const QString& damageType) { damageForm(amount, damageType, false); }

void CharacterPlay::endWildShape() {
    if (!vm_.document_) return;
    bool left = false;
    vm_.step("End Wild Shape", "combat", {"dnd5e.wild_shape"}, [&](CharacterDocument& working) {
        left = grimoire::endWildShape(working, &vm_.content());
        return grimoire::state::OperationResult{left, std::string()};
    });
    if (left) vm_.message_ = QStringLiteral("You left the beast form");
    vm_.refresh();
}

void CharacterPlay::summonCompanion() {
    if (!vm_.document_) return;
    bool summoned = false;
    vm_.step("Companion summoned", "features", {"dnd5e.companion"}, [&](CharacterDocument& working) {
        summoned = grimoire::summonCompanion(working, &vm_.content());
        return grimoire::state::OperationResult{summoned, std::string()};
    });
    vm_.message_ = summoned ? QStringLiteral("Companion summoned.") : QStringLiteral("There is no companion to summon, or one is already active.");
    vm_.refresh();
}

void CharacterPlay::dismissCompanion() {
    if (!vm_.document_) return;
    bool dismissed = false;
    vm_.step("Companion dismissed", "features", {"dnd5e.companion"}, [&](CharacterDocument& working) {
        dismissed = grimoire::dismissCompanion(working, &vm_.content());
        return grimoire::state::OperationResult{dismissed, std::string()};
    });
    if (dismissed) vm_.message_ = QStringLiteral("Companion dismissed.");
    vm_.refresh();
}

void CharacterPlay::endMark(const QString& id) {
    if (!vm_.document_) return;
    bool ended = false;
    vm_.step("Mark ended", "combat", {"dnd5e.conditions"}, [&](CharacterDocument& working) {
        ended = grimoire::endMark(working, id.toStdString());
        return grimoire::state::OperationResult{ended, std::string()};
    });
    if (ended) vm_.message_ = QStringLiteral("Mark ended.");
    vm_.refresh();
}

void CharacterPlay::setMarkTarget(const QString& id, const QString& targetName) {
    if (!vm_.document_) return;
    vm_.step("Mark target named", "combat", {"dnd5e.conditions"}, [&](CharacterDocument& working) {
        return grimoire::state::OperationResult{grimoire::setMarkTarget(working, id.toStdString(), targetName.toStdString()), std::string()};
    });
    vm_.refresh();
}

void CharacterPlay::addMarkDamage(const QString& id, int amount) {
    if (!vm_.document_) return;
    bool added = false;
    vm_.step("Damage added to a mark", "combat", {"dnd5e.conditions"}, [&](CharacterDocument& working) {
        added = grimoire::addMarkDamage(working, id.toStdString(), amount);
        return grimoire::state::OperationResult{added, std::string()};
    });
    vm_.message_ = added ? QStringLiteral("Damage added.") : QStringLiteral("That mark is not adding up damage.");
    vm_.refresh();
}

QVariantList CharacterPlay::giftReceivers() const {
    QVariantList out;
    if (!vm_.store_) return out;
    const std::string self = vm_.document_ ? vm_.document_->id() : std::string();
    for (const auto& summary : vm_.store_->list()) {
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

QString CharacterPlay::giveResource(const QString& receiverId, const QString& resourceId, int amount) {
    if (!vm_.document_ || vm_.drafting_) return QStringLiteral("Open a kept character first.");
    std::optional<CharacterDocument> receiver = storedDocument(vm_.store_.get(), receiverId.toStdString());
    if (!receiver) return QStringLiteral("That character is not kept here.");
    const std::string receiverBefore = receiver->serialize();
    // tried on copies first, so the receiver is written only for a gift that will be taken from the giver
    {
        CharacterDocument giverCopy = *vm_.document_, receiverCopy = *receiver;
        const GiftResult dry = grimoire::giveResource(giverCopy, receiverCopy, resourceId.toStdString(), amount);
        if (!dry.ok) {
            vm_.message_ = QString::fromStdString(dry.reason);
            vm_.refresh();
            return vm_.message_;
        }
        *receiver = receiverCopy;
    }
    try {
        vm_.store_->save(receiver->id(), receiver->name(), receiver->level(), receiver->serialize());
    } catch (const std::exception& e) {
        vm_.message_ = QStringLiteral("Could not save %1: %2").arg(QString::fromStdString(receiver->name()), e.what());
        vm_.refresh();
        return vm_.message_;
    }
    auto putBack = [&](const std::string& text) {
        try {
            vm_.store_->save(receiver->id(), receiver->name(), receiver->level(), text);
        } catch (const std::exception&) {}
    };
    const CharacterDocument giverBefore = *vm_.document_;
    GiftResult gift;
    const auto result = vm_.step(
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
        vm_.message_ = QString::fromStdString(gift.reason.empty() ? std::string("The gift could not be given.") : gift.reason);
        vm_.refresh();
        return vm_.message_;
    }
    if (vm_.persistFailed_) {
        // the giver could not be written: both go back to how they were, in memory and in the store
        const QString why = vm_.message_;
        *vm_.document_ = giverBefore;
        putBack(receiverBefore);
        vm_.message_ = why;
        vm_.refresh();
        return vm_.message_;
    }
    // a gift changes two characters and is not in the history; an Undo of an earlier step would bring the given uses back, so the history starts here
    vm_.clearHistory();
    vm_.message_ = QStringLiteral("Given to %1.").arg(QString::fromStdString(receiver->name()));
    emit vm_.kept_->storedChanged();
    emit ContentService::instance().characterChangedElsewhere(QString::fromStdString(receiver -> id()));   // a copy open elsewhere takes the gift
    vm_.refresh();
    return QString();
}

void CharacterPlay::transform(const QString& featureId, const QString& formId) {
    if (!vm_.document_) return;
    TransformResult made;
    vm_.step("Changed shape", "combat", {"dnd5e.wild_shape"}, [&](CharacterDocument& working) {
        made = startTransformation(working, featureId.toStdString(), formId.toStdString(), &vm_.content());
        return grimoire::state::OperationResult{made.ok, made.reason};
    });
    vm_.message_ = made.ok ? QStringLiteral("Changed shape.") : QString::fromStdString(made.reason);
    vm_.refresh();
}

void CharacterPlay::summon(const QString& featureId) {
    if (!vm_.document_) return;
    SummonResult made;
    vm_.step("Summoned", "features", {"dnd5e.companion"}, [&](CharacterDocument& working) {
        made = grimoire::summonCreature(working, featureId.toStdString(), &vm_.content());
        return grimoire::state::OperationResult{made.ok, made.reason};
    });
    vm_.message_ = made.ok ? QStringLiteral("Summoned.") : QString::fromStdString(made.reason);
    vm_.refresh();
}

void CharacterPlay::dismissSummon(const QString& summonId) {
    if (!vm_.document_) return;
    bool gone = false;
    vm_.step("Summon dismissed", "features", {"dnd5e.companion"}, [&](CharacterDocument& working) {
        gone = grimoire::dismissSummon(working, summonId.toStdString(), &vm_.content());
        return grimoire::state::OperationResult{gone, std::string()};
    });
    if (gone) vm_.message_ = QStringLiteral("Dismissed.");
    vm_.refresh();
}

void CharacterPlay::damageSummon(const QString& summonId, int amount) {
    if (!vm_.document_) return;
    HpChange change;
    vm_.step("Summon damaged", "combat", {"dnd5e.companion"}, [&](CharacterDocument& working) {
        change = grimoire::damageSummon(working, summonId.toStdString(), amount, std::string(), &vm_.content());
        return grimoire::state::OperationResult{change.changed, change.note};
    });
    if (!change.note.empty()) vm_.message_ = QString::fromStdString(change.note);
    vm_.refresh();
}

void CharacterPlay::healSummon(const QString& summonId, int amount) {
    if (!vm_.document_) return;
    HpChange change;
    vm_.step("Summon healed", "combat", {"dnd5e.companion"}, [&](CharacterDocument& working) {
        change = grimoire::healSummon(working, summonId.toStdString(), amount);
        return grimoire::state::OperationResult{change.changed, change.note};
    });
    if (change.changed) vm_.message_ = QString::fromStdString(change.note);
    vm_.refresh();
}

QString CharacterPlay::gainHeroicInspiration() {
    if (!vm_.document_) return QString();
    InspirationGain gain;
    vm_.step("Heroic Inspiration gained", "features", {}, [&](CharacterDocument& working) {
        gain = grimoire::gainHeroicInspiration(working);
        return grimoire::state::OperationResult{gain.changed, std::string()};
    });
    vm_.refresh();
    return gain.overflow ? QStringLiteral("You already have Heroic Inspiration. The extra one is lost unless you give it to a player character who lacks it.")
                         : QString();
}

QString CharacterPlay::spendHeroicInspiration(const QString& why) {
    if (!vm_.document_) return QString();
    bool spent = false;
    vm_.step(why == QStringLiteral("give") ? "Heroic Inspiration given away" : "Heroic Inspiration spent", "features", {}, [&](CharacterDocument& working) {
        spent = grimoire::spendHeroicInspiration(working);
        return grimoire::state::OperationResult{spent, std::string()};
    });
    vm_.refresh();
    if (!spent) return QString();
    return why == QStringLiteral("give") ? QStringLiteral("Given away to another player character.")
                                         : QStringLiteral("Spent: reroll any die immediately after rolling it, and use the new roll.");
}

void CharacterPlay::useGift(const QString& giftId) {
    if (!vm_.document_) return;
    bool used = false;
    vm_.step("Gift used", "features", {}, [&](CharacterDocument& working) {
        used = grimoire::useGift(working, giftId.toStdString());
        return grimoire::state::OperationResult{used, std::string()};
    });
    if (used) vm_.message_ = QStringLiteral("Gift used.");
    vm_.refresh();
}

QString CharacterPlay::returnGift(const QString& giftId) {
    if (!vm_.document_ || vm_.drafting_) return QStringLiteral("Open a kept character first.");
    std::string fromId;
    for (const QVariant& g : receivedGifts_) {
        if (g.toMap().value("id").toString() == giftId) fromId = g.toMap().value("fromId").toString().toStdString();
    }
    std::optional<CharacterDocument> giver = storedDocument(vm_.store_.get(), fromId);
    if (!giver) {
        vm_.message_ = QStringLiteral("The one who gave it is not kept here any more.");
        vm_.refresh();
        return vm_.message_;
    }
    const std::string giverBefore = giver->serialize();
    {
        CharacterDocument receiverCopy = *vm_.document_, giverCopy = *giver;
        const GiftResult dry = grimoire::returnGift(receiverCopy, giverCopy, giftId.toStdString());
        if (!dry.ok) {
            vm_.message_ = QString::fromStdString(dry.reason);
            vm_.refresh();
            return vm_.message_;
        }
        *giver = giverCopy;
    }
    try {
        vm_.store_->save(giver->id(), giver->name(), giver->level(), giver->serialize());
    } catch (const std::exception& e) {
        vm_.message_ = QStringLiteral("Could not save %1: %2").arg(QString::fromStdString(giver->name()), e.what());
        vm_.refresh();
        return vm_.message_;
    }
    auto putBack = [&](const std::string& text) {
        try {
            vm_.store_->save(giver->id(), giver->name(), giver->level(), text);
        } catch (const std::exception&) {}
    };
    const CharacterDocument receiverBefore = *vm_.document_;
    bool removed = false;
    const auto result = vm_.step(
        "Gift given back", "features", {},
        [&](CharacterDocument& working) {
            removed = grimoire::removeGift(working.entity(), giftId.toStdString());
            return grimoire::state::OperationResult{removed, std::string()};
        },
        false);
    if (!removed || result.refused) {
        putBack(giverBefore);
        vm_.message_ = QStringLiteral("The gift could not be given back.");
        vm_.refresh();
        return vm_.message_;
    }
    if (vm_.persistFailed_) {
        const QString why = vm_.message_;
        *vm_.document_ = receiverBefore;
        putBack(giverBefore);
        vm_.message_ = why;
        vm_.refresh();
        return vm_.message_;
    }
    vm_.clearHistory();   // as for a gift: the history of this character no longer matches the other's
    vm_.message_ = QStringLiteral("Given back to %1.").arg(QString::fromStdString(giver->name()));
    emit vm_.kept_->storedChanged();
    emit ContentService::instance().characterChangedElsewhere(QString::fromStdString(giver -> id()));
    vm_.refresh();
    return QString();
}

void CharacterPlay::damageCompanion(int amount, const QString& damageType) {
    if (!vm_.document_) return;
    HpChange change;
    vm_.step("Companion damaged", "combat", {"dnd5e.companion"}, [&](CharacterDocument& working) {
        change = applyCompanionDamage(working, amount, damageType.toStdString(), &vm_.content());
        return grimoire::state::OperationResult{change.changed, change.note};
    });
    if (change.changed || !change.note.empty()) vm_.message_ = QString::fromStdString(change.note);
    vm_.refresh();
}

void CharacterPlay::healCompanion(int amount) {
    if (!vm_.document_) return;
    HpChange change;
    vm_.step("Companion healed", "combat", {"dnd5e.companion"}, [&](CharacterDocument& working) {
        change = grimoire::healCompanion(working, amount);
        return grimoire::state::OperationResult{change.changed, change.note};
    });
    if (change.changed) vm_.message_ = QString::fromStdString(change.note);
    vm_.refresh();
}

void CharacterPlay::setWeaponMasteryPicks(const QStringList& ids) {
    if (!vm_.document_) return;
    std::vector<std::string> picks;
    for (const auto& id : ids) picks.push_back(id.toStdString());
    vm_.step("Weapon mastery changed", "features", {"dnd5e.weapon_mastery"}, [&](CharacterDocument& working) {
        grimoire::setWeaponMasteryPicks(working, picks, &vm_.content());
        return grimoire::state::OperationResult{true, std::string()};
    });
    vm_.refresh();
}

void CharacterPlay::damageForm(int amount, const QString& damageType, bool nonmagical) {
    if (!vm_.document_) return;
    const std::string type = damageType.trimmed().toLower().toStdString();
    const bool deathSavesPersist = vm_.effectiveRules().deathSavesPersist;
    // in a beast form the damage goes to the form first
    const OrderedJson& state = vm_.document_->entity()["wildShapeState"];
    if (state.is_object() && flagMember(state, "active", false)) {
        HpChange change;
        vm_.step("Damage", "combat", {"dnd5e.wild_shape_damage"}, [&](CharacterDocument& working) {
            change = applyWildShapeDamage(working, amount, type, nonmagical, &vm_.content(), deathSavesPersist,
                                          damageReductionFirst(working.entity(), "dnd5e.wild_shape_damage"));
            return grimoire::state::OperationResult{true, std::string()};
        });
        vm_.message_ = QString::fromStdString(change.note.empty() ? "No damage" : change.note);
        vm_.refresh();
        return;
    }
    HpChange change;
    vm_.step("Damage", "combat", {"dnd5e.apply_damage", "dnd5e.damage_modifiers"}, [&](CharacterDocument& working) {
        change = applyDamage(working, amount, type, &vm_.content(), deathSavesPersist, damageReductionFirst(working.entity(), "dnd5e.apply_damage"));
        if (change.changed) reconcileEntity(working, &vm_.content());
        return grimoire::state::OperationResult{true, std::string()};
    });
    vm_.message_ = QString::fromStdString(change.note.empty() ? "No damage" : change.note);
    // a character who is concentrating is reminded of the check, as the phone app prompts for it
    const OrderedJson& entity = vm_.document_->entity();
    if (change.changed && change.applied > 0 && entity.contains("spellcasting") && entity["spellcasting"].is_object() &&
        entity["spellcasting"].contains("concentrating") && !entity["spellcasting"]["concentrating"].is_null()) {
        vm_.message_ += QStringLiteral(". Concentration: Constitution save, DC %1").arg(concentrationSaveDc(change.applied, textMember(entity, "rulesetId")));
    }
    vm_.refresh();
}

void CharacterPlay::heal(int amount) {
    if (!vm_.document_) return;
    // healing has no effect on a beast form's hit points
    const OrderedJson& state = vm_.document_->entity()["wildShapeState"];
    if (state.is_object() && flagMember(state, "active", false)) {
        vm_.message_ = QStringLiteral("Healing does not restore a beast form's hit points. Leave the form to heal yourself.");
        vm_.refresh();
        return;
    }
    const bool deathSavesPersist = vm_.effectiveRules().deathSavesPersist;
    HpChange change;
    vm_.step("Healing", "combat", {"dnd5e.apply_healing"}, [&](CharacterDocument& working) {
        change = applyHealing(working, amount, deathSavesPersist);
        if (change.changed) reconcileEntity(working, &vm_.content());
        return grimoire::state::OperationResult{true, std::string()};
    });
    vm_.message_ = QString::fromStdString(change.note.empty() ? "Nothing to heal" : change.note);
    vm_.refresh();
}

void CharacterPlay::addTempHp(int amount) {
    if (!vm_.document_) return;
    HpChange change;
    vm_.step("Temporary HP", "combat", {"dnd5e.temp_hp"}, [&](CharacterDocument& working) {
        change = applyTempHp(working, amount);
        if (change.changed) reconcileEntity(working, &vm_.content());
        return grimoire::state::OperationResult{true, std::string()};
    });
    vm_.message_ = QString::fromStdString(change.note);
    vm_.refresh();
}

void CharacterPlay::setCustomResource(const QString& resourceId, int value) {
    if (!vm_.document_) return;
    if (!vm_.document_->entity()["resources"].contains("custom") || !vm_.document_->entity()["resources"]["custom"].is_array()) return;
    const std::string id = resourceId.toStdString();
    QString text;
    vm_.step("Resource adjusted", "other", {}, [&](CharacterDocument& working) {
        for (auto& r : working.entity()["resources"]["custom"]) {
            if (textMember(r, "id") != id) continue;
            const int clamped = std::clamp(value, 0, intMember(r, "maximum"));
            r["current"] = clamped;
            text = QStringLiteral("%1 set to %2.").arg(QString::fromStdString(textMember(r, "name", id)), QString::number(clamped));
            reconcileEntity(working, &vm_.content());
            return grimoire::state::OperationResult{true, std::string()};
        }
        return grimoire::state::OperationResult{false, std::string()};
    });
    vm_.message_ = text.isEmpty() ? QStringLiteral("That resource is not on this character.") : text;
    vm_.refresh();
}

void CharacterPlay::shortRest() {
    if (!vm_.document_) return;
    vm_.step("Short rest", "rest", {"dnd5e.short_rest"}, [&](CharacterDocument& working) {
        takeRest(working, RestKind::Short, &vm_.content());
        return grimoire::state::OperationResult{true, std::string()};
    });
    vm_.message_ = QStringLiteral("Short rest taken (%1). Spend hit dice to heal.").arg(vm_.rules_->shortRestLength());
    vm_.refresh();
}

void CharacterPlay::longRest(const QVariantList& allocation) {
    if (!vm_.document_) return;
    std::optional<std::vector<HitDiceRecovery>> choice;
    if (!allocation.isEmpty()) {
        choice = std::vector<HitDiceRecovery>{};
        for (const QVariant& v : allocation) {
            const QVariantMap m = v.toMap();
            choice->push_back({m.value("dieSize").toInt(), m.value("recover").toInt()});
        }
    }
    const bool restoreAllHitDice = vm_.effectiveRules().fullHitDiceOnLongRest;
    RestResult result;
    vm_.step("Long rest", "rest", {"dnd5e.long_rest"}, [&](CharacterDocument& working) {
        result = takeRest(working, RestKind::Long, &vm_.content(), choice, restoreAllHitDice);
        return grimoire::state::OperationResult{!result.refused, result.note};
    });
    vm_.message_ = result.refused
                       ? QString::fromStdString(result.note)
                       : QStringLiteral("Long rest taken (%1): hit points, slots, resources and hit dice restored.").arg(vm_.rules_->longRestLength());
    vm_.refresh();
}

void CharacterPlay::spendHitDie(int dieSize, int roll) { spendHitDieWith(dieSize, roll, false); }

void CharacterPlay::spendHitDieWith(int dieSize, int roll, bool overrule) {
    if (!vm_.document_) return;
    std::optional<int> size;
    if (dieSize > 0) size = dieSize;
    if (roll <= 0) {
        // roll it in the app: faces of the pool after any hit-die-tier effect
        const int faces = hitDieFaces(*vm_.document_, size, &vm_.content());
        roll = std::uniform_int_distribution<int>(1, std::max(1, faces))(vm_.rng_);
    }
    mechanics::OverruleSet decision;
    if (overrule) decision.add(restriction::kNoHitDice);
    HpChange change;
    vm_.step(overrule ? "Hit die spent (overruled)" : "Hit die spent", "rest", {"dnd5e.short_rest"}, [&](CharacterDocument& working) {
        change = grimoire::spendHitDie(working, roll, size, &vm_.content(), decision,
                                       operationRevisionAtLeast(working.entity(), "dnd5e.short_rest", kHitDieOwnConRevision));
        return grimoire::state::OperationResult{change.changed, change.note};
    });
    vm_.message_ = QString::fromStdString(change.note.empty() ? "Nothing to spend" : change.note);
    if (change.changed && !change.overruled.empty()) vm_.message_ += QStringLiteral(". Overruled: no hit dice were left.");
    if (!change.changed && !change.blockedBy.empty()) vm_.offerOverrule(change.blockedBy, [this, dieSize, roll] { spendHitDieWith(dieSize, roll, true); });
    vm_.refresh();
}

void CharacterPlay::useCard(const QString& featureId, const QString& sourceId, const QString& optionId, const QString& payKind, const QString& payTier,
                            const QString& contextKey, const QStringList& overruled, bool ritual) {
    if (!vm_.document_) return;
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
    use.deathSavesPersist = vm_.effectiveRules().deathSavesPersist;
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
    vm_.step("Used " + used.toStdString() + (use.overrule.empty() ? "" : " (overruled)"), "other", {}, [&](CharacterDocument& working) {
        result = useActionCard(working, use, &vm_.content());
        return grimoire::state::OperationResult{result.used, result.note};
    });
    vm_.message_ = QString::fromStdString(result.note);
    if (result.used && !result.overruled.empty()) {
        QStringList reasons;
        for (const auto& r : result.overruled) reasons << QString::fromStdString(r.reason);
        vm_.message_ += (vm_.message_.isEmpty() ? QString() : QStringLiteral(" ")) + QStringLiteral("Overruled: %1").arg(reasons.join(QStringLiteral(" ")));
    }
    if (!result.used && !result.blockedBy.empty()) {   // refused for a reason the person may go past (a form chosen while in one): offered, with all that stood
        QStringList ids = overruled;
        for (const auto& b : result.blockedBy) {
            if (!ids.contains(QString::fromStdString(b.id))) ids << QString::fromStdString(b.id);
        }
        vm_.offerOverrule(result.blockedBy, [this, featureId, sourceId, optionId, payKind, payTier, contextKey, ids, ritual] {
            useCard(featureId, sourceId, optionId, payKind, payTier, contextKey, ids, ritual);
        });
    }
    vm_.refresh();
}

void CharacterPlay::stopConcentrating() {
    if (!vm_.document_) return;
    bool stopped = false;
    vm_.step(
        "Stopped concentrating", "spells", {},
        [&](CharacterDocument& working) {
            stopped = endConcentration(working, &vm_.content());
            return grimoire::state::OperationResult{stopped, std::string()};
        },
        false);
    if (stopped) vm_.message_ = QStringLiteral("You stopped concentrating");
    vm_.refresh();
}

QVariantMap CharacterPlay::applyRequestedChanges(const QVariantList& changes) {
    QVariantMap out;
    out["ok"] = false;
    if (!vm_.document_) {
        out["error"] = QStringLiteral("No character is open to apply this to.");
        return out;
    }
    OrderedJson json;
    try {
        json = grimoire::parseJson(QJsonDocument::fromVariant(changes).toJson(QJsonDocument::Compact).toStdString());
    } catch (const std::exception&) {
        out["error"] = QStringLiteral("That change could not be understood.");
        return out;
    }
    vm_.step("Change accepted from the DM", "other", {}, [&](CharacterDocument& working) {
        grimoire::applyRequestedChanges(working, json, &vm_.content());
        return grimoire::state::OperationResult{true, std::string()};
    });
    vm_.refresh();
    out["ok"] = true;
    return out;
}

void CharacterPlay::newDay() {
    if (!vm_.document_) return;
    RestResult result;
    vm_.step("New day", "rest", {"dnd5e.dawn_recharge"}, [&](CharacterDocument& working) {
        result = takeDawn(working, vm_.rng_, &vm_.content());
        return grimoire::state::OperationResult{result.changed, result.note};
    });
    vm_.message_ = result.changed ? QStringLiteral("A new day begins: dawn resources are renewed") : QStringLiteral("No resource recharges at dawn");
    vm_.refresh();
}

QVariantList CharacterPlay::previewShortRest() const {
    if (!vm_.document_) return {};
    const SimulationResult result = simulate(*vm_.document_, &vm_.content(), [&](CharacterDocument& doc) { takeRest(doc, RestKind::Short, &vm_.content()); });
    return toVariantRows(buildRestPreviewRows(result));
}

QVariantList CharacterPlay::previewLongRest(const QVariantList& allocation) const {
    if (!vm_.document_) return {};
    std::optional<std::vector<HitDiceRecovery>> choice;
    if (!allocation.isEmpty()) {
        choice = std::vector<HitDiceRecovery>{};
        for (const QVariant& v : allocation) {
            const QVariantMap m = v.toMap();
            choice->push_back({m.value("dieSize").toInt(), m.value("recover").toInt()});
        }
    }
    const bool restoreAllHitDice = vm_.effectiveRules().fullHitDiceOnLongRest;
    const SimulationResult result =
        simulate(*vm_.document_, &vm_.content(), [&](CharacterDocument& doc) { takeRest(doc, RestKind::Long, &vm_.content(), choice, restoreAllHitDice); });
    return toVariantRows(buildRestPreviewRows(result));
}

QString CharacterPlay::setMode(const QString& key, const QString& modeId) {
    if (!vm_.document_) return QStringLiteral("No character is open.");
    const std::string k = key.toStdString(), mode = modeId.toStdString();
    // the feature the key names: `instanceId/featureId` for an owned item's, else the character's own
    auto featureOf = [&](const OrderedJson& entity) -> OrderedJson {
        const auto slash = k.find('/');
        if (slash == std::string::npos) {
            for (const auto& f : arrayOrEmpty(entity, "features"))
                if (textMember(f, "id") == k) return f;
            return nullptr;
        }
        const std::string inst = k.substr(0, slash), featureId = k.substr(slash + 1);
        for (const char* side : {"equipped", "carried"})
            for (const auto& it : arrayOrEmpty(memberOrNull(entity, "inventory"), side)) {
                if (textMember(it, "id") != inst) continue;
                if (const OrderedJson* def = vm_.content().find(textMember(it, "itemId")))
                    for (const auto& f : arrayOrEmpty(*def, "features"))
                        if (textMember(f, "id") == featureId) return f;
            }
        return nullptr;
    };
    const OrderedJson feature = featureOf(vm_.document_->entity());
    if (!feature.is_object()) return QStringLiteral("That feature is not on this character.");
    QString label = modeId;
    for (const auto& m : arrayOrEmpty(feature, "modes"))
        if (textMember(m, "id") == mode) label = QString::fromStdString(textMember(m, "name", mode));
    const auto result = vm_.step("Mode: " + label.toStdString(), "features", {}, [&](CharacterDocument& working) {
        if (!grimoire::setFeatureMode(working.entity(), feature, k, mode)) return grimoire::state::OperationResult{false, std::string()};
        reconcileEntity(working, &vm_.content());
        return grimoire::state::OperationResult{true, std::string()};
    });
    if (!result.committed) return QStringLiteral("%1 is already in force.").arg(label);
    vm_.message_ = QStringLiteral("%1: %2").arg(QString::fromStdString(textMember(feature, "name")), label);
    vm_.refresh();
    return {};
}

void CharacterPlay::addCondition(const QString& conditionId, int rounds) {
    if (!vm_.document_) return;
    std::optional<ConditionDuration> duration;
    if (rounds > 0) duration = ConditionDuration{"rounds", rounds};
    const SheetResult r = vm_.stepResult<SheetResult>("Condition added", "combat", {"dnd5e.conditions"}, true, [&](CharacterDocument& working) {
        return grimoire::applyCondition(working, conditionId.toStdString(), duration, &vm_.content());
    });
    vm_.message_ = r.changed ? QStringLiteral("%1 applied").arg(prettify(conditionId.toStdString())) : QString::fromStdString(r.note);
    vm_.refresh();
}

void CharacterPlay::removeCondition(const QString& conditionId) {
    if (!vm_.document_) return;
    const SheetResult r = vm_.stepResult<SheetResult>("Condition removed", "combat", {"dnd5e.conditions"}, true, [&](CharacterDocument& working) {
        return grimoire::removeCondition(working, conditionId.toStdString(), &vm_.content());
    });
    vm_.message_ = r.changed ? QStringLiteral("%1 removed").arg(prettify(conditionId.toStdString())) : QString();
    vm_.refresh();
}

void CharacterPlay::lowerExhaustion() {
    if (!vm_.document_) return;
    const SheetResult r = vm_.stepResult<SheetResult>("Exhaustion reduced", "combat", {"dnd5e.conditions"}, true,
                                                      [&](CharacterDocument& working) { return grimoire::reduceExhaustion(working, &vm_.content()); });
    vm_.message_ = r.changed ? QStringLiteral("One level of exhaustion removed") : QStringLiteral("No exhaustion to remove");
    vm_.refresh();
}

void CharacterPlay::endTurn() {
    if (!vm_.document_) return;
    grimoire::RestResult recharge;
    vm_.step("Turn ended", "combat", {"dnd5e.dawn_recharge"}, [&](CharacterDocument& working) {
        grimoire::tickDurations(working, &vm_.content());
        recharge = grimoire::tickTurnRecharge(working, vm_.rng_, &vm_.content());
        grimoire::resetTurnEconomy(working.entity());
        return grimoire::state::OperationResult{true, std::string()};
    });
    vm_.message_ = recharge.changed ? QStringLiteral("Turn ended: timed conditions count down, ") + QString::fromStdString(recharge.note)
                                    : QStringLiteral("Turn ended: timed conditions count down");
    vm_.refresh();
}

void CharacterPlay::deathSave(bool success) {
    if (!vm_.document_) return;
    const SheetResult r = vm_.stepResult<SheetResult>("Death save", "combat", {"dnd5e.death_saves"}, true,
                                                      [&](CharacterDocument& working) { return recordDeathSave(working, success, &vm_.content()); });
    vm_.message_ = r.changed ? (success ? QStringLiteral("Death save succeeded") : QStringLiteral("Death save failed")) : QString::fromStdString(r.note);
    vm_.refresh();
}

void CharacterPlay::setDeathSaves(int successes, int failures) {
    if (!vm_.document_) return;
    vm_.step("Death saves set", "combat", {"dnd5e.death_saves"}, [&](CharacterDocument& working) {
        grimoire::setDeathSaves(working, std::clamp(successes, 0, 3), std::clamp(failures, 0, 3), &vm_.content());
        return grimoire::state::OperationResult{true, std::string()};
    });
    vm_.message_.clear();
    vm_.refresh();
}

void CharacterPlay::rollSkill(const QString& skillId) {
    if (!vm_.document_) return;
    for (const QVariant& v : vm_.skills_) {
        const QVariantMap row = v.toMap();
        if (row.value("id").toString() != skillId) continue;
        std::uniform_int_distribution<int> d20(1, 20);
        const int first = d20(vm_.rng_);
        const QString state = row.value("state").toString();
        const int bonus = row.value("bonus").toString().toInt();
        int kept = first;
        QString dice = QString::number(first);
        if (state != QStringLiteral("straight")) {
            const int second = d20(vm_.rng_);
            kept = state == QStringLiteral("advantage") ? std::max(first, second) : std::min(first, second);
            dice = QStringLiteral("%1, %2 (%3)").arg(first).arg(second).arg(state);
        }
        vm_.message_ =
            QStringLiteral("%1 check: %2 %3 %4 = %5").arg(row.value("name").toString(), dice, bonus >= 0 ? "+" : "-").arg(std::abs(bonus)).arg(kept + bonus);
        emit vm_.changed();
        return;
    }
}

// stars a card, or takes its star away (core/ruleset/dnd5e/rules/Favorites)
void CharacterPlay::toggleFavorite(const QString& featureId, const QString& sourceId) {
    if (!vm_.document_) return;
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
    vm_.step((starring ? "Starred " : "Unstarred ") + name.toStdString(), "features", {}, [&](CharacterDocument& working) {
        toggleFavoriteCard(working.entity(), card);
        return grimoire::state::OperationResult{true, std::string()};
    });
    vm_.message_ = starring ? QStringLiteral("%1 is a favorite.").arg(name) : QStringLiteral("%1 is no longer a favorite.").arg(name);
    vm_.refresh();
}

// action cards and spell cards, and the spell concentrated on; gives the notes the cards carry, for the caveats
QStringList CharacterPlay::refreshCards(const OrderedJson& entity, const EffectiveRules& tableRules) {
    actionCards_.clear();
    spellCards_.clear();
    concentrating_.clear();
    QStringList cardNotes;
    const CardSet set = generateActionCards(*vm_.document_, &vm_.content(), tableRules.largeCreatureWeaponDice);
    const bool preparesSpells = isPreparedCaster(entity, &vm_.content());
    for (const auto& note : set.notes) cardNotes << QString::fromStdString(note);
    const OrderedJson& sc = entity["spellcasting"];
    if (sc.is_object() && sc.contains("concentrating") && sc["concentrating"].is_string()) {
        const std::string id = sc["concentrating"].get<std::string>();
        const OrderedJson* spell = vm_.content().findSpell(id, textMember(entity, "rulesetId"));
        concentrating_ = spell ? QString::fromStdString(textMember(*spell, "name", id)) : QString::fromStdString(id);
    }
    for (const auto& card : set.cards) {
        QVariantMap row;
        const std::string featureId = textMember(card, "featureId");
        row["featureId"] = QString::fromStdString(featureId);
        row["sourceId"] = QString::fromStdString(textMember(card, "sourceId"));
        row["sourceKind"] = QString::fromStdString(textMember(card, "sourceKind"));
        row["name"] = QString::fromStdString(textMember(card, "name", featureId));
        row["favorite"] = isFavoriteCard(entity, card);
        // which favorites group it goes in: a weapon's attack (its own or an off-hand one), another attack, or another ability
        const bool weaponCard = truthyMember(card, "isWeaponAttack") || featureId.find("_offhand_attack") != std::string::npos;
        row["favoriteGroup"] = QString::fromLatin1(weaponCard ? "weapons" : textMember(card, "cardType") == "damage" ? "attacks" : "abilities");
        row["layer1"] = QString::fromStdString(textMember(card, "layer1"));
        row["layer2"] = QString::fromStdString(textMember(card, "layer2"));
        row["layer3"] = QString::fromStdString(textMember(card, "layer3"));   // a note the card carries (a weapon rule, when an off-hand attack applies)
        row["description"] = QString::fromStdString(textMember(card, "description"));
        row["available"] = flagMember(card, "available", false);
        row["reason"] = card.contains("unavailableReason") && card["unavailableReason"].is_string()
                            ? QString::fromStdString(card["unavailableReason"].get<std::string>())
                            : QString();
        QVariantList blocks;   // what keeps it from being used that the person may go ahead past, with the id to overrule it by
        if (card.contains("blockedBy") && card["blockedBy"].is_array()) {
            for (const auto& b : card["blockedBy"]) {
                blocks.push_back(QVariantMap{{"id", QString::fromStdString(textMember(b, "id"))}, {"reason", QString::fromStdString(textMember(b, "reason"))}});
            }
        }
        row["blocks"] = blocks;
        row["ritualEligible"] = flagMember(card, "ritualEligible", false);
        row["unsupported"] = QString::fromStdString(textMember(card, "unsupported"));
        const std::string actionType = card.contains("activation") ? textMember(card["activation"], "actionType") : std::string();
        row["actionType"] = prettify(actionType);

        QVariantList options;
        if (card.contains("activation") && card["activation"].contains("options") && card["activation"]["options"].is_array()) {
            for (const auto& o : card["activation"]["options"]) {
                QVariantMap om;
                om["id"] = QString::fromStdString(textMember(o, "id"));
                om["label"] = QString::fromStdString(textMember(o, "label"));
                // a beast form past the Druid's limits: why, and the restriction going ahead overrules (decision 10)
                if (o.contains("overruleReason")) {
                    om["overruleReason"] = QString::fromStdString(textMember(o, "overruleReason"));
                    om["overruleId"] = QString::fromLatin1(restriction::kBeastFormLimit);
                }
                options.push_back(om);
            }
        }
        row["options"] = options;
        // the use dialog reads these of every card; only a spell has any
        row["payments"] = QVariantList();
        row["contexts"] = QVariantList();
        row["contextKey"] = QString();

        if (card.contains("spellCastingContext")) {
            row["spellLevel"] = intMember(card, "spellLevel");
            row["concentration"] = flagMember(card, "concentration", false);
            if (card.contains("spellSaveDC")) row["saveDc"] = card["spellSaveDC"].get<int>();
            if (card.contains("spellAttackBonus")) row["attackBonus"] = signed_(card["spellAttackBonus"].get<int>());
            QVariantList payments;
            for (const auto& p : card["payments"]) {
                QVariantMap pm;
                pm["kind"] = QString::fromStdString(textMember(p, "kind"));
                pm["tier"] = QString::fromStdString(textMember(p, "tier"));
                pm["label"] =
                    QStringLiteral("%1 level %2").arg(textMember(p, "kind") == "pact" ? "Pact" : "Level").arg(QString::fromStdString(textMember(p, "tier")));
                payments.push_back(pm);
            }
            row["payments"] = payments;
            QVariantList contexts;
            auto addContext = [&](const OrderedJson& c) {
                QVariantMap cm;
                cm["key"] = QString::fromStdString(textMember(c, "contextKey"));
                QString who = c.contains("classId") ? prettify(textMember(c, "classId")) : prettify(textMember(c, "sourceKind"));
                cm["label"] =
                    QStringLiteral("%1, %2%3")
                        .arg(who, QString::fromStdString(textMember(c, "castingAbility")).toUpper(), flagMember(c, "legal", false) ? "" : " (not prepared)");
                cm["legal"] = flagMember(c, "legal", false);
                contexts.push_back(cm);
            };
            if (card.contains("spellCastingContexts") && card["spellCastingContexts"].is_array()) {
                for (const auto& c : card["spellCastingContexts"]) addContext(c);
            }
            row["contexts"] = contexts;
            row["contextKey"] = QString::fromStdString(textMember(card["spellCastingContext"], "contextKey"));
            {
                // a character who prepares from a list can prepare or unprepare a leveled spell here
                const std::string spellId = textMember(card, "featureId");
                bool isPrepared = false;
                if (entity.contains("spellcasting") && entity["spellcasting"].is_object() && entity["spellcasting"].contains("prepared") &&
                    entity["spellcasting"]["prepared"].is_array()) {
                    for (const auto& p : entity["spellcasting"]["prepared"]) isPrepared = isPrepared || (p.is_string() && p.get<std::string>() == spellId);
                }
                row["prepared"] = isPrepared;
                row["canPrepare"] = preparesSpells && intMember(card, "spellLevel") > 0;
            }
            row["favoriteGroup"] = QStringLiteral("spells");
            spellCards_.push_back(row);
        } else {
            actionCards_.push_back(row);
        }
    }
    return cardNotes;
}

// the starred cards, in the order the person asked for them on the sheet: spells, attacks, weapons, then any other ability
void CharacterPlay::refreshFavoriteGroups() {
    favoriteGroups_.clear();
    for (const auto& [group, title] : std::vector<std::pair<QString, QString>>{{QStringLiteral("spells"), QStringLiteral("Favorite spells")},
                                                                               {QStringLiteral("attacks"), QStringLiteral("Favorite attacks")},
                                                                               {QStringLiteral("weapons"), QStringLiteral("Favorite weapons")},
                                                                               {QStringLiteral("abilities"), QStringLiteral("Favorite abilities")}}) {
        QVariantList cards;
        for (const QVariantList* list : {&spellCards_, &actionCards_})
            for (const QVariant& c : *list)
                if (c.toMap().value("favorite").toBool() && c.toMap().value("favoriteGroup").toString() == group) cards << c;
        if (!cards.isEmpty()) favoriteGroups_ << QVariantMap{{"group", group}, {"title", title}, {"cards", cards}};
    }
}

// the hit dice pools, and what a long rest gives back of them
void CharacterPlay::refreshHitDice(const OrderedJson& entity) {
    hitDicePools_.clear();
    const OrderedJson& hd = entity["resources"]["hitDice"];
    auto addPool = [&](int die, int total, int remaining) {
        QVariantMap row;
        row["die"] = die;
        row["total"] = total;
        row["remaining"] = remaining;
        row["faces"] = hitDieFaces(*vm_.document_, die, &vm_.content());
        hitDicePools_.push_back(row);
    };
    if (hd.contains("pools") && hd["pools"].is_array()) {
        for (const auto& p : hd["pools"]) addPool(intMember(p, "die"), intMember(p, "total"), intMember(p, "remaining"));
    } else {
        addPool(intMember(hd, "die"), intMember(hd, "total"), intMember(hd, "remaining"));
    }
    const bool restoreAllHitDice = vm_.effectiveRules().fullHitDiceOnLongRest;
    hitDiceBudget_ = hitDiceRecoveryBudget(*vm_.document_, restoreAllHitDice);
    needsHitDiceChoice_ = hitDiceRecoveryNeedsAllocation(*vm_.document_, restoreAllHitDice);
}

// Wild Shape: the form the character is in, when it is in one
void CharacterPlay::refreshWildShape(const OrderedJson& entity) {
    wildShape_.clear();
    const OrderedJson& state = entity["wildShapeState"];
    const bool active = state.is_object() && flagMember(state, "active", false);
    wildShape_["active"] = active;
    if (active) {
        const std::string formId = textMember(state, "formId");
        const OrderedJson* form = activeFormOf(entity, &vm_.content());
        wildShape_["formName"] = form ? QString::fromStdString(textMember(*form, "name", formId)) : prettify(formId);
        wildShape_["beastHp"] = intMember(state, "beastHp");
        wildShape_["beastHpMax"] = intMember(state, "beastHpMax");
        const OrderedJson& expires = state.contains("expiresAt") ? state["expiresAt"] : OrderedJson::object();
        wildShape_["hours"] = expires.is_object() ? intMember(expires, "remaining") : 0;
        wildShape_["nonmagicalResistance"] = form && flagMember(*form, "nonmagicalPhysicalResistance", false);
    }
}

// what the character can summon, what it has summoned, and the forms it can take
void CharacterPlay::refreshSummonsAndForms(const OrderedJson& entity) {
    const NativeDerived summonDerived = recomputeDerived(*vm_.document_, &vm_.content());
    summonables_ = toVariant(summonablesOf(entity, formulaInputsFrom(entity, summonDerived.abilityScores))).toList();
    summons_ = toVariant(summonsOf(entity)).toList();
    transformations_.clear();
    const FormulaInputs shapeInputs = formulaInputsFrom(entity, summonDerived.abilityScores);
    for (const auto& t : transformationsOf(entity)) {
        QVariantList forms;
        for (const auto& f : eligibleForms(entity, textMember(t, "featureId"), &vm_.content(), shapeInputs)) {
            forms.push_back(QVariantMap{{"id", QString::fromStdString(textMember(f, "id"))},
                                        {"name", QString::fromStdString(textMember(f, "name"))},
                                        {"cr", numberMember(f, "challengeRating")},
                                        {"ac", numberMember(f, "ac")},
                                        {"hp", numberMember(f, "hp")}});
        }
        transformations_.push_back(QVariantMap{
            {"featureId", QString::fromStdString(textMember(t, "featureId"))}, {"name", QString::fromStdString(textMember(t, "name"))}, {"forms", forms}});
    }
}

// a companion (G08): the one summoned, or the one that could be
void CharacterPlay::refreshCompanion(const OrderedJson& entity) {
    companion_.clear();
    const auto stateIt = entity.find("companionState");
    const bool active = stateIt != entity.end() && stateIt->is_object() && flagMember(*stateIt, "active", false);
    const CompanionTemplate* eligible = eligibleCompanionTemplate(entity);
    companion_["available"] = eligible != nullptr && !active;

    const CompanionTemplate* shown = eligible;   // what could be summoned, shown so the button can say what it would summon
    if (active) {
        const std::string activeId = textMember(*stateIt, "templateId");
        shown = nullptr;
        for (const auto& t : companionTemplates()) {
            if (t.id == activeId) {
                shown = &t;
                break;
            }
        }
    }
    companion_["active"] = active;
    if (shown) {
        companion_["templateId"] = QString::fromStdString(shown->id);
        companion_["name"] = QString::fromStdString(shown->name);
        companion_["ac"] = shown->ac;
        QVariantList attacks;
        for (const auto& a : shown->attacks) {
            QVariantMap row;
            row["name"] = QString::fromStdString(a.name);
            row["damageDice"] = QString::fromStdString(a.damageDice);
            row["damageType"] = QString::fromStdString(a.damageType);
            attacks.push_back(row);
        }
        companion_["attacks"] = attacks;
    }
    if (active) {
        companion_["hp"] = intMember(*stateIt, "hp");
        companion_["hpMax"] = intMember(*stateIt, "hpMax");
    }
}

// weapon mastery (C27, 2024 rules): how many, the weapons chosen and the ones that could be
void CharacterPlay::refreshWeaponMastery() {
    weaponMastery_.clear();
    weaponMastery_["capacity"] = weaponMasteryCapacity(*vm_.document_, &vm_.content());
    const auto& ruleText = masteryRuleText();
    // a pack's weapon types are in the eligible list only (masteredWeaponIds keeps eligible ids), so each pick's row is read from there
    const auto eligibleEntries = eligibleMasteryWeapons(*vm_.document_, &vm_.content());
    QVariantList mastered;
    for (const auto& id : masteredWeaponIds(*vm_.document_, &vm_.content())) {
        const auto entry = std::find_if(eligibleEntries.begin(), eligibleEntries.end(), [&](const WeaponMasteryEntry& e) { return e.id == id; });
        if (entry == eligibleEntries.end()) continue;
        QVariantMap row;
        row["id"] = QString::fromStdString(entry->id);
        row["name"] = QString::fromStdString(entry->name);
        row["mastery"] = QString::fromStdString(entry->mastery);
        const auto it = ruleText.find(entry->mastery);
        row["masteryText"] = it != ruleText.end() ? QString::fromStdString(it->second) : QString();
        mastered.push_back(row);
    }
    weaponMastery_["mastered"] = mastered;
    QVariantList eligible;
    for (const auto& entry : eligibleEntries) {
        QVariantMap row;
        row["id"] = QString::fromStdString(entry.id);
        row["name"] = QString::fromStdString(entry.name);
        row["mastery"] = QString::fromStdString(entry.mastery);
        eligible.push_back(row);
    }
    weaponMastery_["eligible"] = eligible;
}

// the conditions on the character and those that can be put on, and the death saves
void CharacterPlay::refreshConditions(const OrderedJson& entity) {
    const std::string ruleset = textMember(entity, "rulesetId").empty() ? std::string("dnd5e-2014") : textMember(entity, "rulesetId");
    conditions_.clear();
    const OrderedJson& monitor = entity["conditionMonitor"];
    exhaustion_ = monitor.is_object() ? intMember(monitor, "exhaustion") : 0;
    if (monitor.is_object() && monitor.contains("active") && monitor["active"].is_array()) {
        for (const auto& c : monitor["active"]) {
            const std::string id = textMember(c, "id");
            const OrderedJson* record = vm_.content().findCondition(id, ruleset);
            QVariantMap row;
            row["id"] = QString::fromStdString(id);
            row["name"] = record && record->contains("name") && (*record)["name"].is_string() ? QString::fromStdString((*record)["name"].get<std::string>())
                                                                                              : prettify(id);
            bool byDm = false;
            if (!record) {
                // a ruling the DM put on for a time is a condition of its own: it is called what its feature is called
                const OrderedJson& features = entity.contains("features") && entity["features"].is_array() ? entity["features"] : OrderedJson::array();
                for (const auto& f : features) {
                    if (!f.is_object() || !f.contains("addedBy") || f["addedBy"] != "dm" || !f.contains("source") || !f["source"].is_object()) continue;
                    if (f["source"].contains("refId") && f["source"]["refId"] == id && f.contains("name") && f["name"].is_string()) {
                        row["name"] = QString::fromStdString(f["name"].get<std::string>());
                        byDm = true;
                        break;
                    }
                }
            }
            row["dm"] = byDm;
            const bool timed = c.contains("duration") && c["duration"].is_object() && textMember(c["duration"], "unit") == "rounds";
            row["rounds"] = timed ? intMember(c["duration"], "remaining") : 0;
            row["untilRest"] = c.contains("duration") && c["duration"].is_object() && c["duration"].contains("unit") && c["duration"]["unit"] == "until_rest";
            row["suppressed"] = c.contains("suppressedBy") && c["suppressedBy"].is_array() && !c["suppressedBy"].empty();
            conditions_.push_back(row);
        }
    }
    conditionChoices_.clear();
    for (const OrderedJson* record : vm_.content().conditionsFor(ruleset)) {
        const std::string id = textMember(*record, "id");
        QVariantMap row;
        row["id"] = QString::fromStdString(id);
        row["name"] = record->contains("name") && (*record)["name"].is_string() ? QString::fromStdString((*record)["name"].get<std::string>()) : prettify(id);
        conditionChoices_.push_back(row);
    }
    bool hasExhaustion = false;
    for (const auto& c : conditionChoices_) hasExhaustion = hasExhaustion || c.toMap().value("id").toString() == QStringLiteral("exhaustion");
    if (!hasExhaustion) conditionChoices_.push_back(QVariantMap{{"id", "exhaustion"}, {"name", "Exhaustion"}});

    deathSaves_.clear();
    const OrderedJson& saves = entity["resources"]["deathSaves"];
    const int failures = saves.is_object() ? intMember(saves, "failures") : 0;
    const OrderedJson& hp = entity["resources"]["hp"];   // the entity's own, not the view model's copy, which it may fill after this
    deathSaves_["atZero"] = intMember(hp, "current") == 0 && intMember(hp, "maximum") > 0;
    deathSaves_["successes"] = saves.is_object() ? intMember(saves, "successes") : 0;
    deathSaves_["failures"] = failures;
    deathSaves_["stable"] = saves.is_object() && flagMember(saves, "stable", false);
    deathSaves_["dead"] = failures >= 3;
}

// what the table shows of the open character `entity`; gives the notes its cards carry, for the sheet's caveats
QStringList CharacterPlay::refresh(const OrderedJson& entity, const EffectiveRules& tableRules) {
    const QStringList cardNotes = refreshCards(entity, tableRules);
    refreshFavoriteGroups();
    refreshHitDice(entity);
    resourcePools_.clear();
    if (entity["resources"].contains("custom") && entity["resources"]["custom"].is_array()) {
        for (const auto& r : entity["resources"]["custom"]) {
            QVariantMap row;
            row["id"] = QString::fromStdString(textMember(r, "id"));
            row["name"] = QString::fromStdString(textMember(r, "name", textMember(r, "id")));
            row["current"] = intMember(r, "current");
            row["maximum"] = intMember(r, "maximum");
            row["recharge"] = prettify(textMember(r, "recharge"));
            row["giftable"] = r.contains("giftable") && r["giftable"].is_object();
            row["about"] = toVariant(resourceDescription(entity, textMember(r, "id"), textMember(r, "name")));   // [{name, text}], shown on a click
            resourcePools_.push_back(row);
        }
    }
    refreshWildShape(entity);
    marks_ = toVariant(marksOf(entity)).toList();
    receivedGifts_ = toVariant(receivedGiftsOf(entity)).toList();
    heroicInspiration_ = QVariantMap{
        {"shown", showsHeroicInspiration(entity)}, {"has", hasHeroicInspiration(entity)}, {"resourceful", grantsHeroicInspirationOnLongRest(entity)}};
    refreshSummonsAndForms(entity);
    refreshCompanion(entity);
    refreshWeaponMastery();
    refreshConditions(entity);
    return cardNotes;
}
