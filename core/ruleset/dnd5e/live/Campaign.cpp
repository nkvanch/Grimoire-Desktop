#include "core/ruleset/dnd5e/live/Campaign.h"
#include "core/io/JsonMembers.h"
#include "core/io/UnknownMembers.h"

#include <algorithm>

namespace grimoire {

namespace {

std::string trimmed(const std::string& s) {
    const auto a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return {};
    const auto b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}

} // namespace

std::string CampaignBook::create(const std::string& name, int64_t now) {
    Campaign c;
    c.id = "camp" + std::to_string(next_++);
    c.name = trimmed(name).empty() ? "New campaign" : trimmed(name);
    c.updatedAt = now;
    campaigns.push_back(c);
    return c.id;
}

bool CampaignBook::remove(const std::string& id) {
    auto it = std::find_if(campaigns.begin(), campaigns.end(), [&](const Campaign& c) { return c.id == id; });
    if (it == campaigns.end()) return false;
    campaigns.erase(it);
    if (activeId == id) activeId.clear();
    return true;
}

int CampaignBook::merge(const CampaignBook& incoming) {
    // campaign ids are counted per computer, so another computer's "camp1" is not this one's: a campaign never replaces another
    auto asJson = [](const Campaign& c) {
        CampaignBook one;
        one.campaigns.push_back(c);
        return one.toJson()["campaigns"][0];
    };
    auto taken = [&](const std::string& id) { return find(id) != nullptr; };
    next_ = std::max(next_, incoming.next_);
    int count = 0;
    for (Campaign c : incoming.campaigns) {
        const Campaign* mine = find(c.id);
        if (mine && asJson(*mine) == asJson(c)) continue;   // already here as it is
        if (mine) {
            // a changed one keeps its place: the backup's goes beside it, told apart by its name, and once however often the backup is restored
            static const std::string mark = " (copy)";
            if (mine->name == c.name && !c.name.ends_with(mark)) c.name += mark;
            const bool restoredBefore = std::any_of(campaigns.begin(), campaigns.end(), [&](const Campaign& kept) {
                c.id = kept.id;
                return asJson(kept) == asJson(c);
            });
            if (restoredBefore) continue;
        }
        if (mine || c.id.empty()) {
            do c.id = "camp" + std::to_string(next_++);
            while (taken(c.id));
        }
        campaigns.push_back(c);
        ++count;
    }
    return count;
}

bool CampaignBook::setActive(const std::string& id) {
    if (!id.empty() && !find(id)) return false;
    activeId = id;
    return true;
}

const Campaign* CampaignBook::activeOrRecent() const {
    if (const Campaign* marked = activeId.empty() ? nullptr : find(activeId)) return marked;
    const Campaign* recent = nullptr;
    for (const auto& c : campaigns)
        if (!recent || c.updatedAt > recent->updatedAt) recent = &c;
    return recent;
}

Campaign* CampaignBook::find(const std::string& id) {
    for (auto& c : campaigns) {
        if (c.id == id) return &c;
    }
    return nullptr;
}

const Campaign* CampaignBook::find(const std::string& id) const {
    for (const auto& c : campaigns) {
        if (c.id == id) return &c;
    }
    return nullptr;
}

bool CampaignBook::rename(const std::string& id, const std::string& name, int64_t now) {
    Campaign* c = find(id);
    if (!c || trimmed(name).empty()) return false;
    c->name = trimmed(name);
    c->updatedAt = now;
    return true;
}

bool CampaignBook::setDescription(const std::string& id, const std::string& text, int64_t now) {
    Campaign* c = find(id);
    if (!c) return false;
    c->description = text;
    c->updatedAt = now;
    return true;
}

bool CampaignBook::setNotes(const std::string& id, const std::string& text, int64_t now) {
    Campaign* c = find(id);
    if (!c) return false;
    c->notes = text;
    c->updatedAt = now;
    return true;
}

bool CampaignBook::setRules(const std::string& id, const OrderedJson& rules, int64_t now) {
    Campaign* c = find(id);
    if (!c) return false;
    c->rules = rules.is_object() ? rules : OrderedJson::object();
    c->updatedAt = now;
    return true;
}

bool CampaignBook::setDmDevice(const std::string& id, const std::string& deviceId, const std::string& deviceKey, int64_t now) {
    Campaign* c = find(id);
    if (!c) return false;
    c->dmDeviceId = deviceId;
    c->dmDeviceKey = deviceKey;
    c->updatedAt = now;
    return true;
}

bool CampaignBook::setRulesetLock(const std::string& id, const std::string& rulesetId, const std::string& revision, int64_t now) {
    Campaign* c = find(id);
    if (!c) return false;
    c->lockedRulesetId = rulesetId;
    c->lockedRulesetRevision = rulesetId.empty() ? std::string() : revision;
    c->updatedAt = now;
    return true;
}

std::string campaignRulesetNotice(const std::string& campaignRulesetId, const std::string& characterRulesetId, const RulesetCatalog& rulesets) {
    if (campaignRulesetId.empty() || characterRulesetId.empty() || campaignRulesetId == characterRulesetId) return std::string();
    const auto label = [&](const std::string& id) {
        const RulesetDeclaration* declared = rulesets.find(id);
        return declared && !declared->label.empty() ? declared->label : id;
    };
    return "Another rules version: the campaign plays " + label(campaignRulesetId) + ", this character " + label(characterRulesetId) + ".";
}

std::string CampaignBook::addQuest(const std::string& id, const std::string& title, int64_t now) {
    Campaign* c = find(id);
    if (!c || trimmed(title).empty()) return {};
    Quest q;
    q.id = "quest" + std::to_string(next_++);
    q.title = trimmed(title);
    q.updatedAt = now;
    c->quests.push_back(q);
    c->updatedAt = now;
    return q.id;
}

bool CampaignBook::updateQuest(const std::string& id, const std::string& questId, const std::string& title, const std::string& status, const std::string& notes,
                               int64_t now) {
    Campaign* c = find(id);
    if (!c) return false;
    auto it = std::find_if(c->quests.begin(), c->quests.end(), [&](const Quest& q) { return q.id == questId; });
    if (it == c->quests.end() || trimmed(title).empty()) return false;
    it->title = trimmed(title);
    it->status = status.empty() ? "active" : status;
    it->notes = notes;
    it->updatedAt = now;
    c->updatedAt = now;
    return true;
}

bool CampaignBook::removeQuest(const std::string& id, const std::string& questId, int64_t now) {
    Campaign* c = find(id);
    if (!c) return false;
    auto it = std::find_if(c->quests.begin(), c->quests.end(), [&](const Quest& q) { return q.id == questId; });
    if (it == c->quests.end()) return false;
    c->quests.erase(it);
    c->updatedAt = now;
    return true;
}

std::string CampaignBook::addSessionLogEntry(const std::string& id, const std::string& kind, const std::string& text, int64_t now) {
    Campaign* c = find(id);
    if (!c || trimmed(text).empty()) return {};
    SessionLogEntry e;
    e.id = "log" + std::to_string(next_++);
    e.kind = kind.empty() ? "note" : kind;
    e.text = trimmed(text);
    e.at = now;
    c->sessionLog.push_back(e);
    c->updatedAt = now;
    return e.id;
}

bool CampaignBook::removeSessionLogEntry(const std::string& id, const std::string& entryId, int64_t now) {
    Campaign* c = find(id);
    if (!c) return false;
    auto it = std::find_if(c->sessionLog.begin(), c->sessionLog.end(), [&](const SessionLogEntry& e) { return e.id == entryId; });
    if (it == c->sessionLog.end()) return false;
    c->sessionLog.erase(it);
    c->updatedAt = now;
    return true;
}

bool CampaignBook::addMember(const std::string& id, const std::string& characterId, int64_t now) {
    Campaign* c = find(id);
    if (!c || characterId.empty()) return false;
    if (std::find(c->party.begin(), c->party.end(), characterId) != c->party.end()) return false;
    c->party.push_back(characterId);
    c->updatedAt = now;
    return true;
}

bool CampaignBook::removeMember(const std::string& id, const std::string& characterId, int64_t now) {
    Campaign* c = find(id);
    if (!c) return false;
    auto it = std::find(c->party.begin(), c->party.end(), characterId);
    if (it == c->party.end()) return false;
    c->party.erase(it);
    c->updatedAt = now;
    return true;
}

RemovalImpact CampaignBook::impactOfRemoving(const std::string& characterId) const {
    RemovalImpact impact;
    for (const auto& c : campaigns) {
        if (std::find(c.party.begin(), c.party.end(), characterId) != c.party.end()) impact.parties.emplace_back(c.id, c.name);
        for (const auto& e : c.encounters) {
            if (!e.data.is_object() || !e.data.contains("combatants") || !e.data["combatants"].is_array()) continue;
            for (const auto& combatant : e.data["combatants"]) {
                if (combatant.is_object() && textMember(combatant, "kind") == "player" && textMember(combatant, "refId") == characterId) {
                    ++impact.savedFights;
                    break;
                }
            }
        }
    }
    return impact;
}

std::vector<std::string> CampaignBook::removeFromParties(const std::string& characterId, int64_t now) {
    std::vector<std::string> from;
    for (auto& c : campaigns) {
        if (removeMember(c.id, characterId, now)) from.push_back(c.id);
    }
    return from;
}

std::string CampaignBook::saveEncounter(const std::string& id, const std::string& name, const OrderedJson& encounter, int64_t now) {
    Campaign* c = find(id);
    if (!c) return {};
    SavedEncounter e;
    e.id = "enc" + std::to_string(next_++);
    std::string base = trimmed(name).empty() ? "Encounter" : trimmed(name);
    // a name already used in this campaign gets a number
    std::string unique = base;
    for (int n = 2;; ++n) {
        const bool taken = std::any_of(c->encounters.begin(), c->encounters.end(), [&](const SavedEncounter& x) { return x.name == unique; });
        if (!taken) break;
        unique = base + " " + std::to_string(n);
    }
    e.name = unique;
    e.savedAt = now;
    e.data = encounter;
    if (encounter.is_object()) {
        e.round = intMember(encounter, "round", 1);
        if (encounter.contains("combatants") && encounter["combatants"].is_array()) e.combatants = static_cast<int>(encounter["combatants"].size());
    }
    c->encounters.push_back(e);
    c->updatedAt = now;
    return e.id;
}

bool CampaignBook::updateEncounter(const std::string& id, const std::string& encounterId, const std::string& name, const std::string& notes,
                                   const OrderedJson& encounter, int64_t now) {
    Campaign* c = find(id);
    if (!c) return false;
    for (auto& e : c->encounters) {
        if (e.id != encounterId) continue;
        if (!e.prepared) return false;
        if (!trimmed(name).empty()) e.name = trimmed(name);
        e.notes = notes;
        e.data = encounter;
        e.combatants = encounter.is_object() && encounter.contains("combatants") && encounter["combatants"].is_array()
                           ? static_cast<int>(encounter["combatants"].size())
                           : 0;
        e.savedAt = now;
        c->updatedAt = now;
        return true;
    }
    return false;
}

bool CampaignBook::removeEncounter(const std::string& id, const std::string& encounterId, int64_t now) {
    Campaign* c = find(id);
    if (!c) return false;
    auto it = std::find_if(c->encounters.begin(), c->encounters.end(), [&](const SavedEncounter& e) { return e.id == encounterId; });
    if (it == c->encounters.end()) return false;
    c->encounters.erase(it);
    c->updatedAt = now;
    return true;
}

OrderedJson CampaignBook::toJson() const {
    OrderedJson out = OrderedJson::object();
    out["next"] = next_;
    if (!activeId.empty()) out["activeCampaignId"] = activeId;
    restoreUnknownMembers(out, extra);
    OrderedJson list = OrderedJson::array();
    for (const auto& c : campaigns) {
        OrderedJson j = OrderedJson::object();
        j["id"] = c.id;
        j["name"] = c.name;
        j["description"] = c.description;
        j["notes"] = c.notes;
        j["party"] = c.party;
        restoreUnknownEntries(j, "party", c.partyExtra);
        j["rules"] = c.rules;
        if (!c.lockedRulesetId.empty()) j["rulesetLock"] = OrderedJson{{"id", c.lockedRulesetId}, {"revision", c.lockedRulesetRevision}};
        if (!c.dmDeviceId.empty()) j["dmDeviceId"] = c.dmDeviceId;
        if (!c.dmDeviceKey.empty()) j["dmDeviceKey"] = c.dmDeviceKey;
        j["updatedAt"] = c.updatedAt;
        restoreUnknownMembers(j, c.extra);
        OrderedJson encounters = OrderedJson::array();
        for (const auto& e : c.encounters) {
            OrderedJson saved =
                OrderedJson{{"id", e.id}, {"name", e.name}, {"combatants", e.combatants}, {"round", e.round}, {"savedAt", e.savedAt}, {"data", e.data}};
            if (e.prepared) saved["prepared"] = true;
            if (!e.notes.empty()) saved["notes"] = e.notes;
            restoreUnknownMembers(saved, e.extra);
            encounters.push_back(saved);
        }
        j["encounters"] = encounters;
        OrderedJson quests = OrderedJson::array();
        for (const auto& q : c.quests) {
            OrderedJson saved = OrderedJson{{"id", q.id}, {"title", q.title}, {"status", q.status}, {"notes", q.notes}, {"updatedAt", q.updatedAt}};
            restoreUnknownMembers(saved, q.extra);
            quests.push_back(saved);
        }
        j["quests"] = quests;
        OrderedJson sessionLog = OrderedJson::array();
        for (const auto& e : c.sessionLog) {
            OrderedJson saved = OrderedJson{{"id", e.id}, {"kind", e.kind}, {"text", e.text}, {"at", e.at}};
            restoreUnknownMembers(saved, e.extra);
            sessionLog.push_back(saved);
        }
        j["sessionLog"] = sessionLog;
        if (!c.pages.empty()) {
            OrderedJson pages = OrderedJson::array();
            for (const auto& p : c.pages) pages.push_back(pageToJson(p));
            j["pages"] = pages;
        }
        if (const auto folders = foldersOf(c); !folders.empty()) j["pageFolders"] = folders;
        if (!c.board.empty()) {
            OrderedJson board = OrderedJson::array();
            for (const auto& w : c.board) board.push_back(boardWindowToJson(w));
            j["board"] = board;
        }
        list.push_back(j);
    }
    out["campaigns"] = list;
    return out;
}

CampaignBook CampaignBook::fromJson(const OrderedJson& j) {
    CampaignBook book;
    if (!j.is_object()) return book;
    book.next_ = intMember(j, "next", 1);
    book.activeId = textMember(j, "activeCampaignId");
    book.extra = unknownMembersOf(j, {"next", "campaigns", "activeCampaignId"});
    if (!j.contains("campaigns") || !j["campaigns"].is_array()) return book;
    for (const auto& c : j["campaigns"]) {
        Campaign x;
        x.id = textMember(c, "id");
        x.name = textMember(c, "name");
        x.description = textMember(c, "description");
        x.notes = textMember(c, "notes");
        x.updatedAt = longMember(c, "updatedAt");
        if (c.contains("rules") && c["rules"].is_object()) x.rules = c["rules"];
        if (c.contains("rulesetLock") && c["rulesetLock"].is_object()) {
            x.lockedRulesetId = textMember(c["rulesetLock"], "id");
            x.lockedRulesetRevision = textMember(c["rulesetLock"], "revision");
        }
        x.dmDeviceId = textMember(c, "dmDeviceId");
        x.dmDeviceKey = textMember(c, "dmDeviceKey");
        x.extra = unknownMembersOf(c, {"id", "name", "description", "notes", "party", "rules", "rulesetLock", "dmDeviceId", "dmDeviceKey", "updatedAt",
                                       "encounters", "quests", "sessionLog", "pages", "pageFolders", "board"});
        if (c.contains("party") && c["party"].is_array()) {
            for (const auto& p : c["party"])
                if (p.is_string()) x.party.push_back(p.get<std::string>());
            x.partyExtra = unknownEntriesOf(c, "party", [](const OrderedJson& p) { return p.is_string(); });
        }
        if (c.contains("encounters") && c["encounters"].is_array()) {
            for (const auto& e : c["encounters"]) {
                SavedEncounter s;
                s.id = textMember(e, "id");
                s.name = textMember(e, "name");
                s.combatants = intMember(e, "combatants", 0);
                s.round = intMember(e, "round", 1);
                s.savedAt = longMember(e, "savedAt");
                if (e.contains("data")) s.data = e["data"];
                s.prepared = flagMember(e, "prepared", false) == true;
                if (e.contains("notes") && e["notes"].is_string()) s.notes = e["notes"].get<std::string>();
                s.extra = unknownMembersOf(e, {"id", "name", "combatants", "round", "savedAt", "data", "prepared", "notes"});
                x.encounters.push_back(std::move(s));
            }
        }
        if (c.contains("quests") && c["quests"].is_array()) {
            for (const auto& q : c["quests"]) {
                Quest quest;
                quest.id = textMember(q, "id");
                quest.title = textMember(q, "title");
                quest.status = textMember(q, "status", "active");
                quest.notes = textMember(q, "notes");
                quest.updatedAt = longMember(q, "updatedAt");
                quest.extra = unknownMembersOf(q, {"id", "title", "status", "notes", "updatedAt"});
                x.quests.push_back(std::move(quest));
            }
        }
        if (c.contains("sessionLog") && c["sessionLog"].is_array()) {
            for (const auto& e : c["sessionLog"]) {
                SessionLogEntry entry;
                entry.id = textMember(e, "id");
                entry.kind = textMember(e, "kind");
                entry.text = textMember(e, "text");
                entry.at = longMember(e, "at");
                entry.extra = unknownMembersOf(e, {"id", "kind", "text", "at"});
                x.sessionLog.push_back(std::move(entry));
            }
        }
        for (const auto& p : arrayOrEmpty(c, "pages"))
            if (p.is_object()) x.pages.push_back(pageFromJson(p));
        for (const auto& name : arrayOrEmpty(c, "pageFolders"))
            if (name.is_string() && name.get<std::string>().find_first_not_of(" \t\r\n") != std::string::npos) x.pageFolders.push_back(name.get<std::string>());
        for (const auto& w : arrayOrEmpty(c, "board"))
            if (w.is_object()) x.board.push_back(boardWindowFromJson(w));
        book.campaigns.push_back(std::move(x));
    }
    return book;
}

} // namespace grimoire
