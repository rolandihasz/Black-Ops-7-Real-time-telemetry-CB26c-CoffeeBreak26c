#include "mainwindow.h"
#include "ui_mainwindow.h"

#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QLocale>
#include <QMessageBox>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSlider>
#include <QSplitter>
#include <QSqlDatabase>
#include <QTableWidgetItem>
#include <QToolBar>
#include <QUrl>

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent), ui(new Ui::MainWindow) {
  ui->setupUi(this);

  setWindowTitle(QStringLiteral("CoffeeBreak V1.0 Telemetry Workstation"));
  setWindowIcon(QIcon(QStringLiteral(":/icons/icons/database.ico")));
  setAutoFillBackground(true);

  setupUiCustom();

  m_telemetryMgr = new TelemetryManager(this);
  m_databaseMgr = new DatabaseManager(this);

  setupConnections();
  initializeSystem();
  showMaximized();
}

MainWindow::~MainWindow() { delete ui; }

void MainWindow::setupUiCustom() {
  m_videoFeed = ui->videoFeed;
  m_signalChart = ui->signalChart;
  m_wavepacketChart = ui->wavepacketChart;
  m_lapTimeChart = ui->lapTimeChart;
  m_eventLogView = ui->eventLogView;
  m_internalIpEdit = ui->internalIpEdit;
  m_externalIpEdit = ui->externalIpEdit;
  m_statusLabel = ui->statusLabel;

  connect(ui->actionOpenVideo, &QAction::triggered, this, &MainWindow::onOpenVideoClicked);
  connect(ui->actionPlayVideo, &QAction::triggered, this, &MainWindow::onPlayVideoClicked);
  connect(ui->actionPauseVideo, &QAction::triggered, this, &MainWindow::onPauseVideoClicked);
  connect(ui->actionStopVideo, &QAction::triggered, this, &MainWindow::onStopVideoClicked);
  connect(ui->actionLiveCamera, &QAction::triggered, this, &MainWindow::onLiveCameraClicked);
  connect(ui->actionClearLog, &QAction::triggered, this, &MainWindow::onClearLogClicked);
  connect(ui->actionExit, &QAction::triggered, this, &MainWindow::onExitClicked);

  m_quickTestBtn = new QPushButton(QStringLiteral("Load Test Gameplay"), this);
  m_quickTestBtn->setToolTip(QStringLiteral("Quick load sample gameplay video from ~/Videos"));
  m_quickTestBtn->setStyleSheet(QStringLiteral(
      "QPushButton { background: qlineargradient(x1:0, y1:0, x2:0, y2:1, "
      "stop:0 #92400e, stop:1 #78350f); border: 1px solid #e5a00d; color: "
      "#fef3c7; font-weight: bold; padding: 4px 10px; border-radius: 4px; "
      "font-size: 11px; margin-right: 4px; }"
      "QPushButton:hover { background: qlineargradient(x1:0, y1:0, x2:0, y2:1, "
      "stop:0 #b45309, stop:1 #92400e); border-color: #fbbf24; color: #ffffff; }"
      "QPushButton:pressed { background: #451a03; }"));
  connect(m_quickTestBtn, &QPushButton::clicked, this, &MainWindow::onLoadTestGameplayClicked);
  ui->mainToolBar->insertWidget(ui->actionClearLog, m_quickTestBtn);

  auto *speedLbl = new QLabel(QStringLiteral(" Speed: "), this);
  speedLbl->setStyleSheet(QStringLiteral("font-size: 11px; font-weight: 600; color: #8c9e92;"));
  ui->mainToolBar->insertWidget(ui->actionClearLog, speedLbl);

  m_speedCombo = new QComboBox(this);
  m_speedCombo->addItems({QStringLiteral("1.0x (Normal)"),
                          QStringLiteral("1.5x"),
                          QStringLiteral("2.0x (Fast)"),
                          QStringLiteral("4.0x (Turbo)")});
  m_speedCombo->setStyleSheet(
      QStringLiteral("QComboBox { background-color: #080a09; border: 1px solid "
                     "#2c3830; border-radius: 4px; padding: 3px 8px; "
                     "font-size: 11px; color: #e4ebe6; min-width: 105px; }"
                     "QComboBox:hover { border-color: #e5a00d; }"
                     "QComboBox QAbstractItemView { background-color: #0e1210; "
                     "color: #e4ebe6; selection-background-color: #1c251f; "
                     "selection-color: #fbbf24; border: 1px solid #2c3830; }"));
  connect(m_speedCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
          this, &MainWindow::onSpeedChanged);
  ui->mainToolBar->insertWidget(ui->actionClearLog, m_speedCombo);

  auto *timeLbl = new QLabel(QStringLiteral(" Position: "), this);
  timeLbl->setStyleSheet(
      QStringLiteral("font-size: 11px; font-weight: 600; color: #8c9e92; margin-left: 6px;"));
  ui->mainToolBar->insertWidget(ui->actionClearLog, timeLbl);

  m_timeSlider = new QSlider(Qt::Horizontal, this);
  m_timeSlider->setRange(0, 100);
  m_timeSlider->setValue(0);
  m_timeSlider->setMinimumWidth(160);
  m_timeSlider->setMaximumWidth(280);
  m_timeSlider->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
  m_timeSlider->setStyleSheet(QStringLiteral(
      "QSlider::groove:horizontal { height: 6px; background: #1c241f; border-radius: 3px; }"
      "QSlider::sub-page:horizontal { background: qlineargradient(x1:0, y1:0, "
      "x2:1, y2:0, stop:0 #15803d, stop:1 #e5a00d); border-radius: 3px; }"
      "QSlider::handle:horizontal { background: #e5a00d; width: 14px; "
      "margin-top: -4px; margin-bottom: -4px; border-radius: 7px; border: 1px solid #fef3c7; }"
      "QSlider::handle:horizontal:hover { background: #fbbf24; }"));
  connect(m_timeSlider, &QSlider::sliderPressed, this, [this]() { m_userIsSeeking = true; });
  connect(m_timeSlider, &QSlider::sliderReleased, this, [this]() {
    m_userIsSeeking = false;
    onSliderSeek(m_timeSlider->value());
  });
  connect(m_timeSlider, &QSlider::sliderMoved, this, &MainWindow::onSliderSeek);
  ui->mainToolBar->insertWidget(ui->actionClearLog, m_timeSlider);

  m_timeLabel = new QLabel(QStringLiteral("00:00 / 00:00"), this);
  m_timeLabel->setStyleSheet(QStringLiteral(
      "font-family: 'Consolas', monospace; font-size: 11px; color: #e5a00d; "
      "padding-left: 4px; padding-right: 10px; font-weight: bold;"));
  ui->mainToolBar->insertWidget(ui->actionClearLog, m_timeLabel);
  ui->mainToolBar->insertSeparator(ui->actionClearLog);

  if (ui->dbFilterCombo) {
    ui->dbFilterCombo->addItem(QStringLiteral("Recent Rounds (Live Ledger)"), QStringLiteral("recent"));
    ui->dbFilterCombo->addItem(QStringLiteral("Active Session Rounds"), QStringLiteral("session"));
    ui->dbFilterCombo->addItem(QStringLiteral("Personal Best Laps (Fastest)"), QStringLiteral("pb"));
    ui->dbFilterCombo->addItem(QStringLiteral("Special Rad-Hound Waves"), QStringLiteral("special"));
    ui->dbFilterCombo->addItem(QStringLiteral("Saved Run Sessions (Dbl-Click Replay)"), QStringLiteral("sessions"));
    ui->dbFilterCombo->addItem(QStringLiteral("☕ CoffeeBreak Checkpoints"), QStringLiteral("checkpoints"));
    connect(ui->dbFilterCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this](int) { refreshSqliteVault(); });
  }

  if (ui->dbVaultTable) {
    ui->dbVaultTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    ui->dbVaultTable->verticalHeader()->setVisible(false);
    ui->dbVaultTable->verticalHeader()->setDefaultSectionSize(20);
    ui->dbVaultTable->horizontalHeader()->setStretchLastSection(true);
    ui->dbVaultTable->setShowGrid(true);
    connect(ui->dbVaultTable, &QTableWidget::cellDoubleClicked,
            this, &MainWindow::onVaultRowDoubleClicked);
  }

  connect(ui->btnLogBreak, &QPushButton::clicked, this, &MainWindow::onLogBreakCheckpointClicked);
  connect(ui->btnPlotData, &QPushButton::clicked, this, &MainWindow::onPlotDataClicked);
  connect(ui->btnExportCsv, &QPushButton::clicked, this, &MainWindow::onExportCsvClicked);
  connect(ui->btnOptimizeDb, &QPushButton::clicked, this, &MainWindow::onOptimizeDbClicked);
  connect(ui->btnDbConnToggle, &QPushButton::clicked, this, &MainWindow::onDbConnToggleClicked);
  connect(ui->btnTestPgDriver, &QPushButton::clicked, this, &MainWindow::onTestPgDriverClicked);

  connect(ui->btnHelpDesk, &QPushButton::clicked, this, &MainWindow::onHelpDeskClicked);
  connect(ui->btnAccount, &QPushButton::clicked, this, &MainWindow::onMyAccountClicked);
  m_btnLiveFeed = ui->btnLiveFeed;
  if (m_btnLiveFeed) {
    connect(m_btnLiveFeed, &QPushButton::clicked, this, &MainWindow::onLiveFeedClicked);
  }
  m_btnVideoToggle = findChild<QPushButton *>(QStringLiteral("btnVideoToggle"));
  if (m_btnVideoToggle) {
    connect(m_btnVideoToggle, &QPushButton::clicked, this, &MainWindow::onLiveFeedClicked);
  }

  QWidget *videoHeaderBar = findChild<QWidget *>(QStringLiteral("videoHeaderBar"));
  if (videoHeaderBar && videoHeaderBar->layout()) {
    if (auto *vLayout = qobject_cast<QHBoxLayout *>(videoHeaderBar->layout())) {
      auto *modeLbl = new QLabel(QStringLiteral("Detection:"), videoHeaderBar);
      modeLbl->setStyleSheet(
          QStringLiteral("font-size: 11px; font-weight: 600; color: #8c9e92; margin-left: 6px;"));

      m_digitModeCombo = new QComboBox(videoHeaderBar);
      m_digitModeCombo->setObjectName(QStringLiteral("digitModeCombo"));
      m_digitModeCombo->addItems({QStringLiteral("Auto (Rounds 6-999)"),
                                  QStringLiteral("1 Digit (Rounds 6-9)"),
                                  QStringLiteral("2 Digits (Rounds 10-99)"),
                                  QStringLiteral("3 Digits (Rounds 100+)")});
      if (m_videoFeed) {
        m_digitModeCombo->setCurrentIndex(static_cast<int>(m_videoFeed->digitMode()));
      }
      m_digitModeCombo->setStyleSheet(QStringLiteral(
          "QComboBox { background-color: #080a09; border: 1px solid #2c3830; "
          "border-radius: 4px; padding: 2px 6px; font-size: 11px; color: #4ade80; "
          "min-width: 135px; font-weight: bold; }"
          "QComboBox:hover { border-color: #4ade80; }"
          "QComboBox QAbstractItemView { background-color: #0e1210; color: #e4ebe6; "
          "selection-background-color: #1c251f; selection-color: #4ade80; border: 1px solid #2c3830; }"));

      int idx = m_btnVideoToggle ? vLayout->indexOf(m_btnVideoToggle) : -1;
      if (idx >= 0) {
        vLayout->insertWidget(idx, modeLbl);
        vLayout->insertWidget(idx + 1, m_digitModeCombo);
      } else {
        vLayout->addWidget(modeLbl);
        vLayout->addWidget(m_digitModeCombo);
      }

      connect(m_digitModeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
              this, [this](int index) {
                if (m_videoFeed && index >= 0 && index <= 3) {
                  m_videoFeed->setDigitMode(static_cast<DigitMode>(index));
                }
              });
    }
  }

  if (ui->signalTitle) {
    ui->signalTitle->setText(QStringLiteral("HIGH-ROUND TARGET ETA & SESSION PLANNER"));
  }
  if (ui->signalBadge) {
    ui->signalBadge->setText(QStringLiteral("1,200 CAP • BIMODAL ETA"));
  }
  QWidget *signalHeaderBar = findChild<QWidget *>(QStringLiteral("signalHeaderBar"));
  if (signalHeaderBar && signalHeaderBar->layout()) {
    if (auto *sLayout = qobject_cast<QHBoxLayout *>(signalHeaderBar->layout())) {
      auto *targetLbl = new QLabel(QStringLiteral("Target:"), signalHeaderBar);
      targetLbl->setStyleSheet(
          QStringLiteral("font-size: 11px; font-weight: 600; color: #8c9e92; margin-left: 4px;"));

      m_targetRoundCombo = new QComboBox(signalHeaderBar);
      m_targetRoundCombo->setObjectName(QStringLiteral("targetRoundCombo"));
      const int targetOpts[] = {150, 200, 250, 300, 500, 700, 999, 1000};
      int curTarget = m_signalChart ? m_signalChart->targetRound() : 1000;
      int selIdx = 7;
      for (int i = 0; i < 8; ++i) {
        m_targetRoundCombo->addItem(QStringLiteral("Round %1").arg(targetOpts[i]), targetOpts[i]);
        if (targetOpts[i] == curTarget) selIdx = i;
      }
      m_targetRoundCombo->setCurrentIndex(selIdx);
      m_targetRoundCombo->setStyleSheet(QStringLiteral(
          "QComboBox { background-color: #080a09; border: 1px solid #2c3830; "
          "border-radius: 4px; padding: 2px 6px; font-size: 11px; color: #e5a00d; "
          "min-width: 90px; font-weight: bold; }"
          "QComboBox:hover { border-color: #fbbf24; }"
          "QComboBox QAbstractItemView { background-color: #0e1210; color: #e4ebe6; "
          "selection-background-color: #1c251f; selection-color: #fbbf24; border: 1px solid #2c3830; }"));

      int badgeIdx = ui->signalBadge ? sLayout->indexOf(ui->signalBadge) : -1;
      if (badgeIdx >= 0) {
        sLayout->insertWidget(badgeIdx, targetLbl);
        sLayout->insertWidget(badgeIdx + 1, m_targetRoundCombo);
      } else {
        sLayout->addWidget(targetLbl);
        sLayout->addWidget(m_targetRoundCombo);
      }

      connect(m_targetRoundCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
              this, [this](int index) {
                if (m_signalChart && m_targetRoundCombo && index >= 0) {
                  int val = m_targetRoundCombo->itemData(index).toInt();
                  if (val > 0) m_signalChart->setTargetRound(val);
                }
              });
    }
  }

  if (ui->waveTitle) {
    ui->waveTitle->setText(QStringLiteral("TACTICAL RAD-HOUND RADAR & ALERTS"));
  }
  if (ui->waveBadge) {
    ui->waveBadge->setText(QStringLiteral("12s KAZIMIR • AUDIO RADAR"));
  }
  QWidget *waveHeaderBar = findChild<QWidget *>(QStringLiteral("waveHeaderBar"));
  if (waveHeaderBar && waveHeaderBar->layout()) {
    if (auto *wLayout = qobject_cast<QHBoxLayout *>(waveHeaderBar->layout())) {
      m_btnKazimirAlert = new QPushButton(QStringLiteral("🚨 12s Kazimir"), waveHeaderBar);
      m_btnKazimirAlert->setToolTip(
          QStringLiteral("Trigger 12-second Special Round pre-spawn countdown and audio alert"));
      m_btnKazimirAlert->setStyleSheet(QStringLiteral(
          "QPushButton { background-color: #4c0519; border: 1px solid #f43f5e; color: #fecdd3; "
          "font-size: 10px; font-weight: bold; padding: 2px 8px; border-radius: 4px; }"
          "QPushButton:hover { background-color: #881337; border-color: #fb7185; color: #ffffff; }"));

      int badgeIdx = ui->waveBadge ? wLayout->indexOf(ui->waveBadge) : -1;
      if (badgeIdx >= 0) {
        wLayout->insertWidget(badgeIdx, m_btnKazimirAlert);
      } else {
        wLayout->addWidget(m_btnKazimirAlert);
      }

      connect(m_btnKazimirAlert, &QPushButton::clicked, this, [this]() {
        if (m_wavepacketChart) {
          int curRnd = (m_videoFeed && m_videoFeed->currentRound() > 0)
                           ? m_videoFeed->currentRound()
                           : 115;
          m_wavepacketChart->triggerKazimirCountdown(curRnd, true);
        }
      });
    }
  }

  connect(ui->btnExit, &QPushButton::clicked, this, &MainWindow::onExitClicked);
  updateLiveFeedButtonState(true);

  ui->topRowSplitter->setStretchFactor(0, 50);
  ui->topRowSplitter->setStretchFactor(1, 25);
  ui->topRowSplitter->setStretchFactor(2, 25);
  ui->topRowSplitter->setSizes(QList<int>() << 640 << 320 << 320);

  ui->botRowSplitter->setStretchFactor(0, 30);
  ui->botRowSplitter->setStretchFactor(1, 28);
  ui->botRowSplitter->setStretchFactor(2, 42);
  ui->botRowSplitter->setSizes(QList<int>() << 380 << 350 << 550);

  ui->vSplitter->setStretchFactor(0, 55);
  ui->vSplitter->setStretchFactor(1, 45);
  ui->vSplitter->setSizes(QList<int>() << 420 << 340);
}

