// SPDX-License-Identifier: BSD-3-Clause
// The gallery's scenario program: Qt Quick Test runs tst_scenarios.qml (QUICK_TEST_SOURCE_DIR:
// this folder on a desktop, the resource ":/scenarios" in the iPhone bundle), which creates
// the gallery's window and drives it through ordered scenarios. The harness records a step
// log and a picture per step.
//
// It reads:
//   NATIVEEXTRAS_TEST_RUN_ID      required: the run's name, a plain file name;
//   NATIVEEXTRAS_TEST_OUTPUT_DIR  the run folder. Without it, as on an iPhone, where nobody
//                                 can name a path inside the app's container, the run folder
//                                 lies under the program's data directory;
//   NATIVEEXTRAS_TEST_SCENARIOS   optional: the scenarios to run, a comma list.
//
// Exit codes: 0 passed, 1 failed, 2 a missing or bad value (nothing started). The code
// follows the run's summary.json, which is also what a start script reads.
#include "scenariorun.h"

#include "refreshrate.h"

#include "quickuitest/config.h"
#include "quickuitest/rundefaults.h"
#include "quickuitest/runfiles.h"
#include "quickuitest/steplog.h"

#include <QStandardPaths>
#include <QString>
#include <QtQml/QQmlExtensionPlugin>
#include <QtQuickTest>

#include <cstdio>

// the harness's QML module is a static library
Q_IMPORT_QML_PLUGIN(QuickUiTestPlugin)

namespace {

constexpr int failed = 1;
constexpr int usageError = 2;

} // namespace

int main(int argc, char **argv)
{
    // Before the application object: offscreen on a desktop, the basic render loop on an
    // iPhone, each unless the caller chose.
    QuickUiTest::applyRunDefaults();
    // As the gallery's own main() does, so that the pages behave as in the app:
    // PlatformScroller needs every touch move, and the display runs at its full rate.
    qputenv("QML_NO_TOUCH_COMPRESSION", "1");
    NativeExtras::setHighRefreshRateEnabled(true);

    QuickUiTest::ConfigReader reader = QuickUiTest::ConfigReader::fromEnvironment();
    ScenarioRunValues values;
    values.runId = reader.word(QString::fromLatin1(runIdVariable), QStringLiteral("the run"));
    const QString dataDir = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)
        + QStringLiteral("/NativeExtrasGalleryScenarios");
    reader.setDefault(QString::fromLatin1(outputDirVariable),
                      QuickUiTest::runPlacesUnder(dataDir, values.runId).runDir);
    values.outputDir = reader.required(QString::fromLatin1(outputDirVariable),
                                       QStringLiteral("name the run folder"));
    values.scenarios = reader.text(QString::fromLatin1(scenariosVariable));
    if (!reader.ok()) {
        const QString text =
            reader.errorText(QStringLiteral("NativeExtrasGalleryScenarios cannot start:"));
        std::fputs(qPrintable(text + QLatin1Char('\n')), stderr);
        return usageError;
    }
    ScenarioRun::setValues(values);

    QTEST_SET_MAIN_SOURCE_PATH
    const int code =
        quick_test_main(argc, argv, "NativeExtrasGalleryScenarios", QUICK_TEST_SOURCE_DIR);

    // The run's own word decides; without a summary (a crash, an early way out of Qt Quick
    // Test) the run failed.
    const QString result = QuickUiTest::summaryResultIn(values.outputDir).value_or(QString());
    if (result == QuickUiTest::resultWord(QuickUiTest::RunResult::Passed) && code == 0)
        return 0;
    return failed;
}
