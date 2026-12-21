// SPDX-License-Identifier: BSD-3-Clause
// TextScale: the table of the system's text sizes against the Flutter engine's numbers, and the
// singleton's change signals on the desktop, where the change comes through
// TextScaleBackend::apply() as the iOS backend delivers it. The iOS backend (the system's
// setting and its notification) is checked by hand on a device (tests/manual/text.md). Runs
// offscreen.
#include "textscale.h"
#include "textscale_p.h"

#include <QGuiApplication>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QSet>
#include <QSignalSpy>
#include <QTest>

#include <memory>

namespace NativeExtras {

class TextScaleTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void init();
    void cleanup();

    void factorMatchesFlutter_data();
    void factorMatchesFlutter();
    void unknownCategory();
    void tableHasTwelveDistinctSteps();
    void defaultOnTheDesktop();
    void applyChangesAndSignalsOnce();
    void applyUnknownGoesBackToDefault();
    void everyInstanceFollows();
    void newInstanceStartsWithTheCurrentValue();
    void detachedInstanceIsNotTouched();
    void destroyedInstanceIsNotTouched();
    void instanceTakenAwayDuringAChange();
    void instanceDeletedByItsOwnHandler();
    void handlerAppliesANewerStep();
    void qmlSingletonPerEngine();
};

void TextScaleTest::init()
{
    // the backend's state lives for the process; each test starts at the desktop's default
    TextScaleBackend::apply(QString());
}

void TextScaleTest::cleanup()
{
    TextScaleBackend::apply(QString());
}

void TextScaleTest::factorMatchesFlutter_data()
{
    QTest::addColumn<QString>("category");
    QTest::addColumn<double>("expected");

    // Flutter 3.41.7, engine/src/flutter/shell/platform/darwin/ios/framework/Source/
    // FlutterViewController.mm:2288-2345 (textScaleFactor): body sizes 14, 15, 16, 17, 19, 21,
    // 23 and 28, 33, 40, 47, 53 over 17 (UIContentSizeCategoryLarge is 1.0)
    QTest::newRow("extraSmall") << QStringLiteral("extraSmall") << 14.0 / 17.0;
    QTest::newRow("small") << QStringLiteral("small") << 15.0 / 17.0;
    QTest::newRow("medium") << QStringLiteral("medium") << 16.0 / 17.0;
    QTest::newRow("large") << QStringLiteral("large") << 1.0;
    QTest::newRow("extraLarge") << QStringLiteral("extraLarge") << 19.0 / 17.0;
    QTest::newRow("extraExtraLarge") << QStringLiteral("extraExtraLarge") << 21.0 / 17.0;
    QTest::newRow("extraExtraExtraLarge") << QStringLiteral("extraExtraExtraLarge") << 23.0 / 17.0;
    QTest::newRow("accessibilityMedium") << QStringLiteral("accessibilityMedium") << 28.0 / 17.0;
    QTest::newRow("accessibilityLarge") << QStringLiteral("accessibilityLarge") << 33.0 / 17.0;
    QTest::newRow("accessibilityExtraLarge")
            << QStringLiteral("accessibilityExtraLarge") << 40.0 / 17.0;
    QTest::newRow("accessibilityExtraExtraLarge")
            << QStringLiteral("accessibilityExtraExtraLarge") << 47.0 / 17.0;
    QTest::newRow("accessibilityExtraExtraExtraLarge")
            << QStringLiteral("accessibilityExtraExtraExtraLarge") << 53.0 / 17.0;
}

void TextScaleTest::factorMatchesFlutter()
{
    QFETCH(QString, category);
    QFETCH(double, expected);

    QVERIFY(isTextScaleCategory(category));
    QVERIFY2(qAbs(textScaleFactor(category) - expected) < 1e-12,
             qPrintable(QString::number(textScaleFactor(category), 'g', 17)));

    TextScale scale;
    TextScaleBackend::apply(category);
    QCOMPARE(scale.category(), category);
    QVERIFY(qAbs(scale.factor() - expected) < 1e-12);
}

void TextScaleTest::unknownCategory()
{
    // Flutter's last branch (FlutterViewController.mm:2342-2344): anything else is 1.0
    for (const QString &name : { QString(), QStringLiteral("unspecified"), QStringLiteral("Large"),
                                 QStringLiteral("huge") }) {
        QVERIFY2(!isTextScaleCategory(name), qPrintable(name));
        QCOMPARE(textScaleFactor(name), 1.0);
    }
}

