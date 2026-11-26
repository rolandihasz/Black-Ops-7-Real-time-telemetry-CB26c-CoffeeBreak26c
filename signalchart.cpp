#include "signalchart.h"

#include <QPainter>
#include <QPainterPath>
#include <QLinearGradient>
#include <QSettings>
#include <QTime>
#include <algorithm>
#include <cmath>
#include <numeric>

SignalChart::SignalChart(QWidget *parent)
    : QWidget(parent)
{
    setMinimumSize(250, 180);
    setAttribute(Qt::WA_OpaquePaintEvent, false);
    setMouseTracking(true);

    loadSettings();
    recalculateMetrics();

    connect(&m_timer, &QTimer::timeout, this, &SignalChart::onTick);
    m_elapsedTimer.start();
    m_timer.start(100); // 10 Hz smooth pulse & live countdown refresh
}

SignalChart::~SignalChart()
{
    m_timer.stop();
}

void SignalChart::loadSettings()
{
    QSettings settings(QStringLiteral("CB26"), QStringLiteral("HighRoundEta"));
    m_targetRound = settings.value(QStringLiteral("targetRound"), 1000).toInt();
    if (m_targetRound < 10 || m_targetRound > 9999) {
        m_targetRound = 1000;
    }
    m_spawnCapNormal = settings.value(QStringLiteral("spawnCapNormal"), 1200).toInt();
    if (m_spawnCapNormal < 100 || m_spawnCapNormal > 10000) {
        m_spawnCapNormal = 1200;
    }
}

void SignalChart::saveSettings()
{
    QSettings settings(QStringLiteral("CB26"), QStringLiteral("HighRoundEta"));
    settings.setValue(QStringLiteral("targetRound"), m_targetRound);
    settings.setValue(QStringLiteral("spawnCapNormal"), m_spawnCapNormal);
}

void SignalChart::startStreaming()
{
    if (!m_timer.isActive()) {
        m_timer.start(100);
    }
}

void SignalChart::stopStreaming()
{
    m_timer.stop();
}

void SignalChart::pushData(double valGreen, double valRed)
{
    m_lastGpuUtilNorm = valGreen;
    m_lastGpuTempNorm = valRed;
    double nowSec = m_elapsedTimer.elapsed() / 1000.0;
    m_buffer.push_back({nowSec, valGreen, valRed});
    while (!m_buffer.empty() && (nowSec - m_buffer.front().timeSec) > (m_windowDuration + 1.0)) {
        m_buffer.pop_front();
    }
    update();
}

void SignalChart::setTargetRound(int targetRound)
{
    int clamped = std::max(10, std::min(9999, targetRound));
    if (m_targetRound != clamped) {
        m_targetRound = clamped;
        saveSettings();
        emit targetRoundChanged(m_targetRound);
        update();
    }
}

void SignalChart::setSpawnCapPerNormalRound(int cap)
{
    m_spawnCapNormal = std::max(100, std::min(10000, cap));
    saveSettings();
    recalculateMetrics();
    update();
}

bool SignalChart::classifyIsSpecial(int roundNumber, double durationSec, bool forceSpecial) const
{
    if (forceSpecial || m_manualSpecialRounds.count(roundNumber) > 0) {
        return true;
    }
    if (durationSec <= 0.0) {
        return false;
    }

    // Gather full normal candidate durations (>= 76s)
    std::vector<double> normalCandidates;
    for (size_t i = 0; i < m_rounds.size(); ++i) {
        if (m_rounds[i].roundNumber == roundNumber) continue;
        if (m_rounds[i].durationSec >= 76.0 && !m_manualSpecialRounds.count(m_rounds[i].roundNumber)) {
            normalCandidates.push_back(m_rounds[i].durationSec);
        }
    }

    double refNormal = 130.7;
    if (!normalCandidates.empty()) {
        std::sort(normalCandidates.begin(), normalCandidates.end());
        refNormal = normalCandidates[normalCandidates.size() / 2];
    } else if (roundNumber < 100) {
        refNormal = std::max(55.0, 35.0 + roundNumber * 0.90);
    }

    // Special Rad-Hound rounds at high round with Rampage Inducer complete in ~50-74s
    // (~45-58% of a normal ~130s round), whereas normal rounds take ~105-165s.
    double threshold = std::min(75.0, std::max(48.0, refNormal * 0.58));
    return (durationSec <= threshold);
}

