#include "monitor.h"

#include <QTemporaryDir>
#include <QtTest>

class MonitorDataTest final : public QObject {
    Q_OBJECT

private slots:
    void findsTheExactMonitorAmongMultipleDisplays();
    void findsOtherBenqModels();
    void rejectsNonBenqDisplays();
    void identifiesEdidModelAndFeatureSet();
    void parsesContinuousAndNonContinuousValues();
    void ignoresMalformedVcpLines();
    void parsesKScreenOutputState();
    void rejectsMalformedKScreenOutput();
    void mapsAmbientLightToBoundedBrightness();
    void acceptsVerifiedVisualOptimizerModes();
    void profileFileRoundTripsSafely();
    void rejectsUnsupportedProfileValues();
};

void MonitorDataTest::findsTheExactMonitorAmongMultipleDisplays()
{
    const QString output = QStringLiteral(
        "Display 1\n   Monitor: DEL:Some Other Monitor:123\n"
        "Display 2\n   Monitor: BNQ:BenQ EW270Q:J7T01925019\n");
    QCOMPARE(MonitorData::findDisplayNumber(output), 2);
}

void MonitorDataTest::findsOtherBenqModels()
{
    const QString output = QStringLiteral("Display 1\n   Monitor: BNQ:BenQ GW2780:serial\n");
    QString modelName;
    QCOMPARE(MonitorData::findDisplayNumber(output, &modelName), 1);
    QCOMPARE(modelName, QStringLiteral("BenQ GW2780"));
}

void MonitorDataTest::rejectsNonBenqDisplays()
{
    const QString output = QStringLiteral("Display 1\n   Monitor: DEL:BenQ EW270Q:serial\n");
    QCOMPARE(MonitorData::findDisplayNumber(output), -1);
}

void MonitorDataTest::identifiesEdidModelAndFeatureSet()
{
    const QString output = QStringLiteral("Display 3\n   Mfg id: BNQ\n   Model: GW2780\n");
    QString modelName;
    QCOMPARE(MonitorData::findDisplayNumber(output, &modelName), 3);
    QCOMPARE(modelName, QStringLiteral("BenQ GW2780"));

    const QList<int> commonFeatures = {0x10, 0x12, 0x62, 0x8d};
    QCOMPARE(MonitorData::readFeatureCodesForModel(modelName), commonFeatures);
    QVERIFY(!MonitorData::readFeatureCodesForModel(modelName).contains(0x81));
    QVERIFY(MonitorData::readFeatureCodesForModel(QStringLiteral("BenQ EW270Q")).contains(0x81));
}

void MonitorDataTest::parsesContinuousAndNonContinuousValues()
{
    const QString output = QStringLiteral(
        "VCP 10 C 30 100\n"
        "VCP 14 CNC x00 x0b x00 x05\n"
        "VCP 62 CNC x00 x32 x00 x30\n"
        "VCP 8D CNC x00 x02 x00 x02\n");
    const auto values = MonitorData::parseVcpOutput(output);
    QCOMPARE(values.value(0x10).current, 30);
    QCOMPARE(values.value(0x10).maximum, 100);
    QCOMPARE(values.value(0x14).current, 5);
    QCOMPARE(values.value(0x14).maximum, 11);
    QCOMPARE(values.value(0x62).current, 48);
    QCOMPARE(values.value(0x62).maximum, 50);
    QCOMPARE(values.value(0x8d).current, 2);
}

void MonitorDataTest::ignoresMalformedVcpLines()
{
    const auto values = MonitorData::parseVcpOutput(QStringLiteral("VCP 10 C invalid 100\nnot a VCP response\n"));
    QVERIFY(values.isEmpty());
}

