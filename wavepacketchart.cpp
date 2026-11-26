#include "wavepacketchart.h"

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QProcess>
#include <QSettings>
#include <QUrl>
#include <algorithm>
#include <cmath>
#include <cstdint>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

namespace {

void writeMono16Wav(const QString &filePath, const std::vector<int16_t> &samples, uint32_t sampleRate = 44100)
{
    QFile f(filePath);
    if (!f.open(QIODevice::WriteOnly)) return;

    uint32_t dataBytes = static_cast<uint32_t>(samples.size() * sizeof(int16_t));
    uint32_t riffSize = 36 + dataBytes;
    uint16_t audioFormat = 1; // PCM
    uint16_t numChannels = 1;
    uint32_t byteRate = sampleRate * numChannels * sizeof(int16_t);
    uint16_t blockAlign = numChannels * sizeof(int16_t);
    uint16_t bitsPerSample = 16;
    uint32_t fmtChunkSize = 16;

    f.write("RIFF", 4);
    f.write(reinterpret_cast<const char *>(&riffSize), 4);
    f.write("WAVE", 4);
    f.write("fmt ", 4);
    f.write(reinterpret_cast<const char *>(&fmtChunkSize), 4);
    f.write(reinterpret_cast<const char *>(&audioFormat), 2);
    f.write(reinterpret_cast<const char *>(&numChannels), 2);
    f.write(reinterpret_cast<const char *>(&sampleRate), 4);
    f.write(reinterpret_cast<const char *>(&byteRate), 4);
    f.write(reinterpret_cast<const char *>(&blockAlign), 2);
    f.write(reinterpret_cast<const char *>(&bitsPerSample), 2);
    f.write("data", 4);
    f.write(reinterpret_cast<const char *>(&dataBytes), 4);
    f.write(reinterpret_cast<const char *>(samples.data()), dataBytes);
    f.close();
}

} // namespace

WavepacketChart::WavepacketChart(QWidget *parent)
    : QWidget(parent)
{
    setMinimumSize(250, 180);
    setAttribute(Qt::WA_OpaquePaintEvent, false);
    setMouseTracking(true);

    loadSettings();
    ensureSynthesizedAlertWavs();

#ifdef QT_MULTIMEDIA_LIB
    m_alertPlayer = new QMediaPlayer(this);
    m_alertAudio = new QAudioOutput(this);
    m_alertAudio->setVolume(0.90f);
    m_alertPlayer->setAudioOutput(m_alertAudio);
#endif

    connect(&m_timer, &QTimer::timeout, this, &WavepacketChart::onTick);
    m_elapsedTimer.start();
    m_sessionTimer.start();
    m_lastTickMs = m_elapsedTimer.elapsed();
    m_timer.start(33); // ~30 fps
}

WavepacketChart::~WavepacketChart()
{
    m_timer.stop();
}

void WavepacketChart::loadSettings()
{
    QSettings settings(QStringLiteral("CB26"), QStringLiteral("TacticalRadar"));
    int modeVal = settings.value(QStringLiteral("alertMode"), 0).toInt();
    if (modeVal >= 0 && modeVal <= 2) {
        m_alertMode = static_cast<AlertMode>(modeVal);
    }
}

void WavepacketChart::saveSettings()
{
    QSettings settings(QStringLiteral("CB26"), QStringLiteral("TacticalRadar"));
    settings.setValue(QStringLiteral("alertMode"), static_cast<int>(m_alertMode));
}

