#pragma once
// The room's reducer (the phone app's state.ts applyEvent): one event onto a room's state. The host applies each event to the whole room; a joining
// app applies the event the room sent it to its own copy, which is the room's view for that participant (SessionHost::projectState). One function
// for both, so the two cannot drift apart (backlog 2/02, found 2026-11-16: the joining app's own copy knew 7 fewer event kinds than the host and left
// the turn order alone when a combatant left).
#include "core/io/CharacterDocument.h"

#include <string>

namespace grimoire {

// `event` is the whole event: {revision, body: {t, ...}, audit}. Throws std::runtime_error when a map the event needs is there in another shape (a
// room that sends the wrong shape). What the state does not hold (an encounter, a combatant, a request this viewer is not
// shown) is left alone: nothing is added for it. The revision is taken from the event, and its audit line, when there is one, is kept.
// The log keeps its last kMaxAuditLines lines (the phone's MAX_AUDIT_LINES), so a long session does not grow every welcome and snapshot.
inline constexpr size_t kMaxAuditLines = 500;
void applyRoomEvent(OrderedJson& state, const OrderedJson& event);

// The combatant with this id in an encounter of the room, or nullptr.
OrderedJson* combatantIn(OrderedJson& encounter, const std::string& id);
const OrderedJson* combatantIn(const OrderedJson& encounter, const std::string& id);
// The application of an effect with this id, in any effect of the room, or nullptr.
OrderedJson* findApplication(OrderedJson& state, const std::string& applicationId);

} // namespace grimoire
