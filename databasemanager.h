#ifndef DATABASEMANAGER_H
#define DATABASEMANAGER_H

#include <QDateTime>
#include <QList>
#include <QObject>
#include <QRect>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QSqlQueryModel>

class DatabaseManager : public QObject {
    Q_OBJECT

public:
    explicit DatabaseManager(QObject *parent = nullptr);
    ~DatabaseManager() override;

    bool initLocalDatabase(const QString &passwordOrKey = QString());
    bool openExistingDatabase(const QString &dbPath = QString(), const QString &passwordOrKey = QString());
    static QString findExistingDatabaseFile();

    bool connectRemote(const QString &driver, const QString &host, int port,
                       const QString &dbName, const QString &user, const QString &password);
    void disconnectDatabase();
    bool isConnected() const;
    QString databaseFilePath() const { return m_dbFilePath; }

    bool authenticateUser(const QString &username, const QString &password);
    bool changePassword(const QString &username, const QString &newPassword);
    bool userExists(const QString &username) const;
    bool createUser(const QString &username, const QString &password, const QString &role = QStringLiteral("admin"));

    QString currentUser() const;
    QString currentRole() const;
    static void setCurrentUser(const QString &user, const QString &role = QStringLiteral("admin"));

    static QString hashPassword(const QString &password, const QString &salt);
    static QString generateSalt();
    static QByteArray encryptData(const QByteArray &plainText, const QString &passphrase);
    static QByteArray decryptData(const QByteArray &cipherText, const QString &passphrase);

    int startSession(const QString &feedMode, const QString &sourcePath,
                     const QString &modelPath, const QRect &roi, const QString &digitMode);
    void updateSessionSource(const QString &feedMode, const QString &sourcePath,
                             const QRect &roi, const QString &digitMode);
    void endSession();
    int currentSessionId() const { return m_currentSessionId; }

    struct RoundTelemetryRecord {
        int roundNumber = 0;
        QString roundLabel;
        double durationSec = 0.0;
        double deltaPrevSec = 0.0;
        double cumulativeRunSec = 0.0;
        double aiConfidence = 0.0;
        QString digitMode = QStringLiteral("Auto");
        int roiX = 1684;
        int roiY = 29;
        int roiW = 189;
        int roiH = 130;
        QString feedMode = QStringLiteral("LiveCamera");
        QString sourceName;
        qint64 videoPosMs = 0;
        double playbackSpeed = 1.0;
        double gpuTempC = 0.0;
        double gpuUtilPct = 0.0;
        int vramUsedMb = 0;
        QDateTime timestamp = QDateTime::currentDateTime();
    };

    bool logRoundDetailed(const RoundTelemetryRecord &rec);
    bool logRound(int roundNumber, double durationSec, const QDateTime &timestamp = QDateTime::currentDateTime());
    void saveRoundToCsv(int roundNumber, double durationSec, const QString &csvPath);

    bool logGpuSnapshot(const QString &gpuName, double tempC, double fanPct, double utilPct,
                        int memUsedMb, int memTotalMb, int currentRound, int cameraFps,
                        const QString &internalIp, const QString &externalIp);
    bool logSystemEvent(const QString &category, const QString &message);
    bool logAuthAudit(const QString &username, const QString &eventType,
                      const QString &role, const QString &details);

    struct VaultStats {
        int highestRound = 0;
        double fastestNormalSec = 0.0;
        double fastestSpecialSec = 0.0;
        int totalRounds = 0;
        int totalSessions = 0;
        int totalCheckpoints = 0;
        double avgAiConfidence = 0.0;
        qint64 dbSizeBytes = 0;
    };

    struct RoundVaultEntry {
        int id = 0;
        int sessionId = 0;
        int roundNumber = 0;
        double durationSec = 0.0;
        double deltaPrevSec = 0.0;
        double aiConfidence = 0.0;
        double gpuTempC = 0.0;
        QString feedMode;
        QString timestamp;
    };

    struct SessionSummaryEntry {
        int id = 0;
        QString feedMode;
        QString sourcePath;
        int startRound = 0;
        int highestRound = 0;
        int roundsCompleted = 0;
        double avgDurationSec = 0.0;
        double fastestRoundSec = 0.0;
        QString startedAt;
    };

    struct CheckpointEntry {
        int id = 0;
        int sessionId = 0;
        int roundNumber = 0;
        int essence = -1;
        int lmgAmmo = -1;
        int targetRound = 1000;
        double etaSec = 0.0;
        double gpuTempC = 0.0;
        QString note;
        QString timestamp;
    };

    VaultStats queryVaultStats() const;
    QList<RoundVaultEntry> queryVaultRounds(const QString &filterMode = QStringLiteral("recent"),
                                            int sessionId = -1, int limit = 200) const;
    QList<SessionSummaryEntry> querySessions(int limit = 60) const;
    bool saveCheckpoint(int roundNumber, int essence, int lmgAmmo, int targetRound,
                        double etaSec, double gpuTempC, const QString &note);
    QList<CheckpointEntry> queryCheckpoints(int limit = 60) const;
    bool exportRoundsToCsv(const QString &filePath, int sessionId = -1) const;
    bool optimizeDatabase();

    QString databaseSummary() const;

    bool setIteration(int iterations);
    int iteration() const { return m_iteration; }

    int generateSampleData(int count, qint64 *elapsedMs = nullptr);
    QSqlQueryModel *loadTableData();
    bool dropTable();

    struct DbRoundRecord {
        int roundNumber = 0;
        double durationSec = 0.0;
        QDateTime timestamp;
    };
    QList<DbRoundRecord> loadRoundRecords();
    QList<DbRoundRecord> loadRoundRecordsForSession(int sessionId);

signals:
    void logMessage(const QString &msg);
    void progressUpdated(int percent);

private:
    bool ensureSchemaAndSeedAdmin();

    QSqlDatabase m_db;
    QString m_dbFilePath = QStringLiteral("coffeebreak.db");
    int m_iteration = 8;
    int m_currentSessionId = 0;
    QString m_connectionName = QStringLiteral("cb_connection");
    inline static QString s_currentUser = QStringLiteral("admin");
    inline static QString s_currentRole = QStringLiteral("admin");
};

#endif // DATABASEMANAGER_H
