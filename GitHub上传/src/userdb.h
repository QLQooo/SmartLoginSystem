#pragma once

#include <QByteArray>
#include <QObject>
#include <QSqlDatabase>
#include <QString>
#include <QVector>

#include <vector>

struct LogEntry {
    QString time;
    QString username;
    QString method;
    bool success = false;
    QString message;
};

// 用户数据库：SQLite 存储用户信息 + 登录日志
// 密码使用 盐 + SHA-256 加密存储，人脸特征以 BLOB 本地存储
class UserDb : public QObject {
    Q_OBJECT
public:
    explicit UserDb(QObject* parent = nullptr);

    // 打开数据库并建表；失败返回 false
    bool open(const QString& dbPath);
    bool isOpen() const { return open_; }
    const QString& lastError() const { return lastError_; }

    // 账号注册：成功返回 true；重名/失败时通过 err 返回原因
    bool registerUser(const QString& username, const QString& password, QString* err = nullptr);

    // 密码规则校验：至少 8 位且同时包含字母和数字；符合返回空字符串
    static QString passwordPolicyError(const QString& password);

    // 账号密码校验
    bool verifyPassword(const QString& username, const QString& password, QString* err = nullptr);

    bool hasUser(const QString& username) const;

    // 人脸特征存取（128 个 float -> BLOB）
    bool saveFaceEmbedding(const QString& username, const std::vector<float>& emb);
    bool getFaceEmbedding(const QString& username, std::vector<float>& emb) const;

    // 在所有已录入人脸的用户中找相似度最高者
    bool findBestFaceMatch(const std::vector<float>& emb, float threshold,
                           QString* matchedUser, float* similarity) const;

    // 登录日志
    void addLoginLog(const QString& username, const QString& method, bool success,
                     const QString& message);
    QVector<LogEntry> loginLogs(int limit = 300) const;
    int loginLogCount() const;

    static QByteArray floatVecToBytes(const std::vector<float>& v);
    static std::vector<float> bytesToFloatVec(const QByteArray& bytes);

private:
    QSqlDatabase connectionForThread() const;  // 每个线程独立连接
    bool open_ = false;
    QString lastError_;
    QString dbPath_;
};
