// Two running copies on the same files overwrote each other's campaigns and fights, the last to save winning (audit of 2026-12-24, 5).
#include "ui/OneCopy.h"
#include "ui/tests/AppHarness.h"

#include <catch2/catch_test_macros.hpp>

#include <QTemporaryDir>

#include <chrono>
#include <future>

using namespace apptest;

TEST_CASE("a second copy on the same files hands its character to the first and does not start", "[app][onecopy]") {
    QTemporaryDir dir;
    const QString lock = dir.filePath(QStringLiteral("campaigns.json.lock"));
    QStringList asked;
    {
        OneCopy first(lock);
        QObject::connect(&first, &OneCopy::asked, [&](const QString& file) { asked << file; });
        REQUIRE(first.isFirst());

        OneCopy second(lock);
        CHECK_FALSE(second.isFirst());
        // the second copy is another program: the first goes on running while it is asked
        const auto ask = [&](const QString& file) {
            auto answered = std::async(std::launch::async, [&] { return second.askFirst(file); });
            return waitFor([&] { return answered.wait_for(std::chrono::seconds(0)) == std::future_status::ready; }) && answered.get();
        };
        CHECK(ask(QStringLiteral("C:/tables/Bodo.json")));
        CHECK(waitFor([&] { return asked.size() == 1; }));
        CHECK(ask(QString()));   // started with no character: the first only comes to the front
        CHECK(waitFor([&] { return asked.size() == 2; }));
        CHECK(asked == QStringList{QStringLiteral("C:/tables/Bodo.json"), QString()});

        CHECK(OneCopy(dir.filePath(QStringLiteral("other.json.lock"))).isFirst());   // other files: a copy of its own
    }
    CHECK(OneCopy(lock).isFirst());   // the first has closed
    CHECK(OneCopy(QString()).isFirst());   // nothing is kept: nothing to protect
}
