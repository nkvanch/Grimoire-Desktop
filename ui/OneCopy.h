#pragma once

#include <QLocalServer>
#include <QLockFile>
#include <QObject>
#include <QString>

#include <memory>

// One running copy of the program on one set of files. Two copies each load the campaigns and the fight and write them whole, so the last to
// save would undo the other. A second copy asks the first to come to the front, with the character file it was started with, and ends.
class OneCopy : public QObject {
    Q_OBJECT
public:
    // `lockFile`: beside the files it protects; "" when this run keeps nothing, and then every copy is the first
    explicit OneCopy(const QString& lockFile);

    bool isFirst() const { return first_; }
    // from a second copy: false when the first does not answer
    [[nodiscard]] bool askFirst(const QString& characterFile) const;

signals:
    void asked(const QString& characterFile);   // "" when the second copy was started without one

private:
    void answer();

    bool first_ = true;
    QString name_;
    std::unique_ptr<QLockFile> lock_;
    QLocalServer server_;
};