void WavepacketChart::ensureSynthesizedAlertWavs()
{
    const uint32_t sr = 44100;
    m_bipWavPath = QDir::tempPath() + QStringLiteral("/cb26_round_bip.wav");
    m_specialWavPath = QDir::tempPath() + QStringLiteral("/cb26_radhound_alert.wav");

    // 1. Crisp double-bip for standard round start (0.24s: 988 Hz -> 1319 Hz)
    {
        const int totalSamples = static_cast<int>(sr * 0.24);
        std::vector<int16_t> pcm(totalSamples, 0);
        for (int i = 0; i < totalSamples; ++i) {
            double t = i / static_cast<double>(sr);
            double env = 0.0;
            double freq = 987.77; // B5
            if (t < 0.09) {
                env = std::sin(M_PI * (t / 0.09));
                freq = 987.77;
            } else if (t >= 0.12 && t < 0.23) {
                env = std::sin(M_PI * ((t - 0.12) / 0.11));
                freq = 1318.51; // E6
            }
            double val = env * (0.75 * std::sin(2.0 * M_PI * freq * t) +
                                0.25 * std::sin(2.0 * M_PI * (freq * 2.0) * t));
            pcm[i] = static_cast<int16_t>(std::clamp(val * 24000.0, -32000.0, 32000.0));
        }
        writeMono16Wav(m_bipWavPath, pcm, sr);
    }

    // 2. High-priority 4-pulse tactical alarm for Special Rad-Hound Round (0.92s)
    {
        const int totalSamples = static_cast<int>(sr * 0.92);
        std::vector<int16_t> pcm(totalSamples, 0);
        for (int i = 0; i < totalSamples; ++i) {
            double t = i / static_cast<double>(sr);
            int pulseIdx = static_cast<int>(t / 0.22);
            double localT = t - pulseIdx * 0.22;
            double env = 0.0;
            if (pulseIdx < 4 && localT < 0.17) {
                env = std::sin(M_PI * (localT / 0.17));
            }
            double freq = (pulseIdx % 2 == 0) ? 880.0 : 1760.0; // A5 / A6 alternating urgent radar chime
            double val = env * (0.65 * std::sin(2.0 * M_PI * freq * t) +
                                0.25 * std::sin(2.0 * M_PI * (freq * 1.5) * t) +
                                0.10 * std::sin(2.0 * M_PI * (freq * 2.0) * t));
            pcm[i] = static_cast<int16_t>(std::clamp(val * 28000.0, -32000.0, 32000.0));
        }
        writeMono16Wav(m_specialWavPath, pcm, sr);
    }
}

void WavepacketChart::playAlertSound(bool isSpecialAlert, int roundNum)
{
    if (m_alertMode == AlertMode::Muted) return;
    if (!isSpecialAlert && m_alertMode == AlertMode::SpecialOnlyBeepAndVoice) return;

    ensureSynthesizedAlertWavs();
    const QString &wav = isSpecialAlert ? m_specialWavPath : m_bipWavPath;

#ifdef QT_MULTIMEDIA_LIB
    if (m_alertPlayer && QFile::exists(wav)) {
        m_alertPlayer->stop();
        m_alertPlayer->setSource(QUrl::fromLocalFile(wav));
        m_alertPlayer->play();
    } else
#endif
    {
        if (QFile::exists(wav) && QFileInfo::exists(QStringLiteral("/usr/bin/paplay"))) {
            QProcess::startDetached(QStringLiteral("/usr/bin/paplay"), {wav});
        } else if (QFile::exists(wav) && QFileInfo::exists(QStringLiteral("/usr/bin/aplay"))) {
            QProcess::startDetached(QStringLiteral("/usr/bin/aplay"), {QStringLiteral("-q"), wav});
        } else {
            QApplication::beep();
        }
    }

    // For Special Round (Rad-Hound) alert, also trigger non-blocking voice callout via spd-say if available
    if (isSpecialAlert && QFileInfo::exists(QStringLiteral("/usr/bin/spd-say"))) {
        QString msg = (roundNum > 0)
            ? QStringLiteral("Warning! Round %1 Special Rad Hounds incoming! 12 seconds to Kazimir table!").arg(roundNum)
            : QStringLiteral("Warning! Special Rad Hounds incoming! 12 seconds to Kazimir table!");
        QProcess::startDetached(QStringLiteral("/usr/bin/spd-say"), {QStringLiteral("-r"), QStringLiteral("15"), msg});
    }
}

void WavepacketChart::setAlertMode(AlertMode mode)
{
    if (m_alertMode != mode) {
        m_alertMode = mode;
        saveSettings();
        emit alertModeChanged(m_alertMode, alertModeLabel());
        update();
    }
}

void WavepacketChart::cycleAlertMode()
{
    int next = (static_cast<int>(m_alertMode) + 1) % 3;
    setAlertMode(static_cast<AlertMode>(next));
}

QString WavepacketChart::alertModeLabel() const
{
    switch (m_alertMode) {
    case AlertMode::AllRoundsBeepAndSpecialVoice:
        return QStringLiteral("🔊 BEEP + RAD-HOUND VOICE");
    case AlertMode::SpecialOnlyBeepAndVoice:
        return QStringLiteral("🐕 SPECIAL ALERT ONLY");
    case AlertMode::Muted:
        return QStringLiteral("🔇 ALERTS MUTED");
    }
    return QStringLiteral("🔊 BEEP + VOICE");
}

