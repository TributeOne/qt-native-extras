// SPDX-License-Identifier: BSD-3-Clause
// Tests of MediaSession's platform-independent part: what reaches a backend and when, and
// where the system's commands and events arrive. Runs without a system backend
// (testmediasessionbackend.h) and on a clock of its own.
#include "testmediasessionbackend.h"

#include "mediasession.h"
#include "mediasessionhub_p.h"

#include <QImage>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include <memory>

using namespace NativeExtras;
using Command = MediaSessionBackend::Command;

class MediaSessionTest : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void cleanup();

    void unavailableWithoutBackend();
    void nothingSentWhileInactive();
    void activeSendsEverything();
    void changesAreSentOncePerPass();
    void unchangedValuesAreNotSent();
    void positionFollowingTheClockIsNotSent();
    void positionDriftIsSent();
    void positionWhilePaused();
    void stateChangeSendsPosition();
    void positionIsExtrapolatedBetweenSamples();
    void newItemSendsPosition();
    void positionStopsAtDuration();
    void toggleFollowsPlaybackState();
    void commandsBecomeSignals();
    void disabledCommandsAreRefused();
    void seekIsClampedAndAnswered();
    void eventsBecomeSignals();
    void nothingArrivesWithoutActiveSession();
    void lastActivatedSessionIsShown();
    void destroyedSessionGivesWay();
    void inactiveEndsTheSession();
    void artworkLoads();
    void qmlInterface();

private:
    // one pass of the event loop: the hub sends what changed
    void pass() { QCoreApplication::processEvents(); }

    TestMediaSessionBackend *m_backend = nullptr;
    qint64 m_now = 0;
};

void MediaSessionTest::init()
{
    m_now = 1000;
    MediaSessionHub::instance()->setClock([this] { return m_now; });
    m_backend = TestMediaSessionBackend::install();
}

void MediaSessionTest::cleanup()
{
    pass();
    TestMediaSessionBackend::uninstall();
    m_backend = nullptr;
    MediaSessionHub::instance()->setClock(nullptr);
}

void MediaSessionTest::unavailableWithoutBackend()
{
    // as on a platform without a backend (mediasession_stub.cpp)
    TestMediaSessionBackend::uninstall();
    MediaSession session;
    QVERIFY(!session.isAvailable());
    QSignalSpy play(&session, &MediaSession::playRequested);
    session.metadata()->setTitle("Title");
    session.setActive(true);
    session.setPlaybackState(MediaSession::Playing);
    session.setPosition(5000);
    pass();
    QVERIFY(session.isActive());
    QCOMPARE(session.position(), 5000);
    QCOMPARE(play.count(), 0);
    session.setActive(false);
    pass();

    m_backend = TestMediaSessionBackend::install();
    MediaSession other;
    QVERIFY(other.isAvailable());
}

void MediaSessionTest::nothingSentWhileInactive()
{
    MediaSession session;
    session.metadata()->setTitle("Title");
    session.setPlaybackState(MediaSession::Playing);
    session.setPosition(5000);
    session.setCanGoNext(true);
    pass();
    QVERIFY(m_backend->calls.isEmpty());
    QVERIFY(!m_backend->active);
}

