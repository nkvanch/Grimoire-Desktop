// Pictures on content and portraits (photos plan, Task 1): one picked file becomes a small square icon and a larger detail picture, each within its
// size cap, kept as data: URIs inside the record.
#include "ui/PreparedPicture.h"

#include "ui/CharacterViewModel.h"
#include "ui/ContentService.h"
#include "ui/HomebrewViewModel.h"
#include "core/storage/HomebrewLibrary.h"

#include <catch2/catch_test_macros.hpp>

#include <QBuffer>
#include <QImageReader>
#include <QImage>
#include <QRandomGenerator>
#include <QTemporaryDir>

namespace {

QImage decoded(const QString& uri) {
    const int comma = uri.indexOf(QLatin1Char(','));
    return QImage::fromData(QByteArray::fromBase64(uri.mid(comma + 1).toLatin1()));
}

QString saved(const QTemporaryDir& dir, const QString& name, const QImage& image) {
    const QString path = dir.filePath(name);
    REQUIRE(image.save(path));
    return path;
}

QImage photo(int w, int h) {
    QImage image(w, h, QImage::Format_RGB32);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) image.setPixel(x, y, qRgb((x * 255) / w, (y * 255) / h, 128));
    return image;
}

} // namespace

TEST_CASE("a photo becomes a 512 square icon and a 1024 detail picture", "[pictures]") {
    QTemporaryDir dir;
    const PreparedPicture p = preparePicture(saved(dir, "photo.jpg", photo(3000, 2000)));
    REQUIRE(p.ok);
    CHECK(p.iconUri.startsWith(QStringLiteral("data:image/jpeg;base64,")));
    CHECK(p.detailUri.startsWith(QStringLiteral("data:image/jpeg;base64,")));
    CHECK(decoded(p.iconUri).size() == QSize(512, 512));
    const QImage detail = decoded(p.detailUri);
    CHECK(detail.width() == 1024);
    CHECK(std::abs(detail.height() - 683) <= 1);   // 2000 * 1024 / 3000, however it rounds
    CHECK(p.iconUri.size() <= kIconCapBytes);
    CHECK(p.detailUri.size() <= kDetailCapBytes);
}

TEST_CASE("a small picture is never enlarged", "[pictures]") {
    QTemporaryDir dir;
    const PreparedPicture p = preparePicture(saved(dir, "small.png", photo(100, 50)));
    REQUIRE(p.ok);
    CHECK(decoded(p.iconUri).size() == QSize(50, 50));
    CHECK(decoded(p.detailUri).size() == QSize(100, 50));
}

TEST_CASE("a transparent picture stays a PNG", "[pictures]") {
    QTemporaryDir dir;
    QImage image(400, 400, QImage::Format_ARGB32);
    image.fill(Qt::transparent);
    for (int y = 100; y < 300; ++y)
        for (int x = 100; x < 300; ++x) image.setPixel(x, y, qRgba(200, 40, 40, 255));
    const PreparedPicture p = preparePicture(saved(dir, "clear.png", image));
    REQUIRE(p.ok);
    CHECK(p.iconUri.startsWith(QStringLiteral("data:image/png;base64,")));
    CHECK(p.detailUri.startsWith(QStringLiteral("data:image/png;base64,")));
}

TEST_CASE("a picture over the cap is saved again as JPEG, flattened", "[pictures]") {
    QTemporaryDir dir;
    QImage noise(2048, 2048, QImage::Format_ARGB32);
    auto* rng = QRandomGenerator::global();
    for (int y = 0; y < noise.height(); ++y)
        for (int x = 0; x < noise.width(); ++x) noise.setPixel(x, y, qRgba(rng->bounded(256), rng->bounded(256), rng->bounded(256), rng->bounded(1, 256)));
    for (int y = 0; y < 64; ++y)
        for (int x = 0; x < 64; ++x) noise.setPixel(x, y, qRgba(0, 0, 0, 0));   // a fully transparent corner
    const PreparedPicture p = preparePicture(saved(dir, "noise.png", noise));
    REQUIRE(p.ok);
    CHECK(p.iconUri.startsWith(QStringLiteral("data:image/jpeg;base64,")));
    CHECK(p.iconUri.size() <= kIconCapBytes);
    CHECK(p.detailUri.size() <= kDetailCapBytes);
    // the transparent corner is flattened onto the app's surface colour, not saved black
    const QImage icon = decoded(p.iconUri);
    CHECK(qGray(icon.pixel(2, 2)) > 15);
}

