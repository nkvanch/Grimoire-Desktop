#pragma once
#include "core/io/JsonMembers.h"

#include <QByteArray>
#include <QJSValue>
#include <QString>

#include <string>
#include <vector>

// Monsters out of a text (copied from a web page, a Markdown file, the JSON of another tool, a Grimoire pack) or a PDF. The reader is the phone app's own, one file of JavaScript both apps
// run (ui/js/monsterReader.js, made by the phone repository's scripts/build-stat-block-reader.mjs), so a text gives the same monster in both.
namespace grimoire::monstertext {

// The stat blocks of a text: [{monster, doubts}], each monster a record of the library with an id not in `taken`.
OrderedJson importMonsters(const std::string& text, const std::vector<std::string>& taken);

// The feature a trait of the builder is when it is only a name and a text: `original` (null: a new trait) with an attack or a save read from
// the text when that changed; null when it is a plain trait for the builder's own compiler.
OrderedJson traitFromText(const OrderedJson& trait, const OrderedJson& original, const std::string& newId, const std::string& sourceId);

// The text of a PDF, read page by page, because a book takes some seconds. Throws, saying why, when the file cannot be read.
class PdfText {
public:
    explicit PdfText(const QByteArray& file);
    int pages() const { return pages_; }
    int read() const { return read_; }
    void readNext();   // one page more; only while read() < pages()
    QString text() const;   // of the pages read so far

private:
    QJSValue document_;
    int pages_ = 0;
    int read_ = 0;
};

}   // namespace grimoire::monstertext