void MediaSessionTest::activeSendsEverything()
{
    MediaSession session;
    session.metadata()->setTitle("Title");
    session.metadata()->setArtist("Artist");
    session.metadata()->setAlbum("Album");
    session.metadata()->setArtwork(QUrl("qrc:/artwork.png"));
    session.metadata()->setDuration(215000);
    session.setPlaybackState(MediaSession::Paused);
    session.setPosition(42000);
    session.setCanGoNext(true);
    session.setCanSeek(true);
    session.setActive(true);
    QVERIFY(m_backend->calls.isEmpty()); // not before the event loop runs
    pass();

    QCOMPARE(m_backend->calls,
             QStringList({ "active", "capabilities", "metadata", "playback" }));
    QVERIFY(m_backend->active);
    const auto metadata = m_backend->metadata.last();
    QCOMPARE(metadata.title, "Title");
    QCOMPARE(metadata.artist, "Artist");
    QCOMPARE(metadata.album, "Album");
    QCOMPARE(metadata.artwork, QUrl("qrc:/artwork.png"));
    QCOMPARE(metadata.duration, 215000);
    QCOMPARE(m_backend->playback.last().state, MediaSession::Paused);
    QCOMPARE(m_backend->playback.last().position, 42000);
    const auto capabilities = m_backend->capabilities.last();
    QVERIFY(capabilities.next);
    QVERIFY(!capabilities.previous);
    QVERIFY(capabilities.seek);
}

void MediaSessionTest::changesAreSentOncePerPass()
{
    MediaSession session;
    session.setActive(true);
    pass();
    m_backend->calls.clear();

    // a new track: everything changes in a row
    session.metadata()->setTitle("Second");
    session.metadata()->setArtist("Artist");
    session.metadata()->setDuration(180000);
    session.setPosition(0);
    session.setPlaybackState(MediaSession::Playing);
    session.setCanGoPrevious(true);
    pass();
    QCOMPARE(m_backend->calls, QStringList({ "capabilities", "metadata", "playback" }));
    QCOMPARE(m_backend->metadata.last().title, "Second");
    QCOMPARE(m_backend->metadata.last().duration, 180000);
    QCOMPARE(m_backend->playback.last().state, MediaSession::Playing);
    QVERIFY(m_backend->capabilities.last().previous);

    m_backend->calls.clear();
    pass();
    QVERIFY(m_backend->calls.isEmpty());
}

void MediaSessionTest::unchangedValuesAreNotSent()
{
    MediaSession session;
    session.metadata()->setTitle("Title");
    session.setActive(true);
    pass();
    m_backend->calls.clear();

    session.metadata()->setTitle("Other");
    session.metadata()->setTitle("Title");
    session.setCanSeek(true);
    session.setCanSeek(false);
    session.setPlaybackState(MediaSession::Stopped);
    pass();
    QVERIFY(m_backend->calls.isEmpty());
}

void MediaSessionTest::positionFollowingTheClockIsNotSent()
{
    MediaSession session;
    session.setPlaybackState(MediaSession::Playing);
    session.setActive(true);
    pass();
    QCOMPARE(m_backend->playback.size(), 1);

    // a player's position, 10 times a second for a minute, with some jitter
    QSignalSpy positions(&session, &MediaSession::positionChanged);
    for (int i = 1; i <= 600; ++i) {
        m_now += 100;
        session.setPosition(i * 100 + (i % 7) * 20 - 60);
        pass();
    }
    QCOMPARE(positions.count(), 600);
    QCOMPARE(m_backend->playback.size(), 1);
}

void MediaSessionTest::positionDriftIsSent()
{
    const qint64 tolerance = MediaSessionHub::PositionTolerance;
    MediaSession session;
    session.setPlaybackState(MediaSession::Playing);
    session.setActive(true);
    pass();
    QCOMPARE(m_backend->playback.size(), 1);

    // just inside the tolerance, ahead and behind: not sent
    m_now += 1000;
    session.setPosition(1000 + tolerance - 1);
    pass();
    session.setPosition(1000 - tolerance + 1);
    pass();
    QCOMPARE(m_backend->playback.size(), 1);

    // at the tolerance: sent, and the system counts on from there
    session.setPosition(1000 + tolerance);
    pass();
    QCOMPARE(m_backend->playback.size(), 2);
    QCOMPARE(m_backend->playback.last().position, 1000 + tolerance);
    m_now += 2000;
    session.setPosition(3000 + tolerance);
    pass();
    QCOMPARE(m_backend->playback.size(), 2);

    // a seek back
    session.setPosition(200);
    pass();
    QCOMPARE(m_backend->playback.size(), 3);
    QCOMPARE(m_backend->playback.last().position, 200);

    // a stalled player: the same position again and again runs behind the clock
    for (int i = 0; i < 4; ++i) {
        m_now += 100;
        session.setPosition(200);
        pass();
    }
    QCOMPARE(m_backend->playback.size(), 3);
    m_now += 100;
    session.setPosition(200);
    pass();
    QCOMPARE(m_backend->playback.size(), 4);
    QCOMPARE(m_backend->playback.last().position, 200);

    // several jumps in one pass: one call with the last one
    session.setPosition(50000);
    session.setPosition(60000);
    session.setPosition(70000);
    pass();
    QCOMPARE(m_backend->playback.size(), 5);
    QCOMPARE(m_backend->playback.last().position, 70000);
}

