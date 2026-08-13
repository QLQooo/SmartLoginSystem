#include "faceworker.h"

#include "facerecognizer.h"
#include "userdb.h"

FaceWorker::FaceWorker(FaceRecognizer* recognizer, UserDb* db)
    : recognizer_(recognizer), db_(db) {}

void FaceWorker::detectFrame(const QImage& frame, quint64 requestId) {
    if (!recognizer_ || !recognizer_->isReady() || frame.isNull()) {
        emit detectionDone(requestId, false, QRect());
        return;
    }
    QImage bgr = frame.convertToFormat(QImage::Format_BGR888);
    auto faces = recognizer_->detect(bgr.constBits(), bgr.width(), bgr.height());
    if (faces.empty()) {
        emit detectionDone(requestId, false, QRect());
        return;
    }
    const FaceDet& f = faces.front();
    emit detectionDone(requestId, true, QRect(int(f.x), int(f.y), int(f.w), int(f.h)));
}

void FaceWorker::recognizeFrame(const QImage& frame, int mode, float threshold,
                                float enrollThreshold, quint64 requestId) {
    const auto fail = [&](const QString& message) {
        emit recognitionDone(requestId, mode, false, QString(), 0.f, QByteArray(), message);
    };

    if (!recognizer_ || !recognizer_->isReady() || !db_ || frame.isNull()) {
        fail(QStringLiteral("人脸模型未就绪"));
        return;
    }

    QImage bgr = frame.convertToFormat(QImage::Format_BGR888);
    auto faces = recognizer_->detect(bgr.constBits(), bgr.width(), bgr.height());
    if (faces.empty()) {
        fail(QStringLiteral("未检测到人脸，请调整位置和光线"));
        return;
    }

    std::vector<float> emb;
    if (!recognizer_->extractEmbedding(bgr.constBits(), bgr.width(), bgr.height(),
                                       faces.front(), emb)) {
        fail(QString::fromStdString(recognizer_->lastError()));
        return;
    }

    if (mode == Enroll) {
        // 人脸唯一性检查：一个人脸只能绑定一个账号
        QString existing;
        float sim = 0.f;
        if (db_->findBestFaceMatch(emb, enrollThreshold, &existing, &sim)) {
            emit recognitionDone(
                requestId, mode, false, existing, sim, QByteArray(),
                QStringLiteral("该人脸已注册过账号「%1」（相似度 %2%），"
                               "一个人脸只能绑定一个账号，本次注册已取消")
                    .arg(existing)
                    .arg(sim * 100.0, 0, 'f', 0));
            return;
        }
        emit recognitionDone(requestId, mode, true, QString(), 0.f,
                             UserDb::floatVecToBytes(emb), QString());
        return;
    }

    // 登录模式：与库中所有人比对（在工作线程内完成，不卡界面）
    QString matched;
    float similarity = 0.f;
    bool ok = db_->findBestFaceMatch(emb, threshold, &matched, &similarity);
    if (ok) {
        emit recognitionDone(requestId, mode, true, matched, similarity, QByteArray(),
                             QStringLiteral("相似度 %1").arg(similarity, 0, 'f', 2));
    } else {
        emit recognitionDone(requestId, mode, false, matched, similarity, QByteArray(),
                             QStringLiteral("未匹配到已注册人脸（最高相似度 %1）")
                                 .arg(similarity, 0, 'f', 2));
    }
}
