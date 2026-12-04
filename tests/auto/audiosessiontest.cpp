// SPDX-License-Identifier: BSD-3-Clause
// Tests of AudioSession where the system has no audio session of the app: the calls answer
// ok, nothing is readable, and who leads the session is the app's choice.
#include "audiosession.h"

#include <QSignalSpy>
#include <QTest>

using namespace NativeExtras;

class AudioSessionTest : public QObject
{
    Q_OBJECT

private slots:
    void moduleLeadsByDefault();
    void appCanLead();
    void callsAnswerOkWithoutAnAudioSession();
    void noVolumeWithoutAnAudioSession();
};

void AudioSessionTest::moduleLeadsByDefault()
{
    QCOMPARE(AudioSession::instance()->control(), AudioSession::Control::Module);
}

void AudioSessionTest::appCanLead()
{
    AudioSession *session = AudioSession::instance();
    session->setControl(AudioSession::Control::App);
    QCOMPARE(session->control(), AudioSession::Control::App);
    session->setControl(AudioSession::Control::Module);
    QCOMPARE(session->control(), AudioSession::Control::Module);
}

void AudioSessionTest::callsAnswerOkWithoutAnAudioSession()
{
    AudioSession *session = AudioSession::instance();
    for (const AudioSession::Result &result :
         { session->setCategory(AudioSession::Mixing::Exclusive),
           session->setCategory(AudioSession::Mixing::MixWithOthers), session->activate() }) {
        QVERIFY(result.ok);
        QCOMPARE(result.code, 0);
        QVERIFY(result.text.isEmpty());
    }
    QVERIFY(!session->isOtherAudioPlaying());
}

void AudioSessionTest::noVolumeWithoutAnAudioSession()
{
    AudioSession *session = AudioSession::instance();
    QVERIFY(!session->outputVolume().has_value());
    QSignalSpy changed(session, &AudioSession::outputVolumeChanged);
    QCoreApplication::processEvents();
    QCOMPARE(changed.count(), 0);
}

QTEST_GUILESS_MAIN(AudioSessionTest)
#include "audiosessiontest.moc"
