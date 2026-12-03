// SPDX-License-Identifier: BSD-3-Clause
// What a scenario file reads from the run: the QML singleton ScenarioRun of the module
// NativeExtrasGalleryScenarios. The values are the checked environment, set once by main()
// before any QML loads. The names of the variables and of the marker lines are this
// repo's own; the harness knows none of them.
#pragma once

#include <QObject>
#include <QString>
#include <QtQml/qqmlregistration.h>

// The variables the program reads, as the start scripts in tools/ set them.
inline constexpr char runIdVariable[] = "NATIVEEXTRAS_TEST_RUN_ID";
inline constexpr char outputDirVariable[] = "NATIVEEXTRAS_TEST_OUTPUT_DIR";
inline constexpr char scenariosVariable[] = "NATIVEEXTRAS_TEST_SCENARIOS";

struct ScenarioRunValues
{
    // The run's name in summary.json.
    QString runId;
    // The run folder, absolute.
    QString outputDir;
    // The scenarios to run as a comma list; empty: all.
    QString scenarios;
};

class ScenarioRun : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(QString runId READ runId CONSTANT FINAL)
    Q_PROPERTY(QString outputDir READ outputDir CONSTANT FINAL)
    Q_PROPERTY(QString scenarios READ scenarios CONSTANT FINAL)
    Q_PROPERTY(QString scenariosVariable READ scenariosVariableName CONSTANT FINAL)
    // The stdout marker lines the start scripts read.
    Q_PROPERTY(QString outputMarker READ outputMarker CONSTANT FINAL)
    Q_PROPERTY(QString resultMarker READ resultMarker CONSTANT FINAL)

public:
    using QObject::QObject;

    static void setValues(const ScenarioRunValues &values) { s_values = values; }

    QString runId() const { return s_values.runId; }
    QString outputDir() const { return s_values.outputDir; }
    QString scenarios() const { return s_values.scenarios; }
    QString scenariosVariableName() const { return QString::fromLatin1(scenariosVariable); }
    QString outputMarker() const { return QStringLiteral("NATIVEEXTRAS_TEST_OUTPUT"); }
    QString resultMarker() const { return QStringLiteral("NATIVEEXTRAS_TEST_RESULT"); }

private:
    static inline ScenarioRunValues s_values;
};