void TextScaleTest::tableHasTwelveDistinctSteps()
{
    // UIKit has twelve steps besides Unspecified (UIContentSizeCategory.h); textscale_ios.mm
    // maps each of them to one of these names
    QCOMPARE(kTextScaleSteps.size(), size_t(12));
    QSet<QString> names;
    for (const TextScaleStep &step : kTextScaleSteps) {
        names.insert(QString(QStringView(step.category)));
        QVERIFY(step.bodySize > 0);
    }
    QCOMPARE(names.size(), 12);
}

void TextScaleTest::defaultOnTheDesktop()
{
    TextScale scale;
    QCOMPARE(scale.category(), QString());
    QCOMPARE(scale.factor(), 1.0);
}

void TextScaleTest::applyChangesAndSignalsOnce()
{
    TextScale scale;
    QSignalSpy factorSpy(&scale, &TextScale::factorChanged);
    QSignalSpy categorySpy(&scale, &TextScale::categoryChanged);

    TextScaleBackend::apply(QStringLiteral("extraLarge"));
    QCOMPARE(scale.category(), QStringLiteral("extraLarge"));
    QVERIFY(qAbs(scale.factor() - 19.0 / 17.0) < 1e-12);
    QCOMPARE(factorSpy.count(), 1);
    QCOMPARE(categorySpy.count(), 1);

    // the same again: nothing changed, nothing is told
    TextScaleBackend::apply(QStringLiteral("extraLarge"));
    QCOMPARE(factorSpy.count(), 1);
    QCOMPARE(categorySpy.count(), 1);

    // "large" and "" have the same factor: only the category changes
    TextScaleBackend::apply(QStringLiteral("large"));
    QCOMPARE(factorSpy.count(), 2);
    QCOMPARE(categorySpy.count(), 2);
    TextScaleBackend::apply(QString());
    QCOMPARE(scale.category(), QString());
    QCOMPARE(scale.factor(), 1.0);
    QCOMPARE(factorSpy.count(), 2);
    QCOMPARE(categorySpy.count(), 3);
}

void TextScaleTest::applyUnknownGoesBackToDefault()
{
    TextScale scale;
    TextScaleBackend::apply(QStringLiteral("small"));
    QSignalSpy factorSpy(&scale, &TextScale::factorChanged);
    QSignalSpy categorySpy(&scale, &TextScale::categoryChanged);

    // a step the table does not know (a later system's) reads as unknown
    TextScaleBackend::apply(QStringLiteral("somethingNew"));
    QCOMPARE(scale.category(), QString());
    QCOMPARE(scale.factor(), 1.0);
    QCOMPARE(factorSpy.count(), 1);
    QCOMPARE(categorySpy.count(), 1);
}

void TextScaleTest::everyInstanceFollows()
{
    // one singleton per QML engine: every one of them follows, not only the last
    TextScale first;
    TextScale second;
    QSignalSpy firstSpy(&first, &TextScale::factorChanged);
    QSignalSpy secondSpy(&second, &TextScale::factorChanged);

    TextScaleBackend::apply(QStringLiteral("accessibilityMedium"));
    QCOMPARE(first.category(), QStringLiteral("accessibilityMedium"));
    QCOMPARE(second.category(), QStringLiteral("accessibilityMedium"));
    QVERIFY(qAbs(first.factor() - 28.0 / 17.0) < 1e-12);
    QVERIFY(qAbs(second.factor() - 28.0 / 17.0) < 1e-12);
    QCOMPARE(firstSpy.count(), 1);
    QCOMPARE(secondSpy.count(), 1);
}

void TextScaleTest::newInstanceStartsWithTheCurrentValue()
{
    TextScale first;
    TextScaleBackend::apply(QStringLiteral("extraExtraLarge"));

    TextScale later;
    QCOMPARE(later.category(), QStringLiteral("extraExtraLarge"));
    QVERIFY(qAbs(later.factor() - 21.0 / 17.0) < 1e-12);
}

void TextScaleTest::detachedInstanceIsNotTouched()
{
    TextScale kept;
    TextScale gone;
    TextScaleBackend::detach(&gone);
    QSignalSpy goneSpy(&gone, &TextScale::categoryChanged);

    TextScaleBackend::apply(QStringLiteral("medium"));
    QCOMPARE(kept.category(), QStringLiteral("medium"));
    QCOMPARE(gone.category(), QString());
    QCOMPARE(goneSpy.count(), 0);
}