void MainWindow::setupConnections() {
  m_videoFeed->setEagleEyeClassifier(&m_classifier);
  connect(m_videoFeed, &VideoFeedWidget::digitModeChanged, this, [this](DigitMode mode) {
    if (m_digitModeCombo) {
      QSignalBlocker blocker(m_digitModeCombo);
      m_digitModeCombo->setCurrentIndex(static_cast<int>(mode));
    }
  });
  connect(m_videoFeed, &VideoFeedWidget::roundDetected, this, &MainWindow::onRoundDetected);
  connect(m_videoFeed, &VideoFeedWidget::lapProgressChanged, this, &MainWindow::onLapProgressChanged);
  connect(m_videoFeed, &VideoFeedWidget::statusMessage, this, &MainWindow::appendLog);
  connect(m_videoFeed, &VideoFeedWidget::videoPositionChanged, this, &MainWindow::onVideoPositionChanged);
  connect(m_videoFeed, &VideoFeedWidget::videoDurationChanged, this, &MainWindow::onVideoDurationChanged);
  connect(m_videoFeed, &VideoFeedWidget::playbackStateChanged, this, &MainWindow::onPlaybackStateChanged);
  connect(m_videoFeed, &VideoFeedWidget::feedModeChanged, this, &MainWindow::onFeedModeChanged);

  connect(m_videoFeed, &VideoFeedWidget::combatTelemetryUpdated, this,
          [this](double killIntensity, double ammoActivity, double specialSig, bool medalBurst) {
            if (m_signalChart) {
              m_signalChart->setCombatTelemetry(killIntensity, ammoActivity, specialSig, medalBurst);
            }
            if (m_wavepacketChart) {
              m_wavepacketChart->setCombatTelemetry(killIntensity, ammoActivity, specialSig, medalBurst);
            }
          });

  connect(m_videoFeed, &VideoFeedWidget::phase2TelemetryUpdated, this,
          [this](int essenceValue, int magazineAmmo, double acousticRms,
                 double acousticSubBass, double acousticSpecialProb) {
            if (m_signalChart) {
              m_signalChart->setPhase2HudTelemetry(essenceValue, magazineAmmo, acousticSpecialProb);
            }
            if (m_wavepacketChart) {
              m_wavepacketChart->setPhase2AudioAndHudTelemetry(
                  acousticRms, acousticSubBass, acousticSpecialProb, magazineAmmo, essenceValue);
            }
          });

  if (m_lapTimeChart && m_signalChart) {
    connect(m_lapTimeChart, &LapTimeChart::roundAdded, this,
            [this](int roundNumber, double durationSec) {
              m_signalChart->addRound(roundNumber, durationSec);
            });
  }

  if (m_signalChart) {
    connect(m_signalChart, &SignalChart::targetRoundChanged, this, [this](int newTarget) {
      if (m_targetRoundCombo) {
        QSignalBlocker blocker(m_targetRoundCombo);
        int foundIdx = -1;
        for (int i = 0; i < m_targetRoundCombo->count(); ++i) {
          if (m_targetRoundCombo->itemData(i).toInt() == newTarget) {
            foundIdx = i;
            break;
          }
        }
        if (foundIdx >= 0) {
          m_targetRoundCombo->setCurrentIndex(foundIdx);
        } else {
          m_targetRoundCombo->addItem(QStringLiteral("Round %1").arg(newTarget), newTarget);
          m_targetRoundCombo->setCurrentIndex(m_targetRoundCombo->count() - 1);
        }
      }
      appendLog(QStringLiteral("High-Round ETA Engine: Target updated to Round %1 (Expected ETA: %2)")
                    .arg(newTarget)
                    .arg(SignalChart::formatDurationCompact(m_signalChart->expectedEtaToTargetSec())));
    });

    connect(m_signalChart, &SignalChart::roundClassified, this,
            [this](int roundNumber, double durationSec, bool isSpecial, int estKills) {
              if (m_wavepacketChart) {
                m_wavepacketChart->onRoundCompleted(roundNumber, durationSec, isSpecial);
              }
              appendLog(QStringLiteral("ETA Engine: R%1 classified as %2 (~%3 kills) | Target R%4 ETA: %5")
                            .arg(roundNumber)
                            .arg(isSpecial ? QStringLiteral("SPECIAL [RAD-HOUND WAVE]")
                                           : QStringLiteral("NORMAL [~1,200 CAP]"))
                            .arg(estKills)
                            .arg(m_signalChart->targetRound())
                            .arg(SignalChart::formatDurationCompact(
                                m_signalChart->expectedEtaToTargetSec())));
            });
  }

  if (m_wavepacketChart) {
    connect(m_wavepacketChart, &WavepacketChart::specialRoundTaggedManually, this,
            [this](int roundNumber) {
              if (m_signalChart) {
                m_signalChart->markRoundAsSpecial(roundNumber);
              }
              appendLog(QStringLiteral("Tactical Radar: Round %1 manually toggled as Special (Rad-Hound) round.")
                            .arg(roundNumber));
            });
    connect(m_wavepacketChart, &WavepacketChart::tacticalAlertTriggered, this, &MainWindow::appendLog);
  }

  connect(m_telemetryMgr, &TelemetryManager::logMessage, this, &MainWindow::appendLog);
  connect(m_telemetryMgr, &TelemetryManager::gpuUpdated, this, &MainWindow::onGpuUpdated);
  connect(m_telemetryMgr, &TelemetryManager::ipUpdated, this, &MainWindow::onIpUpdated);
  connect(m_databaseMgr, &DatabaseManager::logMessage, this, &MainWindow::appendLog);
}

