#include <gtest/gtest.h>
#include "databasemanager.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QSqlDatabase>
#include <QTemporaryDir>

class DatabaseManagerTest : public ::testing::Test {
protected:
    void SetUp() override {
        ASSERT_TRUE(m_tempDir.isValid());
        m_originalDir = QDir::currentPath();
        QDir::setCurrent(m_tempDir.path());
    }

    void TearDown() override {
        {
            DatabaseManager db;
            db.disconnectDatabase();
        }
        if (QSqlDatabase::contains(QStringLiteral("cb_connection"))) {
            QSqlDatabase::removeDatabase(QStringLiteral("cb_connection"));
        }
        QDir::setCurrent(m_originalDir);
    }

    QTemporaryDir m_tempDir;
    QString m_originalDir;
};

TEST_F(DatabaseManagerTest, SaltGenerationLengthAndRandomness) {
    QString salt1 = DatabaseManager::generateSalt();
    QString salt2 = DatabaseManager::generateSalt();

    EXPECT_EQ(salt1.length(), 32);
    EXPECT_EQ(salt2.length(), 32);
    EXPECT_NE(salt1, salt2);
}

TEST_F(DatabaseManagerTest, PasswordHashingConsistencyAndSeparation) {
    QString saltA = QStringLiteral("0123456789abcdef0123456789abcdef");
    QString saltB = QStringLiteral("fedcba9876543210fedcba9876543210");
    QString pass1 = QStringLiteral("Formula1LapTimer");
    QString pass2 = QStringLiteral("Formula2LapTimer");

    QString hash1 = DatabaseManager::hashPassword(pass1, saltA);
    QString hash1_repeat = DatabaseManager::hashPassword(pass1, saltA);
    QString hashDifferentSalt = DatabaseManager::hashPassword(pass1, saltB);
    QString hashDifferentPass = DatabaseManager::hashPassword(pass2, saltA);

    EXPECT_EQ(hash1.length(), 64);
    EXPECT_EQ(hash1, hash1_repeat);
    EXPECT_NE(hash1, hashDifferentSalt);
    EXPECT_NE(hash1, hashDifferentPass);
}

TEST_F(DatabaseManagerTest, Aes256EncryptDecryptRoundtrip) {
    QByteArray plainText = "Telemetry packet telemetry_id=9843 speed=284.5 km/h lap=14";
    QString passphrase = QStringLiteral("SuperSecretPassphrase2026!");

    QByteArray encrypted = DatabaseManager::encryptData(plainText, passphrase);
    ASSERT_FALSE(encrypted.isEmpty());
    EXPECT_NE(encrypted, plainText);

    QByteArray decrypted = DatabaseManager::decryptData(encrypted, passphrase);
    EXPECT_EQ(decrypted, plainText);
}

TEST_F(DatabaseManagerTest, Aes256DecryptWithWrongKeyOrCorruptedData) {
    QByteArray plainText = "Confidential telemetry data";
    QString correctKey = QStringLiteral("CorrectKey");
    QString wrongKey = QStringLiteral("WrongKey");

    QByteArray encrypted = DatabaseManager::encryptData(plainText, correctKey);
    ASSERT_FALSE(encrypted.isEmpty());

    QByteArray decryptedWrongKey = DatabaseManager::decryptData(encrypted, wrongKey);
    EXPECT_NE(decryptedWrongKey, plainText);

    QByteArray corrupted = encrypted.left(10);
    QByteArray decryptedCorrupted = DatabaseManager::decryptData(corrupted, correctKey);
    EXPECT_TRUE(decryptedCorrupted.isEmpty());
}

TEST_F(DatabaseManagerTest, IterationLimits) {
    DatabaseManager db;
    EXPECT_EQ(db.iteration(), 8);

    EXPECT_TRUE(db.setIteration(100));
    EXPECT_EQ(db.iteration(), 100);

    EXPECT_FALSE(db.setIteration(0));
    EXPECT_FALSE(db.setIteration(-1));
    EXPECT_FALSE(db.setIteration(2000000));
}

TEST_F(DatabaseManagerTest, DatabaseInitAndDefaultAdmin) {
    DatabaseManager db;
    EXPECT_FALSE(db.isConnected());

    ASSERT_TRUE(db.initLocalDatabase());
    EXPECT_TRUE(db.isConnected());

    EXPECT_TRUE(db.userExists(QStringLiteral("admin")));
    EXPECT_TRUE(db.authenticateUser(QStringLiteral("admin"), QStringLiteral("admin")));
    EXPECT_FALSE(db.authenticateUser(QStringLiteral("admin"), QStringLiteral("wrongpassword")));
    EXPECT_FALSE(db.authenticateUser(QStringLiteral("nonexistent"), QStringLiteral("admin")));
}

TEST_F(DatabaseManagerTest, UserCreationAndAuthenticationFlow) {
    DatabaseManager db;
    ASSERT_TRUE(db.initLocalDatabase());

    QString username = QStringLiteral("telemetry_operator");
    QString password = QStringLiteral("HighSpeedPass#2026");

    EXPECT_FALSE(db.userExists(username));
    ASSERT_TRUE(db.createUser(username, password, QStringLiteral("engineer")));
    EXPECT_TRUE(db.userExists(username));

    EXPECT_TRUE(db.authenticateUser(username, password));
    EXPECT_FALSE(db.authenticateUser(username, QStringLiteral("invalidPass")));

    QString newPassword = QStringLiteral("UpdatedPass#2027");
    ASSERT_TRUE(db.changePassword(username, newPassword));

    EXPECT_FALSE(db.authenticateUser(username, password));
    EXPECT_TRUE(db.authenticateUser(username, newPassword));
}