int SignalChart::estimateRoundKills(int roundNumber, double durationSec, bool isSpecial) const
{
    if (isSpecial) {
        // Rad-Hound special round scaling:
        // Around R115 (~61s) -> ~320 Rad-Hounds; scales up at R700+ toward ~1,900-2,200 Rad-Hounds
        double baseHounds = 180.0 + std::max(0, roundNumber - 50) * 2.4;
        double durFactor = (durationSec > 15.0) ? std::clamp(durationSec / 61.0, 0.55, 1.85) : 1.0;
        return static_cast<int>(std::round(std::clamp(baseHounds * durFactor, 120.0, 2400.0)));
    }

    // Normal round: approaches engine spawn cap (~1,200 zombies) at high rounds
    int capForRound = m_spawnCapNormal;
    if (roundNumber < 100) {
        capForRound = std::min(m_spawnCapNormal, static_cast<int>(std::round(120.0 + roundNumber * 10.8)));
    }
    // Check if this is the very first recorded round of a video clip started mid-round
    if (!m_rounds.empty() && m_rounds.front().roundNumber == roundNumber && durationSec < m_normalAvgSec * 0.78) {
        double frac = std::clamp(durationSec / std::max(60.0, m_normalAvgSec), 0.25, 1.0);
        return static_cast<int>(std::round(capForRound * frac));
    }
    return capForRound;
}

void SignalChart::addRound(int roundNumber, double durationSec, bool forceSpecial)
{
    if (roundNumber <= 0 || durationSec <= 0.0) return;

    if (forceSpecial) {
        m_manualSpecialRounds.insert(roundNumber);
    }

    bool found = false;
    for (auto &r : m_rounds) {
        if (r.roundNumber == roundNumber) {
            r.durationSec = durationSec;
            r.timestamp = QDateTime::currentDateTime();
            found = true;
            break;
        }
    }

    if (!found) {
        EtaRoundEntry entry;
        entry.roundNumber = roundNumber;
        entry.durationSec = durationSec;
        entry.timestamp = QDateTime::currentDateTime();
        m_rounds.push_back(entry);
        std::sort(m_rounds.begin(), m_rounds.end(),
                  [](const EtaRoundEntry &a, const EtaRoundEntry &b) {
                      return a.roundNumber < b.roundNumber;
                  });
    }

    recalculateMetrics();

    // Find updated entry to emit classification signal
    for (const auto &r : m_rounds) {
        if (r.roundNumber == roundNumber) {
            emit roundClassified(r.roundNumber, r.durationSec, r.isSpecial, r.estimatedKills);
            break;
        }
    }

    // If current target round was already reached, auto-advance target to next milestone (up to 1000)
    if (roundNumber >= m_targetRound && m_targetRound < 1000) {
        setTargetRound(1000);
    }

    update();
}

void SignalChart::markRoundAsSpecial(int roundNumber)
{
    if (roundNumber <= 0) return;
    if (m_manualSpecialRounds.count(roundNumber)) {
        m_manualSpecialRounds.erase(roundNumber);
    } else {
        m_manualSpecialRounds.insert(roundNumber);
    }
    if (roundNumber == m_activeRound) {
        m_activeIsSpecial = (m_manualSpecialRounds.count(roundNumber) > 0);
    }
    recalculateMetrics();
    update();
}

bool SignalChart::isRoundSpecial(int roundNumber) const
{
    if (m_manualSpecialRounds.count(roundNumber) > 0) return true;
    for (const auto &r : m_rounds) {
        if (r.roundNumber == roundNumber) return r.isSpecial;
    }
    return false;
}

void SignalChart::setCurrentLapProgress(int activeRound, double elapsedSec)
{
    if (activeRound != m_activeRound) {
        m_activeRound = activeRound;
        m_detectedKillBurstsThisRound = 0;
        m_activeIsSpecial = (m_manualSpecialRounds.count(activeRound) > 0);
    }
    m_currentLapElapsedSec = std::max(0.0, elapsedSec);
    update();
}

void SignalChart::setCombatTelemetry(double killBurstIntensity, double ammoActivity,
                                     double specialSignature, bool medalBurst)
{
    m_liveKillIntensity = std::clamp(killBurstIntensity, 0.0, 1.0);
    m_liveAmmoActivity = std::clamp(ammoActivity, 0.0, 1.0);
    m_liveSpecialSig = std::clamp(specialSignature, 0.0, 1.0);
    m_liveMedalBurst = medalBurst;

    qint64 nowMs = m_elapsedTimer.elapsed();
    if ((m_liveKillIntensity > 0.25 || medalBurst) && (nowMs - m_lastBurstMs > 900)) {
        m_detectedKillBurstsThisRound++;
        m_lastBurstMs = nowMs;
    }
    update();
}