void MainWindow::initializeSystem() {
  for (const QString &diag : m_telemetryMgr->screenDiagnostics()) {
    appendLog(diag);
  }

  appendLog(QStringLiteral("LnRSoft CoffeeBreak Telemetry Workstation started..."));

  if (!m_databaseMgr->openExistingDatabase()) {
    m_databaseMgr->initLocalDatabase();
  }

  QString weightsPath;
  const QStringList candidateWeights = {
      QCoreApplication::applicationDirPath() + QStringLiteral("/eagle_eye_model.pth"),
      QCoreApplication::applicationDirPath() + QStringLiteral("/../eagle_eye_model.pth"),
      QCoreApplication::applicationDirPath() + QStringLiteral("/../../eagle_eye_model.pth"),
      QCoreApplication::applicationDirPath() + QStringLiteral("/../../../eagle_eye_model.pth"),
      QStringLiteral("eagle_eye_model.pth"),
      QCoreApplication::applicationDirPath() + QStringLiteral("/eagle_eye_weights.bin"),
      QCoreApplication::applicationDirPath() + QStringLiteral("/../eagle_eye_weights.bin"),
      QCoreApplication::applicationDirPath() + QStringLiteral("/../../eagle_eye_weights.bin"),
      QCoreApplication::applicationDirPath() + QStringLiteral("/../../../eagle_eye_weights.bin"),
      QStringLiteral("eagle_eye_weights.bin")};
  for (const QString &p : candidateWeights) {
    if (QFile::exists(p)) {
      weightsPath = QFileInfo(p).absoluteFilePath();
      break;
    }
  }

  if (!weightsPath.isEmpty() && m_classifier.loadWeights(weightsPath)) {
    m_loadedModelPath = weightsPath;
    appendLog(QStringLiteral("EagleEye AI Model: Loaded (%1).").arg(QFileInfo(weightsPath).fileName()));
    appendLog(QStringLiteral("EagleEye AI: Monitoring round counter ROI [1684, 29, 189, 130]"));
  } else {
    appendLog(QStringLiteral("EagleEye AI: Failed to load weights from %1")
                  .arg(weightsPath.isEmpty() ? QStringLiteral("candidate paths") : weightsPath));
  }

  QString roundsCsv;
  const QStringList candidateCsvs = {
      QCoreApplication::applicationDirPath() + QStringLiteral("/rounds.csv"),
      QCoreApplication::applicationDirPath() + QStringLiteral("/../rounds.csv"),
      QCoreApplication::applicationDirPath() + QStringLiteral("/../../rounds.csv"),
      QCoreApplication::applicationDirPath() + QStringLiteral("/../../../rounds.csv"),
      QStringLiteral("rounds.csv")};
  for (const QString &p : candidateCsvs) {
    if (QFile::exists(p)) {
      roundsCsv = QFileInfo(p).absoluteFilePath();
      break;
    }
  }
  if (!roundsCsv.isEmpty()) {
    m_lapTimeChart->loadFromCsv(roundsCsv);
    if (m_lapTimeChart->roundCount() > 0) {
      appendLog(QStringLiteral("LapTimeChart: Loaded %1 historical round record(s) from %2")
                    .arg(m_lapTimeChart->roundCount())
                    .arg(QFileInfo(roundsCsv).fileName()));
    }
  }

  m_videoFeed->initCamera(QStringLiteral("OBS Virtual Camera"));
  m_databaseMgr->startSession(
      QStringLiteral("LiveCamera"), QStringLiteral("OBS Virtual Camera"),
      m_loadedModelPath, m_videoFeed->roi(), QStringLiteral("Auto"));

  refreshSqliteVault();
  m_telemetryMgr->startMonitoring();
}

