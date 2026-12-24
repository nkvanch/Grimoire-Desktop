#include "ui/BackupViewModel.h"
#include "core/io/JsonMembers.h"

#include "ui/CampaignViewModel.h"
#include "ui/CharacterViewModel.h"
#include "ui/ContentService.h"
#include "core/homebrew/ImportReview.h"
#include "core/homebrew/Pictures.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QFile>
#include <QSaveFile>

using grimoire::OrderedJson;

namespace {
QString pathOf(const QUrl& file) { return file.isLocalFile() ? file.toLocalFile() : file.toString(); }
QString plural(int n, const char* one, const char* many) { return QStringLiteral("%1 %2").arg(n).arg(QString::fromLatin1(n == 1 ? one : many)); }
}   // namespace

BackupViewModel::BackupViewModel(QObject* parent) : QObject(parent) {}
BackupViewModel::~BackupViewModel() = default;

QObject* BackupViewModel::character() const { return character_; }
void BackupViewModel::setCharacter(QObject* vm) {
    character_ = qobject_cast<CharacterViewModel*>(vm);
    emit changed();
}
QObject* BackupViewModel::campaigns() const { return campaigns_; }
void BackupViewModel::setCampaigns(QObject* vm) {
    campaigns_ = qobject_cast<CampaignViewModel*>(vm);
    emit changed();
}

QString BackupViewModel::exportTo(const QUrl& file) {
    grimoire::BackupInput in;
    if (character_) {
        in.characterDocuments = character_->kept()->keptDocuments();
        in.ruleProfiles = character_->kept()->ruleProfileTexts();
    }
    if (auto* library = ContentService::instance().library()) in.homebrew = library->list();
    if (campaigns_) in.campaigns = campaigns_->bookJsonWithPictures();
    in.appVersion = QCoreApplication::applicationVersion().toStdString();
    in.nowMs = QDateTime::currentMSecsSinceEpoch();

    QSaveFile out(pathOf(file));   // written whole or not at all: a full disk never leaves a cut-short file reported as a backup
    if (!out.open(QIODevice::WriteOnly)) return QStringLiteral("Could not write %1").arg(pathOf(file));
    int leftOut = 0;
    const std::string written = grimoire::writeBackup(in, &leftOut);
    out.write(QByteArray::fromStdString(written));
    if (!out.commit()) return QStringLiteral("Could not write %1: %2").arg(pathOf(file), out.errorString());
    const int campaignCount = campaigns_ ? static_cast<int>(grimoire::arrayOrEmpty(campaigns_->bookJson(), "campaigns").size()) : 0;
    message_ = QStringLiteral("Backed up %1, %2 and %3.")
                   .arg(plural(static_cast<int>(in.characterDocuments.size()) - leftOut, "character", "characters"),
                        plural(static_cast<int>(in.homebrew.size()), "homebrew record", "homebrew records"), plural(campaignCount, "campaign", "campaigns"));
    if (leftOut > 0)
        message_ += QStringLiteral(" %1 could not be read and %2 not in the backup.")
                        .arg(plural(leftOut, "character", "characters"), leftOut == 1 ? QStringLiteral("is") : QStringLiteral("are"));
    if (const std::string warning = grimoire::pictureWarning(grimoire::pictureBytesInText(written)); !warning.empty())
        message_ += QStringLiteral(" ") + QString::fromStdString(warning);
    emit changed();
    return {};
}

QVariantMap BackupViewModel::review(const QUrl& file) {
    cancel();
    QVariantMap out;
    out["ok"] = false;
    QFile in(pathOf(file));
    if (!in.open(QIODevice::ReadOnly)) {
        out["error"] = QStringLiteral("Could not open %1").arg(pathOf(file));
        return out;
    }
    const std::string text = in.readAll().toStdString();
    grimoire::BackupContents contents = grimoire::readBackup(text);
    if (!contents.error.empty()) {
        out["error"] = QString::fromStdString(contents.error);
        return out;
    }
    QString why;
    auto homebrew = HomebrewViewModel::makeReview(contents.homebrewPackText, ids_, &why, true);   // a backup: no size limit (finding 8)
    if (!homebrew) {
        out["error"] = why;
        return out;
    }
    if (homebrew->review->blocked()) {
        out["error"] = QString::fromStdString(homebrew->review->preview().blocking.front());
        return out;
    }

    QVariantList characters;
    for (const auto& c : contents.characters) {
        const int64_t kept = character_ ? character_->kept()->keptUpdatedAt(c.id()) : 0;
        const QString status = kept == 0                            ? QStringLiteral("new")
                               : kept * 1000 > contents.createdAtMs ? QStringLiteral("replaces_newer")
                                                                    : QStringLiteral("replaces");
        characters << QVariantMap{{"id", QString::fromStdString(c.id())}, {"name", QString::fromStdString(c.name())}, {"status", status}};
    }
    QStringList problems;
    for (const auto& p : contents.characterProblems) problems << QString::fromStdString(p);
    const auto& preview = homebrew->review->preview();
    homebrew->review->chooseAll(grimoire::ImportChoice::Replace);   // what "Replace mine", the default, would change for the records in use

    out["pictureWarning"] = QString::fromStdString(grimoire::pictureWarning(grimoire::pictureBytesInText(text)));
    out["ok"] = true;
    out["characters"] = characters;
    out["characterProblems"] = problems;
    // inUse: records a replacement would change for characters or saved fights that use them (the review says so before Restore)
    out["homebrew"] = QVariantMap{{"records", static_cast<int>(preview.entries.size())},
                                  {"conflicts", static_cast<int>(preview.conflicts.size())},
                                  {"inUse", static_cast<int>(homebrew->review->replacementsInUse().size())}};
    out["campaigns"] = contents.campaigns.is_object() ? static_cast<int>(grimoire::arrayOrEmpty(contents.campaigns, "campaigns").size()) : 0;
    out["ruleProfiles"] = static_cast<int>(contents.ruleProfiles.size());
    contents_ = std::move(contents);
    homebrew_ = std::move(homebrew);
    return out;
}

