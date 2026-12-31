#ifndef EW270Q_CONTROL_MONITOR_H
#define EW270Q_CONTROL_MONITOR_H

#include <QByteArray>
#include <QMap>
#include <QList>
#include <QString>
#include <QStringList>

namespace MonitorData {

struct FeatureValue {
    int current = 0;
    int maximum = 0;
    bool hasMaximum = false;
};

struct DesktopOutput {
    QString name;
    bool connected = false;
    bool enabled = false;
    bool hdrEnabled = false;
    bool wcgEnabled = false;
};

using Profile = QMap<int, int>;
using Profiles = QMap<QString, Profile>;

int findDisplayNumber(const QString &detectOutput, QString *modelName = nullptr);
bool isEw270qModel(const QString &modelName);
QString displayModeLabelForModel(const QString &modelName, int value);
QList<int> readFeatureCodesForModel(const QString &modelName);
QStringList vcpSetArguments(int displayNumber, int featureCode, int value);
QMap<int, FeatureValue> parseVcpOutput(const QString &output);
QList<DesktopOutput> parseKScreenOutputs(const QByteArray &output);
bool readAmbientLightLux(double *lux);
int brightnessForAmbientLux(double lux, int maximum);
Profiles loadProfiles(const QString &path);
bool saveProfiles(const QString &path, const Profiles &profiles, QString *error = nullptr);
Profiles recommendedPictureProfilesForModel(const QString &modelName, const QMap<int, int> &featureMaximums);
bool isKnownProfileFeature(int featureCode);
bool isValidProfileValue(int featureCode, int value);
bool isFeatureValueConfirmed(const QMap<int, FeatureValue> &features, int featureCode, int expectedValue);

} // namespace MonitorData

#endif // EW270Q_CONTROL_MONITOR_H