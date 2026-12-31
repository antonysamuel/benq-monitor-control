#include "mainwindow.h"

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QCloseEvent>
#include <QCursor>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QProcess>
#include <QQueue>
#include <QRegularExpression>
#include <QSaveFile>
#include <QScrollArea>
#include <QSettings>
#include <QSignalBlocker>
#include <QSharedPointer>
#include <QStandardPaths>
#include <QStatusBar>
#include <QStyle>
#include <QSystemTrayIcon>
#include <QVBoxLayout>
#include <QWidgetAction>
#include <algorithm>
#include <functional>

QString vcpCode(int code)
{
    return QString::number(code, 16);
}

struct CommandResult {
    bool ok = false;
    QByteArray standardOutput;
    QByteArray standardError;
    QString error;
};

struct PendingCommand {
    QStringList arguments;
    std::function<void(const CommandResult &)> completion;
};

class DdcClient final : public QObject {
public:
    explicit DdcClient(QObject *parent = nullptr)
        : QObject(parent)
    {
        m_timeout.setSingleShot(true);
        connect(&m_timeout, &QTimer::timeout, this, [this] {
            m_timedOut = true;
            m_process.kill();
        });
        connect(&m_process, &QProcess::finished, this, [this](int exitCode, QProcess::ExitStatus exitStatus) {
            const bool ok = !m_timedOut && exitStatus == QProcess::NormalExit && exitCode == 0;
            QString error;
            if (m_timedOut)
                error = QStringLiteral("ddcutil did not respond within 20 seconds.");
            else if (!ok) {
                error = QString::fromLocal8Bit(m_process.readAllStandardError()).trimmed();
                if (error.isEmpty())
                    error = QStringLiteral("ddcutil exited with code %1.").arg(exitCode);
            }
            finishActive(ok, error);
        });
        connect(&m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
            if (error != QProcess::FailedToStart)
                return;
            QTimer::singleShot(0, this, [this] {
                if (m_hasActive && m_process.state() == QProcess::NotRunning)
                    finishActive(false, m_process.errorString());
            });
        });
    }

    void enqueue(const QStringList &arguments, std::function<void(const CommandResult &)> completion)
    {
        m_queue.enqueue({arguments, std::move(completion)});
        startNext();
    }

private:
    void startNext()
    {
        if (m_hasActive || m_queue.isEmpty() || m_process.state() != QProcess::NotRunning)
            return;
        m_active = m_queue.dequeue();
        m_hasActive = true;
        m_timedOut = false;
        m_process.setProgram(QStringLiteral("ddcutil"));
        m_process.setArguments(m_active.arguments);
        m_process.start();
        m_timeout.start(20000);
    }

    void finishActive(bool ok, const QString &error)
    {
        if (!m_hasActive)
            return;
        m_timeout.stop();

        CommandResult result;
        result.ok = ok;
        result.standardOutput = m_process.readAllStandardOutput();
        result.standardError = m_process.readAllStandardError();
        result.error = error;

        auto completion = std::move(m_active.completion);
        m_hasActive = false;
        if (completion)
            completion(result);
        QTimer::singleShot(0, this, [this] { startNext(); });
    }

    QProcess m_process;
    QTimer m_timeout;
    QQueue<PendingCommand> m_queue;
    PendingCommand m_active;
    bool m_hasActive = false;
    bool m_timedOut = false;
};

