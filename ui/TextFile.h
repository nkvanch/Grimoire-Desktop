#pragma once
#include <QString>
#include <QUrl>

// A text or Markdown file the person picked: its name without the ending, its folder and its text, or why it could not be read.
struct TextFile {
    QString title;
    QString folder;
    QString text;
    QString problem;
};
TextFile readTextFile(const QUrl& url, int maxMegabytes = 5);
