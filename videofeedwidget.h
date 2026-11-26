#ifndef VIDEOFEEDWIDGET_H
#define VIDEOFEEDWIDGET_H

#include <QWidget>
#include <QImage>
#ifdef QT_MULTIMEDIA_LIB
#include <QCamera>
#include <QMediaCaptureSession>
#include <QMediaPlayer>
#include <QAudioOutput>
#include <QVideoSink>
#include <QVideoFrame>
#endif
#include <QTimer>
#include <QElapsedTimer>
#include <QMutex>
#include <QFileInfo>
#include <QMouseEvent>
#include <QProcess>
#include <QSettings>
#include <vector>
#include "eagleeye_classifier.h"
#include "dshow_capture.h"

struct AudioSpectrumSlice {
    double rms = 0.0;
    double subBass = 0.0;  // 30-150 Hz Rad-Hound stinger sub-bass drone
    double lowMid = 0.0;   // 150-500 Hz round-transition choral/riff band
    double midHigh = 0.0;  // 500-2500 Hz Rampage gunfire/zombie combat band
};

class VideoFeedWidget : public QWidget {
    Q_OBJECT

public:
    enum class FeedMode {
        LiveCamera,
        VideoFile
    };

    explicit VideoFeedWidget(QWidget *parent = nullptr);
    ~VideoFeedWidget() override;

    QSize sizeHint() const override;

    bool initCamera(const QString &preferredDeviceName = QStringLiteral("OBS Virtual Camera"));
    void setEagleEyeClassifier(EagleEyeClassifier *classifier);

    // Video File Playback & Analysis API
    bool openVideoFile(const QString &filePath);
    void play();
    void pause();
    void stop();
    void seek(qint64 positionMs);
    void setPlaybackRate(qreal rate);
    qreal playbackRate() const { return m_playbackRate; }

    bool isVideoPlaying() const;
    bool isVideoFileLoaded() const;
    FeedMode feedMode() const { return m_feedMode; }
    bool isLiveCameraMode() const { return m_feedMode == FeedMode::LiveCamera; }
    void switchToLiveCamera();

    qint64 videoPosition() const { return m_videoPositionMs; }
    qint64 videoDuration() const { return m_videoDurationMs; }
    QString currentVideoPath() const { return m_currentVideoPath; }

    void setRoi(int x, int y, int w, int h);
    QRect roi() const;

    DigitMode digitMode() const { return m_digitMode; }
    void setDigitMode(DigitMode mode);
    void setRoiPreset(DigitMode mode);
    void resetRoiToDefault();

    int currentRound() const { return m_lastRound; }
    float lastConfidence() const { return m_lastConfidence; }
    int cameraFps() const { return m_cameraFps; }
    double currentLapElapsedSec() const;

    void setOverlayEnabled(bool enabled) { m_showOverlay = enabled; update(); }
    bool isOverlayEnabled() const { return m_showOverlay; }

    void setSecondaryHudOverlayEnabled(bool enabled) { m_showSecondaryHudRois = enabled; update(); }
    bool isSecondaryHudOverlayEnabled() const { return m_showSecondaryHudRois; }

    // Phase 2: Secondary HUD OCR (Essence & Magazine Ammo) + Acoustic Stinger Detector
    static int readHudEssence(const QImage &frame);
    static int readHudMagazineAmmo(const QImage &frame);
    double evaluateAcousticSpecialStinger(qint64 roundStartPosMs) const;
    int lastEssenceValue() const { return m_lastEssenceValue; }
    int lastMagazineAmmo() const { return m_lastMagazineAmmo; }
    double lastAcousticSpecialProb() const { return m_lastAcousticSpecialProb; }

    void setStreamingActive(bool active);
    bool isStreamingActive() const { return m_streamingActive; }

