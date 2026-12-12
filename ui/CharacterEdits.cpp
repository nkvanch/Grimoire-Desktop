// What is changed on the open character by hand (CharacterEdits.h): Free Edit's corrections, the hit point corrections, features and languages
// added by hand, and a DM's rulings.
#include "ui/CharacterEdits.h"
#include "ui/CharacterViewModelParts.h"
#include "core/io/JsonMembers.h"
#include "core/io/JsonParse.h"

using namespace grimoire;

CharacterEdits::CharacterEdits(CharacterViewModel& vm) : QObject(&vm), vm_(vm) { connect(&vm, &CharacterViewModel::changed, this, &CharacterEdits::changed); }

// the hit points the open character has over what `tableRules` give (the creation placeholder of ADR-012)
void CharacterEdits::refresh(const EffectiveRules& tableRules) {
    hitPointExcess_ = hitPointPlaceholderExcess(*vm_.document_, vm_.content(), toLevelRules(tableRules));
}

namespace {
grimoire::RulingDuration rulingSpan(const QString& unit, int rounds) { return {unit.toStdString(), rounds}; }
}   // namespace

void CharacterEdits::applyCharacterOverride(const QString& stat, const QString& operation, double value, const QString& label) {
    if (!vm_.document_) return;
    const EffectiveRules rules = vm_.effectiveRules();
    OverrideSpec spec;
    spec.stat = stat.toStdString();
    spec.operation = operation.toStdString();
    spec.value = value;
    spec.label = label.toStdString();
    // the table's lock is core's to enforce: a refused edit leaves the sheet and the history as they were
    const auto result = vm_.state_.run(*vm_.document_, "Free Edit: " + label.toStdString(), "other", [&](CharacterDocument& working) {
        const OverrideResult applied = applyFreeEdit(working, vm_.ids_, spec, rules, &vm_.content());
        return grimoire::state::OperationResult{applied.done, applied.note};
    });
    vm_.message_ = result.refused ? QString::fromStdString(result.note) : QStringLiteral("%1 overridden.").arg(label);
    if (result.committed) vm_.persist();
    vm_.refresh();
}

void CharacterEdits::cancelCharacterOverride(const QString& overrideId) {
    if (!vm_.document_) return;
    const EffectiveRules rules = vm_.effectiveRules();
    const auto result = vm_.state_.run(*vm_.document_, "Free Edit cancelled", "other", [&](CharacterDocument& working) {
        const OverrideResult cancelled = cancelFreeEdit(working, overrideId.toStdString(), rules, &vm_.content());
        return grimoire::state::OperationResult{cancelled.done, cancelled.note};
    });
    vm_.message_ = result.refused ? QString::fromStdString(result.note) : QStringLiteral("Override cancelled.");
    if (result.committed) vm_.persist();
    vm_.refresh();
}

QVariantList CharacterEdits::characterOverrides() const {
    QVariantList out;
    if (!vm_.document_) return out;
    for (const auto& o : activeCharacterOverrides(vm_.document_->entity())) {
        QVariantMap row;
        row["id"] = QString::fromStdString(textMember(o, "id"));
        row["stat"] = QString::fromStdString(textMember(o, "stat"));
        row["operation"] = QString::fromStdString(textMember(o, "operation"));
        row["value"] = numberMember(o, "value");
        row["label"] = QString::fromStdString(textMember(o, "label"));
        out.push_back(row);
    }
    return out;
}

void CharacterEdits::removeHitPointExcess() {
    if (!vm_.document_) return;
    const LevelRules rules = toLevelRules(vm_.effectiveRules());
    const HitPointFix r = vm_.stepResult<HitPointFix>("Hit points corrected", "hit points", {}, true,
                                                      [&](CharacterDocument& working) { return removeHitPointPlaceholder(working, vm_.content(), rules); });
    vm_.message_ = r.done ? QStringLiteral("Ten hit points taken off.") : QString::fromStdString(r.note);
    vm_.refresh();
}

