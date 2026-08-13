#include "facewidget.h"

#include <QApplication>
#include <QCamera>
#include <QHBoxLayout>
#include <QImage>
#include <QLabel>
#include <QMediaCaptureSession>
#include <QMediaDevices>
#include <QPainter>
#include <QPen>
#include <QPixmap>
#include <QPushButton>
#include <QThread>
#include <QTimer>
#include <QVBoxLayout>
#include <QVideoFrame>
#include <QVideoSink>

#include "facerecognizer.h"
#include "faceworker.h"
#include "userdb.h"

FaceWidget::FaceWidget(Mode mode, FaceRecognizer* recognizer, UserDb* db, QWidget* parent)
    : QWidget(parent), mode_(mode), recognizer_(recognizer), db_(db) {

    preview_ = new QLabel(this);
    preview_->setMinimumSize(480, 360);
    preview_->setAlignment(Qt::AlignCenter);
    preview_->setStyleSheet("background-color: #0d1117; color: #8b949e;");
    preview_->setText(QStringLiteral("正在启动摄像头…"));

    status_ = new QLabel(this);
    status_->setWordWrap(true);
    status_->setAlignment(Qt::AlignCenter);
    status_->setStyleSheet("color: #8b949e; font-size: 13px;");
    status_->setText(mode_ == LoginMode
                         ? QStringLiteral("请将人脸对准摄像头，识别到后自动登录；也可点击下方按钮手动拍照识别")
                         : QStringLiteral("请将人脸对准摄像头，然后点击“录入当前人脸”"));

    actionButton_ = new QPushButton(
        mode_ == LoginMode ? QStringLiteral("📷 拍照识别") : QStringLiteral("📸 录入当前人脸"), this);
    actionButton_->setCursor(Qt::PointingHandCursor);
    actionButton_->setMinimumHeight(40);

    auto* layout = new QVBoxLayout(this);
    layout->addWidget(preview_, 1);
    layout->addWidget(status_);
    layout->addWidget(actionButton_);
    layout->setContentsMargins(0, 0, 0, 0);

    connect(actionButton_, &QPushButton::clicked, this, &FaceWidget::onCaptureClicked);

    // 摄像头与视频接收
    camera_ = new QCamera(QMediaDevices::defaultVideoInput(), this);
    session_ = new QMediaCaptureSession(this);
    session_->setCamera(camera_);
    sink_ = new QVideoSink(this);
    session_->setVideoSink(sink_);
    connect(sink_, &QVideoSink::videoFrameChanged, this, &FaceWidget::onFrame);
    connect(camera_, &QCamera::errorOccurred, this, &FaceWidget::onCameraErrorOccurred);

    // 推理工作线程：所有检测/识别都在后台执行，界面不卡顿
    worker_ = new FaceWorker(recognizer_, db_);
    workerThread_ = new QThread(this);
    worker_->moveToThread(workerThread_);
    connect(worker_, &FaceWorker::detectionDone, this, &FaceWidget::onDetectionDone);
    connect(worker_, &FaceWorker::recognitionDone, this, &FaceWidget::onRecognitionDone);
    workerThread_->start();

    if (mode_ == LoginMode) {
        autoTimer_ = new QTimer(this);
        autoTimer_->setInterval(1500);
        connect(autoTimer_, &QTimer::timeout, this, &FaceWidget::onAutoCheck);
    }
}

FaceWidget::~FaceWidget() {
    stop();
    if (workerThread_) {
        workerThread_->quit();
        workerThread_->wait(3000);
    }
}

void FaceWidget::setEnrollUser(const QString& username) {
    enrollUser_ = username;
}

void FaceWidget::start() {
    if (!recognizer_ || !recognizer_->isReady()) {
        status_->setText(QStringLiteral("人脸模型未就绪：%1")
                             .arg(recognizer_ ? recognizer_->lastError().c_str() : QStringLiteral("未初始化")));
        preview_->setText(QStringLiteral("无法启动人脸识别"));
        return;
    }
    camera_->start();
    if (autoTimer_) autoTimer_->start();
    status_->setText(mode_ == LoginMode
                         ? QStringLiteral("请将人脸对准摄像头…")
                         : QStringLiteral("请将人脸对准摄像头，然后点击“录入当前人脸”"));
}