MainWindow::MainWindow(bool startHidden, QWidget *parent)
    : QMainWindow(parent),
      m_ddcClient(new DdcClient(this))
{
    QSettings settings;
    m_keepRunningInTray = settings.value(QStringLiteral("desktop/keepRunningInTray"), false).toBool();

    setWindowTitle(tr("BenQ Monitor Control"));
    setMinimumWidth(500);
    resize(600, 760);

    auto *centralWidget = new QWidget(this);
    auto *mainLayout = new QVBoxLayout(centralWidget);

    auto *title = new QLabel(tr("BenQ Monitor Control"), centralWidget);
    QFont titleFont = title->font();
    titleFont.setPointSize(titleFont.pointSize() + 4);
    titleFont.setBold(true);
    title->setFont(titleFont);
    mainLayout->addWidget(title);

    m_monitorLabel = new QLabel(tr("Looking for the monitor…"), centralWidget);
    m_monitorLabel->setObjectName(QStringLiteral("monitor-label"));
    mainLayout->addWidget(m_monitorLabel);

    auto *description = new QLabel(
        tr("Local DDC/CI controls for BenQ monitors. Common controls are available across models; EW270Q-specific features are shown only for that model."),
        centralWidget);
    description->setWordWrap(true);
    mainLayout->addWidget(description);

    m_controlGroup = new QGroupBox(tr("Monitor controls"), centralWidget);
    auto *controlsLayout = new QVBoxLayout(m_controlGroup);

    auto *pictureGroup = new QGroupBox(tr("Picture"), m_controlGroup);
    auto *pictureLayout = new QFormLayout(pictureGroup);
    m_colorPreset = new QComboBox(pictureGroup);
    m_colorPreset->addItem(tr("5000 K"), 0x04);
    m_colorPreset->addItem(tr("6500 K"), 0x05);
    m_colorPreset->addItem(tr("9300 K"), 0x08);
    m_colorPreset->addItem(tr("User 1"), 0x0b);
    pictureLayout->addRow(tr("Color temperature"), m_colorPreset);
    m_visualOptimizerMode = addChoice(pictureLayout, tr("EW270Q Visual Optimizer (monitor sensor)"), 0x81,
                                      {{0x00, tr("Off")}, {0x02, tr("Brightness")},
                                       {0x01, tr("Brightness + Color")} });
    m_visualOptimizerMode->setObjectName(QStringLiteral("visual-optimizer"));
    m_monitorSensorValueLabel = new QLabel(tr("Raw DDC/CI sensor value: —"), pictureGroup);
    m_monitorSensorValueLabel->setObjectName(QStringLiteral("monitor-sensor-value"));
    pictureLayout->addRow(tr("EW270Q sensor telemetry"), m_monitorSensorValueLabel);
    auto *presetTimer = new QTimer(this);
    presetTimer->setSingleShot(true);
    m_writeTimers.insert(0x14, presetTimer);
    connect(presetTimer, &QTimer::timeout, this, [this] {
        if (m_monitorAvailable && m_colorPreset->isEnabled())
            writeFeature(0x14, m_currentValues.value(0x14));
    });
    addSlider(pictureLayout, tr("Brightness"), 0x10);
    addSlider(pictureLayout, tr("Contrast"), 0x12);
    addChoice(pictureLayout, tr("Gamma"), 0x72,
              {{0x50, tr("1.8")}, {0x64, tr("2.0")}, {0x78, tr("2.2")},
               {0x8c, tr("2.4")}, {0xa0, tr("2.6")}});
    addChoice(pictureLayout, tr("Display scaling"), 0x86,
              {{0x01, tr("No scaling")}, {0x02, tr("Keep aspect ratio")},
               {0x05, tr("Maximum vertical image (distorts aspect ratio)")}});
    addSlider(pictureLayout, tr("Sharpness"), 0x87);
    addSlider(pictureLayout, tr("Color saturation"), 0x8a);
    controlsLayout->addWidget(pictureGroup);

    auto *autoBrightnessGroup = new QGroupBox(tr("Optional host-sensor automation"), m_controlGroup);
    auto *autoBrightnessLayout = new QVBoxLayout(autoBrightnessGroup);
    m_autoBrightnessCheck = new QCheckBox(tr("Adjust brightness using a Linux host ambient-light sensor"),
                                          autoBrightnessGroup);
    m_autoBrightnessCheck->setObjectName(QStringLiteral("auto-brightness"));
    autoBrightnessLayout->addWidget(m_autoBrightnessCheck);
    m_autoBrightnessStatus = new QLabel(autoBrightnessGroup);
    m_autoBrightnessStatus->setWordWrap(true);
    autoBrightnessLayout->addWidget(m_autoBrightnessStatus);
    controlsLayout->addWidget(autoBrightnessGroup);

    m_rgbGroup = new QGroupBox(tr("RGB gain (available in User 1)"), m_controlGroup);
    auto *rgbLayout = new QFormLayout(m_rgbGroup);
    addSlider(rgbLayout, tr("Red"), 0x16);
    addSlider(rgbLayout, tr("Green"), 0x18);
    addSlider(rgbLayout, tr("Blue"), 0x1a);
    m_rgbGroup->setEnabled(false);
    controlsLayout->addWidget(m_rgbGroup);

    auto *audioGroup = new QGroupBox(tr("Audio"), m_controlGroup);
    auto *audioLayout = new QFormLayout(audioGroup);
    addSlider(audioLayout, tr("Speaker volume"), 0x62);
    m_muteButton = new QPushButton(tr("Mute audio"), audioGroup);
    audioLayout->addRow(QString(), m_muteButton);
    controlsLayout->addWidget(audioGroup);

    auto *additionalControlsGroup = new QGroupBox(tr("More monitor controls"), m_controlGroup);
    auto *additionalControlsLayout = new QFormLayout(additionalControlsGroup);
    addChoice(additionalControlsLayout, tr("Input source"), 0x60,
              {{0x0f, tr("DisplayPort 1")}, {0x11, tr("HDMI 1")},
               {0x13, tr("HDMI 3 (monitor-advertised)")}});
    addChoice(additionalControlsLayout, tr("Audio processing mode"), 0x94,
              {{0x02, tr("Stereo")}, {0x03, tr("Stereo expanded")}, {0x04, tr("Monitor mode 0x04")},
               {0x05, tr("Monitor mode 0x05")}, {0x06, tr("Monitor mode 0x06")},
               {0x07, tr("Monitor mode 0x07")} });
    addChoice(additionalControlsLayout, tr("Display mode"), 0xdc,
              {{0x00, tr("Standard / Default")}, {0x0a, tr("Demonstration")},
               {0x0c, tr("Monitor mode 0x0C")}, {0x12, tr("Monitor mode 0x12")},
               {0x1c, tr("Monitor mode 0x1C")}, {0x1d, tr("Monitor mode 0x1D")},
               {0x23, tr("Monitor mode 0x23")}, {0x28, tr("Monitor mode 0x28")},
               {0x41, tr("Monitor mode 0x41")}, {0x42, tr("Monitor mode 0x42")},
               {0x43, tr("Monitor mode 0x43")} });
    addChoice(additionalControlsLayout, tr("OSD"), 0xca,
              {{0x02, tr("Enabled")}, {0x01, tr("Disabled")}});
    addChoice(additionalControlsLayout, tr("OSD language"), 0xcc,
              {{0x01, tr("Chinese (Traditional)")}, {0x02, tr("English")}, {0x03, tr("French")},
               {0x04, tr("German")}, {0x05, tr("Italian")}, {0x06, tr("Japanese")},
               {0x07, tr("Korean")}, {0x09, tr("Russian")}, {0x0a, tr("Spanish")},
               {0x0b, tr("Swedish")}, {0x0d, tr("Chinese (Simplified)")},
               {0x0e, tr("Portuguese (Brazil)")}, {0x0f, tr("Arabic")}, {0x10, tr("Bulgarian")},
               {0x12, tr("Czech")}, {0x14, tr("Dutch")}, {0x17, tr("Greek")},
               {0x1a, tr("Hungarian")}, {0x1e, tr("Polish")}, {0x1f, tr("Romanian")},
               {0x20, tr("Serbian")}, {0x24, tr("Ukrainian")} });
    auto *advancedModesNote = new QLabel(
        tr("The monitor advertises these audio and display mode codes, but does not publish names for every mode. "
           "Changing to an unconnected input can blank the display; use the monitor's input controls to recover."),
        additionalControlsGroup);
    advancedModesNote->setWordWrap(true);
    additionalControlsLayout->addRow(advancedModesNote);
    controlsLayout->addWidget(additionalControlsGroup);

    auto *profilesGroup = new QGroupBox(tr("Local profiles"), m_controlGroup);
    auto *profilesLayout = new QHBoxLayout(profilesGroup);
    m_profileCombo = new QComboBox(profilesGroup);
    m_saveProfileButton = new QPushButton(tr("Save current…"), profilesGroup);
    m_applyProfileButton = new QPushButton(tr("Apply"), profilesGroup);
    profilesLayout->addWidget(m_profileCombo, 1);
    profilesLayout->addWidget(m_saveProfileButton);
    profilesLayout->addWidget(m_applyProfileButton);
    controlsLayout->addWidget(profilesGroup);

    mainLayout->addWidget(m_controlGroup);

    m_hdrGroup = new QGroupBox(tr("HDR (KDE Plasma Wayland)"), centralWidget);
    auto *hdrLayout = new QFormLayout(m_hdrGroup);
    m_hdrOutputCombo = new QComboBox(m_hdrGroup);
    m_hdrOutputCombo->setObjectName(QStringLiteral("hdr-output"));
    hdrLayout->addRow(tr("Display output"), m_hdrOutputCombo);
    m_hdrEnabledCheck = new QCheckBox(tr("Enable HDR"), m_hdrGroup);
    m_hdrEnabledCheck->setObjectName(QStringLiteral("hdr-enabled"));
    hdrLayout->addRow(QString(), m_hdrEnabledCheck);
    m_hdrStatusLabel = new QLabel(m_hdrGroup);
    m_hdrStatusLabel->setWordWrap(true);
    hdrLayout->addRow(m_hdrStatusLabel);
    m_hdrRefreshButton = new QPushButton(tr("Refresh HDR state"), m_hdrGroup);
    hdrLayout->addRow(QString(), m_hdrRefreshButton);
    m_hdrGroup->setEnabled(false);
    mainLayout->addWidget(m_hdrGroup);

    auto *desktopGroup = new QGroupBox(tr("Desktop integration"), centralWidget);
    auto *desktopLayout = new QVBoxLayout(desktopGroup);
    m_backgroundCheck = new QCheckBox(tr("Keep running in the system tray when the window is closed"), desktopGroup);
    m_backgroundCheck->setObjectName(QStringLiteral("background-option"));
    m_backgroundCheck->setChecked(m_keepRunningInTray);
    m_backgroundCheck->setEnabled(QSystemTrayIcon::isSystemTrayAvailable());
    desktopLayout->addWidget(m_backgroundCheck);
    m_startupCheck = new QCheckBox(tr("Launch at login"), desktopGroup);
    m_startupCheck->setObjectName(QStringLiteral("startup-option"));
    m_startupCheck->setChecked(QFileInfo::exists(autostartFilePath()));
    desktopLayout->addWidget(m_startupCheck);
    mainLayout->addWidget(desktopGroup);

    auto *buttonRow = new QHBoxLayout;
    buttonRow->addStretch(1);
    m_refreshButton = new QPushButton(tr("Refresh values"), centralWidget);
    buttonRow->addWidget(m_refreshButton);
    mainLayout->addLayout(buttonRow);

    m_statusLabel = new QLabel(centralWidget);
    m_statusLabel->setObjectName(QStringLiteral("status-label"));
    m_statusLabel->setWordWrap(true);
    mainLayout->addWidget(m_statusLabel);
    auto *scrollArea = new QScrollArea(this);
    scrollArea->setWidgetResizable(true);
    scrollArea->setWidget(centralWidget);
    setCentralWidget(scrollArea);

    m_controlGroup->setEnabled(false);
    m_refreshButton->setEnabled(false);
    m_saveProfileButton->setEnabled(false);
    m_applyProfileButton->setEnabled(false);
    m_profiles = MonitorData::loadProfiles(profilePath());
    loadProfileList();
    createTrayMenu();

    connect(m_refreshButton, &QPushButton::clicked, this, [this] { refreshValues(); });
    m_autoBrightnessTimer = new QTimer(this);
    m_autoBrightnessTimer->setInterval(10000);
    connect(m_autoBrightnessTimer, &QTimer::timeout, this, [this] { adjustBrightnessForAmbientLight(); });
    connect(m_autoBrightnessCheck, &QCheckBox::toggled, this, [this](bool enabled) {
        QSlider *brightnessSlider = m_sliders.value(0x10, nullptr);
        m_writeTimers.value(0x10)->stop();
        if (brightnessSlider)
            brightnessSlider->setEnabled(m_monitorAvailable && m_currentValues.contains(0x10) && !enabled
                                         && m_currentValues.value(0x81, 0) == 0);
        updateTrayControls();
        if (enabled) {
            adjustBrightnessForAmbientLight();
            m_autoBrightnessTimer->start();
        } else {
            m_autoBrightnessTimer->stop();
        }
    });
    connect(m_hdrRefreshButton, &QPushButton::clicked, this, [this] { refreshHdrState(); });
    connect(m_hdrOutputCombo, qOverload<int>(&QComboBox::currentIndexChanged), this,
            [this](int) { updateHdrSelection(); });
    connect(m_hdrEnabledCheck, &QCheckBox::toggled, this, [this](bool enabled) {
        if (!m_loadingHdr)
            setHdrEnabled(enabled);
    });

    m_hdrQueryProcess = new QProcess(this);
    m_hdrSetProcess = new QProcess(this);
    m_hdrQueryProcess->setProgram(QStringLiteral("kscreen-doctor"));
    m_hdrSetProcess->setProgram(QStringLiteral("kscreen-doctor"));
    connect(m_hdrQueryProcess, qOverload<int, QProcess::ExitStatus>(&QProcess::finished), this,
            [this](int exitCode, QProcess::ExitStatus exitStatus) {
                m_hdrRefreshButton->setEnabled(true);
                if (exitStatus != QProcess::NormalExit || exitCode != 0) {
                    m_hdrStatusLabel->setText(tr("KDE Plasma Wayland HDR control is unavailable."));
                    m_desktopOutputs.clear();
                    updateHdrSelection();
                    return;
                }

                const QString previousOutput = m_hdrOutputCombo->currentData().toString();
                m_desktopOutputs.clear();
                const auto outputs = MonitorData::parseKScreenOutputs(m_hdrQueryProcess->readAllStandardOutput());
                for (const auto &output : outputs) {
                    if (output.connected)
                        m_desktopOutputs.insert(output.name, output);
                }

                const QSignalBlocker blocker(m_hdrOutputCombo);
                m_hdrOutputCombo->clear();
                if (m_desktopOutputs.size() > 1)
                    m_hdrOutputCombo->addItem(tr("Select the BenQ monitor output…"), QString());
                for (auto it = m_desktopOutputs.cbegin(); it != m_desktopOutputs.cend(); ++it) {
                    const QString state = it.value().enabled ? tr("enabled") : tr("disabled");
                    m_hdrOutputCombo->addItem(tr("%1 (%2)").arg(it.key(), state), it.key());
                }
                const int previousIndex = m_hdrOutputCombo->findData(previousOutput);
                if (previousIndex >= 0)
                    m_hdrOutputCombo->setCurrentIndex(previousIndex);
                else if (m_desktopOutputs.size() == 1)
                    m_hdrOutputCombo->setCurrentIndex(0);
                else
                    m_hdrOutputCombo->setCurrentIndex(0);
                updateHdrSelection();
            });
    connect(m_hdrSetProcess, qOverload<int, QProcess::ExitStatus>(&QProcess::finished), this,
            [this](int exitCode, QProcess::ExitStatus exitStatus) {
                if (exitStatus != QProcess::NormalExit || exitCode != 0) {
                    m_hdrStatusLabel->setText(tr("Could not change HDR. Check that the selected output supports HDR."));
                    refreshHdrState();
                    return;
                }
                m_hdrStatusLabel->setText(tr("HDR setting sent to KDE Plasma."));
                refreshHdrState();
            });
    connect(m_hdrQueryProcess, &QProcess::errorOccurred, this, [this](QProcess::ProcessError) {
        m_hdrRefreshButton->setEnabled(true);
        m_hdrStatusLabel->setText(tr("Could not start kscreen-doctor. HDR control requires KDE Plasma."));
        m_desktopOutputs.clear();
        updateHdrSelection();
    });
    connect(m_hdrSetProcess, &QProcess::errorOccurred, this, [this](QProcess::ProcessError) {
        m_hdrStatusLabel->setText(tr("Could not start kscreen-doctor to change HDR."));
        refreshHdrState();
    });
    connect(m_muteButton, &QPushButton::clicked, this, [this] {
        if (!m_currentValues.contains(0x8d))
            return;
        const int nextValue = m_currentValues.value(0x8d) == 0x01 ? 0x02 : 0x01;
        writeFeature(0x8d, nextValue, [this, nextValue](bool ok) {
            if (!ok)
                return;
            m_currentValues.insert(0x8d, nextValue);
            updateMuteButton();
            statusBar()->showMessage(nextValue == 0x01 ? tr("Audio muted") : tr("Audio unmuted"), 4000);
        });
    });
    connect(m_colorPreset, qOverload<int>(&QComboBox::currentIndexChanged), this, [this](int index) {
        if (m_loadingValues || index < 0)
            return;
        const int value = m_colorPreset->itemData(index).toInt();
        scheduleWrite(0x14, value);
        updateRgbAvailability();
    });
    connect(m_saveProfileButton, &QPushButton::clicked, this, [this] { saveProfile(); });
    connect(m_applyProfileButton, &QPushButton::clicked, this, [this] { applySelectedProfile(); });
    connect(m_profileCombo, qOverload<int>(&QComboBox::currentIndexChanged), this, [this](int) {
        m_applyProfileButton->setEnabled(m_monitorAvailable && m_profileCombo->count() > 0);
    });
    connect(m_backgroundCheck, &QCheckBox::toggled, this, [this](bool enabled) {
        m_keepRunningInTray = enabled;
        QSettings settings;
        settings.setValue(QStringLiteral("desktop/keepRunningInTray"), enabled);
        if (m_startupCheck->isChecked()) {
            QString error;
            if (!setLaunchAtStartup(true, &error))
                m_statusLabel->setText(tr("Background setting saved, but startup entry could not be updated: %1").arg(error));
        }
    });
    connect(m_startupCheck, &QCheckBox::toggled, this, [this](bool enabled) {
        QString error;
        if (!setLaunchAtStartup(enabled, &error)) {
            const QSignalBlocker blocker(m_startupCheck);
            m_startupCheck->setChecked(!enabled);
            m_statusLabel->setText(tr("Could not update the login startup entry: %1").arg(error));
        }
    });

    detectMonitor();
    if (startHidden && m_keepRunningInTray && QSystemTrayIcon::isSystemTrayAvailable())
        hide();
    else
        show();
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    if (m_keepRunningInTray && m_trayIcon && QSystemTrayIcon::isSystemTrayAvailable()) {
        hide();
        event->ignore();
        return;
    }
    event->accept();
}

