// CharacterViewModel, what a campaign allows: the campaigns the open character (or the Builder's draft) is in, whether they allow content it
// takes and telling them when it is taken anyway, and setting a draft aside. Making a character and the draft are CharacterCreation's.
#include "ui/CharacterViewModelParts.h"
#include "core/io/JsonMembers.h"
#include "core/io/JsonParse.h"
#include "ui/CampaignViewModel.h"

using namespace grimoire;

// ── a new character ──────────────────────────────────────────────────────────────────────────────────────────────────────────

grimoire::ContentAsk CharacterViewModel::campaignAsk() const {
    const auto allowAll = [](const std::string&, const std::string&) { return ContentPermission{}; };
    if (!document_ || !ContentService::instance().library()) return allowAll;
    const QString path = LiveSession::campaignsPath();
    if (path.isEmpty()) return allowAll;
    QFile in(path);
    if (!in.open(QIODevice::ReadOnly)) return allowAll;
    try {
        CampaignBook book = CampaignBook::fromJson(grimoire::parseJson(in.readAll().toStdString()));
        auto installed = ContentService::instance().library()->listInstalledPackages();
        if (drafting_ && !creationCampaignId_.isEmpty()) {
            return [book, installed, campaign = creationCampaignId_.toStdString()](const std::string& type, const std::string& id) {
                return contentPermissionInCampaign(book, installed, campaign, type, id);
            };
        }
        return [book, installed, character = document_->id()](const std::string& type, const std::string& id) {
            return contentPermissionFor(book, installed, character, type, id);
        };
    } catch (const std::exception&) {
        return allowAll;   // an unreadable campaign file asks nothing
    }
}

grimoire::ContentPermission CharacterViewModel::campaignPermission(const std::string& type, const std::string& id) const { return campaignAsk()(type, id); }

QObject* CharacterViewModel::campaigns() const { return campaigns_; }
void CharacterViewModel::setCampaigns(QObject* campaigns) {
    campaigns_ = qobject_cast<CampaignViewModel*>(campaigns);
    emit changed();
}

QString CharacterViewModel::recordName(const std::string& type, const std::string& id) const {
    const std::string ruleset = document_ ? textMember(document_->entity(), "rulesetId") : std::string();
    const OrderedJson* record = type == "spell"   ? content().findSpell(id, ruleset)
                                : type == "feat"  ? content().findFeat(id, ruleset)
                                : type == "class" ? content().findClass(id)
                                : type == "item"  ? content().find(id)
                                                  : content().findRecord(type, id);
    return record ? QString::fromStdString(textMember(*record, "name", id)) : QString::fromStdString(id);
}

void CharacterViewModel::noteNotAllowed(const grimoire::ContentPermission& permission, const QString& contentName) {
    if (permission.allowed) return;
    message_ += (message_.isEmpty() ? QString() : QStringLiteral(" ")) + QStringLiteral("Not allowed by %1").arg(QString::fromStdString(permission.message));
    if (drafting_ || !campaigns_ || !document_) return;
    message_ += QStringLiteral(" The campaign's session log says so.");
    const QString line =
        QStringLiteral("%1 took %2, which this campaign's package rules do not allow.").arg(QString::fromStdString(document_->name()), contentName);
    for (const auto& id : permission.campaignIds) campaigns_->addSessionLogEntry(QString::fromStdString(id), QStringLiteral("note"), line);
}

void CharacterViewModel::dropDraft() {
    if (!drafting_) return;
    document_ = std::move(savedDocument_);
    savedDocument_.reset();
    drafting_ = false;
}