void FaceWidget::stop() {
    if (autoTimer_) autoTimer_->stop();
    camera_->stop();
}

void FaceWidget::onFrame() {
    if (!sink_->videoFrame().isValid()) return;
    QVideoFrame frame = sink_->videoFrame();
    if (!frame.map(QVideoFrame::ReadOnly)) return;
    QImage img = frame.toImage().copy();  // 复制一份，避免共享摄像头缓冲区
    frame.unmap();
    if (img.isNull()) return;

    latestFrame_ = img.convertToFormat(QImage::Format_RGB888).copy();
    updatePreview();

    // 检测画框：交给工作线程，且同一时刻只排一个任务，避免积压
    if (!detectPending_ && !processing_ && recognizer_ && recognizer_->isReady()) {
        detectPending_ = true;
        ++requestCounter_;
        QMetaObject::invokeMethod(worker_, "detectFrame", Qt::QueuedConnection,
                                  Q_ARG(QImage, latestFrame_),
                                  Q_ARG(quint64, requestCounter_));
    }
}

void FaceWidget::updatePreview() {
    if (latestFrame_.isNull()) return;
    QSize target = preview_->size();
    if (target.isEmpty()) target = latestFrame_.size();
    QImage scaled = latestFrame_.scaled(target, Qt::KeepAspectRatio, Qt::SmoothTransformation);

    if (hasFace_) {
        double sx = double(scaled.width()) / latestFrame_.width();
        double sy = double(scaled.height()) / latestFrame_.height();
        QRect box(int(faceBox_.x() * sx), int(faceBox_.y() * sy),
                  int(faceBox_.width() * sx), int(faceBox_.height() * sy));
        QPainter p(&scaled);
        p.setPen(QPen(QColor(0, 255, 100), 3));
        p.drawRect(box);
        p.end();
    }
    preview_->setPixmap(QPixmap::fromImage(scaled));
}

void FaceWidget::onDetectionDone(quint64 requestId, bool found, QRect box) {
    Q_UNUSED(requestId)
    detectPending_ = false;
    hasFace_ = found;
    faceBox_ = box;
}

void FaceWidget::requestRecognition(bool manual) {
    if (processing_ || latestFrame_.isNull() || !recognizer_ || !recognizer_->isReady())
        return;
    processing_ = true;
    pendingManual_ = manual;
    status_->setText(QStringLiteral("识别中…"));
    ++requestCounter_;
    const int mode = (mode_ == EnrollMode) ? FaceWorker::Enroll : FaceWorker::Login;
    QMetaObject::invokeMethod(worker_, "recognizeFrame", Qt::QueuedConnection,
                              Q_ARG(QImage, latestFrame_), Q_ARG(int, mode),
                              Q_ARG(float, kSimilarityThreshold),
                              Q_ARG(float, kEnrollUniquenessThreshold),
                              Q_ARG(quint64, requestCounter_));
}

void FaceWidget::onRecognitionDone(quint64 requestId, int mode, bool ok,
                                   const QString& username, float similarity,
                                   const QByteArray& embeddingBytes, const QString& message) {
    Q_UNUSED(requestId)
    processing_ = false;

    if (mode == FaceWorker::Enroll) {
        if (ok) {
            emit faceEnrolled(enrollUser_, embeddingBytes);
            status_->setText(QStringLiteral("✅ 人脸录入成功！"));
        } else {
            status_->setText(message);
        }
        return;
    }

    if (ok) {
        status_->setText(QStringLiteral("✅ 识别成功：%1（相似度 %2）")
                             .arg(username).arg(similarity, 0, 'f', 2));
        emit loginSucceeded(username, similarity);
    } else {
        status_->setText(message);
        if (pendingManual_)
            emit loginManualResult(false, username, similarity, message);
    }
    pendingManual_ = false;
}

void FaceWidget::onAutoCheck() {
    if (mode_ != LoginMode) return;
    if (hasFace_ && !processing_) requestRecognition(false);
}

void FaceWidget::onCaptureClicked() {
    requestRecognition(mode_ == LoginMode);
}

void FaceWidget::onCameraErrorOccurred(QCamera::Error error, const QString& detail) {
    Q_UNUSED(error)
    status_->setText(QStringLiteral("摄像头错误：%1").arg(detail));
    preview_->setText(QStringLiteral("摄像头不可用"));
}