void MainWindow::appendLog(const QString &message) {
  QString timestamp = QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd hh:mm:ss"));
  QString line = QStringLiteral("%1 %2").arg(timestamp, message);
  if (m_eventLogView) {
    m_eventLogView->appendPlainText(line);
    if (m_databaseMgr && m_databaseMgr->isConnected() &&
        !message.startsWith(QStringLiteral("DB Check:")) &&
        !message.startsWith(QStringLiteral("SQLite Vault:"))) {
      QString cat = QStringLiteral("SYSTEM");
      if (message.startsWith(QStringLiteral("EagleEye")) ||
          message.startsWith(QStringLiteral("Round completed"))) {
        cat = QStringLiteral("AI");
      } else if (message.startsWith(QStringLiteral("GPU Telemetry"))) {
        cat = QStringLiteral("GPU");
      } else if (message.startsWith(QStringLiteral("DB ")) ||
                 message.contains(QStringLiteral("database"), Qt::CaseInsensitive)) {
        cat = QStringLiteral("DB");
      } else if (message.contains(QStringLiteral("Video"), Qt::CaseInsensitive) ||
                 message.contains(QStringLiteral("Camera"), Qt::CaseInsensitive) ||
                 message.startsWith(QStringLiteral("Run Analysis"))) {
        cat = QStringLiteral("VIDEO");
      }
      m_databaseMgr->logSystemEvent(cat, message);
    }
  }
}