void WavepacketChart::triggerKazimirCountdown(int forRound, bool playAudio)
{
    int rnd = (forRound > 0) ? forRound : m_activeRound;
    m_kazimirRemainingSec = m_kazimirTotalSec;
    m_currentRoundIsSpecial = true;
    m_autoTriggeredThisRound = true;
    if (rnd > 0) {
        m_lastSpecialRound = rnd;
        m_roundsSinceSpecial = 0;
    }

    if (playAudio) {
        playAlertSound(true, rnd);
    }

    emit tacticalAlertTriggered(
        QStringLiteral("TACTICAL RADAR: Rad-Hound Special Round %1 detected! 12.0s Pre-Spawn Delay — Check Kazimir & LMG Ammo!")
            .arg(rnd > 0 ? QString::number(rnd) : QStringLiteral("ACTIVE")));
    update();
}

void WavepacketChart::triggerNormalRoundBeep(int forRound)
{
    playAlertSound(false, forRound);
}

void WavepacketChart::onNewRoundStarted(int newRoundNumber)
{
    if (newRoundNumber <= 0) return;

    bool isFirstDetection = (m_activeRound == 0 && m_completedRoundsCount == 0);
    m_activeRound = newRoundNumber;
    m_currentLapElapsedSec = 0.0;
    m_currentRoundIsSpecial = false;
    m_autoTriggeredThisRound = false;

    if (isFirstDetection) {
        return;
    }

    // If 5+ rounds have passed since the last confirmed special round (or round falls on a 5-7 cadence window
    // after a known special round), warn immediately; otherwise play the crisp round-start "Bip"!
    if (m_lastSpecialRound > 0 && (newRoundNumber - m_lastSpecialRound) >= 6) {
        triggerKazimirCountdown(newRoundNumber, true);
    } else {
        triggerNormalRoundBeep(newRoundNumber);
    }
    update();
}

void WavepacketChart::onRoundCompleted(int roundNumber, double durationSec, bool isSpecial)
{
    m_completedRoundsCount++;
    if (isSpecial) {
        m_lastSpecialRound = roundNumber;
        m_roundsSinceSpecial = 0;
    } else {
        if (m_lastSpecialRound > 0 && roundNumber > m_lastSpecialRound) {
            m_roundsSinceSpecial = roundNumber - m_lastSpecialRound;
        } else {
            m_roundsSinceSpecial++;
        }

        if (durationSec >= 90.0) {
            if (m_firstNormalsAvg <= 0.0) {
                m_firstNormalsAvg = durationSec;
                m_recentNormalsAvg = durationSec;
            } else {
                m_recentNormalsAvg = 0.4 * durationSec + 0.6 * m_recentNormalsAvg;
            }
        }
    }
    update();
}

void WavepacketChart::setCurrentLapProgress(int activeRound, double elapsedSec)
{
    if (activeRound > 0 && activeRound != m_activeRound) {
        onNewRoundStarted(activeRound);
    }
    m_activeRound = activeRound;
    m_currentLapElapsedSec = std::max(0.0, elapsedSec);

    // Multi-modal auto-detection during the first 0.8 - 6.0s of a new round:
    // 1. Phase-2 Acoustic Stinger Detector (1s-smoothed pre-spawn lull + sub-bass drone >= 62% confidence)
    // 2. Optical HUD fallback (Special Window + HUD pre-spawn lull + red/amber fog signature)
    if (!m_autoTriggeredThisRound && m_activeRound >= 6 &&
        m_currentLapElapsedSec >= 0.8 && m_currentLapElapsedSec <= 6.2) {
        if (m_latestAcousticSpecialProb >= 0.62) {
            triggerKazimirCountdown(m_activeRound, true);
            emit tacticalAlertTriggered(
                QStringLiteral("🔊 ACOUSTIC STINGER LOCK: Special Round %1 confirmed (Stinger Prob: %2% | 10-12s Pre-Spawn Lull) — 12.0s Kazimir Window!")
                    .arg(m_activeRound)
                    .arg(static_cast<int>(std::round(m_latestAcousticSpecialProb * 100.0))));
        } else if (m_currentLapElapsedSec >= 1.5 && m_currentLapElapsedSec <= 5.5) {
            bool inCadenceWindow = (m_lastSpecialRound == 0 && (m_activeRound % 5 == 0)) ||
                                   (m_roundsSinceSpecial >= 4);
            bool preSpawnSilenceAndFog = (m_latestSpecialSig >= 0.48 && m_latestKillIntensity < 0.12);
            if (inCadenceWindow && preSpawnSilenceAndFog) {
                triggerKazimirCountdown(m_activeRound, true);
            }
        }
    }
    update();
}