TEST_CASE("a missing file or a non-picture is refused with a reason", "[pictures]") {
    QTemporaryDir dir;
    const PreparedPicture missing = preparePicture(dir.filePath("nothing.png"));
    CHECK_FALSE(missing.ok);
    CHECK_FALSE(missing.error.isEmpty());
    QFile text(dir.filePath("notes.png"));
    REQUIRE(text.open(QIODevice::WriteOnly));
    text.write("not a picture at all");
    text.close();
    const PreparedPicture junk = preparePicture(text.fileName());
    CHECK_FALSE(junk.ok);
    CHECK_FALSE(junk.error.isEmpty());
}

// ── Task 2: every record type keeps its pictures ───────────────────────────────────────────────────────────────────────────────

TEST_CASE("every record type keeps a picture, and loses it when it is removed", "[pictures][homebrew]") {
    auto* store = ContentService::instance().library();
    REQUIRE(store != nullptr);
    HomebrewViewModel vm;
    const QString icon = QStringLiteral("data:image/png;base64,AAAA");
    const QString detail = QStringLiteral("data:image/png;base64,BBBB");
    for (const char* t : {"race", "class", "monster", "background", "feat", "feature", "spell", "condition", "item", "subclass", "subrace", "spellList"}) {
        const QString type = QString::fromLatin1(t);
        INFO(t);
        QVariantMap draft = vm.blankDraft(type);
        draft.insert("name", QStringLiteral("Pictured ") + type);
        if (type == QStringLiteral("subrace")) draft.insert("parentId", "human");
        if (type == QStringLiteral("spellList")) draft.insert("classId", "wizard");
        draft.insert("description", QStringLiteral("A picture test."));
        if (type == QStringLiteral("subclass")) draft.insert("classId", "fighter");
        draft.insert("imageUri", icon);
        draft.insert("imageDetailUri", detail);
        const QVariantMap saved = vm.save(type, draft, QString());
        INFO(saved.value("errors").toStringList().join(QStringLiteral("; ")).toStdString());
        REQUIRE(saved.value("ok").toBool());
        const QString id = saved.value("id").toString();
        auto record = store->load(t, id.toStdString());
        REQUIRE(record.has_value());
        CHECK(record->json.value("imageUri", std::string()) == icon.toStdString());
        CHECK(record->json.value("imageDetailUri", std::string()) == detail.toStdString());

        QVariantMap back = vm.draftFor(type, id);
        CHECK(back.value("imageUri").toString() == icon);
        CHECK(back.value("imageDetailUri").toString() == detail);

        back.insert("imageUri", QString());
        back.insert("imageDetailUri", QString());
        REQUIRE(vm.save(type, back, id).value("ok").toBool());
        record = store->load(t, id.toStdString());
        REQUIRE(record.has_value());
        CHECK_FALSE(record->json.contains("imageUri"));
        CHECK_FALSE(record->json.contains("imageDetailUri"));
        store->remove(t, id.toStdString());
    }
}

TEST_CASE("a choice's options and the feat list carry their records' pictures", "[pictures][choices]") {
    auto* store = ContentService::instance().library();
    REQUIRE(store != nullptr);
    const std::string icon = "data:image/png;base64,AAAA";
    store->save("spell", grimoire::OrderedJson{{"id", "hb_pictured_spark"},
                                               {"name", "Pictured Spark"},
                                               {"level", 0},
                                               {"school", "evocation"},
                                               {"classes", grimoire::OrderedJson::array({"wizard"})},
                                               {"rulesetId", "dnd5e-2014"},
                                               {"castingTime", "1 action"},
                                               {"range", "60 feet"},
                                               {"duration", "Instantaneous"},
                                               {"description", "A spark."},
                                               {"imageUri", icon}});
    store->save("feat",
                grimoire::OrderedJson{
                    {"id", "hb_pictured_feat"}, {"name", "Pictured Feat"}, {"description", "A feat."}, {"rulesetId", "dnd5e-2014"}, {"imageUri", icon}});
    ContentService::instance().reloadHomebrew();
    {
        CharacterViewModel vm;
        QVariantMap wizard{{"name", "Picture Wizard"},
                           {"rulesetId", "dnd5e-2014"},
                           {"classId", "wizard"},
                           {"raceId", "human"},
                           {"backgroundId", "acolyte"},
                           {"level", 1},
                           {"stats", QVariantMap{{"str", 10}, {"dex", 14}, {"con", 13}, {"int", 15}, {"wis", 12}, {"cha", 8}}}};
        REQUIRE(vm.creation()->createNew(wizard).isEmpty());
        bool sawOption = false;
        for (const QVariant& c : vm.progression()->property("pendingChoices").toList())
            for (const QVariant& o : c.toMap().value("options").toList())
                if (o.toMap().value("id").toString() == QStringLiteral("hb_pictured_spark"))
                    sawOption = o.toMap().value("imageUri").toString() == QString::fromStdString(icon);
        CHECK(sawOption);
        bool sawFeat = false;
        for (const QVariant& f : vm.progression()->featList())
            if (f.toMap().value("id").toString() == QStringLiteral("hb_pictured_feat"))
                sawFeat = f.toMap().value("imageUri").toString() == QString::fromStdString(icon);
        CHECK(sawFeat);
    }
    store->remove("spell", "hb_pictured_spark");
    store->remove("feat", "hb_pictured_feat");
    ContentService::instance().reloadHomebrew();
}