void MainWindow::onRoundDetected(int roundNumber, const QString &roundStr, double durationSec) {
  appendLog(QStringLiteral("Round completed: %1 (Round %2) | Lap Time: %3 s")
                .arg(roundStr)
                .arg(roundNumber)
                .arg(QString::number(durationSec, 'f', 1)));

  m_lapTimeChart->addRound(roundNumber, durationSec);

  m_cumulativeRunSec += durationSec;
  DatabaseManager::RoundTelemetryRecord rec;
  rec.roundNumber = roundNumber;
  rec.roundLabel = roundStr;
  rec.durationSec = durationSec;
  rec.deltaPrevSec = (m_prevRoundDurationSec > 0.0) ? (durationSec - m_prevRoundDurationSec) : 0.0;
  rec.cumulativeRunSec = m_cumulativeRunSec;
  m_prevRoundDurationSec = durationSec;

  if (m_videoFeed) {
    rec.aiConfidence = m_videoFeed->lastConfidence();
    switch (m_videoFeed->digitMode()) {
      case DigitMode::OneDigit: rec.digitMode = QStringLiteral("OneDigit"); break;
      case DigitMode::TwoDigits: rec.digitMode = QStringLiteral("TwoDigits"); break;
      case DigitMode::ThreeDigits: rec.digitMode = QStringLiteral("ThreeDigits"); break;
      default: rec.digitMode = QStringLiteral("Auto"); break;
    }
    QRect r = m_videoFeed->roi();
    rec.roiX = r.x();
    rec.roiY = r.y();
    rec.roiW = r.width();
    rec.roiH = r.height();
    rec.feedMode = m_videoFeed->isLiveCameraMode()
                       ? QStringLiteral("LiveCamera")
                       : QStringLiteral("VideoFile");
    rec.sourceName = m_videoFeed->isLiveCameraMode()
                         ? QStringLiteral("OBS Virtual Camera")
                         : QFileInfo(m_videoFeed->currentVideoPath()).fileName();
    rec.videoPosMs = m_videoFeed->videoPosition();
    rec.playbackSpeed = m_videoFeed->playbackRate();
  }
  rec.gpuTempC = m_lastGpuStats.temperatureC;
  rec.gpuUtilPct = m_lastGpuStats.gpuUtilPercent;
  rec.vramUsedMb = m_lastGpuStats.memUsedMb;
  rec.timestamp = QDateTime::currentDateTime();

  m_databaseMgr->logRoundDetailed(rec);
  m_databaseMgr->saveRoundToCsv(roundNumber, durationSec, QStringLiteral("rounds.csv"));
  refreshSqliteVault();
}

void MainWindow::onLapProgressChanged(int currentRound, double elapsedSec) {
  if (m_lapTimeChart) m_lapTimeChart->setCurrentLapProgress(currentRound, elapsedSec);
  if (m_signalChart) m_signalChart->setCurrentLapProgress(currentRound, elapsedSec);
  if (m_wavepacketChart) m_wavepacketChart->setCurrentLapProgress(currentRound, elapsedSec);
}

void MainWindow::onGpuUpdated(const GpuStats &stats) {
  m_lastGpuStats = stats;
  double normTemp = (stats.temperatureC - 50.0) / 40.0;
  double normUtil = (stats.gpuUtilPercent - 50.0) / 50.0;
  m_signalChart->pushData(normUtil, normTemp);
  if (ui->signalBadge && stats.temperatureC > 0) {
    ui->signalBadge->setText(QStringLiteral("GPU: %1°C | %2%")
                                 .arg(stats.temperatureC)
                                 .arg(stats.gpuUtilPercent));
  }

  static int logThrottle = 0;
  if (++logThrottle % 5 == 0) {
    if (m_databaseMgr && m_databaseMgr->isConnected()) {
      m_databaseMgr->logGpuSnapshot(
          stats.name, stats.temperatureC, stats.fanSpeedPercent,
          stats.gpuUtilPercent, stats.memUsedMb, stats.memTotalMb,
          m_videoFeed ? m_videoFeed->currentRound() : 0,
          m_videoFeed ? m_videoFeed->cameraFps() : 0,
          m_internalIpEdit ? m_internalIpEdit->text() : QString(),
          m_externalIpEdit ? m_externalIpEdit->text() : QString());
    }
    appendLog(QStringLiteral("GPU Telemetry: %1 | Temp: %2°C | Fan: %3% | Util: %4% | VRAM: %5 / %6 MB")
                  .arg(stats.name)
                  .arg(stats.temperatureC)
                  .arg(stats.fanSpeedPercent)
                  .arg(stats.gpuUtilPercent)
                  .arg(stats.memUsedMb)
                  .arg(stats.memTotalMb));
  }
}

void MainWindow::onIpUpdated(const QString &intIp, const QString &extIp) {
  if (m_internalIpEdit) m_internalIpEdit->setText(intIp);
  if (m_externalIpEdit) m_externalIpEdit->setText(extIp.isEmpty() ? QStringLiteral("Offline") : extIp);
  if (m_statusLabel) {
    m_statusLabel->setText(extIp.isEmpty() ? QStringLiteral("● LAN ONLY") : QStringLiteral("● ONLINE"));
  }
}

void MainWindow::onOpenVideoClicked() {
  QString defaultDir = QDir::homePath() + QStringLiteral("/Videos");
  if (!QDir(defaultDir).exists()) {
    defaultDir = QDir::currentPath();
  }

  QString filePath = QFileDialog::getOpenFileName(
      this, tr("Open Pre-Recorded Gameplay Video"), defaultDir,
      tr("Video Files (*.mp4 *.mkv *.avi *.mov *.webm);;All Files (*.*)"));

  if (!filePath.isEmpty()) {
    m_lapTimeChart->clearData();
    if (m_signalChart) m_signalChart->clearData();
    if (m_wavepacketChart) m_wavepacketChart->clearData();
    if (m_videoFeed->openVideoFile(filePath)) {
      m_prevRoundDurationSec = 0.0;
      m_cumulativeRunSec = 0.0;
      m_databaseMgr->startSession(
          QStringLiteral("VideoFile"), filePath, m_loadedModelPath, m_videoFeed->roi(),
          m_digitModeCombo ? m_digitModeCombo->currentText() : QStringLiteral("Auto"));
      m_videoFeed->play();
      refreshSqliteVault();
      appendLog(QStringLiteral("Run Analysis Started: Loaded gameplay file %1").arg(filePath));
    }
  }
}

