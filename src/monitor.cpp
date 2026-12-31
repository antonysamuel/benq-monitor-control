#include "monitor.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <cmath>

namespace MonitorData {
namespace {

bool parseHexByte(QString text, int *value)
{
    if (text.startsWith(QLatin1Char('x'), Qt::CaseInsensitive))
        text.remove(0, 1);
    bool ok = false;
    const int parsed = text.toInt(&ok, 16);
    if (ok && value)
        *value = parsed;
    return ok;
}

QList<int> profileFeatureCodes()
{
    return {0x10, 0x12, 0x14, 0x16, 0x18, 0x1a, 0x62, 0x72, 0x81, 0x86, 0x87, 0x8a, 0x8d, 0x94, 0xdc};
}

} // namespace

int findDisplayNumber(const QString &detectOutput, QString *modelName)
{
    const auto blocks = detectOutput.split(
        QRegularExpression(QStringLiteral("(?=^Display\\s+\\d+\\b)"), QRegularExpression::MultilineOption),
        Qt::SkipEmptyParts);
    const QRegularExpression header(QStringLiteral("^Display\\s+(\\d+)\\b"), QRegularExpression::MultilineOption);
    const QRegularExpression monitorPattern(
        QStringLiteral("^\\s*Monitor:\\s*(?:BNQ:\\s*)?(BenQ\\s+[^:\\r\\n]+)"),
        QRegularExpression::CaseInsensitiveOption | QRegularExpression::MultilineOption);
    const QRegularExpression manufacturerPattern(QStringLiteral("^\\s*Mfg id:\\s*BNQ\\s*$"),
                                                 QRegularExpression::CaseInsensitiveOption
                                                     | QRegularExpression::MultilineOption);
    const QRegularExpression edidModelPattern(QStringLiteral("^\\s*Model:\\s*(.+?)\\s*$"),
                                              QRegularExpression::CaseInsensitiveOption
                                                  | QRegularExpression::MultilineOption);

    for (const QString &block : blocks) {
        const auto headerMatch = header.match(block);
        if (!headerMatch.hasMatch())
            continue;

        QString detectedModel;
        const auto monitorMatch = monitorPattern.match(block);
        if (monitorMatch.hasMatch()) {
            detectedModel = monitorMatch.captured(1).trimmed();
        } else if (manufacturerPattern.match(block).hasMatch()) {
            const auto edidModelMatch = edidModelPattern.match(block);
            if (!edidModelMatch.hasMatch())
                continue;
            detectedModel = edidModelMatch.captured(1).trimmed();
            if (!detectedModel.startsWith(QStringLiteral("BenQ "), Qt::CaseInsensitive))
                detectedModel.prepend(QStringLiteral("BenQ "));
        } else {
            continue;
        }

        bool ok = false;
        const int displayNumber = headerMatch.captured(1).toInt(&ok);
        if (ok) {
            if (modelName)
                *modelName = detectedModel;
            return displayNumber;
        }
    }
    return -1;
}

bool isEw270qModel(const QString &modelName)
{
    static const QRegularExpression ew270qPattern(QStringLiteral("\\bEW270Q\\b"),
                                                 QRegularExpression::CaseInsensitiveOption);
    return ew270qPattern.match(modelName).hasMatch();
}

QString displayModeLabelForModel(const QString &modelName, int value)
{
    if (isEw270qModel(modelName)) {
        static const QMap<int, QString> verifiedModes{{0x00, QStringLiteral("Standard")},
                                                      {0x0a, QStringLiteral("sRGB")},
                                                      {0x0c, QStringLiteral("Rec.709")},
                                                      {0x12, QStringLiteral("User")},
                                                      {0x28, QStringLiteral("Game")},
                                                      {0x41, QStringLiteral("HDR")},
                                                      {0x42, QStringLiteral("Game HDRi")},
                                                      {0x43, QStringLiteral("Cinema HDRi")}};
        const auto found = verifiedModes.constFind(value);
        if (found != verifiedModes.cend())
            return found.value();
    }

    const QString code = QString::number(value, 16).rightJustified(2, QLatin1Char('0')).toUpper();
    return QStringLiteral("Code 0x%1").arg(code);
}

QList<int> readFeatureCodesForModel(const QString &modelName)
{
    const QList<int> commonFeatures = {0x10, 0x12, 0x62, 0x8d};
    if (!isEw270qModel(modelName))
        return commonFeatures;

    return {0x10, 0x12, 0x14, 0x16, 0x18, 0x1a, 0x60, 0x62, 0x72, 0x81, 0x86,
            0x87, 0x8a, 0x8d, 0x94, 0xca, 0xcc, 0xdc, 0xe1};
}

QStringList vcpSetArguments(int displayNumber, int featureCode, int value)
{
    QStringList arguments = {QStringLiteral("--display"), QString::number(displayNumber)};
    if (featureCode == 0x81)
        arguments.append(QStringLiteral("--permit-unknown-feature"));
    arguments.append(QStringLiteral("setvcp"));
    arguments.append(QString::number(featureCode, 16));
    arguments.append(QString::number(value));
    return arguments;
}

QMap<int, FeatureValue> parseVcpOutput(const QString &output)
{
    QMap<int, FeatureValue> features;
    const auto lines = output.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    for (const QString &line : lines) {
        const QStringList tokens = line.simplified().split(QLatin1Char(' '), Qt::SkipEmptyParts);
        if (tokens.size() < 4 || tokens.at(0) != QStringLiteral("VCP"))
            continue;

        bool codeOk = false;
        const int code = tokens.at(1).toInt(&codeOk, 16);
        if (!codeOk)
            continue;

        FeatureValue value;
        if (tokens.at(2) == QStringLiteral("C") && tokens.size() >= 5) {
            bool currentOk = false;
            bool maximumOk = false;
            value.current = tokens.at(3).toInt(&currentOk);
            value.maximum = tokens.at(4).toInt(&maximumOk);
            value.hasMaximum = currentOk && maximumOk;
            if (!value.hasMaximum)
                continue;
        } else if (tokens.at(2) == QStringLiteral("CNC") && tokens.size() >= 7) {
            int maximumHigh = 0;
            int maximumLow = 0;
            int currentHigh = 0;
            int currentLow = 0;
            if (!parseHexByte(tokens.at(3), &maximumHigh)
                || !parseHexByte(tokens.at(4), &maximumLow)
                || !parseHexByte(tokens.at(5), &currentHigh)
                || !parseHexByte(tokens.at(6), &currentLow))
                continue;
            value.maximum = (maximumHigh << 8) | maximumLow;
            value.current = (currentHigh << 8) | currentLow;
            value.hasMaximum = true;
        } else if ((tokens.at(2) == QStringLiteral("NC") || tokens.at(2) == QStringLiteral("SNC"))
                   && tokens.size() >= 4) {
            if (!parseHexByte(tokens.constLast(), &value.current))
                continue;
        } else {
            continue;
        }

        features.insert(code, value);
    }
    return features;
}

QList<DesktopOutput> parseKScreenOutputs(const QByteArray &output)
{
    const QJsonDocument document = QJsonDocument::fromJson(output);
    if (!document.isObject() || !document.object().value(QStringLiteral("outputs")).isArray())
        return {};

    QList<DesktopOutput> outputs;
    const QJsonArray storedOutputs = document.object().value(QStringLiteral("outputs")).toArray();
    for (const QJsonValue &value : storedOutputs) {
        if (!value.isObject())
            continue;
        const QJsonObject storedOutput = value.toObject();
        DesktopOutput outputInfo;
        outputInfo.name = storedOutput.value(QStringLiteral("name")).toString();
        if (outputInfo.name.isEmpty())
            continue;
        outputInfo.connected = storedOutput.value(QStringLiteral("connected")).toBool();
        outputInfo.enabled = storedOutput.value(QStringLiteral("enabled")).toBool();
        outputInfo.hdrEnabled = storedOutput.value(QStringLiteral("hdr")).toBool();
        outputInfo.wcgEnabled = storedOutput.value(QStringLiteral("wcg")).toBool();
        outputs.append(outputInfo);
    }
    return outputs;
}

bool readAmbientLightLux(double *lux)
{
    const QDir deviceDirectory(QStringLiteral("/sys/bus/iio/devices"));
    const QStringList devices = deviceDirectory.entryList(
        {QStringLiteral("iio:device*")}, QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    for (const QString &device : devices) {
        const QString path = deviceDirectory.filePath(device);
        QFile input(QDir(path).filePath(QStringLiteral("in_illuminance_input")));
        double value = 0.0;
        if (input.open(QIODevice::ReadOnly)) {
            bool ok = false;
            value = QString::fromLatin1(input.readAll()).trimmed().toDouble(&ok);
            if (ok && std::isfinite(value) && value >= 0.0) {
                if (lux)
                    *lux = value;
                return true;
            }
        }

        QFile rawInput(QDir(path).filePath(QStringLiteral("in_illuminance_raw")));
        QFile scaleInput(QDir(path).filePath(QStringLiteral("in_illuminance_scale")));
        if (!rawInput.open(QIODevice::ReadOnly) || !scaleInput.open(QIODevice::ReadOnly))
            continue;
        bool rawOk = false;
        bool scaleOk = false;
        const double raw = QString::fromLatin1(rawInput.readAll()).trimmed().toDouble(&rawOk);
        const double scale = QString::fromLatin1(scaleInput.readAll()).trimmed().toDouble(&scaleOk);
        value = raw * scale;
        if (rawOk && scaleOk && std::isfinite(value) && value >= 0.0) {
            if (lux)
                *lux = value;
            return true;
        }
    }
    return false;
}

int brightnessForAmbientLux(double lux, int maximum)
{
    if (!std::isfinite(lux) || lux < 0.0 || maximum <= 0)
        return -1;

    int percentage = 80;
    if (lux <= 5.0)
        percentage = 15;
    else if (lux <= 20.0)
        percentage = 20;
    else if (lux <= 50.0)
        percentage = 25;
    else if (lux <= 100.0)
        percentage = 32;
    else if (lux <= 200.0)
        percentage = 40;
    else if (lux <= 400.0)
        percentage = 50;
    else if (lux <= 800.0)
        percentage = 60;

    return qBound(0, qRound(maximum * percentage / 100.0), maximum);
}

bool isKnownProfileFeature(int featureCode)
{
    return profileFeatureCodes().contains(featureCode);
}

bool isValidProfileValue(int featureCode, int value)
{
    if (!isKnownProfileFeature(featureCode))
        return false;
    if (featureCode == 0x14)
        return value == 0x04 || value == 0x05 || value == 0x08 || value == 0x0b;
    if (featureCode == 0x72)
        return value == 0x50 || value == 0x64 || value == 0x78 || value == 0x8c || value == 0xa0;
    if (featureCode == 0x86)
        return value == 0x01 || value == 0x02 || value == 0x05;
    if (featureCode == 0x8d)
        return value == 0x01 || value == 0x02;
    if (featureCode == 0x81)
        return value == 0x00 || value == 0x01 || value == 0x02;
    if (featureCode == 0x94)
        return value >= 0x02 && value <= 0x07;
    if (featureCode == 0xdc)
        return value == 0x00 || value == 0x0a || value == 0x0c || value == 0x12 || value == 0x1c
               || value == 0x1d || value == 0x23 || value == 0x28 || value == 0x41 || value == 0x42
               || value == 0x43;
    if (featureCode == 0x62)
        return value >= 0 && value <= 100;
    return value >= 0 && value <= 100;
}

Profiles recommendedPictureProfilesForModel(const QString &modelName, const QMap<int, int> &featureMaximums)
{
    Profiles profiles;
    if (!isEw270qModel(modelName))
        return profiles;

    const auto setPercent = [&featureMaximums](Profile &profile, int featureCode, int percentage) {
        const int maximum = featureMaximums.value(featureCode, 0);
        if (maximum > 0)
            profile.insert(featureCode, qRound(maximum * percentage / 100.0));
    };

    Profile neutral{{0x14, 0x05}, {0x72, 0x78}};
    setPercent(neutral, 0x12, 50);
    setPercent(neutral, 0x87, 50);
    setPercent(neutral, 0x8a, 50);
    profiles.insert(QStringLiteral("Neutral SDR (recommended)"), neutral);

    Profile warm = neutral;
    warm.insert(0x14, 0x04);
    setPercent(warm, 0x10, 25);
    profiles.insert(QStringLiteral("Warm low-light"), warm);

    Profile colorful = neutral;
    colorful.insert(0x72, 0x64);
    setPercent(colorful, 0x12, 60);
    setPercent(colorful, 0x8a, 65);
    profiles.insert(QStringLiteral("Punchy SDR (preference)"), colorful);
    return profiles;
}

bool isFeatureValueConfirmed(const QMap<int, FeatureValue> &features, int featureCode, int expectedValue)
{
    const auto found = features.constFind(featureCode);
    return found != features.cend() && found.value().current == expectedValue;
}

Profiles loadProfiles(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return {};

    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject())
        return {};

    const QJsonObject root = document.object();
    if (root.value(QStringLiteral("version")).toInt() != 1)
        return {};

    Profiles profiles;
    const QJsonObject storedProfiles = root.value(QStringLiteral("profiles")).toObject();
    for (auto profileIt = storedProfiles.constBegin(); profileIt != storedProfiles.constEnd(); ++profileIt) {
        if (profileIt.key().trimmed().isEmpty() || !profileIt.value().isObject())
            continue;
        Profile profile;
        const QJsonObject storedValues = profileIt.value().toObject();
        for (auto valueIt = storedValues.constBegin(); valueIt != storedValues.constEnd(); ++valueIt) {
            bool codeOk = false;
            const int code = valueIt.key().toInt(&codeOk, 16);
            if (!codeOk || !valueIt.value().isDouble())
                continue;
            const int value = valueIt.value().toInt(-1);
            if (isValidProfileValue(code, value))
                profile.insert(code, value);
        }
        if (!profile.isEmpty())
            profiles.insert(profileIt.key(), profile);
    }
    return profiles;
}

bool saveProfiles(const QString &path, const Profiles &profiles, QString *error)
{
    QJsonObject storedProfiles;
    for (auto profileIt = profiles.constBegin(); profileIt != profiles.constEnd(); ++profileIt) {
        QJsonObject values;
        for (auto valueIt = profileIt.value().constBegin(); valueIt != profileIt.value().constEnd(); ++valueIt) {
            if (!isValidProfileValue(valueIt.key(), valueIt.value()))
                continue;
            values.insert(QString::number(valueIt.key(), 16).toUpper(), valueIt.value());
        }
        if (!profileIt.key().trimmed().isEmpty() && !values.isEmpty())
            storedProfiles.insert(profileIt.key(), values);
    }

    QJsonObject root;
    root.insert(QStringLiteral("version"), 1);
    root.insert(QStringLiteral("profiles"), storedProfiles);
    const QByteArray data = QJsonDocument(root).toJson(QJsonDocument::Indented);

    const QFileInfo fileInfo(path);
    if (!QDir().mkpath(fileInfo.absolutePath())) {
        if (error)
            *error = QStringLiteral("Could not create the profile directory.");
        return false;
    }

    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        if (error)
            *error = file.errorString();
        return false;
    }
    if (file.write(data) != data.size()) {
        if (error)
            *error = file.errorString();
        file.cancelWriting();
        return false;
    }
    if (!file.commit()) {
        if (error)
            *error = file.errorString();
        return false;
    }
    return true;
}

} // namespace MonitorData