void SignalChart::setPhase2HudTelemetry(int essenceValue, int magazineAmmo,
                                        double acousticSpecialProb)
{
    if (magazineAmmo >= 0) {
        m_currentMagazineAmmo = magazineAmmo;
    }
    m_acousticSpecialProb = std::clamp(acousticSpecialProb, 0.0, 1.0);
    if (m_activeRound >= 6 && m_currentLapElapsedSec <= 8.0 && m_acousticSpecialProb >= 0.62) {
        m_activeIsSpecial = true;
    }

    if (essenceValue >= 500) {
        m_currentEssence = essenceValue;
        if (m_prevValidEssence >= 500) {
            int deltaE = essenceValue - m_prevValidEssence;
            // Positive Essence gain (+90 normal / +115 critical, avg ~105 Essence/kill)
            if (deltaE >= 80 && deltaE <= 35000) {
                m_essenceKillAccumulator += (deltaE / 105.0);
                m_essenceVerifiedKills = static_cast<int>(std::round(m_essenceKillAccumulator));
                m_prevValidEssence = essenceValue;
            } else if (deltaE <= -500 && deltaE >= -50000) {
                // Negative Essence drop -> Kazimir crafting table or Ammo Cache purchase!
                m_craftingPurchasesCount++;
                m_prevValidEssence = essenceValue;
            }
        } else {
            m_prevValidEssence = essenceValue;
        }
    }
    update();
}

void SignalChart::clearData()
{
    m_rounds.clear();
    m_manualSpecialRounds.clear();
    m_activeRound = 0;
    m_currentLapElapsedSec = 0.0;
    m_activeIsSpecial = false;
    m_detectedKillBurstsThisRound = 0;
    m_currentEssence = -1;
    m_prevValidEssence = -1;
    m_essenceVerifiedKills = 0;
    m_essenceKillAccumulator = 0.0;
    m_craftingPurchasesCount = 0;
    m_currentMagazineAmmo = -1;
    m_acousticSpecialProb = 0.0;
    recalculateMetrics();
    update();
}

void SignalChart::recalculateMetrics()
{
    // First pass: classify each round
    for (auto &r : m_rounds) {
        r.isSpecial = classifyIsSpecial(r.roundNumber, r.durationSec,
                                        m_manualSpecialRounds.count(r.roundNumber) > 0);
        r.isPartialStart = false;
    }

    // Check if the first round in the sequence was a mid-round video start
    // (e.g. R112 at 85.9s when subsequent normal rounds are 113-158s)
    std::vector<double> fullNormals;
    for (size_t i = 0; i < m_rounds.size(); ++i) {
        if (!m_rounds[i].isSpecial && m_rounds[i].durationSec >= 100.0) {
            fullNormals.push_back(m_rounds[i].durationSec);
        }
    }
    if (m_rounds.size() >= 3 && !m_rounds[0].isSpecial && !fullNormals.empty()) {
        double meanFull = std::accumulate(fullNormals.begin(), fullNormals.end(), 0.0) / fullNormals.size();
        if (m_rounds[0].durationSec < meanFull * 0.75) {
            m_rounds[0].isPartialStart = true;
        }
    }

    // Compute Normal and Special averages + EWMA
    std::vector<double> normalDurs;
    std::vector<double> specialDurs;
    std::vector<int> specialRoundNums;

    m_completedSessionKills = 0;
    for (auto &r : m_rounds) {
        if (r.isSpecial) {
            specialDurs.push_back(r.durationSec);
            specialRoundNums.push_back(r.roundNumber);
        } else if (!r.isPartialStart) {
            normalDurs.push_back(r.durationSec);
        }
    }

    // Fallback if only 1 normal round exists and was < 100s
    if (normalDurs.empty()) {
        for (const auto &r : m_rounds) {
            if (!r.isSpecial) normalDurs.push_back(r.durationSec);
        }
    }

    m_normalCount = static_cast<int>(normalDurs.size());
    m_specialCount = static_cast<int>(specialDurs.size());

    if (!normalDurs.empty()) {
        m_normalAvgSec = std::accumulate(normalDurs.begin(), normalDurs.end(), 0.0) / normalDurs.size();
        double ewma = normalDurs.front();
        const double alpha = 0.35;
        for (size_t i = 1; i < normalDurs.size(); ++i) {
            ewma = alpha * normalDurs[i] + (1.0 - alpha) * ewma;
        }
        m_normalEwmaSec = ewma;

        // Recent 3 normal rounds pace
        size_t startIdx = (normalDurs.size() > 3) ? (normalDurs.size() - 3) : 0;
        double recSum = 0.0;
        for (size_t i = startIdx; i < normalDurs.size(); ++i) {
            recSum += normalDurs[i];
        }
        m_recentNormalAvgSec = recSum / static_cast<double>(normalDurs.size() - startIdx);
    } else {
        m_normalAvgSec = 130.7;
        m_normalEwmaSec = 130.7;
        m_recentNormalAvgSec = 130.7;
    }

    if (!specialDurs.empty()) {
        m_specialAvgSec = std::accumulate(specialDurs.begin(), specialDurs.end(), 0.0) / specialDurs.size();
    } else {
        m_specialAvgSec = 61.0;
    }

    // Estimate special round cadence (typically 1 special every 5.5 - 7.5 rounds)
    if (specialRoundNums.size() >= 2) {
        double gapSum = 0.0;
        for (size_t i = 1; i < specialRoundNums.size(); ++i) {
            gapSum += (specialRoundNums[i] - specialRoundNums[i - 1]);
        }
        m_specialCadence = std::clamp(gapSum / (specialRoundNums.size() - 1), 5.0, 8.5);
    } else if (m_rounds.size() >= 5 && m_specialCount >= 1) {
        m_specialCadence = std::clamp(static_cast<double>(m_rounds.size()) / m_specialCount, 5.5, 8.0);
    } else {
        m_specialCadence = 6.5;
    }

    // Recompute kills per round now that m_normalAvgSec is updated
    m_completedSessionKills = 0;
    for (auto &r : m_rounds) {
        r.estimatedKills = estimateRoundKills(r.roundNumber, r.durationSec, r.isSpecial);
        m_completedSessionKills += r.estimatedKills;
    }
}