void MediaSessionTest::positionWhilePaused()
{
    MediaSession session;
    session.setPlaybackState(MediaSession::Paused);
    session.setPosition(10000);
    session.setActive(true);
    pass();
    QCOMPARE(m_backend->playback.size(), 1);

    // time passes, the position stands: nothing to say
    m_now += 60000;
    session.setPosition(10000);
    session.setPosition(10100);
    pass();
    QCOMPARE(m_backend->playback.size(), 1);

    session.setPosition(20000);
    pass();
    QCOMPARE(m_backend->playback.size(), 2);
    QCOMPARE(m_backend->playback.last().state, MediaSession::Paused);
    QCOMPARE(m_backend->playback.last().position, 20000);
}

void MediaSessionTest::stateChangeSendsPosition()
{
    MediaSession session;
    session.setPosition(3000);
    session.setActive(true);
    pass();
    QCOMPARE(m_backend->playback.last().state, MediaSession::Stopped);

    session.setPlaybackState(MediaSession::Playing);
    pass();
    QCOMPARE(m_backend->playback.size(), 2);
    QCOMPARE(m_backend->playback.last().state, MediaSession::Playing);
    QCOMPARE(m_backend->playback.last().position, 3000);

    m_now += 4000;
    session.setPosition(7010);
    session.setPlaybackState(MediaSession::Paused);
    pass();
    QCOMPARE(m_backend->playback.size(), 3);
    QCOMPARE(m_backend->playback.last().state, MediaSession::Paused);
    QCOMPARE(m_backend->playback.last().position, 7010);
}

void MediaSessionTest::positionIsExtrapolatedBetweenSamples()
{
    // an app that sets the position only when it starts or seeks
    MediaSession session;
    session.setPosition(10000);
    session.setPlaybackState(MediaSession::Playing);
    session.setActive(true);
    pass();
    QCOMPARE(m_backend->playback.last().position, 10000);

    m_now += 5000;
    session.setPlaybackState(MediaSession::Paused);
    m_now += 3000; // paused: the position stands
    pass();
    QCOMPARE(m_backend->playback.last().state, MediaSession::Paused);
    QCOMPARE(m_backend->playback.last().position, 15000);
    QCOMPARE(session.position(), 10000); // the property is the app's

    session.setPlaybackState(MediaSession::Playing);
    m_now += 2000;
    session.metadata()->setTitle("Title"); // sent 2 s into playing again
    pass();
    QCOMPARE(m_backend->playback.last().position, 17000);
}

void MediaSessionTest::newItemSendsPosition()
{
    MediaSession session;
    session.metadata()->setTitle("First");
    session.setPlaybackState(MediaSession::Playing);
    session.setActive(true);
    pass();
    m_now += 200;
    m_backend->calls.clear();

    // the next item starts within the tolerance of where the last one was
    session.metadata()->setTitle("Second");
    session.setPosition(0);
    pass();
    QCOMPARE(m_backend->calls, QStringList({ "metadata", "playback" }));
    QCOMPARE(m_backend->playback.last().position, 0);
}