TEST_F(DatabaseManagerTest, LogRoundExecution) {
    DatabaseManager db;
    ASSERT_TRUE(db.initLocalDatabase());

    EXPECT_TRUE(db.logRound(1, 84.321));
    EXPECT_TRUE(db.logRound(2, 83.910));
}

TEST_F(DatabaseManagerTest, StrictLoginBlockedWhenDatabaseMissingOrDisconnected) {
    DatabaseManager db;
    EXPECT_FALSE(db.openExistingDatabase(QStringLiteral("non_existent_coffeebreak.db")));
    EXPECT_FALSE(db.isConnected());
    EXPECT_FALSE(db.authenticateUser(QStringLiteral("admin"), QStringLiteral("admin")));

    ASSERT_TRUE(db.initLocalDatabase());
    EXPECT_TRUE(db.authenticateUser(QStringLiteral("admin"), QStringLiteral("admin")));
    db.disconnectDatabase();
    EXPECT_FALSE(db.isConnected());
    EXPECT_FALSE(db.authenticateUser(QStringLiteral("admin"), QStringLiteral("admin")));
}

TEST_F(DatabaseManagerTest, ComprehensiveTelemetrySchemaAndVaultQueries) {
    DatabaseManager db;
    ASSERT_TRUE(db.initLocalDatabase());
    ASSERT_TRUE(db.authenticateUser(QStringLiteral("admin"), QStringLiteral("admin")));

    int sid = db.startSession(
        QStringLiteral("VideoFile"),
        QStringLiteral("sample_gameplay.mp4"),
        QStringLiteral("eagle_eye_model.pth"),
        QRect(1684, 29, 189, 130),
        QStringLiteral("Auto"));
    EXPECT_GT(sid, 0);

    DatabaseManager::RoundTelemetryRecord recNormal;
    recNormal.roundNumber = 112;
    recNormal.roundLabel = QStringLiteral("112");
    recNormal.durationSec = 128.5;
    recNormal.deltaPrevSec = 0.0;
    recNormal.cumulativeRunSec = 128.5;
    recNormal.aiConfidence = 0.99;
    recNormal.digitMode = QStringLiteral("Auto");
    recNormal.feedMode = QStringLiteral("VideoFile");
    recNormal.sourceName = QStringLiteral("sample_gameplay.mp4");
    recNormal.gpuTempC = 64.0;
    recNormal.gpuUtilPct = 42.0;
    recNormal.vramUsedMb = 4120;
    EXPECT_TRUE(db.logRoundDetailed(recNormal));

    DatabaseManager::RoundTelemetryRecord recSpecial = recNormal;
    recSpecial.roundNumber = 115;
    recSpecial.roundLabel = QStringLiteral("115");
    recSpecial.durationSec = 58.2;
    recSpecial.deltaPrevSec = -70.3;
    recSpecial.aiConfidence = 0.97;
    EXPECT_TRUE(db.logRoundDetailed(recSpecial));

    EXPECT_TRUE(db.saveCheckpoint(115, 42500, 400, 1000, 39600.0, 63.0, QStringLiteral("Coffee break stint")));

    EXPECT_TRUE(db.logGpuSnapshot(
        QStringLiteral("NVIDIA GeForce RTX 3090 Ti"), 64.0, 55.0, 42.0,
        4120, 24564, 115, 60,
        QStringLiteral("192.168.1.100"), QStringLiteral("203.0.113.10")));
    EXPECT_TRUE(db.logSystemEvent(QStringLiteral("AI"), QStringLiteral("Round 115 completed")));

    auto stats = db.queryVaultStats();
    EXPECT_EQ(stats.totalRounds, 2);
    EXPECT_EQ(stats.highestRound, 115);
    EXPECT_EQ(stats.totalCheckpoints, 1);
    EXPECT_DOUBLE_EQ(stats.fastestNormalSec, 128.5);
    EXPECT_DOUBLE_EQ(stats.fastestSpecialSec, 58.2);

    auto specials = db.queryVaultRounds(QStringLiteral("special"));
    ASSERT_EQ(specials.size(), 1);
    EXPECT_EQ(specials[0].roundNumber, 115);

    auto checkpoints = db.queryCheckpoints();
    ASSERT_EQ(checkpoints.size(), 1);
    EXPECT_EQ(checkpoints[0].roundNumber, 115);
    EXPECT_EQ(checkpoints[0].note, QStringLiteral("Coffee break stint"));

    auto sessionRounds = db.loadRoundRecordsForSession(sid);
    ASSERT_EQ(sessionRounds.size(), 2);

    QString csvOut = QStringLiteral("vault_export.csv");
    EXPECT_TRUE(db.exportRoundsToCsv(csvOut, sid));
    EXPECT_TRUE(QFile::exists(csvOut));

    EXPECT_TRUE(db.optimizeDatabase());

    QString summary = db.databaseSummary();
    EXPECT_TRUE(summary.contains(QStringLiteral("roundsTable: 2")));
    EXPECT_TRUE(summary.contains(QStringLiteral("run_checkpoints: 1")));
}