int SignalChart::currentOrLastRound() const
{
    if (m_activeRound > 0) return m_activeRound;
    if (!m_rounds.empty()) return m_rounds.back().roundNumber;
    return 112; // default high-round reference prior before stream starts
}

double SignalChart::normalRoundAvgSec() const { return m_normalAvgSec; }
double SignalChart::normalRoundEwmaSec() const { return m_normalEwmaSec; }
double SignalChart::specialRoundAvgSec() const { return m_specialAvgSec; }
double SignalChart::specialCadenceRounds() const { return m_specialCadence; }

double SignalChart::etaForAdditionalRoundsSec(int deltaRounds) const
{
    if (deltaRounds <= 0) return 0.0;
    double fSpec = 1.0 / std::max(4.5, m_specialCadence);
    double blendedPerRound = (1.0 - fSpec) * m_normalEwmaSec + fSpec * m_specialAvgSec;

    // Include remaining time in currently active round for the first round step
    double expectedActive = m_activeIsSpecial ? m_specialAvgSec : m_normalEwmaSec;
    double remActive = (m_activeRound > 0)
                           ? std::max(5.0, expectedActive - m_currentLapElapsedSec)
                           : blendedPerRound;

    return remActive + std::max(0, deltaRounds - 1) * blendedPerRound;
}

double SignalChart::expectedEtaToTargetSec() const
{
    int cur = currentOrLastRound();
    int remRounds = std::max(0, m_targetRound - cur);
    if (remRounds == 0 && m_activeRound == 0) return 0.0;
    return etaForAdditionalRoundsSec(std::max(1, remRounds));
}

double SignalChart::currentPaceEtaToTargetSec() const
{
    int cur = currentOrLastRound();
    int remRounds = std::max(0, m_targetRound - cur);
    if (remRounds <= 0) return 0.0;

    double fSpec = 1.0 / std::max(4.5, m_specialCadence);
    double blendedRecent = (1.0 - fSpec) * m_recentNormalAvgSec + fSpec * m_specialAvgSec;
    double expectedActive = m_activeIsSpecial ? m_specialAvgSec : m_recentNormalAvgSec;
    double remActive = (m_activeRound > 0)
                           ? std::max(5.0, expectedActive - m_currentLapElapsedSec)
                           : blendedRecent;
    return remActive + std::max(0, remRounds - 1) * blendedRecent;
}

double SignalChart::conservativeEtaToTargetSec() const
{
    // Accounts for skipped special rounds (~15% chance turning a 61s round into a ~158s round),
    // ammo/Kazimir crafting runs, and gradual TTK/fatigue drift (+11.5% buffer)
    return expectedEtaToTargetSec() * 1.115;
}

int SignalChart::projectedRoundInHours(double hours) const
{
    int cur = currentOrLastRound();
    double budgetSec = hours * 3600.0;
    double fSpec = 1.0 / std::max(4.5, m_specialCadence);
    double blendedPerRound = std::max(30.0, (1.0 - fSpec) * m_normalEwmaSec + fSpec * m_specialAvgSec);
    int gained = static_cast<int>(std::floor(budgetSec / blendedPerRound));
    return cur + std::max(0, gained);
}

int SignalChart::activeRoundTargetCap() const
{
    int cur = currentOrLastRound();
    return estimateRoundKills(cur, m_activeIsSpecial ? m_specialAvgSec : m_normalEwmaSec, m_activeIsSpecial);
}

int SignalChart::activeRoundEstimatedKills() const
{
    if (m_activeRound <= 0) return 0;
    int cap = activeRoundTargetCap();
    double expectedDur = m_activeIsSpecial ? m_specialAvgSec : m_normalEwmaSec;
    if (expectedDur <= 5.0) expectedDur = 120.0;

    // Account for ~10s pre-spawn delay on Special rounds vs 0.1s immediate Rampage spawns on Normal rounds
    double effectiveCombatSec = m_activeIsSpecial
                                    ? std::max(0.0, m_currentLapElapsedSec - 10.0)
                                    : std::max(0.0, m_currentLapElapsedSec - 1.5);
    double effectiveTotalSec = m_activeIsSpecial
                                   ? std::max(20.0, expectedDur - 10.0)
                                   : std::max(30.0, expectedDur - 1.5);

    double ratio = std::clamp(effectiveCombatSec / effectiveTotalSec, 0.0, 0.99);
    return static_cast<int>(std::round(cap * ratio));
}

