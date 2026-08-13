#include "userdb.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QRandomGenerator>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QThread>
#include <QVariant>

#include <cstring>

namespace {

const char* kDbConnection = "smart_login_conn";

QString sha256Hex(const QByteArray& data) {
    return QString::fromLatin1(QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex());
}

QString randomSalt() {
    QByteArray bytes;
    bytes.resize(8);
    for (int i = 0; i < 8; ++i)
        bytes[i] = char(QRandomGenerator::global()->bounded(256));
    return QString::fromLatin1(bytes.toHex());
}

}  // namespace

UserDb::UserDb(QObject* parent) : QObject(parent) {}

bool UserDb::open(const QString& dbPath) {
    if (open_) return true;
    dbPath_ = dbPath;
    QSqlDatabase db = QSqlDatabase::contains(kDbConnection)
                          ? QSqlDatabase::database(kDbConnection)
                          : QSqlDatabase::addDatabase("QSQLITE", kDbConnection);
    db.setDatabaseName(dbPath);
    if (!db.open()) {
        lastError_ = db.lastError().text();
        return false;
    }
    QSqlQuery query(db);
    const QStringList stmts = {
        QStringLiteral(
            "CREATE TABLE IF NOT EXISTS users("
            " id INTEGER PRIMARY KEY AUTOINCREMENT,"
            " username TEXT UNIQUE NOT NULL,"
            " salt TEXT NOT NULL,"
            " password_hash TEXT NOT NULL,"
            " face_embedding BLOB,"
            " created_at TEXT NOT NULL DEFAULT (datetime('now','localtime')))"),
        QStringLiteral(
            "CREATE TABLE IF NOT EXISTS login_logs("
            " id INTEGER PRIMARY KEY AUTOINCREMENT,"
            " username TEXT NOT NULL,"
            " method TEXT NOT NULL,"
            " success INTEGER NOT NULL,"
            " message TEXT,"
            " created_at TEXT NOT NULL DEFAULT (datetime('now','localtime')))"),
    };
    for (const QString& s : stmts) {
        if (!query.exec(s)) {
            lastError_ = query.lastError().text();
            return false;
        }
    }
    open_ = true;
    return true;
}

QSqlDatabase UserDb::connectionForThread() const {
    const QString name = QStringLiteral("smart_login_thr_%1")
                             .arg(quintptr(QThread::currentThreadId()), 0, 16);
    if (QSqlDatabase::contains(name)) return QSqlDatabase::database(name);
    QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), name);
    db.setDatabaseName(dbPath_);
    db.open();
    return db;
}

bool UserDb::registerUser(const QString& username, const QString& password, QString* err) {
    if (!open_) {
        if (err) *err = QStringLiteral("数据库未打开");
        return false;
    }
    if (username.trimmed().isEmpty()) {
        if (err) *err = QStringLiteral("用户名不能为空");
        return false;
    }
    if (password.isEmpty()) {
        if (err) *err = QStringLiteral("密码不能为空");
        return false;
    }
    const QString policyErr = passwordPolicyError(password);
    if (!policyErr.isEmpty()) {
        if (err) *err = policyErr;
        return false;
    }
    if (hasUser(username.trimmed())) {
        if (err) *err = QStringLiteral("该用户名已被注册");
        return false;
    }

    const QString salt = randomSalt();
    const QString hash = sha256Hex((salt + password).toUtf8());
    QSqlQuery query(QSqlDatabase::database(kDbConnection));
    query.prepare(QStringLiteral(
        "INSERT INTO users(username, salt, password_hash) VALUES(?, ?, ?)"));
    query.addBindValue(username.trimmed());
    query.addBindValue(salt);
    query.addBindValue(hash);
    if (!query.exec()) {
        if (err) *err = query.lastError().text();
        return false;
    }
    return true;
}

QString UserDb::passwordPolicyError(const QString& password) {
    if (password.size() < 8)
        return QStringLiteral("密码长度不能少于 8 位");
    bool hasLetter = false;
    bool hasNumber = false;
    for (QChar c : password) {
        if ((c >= QLatin1Char('a') && c <= QLatin1Char('z')) ||
            (c >= QLatin1Char('A') && c <= QLatin1Char('Z'))) {
            hasLetter = true;
        } else if (c >= QLatin1Char('0') && c <= QLatin1Char('9')) {
            hasNumber = true;
        }
    }
    if (!hasLetter || !hasNumber)
        return QStringLiteral("密码必须同时包含字母和数字");
    return QString();
}

bool UserDb::verifyPassword(const QString& username, const QString& password, QString* err) {
    if (!open_) {
        if (err) *err = QStringLiteral("数据库未打开");
        return false;
    }
    QSqlQuery query(QSqlDatabase::database(kDbConnection));
    query.prepare(QStringLiteral("SELECT salt, password_hash FROM users WHERE username = ?"));
    query.addBindValue(username.trimmed());
    if (!query.exec()) {
        if (err) *err = query.lastError().text();
        return false;
    }
    if (!query.next()) {
        if (err) *err = QStringLiteral("用户不存在");
        return false;
    }
    const QString salt = query.value(0).toString();
    const QString storedHash = query.value(1).toString();
    const QString calcHash = sha256Hex((salt + password).toUtf8());
    if (calcHash != storedHash) {
        if (err) *err = QStringLiteral("密码错误");
        return false;
    }
    return true;
}

