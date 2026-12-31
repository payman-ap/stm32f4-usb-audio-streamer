// Clicks through the real window with the real board connected, and checks that the board
// received the changes. Saves a picture of each page. Settings are restored at the end.
//   ui_test [folder for the pictures]
//   ui_test --reconnect    only checks that the app survives a restart of the board, which
//                          you must do within 20 s
#include "audioengine.h"
#include "beampattern.h"
#include "eqcurve.h"
#include "board.h"
#include "speaker.h"

#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTest>
#include <cmath>
#include <cstdio>

static int failures = 0;
static void check(bool ok, const char *what)
{
    std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
    std::fflush(stdout);
    if (!ok) ++failures;
}

static QQuickItem *findItem(QQuickItem *root, const QString &name)
{
    if (root->objectName() == name && root->isVisible()) return root;
    for (QQuickItem *child : root->childItems())
        if (QQuickItem *found = findItem(child, name)) return found;
    return nullptr;
}

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    QCoreApplication::setOrganizationName("payman-ap");
    QCoreApplication::setApplicationName("Audio Streamer test");
    QQuickStyle::setStyle("Basic");
    QQmlApplicationEngine qml;
    int warnings = 0;
    QObject::connect(&qml, &QQmlEngine::warnings, [&](const QList<QQmlError> &list) {
        for (const auto &e : list) std::printf("QML: %s\n", qPrintable(e.toString()));
        warnings += int(list.size());
    });
    qml.loadFromModule("Streamer", "Main");
    if (qml.rootObjects().isEmpty()) return 1;
    auto *window = qobject_cast<QQuickWindow *>(qml.rootObjects().first());
    auto *board = qml.singletonInstance<Board *>("Streamer", "Board");
    auto *audio = qml.singletonInstance<AudioEngine *>("Streamer", "AudioEngine");
    auto *speaker = qml.singletonInstance<Speaker *>("Streamer", "Speaker");
    const QString folder = argc > 1 ? argv[1] : ".";

    const auto click = [&](const char *name, double fx = 0.5) {
        QQuickItem *item = findItem(window->contentItem(), name);
        if (!item) { check(false, name); return; }
        const QPointF p = item->mapToScene(QPointF(item->width() * fx, item->height() / 2));
        QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, p.toPoint());
    };
    const auto clickSlider = [&](const char *name, double fx) { // the slider is below its label
        QQuickItem *item = findItem(window->contentItem(), name);
        if (!item) { check(false, name); return; }
        const QPointF p = item->mapToScene(QPointF(10 + (item->width() - 20) * fx, item->height() - 15));
        QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, p.toPoint());
    };
    const auto picture = [&](const char *name) {
        QTest::qWait(700);
        window->grabWindow().save(folder + "/" + name + ".png");
    };
    // The board is read again every 0.5 s: a value that stays has arrived there
    const auto stays = [&](auto value, int expected) { QTest::qWait(1300); return value() == expected; };

    check(QTest::qWaitFor([&] { return board->connected(); }, 5000), "board found");
    if (!board->connected()) return 1;
    check(QTest::qWaitFor([&] { return audio->running(); }, 5000), "microphone recording");
    std::printf("      raw stream without enhancements: %s\n", audio->raw() ? "yes" : "no");
    if (argc > 1 && QByteArray(argv[1]) == "--reconnect") {
        audio->setListening(true);
        audio->setVolume(0);
        std::printf("restart the board now\n");
        std::fflush(stdout);
        check(QTest::qWaitFor([&] { return !board->connected(); }, 20000), "board gone");
        check(QTest::qWaitFor([&] { return !audio->running(); }, 5000), "recording stopped");
        check(QTest::qWaitFor([&] { return board->connected() && audio->running(); }, 10000), "both back");
        QTest::qWait(1500);
        double level = 0;
        for (float v : audio->recent()) level += double(v) * v;
        check(level > 0 && board->mic1Db() > -110, "sound and status arrive again");
        check(warnings == 0, "no QML warnings");
        std::printf(failures ? "%d FAILED\n" : "ALL PASSED\n", failures);
        return failures != 0;
    }
    const int before[] = {board->mode(), board->angle(), board->front(), board->trim(), board->gain(), board->noise(), board->voice(), board->soundLevel()};
    const QList<int> eqAtStart = board->eq();
    const int eqOnAtStart = board->eqOn();

    QTest::qWait(500);
    check(board->mic1Db() > -110 && board->mic1Db() < 0 && board->cpuLoad() > 5, "status arrives");
    double sum = 0;
    for (float v : audio->recent()) sum += double(v) * v;
    check(sum > 0, "sound arrives in the app");

    click("mode0"); check(stays([&] { return board->mode(); }, 0), "mode: mic 1");
    click("mode3"); check(stays([&] { return board->mode(); }, 3), "mode: directional");
    click("muteToggle"); check(stays([&] { return board->mute(); }, 1), "mute on");
    float loudest = 0;
    for (float v : audio->recent()) loudest = std::max(loudest, std::abs(v));
    check(loudest < 1e-6f, "muted output is silent");
    click("muteToggle"); check(stays([&] { return board->mute(); }, 0), "mute off");
    board->setNoise(12); QTest::qWait(100);
    click("noiseToggle"); check(stays([&] { return board->noise(); }, 0), "noise reduction off");
    click("noiseToggle"); check(stays([&] { return board->noise(); }, 12), "noise reduction on, same strength as before");
    picture("home");
    click("waveformChip"); picture("waveform"); click("spectrumChip");

    click("takeButton");
    check(audio->takeState() == AudioEngine::Recording, "take: recording");
    const double volume = audio->volume();
    audio->setVolume(0); // silent test
    check(QTest::qWaitFor([&] { return audio->takeState() == AudioEngine::Playing; }, 7000), "take: playing");
    check(QTest::qWaitFor([&] { return audio->takeState() == AudioEngine::Idle; }, 8000), "take: finished");
    click("listenToggle"); QTest::qWait(500); check(audio->listening(), "listen live on");
    click("listenToggle"); check(!audio->listening(), "listen live off");
    audio->setVolume(volume);

    // Presets. The user's own ones stay as they are: only a free place is used.
    click("nav1"); QTest::qWait(300);
    check(board->presets().size() == 10, "presets arrive");
    const auto preset = [&](int i) { return board->presets().value(i).toMap(); };
    const int gainBefore = board->gain();
    click("preset2", 0.3);
    check(stays([&] { return board->voice() == 2 && board->noise() == 15 && board->soundLevel() == 85 && board->eq()[1] == 3; }, true), "preset Gaming");
    check(board->gain() == gainBefore && board->mode() == 3, "it leaves mode and gain alone");
    check(board->matchingPresets() == QList<int>{2}, "it is shown as in use");
    int place = 4;
    while (place < 10 && !preset(place)["name"].toString().isEmpty()) ++place;
    if (place == 10) {
        std::printf("      no free place: own presets not tested\n");
    } else {
        const QByteArray item = "preset" + QByteArray::number(place), update = item + "Update", remove = item + "Delete";
        const auto type = [&](const QString &text) {
            click("presetName");
            QTest::qWait(100);
            for (QChar c : text) QTest::keyClick(window, c.toLatin1());
            QTest::qWait(100);
        };
        const auto name = [&] { return preset(place)["name"].toString(); };
        const auto savedGain = [&] { return preset(place)["values"].toMap()["gain"].toInt(); };
        board->setGain(7);
        type("Meeting"); click("presetSave"); check(stays([&] { return name().isEmpty(); }, true), "own preset: a ready-made name is refused");
        for (int i = 0; i < 7; ++i) QTest::keyClick(window, Qt::Key_Backspace);
        type("  App test "); click("presetSave");
        check(stays([&] { return name() == "App test" && savedGain() == 7; }, true), "own preset: saved");
        board->setGain(9); board->setVoice(5); QTest::qWait(700);
        picture("presets");
        click(item, 0.2); check(stays([&] { return board->gain() == 7 && board->voice() == 2; }, true), "own preset: used");
        board->setGain(9); QTest::qWait(700);
        click(update); QTest::qWait(200); picture("presets_ask"); click(remove); // = No
        check(stays([&] { return savedGain(); }, 7), "own preset: update, no");
        click(update); QTest::qWait(200); click(update); // = Yes
        check(stays([&] { return savedGain() == 9 && name() == "App test"; }, true), "own preset: update, yes");
        board->setGain(11); QTest::qWait(100);
        type("App test"); QTest::keyClick(window, Qt::Key_Return);
        check(stays([&] { return savedGain(); }, 11), "own preset: the same name replaces");
        board->setGain(12); QTest::qWait(700);
        click(remove); QTest::qWait(200); click(update); // = Yes
        check(stays([&] { return name().isEmpty(); }, true), "own preset: deleted");
    }
    click("preset0", 0.3); check(stays([&] { return board->voice() == 0 && board->noise() == 10; }, true), "preset Natural");
    picture("presets_ready");
    board->setGain(gainBefore);
    click("nav0"); QTest::qWait(300);

    click("voiceButton"); QTest::qWait(300);
    for (int v : {2, 3, 4, 5, 6, 1, 0}) {
        click(QByteArray("voice") + QByteArray::number(v));
        check(stays([&] { return board->voice(); }, v), ("voice " + std::to_string(v)).c_str());
    }
    clickSlider("soundsSlider", 0.25);
    check(stays([&] { return board->soundLevel(); }, 25), "loudness of the sounds: a quarter = 25 %");
    check(board->sounds().size() >= 3, "names of the sounds arrive");
    std::printf("      %s\n", qPrintable(board->sounds().join(", ")));
    board->setMute(1); // so that only the sound is heard
    QTest::qWait(300);
    click("sound1");
    check(QTest::qWaitFor([&] { return board->sound() == 1 && board->soundProgress() > 0.1; }, 2000), "sound plays, with progress");
    float soundPeak = 0;
    for (float v : audio->recent()) soundPeak = std::max(soundPeak, std::abs(v));
    check(soundPeak > 0.02f, "the PC hears it, though the microphone is muted");
    picture("fun");
    click("sound1"); QTest::qWait(250);
    check(board->sound() == 1 && board->soundProgress() < 0.15, "a second click starts it again");
    click("sound0");
    check(QTest::qWaitFor([&] { return board->sound() == 0; }, 1000), "another sound replaces it");
    click("stopSound");
    check(QTest::qWaitFor([&] { return board->sound() == -1; }, 1000), "stop");
    board->setMute(0);

    click("nav3"); QTest::qWait(300);
    check(speaker->available(), "speaker found");
    const double speakerVolume = speaker->volume();
    const bool speakerMuted = speaker->muted();
    speaker->setMuted(false);
    clickSlider("volumeSlider", 0.25);
    QTest::qWait(600);
    check(std::abs(speaker->volume() - 0.25) < 0.02, "volume slider: a quarter = 25 %");
    check(std::abs(speaker->db() - board->speakerVolumeDb()) < 0.3, "the board received this volume");
    std::printf("      25 %% = %.1f dB\n", board->speakerVolumeDb());
    click("speakerMute"); QTest::qWait(600);
    check(speaker->muted() && board->speakerMuted(), "speaker mute on");
    click("speakerMute"); QTest::qWait(600);
    check(!speaker->muted() && !board->speakerMuted(), "speaker mute off");
    speaker->setVolume(speakerVolume);
    speaker->setMuted(speakerMuted);
    click("toneButton"); check(stays([&] { return board->test(); }, 2), "test sound on");
    click("toneButton"); check(stays([&] { return board->test(); }, 0), "test sound off");
    picture("sound");

    click("nav4"); QTest::qWait(300);
    clickSlider("gainSlider", 0.5);
    check(stays([&] { return board->gain(); }, 20), "gain slider: middle = 20 dB");
    clickSlider("noiseSlider", 0.5);
    check(stays([&] { return board->noise(); }, 15), "noise slider: middle = 15 dB");
    click("matchButton");
    check(board->matchProgress() >= 0, "matching runs");
    check(QTest::qWaitFor([&] { return board->matchProgress() < 0; }, 9000), "matching finishes");
    std::printf("      correction found: %.1f dB\n", board->trim() / 10.0);
    picture("mic");

    click("nav5"); QTest::qWait(300);
    const QList<int> eqBefore = board->eq();
    const int eqOnBefore = board->eqOn();
    board->setEqOn(1);
    click("eqFlat"); QTest::qWait(200);
    const auto clickEq = [&](const char *name, double fromTop) { // 0 = +12 dB, 1 = -12 dB
        QQuickItem *item = findItem(window->contentItem(), name);
        if (!item) { check(false, name); return; }
        const QPointF p = item->mapToScene(QPointF(item->width() / 2, 10 + (item->height() - 20) * fromTop));
        QTest::mouseClick(window, Qt::LeftButton, {}, p.toPoint());
        QTest::qWait(100);
    };
    clickEq("eq0", 1); clickEq("eq1", 0.25); clickEq("eq4", 0.5); clickEq("eq6", 0.375); clickEq("eq8", 0);
    check(stays([&] { return board->eq() == QList<int>{-12, 6, 0, 0, 0, 0, 3, 0, 12}; }, true), "equaliser sliders");
    picture("equaliser");
    click("eqToggle"); check(stays([&] { return board->eqOn(); }, 0), "equaliser off");
    click("eqToggle"); check(stays([&] { return board->eqOn(); }, 1), "equaliser on");
    click("eqFlat"); check(stays([&] { return board->eq() == QList<int>(9, 0); }, true), "equaliser: all to 0");
    for (int i = 0; i < eqBefore.size(); ++i) board->setEqBand(i, eqBefore[i]);
    board->setEqOn(eqOnBefore);

    click("nav6"); QTest::qWait(300);
    picture("beam_directional");
    click("front1"); check(stays([&] { return board->front(); }, 1), "front: mic 2");
    click("mode2"); check(stays([&] { return board->mode(); }, 2), "mode: beam");
    board->setAngle(45);
    check(stays([&] { return board->angle(); }, 45), "angle 45");
    picture("beam");
    click("nav7"); picture("settings");
    window->resize(860, 600); click("nav0"); picture("home_small");

    // Independent hand calculations
    check(std::abs(BeamPattern::gainDb(2, 0, 0, 5000, 90)
                   - 20 * std::log10(std::cos(3.14159265358979 * 5000 * 0.02 / 343))) < 0.02, "beam pattern: side at 5 kHz");
    // Reference: Audio EQ Cookbook bell in Python, at 1500 Hz
    check(std::abs(EqCurve::gainDb({0, 0, 0, 0, 12, 0, 0, 0, 0}, 1000) - 12) < 1e-6, "equaliser curve: 12 dB at the centre");
    check(std::abs(EqCurve::gainDb({0, 0, 0, 0, 12, -6, 0, 0, 0}, 1500) - 1.609900) < 1e-4, "equaliser curve: between two bands");
    check(std::abs(BeamPattern::gainDb(2, 30, 0, 3000, 30)) < 1e-4, "beam pattern: 0 dB where it points");
    check(BeamPattern::gainDb(3, 0, 0, 2000, 90) > -2 && BeamPattern::gainDb(3, 0, 0, 2000, -90) < -7, "directional: mic 1 in front");
    check(BeamPattern::gainDb(3, 0, 1, 2000, -90) > -2 && BeamPattern::gainDb(3, 0, 1, 2000, 90) < -7, "directional: mic 2 in front");

    board->setMode(before[0]); board->setAngle(before[1]); board->setFront(before[2]);
    board->setTrim(before[3]); board->setGain(before[4]);
    board->setNoise(before[5]);
    board->setVoice(before[6]);
    board->setSoundLevel(before[7]);
    for (int i = 0; i < eqAtStart.size(); ++i) board->setEqBand(i, eqAtStart[i]);
    board->setEqOn(eqOnAtStart);
    QTest::qWait(500);
    check(warnings == 0, "no QML warnings");
    std::printf(failures ? "%d FAILED\n" : "ALL PASSED\n", failures);
    return failures != 0;
}