void MainWindow::onLoadTestGameplayClicked() {
  const QStringList candidateFiles = {
      QDir::homePath() + QStringLiteral("/Videos/pre-recorded-gameplay_2026-09-05 _1.mp4"),
      QDir::homePath() + QStringLiteral("/Videos/pre-recorded-gameplay.mp4"),
      QDir::homePath() + QStringLiteral("/Videos/2026-09-05 06-40-47.remuxed_1.mp4"),
      QStringLiteral("pre-recorded-gameplay_2026-09-05 _1.mp4"),
      QStringLiteral("pre-recorded-gameplay.mp4")};
  QString testFile;
  for (const QString &cand : candidateFiles) {
    if (QFile::exists(cand)) {
      testFile = cand;
      break;
    }
  }

  if (testFile.isEmpty()) {
    QMessageBox::warning(this, tr("Test Video Not Found"),
                         tr("Could not find a test video in ~/Videos/.\n\nPlease select a video file."));
    onOpenVideoClicked();
    return;
  }

  m_lapTimeChart->clearData();
  if (m_signalChart) m_signalChart->clearData();
  if (m_wavepacketChart) m_wavepacketChart->clearData();
  if (m_videoFeed->openVideoFile(testFile)) {
    m_prevRoundDurationSec = 0.0;
    m_cumulativeRunSec = 0.0;
    m_databaseMgr->startSession(
        QStringLiteral("VideoFile"), testFile, m_loadedModelPath, m_videoFeed->roi(),
        m_digitModeCombo ? m_digitModeCombo->currentText() : QStringLiteral("Auto"));
    m_videoFeed->play();
    refreshSqliteVault();
    appendLog(QStringLiteral("Run Analysis Started: Loaded test gameplay %1").arg(testFile));
  }
}

void MainWindow::onPlayVideoClicked() {
  if (!m_videoFeed->isVideoFileLoaded()) {
    onOpenVideoClicked();
    return;
  }
  m_videoFeed->play();
}

void MainWindow::onPauseVideoClicked() { m_videoFeed->pause(); }
void MainWindow::onStopVideoClicked() { m_videoFeed->stop(); }

void MainWindow::onLiveCameraClicked() {
  appendLog(QStringLiteral("Switching video feed back to OBS Virtual Camera (Live stream)..."));
  m_videoFeed->switchToLiveCamera();
  m_prevRoundDurationSec = 0.0;
  m_cumulativeRunSec = 0.0;
  m_databaseMgr->startSession(
      QStringLiteral("LiveCamera"), QStringLiteral("OBS Virtual Camera"),
      m_loadedModelPath, m_videoFeed->roi(),
      m_digitModeCombo ? m_digitModeCombo->currentText() : QStringLiteral("Auto"));
  refreshSqliteVault();
}

void MainWindow::onSpeedChanged(int index) {
  qreal rate = 1.0;
  switch (index) {
    case 1: rate = 1.5; break;
    case 2: rate = 2.0; break;
    case 3: rate = 4.0; break;
    default: rate = 1.0; break;
  }
  m_videoFeed->setPlaybackRate(rate);
}

void MainWindow::onSliderSeek(int pos) { m_videoFeed->seek(pos); }

void MainWindow::onVideoPositionChanged(qint64 posMs, qint64 durMs) {
  if (!m_userIsSeeking && m_timeSlider) {
    m_timeSlider->blockSignals(true);
    m_timeSlider->setValue(static_cast<int>(posMs));
    m_timeSlider->blockSignals(false);
  }

  if (m_timeLabel) {
    int curSec = static_cast<int>(posMs / 1000);
    int totSec = static_cast<int>(durMs / 1000);
    m_timeLabel->setText(
        QString::asprintf("%02d:%02d / %02d:%02d", curSec / 60, curSec % 60, totSec / 60, totSec % 60));
  }

  if (m_videoFeed) {
    int curRound = m_videoFeed->currentRound();
    if (curRound > 0) {
      double elap = m_videoFeed->currentLapElapsedSec();
      if (m_lapTimeChart) m_lapTimeChart->setCurrentLapProgress(curRound, elap);
      if (m_signalChart) m_signalChart->setCurrentLapProgress(curRound, elap);
      if (m_wavepacketChart) m_wavepacketChart->setCurrentLapProgress(curRound, elap);
    }
  }
}

void MainWindow::onVideoDurationChanged(qint64 durMs) {
  if (m_timeSlider) {
    m_timeSlider->setRange(0, static_cast<int>(durMs));
  }
}

void MainWindow::onPlaybackStateChanged(bool isPlaying) { Q_UNUSED(isPlaying); }

void MainWindow::onFeedModeChanged(bool isLiveCamera) {
  if (m_timeSlider) m_timeSlider->setEnabled(!isLiveCamera);
  if (m_speedCombo) m_speedCombo->setEnabled(!isLiveCamera);
  if (m_timeLabel) {
    m_timeLabel->setText(isLiveCamera ? QStringLiteral("LIVE FEED") : QStringLiteral("00:00 / 00:00"));
  }
  updateLiveFeedButtonState(isLiveCamera ? (m_videoFeed ? m_videoFeed->isStreamingActive() : true) : true);
}

void MainWindow::updateLiveFeedButtonState(bool streamingActive) {
  if (m_btnLiveFeed) {
    m_btnLiveFeed->setChecked(streamingActive);
    m_btnLiveFeed->setText(streamingActive ? QStringLiteral("Stream: ON")
                                           : QStringLiteral("Stream: OFF"));
  }
  if (m_btnVideoToggle) {
    m_btnVideoToggle->setChecked(streamingActive);
    m_btnVideoToggle->setText(streamingActive ? QStringLiteral("STREAM ON")
                                              : QStringLiteral("STREAM PAUSED"));
  }
}