TEST_CASE("an export past 25 MB of pictures says so, and so does its review", "[pictures][export]") {
    auto* store = ContentService::instance().library();
    REQUIRE(store != nullptr);
    QTemporaryDir dir;
    HomebrewViewModel vm;
    auto exportWith = [&](std::size_t bytes, const QString& file) {
        store->save("race", grimoire::OrderedJson{{"id", "hb_heavy_folk"},
                                                  {"name", "Heavy Folk"},
                                                  {"features", grimoire::OrderedJson::array()},
                                                  {"imageUri", "data:image/jpeg;base64," + std::string(bytes, 'A')}});
        ContentService::instance().reloadHomebrew();
        const QVariantMap out =
            vm.exportSelectedPackage(QUrl::fromLocalFile(dir.filePath(file)), QVariantList{QVariantMap{{"type", "race"}, {"id", "hb_heavy_folk"}}},
                                     QStringLiteral("Heavy"), QString(), QString());
        REQUIRE(out.value("ok").toBool());
        return out;
    };
    CHECK(exportWith(1024 * 1024, QStringLiteral("light.grimoire-pack")).value("pictureWarning").toString().isEmpty());
    CHECK_FALSE(exportWith(26u * 1024 * 1024, QStringLiteral("heavy.grimoire-pack")).value("pictureWarning").toString().isEmpty());
    vm.reviewPackage(QUrl::fromLocalFile(dir.filePath(QStringLiteral("heavy.grimoire-pack"))));
    CHECK_FALSE(vm.property("importReview").toMap().value("pictureWarning").toString().isEmpty());
    vm.cancelImport();
    store->remove("race", "hb_heavy_folk");
    ContentService::instance().reloadHomebrew();
}

// ── after the review ─────────────────────────────────────────────────────────────────────────────────────────────────────────────

TEST_CASE("a phone photo too big to decode whole is read scaled down, not refused", "[pictures][review]") {
    QTemporaryDir dir;
    const QString path = saved(dir, "big.jpg", photo(3000, 2000));   // 24 MB decoded, over the limit set below
    const int limit = QImageReader::allocationLimit();
    QImageReader::setAllocationLimit(16);
    const PreparedPicture p = preparePicture(path);
    QImageReader::setAllocationLimit(limit);
    REQUIRE(p.ok);
    CHECK(decoded(p.iconUri).size() == QSize(512, 512));
    CHECK(decoded(p.detailUri).width() == 1024);
}

TEST_CASE("a CMYK picture is kept as an ordinary RGB picture", "[pictures][review]") {
    QTemporaryDir dir;
    const QString path = saved(dir, "print.jpg", photo(200, 200).convertToFormat(QImage::Format_CMYK8888));
    REQUIRE(QImage(path).format() == QImage::Format_CMYK8888);
    const PreparedPicture p = preparePicture(path);
    REQUIRE(p.ok);
    CHECK(decoded(p.iconUri).format() != QImage::Format_CMYK8888);
    CHECK(decoded(p.detailUri).format() != QImage::Format_CMYK8888);
}

