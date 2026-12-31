#include "mainwindow.h"

#include <QCheckBox>
#include <QComboBox>
#include <QGuiApplication>
#include <QLabel>
#include <QSlider>
#include <QStandardPaths>
#include <QSystemTrayIcon>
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
    auto *sharpnessSlider = window.findChild<QSlider *>(QStringLiteral("vcp-87"));
    auto *saturationSlider = window.findChild<QSlider *>(QStringLiteral("vcp-8a"));
    auto *gammaCombo = window.findChild<QComboBox *>(QStringLiteral("vcp-72"));
    auto *scalingCombo = window.findChild<QComboBox *>(QStringLiteral("vcp-86"));
    auto *autoBrightness = window.findChild<QCheckBox *>(QStringLiteral("auto-brightness"));
    auto *visualOptimizer = window.findChild<QComboBox *>(QStringLiteral("visual-optimizer"));
    auto *inputSource = window.findChild<QComboBox *>(QStringLiteral("vcp-60"));
    auto *audioMode = window.findChild<QComboBox *>(QStringLiteral("vcp-94"));
    auto *displayMode = window.findChild<QComboBox *>(QStringLiteral("vcp-dc"));
    auto *osdControl = window.findChild<QComboBox *>(QStringLiteral("vcp-ca"));
    auto *osdLanguage = window.findChild<QComboBox *>(QStringLiteral("vcp-cc"));
    auto *backgroundOption = window.findChild<QCheckBox *>(QStringLiteral("background-option"));
    auto *startupOption = window.findChild<QCheckBox *>(QStringLiteral("startup-option"));
    auto *hdrOutput = window.findChild<QComboBox *>(QStringLiteral("hdr-output"));
    auto *trayBrightness = window.findChild<QSlider *>(QStringLiteral("tray-brightness"));
    auto *trayVisualOptimizer = window.findChild<QComboBox *>(QStringLiteral("tray-visual-optimizer"));
    auto *sensorValue = window.findChild<QLabel *>(QStringLiteral("monitor-sensor-value"));
    auto *trayIcon = window.findChild<QSystemTrayIcon *>();
    QVERIFY(monitorLabel);
    QVERIFY(brightnessSlider);
    QVERIFY(sharpnessSlider);
    QVERIFY(saturationSlider);
    QVERIFY(gammaCombo);
    QVERIFY(scalingCombo);
    QVERIFY(autoBrightness);
    QVERIFY(visualOptimizer);
    QVERIFY(inputSource);
    QVERIFY(audioMode);
    QVERIFY(displayMode);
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
    QTRY_VERIFY_WITH_TIMEOUT(osdControl->isEnabled(), 60000);
    QTRY_VERIFY_WITH_TIMEOUT(osdLanguage->isEnabled(), 60000);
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