void MainWindow::refreshSqliteVault() {
  if (!m_databaseMgr || !ui->dbVaultTable) return;

  const bool connected = m_databaseMgr->isConnected();
  if (ui->btnDbConnToggle) {
    ui->btnDbConnToggle->setText(connected ? QStringLiteral("Disconnect") : QStringLiteral("Reconnect"));
  }

  if (!connected) {
    ui->kpiPeakRound->setText(QStringLiteral("DB: OFFLINE"));
    ui->kpiBestLap->setText(QStringLiteral("BEST: --"));
    ui->kpiTotalRuns->setText(QStringLiteral("DISCONNECTED"));
    ui->kpiAiConf->setText(QStringLiteral("AI: --"));
    ui->lblVaultFooter->setText(QStringLiteral("SQLite Disconnected • Click Reconnect"));
    ui->dbVaultTable->setRowCount(0);
    return;
  }

  const auto stats = m_databaseMgr->queryVaultStats();
  ui->kpiPeakRound->setText(stats.highestRound > 0
                                ? QStringLiteral("PEAK: R%1").arg(stats.highestRound)
                                : QStringLiteral("PEAK: --"));

  if (stats.fastestNormalSec > 0.0) {
    ui->kpiBestLap->setText(QStringLiteral("NORM PB: %1s").arg(stats.fastestNormalSec, 0, 'f', 1));
  } else if (stats.fastestSpecialSec > 0.0) {
    ui->kpiBestLap->setText(QStringLiteral("SPEC PB: %1s").arg(stats.fastestSpecialSec, 0, 'f', 1));
  } else {
    ui->kpiBestLap->setText(QStringLiteral("BEST: --"));
  }

  ui->kpiTotalRuns->setText(QStringLiteral("%1 RNDS • %2 RUNS")
                                .arg(stats.totalRounds)
                                .arg(stats.totalSessions));
  ui->kpiAiConf->setText(stats.avgAiConfidence > 0.0
                             ? QStringLiteral("AI: %1%").arg(stats.avgAiConfidence * 100.0, 0, 'f', 1)
                             : QStringLiteral("AI: STANDBY"));

  const qint64 sizeKb = std::max<qint64>(1, stats.dbSizeBytes / 1024);
  ui->lblVaultFooter->setText(
      QStringLiteral("%1 • %2 KB • Session #%3 • %4 Break(s)")
          .arg(QFileInfo(m_databaseMgr->databaseFilePath()).fileName())
          .arg(sizeKb)
          .arg(m_databaseMgr->currentSessionId())
          .arg(stats.totalCheckpoints));

  const QString mode = ui->dbFilterCombo
                           ? ui->dbFilterCombo->currentData().toString()
                           : QStringLiteral("recent");

  auto makeCell = [](const QString &txt, const QColor &fg, Qt::Alignment align = Qt::AlignCenter, int userId = 0) {
    auto *it = new QTableWidgetItem(txt);
    it->setForeground(fg);
    it->setTextAlignment(align);
    if (userId > 0) it->setData(Qt::UserRole, userId);
    return it;
  };

  ui->dbVaultTable->clear();

  if (mode == QStringLiteral("sessions")) {
    const auto sessions = m_databaseMgr->querySessions(80);
    ui->dbVaultTable->setColumnCount(6);
    ui->dbVaultTable->setHorizontalHeaderLabels({
        QStringLiteral("Run"), QStringLiteral("Mode"), QStringLiteral("Peak"),
        QStringLiteral("Rnds"), QStringLiteral("Avg Lap"), QStringLiteral("Source / Started")});
    ui->dbVaultTable->setRowCount(sessions.size());

    for (int r = 0; r < sessions.size(); ++r) {
      const auto &s = sessions[r];
      bool hasData = (s.roundsCompleted > 0);
      QColor accent = hasData ? QColor(74, 222, 128) : QColor(140, 158, 146);
      QString shortSrc = s.sourcePath.isEmpty()
                             ? s.startedAt.mid(5, 11)
                             : QStringLiteral("%1 (%2)")
                                   .arg(QFileInfo(s.sourcePath).fileName(), s.startedAt.mid(5, 11));

      ui->dbVaultTable->setItem(r, 0, makeCell(QStringLiteral("#%1").arg(s.id), QColor(251, 191, 36), Qt::AlignCenter, s.id));
      ui->dbVaultTable->setItem(r, 1, makeCell(s.feedMode == QStringLiteral("VideoFile") ? QStringLiteral("VIDEO") : QStringLiteral("LIVE"), QColor(216, 226, 220)));
      ui->dbVaultTable->setItem(r, 2, makeCell(s.highestRound > 0 ? QStringLiteral("R%1").arg(s.highestRound) : QStringLiteral("--"), accent));
      ui->dbVaultTable->setItem(r, 3, makeCell(QString::number(s.roundsCompleted), accent));
      ui->dbVaultTable->setItem(r, 4, makeCell(s.avgDurationSec > 0.0 ? QStringLiteral("%1s").arg(s.avgDurationSec, 0, 'f', 1) : QStringLiteral("--"), QColor(229, 160, 13)));
      ui->dbVaultTable->setItem(r, 5, makeCell(shortSrc, QColor(156, 176, 162), Qt::AlignLeft | Qt::AlignVCenter, s.id));
    }
    ui->dbVaultTable->resizeColumnsToContents();
    return;
  }

  if (mode == QStringLiteral("checkpoints")) {
    const auto cps = m_databaseMgr->queryCheckpoints(80);
    ui->dbVaultTable->setColumnCount(6);
    ui->dbVaultTable->setHorizontalHeaderLabels({
        QStringLiteral("Rnd"), QStringLiteral("Target ETA"), QStringLiteral("Essence"),
        QStringLiteral("Mag"), QStringLiteral("Time"), QStringLiteral("Stint Note")});
    ui->dbVaultTable->setRowCount(cps.size());

    for (int r = 0; r < cps.size(); ++r) {
      const auto &c = cps[r];
      QString etaTxt = QStringLiteral("R%1: %2")
                           .arg(c.targetRound)
                           .arg(SignalChart::formatDurationCompact(c.etaSec));
      QString essTxt = (c.essence >= 0) ? QLocale::c().toString(c.essence) : QStringLiteral("--");
      QString magTxt = (c.lmgAmmo >= 0) ? QString::number(c.lmgAmmo) : QStringLiteral("--");

      ui->dbVaultTable->setItem(r, 0, makeCell(QStringLiteral("R%1").arg(c.roundNumber), QColor(251, 191, 36)));
      ui->dbVaultTable->setItem(r, 1, makeCell(etaTxt, QColor(74, 222, 128)));
      ui->dbVaultTable->setItem(r, 2, makeCell(essTxt, QColor(229, 160, 13)));
      ui->dbVaultTable->setItem(r, 3, makeCell(magTxt, QColor(216, 226, 220)));
      ui->dbVaultTable->setItem(r, 4, makeCell(c.timestamp.mid(5, 11), QColor(140, 158, 146)));
      ui->dbVaultTable->setItem(r, 5, makeCell(c.note, QColor(228, 235, 230), Qt::AlignLeft | Qt::AlignVCenter));
    }
    ui->dbVaultTable->resizeColumnsToContents();
    return;
  }

  const auto rounds = m_databaseMgr->queryVaultRounds(mode, -1, 150);
  ui->dbVaultTable->setColumnCount(6);
  ui->dbVaultTable->setHorizontalHeaderLabels({
      QStringLiteral("Rnd"), QStringLiteral("Lap (s)"), QStringLiteral("Δ Pace"),
      QStringLiteral("Wave"), QStringLiteral("AI %"), QStringLiteral("Recorded")});
  ui->dbVaultTable->setRowCount(rounds.size());

  for (int r = 0; r < rounds.size(); ++r) {
    const auto &e = rounds[r];
    bool isSpecial = (e.durationSec >= 10.0 && e.durationSec <= 75.0);
    QString deltaStr = (std::abs(e.deltaPrevSec) > 0.05)
                           ? QString::asprintf("%+.1fs", e.deltaPrevSec)
                           : QStringLiteral("--");
    QColor deltaCol = (e.deltaPrevSec < -0.5) ? QColor(74, 222, 128)
                    : (e.deltaPrevSec > 2.0)  ? QColor(251, 191, 36)
                                              : QColor(156, 176, 162);

    ui->dbVaultTable->setItem(r, 0, makeCell(QStringLiteral("R%1").arg(e.roundNumber), QColor(251, 191, 36), Qt::AlignCenter, e.sessionId));
    ui->dbVaultTable->setItem(r, 1, makeCell(QStringLiteral("%1s").arg(e.durationSec, 0, 'f', 1), QColor(235, 242, 237)));
    ui->dbVaultTable->setItem(r, 2, makeCell(deltaStr, deltaCol));
    ui->dbVaultTable->setItem(r, 3, makeCell(isSpecial ? QStringLiteral("RAD-HOUND") : QStringLiteral("NORMAL"),
                                             isSpecial ? QColor(244, 63, 94) : QColor(74, 222, 128)));
    ui->dbVaultTable->setItem(r, 4, makeCell(e.aiConfidence > 0.0 ? QStringLiteral("%1%").arg(e.aiConfidence * 100.0, 0, 'f', 1) : QStringLiteral("--"),
                                             QColor(163, 230, 53)));
    ui->dbVaultTable->setItem(r, 5, makeCell(e.timestamp.mid(5, 14).replace('T', ' '), QColor(140, 158, 146), Qt::AlignLeft | Qt::AlignVCenter, e.sessionId));
  }
  ui->dbVaultTable->resizeColumnsToContents();
}

