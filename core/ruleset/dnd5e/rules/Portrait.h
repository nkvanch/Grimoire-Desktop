#pragma once
// A character's optional portrait (photos plan): identity.portraitUri, a data:image/ URI made by the application's picture helper. The phone
// app keeps it as an unknown member of the identity and does not show it.
#include "core/io/CharacterDocument.h"

#include <string>

namespace grimoire {

// sets the portrait, or removes it when `uri` is empty; false when nothing changed or `uri` is not a picture
bool setPortrait(CharacterDocument& character, const std::string& uri);

} // namespace grimoire