void TextScaleTest::destroyedInstanceIsNotTouched()
{
    // the destructor detaches: the backend's list no longer holds it, and a change after it
    // reaches the instances that live
    const qsizetype before = TextScaleBackend::attachedCount();
    TextScale kept;
    auto gone = std::make_unique<TextScale>();
    QCOMPARE(TextScaleBackend::attachedCount(), before + 2);
    gone.reset();
    QCOMPARE(TextScaleBackend::attachedCount(), before + 1);
    TextScaleBackend::apply(QStringLiteral("accessibilityLarge"));
    QCOMPARE(kept.category(), QStringLiteral("accessibilityLarge"));
}

void TextScaleTest::instanceTakenAwayDuringAChange()
{
    // A handler of the first instance's signal takes the second away before the change reaches
    // it (an engine torn down by a binding): the change skips it. Its destructor would detach
    // it the same way; detached but alive, the test can see that it is not written to.
    TextScale first;
    TextScale second;
    QSignalSpy secondSpy(&second, &TextScale::categoryChanged);
    connect(&first, &TextScale::categoryChanged, this,
            [&second] { TextScaleBackend::detach(&second); });
    TextScaleBackend::apply(QStringLiteral("small"));
    QCOMPARE(first.category(), QStringLiteral("small"));
    QCOMPARE(second.category(), QString());
    QCOMPARE(secondSpy.count(), 0);
}

void TextScaleTest::instanceDeletedByItsOwnHandler()
{
    // A handler of categoryChanged deletes the instance that emits it (its engine torn down by
    // a binding): factorChanged must not follow on the deleted object, and the instances after
    // it still take the change.
    const qsizetype before = TextScaleBackend::attachedCount();
    auto *first = new TextScale;
    TextScale second;
    int firstFactorChanges = 0;
    connect(first, &TextScale::factorChanged, this,
            [&firstFactorChanges] { ++firstFactorChanges; });
    connect(first, &TextScale::categoryChanged, this, [&first] {
        delete first;
        first = nullptr;
    });
    TextScaleBackend::apply(QStringLiteral("extraLarge"));
    QVERIFY(!first);
    QCOMPARE(firstFactorChanges, 0);
    QCOMPARE(TextScaleBackend::attachedCount(), before + 1);
    QCOMPARE(second.category(), QStringLiteral("extraLarge"));
    QVERIFY(qAbs(second.factor() - 19.0 / 17.0) < 1e-12);
}

void TextScaleTest::handlerAppliesANewerStep()
{
    // a handler of the first instance applies another step while the first change goes on: every
    // instance ends at the newer one, none at the older
    TextScale first;
    TextScale second;
    connect(&first, &TextScale::categoryChanged, this, [&first] {
        if (first.category() == QStringLiteral("large"))
            TextScaleBackend::apply(QStringLiteral("small"));
    });
    TextScaleBackend::apply(QStringLiteral("large"));
    QCOMPARE(first.category(), QStringLiteral("small"));
    QCOMPARE(second.category(), QStringLiteral("small"));
    QVERIFY(qAbs(second.factor() - 15.0 / 17.0) < 1e-12);
}

void TextScaleTest::qmlSingletonPerEngine()
{
    static const QByteArray scene = R"(
import QtQml
import NativeExtras.Text

QtObject {
    property real factor: TextScale.factor
    property string category: TextScale.category
}
)";
    QQmlEngine firstEngine;
    QQmlEngine secondEngine;
    QQmlComponent firstComponent(&firstEngine);
    firstComponent.setData(scene, QUrl(QStringLiteral("textscale.qml")));
    std::unique_ptr<QObject> first(firstComponent.create());
    QVERIFY2(first, qPrintable(firstComponent.errorString()));
    QQmlComponent secondComponent(&secondEngine);
    secondComponent.setData(scene, QUrl(QStringLiteral("textscale.qml")));
    std::unique_ptr<QObject> second(secondComponent.create());
    QVERIFY2(second, qPrintable(secondComponent.errorString()));

    QCOMPARE(first->property("factor").toReal(), 1.0);
    QCOMPARE(first->property("category").toString(), QString());

    TextScaleBackend::apply(QStringLiteral("extraSmall"));
    for (QObject *object : { first.get(), second.get() }) {
        QCOMPARE(object->property("category").toString(), QStringLiteral("extraSmall"));
        QVERIFY(qAbs(object->property("factor").toReal() - 14.0 / 17.0) < 1e-12);
    }
}

} // namespace NativeExtras

QTEST_MAIN(NativeExtras::TextScaleTest)
#include "textscaletest.moc"