void MainWindow::onLogBreakCheckpointClicked() {
  if (!m_databaseMgr || !m_databaseMgr->isConnected()) {
    QMessageBox::warning(this, tr("Database Disconnected"),
                         tr("Reconnect the local SQLite database before logging a stint checkpoint."));
    return;
  }

  int curRnd = (m_videoFeed && m_videoFeed->currentRound() > 0)
                   ? m_videoFeed->currentRound()
                   : (m_signalChart ? m_signalChart->currentOrLastRound() : 112);
  int essence = m_videoFeed ? m_videoFeed->lastEssenceValue() : -1;
  int magAmmo = m_videoFeed ? m_videoFeed->lastMagazineAmmo() : -1;
  int targetRnd = m_signalChart ? m_signalChart->targetRound() : 1000;
  double etaSec = m_signalChart ? m_signalChart->expectedEtaToTargetSec() : 0.0;

  bool ok = false;
  QString note = QInputDialog::getText(
      this, tr("Log CoffeeBreak Stint Checkpoint"),
      tr("Save Round %1 checkpoint to SQLite Vault (Note):").arg(curRnd),
      QLineEdit::Normal, QStringLiteral("Coffee break / Save & Quit ready"), &ok);
  if (!ok) return;

  if (m_databaseMgr->saveCheckpoint(curRnd, essence, magAmmo, targetRnd, etaSec,
                                    m_lastGpuStats.temperatureC, note)) {
    if (ui->dbFilterCombo) {
      int cpIdx = ui->dbFilterCombo->findData(QStringLiteral("checkpoints"));
      if (cpIdx >= 0) ui->dbFilterCombo->setCurrentIndex(cpIdx);
    }
    refreshSqliteVault();
  }
}

void MainWindow::replaySessionToCharts(int sessionId) {
  if (!m_databaseMgr || !m_lapTimeChart) return;

  auto records = (sessionId > 0)
                     ? m_databaseMgr->loadRoundRecordsForSession(sessionId)
                     : m_databaseMgr->loadRoundRecords();
  if (records.isEmpty()) {
    appendLog(QStringLiteral("SQLite Vault: No recorded rounds found for requested selection."));
    return;
  }

  m_lapTimeChart->clearData();
  if (m_signalChart) m_signalChart->clearData();
  for (const auto &r : records) {
    m_lapTimeChart->addRound(r.roundNumber, r.durationSec, r.timestamp);
  }
  m_lapTimeChart->update();
  appendLog(QStringLiteral("SQLite Vault: Replayed %1 round(s)%2 into LapTime & High-Round ETA charts.")
                .arg(records.size())
                .arg(sessionId > 0 ? QStringLiteral(" from Session #%1").arg(sessionId) : QString()));
}

void MainWindow::onPlotDataClicked() {
  int selectedSessionId = -1;
  if (ui->dbVaultTable && ui->dbVaultTable->currentRow() >= 0) {
    if (auto *item = ui->dbVaultTable->item(ui->dbVaultTable->currentRow(), 0)) {
      int uid = item->data(Qt::UserRole).toInt();
      if (uid > 0) selectedSessionId = uid;
    }
  }
  replaySessionToCharts(selectedSessionId);
}

void MainWindow::onVaultRowDoubleClicked(int row, int) {
  if (!ui->dbVaultTable || row < 0) return;
  if (auto *item = ui->dbVaultTable->item(row, 0)) {
    int sid = item->data(Qt::UserRole).toInt();
    if (sid > 0) {
      replaySessionToCharts(sid);
    }
  }
}

void MainWindow::onExportCsvClicked() {
  if (!m_databaseMgr || !m_databaseMgr->isConnected()) return;

  QString defaultPath = QDir::homePath() + QStringLiteral("/coffeebreak_rounds_export.csv");
  QString outPath = QFileDialog::getSaveFileName(
      this, tr("Export SQLite Telemetry to CSV"), defaultPath,
      tr("CSV Files (*.csv);;All Files (*.*)"));
  if (outPath.isEmpty()) return;

  if (m_databaseMgr->exportRoundsToCsv(outPath)) {
    appendLog(QStringLiteral("SQLite Vault: Exported telemetry ledger to %1").arg(outPath));
    QMessageBox::information(this, tr("Export Complete"),
                             tr("SQLite telemetry exported to:\n%1").arg(outPath));
  } else {
    QMessageBox::warning(this, tr("Export Failed"),
                         tr("Could not write CSV file to:\n%1").arg(outPath));
  }
}

void MainWindow::onOptimizeDbClicked() {
  if (!m_databaseMgr || !m_databaseMgr->isConnected()) return;
  m_databaseMgr->optimizeDatabase();
  refreshSqliteVault();
}

void MainWindow::onDbConnToggleClicked() {
  if (!m_databaseMgr) return;
  if (m_databaseMgr->isConnected()) {
    m_databaseMgr->disconnectDatabase();
  } else {
    if (!m_databaseMgr->openExistingDatabase()) {
      m_databaseMgr->initLocalDatabase();
    }
  }
  refreshSqliteVault();
}

void MainWindow::onTestPgDriverClicked() {
  bool hasPsql = QSqlDatabase::isDriverAvailable(QStringLiteral("QPSQL"));
  QString msg = hasPsql
                    ? QStringLiteral("PostgreSQL Module: Qt QPSQL driver is installed and ready for future cloud sync integration.")
                    : QStringLiteral("PostgreSQL Module: Standby mode (install libqt6sql6-psql / QPSQL plugin when enabling remote sync).");
  appendLog(msg);
  QMessageBox::information(this, tr("PostgreSQL Future Expansion"), msg);
}

void MainWindow::onClearLogClicked() {
  if (m_eventLogView) {
    m_eventLogView->clear();
  }
}

void MainWindow::onExitClicked() { QApplication::quit(); }

void MainWindow::onHelpDeskClicked() {
  appendLog(QStringLiteral("Opening CoffeeBreak GitHub Repository..."));
  QDesktopServices::openUrl(QUrl(QStringLiteral("https://github.com/rolandihasz/CB26c_pub")));
}

void MainWindow::onMyAccountClicked() {
  QString summary = m_databaseMgr ? m_databaseMgr->databaseSummary()
                                  : QStringLiteral("Database unavailable");
  QMessageBox::information(this, tr("CoffeeBreak Account & Vault Summary"), summary);
}

void MainWindow::onLiveFeedClicked() {
  bool active = m_videoFeed ? m_videoFeed->isStreamingActive() : true;
  bool newActive = !active;
  if (m_videoFeed) {
    m_videoFeed->setStreamingActive(newActive);
  }
  updateLiveFeedButtonState(newActive);
  appendLog(QStringLiteral("Live Video Stream: %1")
                .arg(newActive ? QStringLiteral("ON (Active Streaming)")
                               : QStringLiteral("OFF (Standby Mode)")));
}
