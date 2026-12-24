#pragma once

#include "core/io/JsonMembers.h"

#include <QString>
#include <QStringList>

// The pictures of the campaigns' pages: files in "campaign-pictures" beside the campaigns file, each named by its content, so the same picture
// is kept once and a name can be checked against what it holds. Not inside campaigns.json, which is written whole at every edit.
namespace campaignpictures {

// Keeps the picture in this file, at most 2560 px on its long side (a map on a television). Returns its name; empty when it cannot be kept, and `error`
// says why.
QString keep(const QString& path, QString& error);
// where a kept picture is; empty when there is none of that name
QString pathOf(const QString& name);
void forget(const QString& name);

// for a backup: {name: base64} of these pictures, and the same written back; one whose content is not what its name says is left out, and one
// named by the phone app only has to be a picture
grimoire::OrderedJson toJson(const QStringList& names);
void restore(const grimoire::OrderedJson& pictures);

}   // namespace campaignpictures