void MainWindow::createTrayMenu()
{
    m_trayMenu = new QMenu(this);
    auto *quickControls = new QWidget(m_trayMenu);
    auto *quickLayout = new QVBoxLayout(quickControls);
    quickLayout->setContentsMargins(10, 8, 10, 8);

    auto *brightnessLabel = new QLabel(tr("Brightness"), quickControls);
    quickLayout->addWidget(brightnessLabel);
    m_trayBrightnessSlider = new QSlider(Qt::Horizontal, quickControls);
    m_trayBrightnessSlider->setObjectName(QStringLiteral("tray-brightness"));
    m_trayBrightnessSlider->setRange(0, 100);
    m_trayBrightnessSlider->setEnabled(false);
    quickLayout->addWidget(m_trayBrightnessSlider);

    auto *presetLabel = new QLabel(tr("Color temperature"), quickControls);
    quickLayout->addWidget(presetLabel);
    m_trayColorPreset = new QComboBox(quickControls);
    for (int index = 0; index < m_colorPreset->count(); ++index)
        m_trayColorPreset->addItem(m_colorPreset->itemText(index), m_colorPreset->itemData(index));
    m_trayColorPreset->setEnabled(false);
    quickLayout->addWidget(m_trayColorPreset);

    auto *optimizerLabel = new QLabel(tr("EW270Q Visual Optimizer"), quickControls);
    quickLayout->addWidget(optimizerLabel);
    m_trayVisualOptimizerMode = new QComboBox(quickControls);
    m_trayVisualOptimizerMode->setObjectName(QStringLiteral("tray-visual-optimizer"));
    for (int index = 0; index < m_visualOptimizerMode->count(); ++index)
        m_trayVisualOptimizerMode->addItem(m_visualOptimizerMode->itemText(index), m_visualOptimizerMode->itemData(index));
    m_trayVisualOptimizerMode->setEnabled(false);
    quickLayout->addWidget(m_trayVisualOptimizerMode);

    auto *controlsAction = new QWidgetAction(m_trayMenu);
    controlsAction->setDefaultWidget(quickControls);
    m_trayMenu->addAction(controlsAction);
    m_trayMenu->addSeparator();
    m_trayMuteAction = m_trayMenu->addAction(tr("Mute audio"));
    m_trayMuteAction->setEnabled(false);
    connect(m_trayMuteAction, &QAction::triggered, this, [this] { m_muteButton->click(); });
    m_trayMenu->addSeparator();
    QAction *openAction = m_trayMenu->addAction(tr("Open BenQ Monitor Control"));
    connect(openAction, &QAction::triggered, this, [this] {
        showNormal();
        raise();
        activateWindow();
    });
    QAction *quitAction = m_trayMenu->addAction(tr("Quit"));
    connect(quitAction, &QAction::triggered, qApp, &QApplication::quit);

    connect(m_trayBrightnessSlider, &QSlider::valueChanged, this, [this](int value) {
        QSlider *brightnessSlider = m_sliders.value(0x10, nullptr);
        if (brightnessSlider && brightnessSlider->isEnabled())
            brightnessSlider->setValue(value);
    });
    connect(m_trayColorPreset, qOverload<int>(&QComboBox::currentIndexChanged), this, [this](int index) {
        if (index >= 0 && m_colorPreset->isEnabled())
            m_colorPreset->setCurrentIndex(index);
    });
    connect(m_trayVisualOptimizerMode, qOverload<int>(&QComboBox::currentIndexChanged), this, [this](int index) {
        if (index >= 0 && m_visualOptimizerMode->isEnabled())
            m_visualOptimizerMode->setCurrentIndex(index);
    });

    QIcon trayIcon = windowIcon();
    if (trayIcon.isNull())
        trayIcon = style()->standardIcon(QStyle::SP_ComputerIcon);
    m_trayIcon = new QSystemTrayIcon(trayIcon, this);
    m_trayIcon->setToolTip(tr("BenQ Monitor Control"));
    m_trayIcon->setContextMenu(m_trayMenu);
    connect(m_trayIcon, &QSystemTrayIcon::activated, this,
            [this](QSystemTrayIcon::ActivationReason reason) {
                if (reason == QSystemTrayIcon::Trigger || reason == QSystemTrayIcon::DoubleClick)
                    m_trayMenu->popup(QCursor::pos());
            });
    if (QSystemTrayIcon::isSystemTrayAvailable())
        m_trayIcon->show();
    updateTrayControls();
}