void MediaSessionTest::positionStopsAtDuration()
{
    MediaSession session;
    session.metadata()->setDuration(30000);
    session.setPosition(29000);
    session.setPlaybackState(MediaSession::Playing);
    session.setActive(true);
    pass();
    m_now += 5000;
    session.setPlaybackState(MediaSession::Paused);
    pass();
    QCOMPARE(m_backend->playback.last().position, 30000);

    session.setPosition(-5);
    QCOMPARE(session.position(), 0);
    session.metadata()->setDuration(-1);
    QCOMPARE(session.metadata()->duration(), 0);
}

void MediaSessionTest::toggleFollowsPlaybackState()
{
    MediaSession session;
    session.setActive(true);
    pass();
    QSignalSpy play(&session, &MediaSession::playRequested);
    QSignalSpy pause(&session, &MediaSession::pauseRequested);

    QVERIFY(m_backend->command(Command::TogglePlayPause)); // Stopped
    QCOMPARE(play.count(), 1);
    QCOMPARE(pause.count(), 0);

    session.setPlaybackState(MediaSession::Playing);
    QVERIFY(m_backend->command(Command::TogglePlayPause));
    QCOMPARE(play.count(), 1);
    QCOMPARE(pause.count(), 1);

    session.setPlaybackState(MediaSession::Paused);
    QVERIFY(m_backend->command(Command::TogglePlayPause));
    QCOMPARE(play.count(), 2);
    QCOMPARE(pause.count(), 1);
}

void MediaSessionTest::commandsBecomeSignals()
{
    MediaSession session;
    session.setCanGoNext(true);
    session.setCanGoPrevious(true);
    session.setCanSeek(true);
    session.setActive(true);
    pass();
    QSignalSpy play(&session, &MediaSession::playRequested);
    QSignalSpy pause(&session, &MediaSession::pauseRequested);
    QSignalSpy next(&session, &MediaSession::nextRequested);
    QSignalSpy previous(&session, &MediaSession::previousRequested);
    QSignalSpy seek(&session, &MediaSession::seekRequested);
    QSignalSpy state(&session, &MediaSession::playbackStateChanged);
    QSignalSpy position(&session, &MediaSession::positionChanged);

    QVERIFY(m_backend->command(Command::Play));
    QVERIFY(m_backend->command(Command::Pause));
    QVERIFY(m_backend->command(Command::Next));
    QVERIFY(m_backend->command(Command::Previous));
    QVERIFY(m_backend->command(Command::Seek, 12345));
    QCOMPARE(play.count(), 1);
    QCOMPARE(pause.count(), 1);
    QCOMPARE(next.count(), 1);
    QCOMPARE(previous.count(), 1);
    QCOMPARE(seek.count(), 1);
    QCOMPARE(seek.first().first().toLongLong(), 12345);
    // the session changes nothing by itself
    QCOMPARE(state.count(), 0);
    QCOMPARE(position.count(), 0);
    QCOMPARE(session.playbackState(), MediaSession::Stopped);
}

void MediaSessionTest::disabledCommandsAreRefused()
{
    MediaSession session;
    session.setActive(true);
    pass();
    const auto sent = m_backend->capabilities.last();
    QVERIFY(!sent.next && !sent.previous && !sent.seek);
    QSignalSpy next(&session, &MediaSession::nextRequested);
    QSignalSpy previous(&session, &MediaSession::previousRequested);
    QSignalSpy seek(&session, &MediaSession::seekRequested);

    QVERIFY(!m_backend->command(Command::Next));
    QVERIFY(!m_backend->command(Command::Previous));
    QVERIFY(!m_backend->command(Command::Seek, 1000));
    QCOMPARE(next.count() + previous.count() + seek.count(), 0);

    session.setCanGoNext(true);
    pass();
    QVERIFY(m_backend->capabilities.last().next);
    QVERIFY(!m_backend->capabilities.last().previous);
    QVERIFY(m_backend->command(Command::Next));
    QVERIFY(!m_backend->command(Command::Previous));
    QCOMPARE(next.count(), 1);

    session.setCanGoNext(false);
    session.setCanGoPrevious(true);
    session.setCanSeek(true);
    pass();
    const auto last = m_backend->capabilities.last();
    QVERIFY(!last.next && last.previous && last.seek);
    QVERIFY(!m_backend->command(Command::Next));
    QVERIFY(m_backend->command(Command::Previous));
    QVERIFY(m_backend->command(Command::Seek, 1000));
}

