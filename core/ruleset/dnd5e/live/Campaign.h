#pragma once

#include "core/io/CharacterDocument.h"
#include "core/ruleset/dnd5e/live/CampaignPages.h"
#include "core/schema/RulesetDeclaration.h"

#include <cstdint>
#include <string>
#include <vector>

namespace grimoire {

// A campaign: the group a game is run for. It keeps who is in the party, the fights prepared or paused (each an encounter exactly as the
// live play page saves it), the notes of the sessions, and pages for its people, places and things. It has no calendar and no map of positions
// (the product boundaries; a page may carry a picture). Plain data, saved as JSON.

struct SavedEncounter {
    std::string id;
    std::string name;
    int combatants = 0;               // how many were in it when it was saved
    int round = 1;
    int64_t savedAt = 0;              // seconds since the epoch
    OrderedJson data = nullptr;       // the encounter, as Encounter::toJson writes it
    bool prepared = false;   // built ahead of time (D6, PreparedFight), so it can be edited; one saved from the tracker cannot. "prepared", when true
    std::string notes;   // the DM's notes on a prepared fight. "notes", when not empty
    OrderedJson extra = nullptr;   // members this version does not know, kept and written back
};

// One tracked goal of the campaign (G23). status is freeform text, not an enum, matching this file's loose typing.
struct Quest {
    std::string id;
    std::string title;
    std::string status = "active";
    std::string notes;
    int64_t updatedAt = 0;
    OrderedJson extra = nullptr;
};

// One discrete, timestamped thing that happened (G23) -- distinct from the free-text `notes` prose field below.
// kind is freeform text (e.g. "note", "milestone").
struct SessionLogEntry {
    std::string id;
    std::string kind;
    std::string text;
    int64_t at = 0;
    OrderedJson extra = nullptr;
};

struct Campaign {
    std::string id;
    std::string name;
    std::string description;
    std::string notes;
    std::vector<std::string> party;   // ids of kept characters
    OrderedJson partyExtra = nullptr;   // entries of the party that are not ids, kept and written back
    std::vector<SavedEncounter> encounters;
    // the room-link policy shape RoomTools.qml's Campaign tab builds and dm.select_campaign validates (ruleset,
    // max level, monster-visibility default, auto-rewards, rule-suggestions, free-edit/homebrew reminders, table
    // variants, banned subclasses/packs, required packs) -- kept as a raw blob, not ~12 typed fields, since that
    // shape is already owned and validated by the live-session protocol, not invented here (G23).
    OrderedJson rules = OrderedJson::object();
    // The ruleset (and its revision, as declared when it was chosen) this campaign plays (ADR-005, MIG-018 step 6). Empty: none in particular.
    // A character of another ruleset may still join; it is shown as such (campaignRulesetNotice). The revision tells a later one apart.
    std::string lockedRulesetId;
    std::string lockedRulesetRevision;
    // the device of this campaign's DM (the phone's field and meaning, decision 2): a room linked to the campaign seats it as DM when it joins.
    // Empty: none known. Written only when set.
    std::string dmDeviceId;
    // that device's key (base64), as its hello gave it when the host seated it: a room seats the device on proof of it (CONTRACTS.md "The
    // campaign's DM device"). Empty: none known. Written only when set.
    std::string dmDeviceKey;
    std::vector<Quest> quests;
    std::vector<SessionLogEntry> sessionLog;
    std::vector<CampaignPage> pages;    // "pages", only when there are any
    std::vector<std::string> pageFolders;   // the folders made for the pages, so that an empty one stays; foldersOf() reads them
    std::vector<BoardWindow> board;     // "board", only when there are any; the last one is on top
    int64_t updatedAt = 0;
    OrderedJson extra = nullptr;   // members this version does not know, kept and written back
};

// What taking a kept character away touches in the campaigns (shown before it is confirmed).
struct RemovalImpact {
    std::vector<std::pair<std::string, std::string>> parties;   // [campaign id, campaign name] whose party includes the character
    int savedFights = 0;   // saved fights that have the character in them
};

// What to tell the party and the DM when a character plays another rules version than the campaign; empty when it is the same, or either names
// none. Never a refusal: the person's decision of 2026-11-25 (the phone's campaignRulesetNotice, same words). Rulesets are named by their label.
std::string campaignRulesetNotice(const std::string& campaignRulesetId, const std::string& characterRulesetId, const RulesetCatalog& rulesets);

class CampaignBook {
public:
    std::vector<Campaign> campaigns;
    std::string activeId;   // the campaign marked active (D1); "" for none. Written as "activeCampaignId", only when set
    OrderedJson extra = nullptr;   // members of the book this version does not know, kept and written back

    bool setActive(const std::string& id);   // "" clears; false for an unknown id (nothing changes)
    // the marked campaign, else the most recently changed one (the first of equals), else nullptr
    const Campaign* activeOrRecent() const;

