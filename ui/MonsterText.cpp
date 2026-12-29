#include "ui/MonsterText.h"

#include "core/io/JsonParse.h"

#include <QCoreApplication>
#include <QFile>
#include <QJSEngine>

#include <stdexcept>

namespace grimoire::monstertext {

namespace {

// One engine for the program, made at the first use. It is given no Qt object, so a script in it reaches nothing but its own values.
QJSEngine& engine() {
    static QJSEngine* engine = [] {
        auto* made = new QJSEngine(QCoreApplication::instance());
        QFile source(QStringLiteral(":/qt/qml/Grimoire/js/monsterReader.js"));
        if (!source.open(QIODevice::ReadOnly)) throw std::runtime_error("The reader of stat blocks is missing from this build.");
        const QJSValue loaded = made->evaluate(QString::fromUtf8(source.readAll()), source.fileName());
        if (loaded.isError()) throw std::runtime_error(loaded.toString().toStdString());
        return made;
    }();
    return *engine;
}

// What a script answered; its error is thrown in its own words.
QJSValue checked(const QJSValue& said) {
    if (said.isError()) throw std::runtime_error(said.property(QStringLiteral("message")).toString().toStdString());
    return said;
}

OrderedJson answer(const QString& function, const OrderedJson& arguments) {
    static QJSValue call =
        engine().evaluate(QStringLiteral("(function (name, given) { return JSON.stringify(MonsterReader[name].apply(null, JSON.parse(given))) })"));
    return parseJson(checked(call.call({function, QString::fromStdString(arguments.dump())})).toString().toStdString());
}

} // namespace

OrderedJson importMonsters(const std::string& text, const std::vector<std::string>& taken) {
    return answer(QStringLiteral("importMonsters"), OrderedJson::array({text, OrderedJson(taken)}));
}

OrderedJson traitFromText(const OrderedJson& trait, const OrderedJson& original, const std::string& newId, const std::string& sourceId) {
    return answer(QStringLiteral("traitFromText"), OrderedJson::array({trait, original, newId, sourceId}));
}

PdfText::PdfText(const QByteArray& file) {
    static QJSValue open = engine().evaluate(QStringLiteral(R"((function (buffer) {
        const bytes = new Uint8Array(buffer), pages = [];
        const pdf = MonsterReader.openPdf((from, length) => bytes.subarray(from, from + length), bytes.length);
        return { pages: pdf.pages, next: () => { pages.push(pdf.page(pages.length)) }, text: () => MonsterReader.bookText(pages) };
    }))"));
    document_ = checked(open.call({engine().toScriptValue(file)}));
    pages_ = document_.property(QStringLiteral("pages")).toInt();
}

void PdfText::readNext() {
    checked(document_.property(QStringLiteral("next")).call());
    ++read_;
}

QString PdfText::text() const { return checked(document_.property(QStringLiteral("text")).call()).toString(); }

} // namespace grimoire::monstertext