QVariantMap CharacterEdits::hitPointCheck() const {
    QVariantMap out{{"known", false}, {"fromLevels", 0}, {"current", 0}, {"difference", 0}, {"canRecalculate", false}, {"text", QString()}};
    if (!vm_.document_) return out;
    const HitPointCheck check = grimoire::checkHitPoints(*vm_.document_, vm_.content(), toLevelRules(vm_.effectiveRules()));
    out["known"] = check.known;
    out["fromLevels"] = check.fromLevels;
    out["current"] = check.current;
    out["difference"] = check.difference;
    out["canRecalculate"] = check.known && check.difference != 0;
    if (!check.known) {
        out["text"] = QString::fromStdString(check.note);
    } else if (check.difference == 0) {
        out["text"] = QStringLiteral("Its levels give %1 hit points, which is the maximum it has. There is nothing to correct.").arg(check.fromLevels);
    } else {
        out["text"] =
            QStringLiteral(
                "Its levels give %1 hit points at its present Constitution, and the maximum on the sheet is %2 (%3 %4). Setting the maximum changes it to %1; "
                "what is current is kept within it.")
                .arg(check.fromLevels)
                .arg(check.current)
                .arg(std::abs(check.difference))
                .arg(check.difference > 0 ? QStringLiteral("more") : QStringLiteral("fewer"));
    }
    return out;
}

QString CharacterEdits::recalculateHitPoints() {
    if (!vm_.document_) return QStringLiteral("No character is open.");
    const LevelRules rules = toLevelRules(vm_.effectiveRules());
    const HitPointFix r = vm_.stepResult<HitPointFix>("Hit points recalculated", "hit points", {}, true, [&](CharacterDocument& working) {
        return grimoire::recalculateHitPoints(working, vm_.content(), rules);
    });
    vm_.message_ = r.done ? QStringLiteral("Maximum hit points set from the levels.") : QString::fromStdString(r.note);
    vm_.refresh();
    return r.done ? QString() : QString::fromStdString(r.note);
}

void CharacterEdits::keepHitPoints() {
    if (!vm_.document_) return;
    const HitPointFix r =
        vm_.stepResult<HitPointFix>("Hit points kept", "hit points", {}, true, [&](CharacterDocument& working) { return grimoire::keepHitPoints(working); });
    vm_.message_ = r.done ? QString() : QString::fromStdString(r.note);
    vm_.refresh();
}

QVariantList CharacterEdits::customFeatures() const {
    QVariantList out;
    if (!vm_.document_) return out;
    for (const auto& f : customFeaturesOf(vm_.document_->entity())) {
        QVariantMap m;
        m["id"] = QString::fromStdString(textMember(f, "id"));
        m["name"] = QString::fromStdString(textMember(f, "name"));
        m["description"] = QString::fromStdString(textMember(f, "description"));
        m["addedAt"] = static_cast<qlonglong>(longMember(f, "addedAt"));
        m["dm"] = f.contains("addedBy") && f["addedBy"] == "dm";   // a ruling of the DM's
        m["modes"] = modeSwitchesOf(OrderedJson::array({f}), vm_.document_->entity(), std::string());
        out << m;
    }
    return out;
}

QVariantMap CharacterEdits::newCustomTrait() const { return toVariant(newDraftTrait("", "t1")).toMap(); }

QString CharacterEdits::addCustomFeature(const QVariantMap& draftTrait) {
    if (!vm_.document_) return QStringLiteral("No character is open.");
    if (vm_.rules_->freeEditLocked()) return kHandEditLocked;
    // the form sends the modes beside the trait (AbilityModesEditor); they are not part of the trait the homebrew compiler reads
    QVariantMap trait = draftTrait;
    const std::vector<ModeEdits> modes = modesFromForm(trait.take("modes").toList());
    const OrderedJson draft = grimoire::parseJson(QJsonDocument::fromVariant(trait).toJson(QJsonDocument::Compact).toStdString());
    const QString name = draftTrait.value("name").toString().trimmed();
    if (name.isEmpty()) return QStringLiteral("Give the feature a name.");
    std::string id;
    const auto run = vm_.step("Feature added by hand: " + name.toStdString(), "features", {}, [&](CharacterDocument& working) {
        id = grimoire::addCustomFeature(working, draft, "player", QDateTime::currentMSecsSinceEpoch(), &vm_.content(), modes);
        return grimoire::state::OperationResult{!id.empty(), id.empty() ? "The feature could not be added." : ""};
    });
    vm_.message_ = run.committed ? QStringLiteral("%1 added by hand.").arg(name) : QString::fromStdString(run.note);
    vm_.refresh();
    return run.committed ? QString() : QString::fromStdString(run.note);
}