void MainWindow::updateTrayControls()
{
    if (!m_trayBrightnessSlider)
        return;

    QSlider *brightnessSlider = m_sliders.value(0x10, nullptr);
    if (brightnessSlider) {
        const QSignalBlocker blocker(m_trayBrightnessSlider);
        m_trayBrightnessSlider->setRange(brightnessSlider->minimum(), brightnessSlider->maximum());
        m_trayBrightnessSlider->setValue(brightnessSlider->value());
        m_trayBrightnessSlider->setEnabled(m_monitorAvailable && brightnessSlider->isEnabled());
    }
    if (m_trayColorPreset && m_colorPreset) {
        const QSignalBlocker blocker(m_trayColorPreset);
        m_trayColorPreset->setCurrentIndex(m_colorPreset->currentIndex());
        m_trayColorPreset->setEnabled(m_monitorAvailable && m_colorPreset->isEnabled());
    }
    if (m_trayVisualOptimizerMode && m_visualOptimizerMode) {
        const QSignalBlocker blocker(m_trayVisualOptimizerMode);
        m_trayVisualOptimizerMode->setCurrentIndex(m_visualOptimizerMode->currentIndex());
        m_trayVisualOptimizerMode->setEnabled(m_monitorAvailable && m_visualOptimizerMode->isEnabled());
    }
    if (m_trayMuteAction) {
        const bool muted = m_currentValues.value(0x8d, 0x02) == 0x01;
        m_trayMuteAction->setText(muted ? tr("Unmute audio") : tr("Mute audio"));
        m_trayMuteAction->setEnabled(m_monitorAvailable && m_currentValues.contains(0x8d));
    }
}