void WavepacketChart::setPhase2AudioAndHudTelemetry(double acousticRms, double acousticSubBass,
                                                    double acousticSpecialProb,
                                                    int magazineAmmo, int essenceValue)
{
    m_latestAcousticRms = std::clamp(acousticRms * 3.8, 0.0, 1.0);
    m_latestAcousticSubBass = std::clamp(acousticSubBass * 6.0, 0.0, 1.0);
    m_latestAcousticSpecialProb = std::clamp(acousticSpecialProb, 0.0, 1.0);
    if (magazineAmmo >= 0) {
        m_latestMagazineAmmo = magazineAmmo;
    }
    if (essenceValue >= 500) {
        m_latestEssenceValue = essenceValue;
    }

    if (!m_autoTriggeredThisRound && m_activeRound >= 6 &&
        m_currentLapElapsedSec >= 0.8 && m_currentLapElapsedSec <= 6.2 &&
        m_latestAcousticSpecialProb >= 0.62) {
        triggerKazimirCountdown(m_activeRound, true);
        emit tacticalAlertTriggered(
            QStringLiteral("🔊 ACOUSTIC STINGER LOCK: Special Round %1 confirmed (Stinger Prob: %2% | 10-12s Pre-Spawn Lull) — 12.0s Kazimir Window!")
                .arg(m_activeRound)
                .arg(static_cast<int>(std::round(m_latestAcousticSpecialProb * 100.0))));
    }
    update();
}

void WavepacketChart::setCombatTelemetry(double killBurstIntensity, double ammoActivity,
                                         double specialSignature, bool medalBurst)
{
    m_latestKillIntensity = std::clamp(killBurstIntensity, 0.0, 1.0);
    m_latestAmmoActivity = std::clamp(ammoActivity, 0.0, 1.0);
    m_latestSpecialSig = std::clamp(specialSignature, 0.0, 1.0);
    if (medalBurst && !m_latestMedalBurst) {
        m_medalBurstCount++;
    }
    m_latestMedalBurst = medalBurst;

    double nowSec = m_elapsedTimer.elapsed() / 1000.0;
    if (!m_scopeBuffer.empty() && nowSec <= m_scopeBuffer.back().timeSec) {
        nowSec = m_scopeBuffer.back().timeSec + 0.12;
    }
    double sigVal = std::max(m_latestAmmoActivity * 0.7, m_latestSpecialSig);
    double acVal = std::max(m_latestAcousticSubBass, m_latestAcousticSpecialProb * 0.85);
    m_scopeBuffer.push_back({nowSec, m_latestKillIntensity, sigVal, acVal, medalBurst, m_kazimirRemainingSec > 0.0});
    while (!m_scopeBuffer.empty() && (nowSec - m_scopeBuffer.front().timeSec) > m_scopeWindowSec) {
        m_scopeBuffer.pop_front();
    }
    int activeCount = 0;
    for (const auto &s : m_scopeBuffer) {
        if (s.killIntensity > 0.14) activeCount++;
    }
    m_combatDutyCyclePct = (activeCount * 100.0) / m_scopeBuffer.size();
    update();
}

void WavepacketChart::clearData()
{
    m_activeRound = 0;
    m_currentLapElapsedSec = 0.0;
    m_lastSpecialRound = 0;
    m_roundsSinceSpecial = 0;
    m_completedRoundsCount = 0;
    m_currentRoundIsSpecial = false;
    m_autoTriggeredThisRound = false;
    m_kazimirRemainingSec = 0.0;
    m_scopeBuffer.clear();
    m_medalBurstCount = 0;
    m_firstNormalsAvg = 0.0;
    m_recentNormalsAvg = 0.0;
    m_latestAcousticRms = 0.0;
    m_latestAcousticSubBass = 0.0;
    m_latestAcousticSpecialProb = 0.0;
    m_latestMagazineAmmo = -1;
    m_latestEssenceValue = -1;
    m_sessionTimer.restart();
    update();
}