void MediaSessionTest::seekIsClampedAndAnswered()
{
    MediaSession session;
    session.metadata()->setDuration(30000);
    session.setCanSeek(true);
    session.setPlaybackState(MediaSession::Paused);
    session.setPosition(10000);
    session.setActive(true);
    pass();
    QCOMPARE(m_backend->playback.size(), 1);
    QSignalSpy seek(&session, &MediaSession::seekRequested);

    QVERIFY(m_backend->command(Command::Seek, 99000));
    QVERIFY(m_backend->command(Command::Seek, -10));
    QCOMPARE(seek.at(0).first().toLongLong(), 30000);
    QCOMPARE(seek.at(1).first().toLongLong(), 0);

    // the app ignored the seeks: the system, which shows the asked position, is told
    // where the app still is
    pass();
    QCOMPARE(m_backend->playback.size(), 2);
    QCOMPARE(m_backend->playback.last().position, 10000);

    // the app follows a seek that is closer than the tolerance: sent all the same
    connect(&session, &MediaSession::seekRequested, &session,
            [&session](qint64 position) { session.setPosition(position); });
    QVERIFY(m_backend->command(Command::Seek, 10100));
    pass();
    QCOMPARE(m_backend->playback.size(), 3);
    QCOMPARE(m_backend->playback.last().position, 10100);
}

void MediaSessionTest::eventsBecomeSignals()
{
    MediaSession session;
    session.setPlaybackState(MediaSession::Playing);
    session.setActive(true);
    pass();
    QSignalSpy interrupted(&session, &MediaSession::interrupted);
    QSignalSpy ended(&session, &MediaSession::interruptionEnded);
    QSignalSpy disconnected(&session, &MediaSession::outputDisconnected);
    QSignalSpy pause(&session, &MediaSession::pauseRequested);

    m_backend->interrupted();
    QCOMPARE(interrupted.count(), 1);
    m_backend->interruptionEnded(true);
    m_backend->interruptionEnded(false);
    QCOMPARE(ended.count(), 2);
    QCOMPARE(ended.at(0).first().toBool(), true);
    QCOMPARE(ended.at(1).first().toBool(), false);
    m_backend->outputDisconnected();
    QCOMPARE(disconnected.count(), 1);
    // events are not commands, and the state stays the app's
    QCOMPARE(pause.count(), 0);
    QCOMPARE(session.playbackState(), MediaSession::Playing);
}

void MediaSessionTest::nothingArrivesWithoutActiveSession()
{
    MediaSession session;
    session.setCanGoNext(true);
    QSignalSpy play(&session, &MediaSession::playRequested);
    QSignalSpy next(&session, &MediaSession::nextRequested);
    QSignalSpy interrupted(&session, &MediaSession::interrupted);
    QVERIFY(!m_backend->command(Command::Play));
    QVERIFY(!m_backend->command(Command::Next));
    m_backend->interrupted();
    m_backend->interruptionEnded(true);
    m_backend->outputDisconnected();
    QCOMPARE(play.count() + next.count() + interrupted.count(), 0);
}

