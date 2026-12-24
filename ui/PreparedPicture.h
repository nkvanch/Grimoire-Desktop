#pragma once

#include "core/io/CharacterDocument.h"   // OrderedJson

#include <QImage>
#include <QString>

// A picture a person picks for a record or a character (photos plan): kept inside the record as data: URIs, in two sizes.
//   iconUri:   a square crop, at most 512 px, for lists, cards and portraits
//   detailUri: the whole picture, long side at most 1024 px, for detail pages
// JPEG at quality 70, or PNG when the picture has transparency; a picture over its cap is saved again as JPEG (transparency flattened onto the
// app's surface colour) at a lower quality, and refused when even that is too large.
constexpr qsizetype kIconCapBytes = 300 * 1024;
constexpr qsizetype kDetailCapBytes = 600 * 1024;

struct PreparedPicture {
    bool ok = false;
    QString error;
    QString iconUri;
    QString detailUri;
};

PreparedPicture preparePicture(const QString& path);

// The picture in a file, turned as the camera held it and no larger than `maxSide` on its long side; a null image when it cannot be read, and
// `error` says why.
QImage readPicture(const QString& path, int maxSide, QString& error);

// a record's picture member, only when it really is a picture (a data:image/ URI); anything else (a pack or phone record carrying junk) is no picture
QString pictureIn(const grimoire::OrderedJson& record, const char* key);
// the same without making a QString: the string in the record, or null
const std::string* pictureStringIn(const grimoire::OrderedJson& record, const char* key);