int SignalChart::totalSessionKills() const
{
    return m_completedSessionKills + activeRoundEstimatedKills();
}

QString SignalChart::formatDurationCompact(double totalSec)
{
    if (totalSec <= 0.0) return QStringLiteral("0m 00s");
    qint64 sec = static_cast<qint64>(std::round(totalSec));
    qint64 days = sec / 86400;
    qint64 hrs = (sec % 86400) / 3600;
    qint64 mins = (sec % 3600) / 60;
    qint64 s = sec % 60;

    if (days > 0) {
        return QString::asprintf("%lldd %02lldh %02lldm", days, hrs, mins);
    }
    if (hrs > 0) {
        return QString::asprintf("%lldh %02lldm %02llds", hrs, mins, s);
    }
    return QString::asprintf("%lldm %02llds", mins, s);
}

QString SignalChart::formatDurationClock(double totalSec)
{
    QDateTime finish = QDateTime::currentDateTime().addSecs(static_cast<qint64>(std::round(totalSec)));
    if (totalSec >= 86400.0) {
        return finish.toString(QStringLiteral("ddd HH:mm"));
    }
    return finish.toString(QStringLiteral("HH:mm"));
}

void SignalChart::onTick()
{
    m_pulseStep++;
    m_frameCount++;
    qint64 nowMs = m_elapsedTimer.elapsed();
    if (nowMs - m_lastFpsTime >= 1000) {
        m_lastFps = static_cast<int>(m_frameCount * 1000.0 / std::max<qint64>(1, nowMs - m_lastFpsTime));
        m_frameCount = 0;
        m_lastFpsTime = nowMs;
        emit statsUpdated(m_lastFps, static_cast<int>(m_rounds.size()));
    }
    update();
}

void SignalChart::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton) {
        for (const auto &pill : m_targetPills) {
            if (pill.rect.contains(event->pos())) {
                if (pill.value == -50) {
                    setTargetRound(std::max(currentOrLastRound() + 10, m_targetRound - 50));
                } else if (pill.value == -10) {
                    setTargetRound(m_targetRound + 50);
                } else if (pill.value > 0) {
                    setTargetRound(pill.value);
                }
                event->accept();
                return;
            }
        }
    }
    QWidget::mousePressEvent(event);
}

void SignalChart::mouseMoveEvent(QMouseEvent *event)
{
    bool overPill = false;
    for (const auto &pill : m_targetPills) {
        if (pill.rect.contains(event->pos())) {
            overPill = true;
            break;
        }
    }
    if (overPill) {
        setCursor(Qt::PointingHandCursor);
    } else {
        unsetCursor();
    }
    QWidget::mouseMoveEvent(event);
}