bool MainWindow::setLaunchAtStartup(bool enabled, QString *error)
{
    const QString path = autostartFilePath();
    if (!enabled) {
        QFile entry(path);
        if (!entry.exists())
            return true;
        if (!entry.open(QIODevice::ReadOnly)) {
            if (error)
                *error = entry.errorString();
            return false;
        }
        const QByteArray contents = entry.readAll();
        entry.close();
        const bool currentEntry = contents.contains("Name=BenQ Monitor Control")
                                  && contents.contains("Exec=benq-monitor-control");
        const bool legacyEntry = contents.contains("Name=EW270Q Control")
                                 && contents.contains("Exec=ew270q-control");
        if (!currentEntry && !legacyEntry) {
            if (error)
                *error = tr("The existing autostart entry is not owned by this app.");
            return false;
        }
        if (!entry.remove()) {
            if (error)
                *error = entry.errorString();
            return false;
        }
        return true;
    }

    const QFileInfo entryInfo(path);
    if (!QDir().mkpath(entryInfo.absolutePath())) {
        if (error)
            *error = tr("Could not create %1.").arg(entryInfo.absolutePath());
        return false;
    }

    QSaveFile entry(path);
    if (!entry.open(QIODevice::WriteOnly | QIODevice::Text)) {
        if (error)
            *error = entry.errorString();
        return false;
    }
    QString command = QStringLiteral("benq-monitor-control");
    if (m_keepRunningInTray)
        command.append(QStringLiteral(" --background"));
    const QByteArray contents = QStringLiteral(
        "[Desktop Entry]\n"
        "Type=Application\n"
        "Name=BenQ Monitor Control\n"
        "Comment=Local DDC/CI controls for BenQ monitors\n"
        "Exec=%1\n"
        "Icon=video-display\n"
        "Terminal=false\n"
        "X-GNOME-Autostart-enabled=true\n")
                                   .arg(command)
                                   .toUtf8();
    if (entry.write(contents) != contents.size() || !entry.commit()) {
        if (error)
            *error = entry.errorString();
        return false;
    }
    return true;
}

QString MainWindow::autostartFilePath() const
{
    return QDir(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation))
        .filePath(QStringLiteral("autostart/ew270q-control.desktop"));
}

QSlider *MainWindow::addSlider(QFormLayout *layout, const QString &label, int featureCode)
{
    auto *row = new QWidget(layout->parentWidget());
    auto *rowLayout = new QHBoxLayout(row);
    rowLayout->setContentsMargins(0, 0, 0, 0);

    auto *slider = new QSlider(Qt::Horizontal, row);
    slider->setObjectName(QStringLiteral("vcp-%1").arg(vcpCode(featureCode)));
    slider->setRange(0, 100);
    slider->setTracking(true);
    slider->setEnabled(false);
    auto *valueLabel = new QLabel(QStringLiteral("—"), row);
    valueLabel->setMinimumWidth(48);
    valueLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    rowLayout->addWidget(slider, 1);
    rowLayout->addWidget(valueLabel);
    layout->addRow(label, row);

    auto *timer = new QTimer(this);
    timer->setSingleShot(true);
    m_sliders.insert(featureCode, slider);
    m_sliderValueLabels.insert(featureCode, valueLabel);
    m_writeTimers.insert(featureCode, timer);
    connect(slider, &QSlider::valueChanged, this, [this, featureCode, slider, valueLabel](int value) {
        if (featureCode == 0x62)
            valueLabel->setText(tr("%1 / %2").arg(value).arg(slider->maximum()));
        else
            valueLabel->setText(tr("%1%").arg(value));
        if (!m_loadingValues)
            scheduleWrite(featureCode, value);
    });
    connect(timer, &QTimer::timeout, this, [this, featureCode, slider] {
        if (m_monitorAvailable && slider->isEnabled())
            writeFeature(featureCode, slider->value());
    });
    return slider;
}

QComboBox *MainWindow::addChoice(QFormLayout *layout, const QString &label, int featureCode,
                                 const QList<QPair<int, QString>> &options)
{
    auto *combo = new QComboBox(layout->parentWidget());
    combo->setObjectName(QStringLiteral("vcp-%1").arg(vcpCode(featureCode)));
    combo->setEnabled(false);
    for (const auto &option : options)
        combo->addItem(option.second, option.first);
    layout->addRow(label, combo);

    auto *timer = new QTimer(this);
    timer->setSingleShot(true);
    m_choiceCombos.insert(featureCode, combo);
    m_writeTimers.insert(featureCode, timer);
    connect(combo, qOverload<int>(&QComboBox::currentIndexChanged), this, [this, featureCode, combo](int index) {
        if (m_loadingValues || index < 0)
            return;
        scheduleWrite(featureCode, combo->itemData(index).toInt());
    });
    connect(timer, &QTimer::timeout, this, [this, featureCode, combo] {
        if (m_monitorAvailable && combo->isEnabled() && combo->currentIndex() >= 0)
            writeFeature(featureCode, combo->currentData().toInt());
    });
    return combo;
}

void MainWindow::detectMonitor()
{
    m_monitorLabel->setText(tr("Looking for the monitor…"));
    m_statusLabel->setText(tr("Checking DDC/CI display access…"));
    m_ddcClient->enqueue({QStringLiteral("detect"), QStringLiteral("--brief")}, [this](const CommandResult &result) {
        if (!result.ok) {
            m_monitorAvailable = false;
            m_monitorLabel->setText(tr("No BenQ monitor detected"));
            m_statusLabel->setText(tr("%1 Enable DDC/CI in the monitor OSD and check that ddcutil can access your display.\n%2")
                                       .arg(result.error, tr("The app does not need root privileges.")));
            return;
        }

        m_displayNumber = MonitorData::findDisplayNumber(QString::fromLocal8Bit(result.standardOutput),
                                                         &m_monitorModel);
        if (m_displayNumber < 0) {
            m_monitorAvailable = false;
            m_monitorLabel->setText(tr("No BenQ monitor detected"));
            m_statusLabel->setText(tr("Connect a BenQ monitor and make sure DDC/CI is enabled in its OSD."));
            return;
        }

        m_activeFeatureCodes = MonitorData::readFeatureCodesForModel(m_monitorModel);
        m_monitorAvailable = true;
        m_monitorLabel->setText(tr("%1 · Display %2").arg(m_monitorModel).arg(m_displayNumber));
        m_controlGroup->setEnabled(true);
        m_hdrGroup->setEnabled(true);
        m_refreshButton->setEnabled(true);
        refreshHdrState();
        refreshValues();
    });
}