    std::string create(const std::string& name, int64_t now);
    bool remove(const std::string& id);
    Campaign* find(const std::string& id);
    const Campaign* find(const std::string& id) const;

    bool rename(const std::string& id, const std::string& name, int64_t now);
    bool setDescription(const std::string& id, const std::string& text, int64_t now);
    bool setNotes(const std::string& id, const std::string& text, int64_t now);
    // the room-link policy blob, written through from either CampaignsPage.qml or RoomTools.qml (G23)
    bool setRules(const std::string& id, const OrderedJson& rules, int64_t now);
    // Locks the campaign to a ruleset at a revision; an empty id removes the lock. False for an unknown campaign.
    bool setRulesetLock(const std::string& id, const std::string& rulesetId, const std::string& revision, int64_t now);
    // the device and its key (empty: it gave none), both replaced; false for an unknown campaign
    bool setDmDevice(const std::string& id, const std::string& deviceId, const std::string& deviceKey, int64_t now);

    // quests (G23)
    std::string addQuest(const std::string& id, const std::string& title, int64_t now);   // "" for an unknown campaign
    bool updateQuest(const std::string& id, const std::string& questId, const std::string& title, const std::string& status, const std::string& notes,
                     int64_t now);
    bool removeQuest(const std::string& id, const std::string& questId, int64_t now);

    // session log (G23); entries are kept newest-last internally, read back newest-first by the view model
    std::string addSessionLogEntry(const std::string& id, const std::string& kind, const std::string& text, int64_t now);
    bool removeSessionLogEntry(const std::string& id, const std::string& entryId, int64_t now);

    // pages (CampaignPages.cpp)
    std::string addPage(const std::string& id, const std::string& kind, const std::string& name, int64_t now);   // "" for an unknown campaign or no name
    const CampaignPage* findPage(const std::string& id, const std::string& pageId) const;
    bool updatePage(const std::string& id, const CampaignPage& page, int64_t now);   // the page with that id becomes this one; false without a name
    // a new name; the old one stays as another name of the page when something is written with it, so no link is lost
    bool renamePage(const std::string& id, const std::string& pageId, const std::string& name, int64_t now);
    bool removePage(const std::string& id, const std::string& pageId, int64_t now);   // its windows on the board go with it

    // folders of pages: a page is in one or in none. Making one that is there, in any capitals, gives the one there; "" for no name
    std::string addPageFolder(const std::string& id, const std::string& name, int64_t now);
    bool renamePageFolder(const std::string& id, const std::string& from, const std::string& to, int64_t now);   // false when another has the name
    bool removePageFolder(const std::string& id, const std::string& name, int64_t now);   // its pages stay, in no folder

    // the board (CampaignPages.cpp): sizes and places are held to what can be seen and taken hold of
    std::string addBoardWindow(const std::string& id, BoardWindow window, int64_t now);   // on top; "" for an unknown campaign
    bool updateBoardWindow(const std::string& id, const BoardWindow& window, int64_t now);
    bool raiseBoardWindow(const std::string& id, const std::string& windowId, int64_t now);
    bool removeBoardWindow(const std::string& id, const std::string& windowId, int64_t now);

    // false when the character is already in the party (or the campaign is unknown)
    bool addMember(const std::string& id, const std::string& characterId, int64_t now);
    bool removeMember(const std::string& id, const std::string& characterId, int64_t now);

    // Keeps a fight in the campaign; the name is made unique within it. Returns the new encounter's id, or "" for an unknown campaign.
    std::string saveEncounter(const std::string& id, const std::string& name, const OrderedJson& encounter, int64_t now);
    bool removeEncounter(const std::string& id, const std::string& encounterId, int64_t now);
    // Replaces a prepared fight's name, notes and encounter; false for an unknown campaign or fight, or a fight saved from the tracker (its hit points
    // and log are a record of play, not a plan).
    bool updateEncounter(const std::string& id, const std::string& encounterId, const std::string& name, const std::string& notes, const OrderedJson& encounter,
                         int64_t now);

    // The campaigns a character is in the party of, and the saved fights it is in (those keep their snapshot of it and can still be run).
    RemovalImpact impactOfRemoving(const std::string& characterId) const;
    // Takes the character out of every party; returns the ids of the campaigns it was in (to put it back on an undo).
    std::vector<std::string> removeFromParties(const std::string& characterId, int64_t now);

    // A restored backup's campaigns (D3): each is added; one already here exactly as it is is skipped, and one whose id is taken by a different
    // campaign comes in under a new id (ids are counted per computer), so nothing here is replaced. This book's active campaign is kept.
    // Returns how many came in.
    int merge(const CampaignBook& incoming);

    OrderedJson toJson() const;
    static CampaignBook fromJson(const OrderedJson& json);

private:
    int next_ = 1;
};

}   // namespace grimoire
