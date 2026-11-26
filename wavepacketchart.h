#ifndef WAVEPACKETCHART_H
#define WAVEPACKETCHART_H

#include <QWidget>
#include <QTimer>
#include <QElapsedTimer>
#include <QMouseEvent>
#ifdef QT_MULTIMEDIA_LIB
#include <QMediaPlayer>
#include <QAudioOutput>
#endif
#include <deque>

struct CombatScopeSample {
    double timeSec = 0.0;
    double killIntensity = 0.0;
    double ammoAndFogSig = 0.0;
    double acousticStinger = 0.0;
    bool medalBurst = false;
    bool inKazimirWindow = false;
};

class WavepacketChart : public QWidget {
    Q_OBJECT

public:
    enum class AlertMode {
        AllRoundsBeepAndSpecialVoice = 0,
        SpecialOnlyBeepAndVoice = 1,
        Muted = 2
    };

    explicit WavepacketChart(QWidget *parent = nullptr);
    ~WavepacketChart() override;

    // Round & Tactical Radar API
    void onNewRoundStarted(int newRoundNumber);
    void onRoundCompleted(int roundNumber, double durationSec, bool isSpecial);
    void setCurrentLapProgress(int activeRound, double elapsedSec);
    void setCombatTelemetry(double killBurstIntensity, double ammoActivity,
                            double specialSignature, bool medalBurst);
    void setPhase2AudioAndHudTelemetry(double acousticRms, double acousticSubBass,
                                       double acousticSpecialProb,
                                       int magazineAmmo, int essenceValue);
    void clearData();

    // Kazimir 12-second Pre-Spawn Countdown & Audio Alerts
    void triggerKazimirCountdown(int forRound = 0, bool playAudio = true);
    void triggerNormalRoundBeep(int forRound = 0);

    AlertMode alertMode() const { return m_alertMode; }
    void setAlertMode(AlertMode mode);
    void cycleAlertMode();
    QString alertModeLabel() const;

    int lastSpecialRound() const { return m_lastSpecialRound; }
    int roundsSinceSpecial() const { return m_roundsSinceSpecial; }
    bool isKazimirCountdownActive() const { return m_kazimirRemainingSec > 0.0; }
    double kazimirRemainingSec() const { return m_kazimirRemainingSec; }

signals:
    void specialRoundTaggedManually(int roundNumber);
    void alertModeChanged(AlertMode mode, const QString &label);
    void tacticalAlertTriggered(const QString &logMessage);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;

private slots:
    void onTick();

private:
    void ensureSynthesizedAlertWavs();
    void playAlertSound(bool isSpecialAlert, int roundNum);
    void loadSettings();
    void saveSettings();

    QTimer m_timer;
    QElapsedTimer m_elapsedTimer;
    QElapsedTimer m_sessionTimer;
    qint64 m_lastTickMs = 0;
    double m_phase = 0.0;

    AlertMode m_alertMode = AlertMode::AllRoundsBeepAndSpecialVoice;

#ifdef QT_MULTIMEDIA_LIB
    QMediaPlayer *m_alertPlayer = nullptr;
    QAudioOutput *m_alertAudio = nullptr;
#endif
    QString m_bipWavPath;
    QString m_specialWavPath;

    // Special Round & Cadence state
    int m_activeRound = 0;
    double m_currentLapElapsedSec = 0.0;
    int m_lastSpecialRound = 0;
    int m_roundsSinceSpecial = 0;
    int m_completedRoundsCount = 0;
    bool m_currentRoundIsSpecial = false;
    bool m_autoTriggeredThisRound = false;

    // 12-Second Kazimir Pre-Spawn Delay Countdown
    double m_kazimirRemainingSec = 0.0;
    double m_kazimirTotalSec = 12.0;

    // Live Combat & HUD Telemetry Scope Buffer
    std::deque<CombatScopeSample> m_scopeBuffer;
    double m_scopeWindowSec = 16.0;
    double m_latestKillIntensity = 0.0;
    double m_latestAmmoActivity = 0.0;
    double m_latestSpecialSig = 0.0;
    bool m_latestMedalBurst = false;
    int m_medalBurstCount = 0;
    double m_combatDutyCyclePct = 0.0;

    // Phase 2: Real-Time Acoustic Stinger & HUD Ammo/Essence state
    double m_latestAcousticRms = 0.0;
    double m_latestAcousticSubBass = 0.0;
    double m_latestAcousticSpecialProb = 0.0;
    int m_latestMagazineAmmo = -1;
    int m_latestEssenceValue = -1;

    // Pace drift for Fatigue / Sleep-Guard warning
    double m_firstNormalsAvg = 0.0;
    double m_recentNormalsAvg = 0.0;

    // On-canvas interactive tactical pill buttons
    QRect m_pillTestKazimirRect;
    QRect m_pillTagSpecialRect;
    QRect m_pillAlertModeRect;
};

#endif // WAVEPACKETCHART_H