void SignalChart::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::TextAntialiasing, true);

    const int w = width();
    const int h = height();

    p.fillRect(rect(), QColor(10, 13, 11));

    if (w < 120 || h < 100) return;

    const int pad = 8;
    int yCur = pad;

    const int curRound = currentOrLastRound();
    const int remRounds = std::max(0, m_targetRound - curRound);
    const double fSpec = 1.0 / std::max(4.5, m_specialCadence);
    const int estSpecLeft = static_cast<int>(std::round(remRounds * fSpec));
    const int estNormLeft = std::max(0, remRounds - estSpecLeft);

    const double etaExpected = expectedEtaToTargetSec();
    const double etaCurrentPace = currentPaceEtaToTargetSec();
    const double etaConserv = conservativeEtaToTargetSec();

    QFont baseFont = p.font();

    // Top Card: Target Round ETA & Bimodal Split
    int heroH = std::clamp(static_cast<int>(h * 0.34), 78, 128);
    QRect heroRect(pad, yCur, w - pad * 2, heroH);

    QLinearGradient heroGrad(heroRect.topLeft(), heroRect.bottomRight());
    heroGrad.setColorAt(0.0, QColor(16, 21, 18, 248));
    heroGrad.setColorAt(1.0, QColor(13, 17, 15, 248));
    p.setBrush(heroGrad);
    p.setPen(QPen(QColor(229, 160, 13, 150), 1.2));
    p.drawRoundedRect(heroRect, 6, 6);

    // Top row inside Hero Card: R### -> TARGET R1000 + interactive target pills
    QFont lblFont = baseFont;
    lblFont.setPointSize(8);
    lblFont.setBold(true);
    p.setFont(lblFont);
    p.setPen(QColor(229, 160, 13)); // Tactical Phosphor Amber-Gold
    QString titleText = QStringLiteral("R%1 ➔ TARGET R%2  (%3 RNDS LEFT: ~%4N / ~%5S)")
                            .arg(curRound)
                            .arg(m_targetRound)
                            .arg(remRounds)
                            .arg(estNormLeft)
                            .arg(estSpecLeft);
    p.drawText(QRect(heroRect.x() + 10, heroRect.y() + 6, heroRect.width() - 20, 16),
               Qt::AlignLeft | Qt::AlignVCenter, titleText);

    // Primary Big ETA Readout (Left) + 3-Tier Breakdown (Right)
    int midY = heroRect.y() + 24;
    QFont bigEtaFont = baseFont;
    bigEtaFont.setPointSize(w >= 380 ? 15 : 12);
    bigEtaFont.setBold(true);
    p.setFont(bigEtaFont);
    p.setPen(QColor(74, 222, 128)); // NVG Phosphor Green

    QString primaryEtaStr = QStringLiteral("ETA: %1").arg(formatDurationCompact(etaExpected));
    p.drawText(QRect(heroRect.x() + 10, midY, heroRect.width() * 58 / 100, 26),
               Qt::AlignLeft | Qt::AlignVCenter, primaryEtaStr);

    // Sub-caption under big ETA: Normal EWMA vs Special Avg & Stints needed
    QFont subFont = baseFont;
    subFont.setPointSize(7);
    subFont.setBold(false);
    p.setFont(subFont);
    p.setPen(QColor(140, 158, 146));
    double safeStints3h = etaExpected / (3.0 * 3600.0);
    QString modelSub = QString::asprintf("Normal EWMA: %.1fs (%d) | Special: %.1fs (%d) | ~%.1f x 3h stints",
                                         m_normalEwmaSec, m_normalCount,
                                         m_specialAvgSec, m_specialCount,
                                         safeStints3h);
    p.drawText(QRect(heroRect.x() + 10, midY + 25, heroRect.width() - 20, 15),
               Qt::AlignLeft | Qt::AlignVCenter, modelSub);

    // Right side of Hero Card: Rolling Pace ETA & Conservative Drift ETA
    int rightColX = heroRect.x() + heroRect.width() * 57 / 100;
    int rightColW = heroRect.right() - rightColX - 8;
    if (rightColW > 95) {
        QFont tierFont = baseFont;
        tierFont.setPointSize(7);
        tierFont.setBold(true);
        p.setFont(tierFont);

        double paceDiff = m_recentNormalAvgSec - m_normalAvgSec;
        QColor paceColor = (paceDiff <= 1.0) ? QColor(74, 222, 128) : QColor(251, 191, 36);
        p.setPen(paceColor);
        p.drawText(QRect(rightColX, midY, rightColW, 13),
                   Qt::AlignRight | Qt::AlignVCenter,
                   QStringLiteral("Recent Pace: %1").arg(formatDurationCompact(etaCurrentPace)));

        p.setPen(QColor(229, 160, 13)); // Tactical Amber
        p.drawText(QRect(rightColX, midY + 13, rightColW, 13),
                   Qt::AlignRight | Qt::AlignVCenter,
                   QStringLiteral("Conserv (+Drift): %1").arg(formatDurationCompact(etaConserv)));
    }

    // Bottom of Hero Card: Interactive Quick Target Preset Pills
    m_targetPills.clear();
    int pillY = heroRect.bottom() - 19;
    if (heroH >= 84) {
        struct PresetDef { int val; const char *txt; };
        const PresetDef presets[] = {
            {150, "R150"}, {250, "R250"}, {500, "R500"}, {700, "R700"}, {1000, "R1000"},
            {-50, "-50"}, {-10, "+50"}
        };
        int px = heroRect.x() + 10;
        int pillH = 15;
        QFont pf = baseFont;
        pf.setPointSize(7);
        pf.setBold(true);
        p.setFont(pf);

        for (const auto &pr : presets) {
            int pw = (pr.val == 1000) ? 40 : 34;
            if (px + pw > heroRect.right() - 8) break;
            QRect r(px, pillY, pw, pillH);
            bool active = (pr.val > 0 && m_targetRound == pr.val);

            p.setPen(active ? QColor(229, 160, 13) : QColor(46, 59, 50));
            p.setBrush(active ? QColor(229, 160, 13, 230) : QColor(24, 32, 27, 220));
            p.drawRoundedRect(r, 3, 3);

            p.setPen(active ? QColor(10, 13, 11) : QColor(194, 207, 199));
            p.drawText(r, Qt::AlignCenter, QString::fromLatin1(pr.txt));

            m_targetPills.push_back({r, pr.val, QString::fromLatin1(pr.txt)});
            px += pw + 4;
        }
    }

    yCur += heroH + 6;

    // Middle Card: Active Round Spawn-Cap Progress & Kill Counter
    int spawnH = std::clamp(static_cast<int>(h * 0.25), 58, 92);
    QRect spawnRect(pad, yCur, w - pad * 2, spawnH);

    p.setBrush(QColor(16, 21, 18, 240));
    p.setPen(QPen(m_activeIsSpecial ? QColor(244, 63, 94, 180) : QColor(44, 56, 48), 1.1));
    p.drawRoundedRect(spawnRect, 6, 6);

    double expActiveDur = m_activeIsSpecial ? m_specialAvgSec : m_normalEwmaSec;
    if (expActiveDur < 20.0) expActiveDur = 120.0;
    double lapPct = (m_activeRound > 0)
                        ? std::clamp(m_currentLapElapsedSec / expActiveDur, 0.0, 1.0)
                        : 0.0;

    int activeKills = activeRoundEstimatedKills();
    int activeCap = activeRoundTargetCap();
    int totSessionKills = totalSessionKills();

    // Estimate cumulative full-run kills from Round 1 up to currentRound
    int estCareerRunKills = 0;
    for (int r = 1; r < curRound; ++r) {
        bool sp = (r >= 6 && (r % 6 == 0));
        if (sp) {
            estCareerRunKills += static_cast<int>(180 + std::max(0, r - 50) * 2.2);
        } else {
            estCareerRunKills += (r < 100) ? std::min(m_spawnCapNormal, 100 + r * 11) : m_spawnCapNormal;
        }
    }
    estCareerRunKills += activeKills;

    p.setFont(lblFont);
    p.setPen(m_activeIsSpecial ? QColor(244, 63, 94) : QColor(229, 160, 13));
    QString roundHeader = (m_activeRound > 0)
        ? QString::asprintf("ACTIVE R%d (%s) • %.1fs / ~%.1fs (%d%%)",
                            m_activeRound,
                            m_activeIsSpecial ? "SPECIAL RAD-HOUND" : "1,200 SPAWN CAP",
                            m_currentLapElapsedSec,
                            expActiveDur,
                            static_cast<int>(std::round(lapPct * 100.0)))
        : QString::asprintf("SPAWN CAP ENGINE (~%d ZOMBIES/RND • 0.1s RAMPAGE)", m_spawnCapNormal);

    p.drawText(QRect(spawnRect.x() + 10, spawnRect.y() + 5, spawnRect.width() - 20, 15),
               Qt::AlignLeft | Qt::AlignVCenter, roundHeader);

    // Spawn Cap Progress Bar
    QRect barBg(spawnRect.x() + 10, spawnRect.y() + 23, spawnRect.width() - 20, 13);
    p.setBrush(QColor(22, 29, 25));
    p.setPen(QPen(QColor(46, 59, 50), 1));
    p.drawRoundedRect(barBg, 4, 4);

    if (lapPct > 0.01) {
        int fillW = std::max(6, static_cast<int>((barBg.width() - 2) * lapPct));
        QRect barFill(barBg.x() + 1, barBg.y() + 1, fillW, barBg.height() - 2);
        QLinearGradient barGrad(barFill.topLeft(), barFill.topRight());
        if (m_activeIsSpecial) {
            barGrad.setColorAt(0.0, QColor(244, 63, 94));
            barGrad.setColorAt(1.0, QColor(251, 146, 60));
        } else {
            barGrad.setColorAt(0.0, QColor(21, 128, 61));
            barGrad.setColorAt(1.0, QColor(229, 160, 13));
        }
        p.setBrush(barGrad);
        p.setPen(Qt::NoPen);
        p.drawRoundedRect(barFill, 3, 3);
    }

    // Text inside progress bar
    QFont barFont = baseFont;
    barFont.setPointSize(7);
    barFont.setBold(true);
    p.setFont(barFont);
    p.setPen(QColor(241, 245, 242));
    QString barText = (m_activeRound > 0)
        ? QStringLiteral("Est. Cleared: ~%1 / %2 %3  (%4 left)")
              .arg(activeKills)
              .arg(activeCap)
              .arg(m_activeIsSpecial ? QStringLiteral("Rad-Hounds") : QStringLiteral("Zombies"))
              .arg(std::max(0, activeCap - activeKills))
        : QStringLiteral("Start video or live stream to track live ~1,200 horde clearance");
    p.drawText(barBg, Qt::AlignCenter, barText);

    // Kill totals line below progress bar
    p.setFont(subFont);
    p.setPen(QColor(74, 222, 128));
    double kps = (m_normalEwmaSec > 10.0) ? (m_spawnCapNormal / m_normalEwmaSec) : 9.18;
    QString killSummary;
    if (m_currentEssence > 0) {
        killSummary = QString::asprintf("Kills: ~%s (ΔEss: +%d) | Essence: %s | Mag: %s",
                                        QLocale::c().toString(totSessionKills).toUtf8().constData(),
                                        m_essenceVerifiedKills,
                                        QLocale::c().toString(m_currentEssence).toUtf8().constData(),
                                        m_currentMagazineAmmo >= 0
                                            ? QString::number(m_currentMagazineAmmo).toUtf8().constData()
                                            : "--");
    } else {
        killSummary = QString::asprintf("Session Kills: ~%s  |  Est. Run Total (R1-R%d): ~%.1fk  |  Rate: ~%.1f kills/s",
                                        QLocale::c().toString(totSessionKills).toUtf8().constData(),
                                        curRound,
                                        estCareerRunKills / 1000.0,
                                        kps);
    }
    p.drawText(QRect(spawnRect.x() + 10, spawnRect.y() + 39, spawnRect.width() - 20, 15),
               Qt::AlignLeft | Qt::AlignVCenter, killSummary);

    yCur += spawnH + 6;

    // Bottom Card: Sleep-Guard Session Stint & Milestone Planner
    int botH = std::max(45, h - yCur - pad);
    QRect stintRect(pad, yCur, w - pad * 2, botH);

    p.setBrush(QColor(16, 21, 18, 240));
    p.setPen(QPen(QColor(44, 56, 48), 1.0));
    p.drawRoundedRect(stintRect, 6, 6);

    p.setFont(lblFont);
    p.setPen(QColor(163, 230, 53)); // Tactical Night-Ops Lime-Phosphor
    int r1h = projectedRoundInHours(1.0);
    int r2h = projectedRoundInHours(2.0);
    int r3h = projectedRoundInHours(3.0);
    QString stintHeader = QString::asprintf("SLEEP-GUARD SESSION PLANNER   [1h ➔ R%d | 2h ➔ R%d | 3h ➔ R%d]",
                                            r1h, r2h, r3h);
    p.drawText(QRect(stintRect.x() + 10, stintRect.y() + 4, stintRect.width() - 20, 15),
               Qt::AlignLeft | Qt::AlignVCenter, stintHeader);

    // 4 Stint Milestone Columns: +15 Rnds, +30 Rnds, +50 Rnds (Optimal), +100 Rnds (Endurance)
    const int deltas[4] = {15, 30, 50, 100};
    const char *tags[4] = {"SPRINT", "1H STINT", "SAFE STINT", "SLEEP LIMIT"};
    const QColor colColors[4] = {
        QColor(74, 222, 128),  // NVG Phosphor Green
        QColor(163, 230, 53),  // Recon Lime-Phosphor
        QColor(229, 160, 13),  // Tactical Amber-Gold
        QColor(244, 63, 94)    // Master Warning Crimson
    };

    int gridTop = stintRect.y() + 21;
    int gridH = std::max(24, stintRect.bottom() - gridTop - 5);
    int colW = (stintRect.width() - 20 - 12) / 4;

    for (int i = 0; i < 4; ++i) {
        int cx = stintRect.x() + 10 + i * (colW + 4);
        QRect cell(cx, gridTop, colW, gridH);

        p.setBrush(QColor(22, 29, 25, 195));
        p.setPen(QPen(colColors[i].darker(170), 1));
        p.drawRoundedRect(cell, 4, 4);

        int milestoneRnd = curRound + deltas[i];
        double secNeeded = etaForAdditionalRoundsSec(deltas[i]);

        QFont cf = baseFont;
        cf.setPointSize(7);
        cf.setBold(true);
        p.setFont(cf);
        p.setPen(colColors[i]);
        p.drawText(QRect(cell.x() + 4, cell.y() + 2, cell.width() - 8, 13),
                   Qt::AlignLeft | Qt::AlignVCenter,
                   QString::asprintf("+%d (R%d)", deltas[i], milestoneRnd));

        if (gridH >= 38) {
            p.setPen(QColor(235, 242, 237));
            p.drawText(QRect(cell.x() + 4, cell.y() + 15, cell.width() - 8, 13),
                       Qt::AlignLeft | Qt::AlignVCenter,
                       formatDurationCompact(secNeeded));

            cf.setBold(false);
            cf.setPointSize(6);
            p.setFont(cf);
            p.setPen(QColor(140, 158, 146));
            p.drawText(QRect(cell.x() + 4, cell.y() + 27, cell.width() - 8, 12),
                       Qt::AlignLeft | Qt::AlignVCenter,
                       QStringLiteral("@%1 • %2").arg(formatDurationClock(secNeeded), QString::fromLatin1(tags[i])));
        } else {
            p.setPen(QColor(235, 242, 237));
            p.drawText(QRect(cell.x() + 4, cell.y() + 13, cell.width() - 8, 12),
                       Qt::AlignLeft | Qt::AlignVCenter,
                       formatDurationCompact(secNeeded));
        }
    }
}
