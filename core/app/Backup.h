#pragma once
// A whole-app backup (D3): the phone app's .grimoire-pack with packType "backup" (src/engine/backup.ts), so a backup made on either app restores on
// the other. The desktop's own parts (campaigns, rule profiles, records of the person's own categories) go in a top-level "desktop" member, which
// the phone ignores; never a top-level genericDefinitions, which a phone build older than the phone app refuses as a whole file. A newer phone
// writes them at the top level of its own backups; readBackupChecked reads both.
#include "core/io/CharacterDocument.h"
#include "core/storage/HomebrewLibrary.h"

#include <cstdint>
#include <string>
#include <vector>

namespace grimoire {

struct BackupInput {
    std::vector<std::string> characterDocuments;   // kept document texts
    std::vector<HomebrewRecord> homebrew;
    OrderedJson campaigns = nullptr;               // CampaignBook::toJson()
    std::vector<std::string> ruleProfiles;         // raw record texts
    std::string appVersion;
    int64_t nowMs = 0;
};
// `charactersLeftOut`, when given, receives how many kept documents could not be read and so are not in the file: the caller says so, not "all backed up".
std::string writeBackup(const BackupInput& input, int* charactersLeftOut = nullptr);

struct BackupContents {
    std::string error;                             // non-empty: not a backup this version reads (nothing else is set)
    std::vector<CharacterDocument> characters;
    std::vector<std::string> characterProblems;    // "<name or id>: <why>" for a character that cannot be read
    std::string homebrewPackText;                  // the file as a package for the import review: the desktop's own records back at the top level
    OrderedJson campaigns = nullptr;               // desktop.campaigns, or null (a phone backup from before 2026-12-24)
    std::vector<OrderedJson> ruleProfiles;         // desktop.ruleProfiles
    std::vector<std::string> looseFights;          // names of a phone's prepared fights of no campaign (desktop.looseFights): no place for them here
    int64_t createdAtMs = 0;
};
BackupContents readBackup(const std::string& text);

} // namespace grimoire