void MediaSessionTest::lastActivatedSessionIsShown()
{
    MediaSession first;
    first.metadata()->setTitle("First");
    first.setCanGoNext(true);
    first.setPlaybackState(MediaSession::Playing);
    first.setActive(true);
    pass();
    QCOMPARE(m_backend->metadata.last().title, "First");

    MediaSession second;
    second.metadata()->setTitle("Second");
    second.setPosition(9000);
    second.setActive(true);
    pass();
    // shown instead, without the backend going inactive in between
    QCOMPARE(m_backend->calls.count("active"), 1);
    QCOMPARE(m_backend->calls.count("inactive"), 0);
    QCOMPARE(m_backend->metadata.last().title, "Second");
    QCOMPARE(m_backend->playback.last().state, MediaSession::Stopped);
    QCOMPARE(m_backend->playback.last().position, 9000);
    QVERIFY(!m_backend->capabilities.last().next);

    // commands and events go to the shown session only
    QSignalSpy firstPlay(&first, &MediaSession::playRequested);
    QSignalSpy firstPause(&first, &MediaSession::pauseRequested);
    QSignalSpy firstInterrupted(&first, &MediaSession::interrupted);
    QSignalSpy secondPlay(&second, &MediaSession::playRequested);
    QSignalSpy secondInterrupted(&second, &MediaSession::interrupted);
    QVERIFY(m_backend->command(Command::TogglePlayPause)); // by the second's state
    QVERIFY(!m_backend->command(Command::Next)); // the first could, the second cannot
    m_backend->interrupted();
    QCOMPARE(secondPlay.count(), 1);
    QCOMPARE(secondInterrupted.count(), 1);
    QCOMPARE(firstPlay.count() + firstPause.count() + firstInterrupted.count(), 0);

    // changes of the session behind are not sent
    const qsizetype calls = m_backend->calls.size();
    first.metadata()->setTitle("First, changed");
    first.setPosition(60000);
    first.setPlaybackState(MediaSession::Paused);
    first.setCanGoPrevious(true);
    pass();
    QCOMPARE(m_backend->calls.size(), calls);

    // the second ends: the first returns with what it holds now
    m_now += 5000;
    second.setActive(false);
    pass();
    QCOMPARE(m_backend->calls.count("inactive"), 0);
    QVERIFY(m_backend->active);
    QCOMPARE(m_backend->metadata.last().title, "First, changed");
    QCOMPARE(m_backend->playback.last().state, MediaSession::Paused);
    QCOMPARE(m_backend->playback.last().position, 60000);
    QVERIFY(m_backend->capabilities.last().next);
    QVERIFY(m_backend->capabilities.last().previous);
    QVERIFY(m_backend->command(Command::Play));
    QCOMPARE(firstPlay.count(), 1);
    QCOMPARE(secondPlay.count(), 1);

    // active again: on top again
    second.setActive(true);
    pass();
    QCOMPARE(m_backend->metadata.last().title, "Second");
}

void MediaSessionTest::destroyedSessionGivesWay()
{
    MediaSession first;
    first.metadata()->setTitle("First");
    first.setActive(true);
    {
        MediaSession second;
        second.metadata()->setTitle("Second");
        second.setActive(true);
        pass();
        QCOMPARE(m_backend->metadata.last().title, "Second");
    }
    pass();
    QCOMPARE(m_backend->metadata.last().title, "First");
    QVERIFY(m_backend->active);
    QVERIFY(m_backend->command(Command::Play));

    // a session created and destroyed within one pass leaves no trace
    const qsizetype calls = m_backend->calls.size();
    {
        MediaSession third;
        third.setActive(true);
    }
    pass();
    QCOMPARE(m_backend->calls.size(), calls);
}

void MediaSessionTest::inactiveEndsTheSession()
{
    auto session = std::make_unique<MediaSession>();
    session->metadata()->setTitle("Title");
    session->setActive(true);
    pass();
    QVERIFY(m_backend->active);

    session->setActive(false);
    pass();
    QVERIFY(!m_backend->active);
    QCOMPARE(m_backend->calls.last(), "inactive");
    QVERIFY(!m_backend->command(Command::Play));

    // active again: everything again
    m_backend->calls.clear();
    session->setActive(true);
    pass();
    QCOMPARE(m_backend->calls,
             QStringList({ "active", "capabilities", "metadata", "playback" }));

    session.reset();
    pass();
    QVERIFY(!m_backend->active);
    QCOMPARE(m_backend->calls.last(), "inactive");
}