void MainWindow::refreshHdrState()
{
    if (!m_hdrQueryProcess || m_hdrQueryProcess->state() != QProcess::NotRunning)
        return;
    m_hdrRefreshButton->setEnabled(false);
    m_hdrStatusLabel->setText(tr("Reading display HDR state…"));
    m_hdrQueryProcess->setArguments({QStringLiteral("--json")});
    m_hdrQueryProcess->start();
}

void MainWindow::setHdrEnabled(bool enabled)
{
    const QString output = m_hdrOutputCombo->currentData().toString();
    const auto found = m_desktopOutputs.constFind(output);
    static const QRegularExpression validOutputName(QStringLiteral("^[A-Za-z0-9._-]+$"));
    if (found == m_desktopOutputs.cend() || !found.value().connected || !found.value().enabled
        || !validOutputName.match(output).hasMatch()) {
        updateHdrSelection();
        return;
    }
    if (m_hdrSetProcess->state() != QProcess::NotRunning)
        return;

    m_hdrOutputCombo->setEnabled(false);
    m_hdrEnabledCheck->setEnabled(false);
    m_hdrRefreshButton->setEnabled(false);
    m_hdrStatusLabel->setText(tr("Applying HDR setting to %1…").arg(output));
    const QString action = enabled ? QStringLiteral("enable") : QStringLiteral("disable");
    const QString hdrSetting = QStringLiteral("output.%1.hdr.%2").arg(output, action);
    const QString wcgSetting = QStringLiteral("output.%1.wcg.%2").arg(output, action);
    m_hdrSetProcess->setArguments(enabled ? QStringList{wcgSetting, hdrSetting}
                                          : QStringList{hdrSetting, wcgSetting});
    m_hdrSetProcess->start();
}

void MainWindow::updateHdrSelection()
{
    if (!m_hdrOutputCombo || !m_hdrEnabledCheck)
        return;
    const QString output = m_hdrOutputCombo->currentData().toString();
    const auto found = m_desktopOutputs.constFind(output);
    const bool outputAvailable = found != m_desktopOutputs.cend() && found.value().connected
                                 && found.value().enabled && m_monitorAvailable;
    m_loadingHdr = true;
    m_hdrEnabledCheck->setChecked(outputAvailable && found.value().hdrEnabled && found.value().wcgEnabled);
    m_hdrEnabledCheck->setEnabled(outputAvailable && m_hdrSetProcess->state() == QProcess::NotRunning);
    m_hdrOutputCombo->setEnabled(!m_desktopOutputs.isEmpty()
                                 && m_hdrSetProcess->state() == QProcess::NotRunning);
    m_loadingHdr = false;

    if (m_desktopOutputs.isEmpty()) {
        m_hdrStatusLabel->setText(tr("HDR status is unavailable. Use KDE Plasma on Wayland with kscreen-doctor."));
    } else if (found == m_desktopOutputs.cend()) {
        m_hdrStatusLabel->setText(tr("Select the output connected to %1.").arg(m_monitorModel));
    } else if (!found.value().enabled) {
        m_hdrStatusLabel->setText(tr("%1 is connected but disabled in the desktop display settings.").arg(output));
    } else {
        QString state = tr("off");
        if (found.value().hdrEnabled && found.value().wcgEnabled)
            state = tr("on");
        else if (found.value().hdrEnabled || found.value().wcgEnabled)
            state = tr("partially enabled (HDR and wide color gamut differ)");
        m_hdrStatusLabel->setText(tr("%1: HDR is %2. Select the %3 connector if more than one display is connected.")
                                      .arg(output, state, m_monitorModel));
    }
}

void MainWindow::updateAutoBrightnessAvailability()
{
    double lux = 0.0;
    const bool sensorAvailable = MonitorData::readAmbientLightLux(&lux);
    const bool monitorAutoBrightness = m_currentValues.value(0x81, 0) != 0;
    const bool autoBrightnessAvailable = m_monitorAvailable && m_currentValues.contains(0x10) && sensorAvailable
                                         && !monitorAutoBrightness;
    m_autoBrightnessCheck->setEnabled(autoBrightnessAvailable);
    if (monitorAutoBrightness) {
        const QString mode = m_visualOptimizerMode->currentText();
        m_autoBrightnessStatus->setText(
            tr("%1's built-in Visual Optimizer is set to %2. Host-sensor automation is paused while it is active.")
                .arg(m_monitorModel, mode));
    } else if (sensorAvailable) {
        m_autoBrightnessStatus->setText(
            tr("Host ambient light: %1 lx. This host-sensor option is separate from model-specific monitor OSD features.")
                .arg(lux, 0, 'f', 1));
    } else {
        m_autoBrightnessStatus->setText(
            tr("No Linux IIO ambient-light sensor was found on the computer. Monitor-side ambient-light controls, if available, are model-specific."));
        if (m_autoBrightnessCheck->isChecked())
            m_autoBrightnessCheck->setChecked(false);
    }
    if (!autoBrightnessAvailable && m_autoBrightnessCheck->isChecked())
        m_autoBrightnessCheck->setChecked(false);
    QSlider *brightnessSlider = m_sliders.value(0x10, nullptr);
    if (brightnessSlider)
        brightnessSlider->setEnabled(m_monitorAvailable && m_currentValues.contains(0x10)
                                     && !m_autoBrightnessCheck->isChecked() && !monitorAutoBrightness);
    updateTrayControls();
}

void MainWindow::adjustBrightnessForAmbientLight()
{
    if (!m_autoBrightnessCheck->isChecked() || !m_monitorAvailable || m_autoBrightnessWritePending
        || m_currentValues.value(0x81, 0) != 0
        || !m_currentValues.contains(0x10))
        return;
    QSlider *brightnessSlider = m_sliders.value(0x10, nullptr);
    if (!brightnessSlider || brightnessSlider->maximum() <= 0)
        return;

    double lux = 0.0;
    if (!MonitorData::readAmbientLightLux(&lux)) {
        updateAutoBrightnessAvailability();
        return;
    }
    const int target = MonitorData::brightnessForAmbientLux(lux, brightnessSlider->maximum());
    if (target < 0)
        return;
    m_autoBrightnessStatus->setText(tr("Host ambient light: %1 lx · target brightness %2/%3. The monitor's built-in sensor is separate.")
                                        .arg(lux, 0, 'f', 1).arg(target).arg(brightnessSlider->maximum()));
    if (qAbs(m_currentValues.value(0x10) - target) < 3)
        return;

    m_autoBrightnessWritePending = true;
    writeFeature(0x10, target, [this, target](bool ok) {
        m_autoBrightnessWritePending = false;
        if (!ok)
            return;
        QSlider *slider = m_sliders.value(0x10, nullptr);
        if (!slider)
            return;
        const QSignalBlocker blocker(slider);
        slider->setValue(target);
        m_sliderValueLabels.value(0x10)->setText(tr("%1%").arg(target));
    });
}

