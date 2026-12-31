#include "mainwindow.h"

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QIcon>
#include <QSettings>
#include <QStandardPaths>
#include <QStyle>

namespace {

void migrateLegacySettings()
{
    QSettings currentSettings;
    QSettings legacySettings(QStringLiteral("BenQ Linux Tools"), QStringLiteral("EW270Q Control"));
    if (currentSettings.allKeys().isEmpty()) {
        for (const QString &key : legacySettings.allKeys())
            currentSettings.setValue(key, legacySettings.value(key));
        currentSettings.sync();
    }

    const QString configDirectory = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
    const QString legacyProfiles = QDir(configDirectory)
                                       .filePath(QStringLiteral("BenQ Linux Tools/EW270Q Control/profiles.json"));
    const QString currentProfiles = QDir(QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation))
                                        .filePath(QStringLiteral("profiles.json"));
    if (!QFileInfo::exists(legacyProfiles) || QFileInfo::exists(currentProfiles))
        return;

    const QFileInfo currentProfileInfo(currentProfiles);
    if (QDir().mkpath(currentProfileInfo.absolutePath()))
        QFile::copy(legacyProfiles, currentProfiles);
}

} // namespace

int main(int argc, char *argv[])
{
    QApplication application(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("BenQ Linux Tools"));
    QCoreApplication::setApplicationName(QStringLiteral("BenQ Monitor Control"));
    application.setApplicationDisplayName(QStringLiteral("BenQ Monitor Control"));
    migrateLegacySettings();
    QIcon appIcon = QIcon::fromTheme(QStringLiteral("video-display"));
    if (appIcon.isNull())
        appIcon = application.style()->standardIcon(QStyle::SP_ComputerIcon);
    application.setWindowIcon(appIcon);

    const bool startHidden = application.arguments().contains(QStringLiteral("--background"));
    MainWindow window(startHidden);
    return application.exec();
}