QVariantList CharacterEdits::languagesToAdd() const {
    QVariantList out;
    if (!vm_.document_) return out;
    for (const auto& [id, name] : grimoire::languagesToAdd(*vm_.document_, &vm_.content()))
        out << QVariantMap{{"id", QString::fromStdString(id)}, {"name", QString::fromStdString(name)}};
    return out;
}

QString CharacterEdits::addExtraLanguage(const QString& languageId) {
    if (!vm_.document_) return QStringLiteral("No character is open.");
    if (vm_.rules_->freeEditLocked()) return kHandEditLocked;
    std::string id;
    const auto run = vm_.step("Language added by hand", "features", {}, [&](CharacterDocument& working) {
        id = grimoire::addExtraLanguage(working, languageId.toStdString(), QDateTime::currentMSecsSinceEpoch(), &vm_.content());
        return grimoire::state::OperationResult{!id.empty(),
                                                id.empty() ? "That language cannot be added: it is already spoken, or it is not one a character picks." : ""};
    });
    vm_.message_ = run.committed ? QStringLiteral("Language added.") : QString::fromStdString(run.note);
    vm_.refresh();
    return run.committed ? QString() : QString::fromStdString(run.note);
}

QString CharacterEdits::addRuling(const QVariantMap& draftTrait, const QString& unit, int rounds, const QStringList&) {
    if (!vm_.document_) return QStringLiteral("No character is open.");
    const QString name = draftTrait.value("name").toString().trimmed();
    if (name.isEmpty()) return QStringLiteral("Give the ruling a name.");
    if (unit == QStringLiteral("rounds") && rounds < 1) return QStringLiteral("Say how many rounds it lasts.");
    const OrderedJson draft = grimoire::parseJson(QJsonDocument::fromVariant(draftTrait).toJson(QJsonDocument::Compact).toStdString());
    const auto span = rulingSpan(unit, rounds);
    std::string id;
    const auto run = vm_.step("DM ruling: " + name.toStdString(), "features", {}, [&](CharacterDocument& working) {
        id = grimoire::addRuling(working, draft, span, QDateTime::currentMSecsSinceEpoch(), &vm_.content());
        return grimoire::state::OperationResult{!id.empty(), id.empty() ? "The ruling could not be added." : ""};
    });
    vm_.message_ = run.committed ? QStringLiteral("Ruling “%1” applied.").arg(name) : QString::fromStdString(run.note);
    vm_.refresh();
    return run.committed ? QString() : QString::fromStdString(run.note);
}

QVariantList CharacterEdits::previewRuling(const QVariantMap& draftTrait, const QString& unit, int rounds, const QStringList&) const {
    if (!vm_.document_) return {};
    if (draftTrait.value("name").toString().trimmed().isEmpty()) return {};
    const OrderedJson draft = grimoire::parseJson(QJsonDocument::fromVariant(draftTrait).toJson(QJsonDocument::Compact).toStdString());
    const auto span = rulingSpan(unit, rounds);
    try {
        const SimulationResult result =
            simulate(*vm_.document_, &vm_.content(), [&](CharacterDocument& doc) { grimoire::addRuling(doc, draft, span, 0, &vm_.content()); });
        return toVariantRows(buildBackgroundSwapPreviewRows(result));
    } catch (const std::exception&) {   // stored data of the wrong kind: no preview
        return {};
    }
}

QString CharacterEdits::removeCustomFeature(const QString& id) {
    if (!vm_.document_) return QStringLiteral("No character is open.");
    if (vm_.rules_->freeEditLocked()) {
        // the lock is the DM's: what the DM put on may come off
        bool dm = false;
        for (const auto& f : customFeaturesOf(vm_.document_->entity()))
            dm = dm || (textMember(f, "id") == id.toStdString() && f.contains("addedBy") && f["addedBy"] == "dm");
        if (!dm) return kHandEditLocked;
    }
    const auto run = vm_.step("Hand-added feature removed", "features", {}, [&](CharacterDocument& working) {
        const bool removed = grimoire::removeCustomFeature(working, id.toStdString(), &vm_.content());
        return grimoire::state::OperationResult{removed, removed ? "" : "That feature is no longer on the sheet."};
    });
    vm_.message_ = run.committed ? QStringLiteral("Feature removed.") : QString::fromStdString(run.note);
    vm_.refresh();
    return run.committed ? QString() : QString::fromStdString(run.note);
}