    void setTargetFps(int fps);
    int targetFps() const;

signals:
    void roundDetected(int roundNumber, const QString &roundStr, double durationSec);
    void lapProgressChanged(int currentRound, double elapsedSec);
    void statusMessage(const QString &msg);
    void frameCaptured(int fps);
    void videoPositionChanged(qint64 positionMs, qint64 durationMs);
    void videoDurationChanged(qint64 durationMs);
    void playbackStateChanged(bool isPlaying);
    void feedModeChanged(bool isLiveCamera);
    void digitModeChanged(DigitMode mode);
    void roiChanged(const QRect &roi);
    void combatTelemetryUpdated(double killIntensity, double ammoActivity,
                                double specialSignature, bool medalBurst);
    void phase2TelemetryUpdated(int essenceValue, int magazineAmmo,
                                double acousticRms, double acousticSubBass,
                                double acousticSpecialProb);

protected:
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void contextMenuEvent(QContextMenuEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;

private slots:
#ifdef QT_MULTIMEDIA_LIB
    void onVideoFrameChanged(const QVideoFrame &frame);
#endif
    void onDirectShowFrame(const QImage &image);
    void onInferenceTimer();
    void onScreenCaptureFallback();

private:
    FeedMode m_feedMode = FeedMode::LiveCamera;

    DirectShowCapture *m_dshowCapture = nullptr;
#ifdef QT_MULTIMEDIA_LIB
    QCamera *m_camera = nullptr;
    QMediaCaptureSession *m_captureSession = nullptr;
    QVideoSink *m_videoSink = nullptr;

    QMediaPlayer *m_player = nullptr;
    QAudioOutput *m_audioOutput = nullptr;
#endif
    QString m_currentVideoPath;
    qint64 m_videoPositionMs = 0;
    qint64 m_videoDurationMs = 0;
    qreal m_playbackRate = 1.0;
    qint64 m_lastRoundStartPosMs = 0;

    EagleEyeClassifier *m_classifier = nullptr;

    QImage m_currentFrame;
    QMutex m_frameMutex;

    // ROI coordinates based on 1920x1080 resolution
    int m_roiX = 1684;
    int m_roiY = 29;
    int m_roiW = 189;
    int m_roiH = 130;

    int m_lastRound = 0;
    QString m_lastRoundStr = QStringLiteral("-");
    float m_lastConfidence = 0.0f;

    // Debouncing buffer to prevent single-frame lighting/glitch false triggers
    int m_candidateRound = 0;
    QString m_candidateRoundStr;
    int m_candidateCount = 0;

    QElapsedTimer m_lapTimer;
    QElapsedTimer m_fpsTimer;
    int m_frameCount = 0;
    int m_cameraFps = 0;

    QTimer m_inferenceTimer;
    QTimer m_fallbackTimer;

    bool m_cameraActive = false;
    bool m_streamingActive = true;
    bool m_showOverlay = true;
    bool m_liveBlinkState = true;
    QTimer m_blinkTimer;

    enum class DragHandle {
        None,
        Move,
        TopLeft,
        Top,
        TopRight,
        Right,
        BottomRight,
        Bottom,
        BottomLeft,
        Left
    };

    QRect calculateTargetRect() const;
    QRect roiScreenRect() const;
    DragHandle hitTest(const QPoint &pos) const;
    void updateCursorForHandle(DragHandle handle);
    void loadSettings();
    void saveSettings();

    DigitMode m_digitMode = DigitMode::Auto;
    DragHandle m_dragHandle = DragHandle::None;
    DragHandle m_hoverHandle = DragHandle::None;
    QPoint m_dragStartMousePos;
    QRect m_dragStartRoi;

    // HUD Pill button hit areas
    QRect m_pillAutoRect;
    QRect m_pill1DRect;
    QRect m_pill2DRect;
    QRect m_pill3DRect;

    // Phase 2: Secondary HUD OCR & Background Acoustic Stinger Indexer
    void startBackgroundAudioIndexing(const QString &filePath);
    void processIncomingAudioPcm(const QByteArray &pcmBytes);

    bool m_showSecondaryHudRois = true;
    int m_lastEssenceValue = -1;
    int m_lastMagazineAmmo = -1;
    double m_lastAcousticRms = 0.0;
    double m_lastAcousticSubBass = 0.0;
    double m_lastAcousticSpecialProb = 0.0;

    QProcess *m_audioExtractProc = nullptr;
    QByteArray m_pcmRemainder;
    std::vector<AudioSpectrumSlice> m_audioTimeline; // 5 Hz (200ms per slice)
    double m_iirLp30 = 0.0;
    double m_iirLp150 = 0.0;
    double m_iirLp500 = 0.0;
};

#endif // VIDEOFEEDWIDGET_H