void MainWindow::refreshValues(const QString &successMessage)
{
    if (!m_monitorAvailable || m_displayNumber < 1)
        return;

    for (QTimer *timer : m_writeTimers)
        timer->stop();
    m_autoBrightnessTimer->stop();
    m_refreshButton->setEnabled(false);
    m_controlGroup->setEnabled(false);
    m_saveProfileButton->setEnabled(false);
    m_currentValues.clear();
    m_featureMaximums.clear();
    for (auto it = m_sliders.begin(); it != m_sliders.end(); ++it) {
        it.value()->setEnabled(false);
        m_sliderValueLabels.value(it.key())->setText(QStringLiteral("—"));
    }
    m_colorPreset->setEnabled(false);
    for (QComboBox *combo : m_choiceCombos)
        combo->setEnabled(false);
    m_muteButton->setEnabled(false);
    m_statusLabel->setText(tr("Reading monitor values…"));
    QStringList arguments = {QStringLiteral("--display"), QString::number(m_displayNumber), QStringLiteral("getvcp")};
    for (const int code : m_activeFeatureCodes)
        arguments.append(vcpCode(code));
    arguments.append(QStringLiteral("--brief"));

    const QList<int> featureCodes = m_activeFeatureCodes;
    const auto applyFeatures = [this, successMessage](const QMap<int, MonitorData::FeatureValue> &features) {
        m_refreshButton->setEnabled(m_monitorAvailable);
        m_controlGroup->setEnabled(m_monitorAvailable);
        m_loadingValues = true;
        for (const int code : m_activeFeatureCodes) {
            const auto found = features.constFind(code);
            if (found == features.cend())
                continue;
            updateFeatureState(code, found.value());
        }
        m_loadingValues = false;

        const bool complete = std::all_of(m_activeFeatureCodes.cbegin(), m_activeFeatureCodes.cend(), [this](int code) {
            return m_currentValues.contains(code);
        });
        m_saveProfileButton->setEnabled(!m_currentValues.isEmpty());
        updateAutoBrightnessAvailability();
        updateMuteButton();
        updateRgbAvailability();
        if (m_autoBrightnessCheck->isChecked()) {
            m_sliders.value(0x10)->setEnabled(false);
            m_autoBrightnessTimer->start();
            adjustBrightnessForAmbientLight();
        }
        m_statusLabel->setText(complete
                                   ? (successMessage.isEmpty() ? tr("Monitor values refreshed.") : successMessage)
                                   : tr("Some monitor controls did not return values. Check DDC/CI and refresh."));
    };

    m_ddcClient->enqueue(arguments, [this, featureCodes, applyFeatures](const CommandResult &result) {
        const auto initialFeatures =
            MonitorData::parseVcpOutput(QString::fromLocal8Bit(result.standardOutput));
        if (result.ok) {
            applyFeatures(initialFeatures);
            return;
        }

        auto features = QSharedPointer<QMap<int, MonitorData::FeatureValue>>::create(initialFeatures);
        QList<int> missingCodes;
        for (const int code : featureCodes) {
            if (!features->contains(code))
                missingCodes.append(code);
        }
        if (missingCodes.isEmpty()) {
            applyFeatures(*features);
            return;
        }

        const auto remaining = QSharedPointer<int>::create(missingCodes.size());
        const QString batchError = result.error;
        for (const int code : missingCodes) {
            const QStringList singleArguments = {QStringLiteral("--display"), QString::number(m_displayNumber),
                                                 QStringLiteral("getvcp"), vcpCode(code), QStringLiteral("--brief")};
            m_ddcClient->enqueue(singleArguments, [this, code, features, remaining, batchError, applyFeatures](
                                                      const CommandResult &singleResult) {
                if (singleResult.ok) {
                    const auto singleFeatures =
                        MonitorData::parseVcpOutput(QString::fromLocal8Bit(singleResult.standardOutput));
                    if (singleFeatures.contains(code))
                        features->insert(code, singleFeatures.value(code));
                }

                --*remaining;
                if (*remaining != 0)
                    return;
                if (!features->isEmpty()) {
                    applyFeatures(*features);
                    return;
                }

                m_refreshButton->setEnabled(m_monitorAvailable);
                m_controlGroup->setEnabled(m_monitorAvailable);
                m_statusLabel->setText(tr("Could not read the monitor: %1").arg(batchError));
                updateAutoBrightnessAvailability();
            });
        }
    });
}

void MainWindow::scheduleWrite(int featureCode, int value)
{
    if (m_loadingValues || !m_writeTimers.contains(featureCode))
        return;
    m_currentValues.insert(featureCode, value);
    m_writeTimers.value(featureCode)->start(250);
    updateTrayControls();
    if (featureCode == 0x81)
        updateAutoBrightnessAvailability();
}

void MainWindow::writeFeature(int featureCode, int value, const std::function<void(bool)> &completion)
{
    if (!m_monitorAvailable || m_displayNumber < 1) {
        if (completion)
            completion(false);
        return;
    }

    const QStringList arguments = {QStringLiteral("--display"), QString::number(m_displayNumber),
                                   QStringLiteral("setvcp"), vcpCode(featureCode), QString::number(value)};
    m_ddcClient->enqueue(arguments, [this, featureCode, value, completion](const CommandResult &result) {
        if (!result.ok) {
            m_statusLabel->setText(tr("Could not change %1: %2").arg(featureName(featureCode), result.error));
            if (completion)
                completion(false);
            refreshValues();
            return;
        }

        m_currentValues.insert(featureCode, value);
        updateTrayControls();
        if (featureCode == 0x81)
            updateAutoBrightnessAvailability();
        if (completion)
            completion(true);
        else
            statusBar()->showMessage(tr("%1 updated").arg(featureName(featureCode)), 2500);
    });
}