void WavepacketChart::onTick()
{
    qint64 nowMs = m_elapsedTimer.elapsed();
    double dt = (nowMs - m_lastTickMs) / 1000.0;
    m_lastTickMs = nowMs;

    if (dt > 0.0 && dt < 1.0 && m_kazimirRemainingSec > 0.0) {
        m_kazimirRemainingSec = std::max(0.0, m_kazimirRemainingSec - dt);
    }

    double nowSec = nowMs / 1000.0;
    m_phase = nowSec * 4.0;

    // Push live combat & HUD telemetry sample (with subtle heartbeat carrier when idle)
    double killVal = m_latestKillIntensity;
    double sigVal = std::max(m_latestAmmoActivity * 0.7, m_latestSpecialSig);
    double acVal = std::max(m_latestAcousticSubBass, m_latestAcousticSpecialProb * 0.85);
    if (m_activeRound == 0 && killVal < 0.01 && sigVal < 0.01) {
        // Gentle standby radar baseline before stream/video starts
        killVal = 0.08 + 0.04 * std::sin(nowSec * 2.5);
        sigVal = 0.06 + 0.03 * std::cos(nowSec * 1.8);
        acVal = 0.05 + 0.02 * std::sin(nowSec * 3.1);
    }

    m_scopeBuffer.push_back({nowSec, killVal, sigVal, acVal, m_latestMedalBurst, m_kazimirRemainingSec > 0.0});
    while (!m_scopeBuffer.empty() && (nowSec - m_scopeBuffer.front().timeSec) > m_scopeWindowSec) {
        m_scopeBuffer.pop_front();
    }

    // Compute rolling combat duty cycle (% of recent window with active kill popups)
    if (!m_scopeBuffer.empty()) {
        int activeCount = 0;
        for (const auto &s : m_scopeBuffer) {
            if (s.killIntensity > 0.14) activeCount++;
        }
        m_combatDutyCyclePct = (activeCount * 100.0) / m_scopeBuffer.size();
    }

    update();
}

void WavepacketChart::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton) {
        if (m_pillTestKazimirRect.contains(event->pos())) {
            triggerKazimirCountdown(m_activeRound, true);
            event->accept();
            return;
        }
        if (m_pillTagSpecialRect.contains(event->pos())) {
            int targetRnd = (m_activeRound > 0) ? m_activeRound : 115;
            m_currentRoundIsSpecial = !m_currentRoundIsSpecial;
            if (m_currentRoundIsSpecial) {
                m_lastSpecialRound = targetRnd;
                m_roundsSinceSpecial = 0;
            }
            emit specialRoundTaggedManually(targetRnd);
            update();
            event->accept();
            return;
        }
        if (m_pillAlertModeRect.contains(event->pos())) {
            cycleAlertMode();
            event->accept();
            return;
        }
    }
    QWidget::mousePressEvent(event);
}

void WavepacketChart::mouseMoveEvent(QMouseEvent *event)
{
    if (m_pillTestKazimirRect.contains(event->pos()) ||
        m_pillTagSpecialRect.contains(event->pos()) ||
        m_pillAlertModeRect.contains(event->pos())) {
        setCursor(Qt::PointingHandCursor);
    } else {
        unsetCursor();
    }
    QWidget::mouseMoveEvent(event);
}

