// The open character's content against what is installed (CharacterVersions.h): what refresh() found, the preview of pinning it to the
// installed versions, and pinning it.
#include "ui/CharacterVersions.h"
#include "ui/CharacterViewModelParts.h"
#include "core/io/JsonMembers.h"

using namespace grimoire;

CharacterVersions::CharacterVersions(CharacterViewModel& vm) : QObject(&vm), vm_(vm) {
    connect(&vm, &CharacterViewModel::changed, this, &CharacterVersions::changed);
}

QVariantMap CharacterVersions::upgradePreview() const {
    QVariantMap out;
    QVariantList differences;
    for (const QString& line : versionDifferences_) differences.push_back(line);
    out["differences"] = differences;
    out["needed"] = !versionDifferences_.isEmpty();
    out["pinned"] = versionsPinned_;
    out["effects"] = QVariantList();
    out["canApprove"] = false;
    out["refusal"] = QString();
    if (!vm_.document_) return out;
    // what the sheet would show if the installed versions were used: the numbers under the pinned content against the numbers under the installed
    SimulationResult change{*vm_.document_, *vm_.document_, recomputeDerived(*vm_.document_, &vm_.content()),
                            recomputeDerived(*vm_.document_, &vm_.installed_)};
    out["effects"] = toVariantRows(buildBackgroundSwapPreviewRows(change));
    // and whether the pinned result would pass the same checks as any step, on a copy
    grimoire::state::StateService scratch;
    installStateValidation(scratch);
    CharacterDocument copy = *vm_.document_;
    try {
        grimoire::MemoryRevisionStore throwaway;   // a look keeps nothing: the texts the lock would name go to a store that is dropped
        const DependencyLock now = currentLockFor(copy.entity(), vm_.installed_, RulesetService::instance().catalog(), vm_.operationRegistry(),
                                                  QDateTime::currentSecsSinceEpoch(), &throwaway);
        const auto r = scratch.run(copy, "Versions pinned", "other", [&](CharacterDocument& working) {
            attachLock(working, now);
            return grimoire::state::OperationResult{true, std::string()};
        });
        out["canApprove"] = !r.refused;
        out["refusal"] = QString::fromStdString(r.note);
    } catch (const std::exception& e) {
        out["refusal"] = QStringLiteral("The versions could not be kept: %1").arg(e.what());
    }
    return out;
}

void CharacterVersions::pinToInstalled() {
    if (!vm_.document_) return;
    DependencyLock now;
    try {
        now = currentLockFor(vm_.document_->entity(), vm_.installed_, RulesetService::instance().catalog(), vm_.operationRegistry(),
                             QDateTime::currentSecsSinceEpoch(), &vm_.revisions());
    } catch (const std::exception& e) {
        vm_.message_ = QStringLiteral("The versions could not be kept: %1").arg(e.what());
        vm_.refresh();
        return;
    }
    vm_.step("Versions pinned", "other", {}, [&](CharacterDocument& working) {
        attachLock(working, now);
        return grimoire::state::OperationResult{true, std::string()};
    });
    vm_.message_ = QStringLiteral("This character is now pinned to the installed versions.");
    vm_.refresh();
}

// what the character was resolved with against what is installed: told, never applied (ADR-005); and what it needs that is not here or not right:
// content not installed, packs it is short of, what validation finds
void CharacterVersions::refresh(const OrderedJson& entity) {
    const auto report = lockReport(entity, vm_.installed_, RulesetService::instance().catalog(), vm_.operationRegistry());
    versionsPinned_ = pinnedLockOf(entity).has_value();
    versionNotice_.clear();
    QStringList& notices = versionDifferences_;
    notices.clear();
    for (const auto& m : report) {   // what differs from what is installed, unless the resolution says it better below
        const bool said = std::any_of(vm_.resolution_.issues.begin(), vm_.resolution_.issues.end(), [&](const auto& i) { return i.key == m.key; });
        if (!said) notices << QString::fromStdString(m.message);
    }
    for (const auto& i : vm_.resolution_.issues) notices << QString::fromStdString(i.message);   // what could not be resolved exactly
    unavailableContent_.clear();
    QStringList unavailable;
    for (const auto& i : vm_.resolution_.issues) {
        if (i.kind == grimoire::ResolutionIssueKind::NotPinned) continue;   // not unavailable: never pinned
        QVariantMap row;
        row["key"] = QString::fromStdString(i.key);
        row["revision"] = QString::fromStdString(i.revision);
        row["reason"] = i.kind == grimoire::ResolutionIssueKind::RevisionMissing ? QStringLiteral("the pinned revision is not kept")
                                                                                 : QStringLiteral("the pinned revision is damaged");
        row["installedShown"] = i.substituted;
        unavailableContent_.push_back(row);
        unavailable << QStringLiteral("%1 (expected %2)").arg(QString::fromStdString(i.key), QString::fromStdString(i.revision.substr(0, 19)));
    }
    unavailableContentText_ =
        unavailable.isEmpty()
            ? QString()
            : QStringLiteral("Unavailable pinned content: %1. Automatic steps that need it are off; the installed version, where shown, is for looking at "
                             "and is not the pinned one. The sheet can still be viewed and played by hand.")
                  .arg(unavailable.join(QStringLiteral(", ")));
    if (!notices.isEmpty()) {
        versionNotice_ = notices.front();
        if (notices.size() > 1) versionNotice_ += QStringLiteral(" (and %1 more)").arg(notices.size() - 1);
    }
    // content the character refers to that is not installed: reported, never removed from the character
    missingContent_.clear();
    for (const auto& ref : unresolvedReferences(entity, vm_.content())) {
        missingContent_ << QStringLiteral("%1 \u201C%2\u201D").arg(QString::fromStdString(ref.type), QString::fromStdString(ref.id));
    }
    // packs this character needs: what it remembers from before and what the installed content says it uses now
    try {
        packShortfalls_.clear();
        for (const auto& s :
             grimoire::packShortfalls(mergeRequiredPacks(storedRequiredPacks(entity), requiredPacksFor(entity, vm_.content())), vm_.content())) {
            packShortfalls_.push_back(
                QVariantMap{{"id", QString::fromStdString(s.id)}, {"text", QString::fromStdString(s.text)}, {"problem", QString::fromStdString(s.problem)}});
        }
        issues_.clear();
        for (const auto& i : validateCharacter(entity, vm_.content())) {
            issues_.push_back(QVariantMap{{"severity", QString::fromStdString(i.severity)},
                                          {"code", QString::fromStdString(i.code)},
                                          {"message", QString::fromStdString(i.message)},
                                          {"suggestedFix", QString::fromStdString(i.suggestedFix)}});
        }
    } catch (const std::exception&) {   // a character file with something of the wrong kind: no banner and no list, the sheet still opens
        packShortfalls_.clear();
        issues_.clear();
    }
}