void MainWindow::updateFeatureState(int featureCode, const MonitorData::FeatureValue &value)
{
    m_currentValues.insert(featureCode, value.current);
    if (value.hasMaximum)
        m_featureMaximums.insert(featureCode, value.maximum);
    else
        m_featureMaximums.remove(featureCode);
    if (m_sliders.contains(featureCode)) {
        QSlider *slider = m_sliders.value(featureCode);
        const int maximum = value.hasMaximum && value.maximum > 0 ? value.maximum : 100;
        slider->setRange(0, maximum);
        slider->setValue(qBound(0, value.current, maximum));
        slider->setEnabled(featureCode != 0x10
                            || (!m_autoBrightnessCheck->isChecked() && m_currentValues.value(0x81, 0) == 0));
        if (m_sliderValueLabels.contains(featureCode)) {
            const QString text = featureCode == 0x62
                                     ? tr("%1 / %2").arg(slider->value()).arg(slider->maximum())
                                     : tr("%1%").arg(slider->value());
            m_sliderValueLabels.value(featureCode)->setText(text);
        }
    }
    if (featureCode == 0x14) {
        m_colorPreset->setEnabled(true);
        const int index = m_colorPreset->findData(value.current);
        if (index >= 0)
            m_colorPreset->setCurrentIndex(index);
    }
    if (featureCode == 0xe1) {
        const QString rawValue = QString::number(value.current, 16).rightJustified(4, QLatin1Char('0')).toUpper();
        m_monitorSensorValueLabel->setText(
            tr("Raw DDC/CI sensor value: 0x%1").arg(rawValue));
    }
    if (m_choiceCombos.contains(featureCode)) {
        QComboBox *combo = m_choiceCombos.value(featureCode);
        const QSignalBlocker blocker(combo);
        const int index = combo->findData(value.current);
        if (index >= 0) {
            combo->setCurrentIndex(index);
            combo->setEnabled(true);
        } else {
            combo->setEnabled(false);
        }
    }
    updateTrayControls();
}

void MainWindow::updateRgbAvailability()
{
    const bool userPreset = m_currentValues.value(0x14, -1) == 0x0b;
    m_rgbGroup->setEnabled(m_monitorAvailable && userPreset);
}

void MainWindow::updateMuteButton()
{
    if (!m_currentValues.contains(0x8d)) {
        m_muteButton->setEnabled(false);
        return;
    }
    const bool muted = m_currentValues.value(0x8d) == 0x01;
    m_muteButton->setEnabled(m_monitorAvailable);
    m_muteButton->setText(muted ? tr("Unmute audio") : tr("Mute audio"));
    updateTrayControls();
}

void MainWindow::loadProfileList(const QString &selectName)
{
    m_profileCombo->clear();
    for (auto it = m_profiles.constBegin(); it != m_profiles.constEnd(); ++it)
        m_profileCombo->addItem(it.key());
    const int selected = selectName.isEmpty() ? -1 : m_profileCombo->findText(selectName);
    if (selected >= 0)
        m_profileCombo->setCurrentIndex(selected);
    m_applyProfileButton->setEnabled(m_monitorAvailable && m_profileCombo->count() > 0);
}

void MainWindow::saveProfile()
{
    if (m_currentValues.isEmpty()) {
        m_statusLabel->setText(tr("Refresh the monitor values before saving a profile."));
        return;
    }

    bool accepted = false;
    const QString name = QInputDialog::getText(this, tr("Save profile"), tr("Profile name:"),
                                               QLineEdit::Normal, QString(), &accepted).trimmed();
    if (!accepted || name.isEmpty())
        return;
    if (m_profiles.contains(name)
        && QMessageBox::question(this, tr("Replace profile"), tr("Replace the profile ‘%1’?").arg(name))
               != QMessageBox::Yes)
        return;

    MonitorData::Profile profile;
    for (const int code : m_activeFeatureCodes) {
        const int value = m_currentValues.value(code, -1);
        if (MonitorData::isValidProfileValue(code, value))
            profile.insert(code, value);
    }
    m_profiles.insert(name, profile);

    QString error;
    if (!MonitorData::saveProfiles(profilePath(), m_profiles, &error)) {
        m_statusLabel->setText(tr("Could not save the profile: %1").arg(error));
        return;
    }
    loadProfileList(name);
    m_statusLabel->setText(tr("Profile saved locally."));
}

void MainWindow::applySelectedProfile()
{
    const QString name = m_profileCombo->currentText();
    if (name.isEmpty() || !m_profiles.contains(name))
        return;

    const MonitorData::Profile profile = m_profiles.value(name);
    QList<int> writeOrder = {0x14, 0x72, 0x86, 0x10, 0x12, 0x87, 0x8a, 0x94, 0xdc};
    if (profile.value(0x14, -1) == 0x0b)
        writeOrder.append({0x16, 0x18, 0x1a});
    writeOrder.append({0x62, 0x8d, 0x81});

    QList<QPair<int, int>> writes;
    for (const int code : writeOrder) {
        if (!m_activeFeatureCodes.contains(code) || !m_currentValues.contains(code) || !profile.contains(code)
            || !MonitorData::isValidProfileValue(code, profile.value(code)))
            continue;
        const int value = profile.value(code);
        const int maximum = m_featureMaximums.value(code, -1);
        if (maximum >= 0 && value > maximum)
            continue;
        writes.append(qMakePair(code, value));
    }
    if (writes.isEmpty())
        return;

    m_applyProfileButton->setEnabled(false);
    m_statusLabel->setText(tr("Applying ‘%1’…").arg(name));
    struct ApplyState {
        int remaining = 0;
        QStringList errors;
    };
    auto state = QSharedPointer<ApplyState>::create();
    state->remaining = writes.size();

    for (const auto &write : writes) {
        const int code = write.first;
        const int value = write.second;
        const QStringList arguments = {QStringLiteral("--display"), QString::number(m_displayNumber),
                                       QStringLiteral("setvcp"), vcpCode(code), QString::number(value)};
        m_ddcClient->enqueue(arguments, [this, state, code, value](const CommandResult &result) {
            if (result.ok)
                m_currentValues.insert(code, value);
            else
                state->errors.append(tr("%1: %2").arg(featureName(code), result.error));
            --state->remaining;
            if (state->remaining == 0) {
                m_applyProfileButton->setEnabled(m_profileCombo->count() > 0);
                const QString message = state->errors.isEmpty()
                                            ? tr("Profile applied.")
                                            : tr("Profile was only partly applied: %1").arg(state->errors.join(QStringLiteral("; ")));
                refreshValues(message);
            }
        });
    }
}

QString MainWindow::profilePath() const
{
    return QDir(QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation))
        .filePath(QStringLiteral("profiles.json"));
}

QString MainWindow::featureName(int featureCode) const
{
    switch (featureCode) {
    case 0x10:
        return tr("brightness");
    case 0x12:
        return tr("contrast");
    case 0x14:
        return tr("color temperature");
    case 0x16:
        return tr("red gain");
    case 0x18:
        return tr("green gain");
    case 0x1a:
        return tr("blue gain");
    case 0x62:
        return tr("speaker volume");
    case 0x72:
        return tr("gamma");
    case 0x86:
        return tr("display scaling");
    case 0x87:
        return tr("sharpness");
    case 0x8a:
        return tr("color saturation");
    case 0x8d:
        return tr("audio mute");
    case 0x81:
        return tr("Visual Optimizer mode");
    case 0x60:
        return tr("input source");
    case 0x94:
        return tr("audio processing mode");
    case 0xca:
        return tr("OSD state");
    case 0xcc:
        return tr("OSD language");
    case 0xdc:
        return tr("display mode");
    case 0xe1:
        return tr("built-in sensor reading");
    default:
        return tr("monitor setting");
    }
}