void WavepacketChart::paintEvent(QPaintEvent *)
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
    QFont baseFont = p.font();

    const bool kazimirActive = (m_kazimirRemainingSec > 0.0);
    const bool specialWindowOpen = (!kazimirActive && (m_roundsSinceSpecial >= 4 || m_currentRoundIsSpecial));

    // Top Banner: Rad-Hound Radar & 12s Kazimir Countdown
    int radarH = std::clamp(static_cast<int>(h * 0.33), 74, 122);
    QRect radarRect(pad, yCur, w - pad * 2, radarH);

    QColor borderCol = QColor(34, 197, 94, 175); // NVG Phosphor Green (Standard Horde)
    QColor bgTop = QColor(16, 21, 18, 248);
    QColor bgBot = QColor(13, 17, 15, 248);

    if (kazimirActive) {
        bool flash = (static_cast<int>(m_phase * 2.5) % 2 == 0);
        borderCol = flash ? QColor(244, 63, 94) : QColor(251, 191, 36);
        bgTop = flash ? QColor(69, 10, 25, 245) : QColor(45, 15, 22, 245);
        bgBot = QColor(22, 12, 16, 245);
    } else if (specialWindowOpen) {
        borderCol = QColor(229, 160, 13, 215); // Tactical Amber Warning
        bgTop = QColor(38, 26, 12, 242);
    }

    QLinearGradient radarGrad(radarRect.topLeft(), radarRect.bottomRight());
    radarGrad.setColorAt(0.0, bgTop);
    radarGrad.setColorAt(1.0, bgBot);
    p.setBrush(radarGrad);
    p.setPen(QPen(borderCol, kazimirActive ? 2.0 : 1.3));
    p.drawRoundedRect(radarRect, 6, 6);

    // Status Title inside Radar Banner
    QFont titleFont = baseFont;
    titleFont.setPointSize(8);
    titleFont.setBold(true);
    p.setFont(titleFont);

    QString radarStateStr;
    if (kazimirActive) {
        p.setPen(QColor(251, 191, 36));
        radarStateStr = QString::asprintf("🚨 RAD-HOUNDS INCOMING!  PRE-SPAWN DELAY: %.1fs LEFT", m_kazimirRemainingSec);
    } else if (specialWindowOpen) {
        p.setPen(QColor(251, 191, 36));
        radarStateStr = QString::asprintf("⚠️ SPECIAL WINDOW OPEN (%d RNDS SINCE R%d) — READY KAZIMIR!",
                                          m_roundsSinceSpecial,
                                          m_lastSpecialRound > 0 ? m_lastSpecialRound : 115);
    } else {
        p.setPen(QColor(16, 185, 129));
        QString lastSpStr = (m_lastSpecialRound > 0)
                                ? QString::asprintf("Last Special: R%d (%d/6 rnds)", m_lastSpecialRound, m_roundsSinceSpecial)
                                : QStringLiteral("Cadence: 1 Special / ~6 Rnds");
        radarStateStr = QStringLiteral("● HORDE RADAR: 0.1s RAMPAGE SPAWNS  |  %1").arg(lastSpStr);
    }
    p.drawText(QRect(radarRect.x() + 10, radarRect.y() + 5, radarRect.width() - 20, 16),
               Qt::AlignLeft | Qt::AlignVCenter, radarStateStr);

    // 12-Second Kazimir Tactical Reposition / Cadence Bar
    QRect cdBar(radarRect.x() + 10, radarRect.y() + 24, radarRect.width() - 20, 16);
    p.setBrush(QColor(18, 24, 20));
    p.setPen(QPen(QColor(46, 59, 50), 1));
    p.drawRoundedRect(cdBar, 4, 4);

    if (kazimirActive) {
        double frac = std::clamp(m_kazimirRemainingSec / m_kazimirTotalSec, 0.0, 1.0);
        int fw = std::max(6, static_cast<int>((cdBar.width() - 2) * frac));
        QRect fillRect(cdBar.x() + 1, cdBar.y() + 1, fw, cdBar.height() - 2);
        QLinearGradient cg(fillRect.topLeft(), fillRect.topRight());
        cg.setColorAt(0.0, QColor(244, 63, 94));
        cg.setColorAt(1.0, QColor(251, 191, 36));
        p.setBrush(cg);
        p.setPen(Qt::NoPen);
        p.drawRoundedRect(fillRect, 3, 3);

        p.setPen(QColor(255, 255, 255));
        p.drawText(cdBar, Qt::AlignCenter,
                   QString::asprintf("KAZIMIR CRAFT & REPOSITION WINDOW: %.1f s", m_kazimirRemainingSec));
    } else {
        double cadenceFrac = std::clamp(m_roundsSinceSpecial / 6.0, 0.0, 1.0);
        if (cadenceFrac > 0.01) {
            int fw = std::max(6, static_cast<int>((cdBar.width() - 2) * cadenceFrac));
            QRect fillRect(cdBar.x() + 1, cdBar.y() + 1, fw, cdBar.height() - 2);
            p.setBrush(specialWindowOpen ? QColor(229, 160, 13, 210) : QColor(34, 197, 94, 160));
            p.setPen(Qt::NoPen);
            p.drawRoundedRect(fillRect, 3, 3);
        }
        QFont bf = baseFont;
        bf.setPointSize(7);
        bf.setBold(true);
        p.setFont(bf);
        p.setPen(QColor(228, 235, 230));
        int nextSpMin = (m_lastSpecialRound > 0) ? (m_lastSpecialRound + 5) : (std::max(110, m_activeRound) + 1);
        int nextSpMax = nextSpMin + 2;
        p.drawText(cdBar, Qt::AlignCenter,
                   QString::asprintf("Next Expected Special (Rad-Hounds): R%d - R%d  |  10-12s Pre-Spawn Delay",
                                     nextSpMin, nextSpMax));
    }

    // Middle tactical cue line between progress bar and action pills
    if (radarH >= 82) {
        QFont cueFont = baseFont;
        cueFont.setPointSize(7);
        cueFont.setBold(kazimirActive);
        p.setFont(cueFont);
        p.setPen(kazimirActive ? QColor(254, 205, 211) : QColor(140, 158, 146));
        QString cueText = kazimirActive
            ? QStringLiteral("⚡ CRAFT KAZIMIR AT NEAREST TABLE & RELOAD BOTH LMGs BEFORE PACK SPAWNS!")
            : QStringLiteral("Audio Cues: Normal Flip Bip (988/1319 Hz) • Special Alarm + Voice Callout");
        p.drawText(QRect(radarRect.x() + 10, radarRect.y() + 43, radarRect.width() - 20, 14),
                   Qt::AlignLeft | Qt::AlignVCenter, cueText);
    }

    // Bottom of Radar Banner: Interactive Tactical Pill Buttons
    int pillY = radarRect.bottom() - 20;
    int pillH = 16;
    int px = radarRect.x() + 10;

    int wBtn1 = std::min(125, (radarRect.width() - 28) / 3);
    int wBtn2 = std::min(115, (radarRect.width() - 28) / 3);
    int wBtn3 = std::max(80, radarRect.width() - 20 - wBtn1 - wBtn2 - 8);

    m_pillTestKazimirRect = QRect(px, pillY, wBtn1, pillH);
    px += wBtn1 + 4;
    m_pillTagSpecialRect = QRect(px, pillY, wBtn2, pillH);
    px += wBtn2 + 4;
    m_pillAlertModeRect = QRect(px, pillY, wBtn3, pillH);

    auto drawActionPill = [&](const QRect &r, const QString &txt, const QColor &accent, bool highlighted) {
        p.setPen(QPen(accent, 1));
        p.setBrush(highlighted ? accent : QColor(24, 32, 27, 225));
        p.drawRoundedRect(r, 3, 3);
        QFont pf = baseFont;
        pf.setPointSize(6);
        pf.setBold(true);
        p.setFont(pf);
        p.setPen(highlighted ? QColor(10, 13, 11) : QColor(235, 242, 237));
        p.drawText(r, Qt::AlignCenter, txt);
    };

    drawActionPill(m_pillTestKazimirRect, QStringLiteral("🚨 12s KAZIMIR ALERT"),
                   QColor(244, 63, 94), kazimirActive);
    drawActionPill(m_pillTagSpecialRect,
                   QStringLiteral("🐕 TAG R%1 SPECIAL").arg(m_activeRound > 0 ? m_activeRound : 115),
                   QColor(229, 160, 13), m_currentRoundIsSpecial);
    drawActionPill(m_pillAlertModeRect, alertModeLabel(),
                   QColor(74, 222, 128), m_alertMode != AlertMode::Muted);

    yCur += radarH + 6;

    // Middle Canvas: Live Combat & Acoustic Stinger Scope
    int footerH = std::clamp(static_cast<int>(h * 0.22), 46, 68);
    int scopeH = std::max(55, h - yCur - footerH - pad - 6);
    QRect scopeRect(pad, yCur, w - pad * 2, scopeH);

    p.setBrush(QColor(9, 12, 10, 248));
    p.setPen(QPen(QColor(44, 56, 48), 1));
    p.drawRoundedRect(scopeRect, 6, 6);

    // Scope Header & Legend
    QFont sf = baseFont;
    sf.setPointSize(7);
    sf.setBold(true);
    p.setFont(sf);
    p.setPen(QColor(74, 222, 128));
    QString stingerStr = (m_latestAcousticSpecialProb > 0.01)
        ? QString::asprintf(" | Stinger: %.0f%%", m_latestAcousticSpecialProb * 100.0)
        : QString();
    p.drawText(QRect(scopeRect.x() + 8, scopeRect.y() + 3, scopeRect.width() - 16, 14),
               Qt::AlignLeft | Qt::AlignVCenter,
               QString::asprintf("LIVE COMBAT & ACOUSTIC STINGER SCOPE  (Duty: %.0f%%%s)",
                                 m_combatDutyCyclePct, stingerStr.toUtf8().constData()));

    p.setPen(QColor(229, 160, 13));
    p.drawText(QRect(scopeRect.x() + 8, scopeRect.y() + 3, scopeRect.width() - 16, 14),
               Qt::AlignRight | Qt::AlignVCenter,
               QStringLiteral("━ Kill/Ess   ━ Ammo/Fog   ┈ Audio Stinger"));

    int plotL = scopeRect.x() + 8;
    int plotR = scopeRect.right() - 8;
    int plotT = scopeRect.y() + 19;
    int plotB = scopeRect.bottom() - 6;
    int plotW = std::max(10, plotR - plotL);
    int plotH = std::max(10, plotB - plotT);

    // Subtle scope grid
    p.setPen(QPen(QColor(28, 37, 31), 1, Qt::DotLine));
    p.drawLine(plotL, plotT + plotH / 2, plotR, plotT + plotH / 2);
    for (int i = 1; i < 4; ++i) {
        int gx = plotL + (plotW * i) / 4;
        p.drawLine(gx, plotT, gx, plotB);
    }

    if (m_scopeBuffer.size() >= 2) {
        double nowSec = m_scopeBuffer.back().timeSec;
        double startSec = nowSec - m_scopeWindowSec;

        QPainterPath killPath;
        QPainterPath sigPath;
        QPainterPath acPath;
        bool first = true;

        for (const auto &pt : m_scopeBuffer) {
            double rx = std::clamp((pt.timeSec - startSec) / m_scopeWindowSec, 0.0, 1.0);
            double pxPt = plotL + rx * plotW;
            double pyKill = plotB - std::clamp(pt.killIntensity, 0.0, 1.0) * (plotH - 4);
            double pySig = plotB - std::clamp(pt.ammoAndFogSig, 0.0, 1.0) * (plotH - 4);
            double pyAc = plotB - std::clamp(pt.acousticStinger, 0.0, 1.0) * (plotH - 4);

            if (first) {
                killPath.moveTo(pxPt, pyKill);
                sigPath.moveTo(pxPt, pySig);
                acPath.moveTo(pxPt, pyAc);
                first = false;
            } else {
                killPath.lineTo(pxPt, pyKill);
                sigPath.lineTo(pxPt, pySig);
                acPath.lineTo(pxPt, pyAc);
            }

            if (pt.medalBurst) {
                p.setBrush(QColor(251, 191, 36));
                p.setPen(Qt::NoPen);
                p.drawEllipse(QPointF(pxPt, pyKill), 2.5, 2.5);
            }
        }

        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(QColor(163, 230, 53, 175), 1.3, Qt::DashLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawPath(acPath);

        p.setPen(QPen(QColor(229, 160, 13, 195), 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawPath(sigPath);

        p.setPen(QPen(QColor(74, 222, 128, 235), 2.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawPath(killPath);
    }

    yCur += scopeH + 6;

    // Bottom Footer: LMG Ammo Budget & Fatigue Guard
    QRect footRect(pad, yCur, w - pad * 2, std::max(36, h - yCur - pad));
    p.setBrush(QColor(16, 21, 18, 240));
    p.setPen(QPen(QColor(44, 56, 48), 1));
    p.drawRoundedRect(footRect, 6, 6);

    int refRnd = (m_activeRound > 0) ? m_activeRound : 115;
    int estRadHoundsHere = static_cast<int>(std::round(std::clamp(180.0 + std::max(0, refRnd - 50) * 2.4, 150.0, 2300.0)));
    int estLmgBullets = estRadHoundsHere * 2; // ~2 LMG rounds per Rad-Hound at high round

    qint64 sessSec = m_sessionTimer.elapsed() / 1000;
    QString sessTimeStr = QString::asprintf("%02lld:%02lld:%02lld",
                                            sessSec / 3600, (sessSec % 3600) / 60, sessSec % 60);

    bool paceSlowing = (m_firstNormalsAvg > 60.0 && m_recentNormalsAvg > m_firstNormalsAvg * 1.15);

    sf.setPointSize(7);
    sf.setBold(true);
    p.setFont(sf);
    bool lowMag = (m_latestMagazineAmmo >= 0 && m_latestMagazineAmmo < 250);
    p.setPen((estLmgBullets >= 1600 || lowMag) ? QColor(244, 63, 94) : QColor(229, 160, 13));
    QString magLiveStr = (m_latestMagazineAmmo >= 0)
        ? QString::asprintf("Live LMG Mag: %d%s | ", m_latestMagazineAmmo, lowMag ? " [LOW!]" : "")
        : QString();
    p.drawText(QRect(footRect.x() + 10, footRect.y() + 4, footRect.width() - 20, 14),
               Qt::AlignLeft | Qt::AlignVCenter,
               QString::asprintf("%sR%d WAVE EST: ~%d Hounds (~%d bullets | R700: ~2,000+)",
                                 magLiveStr.toUtf8().constData(), refRnd, estRadHoundsHere, estLmgBullets));

    sf.setBold(false);
    p.setFont(sf);
    p.setPen(paceSlowing ? QColor(251, 191, 36) : QColor(140, 158, 146));
    QString fatigueMsg = paceSlowing
        ? QString::asprintf("☕ FATIGUE GUARD: Session %s | Pace +%.0f%% slower — Break at next round flip!",
                            sessTimeStr.toUtf8().constData(),
                            ((m_recentNormalsAvg - m_firstNormalsAvg) * 100.0) / m_firstNormalsAvg)
        : QString::asprintf("☕ FATIGUE GUARD: Session %s | Tempo Optimal (Best pause: Rnd Start 10s Lull)",
                            sessTimeStr.toUtf8().constData());
    p.drawText(QRect(footRect.x() + 10, footRect.y() + 19, footRect.width() - 20, 14),
               Qt::AlignLeft | Qt::AlignVCenter, fatigueMsg);
}
