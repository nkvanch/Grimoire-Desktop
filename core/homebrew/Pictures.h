#pragma once
// How much of a package or backup is pictures (photos plan): the records' imageUri / imageDetailUri and the characters' portraitUri, all
// data: URIs kept inside the JSON. Past 25 MB an export or a review says so; nothing is refused for it.
#include "core/io/CharacterDocument.h"

#include <cstddef>
#include <string>

namespace grimoire {

constexpr std::size_t kPictureWarnBytes = 25u * 1024 * 1024;

std::size_t pictureBytes(const OrderedJson& json);      // the length of every picture member, at any depth
// the same, read straight from JSON text (a backup or pack as written): no parse, so no second copy of a large file in memory
std::size_t pictureBytesInText(const std::string& jsonText);
std::string pictureWarning(std::size_t bytes);          // "" at or under kPictureWarnBytes

} // namespace grimoire