QString BackupViewModel::restore(bool replaceHomebrew, const QVariantMap& characterChoices) {
    if (!contents_ || !homebrew_) return QStringLiteral("Open a backup to review first.");
    added_.clear();
    // the homebrew first, all or nothing (the import review); then the characters, rule profiles and campaigns
    auto& review = *homebrew_->review;
    review.chooseAll(replaceHomebrew ? grimoire::ImportChoice::Replace : grimoire::ImportChoice::KeepLocal);
    if (review.needsAcknowledgement()) review.acknowledgeInUse(true);   // the review dialog says which characters use a replaced record
    if (!review.preview().entries.empty()) {
        const auto result = review.confirm();
        using Outcome = grimoire::ImportReview::Outcome;
        if (result.outcome != Outcome::Committed && result.outcome != Outcome::AlreadyCommitted) return QString::fromStdString(result.message);
        auto& service = ContentService::instance();
        service.reloadHomebrew();
        service.announce();
    }
    int characters = 0, copies = 0;
    QStringList notRestored;
    if (character_) {
        for (const auto& c : contents_->characters) {
            const QString id = QString::fromStdString(c.id());
            const bool here = character_->kept()->keptUpdatedAt(c.id()) != 0;
            const bool asCopy = here && characterChoices.value(id).toString() == QLatin1String("copy");
            const QString copy = asCopy ? character_->kept()->keepRestoredCopy(c) : QString();
            if (asCopy ? copy.isEmpty() : !character_->kept()->keepRestored(c)) {
                notRestored << QString::fromStdString(c.name());
                continue;
            }
            ++characters;
            if (asCopy) ++copies;
            if (asCopy || !here) added_ << (asCopy ? copy : id);
        }
        for (const auto& r : contents_->ruleProfiles)
            if (!character_->kept()->keepRestoredRuleProfile(r))
                notRestored << QString::fromStdString(grimoire::textMember(r, "name", grimoire::textMember(r, "id")));
    }
    int campaigns = 0;
    if (campaigns_ && contents_->campaigns.is_object()) campaigns = campaigns_->mergeBook(contents_->campaigns);
    message_ = QStringLiteral("Restored %1 and %2.")
                   .arg(plural(characters, "character", "characters") +
                            (copies > 0 ? QStringLiteral(" (%1 as %2)")
                                              .arg(plural(copies, "copy", "copies"),
                                                   copies == 1 ? QStringLiteral("a second character") : QStringLiteral("second characters"))
                                        : QString()),
                        plural(campaigns, "campaign", "campaigns"));
    if (!notRestored.isEmpty())
        message_ += QStringLiteral(" Not restored: %1. They could not be saved on this computer, so keep the backup and try again.")
                        .arg(notRestored.join(QStringLiteral(", ")));
    QStringList loose;
    for (const auto& name : contents_->looseFights) loose << QString::fromStdString(name);
    if (!loose.isEmpty())
        message_ += QStringLiteral(" Left in the backup: %1. A fight here belongs to a campaign, and the phone had these in none.")
                        .arg(loose.join(QStringLiteral(", ")));
    cancel();
    emit changed();
    return {};
}

QString BackupViewModel::deleteRestoredAdditions() {
    if (!character_) return QStringLiteral("Characters are not kept on this computer right now.");
    QStringList problems;
    for (const QString& id : added_)
        if (const QString why = character_->kept()->deleteStored(id); !why.isEmpty()) problems << why;
    const int deleted = static_cast<int>(added_.size()) - static_cast<int>(problems.size());
    added_.clear();
    message_ = QStringLiteral("Deleted the %1 the restore added. A copy of each is in the deleted characters' folder.")
                   .arg(plural(deleted, "character", "characters"));
    if (!problems.isEmpty()) message_ += QStringLiteral(" ") + problems.join(QStringLiteral(" "));
    emit changed();
    return problems.isEmpty() ? QString() : problems.join(QStringLiteral(" "));
}

void BackupViewModel::cancel() {
    if (homebrew_ && homebrew_->review) homebrew_->review->cancel();
    homebrew_.reset();
    contents_.reset();
}