bool UserDb::hasUser(const QString& username) const {
    if (!open_) return false;
    QSqlQuery query(QSqlDatabase::database(kDbConnection));
    query.prepare(QStringLiteral("SELECT 1 FROM users WHERE username = ?"));
    query.addBindValue(username.trimmed());
    return query.exec() && query.next();
}

bool UserDb::saveFaceEmbedding(const QString& username, const std::vector<float>& emb) {
    if (!open_ || emb.empty()) return false;
    QSqlQuery query(QSqlDatabase::database(kDbConnection));
    query.prepare(QStringLiteral("UPDATE users SET face_embedding = ? WHERE username = ?"));
    query.addBindValue(floatVecToBytes(emb));
    query.addBindValue(username.trimmed());
    return query.exec();
}

bool UserDb::getFaceEmbedding(const QString& username, std::vector<float>& emb) const {
    emb.clear();
    if (!open_) return false;
    QSqlQuery query(QSqlDatabase::database(kDbConnection));
    query.prepare(QStringLiteral("SELECT face_embedding FROM users WHERE username = ?"));
    query.addBindValue(username.trimmed());
    if (!query.exec() || !query.next()) return false;
    const QByteArray bytes = query.value(0).toByteArray();
    emb = bytesToFloatVec(bytes);
    return !emb.empty();
}

bool UserDb::findBestFaceMatch(const std::vector<float>& emb, float threshold,
                               QString* matchedUser, float* similarity) const {
    if (!open_ || emb.empty()) return false;
    QSqlQuery query(connectionForThread());
    query.prepare(QStringLiteral(
        "SELECT username, face_embedding FROM users WHERE face_embedding IS NOT NULL"));
    if (!query.exec()) return false;

    QString bestName;
    float bestScore = -2.f;
    while (query.next()) {
        const QString name = query.value(0).toString();
        std::vector<float> stored = bytesToFloatVec(query.value(1).toByteArray());
        if (stored.empty() || stored.size() != emb.size()) continue;
        double dot = 0;
        for (size_t i = 0; i < emb.size(); ++i) dot += double(emb[i]) * stored[i];
        float score = float(dot);
        if (score > bestScore) {
            bestScore = score;
            bestName = name;
        }
    }
    if (matchedUser) *matchedUser = bestName;
    if (similarity) *similarity = bestScore;
    return bestScore >= threshold;
}

void UserDb::addLoginLog(const QString& username, const QString& method, bool success,
                         const QString& message) {
    if (!open_) return;
    QSqlQuery query(QSqlDatabase::database(kDbConnection));
    query.prepare(QStringLiteral(
        "INSERT INTO login_logs(username, method, success, message) VALUES(?, ?, ?, ?)"));
    query.addBindValue(username);
    query.addBindValue(method);
    query.addBindValue(success ? 1 : 0);
    query.addBindValue(message);
    query.exec();
}

QVector<LogEntry> UserDb::loginLogs(int limit) const {
    QVector<LogEntry> result;
    if (!open_) return result;
    QSqlQuery query(QSqlDatabase::database(kDbConnection));
    query.prepare(QStringLiteral(
        "SELECT created_at, username, method, success, message FROM login_logs "
        "ORDER BY id DESC LIMIT ?"));
    query.addBindValue(limit);
    if (!query.exec()) return result;
    while (query.next()) {
        LogEntry e;
        e.time = query.value(0).toString();
        e.username = query.value(1).toString();
        e.method = query.value(2).toString();
        e.success = query.value(3).toInt() != 0;
        e.message = query.value(4).toString();
        result.append(e);
    }
    return result;
}

int UserDb::loginLogCount() const {
    if (!open_) return 0;
    QSqlQuery query(QSqlDatabase::database(kDbConnection));
    if (!query.exec(QStringLiteral("SELECT COUNT(*) FROM login_logs"))) return 0;
    return query.next() ? query.value(0).toInt() : 0;
}

QByteArray UserDb::floatVecToBytes(const std::vector<float>& v) {
    QByteArray bytes;
    bytes.resize(int(v.size()) * int(sizeof(float)));
    std::memcpy(bytes.data(), v.data(), size_t(v.size()) * sizeof(float));
    return bytes;
}

std::vector<float> UserDb::bytesToFloatVec(const QByteArray& bytes) {
    std::vector<float> v;
    if (bytes.size() % int(sizeof(float)) != 0) return v;
    v.resize(size_t(bytes.size()) / sizeof(float));
    std::memcpy(v.data(), bytes.constData(), size_t(bytes.size()));
    return v;
}
