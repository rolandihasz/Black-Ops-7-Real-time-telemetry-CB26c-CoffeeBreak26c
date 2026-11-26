#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QComboBox>
#include <QLabel>
#include <QLineEdit>
#include <QMainWindow>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSlider>
#include <QTableWidget>

#include "databasemanager.h"
#include "eagleeye_classifier.h"
#include "laptimechart.h"
#include "signalchart.h"
#include "telemetrymanager.h"
#include "videofeedwidget.h"
#include "wavepacketchart.h"

QT_BEGIN_NAMESPACE
namespace Ui {
class MainWindow;
}
QT_END_NAMESPACE

class MainWindow : public QMainWindow {
  Q_OBJECT

public:
  explicit MainWindow(QWidget *parent = nullptr);
  ~MainWindow() override;

private slots:
  void appendLog(const QString &message);
  void onRoundDetected(int roundNumber, const QString &roundStr, double durationSec);
  void onLapProgressChanged(int currentRound, double elapsedSec);
  void onGpuUpdated(const GpuStats &stats);
  void onIpUpdated(const QString &intIp, const QString &extIp);

  void onOpenVideoClicked();
  void onPlayVideoClicked();
  void onPauseVideoClicked();
  void onStopVideoClicked();
  void onLiveCameraClicked();
  void onSpeedChanged(int index);
  void onSliderSeek(int pos);
  void onVideoPositionChanged(qint64 posMs, qint64 durMs);
  void onVideoDurationChanged(qint64 durMs);
  void onPlaybackStateChanged(bool isPlaying);
  void onFeedModeChanged(bool isLiveCamera);
  void onLoadTestGameplayClicked();

  void refreshSqliteVault();
  void onLogBreakCheckpointClicked();
  void onPlotDataClicked();
  void onExportCsvClicked();
  void onOptimizeDbClicked();
  void onDbConnToggleClicked();
  void onVaultRowDoubleClicked(int row, int column);
  void onTestPgDriverClicked();

  void onClearLogClicked();
  void onExitClicked();
  void onHelpDeskClicked();
  void onMyAccountClicked();
  void onLiveFeedClicked();

private:
  void setupUiCustom();
  void setupConnections();
  void initializeSystem();
  void updateLiveFeedButtonState(bool streamingActive);
  void replaySessionToCharts(int sessionId);

  Ui::MainWindow *ui;

  EagleEyeClassifier m_classifier;
  VideoFeedWidget *m_videoFeed = nullptr;
  SignalChart *m_signalChart = nullptr;
  WavepacketChart *m_wavepacketChart = nullptr;
  LapTimeChart *m_lapTimeChart = nullptr;

  TelemetryManager *m_telemetryMgr = nullptr;
  DatabaseManager *m_databaseMgr = nullptr;

  QSlider *m_timeSlider = nullptr;
  QLabel *m_timeLabel = nullptr;
  QComboBox *m_speedCombo = nullptr;
  QPushButton *m_quickTestBtn = nullptr;
  bool m_userIsSeeking = false;

  QPlainTextEdit *m_eventLogView = nullptr;
  QLineEdit *m_internalIpEdit = nullptr;
  QLineEdit *m_externalIpEdit = nullptr;
  QLabel *m_statusLabel = nullptr;
  QPushButton *m_btnLiveFeed = nullptr;
  QPushButton *m_btnVideoToggle = nullptr;
  QComboBox *m_digitModeCombo = nullptr;
  QComboBox *m_targetRoundCombo = nullptr;
  QPushButton *m_btnKazimirAlert = nullptr;

  QString m_loadedModelPath;
  GpuStats m_lastGpuStats;
  double m_prevRoundDurationSec = 0.0;
  double m_cumulativeRunSec = 0.0;
};

#endif // MAINWINDOW_H
