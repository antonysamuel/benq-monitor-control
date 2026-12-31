#include "mainwindow.h"

#include <QCheckBox>
#include <QComboBox>
#include <QGuiApplication>
#include <QLabel>
#include <QMap>
#include <QMenu>
#include <QSlider>
#include <QStandardPaths>
#include <QSystemTrayIcon>
#include <QTabWidget>
#include <QtTest>

class MainWindowIntegrationTest final : public QObject {
    Q_OBJECT

private slots:
    void readsAttachedEw270q();
};

void MainWindowIntegrationTest::readsAttachedEw270q()
{
    MainWindow window;
    window.show();

    auto *monitorLabel = window.findChild<QLabel *>(QStringLiteral("monitor-label"));
    auto *brightnessSlider = window.findChild<QSlider *>(QStringLiteral("vcp-10"));
    auto *rgbSlider = window.findChild<QSlider *>(QStringLiteral("vcp-16"));
    auto *sharpnessSlider = window.findChild<QSlider *>(QStringLiteral("vcp-87"));
    auto *saturationSlider = window.findChild<QSlider *>(QStringLiteral("vcp-8a"));
    auto *gammaCombo = window.findChild<QComboBox *>(QStringLiteral("vcp-72"));
    auto *scalingCombo = window.findChild<QComboBox *>(QStringLiteral("vcp-86"));
    auto *autoBrightness = window.findChild<QCheckBox *>(QStringLiteral("auto-brightness"));
    auto *visualOptimizer = window.findChild<QComboBox *>(QStringLiteral("visual-optimizer"));
    auto *inputSource = window.findChild<QComboBox *>(QStringLiteral("vcp-60"));
    auto *audioMode = window.findChild<QComboBox *>(QStringLiteral("vcp-94"));
    auto *displayMode = window.findChild<QComboBox *>(QStringLiteral("vcp-dc"));
    auto *profileCombo = window.findChild<QComboBox *>(QStringLiteral("profile-combo"));
    auto *profileDescription = window.findChild<QLabel *>(QStringLiteral("profile-description"));
    auto *osdControl = window.findChild<QComboBox *>(QStringLiteral("vcp-ca"));
    auto *osdLanguage = window.findChild<QComboBox *>(QStringLiteral("vcp-cc"));
    auto *backgroundOption = window.findChild<QCheckBox *>(QStringLiteral("background-option"));
    auto *startupOption = window.findChild<QCheckBox *>(QStringLiteral("startup-option"));
    auto *hdrOutput = window.findChild<QComboBox *>(QStringLiteral("hdr-output"));
    auto *trayBrightness = window.findChild<QSlider *>(QStringLiteral("tray-brightness"));
    auto *trayVisualOptimizer = window.findChild<QComboBox *>(QStringLiteral("tray-visual-optimizer"));
    auto *trayMenu = window.findChild<QMenu *>(QStringLiteral("tray-menu"));
    auto *mainTabs = window.findChild<QTabWidget *>(QStringLiteral("main-tabs"));
    auto *refreshButton = window.findChild<QPushButton *>(QStringLiteral("refresh-button"));
    auto *sensorValue = window.findChild<QLabel *>(QStringLiteral("monitor-sensor-value"));
    auto *trayIcon = window.findChild<QSystemTrayIcon *>();
    QVERIFY(monitorLabel);
    QVERIFY(brightnessSlider);
    QVERIFY(rgbSlider);
    QVERIFY(sharpnessSlider);
    QVERIFY(saturationSlider);
    QVERIFY(gammaCombo);
    QVERIFY(scalingCombo);
    QVERIFY(autoBrightness);
    QVERIFY(visualOptimizer);
    QVERIFY(inputSource);
    QVERIFY(audioMode);
    QVERIFY(displayMode);
    QVERIFY(profileCombo);
    QVERIFY(profileDescription);
    QVERIFY(displayMode->findText(QStringLiteral("Standard / Default")) < 0);
    QVERIFY(displayMode->findText(QStringLiteral("Demonstration")) < 0);
    QCOMPARE(displayMode->itemText(0), QStringLiteral("Code 0x00"));
    QCOMPARE(displayMode->itemText(1), QStringLiteral("Code 0x0A"));
    QVERIFY(osdControl);
    QVERIFY(osdLanguage);
    QCOMPARE(visualOptimizer->count(), 3);
    QCOMPARE(visualOptimizer->itemData(0).toInt(), 0x00);
    QCOMPARE(visualOptimizer->itemData(1).toInt(), 0x02);
    QCOMPARE(visualOptimizer->itemData(2).toInt(), 0x01);
    QVERIFY(backgroundOption);
    QVERIFY(startupOption);
    QVERIFY(hdrOutput);
    QVERIFY(trayBrightness);
    QVERIFY(trayVisualOptimizer);
    QVERIFY(trayMenu);
    QVERIFY(mainTabs);
    QVERIFY(refreshButton);
    QCOMPARE(mainTabs->count(), 4);
    QCOMPARE(mainTabs->tabText(0), QStringLiteral("Picture"));
    QCOMPARE(mainTabs->tabText(1), QStringLiteral("Sound & inputs"));
    QCOMPARE(mainTabs->tabText(2), QStringLiteral("Profiles"));
    QCOMPARE(mainTabs->tabText(3), QStringLiteral("System"));
    QVERIFY(mainTabs->widget(0)->isAncestorOf(brightnessSlider));
    QVERIFY(mainTabs->widget(0)->isAncestorOf(rgbSlider));
    QVERIFY(mainTabs->widget(1)->isAncestorOf(inputSource));
    QVERIFY(mainTabs->widget(2)->isAncestorOf(profileCombo));
    QVERIFY(mainTabs->widget(3)->isAncestorOf(autoBrightness));
    QVERIFY(mainTabs->widget(3)->isAncestorOf(hdrOutput));
    window.resize(540, 600);
    QCoreApplication::processEvents();
    QCOMPARE(window.width(), 540);
    QVERIFY(mainTabs->width() < window.width());
    QVERIFY(trayMenu->minimumWidth() >= 330);
    QVERIFY(trayMenu->findChild<QWidget *>(QStringLiteral("tray-controls")));
    QVERIFY(sensorValue);
    QVERIFY(trayIcon);
    QVERIFY(!trayIcon->icon().isNull());
    QCOMPARE(trayVisualOptimizer->count(), 3);

    QTRY_VERIFY_WITH_TIMEOUT(monitorLabel->text().contains(QStringLiteral("BenQ EW270Q")), 60000);
    QTRY_VERIFY_WITH_TIMEOUT(sharpnessSlider->isEnabled(), 60000);
    QTRY_VERIFY_WITH_TIMEOUT(saturationSlider->isEnabled(), 60000);
    QTRY_VERIFY_WITH_TIMEOUT(gammaCombo->isEnabled(), 60000);
    QTRY_VERIFY_WITH_TIMEOUT(scalingCombo->isEnabled(), 60000);
    QTRY_VERIFY_WITH_TIMEOUT(visualOptimizer->isEnabled(), 60000);
    QTRY_VERIFY_WITH_TIMEOUT(inputSource->isEnabled(), 60000);
    QTRY_VERIFY_WITH_TIMEOUT(audioMode->isEnabled(), 60000);
    QTRY_VERIFY_WITH_TIMEOUT(displayMode->isEnabled(), 60000);
    const QMap<int, QString> expectedDisplayModes{{0x00, QStringLiteral("Standard")},
                                                  {0x0a, QStringLiteral("sRGB")},
                                                  {0x0c, QStringLiteral("Rec.709")},
                                                  {0x12, QStringLiteral("User")},
                                                  {0x28, QStringLiteral("Game")},
                                                  {0x41, QStringLiteral("HDR")},
                                                  {0x42, QStringLiteral("Game HDRi")},
                                                  {0x43, QStringLiteral("Cinema HDRi")}};
    for (auto it = expectedDisplayModes.constBegin(); it != expectedDisplayModes.constEnd(); ++it) {
        const int index = displayMode->findData(it.key());
        QVERIFY(index >= 0);
        QCOMPARE(displayMode->itemText(index), it.value());
    }
    QCOMPARE(displayMode->itemText(displayMode->findData(0x1c)), QStringLiteral("Code 0x1C"));
    QCOMPARE(displayMode->itemText(displayMode->findData(0x1d)), QStringLiteral("Code 0x1D"));
    QCOMPARE(displayMode->itemText(displayMode->findData(0x23)), QStringLiteral("Code 0x23"));
    QTRY_VERIFY_WITH_TIMEOUT(osdControl->isEnabled(), 60000);
    QTRY_VERIFY_WITH_TIMEOUT(osdLanguage->isEnabled(), 60000);
    QTRY_VERIFY_WITH_TIMEOUT(profileCombo->findText(QStringLiteral("Neutral SDR (recommended)")) >= 0, 60000);
    profileCombo->setCurrentIndex(profileCombo->findText(QStringLiteral("Neutral SDR (recommended)")));
    QVERIFY(profileDescription->text().contains(QStringLiteral("not instrument calibration")));
    QVERIFY(!sensorValue->text().endsWith(QStringLiteral("—")));
    QVERIFY(visualOptimizer->currentData().toInt() == 0x00
            || visualOptimizer->currentData().toInt() == 0x01
            || visualOptimizer->currentData().toInt() == 0x02);
    double ambientLux = 0.0;
    const bool hostSensorAvailable = MonitorData::readAmbientLightLux(&ambientLux);
    const bool monitorSensorActive = visualOptimizer->currentData().toInt() != 0;
    QCOMPARE(autoBrightness->isEnabled(), hostSensorAvailable && !monitorSensorActive);
    QCOMPARE(brightnessSlider->isEnabled(), !monitorSensorActive);
    if (QGuiApplication::platformName() != QStringLiteral("offscreen")
        && !QStandardPaths::findExecutable(QStringLiteral("kscreen-doctor")).isEmpty()) {
        QTRY_VERIFY_WITH_TIMEOUT(hdrOutput->count() > 0, 15000);
    }
    QVERIFY(brightnessSlider->value() >= brightnessSlider->minimum());
    QVERIFY(brightnessSlider->value() <= brightnessSlider->maximum());
}

QTEST_MAIN(MainWindowIntegrationTest)
#include "test_window.moc"