TEST_CASE("a detail picture without its icon is no picture, and is dropped on save", "[pictures][review]") {
    auto* store = ContentService::instance().library();
    REQUIRE(store != nullptr);
    HomebrewViewModel vm;
    QVariantMap draft = vm.blankDraft(QStringLiteral("race"));
    draft.insert("name", QStringLiteral("Orphaned Folk"));
    draft.insert("description", QStringLiteral("x"));
    draft.insert("imageUri", QString());   // the phone removed the photo, kept the desktop's detail picture
    draft.insert("imageDetailUri", QStringLiteral("data:image/png;base64,BBBB"));
    const QVariantMap saved = vm.save(QStringLiteral("race"), draft, QString());
    REQUIRE(saved.value("ok").toBool());
    const auto record = store->load("race", saved.value("id").toString().toStdString());
    REQUIRE(record.has_value());
    CHECK_FALSE(record->json.contains("imageDetailUri"));
    store->remove("race", saved.value("id").toString().toStdString());

    // a record that arrives that way shows no detail picture either
    store->save("race", grimoire::OrderedJson{{"id", "hb_orphan"},
                                              {"name", "Orphan"},
                                              {"features", grimoire::OrderedJson::array()},
                                              {"rulesetId", "dnd5e-2014"},
                                              {"imageDetailUri", "data:image/png;base64,BBBB"}});
    ContentService::instance().reloadHomebrew();
    CharacterViewModel cvm;
    CHECK(cvm.creation()->creationDetail(QStringLiteral("species"), QStringLiteral("hb_orphan")).value("imageDetailUri").toString().isEmpty());
    store->remove("race", "hb_orphan");
    ContentService::instance().reloadHomebrew();
}

TEST_CASE("a feat keeps its pictures once, not again inside its draft", "[pictures][review]") {
    auto* store = ContentService::instance().library();
    REQUIRE(store != nullptr);
    HomebrewViewModel vm;
    for (const char* t : {"feat", "feature"}) {
        INFO(t);
        QVariantMap draft = vm.blankDraft(QString::fromLatin1(t));
        draft.insert("name", QStringLiteral("Pictured once"));
        draft.insert("description", QStringLiteral("x"));
        draft.insert("imageUri", QStringLiteral("data:image/png;base64,AAAA"));
        draft.insert("imageDetailUri", QStringLiteral("data:image/png;base64,BBBB"));
        const QVariantMap saved = vm.save(QString::fromLatin1(t), draft, QString());
        REQUIRE(saved.value("ok").toBool());
        const auto record = store->load(t, saved.value("id").toString().toStdString());
        REQUIRE(record.has_value());
        CHECK(record->json.contains("imageUri"));
        if (record->json.contains("homebrewDraft")) {
            CHECK_FALSE(record->json["homebrewDraft"].contains("imageUri"));
            CHECK_FALSE(record->json["homebrewDraft"].contains("imageDetailUri"));
        }
        store->remove(t, saved.value("id").toString().toStdString());
    }
}

TEST_CASE("the bag shows an item's picture only when it is a picture", "[pictures][bag]") {
    auto* store = ContentService::instance().library();
    REQUIRE(store != nullptr);
    store->save("item", grimoire::OrderedJson{{"id", "hb_junk_item"},
                                              {"name", "Junk Item"},
                                              {"rulesetId", "dnd5e-2014"},
                                              {"features", grimoire::OrderedJson::array()},
                                              {"imageUri", "file:///c/not-a-picture.png"}});
    store->save("item", grimoire::OrderedJson{{"id", "hb_real_item"},
                                              {"name", "Real Item"},
                                              {"rulesetId", "dnd5e-2014"},
                                              {"features", grimoire::OrderedJson::array()},
                                              {"imageUri", "data:image/png;base64,AAAA"}});
    ContentService::instance().reloadHomebrew();
    {
        CharacterViewModel vm;
        QVariantMap spec{{"name", "Bag Test"},
                         {"rulesetId", "dnd5e-2014"},
                         {"classId", "fighter"},
                         {"raceId", "human"},
                         {"backgroundId", "acolyte"},
                         {"level", 1},
                         {"stats", QVariantMap{{"str", 15}, {"dex", 12}, {"con", 14}, {"int", 8}, {"wis", 10}, {"cha", 10}}}};
        REQUIRE(vm.creation()->createNew(spec).isEmpty());
        vm.bag()->addItem(QStringLiteral("hb_junk_item"));
        vm.bag()->addItem(QStringLiteral("hb_real_item"));
        QString junk = QStringLiteral("unset"), real;
        for (const QVariant& row : vm.bag()->property("inventory").toList()) {
            const QVariantMap m = row.toMap();
            if (m.value("itemId").toString() == QStringLiteral("hb_junk_item")) junk = m.value("imageUri").toString();
            if (m.value("itemId").toString() == QStringLiteral("hb_real_item")) real = m.value("imageUri").toString();
        }
        CHECK(junk.isEmpty());
        CHECK(real == QStringLiteral("data:image/png;base64,AAAA"));
    }
    store->remove("item", "hb_junk_item");
    store->remove("item", "hb_real_item");
    ContentService::instance().reloadHomebrew();
}