void MonitorDataTest::parsesKScreenOutputState()
{
    const QByteArray output = R"json({"outputs":[
        {"name":"HDMI-A-2","connected":true,"enabled":true,"hdr":false,"wcg":true},
        {"name":"DP-1","connected":false,"enabled":false,"hdr":true,"wcg":true}
    ]})json";
    const auto displays = MonitorData::parseKScreenOutputs(output);
    QCOMPARE(displays.size(), 2);
    QCOMPARE(displays.at(0).name, QStringLiteral("HDMI-A-2"));
    QVERIFY(displays.at(0).connected);
    QVERIFY(displays.at(0).enabled);
    QVERIFY(!displays.at(0).hdrEnabled);
    QVERIFY(displays.at(0).wcgEnabled);
    QCOMPARE(displays.at(1).name, QStringLiteral("DP-1"));
    QVERIFY(displays.at(1).hdrEnabled);
}

void MonitorDataTest::rejectsMalformedKScreenOutput()
{
    QVERIFY(MonitorData::parseKScreenOutputs(QByteArrayLiteral("not json")).isEmpty());
    QVERIFY(MonitorData::parseKScreenOutputs(QByteArrayLiteral("{}")).isEmpty());
}

void MonitorDataTest::mapsAmbientLightToBoundedBrightness()
{
    const int dim = MonitorData::brightnessForAmbientLux(0.0, 100);
    const int medium = MonitorData::brightnessForAmbientLux(150.0, 100);
    const int bright = MonitorData::brightnessForAmbientLux(1200.0, 100);
    QCOMPARE(dim, 15);
    QCOMPARE(medium, 40);
    QCOMPARE(bright, 80);
    QVERIFY(dim < medium && medium < bright);
    QCOMPARE(MonitorData::brightnessForAmbientLux(150.0, 50), 20);
    QCOMPARE(MonitorData::brightnessForAmbientLux(-1.0, 100), -1);
    QCOMPARE(MonitorData::brightnessForAmbientLux(10.0, 0), -1);
}

void MonitorDataTest::acceptsVerifiedVisualOptimizerModes()
{
    QVERIFY(MonitorData::isKnownProfileFeature(0x81));
    QVERIFY(MonitorData::isValidProfileValue(0x81, 0x00));
    QVERIFY(MonitorData::isValidProfileValue(0x81, 0x01));
    QVERIFY(MonitorData::isValidProfileValue(0x81, 0x02));
    QVERIFY(!MonitorData::isValidProfileValue(0x81, 0x03));
    QVERIFY(!MonitorData::isKnownProfileFeature(0xe1));
}

void MonitorDataTest::profileFileRoundTripsSafely()
{
    QTemporaryDir temporaryDirectory;
    QVERIFY(temporaryDirectory.isValid());

    MonitorData::Profiles profiles;
    profiles.insert(QStringLiteral("Work"), {{0x10, 38}, {0x12, 52}, {0x14, 0x05}, {0x62, 24},
                                               {0x72, 0x78}, {0x86, 0x02}, {0x87, 5}, {0x8a, 5}, {0x8d, 0x02}});
    QString error;
    const QString path = temporaryDirectory.filePath(QStringLiteral("profiles.json"));
    QVERIFY2(MonitorData::saveProfiles(path, profiles, &error), qPrintable(error));

    const auto loaded = MonitorData::loadProfiles(path);
    QCOMPARE(loaded, profiles);
}

void MonitorDataTest::rejectsUnsupportedProfileValues()
{
    QVERIFY(!MonitorData::isValidProfileValue(0x14, 0x01));
    QVERIFY(!MonitorData::isValidProfileValue(0x8d, 0x00));
    QVERIFY(!MonitorData::isValidProfileValue(0x99, 1));
    QVERIFY(!MonitorData::isValidProfileValue(0x72, 0x79));
    QVERIFY(!MonitorData::isValidProfileValue(0x86, 0x04));
    QVERIFY(MonitorData::isValidProfileValue(0x14, 0x05));
    QVERIFY(MonitorData::isValidProfileValue(0x72, 0x78));
    QVERIFY(MonitorData::isValidProfileValue(0x86, 0x02));
}

QTEST_GUILESS_MAIN(MonitorDataTest)
#include "test_monitor.moc"