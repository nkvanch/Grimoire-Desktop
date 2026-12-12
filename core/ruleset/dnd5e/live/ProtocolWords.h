#pragma once

// The words of the live-play protocol (docs/CONTRACTS.md), named once. The room, the client and the window compare and send these; a word
// written out by hand at a use compiles when misspelt and is a branch that never runs (backlog 3/04).
namespace grimoire::protocol {

// what a participant may do in a room, and so what it is shown
namespace role {
inline constexpr const char* kDm = "dm";
inline constexpr const char* kPlayer = "player";
inline constexpr const char* kHost = "host";
inline constexpr const char* kObserver = "observer";
inline constexpr const char* kCohost = "cohost";   // ready to take the room over; decided by the room or the host, never asked for
} // namespace role

// a request's answer (its "status")
namespace answer {
inline constexpr const char* kApplied = "applied";
inline constexpr const char* kRejected = "rejected";
inline constexpr const char* kForbidden = "forbidden";
inline constexpr const char* kStale = "stale";
} // namespace answer

// why a request was refused (its "reason")
namespace reason {
inline constexpr const char* kAlreadyEnded = "already-ended";
inline constexpr const char* kAlreadyResolved = "already-resolved";
inline constexpr const char* kAlreadyTargeted = "already-targeted";
inline constexpr const char* kBadComponent = "bad-component";
inline constexpr const char* kBadDuration = "bad-duration";
inline constexpr const char* kBadVisibility = "bad-visibility";
inline constexpr const char* kCharacterChanged = "character-changed";
inline constexpr const char* kCharacterTaken = "character-taken";   // another player here holds that character
inline constexpr const char* kCombatantExists = "combatant-exists";
inline constexpr const char* kDuplicateEntry = "duplicate-entry";
inline constexpr const char* kEffectExists = "effect-exists";
inline constexpr const char* kEncounterExists = "encounter-exists";
inline constexpr const char* kEntryExists = "entry-exists";
inline constexpr const char* kMalformed = "malformed";
inline constexpr const char* kNotRestorable = "not-restorable";   // dm.restore outside a room taken over, from one not its DM, or twice
inline constexpr const char* kNoActiveEncounter = "no-active-encounter";
inline constexpr const char* kNoCampaignLinked = "no-campaign-linked";
inline constexpr const char* kNoCharacterReported = "no-character-reported";
inline constexpr const char* kNoOp = "no-op";
inline constexpr const char* kNoTurnOrder = "no-turn-order";
inline constexpr const char* kNotActive = "not-active";
inline constexpr const char* kNotYourRequest = "not-your-request";
inline constexpr const char* kNotYourReward = "not-your-reward";
inline constexpr const char* kNothingToTick = "nothing-to-tick";
inline constexpr const char* kRequestExists = "request-exists";
inline constexpr const char* kRequiresCapability = "requires-capability:";
inline constexpr const char* kRewardExists = "reward-exists";
inline constexpr const char* kRuleSuggestionsDisabled = "rule-suggestions-disabled";
inline constexpr const char* kSecretMetadataNotAllowed = "secret-metadata-not-allowed";
inline constexpr const char* kSequenceConsumed = "sequence-consumed";
inline constexpr const char* kSessionEnded = "session-ended";
inline constexpr const char* kStaleReport = "stale-report";
inline constexpr const char* kSuggestionExists = "suggestion-exists";
inline constexpr const char* kTooManySuggestions = "too-many-suggestions";   // kMaxWaitingSuggestions of this player's wait for the DM
inline constexpr const char* kUnknownApplication = "unknown-application";
inline constexpr const char* kUnknownCombatant = "unknown-combatant";
inline constexpr const char* kUnknownEffect = "unknown-effect";
inline constexpr const char* kUnknownEntry = "unknown-entry";
inline constexpr const char* kUnknownOp = "unknown-op";
inline constexpr const char* kUnknownParticipant = "unknown-participant";
inline constexpr const char* kUnknownRequest = "unknown-request";
inline constexpr const char* kUnknownReward = "unknown-reward";
inline constexpr const char* kUnknownSuggestion = "unknown-suggestion";
inline constexpr const char* kUnknownTarget = "unknown-target";
inline constexpr const char* kNotConnected = "not-connected";
inline constexpr const char* kPrepNotRead = "prep-not-read";
} // namespace reason

// what a participant asks the room to do (an op's "kind"); the prefix says which role may ask
namespace op {
inline constexpr const char* kDmPrefix = "dm.";
inline constexpr const char* kCohostPrefix = "cohost.";   // any participant may send these (decision 2, CONTRACTS.md "The co-host")
inline constexpr const char* kCohostReady = "cohost.ready";
inline constexpr const char* kCohostUnready = "cohost.unready";
inline constexpr const char* kPlayerPrefix = "player.";
inline constexpr const char* kDmActivateEncounter = "dm.activate_encounter";
inline constexpr const char* kDmAddCombatant = "dm.add_combatant";
inline constexpr const char* kDmAddEffectTarget = "dm.add_effect_target";
inline constexpr const char* kDmAddSessionLog = "dm.add_session_log";
inline constexpr const char* kDmApplyEffect = "dm.apply_effect";
inline constexpr const char* kDmCancelRequest = "dm.cancel_request";
inline constexpr const char* kDmCancelReward = "dm.cancel_reward";
inline constexpr const char* kDmConvertEffectVisibility = "dm.convert_effect_visibility";
inline constexpr const char* kDmEndEffect = "dm.end_effect";
inline constexpr const char* kDmEndEncounter = "dm.end_encounter";
inline constexpr const char* kDmGrantReward = "dm.grant_reward";
inline constexpr const char* kDmMarkDue = "dm.mark_due";
inline constexpr const char* kDmNextTurn = "dm.next_turn";
inline constexpr const char* kDmPreviousTurn = "dm.previous_turn";
inline constexpr const char* kDmRemoveCombatant = "dm.remove_combatant";
inline constexpr const char* kDmRequestChange = "dm.request_change";
inline constexpr const char* kDmResolveRuleSuggestion = "dm.resolve_rule_suggestion";
inline constexpr const char* kDmSelectCampaign = "dm.select_campaign";
inline constexpr const char* kDmSetCombatantConditions = "dm.set_combatant_conditions";
inline constexpr const char* kDmSetCombatantExactHp = "dm.set_combatant_exact_hp";
inline constexpr const char* kDmSetCombatantHp = "dm.set_combatant_hp";
inline constexpr const char* kDmSetCombatantResources = "dm.set_combatant_resources";
inline constexpr const char* kDmSetCombatantVisibility = "dm.set_combatant_visibility";
inline constexpr const char* kDmSetTurnOrder = "dm.set_turn_order";
inline constexpr const char* kDmTickRounds = "dm.tick_rounds";
inline constexpr const char* kDmUnlinkCampaign = "dm.unlink_campaign";
inline constexpr const char* kDmRestore = "dm.restore";   // the DM's device brings back what a room taken over was never shown (decision 2)
inline constexpr const char* kDmSendPrep = "dm.send_prep";   // a session prep sealed to one device, relayed and not kept (decision 3)
inline constexpr const char* kHostAssignCapabilities = "host.assign_capabilities";
inline constexpr const char* kHostEndSession = "host.end_session";
inline constexpr const char* kPlayerReportCharacter = "player.report_character";
inline constexpr const char* kPlayerRespond = "player.respond";
inline constexpr const char* kPlayerRespondReward = "player.respond_reward";
inline constexpr const char* kPlayerSetPersona = "player.set_persona";
inline constexpr const char* kPlayerSuggestRule = "player.suggest_rule";
} // namespace op

// what happened in the room (an event's "t")
namespace event {
inline constexpr const char* kApplicationsDue = "applications_due";
inline constexpr const char* kApplicationsEnded = "applications_ended";
inline constexpr const char* kCampaignLinked = "campaign_linked";
inline constexpr const char* kCampaignUnlinked = "campaign_unlinked";
inline constexpr const char* kCharacterReported = "character_reported";
inline constexpr const char* kCombatantAdded = "combatant_added";
inline constexpr const char* kCombatantConditionsSet = "combatant_conditions_set";
inline constexpr const char* kCombatantExactHpSet = "combatant_exact_hp_set";
inline constexpr const char* kCombatantHpStateSet = "combatant_hp_state_set";
inline constexpr const char* kCombatantRemoved = "combatant_removed";
inline constexpr const char* kCombatantResourcesSet = "combatant_resources_set";
inline constexpr const char* kCombatantVisibilitySet = "combatant_visibility_set";
inline constexpr const char* kEffectApplied = "effect_applied";
inline constexpr const char* kEffectTargetAdded = "effect_target_added";
inline constexpr const char* kEffectVisibilityConverted = "effect_visibility_converted";
inline constexpr const char* kEncounterActivated = "encounter_activated";
inline constexpr const char* kEncounterEnded = "encounter_ended";
inline constexpr const char* kParticipantUpsert = "participant_upsert";
inline constexpr const char* kPersonaSet = "persona_set";
inline constexpr const char* kRequestCreated = "request_created";
inline constexpr const char* kRequestResolved = "request_resolved";
inline constexpr const char* kRequestStaleFlag = "request_stale_flag";
inline constexpr const char* kRewardGranted = "reward_granted";
inline constexpr const char* kRewardResolved = "reward_resolved";
inline constexpr const char* kRewardSuperseded = "reward_superseded";
inline constexpr const char* kRuleSuggestionCreated = "rule_suggestion_created";
inline constexpr const char* kRuleSuggestionResolved = "rule_suggestion_resolved";
inline constexpr const char* kSessionEnded = "session_ended";
inline constexpr const char* kSessionLogAdded = "session_log_added";
inline constexpr const char* kTurnAdvanced = "turn_advanced";
inline constexpr const char* kTurnOrderSet = "turn_order_set";
} // namespace event

} // namespace grimoire::protocol
