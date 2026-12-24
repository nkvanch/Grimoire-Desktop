#pragma once

#include <QString>

#include <string>

// The files the window keeps for itself (campaigns, the fight, the room, received session preps): rule E-05, written once.
namespace keptfile {

/** Writes the file whole or not at all: a crash or a full disk in the middle leaves the one that was there. "" when it is in place, or why not. */
[[nodiscard]] QString write(const QString& path, const std::string& text);

/** Puts a file that cannot be read aside, so the next save does not write over the only copy there is. Gives the name it now has. */
QString putAside(const QString& path);

}   // namespace keptfile
