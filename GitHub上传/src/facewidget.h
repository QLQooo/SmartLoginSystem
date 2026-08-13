#pragma once

#include <QByteArray>
#include <QCamera>
#include <QImage>
#include <QWidget>

class QLabel;
class QMediaCaptureSession;
class QPushButton;
class QThread;
class QTimer;
class QVideoSink;
class FaceRecognizer;
class FaceWorker;
class UserDb;

// 人脸识别控件：支持登录（自动比对 + 手动拍照）与人脸录入两种模式。
// 所有 AI 推理都在独立工作线程（FaceWorker）中执行，界面只负责预览和交互。
class FaceWidget : public QWidget {
    Q_OBJECT
public:
    enum Mode { LoginMode, EnrollMode };

    FaceWidget(Mode mode, FaceRecognizer* recognizer, UserDb* db, QWidget* parent = nullptr);
    ~FaceWidget() override;

    void start();   // 打开摄像头
    void stop();    // 关闭摄像头
    void setEnrollUser(const QString& username);

    // 人脸匹配阈值（余弦相似度）
    static constexpr float kSimilarityThreshold = 0.45f;
    // 人脸唯一性阈值（录入时与库内已有的人脸比对）
    static constexpr float kEnrollUniquenessThreshold = 0.45f;

signals:
    // 登录成功（自动识别或手动拍照）
    void loginSucceeded(const QString& username, float similarity);
    // 手动点击“拍照识别”后的结果（无论成败都发出，用于记录日志与提示）
    void loginManualResult(bool ok, const QString& username, float similarity,
                           const QString& message);
    // 人脸录入成功
    void faceEnrolled(const QString& username, const QByteArray& embeddingBytes);

private slots:
    void onFrame();
    void onAutoCheck();
    void onCaptureClicked();
    void onCameraErrorOccurred(QCamera::Error error, const QString& detail);
    void onDetectionDone(quint64 requestId, bool found, QRect box);
    void onRecognitionDone(quint64 requestId, int mode, bool ok,
                           const QString& username, float similarity,
                           const QByteArray& embeddingBytes, const QString& message);

private:
    void updatePreview();
    void requestRecognition(bool manual);

    Mode mode_;
    FaceRecognizer* recognizer_ = nullptr;
    UserDb* db_ = nullptr;
    QString enrollUser_;

    // 摄像头与预览
    QCamera* camera_ = nullptr;
    QMediaCaptureSession* session_ = nullptr;
    QVideoSink* sink_ = nullptr;
    QLabel* preview_ = nullptr;
    QLabel* status_ = nullptr;
    QPushButton* actionButton_ = nullptr;
    QTimer* autoTimer_ = nullptr;

    // 工作线程
    FaceWorker* worker_ = nullptr;
    QThread* workerThread_ = nullptr;
    quint64 requestCounter_ = 0;

    QImage latestFrame_;
    QRect faceBox_;       // 最近一次检测到的人脸框（原始帧坐标）
    bool hasFace_ = false;
    bool processing_ = false;
    bool detectPending_ = false;
    bool pendingManual_ = false;  // 当前这次识别是否由手动按钮触发
};
