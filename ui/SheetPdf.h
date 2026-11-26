#pragma once

#include "core/io/CharacterDocument.h"

#include <QList>
#include <QString>

// A character as a printable PDF (phone features, Task 3; the phone's io/characterSheetPdf.ts): a fixed first page and a second page that flows onto
// more when a character has many spells, items or features. Current and temporary hit points and death saves are left blank to be written on.
// Painted directly (QPdfWriter + QPainter) in one of three looks. The phone embeds fonts and prints HTML; here the fonts are the system's.
namespace grimoire::sheetpdf {

struct ThemeInfo {
    QString id;      // "illuminated" | "astrolabe" | "ledger"
    QString label;
    QString hint;
};

QList<ThemeInfo> themes();
QString normalizedTheme(const QString& id);   // an unknown id is "illuminated"

// `model` is core's characterSheetModel. Returns the number of pages written, or 0 with `error` set when the file could not be written.
int writeSheetPdf(const QString& path, const OrderedJson& model, const QString& theme, QString* error = nullptr);

} // namespace grimoire::sheetpdf
