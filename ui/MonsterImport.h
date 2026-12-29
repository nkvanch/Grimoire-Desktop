#pragma once
#include "core/io/JsonMembers.h"

#include <QObject>
#include <QStringList>
#include <QTimer>
#include <QUrl>
#include <QVariantList>

#include <QtQml/qqmlregistration.h>

#include <memory>

namespace grimoire::monstertext {
class PdfText;
}

// Monsters for the window out of a pasted text or a file: a PDF, the JSON of another tool, a Grimoire pack, Markdown or text. What is found
// becomes the person's own monsters.
class MonsterImport : public QObject {
    Q_OBJECT
    QML_ELEMENT
    // the monsters of the text: [{id, name, about, here, doubts}]. `here`: the person has a monster of this name already
    Q_PROPERTY(QVariantList found READ found NOTIFY changed)
    Q_PROPERTY(QString source READ source NOTIFY changed)     // the opened file's name; empty for pasted text
    Q_PROPERTY(bool isData READ isData NOTIFY changed)        // the text is JSON, so what is missing in it is not a stat block
    Q_PROPERTY(QString reading READ reading NOTIFY changed)   // "Reading page 40 of 318…" while a PDF is read; empty otherwise
    Q_PROPERTY(QString problem READ problem NOTIFY changed)   // why nothing could be read or added

public:
    explicit MonsterImport(QObject* parent = nullptr);
    ~MonsterImport() override;
    QVariantList found() const { return rows_; }
    QString source() const { return source_; }
    bool isData() const { return isData_; }
    QString reading() const { return reading_; }
    QString problem() const { return problem_; }

    Q_INVOKABLE void read(const QString& text);
    Q_INVOKABLE void openFile(const QUrl& file);   // a PDF is read piece by piece, see `reading`
    Q_INVOKABLE void stop();                       // leaves the PDF that is being read
    // Adds every monster but those left out to the library, all or none (see problem); gives the ids of the ones added.
    Q_INVOKABLE QStringList add(const QStringList& leftOut);

signals:
    void changed();

private:
    void look(const QString& text, const QString& source);
    void refuse(const QString& why);
    void openPdf(const QUrl& file);
    void readOn();

    grimoire::OrderedJson monsters_ = grimoire::OrderedJson::array();
    QVariantList rows_;
    QString source_;
    QString problem_;
    QString reading_;
    bool isData_ = false;
    std::unique_ptr<grimoire::monstertext::PdfText> pdf_;
    QString pdfTitle_;
    QTimer next_;   // the next pages, once the window has drawn
};
