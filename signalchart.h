#ifndef SIGNALCHART_H
#define SIGNALCHART_H

#include <QWidget>
#include <QTimer>
#include <QElapsedTimer>
#include <QDateTime>
#include <QMouseEvent>
#include <deque>
#include <vector>
#include <set>

struct SignalPoint {
    double timeSec;
    double valGreen;
    double valRed;
};

struct EtaRoundEntry {
    int roundNumber = 0;
    double durationSec = 0.0;
    bool isSpecial = false;
    bool isPartialStart = false;
    int estimatedKills = 0;
    QDateTime timestamp;
};

class SignalChart : public QWidget {
    Q_OBJECT

public:
    explicit SignalChart(QWidget *parent = nullptr);
    ~SignalChart() override;

    void startStreaming();
    void stopStreaming();
    void pushData(double valGreen, double valRed);

    void addRound(int roundNumber, double durationSec, bool forceSpecial = false);
    void setCurrentLapProgress(int activeRound, double elapsedSec);
    void clearData();

    void setTargetRound(int targetRound);
    int targetRound() const { return m_targetRound; }

    void setSpawnCapPerNormalRound(int cap);
    int spawnCapPerNormalRound() const { return m_spawnCapNormal; }

    void markRoundAsSpecial(int roundNumber);
    bool isRoundSpecial(int roundNumber) const;

    void setCombatTelemetry(double killBurstIntensity, double ammoActivity,
                            double specialSignature, bool medalBurst);
    void setPhase2HudTelemetry(int essenceValue, int magazineAmmo,
                               double acousticSpecialProb);
    int essenceVerifiedKills() const { return m_essenceVerifiedKills; }
    int currentEssence() const { return m_currentEssence; }
    int craftingPurchasesCount() const { return m_craftingPurchasesCount; }

    // Computed telemetry getters
    int currentOrLastRound() const;
    double normalRoundAvgSec() const;
    double normalRoundEwmaSec() const;
    double specialRoundAvgSec() const;
    double specialCadenceRounds() const;
    double expectedEtaToTargetSec() const;
    double currentPaceEtaToTargetSec() const;
    double conservativeEtaToTargetSec() const;
    double etaForAdditionalRoundsSec(int deltaRounds) const;
    int projectedRoundInHours(double hours) const;
    int totalSessionKills() const;
    int activeRoundEstimatedKills() const;
    int activeRoundTargetCap() const;

    static QString formatDurationCompact(double totalSec);
    static QString formatDurationClock(double totalSec);

signals:
    void statsUpdated(int fps, int totalPoints);
    void targetRoundChanged(int newTarget);
    void roundClassified(int roundNumber, double durationSec, bool isSpecial, int estKills);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;

private slots:
    void onTick();

private:
    void recalculateMetrics();
    bool classifyIsSpecial(int roundNumber, double durationSec, bool forceSpecial) const;
    int estimateRoundKills(int roundNumber, double durationSec, bool isSpecial) const;
    void loadSettings();
    void saveSettings();

    QTimer m_timer;
    QElapsedTimer m_elapsedTimer;
    std::deque<SignalPoint> m_buffer;

    std::vector<EtaRoundEntry> m_rounds;
    std::set<int> m_manualSpecialRounds;

    int m_activeRound = 0;
    double m_currentLapElapsedSec = 0.0;
    bool m_activeIsSpecial = false;

    int m_targetRound = 1000;
    int m_spawnCapNormal = 1200;

    // Computed bimodal statistics
    double m_normalAvgSec = 130.7;
    double m_normalEwmaSec = 130.7;
    double m_recentNormalAvgSec = 130.7;
    double m_specialAvgSec = 61.0;
    double m_specialCadence = 6.5; // 1 special per ~6.5 rounds
    double m_ttkDriftPerRoundSec = 0.04;
    int m_normalCount = 0;
    int m_specialCount = 0;
    int m_completedSessionKills = 0;

    // Live HUD combat telemetry from VideoFeedWidget
    double m_liveKillIntensity = 0.0;
    double m_liveAmmoActivity = 0.0;
    double m_liveSpecialSig = 0.0;
    bool m_liveMedalBurst = false;
    int m_detectedKillBurstsThisRound = 0;
    qint64 m_lastBurstMs = 0;

    // Phase 2: Essence-Delta Kill Counter & Magazine Ammo Telemetry
    int m_currentEssence = -1;
    int m_prevValidEssence = -1;
    int m_essenceVerifiedKills = 0;
    double m_essenceKillAccumulator = 0.0;
    int m_craftingPurchasesCount = 0;
    int m_currentMagazineAmmo = -1;
    double m_acousticSpecialProb = 0.0;

    // Legacy GPU normalized values
    double m_lastGpuUtilNorm = 0.0;
    double m_lastGpuTempNorm = 0.0;

    int m_frameCount = 0;
    int m_lastFps = 30;
    qint64 m_lastFpsTime = 0;
    double m_windowDuration = 8.0;
    int m_pulseStep = 0;

    // Interactive on-canvas target preset pill hit boxes
    struct TargetPill {
        QRect rect;
        int value; // >0 = absolute target round; <0 = relative delta (-50 or +50 encoded)
        QString label;
    };
    std::vector<TargetPill> m_targetPills;
};

#endif // SIGNALCHART_H