void MediaSessionTest::artworkLoads()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath("artwork.png");
    QImage image(8, 6, QImage::Format_RGB32);
    image.fill(Qt::gray);
    QVERIFY(image.save(path));

    QCOMPARE(MediaSessionBackend::loadArtwork(QUrl::fromLocalFile(path)).size(), QSize(8, 6));
    // a greyscale file too comes back in the one format the backends hand on
    const QString greyPath = dir.filePath("grey.png");
    QImage grey(8, 6, QImage::Format_Grayscale8);
    grey.fill(96);
    QVERIFY(grey.save(greyPath));
    const QImage loaded = MediaSessionBackend::loadArtwork(QUrl::fromLocalFile(greyPath));
    QCOMPARE(loaded.format(), QImage::Format_RGBA8888_Premultiplied);
    QCOMPARE(qRed(loaded.pixel(0, 0)), 96);
    QVERIFY(MediaSessionBackend::loadArtwork(QUrl()).isNull());
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("cannot load the artwork"));
    QVERIFY(MediaSessionBackend::loadArtwork(QUrl("qrc:/no/such/artwork.png")).isNull());
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression("cannot load the artwork"));
    QVERIFY(MediaSessionBackend::loadArtwork(QUrl("https://example.com/artwork.png")).isNull());
}

void MediaSessionTest::qmlInterface()
{
    QQmlEngine engine;
    QQmlComponent component(&engine);
    component.setData(R"(
        import QtQml
        import NativeExtras.Media

        MediaSession {
            property int plays: 0
            property real seekTarget: -1
            property bool resume: false

            active: true
            metadata.title: "Title"
            metadata.artist: "Artist"
            metadata.album: "Album"
            metadata.artwork: "qrc:/artwork.png"
            metadata.duration: 215000
            playbackState: MediaSession.Playing
            position: 42000
            canGoNext: true
            canSeek: true
            onPlayRequested: plays++
            onPauseRequested: playbackState = MediaSession.Paused
            onSeekRequested: position => seekTarget = position
            onInterruptionEnded: shouldResume => resume = shouldResume
        }
    )", QUrl("qrc:/test.qml"));
    std::unique_ptr<QObject> object(component.create());
    QVERIFY2(object, qPrintable(component.errorString()));
    auto *session = qobject_cast<MediaSession *>(object.get());
    QVERIFY(session);
    QCOMPARE(object->property("available").toBool(), true);
    pass();
    QCOMPARE(m_backend->metadata.last().title, "Title");
    QCOMPARE(m_backend->metadata.last().artwork, QUrl("qrc:/artwork.png"));
    QCOMPARE(m_backend->metadata.last().duration, 215000);
    QCOMPARE(m_backend->playback.last().state, MediaSession::Playing);
    QCOMPARE(m_backend->playback.last().position, 42000);
    QVERIFY(m_backend->capabilities.last().next);

    QVERIFY(m_backend->command(Command::TogglePlayPause));
    QCOMPARE(session->playbackState(), MediaSession::Paused);
    QVERIFY(m_backend->command(Command::TogglePlayPause));
    QCOMPARE(object->property("plays").toInt(), 1);
    QVERIFY(m_backend->command(Command::Seek, 100000));
    QCOMPARE(object->property("seekTarget").toDouble(), 100000.0);
    m_backend->interruptionEnded(true);
    QCOMPARE(object->property("resume").toBool(), true);
}

QTEST_GUILESS_MAIN(MediaSessionTest)

#include "mediasessiontest.moc"
