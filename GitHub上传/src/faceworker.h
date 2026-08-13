#pragma once

#include <QByteArray>
#include <QImage>
#include <QObject>
#include <QRect>

class FaceRecognizer;
class UserDb;

// 人脸推理工作线程：所有 AI 推理（检测/特征/比对）都在这个线程执行，
// 避免阻塞界面线程导致画面卡顿。结果通过信号回到界面线程。
class FaceWorker : public QObject {
    Q_OBJECT
public:
    enum Mode { Login = 0, Enroll = 1 };

    FaceWorker(FaceRecognizer* recognizer, UserDb* db);

public slots:
    // 只做人脸检测（用于预览画框）
    void detectFrame(const QImage& frame, quint64 requestId);
    // 检测 + 特征提取 + 比对：
    //  登录模式 threshold 为登录阈值；录入模式 enrollThreshold 为人脸唯一性阈值
    void recognizeFrame(const QImage& frame, int mode, float threshold,
                        float enrollThreshold, quint64 requestId);

signals:
    void detectionDone(quint64 requestId, bool found, QRect box);
    void recognitionDone(quint64 requestId, int mode, bool ok,
                         const QString& username, float similarity,
                         const QByteArray& embeddingBytes, const QString& message);

private:
    FaceRecognizer* recognizer_ = nullptr;
    UserDb* db_ = nullptr;
};
