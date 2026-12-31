#ifndef EW270Q_CONTROL_MAINWINDOW_H
#define EW270Q_CONTROL_MAINWINDOW_H

#include "monitor.h"

#include <QComboBox>
#include <QHash>
#include <QLabel>
#include <QMainWindow>
#include <QPushButton>
#include <QProcess>
#include <QSlider>
#include <QTimer>
#include <functional>

class DdcClient;
class QAction;
class QCheckBox;
class QCloseEvent;
class QFormLayout;
class QGroupBox;
class QMenu;
class QSystemTrayIcon;

class MainWindow final : public QMainWindow {
public:
    explicit MainWindow(bool startHidden = false, QWidget *parent = nullptr);

protected:
    void closeEvent(QCloseEvent *event) override;

private:
    QSlider *addSlider(QFormLayout *layout, const QString &label, int featureCode);
    QComboBox *addChoice(QFormLayout *layout, const QString &label, int featureCode,
                         const QList<QPair<int, QString>> &options);
    void detectMonitor();
    void refreshValues(const QString &successMessage = QString());
    void refreshHdrState();
    void setHdrEnabled(bool enabled);
    void updateHdrSelection();
    void updateAutoBrightnessAvailability();
    void adjustBrightnessForAmbientLight();
    void createTrayMenu();
    void updateTrayControls();
    bool setLaunchAtStartup(bool enabled, QString *error = nullptr);
    void scheduleWrite(int featureCode, int value);
    void writeFeature(int featureCode, int value, const std::function<void(bool)> &completion = {});
    void updateFeatureState(int featureCode, const MonitorData::FeatureValue &value);
    void updateRgbAvailability();
    void updateMuteButton();
    void updateProfileDescription();
    void loadProfileList(const QString &selectName = QString());
    void saveProfile();
    void applySelectedProfile();
    QString profilePath() const;
    QString autostartFilePath() const;
    QString featureName(int featureCode) const;

    DdcClient *m_ddcClient = nullptr;
    int m_displayNumber = -1;
    bool m_monitorAvailable = false;
    QString m_monitorModel;
    QList<int> m_activeFeatureCodes;
    bool m_loadingValues = false;
    bool m_loadingHdr = false;
    bool m_autoBrightnessWritePending = false;
    bool m_keepRunningInTray = false;
    QMap<int, int> m_currentValues;
    QMap<int, int> m_featureMaximums;
    MonitorData::Profiles m_profiles;
    MonitorData::Profiles m_builtinProfiles;
    QHash<int, QSlider *> m_sliders;
    QHash<int, QLabel *> m_sliderValueLabels;
    QHash<int, QComboBox *> m_choiceCombos;
    QHash<int, QTimer *> m_writeTimers;
    QMap<QString, MonitorData::DesktopOutput> m_desktopOutputs;

    QLabel *m_monitorLabel = nullptr;
    QLabel *m_statusLabel = nullptr;
    QLabel *m_autoBrightnessStatus = nullptr;
    QLabel *m_monitorSensorValueLabel = nullptr;
    QLabel *m_hdrStatusLabel = nullptr;
    QLabel *m_profileDescriptionLabel = nullptr;
    QGroupBox *m_controlGroup = nullptr;
    QGroupBox *m_rgbGroup = nullptr;
    QGroupBox *m_hdrGroup = nullptr;
    QComboBox *m_colorPreset = nullptr;
    QComboBox *m_visualOptimizerMode = nullptr;
    QComboBox *m_hdrOutputCombo = nullptr;
    QComboBox *m_profileCombo = nullptr;
    QCheckBox *m_autoBrightnessCheck = nullptr;
    QCheckBox *m_hdrEnabledCheck = nullptr;
    QCheckBox *m_backgroundCheck = nullptr;
    QCheckBox *m_startupCheck = nullptr;
    QPushButton *m_refreshButton = nullptr;
    QPushButton *m_hdrRefreshButton = nullptr;
    QPushButton *m_muteButton = nullptr;
    QPushButton *m_applyProfileButton = nullptr;
    QPushButton *m_saveProfileButton = nullptr;
    QTimer *m_autoBrightnessTimer = nullptr;
    QProcess *m_hdrQueryProcess = nullptr;
    QProcess *m_hdrSetProcess = nullptr;
    QSystemTrayIcon *m_trayIcon = nullptr;
    QMenu *m_trayMenu = nullptr;
    QSlider *m_trayBrightnessSlider = nullptr;
    QComboBox *m_trayColorPreset = nullptr;
    QComboBox *m_trayVisualOptimizerMode = nullptr;
    QAction *m_trayMuteAction = nullptr;
};

#endif // EW270Q_CONTROL_MAINWINDOW_H