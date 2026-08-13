#include "slidercaptchawidget.h"

#include <QDateTime>
#include <QLinearGradient>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QRandomGenerator>
#include <QVBoxLayout>

namespace {

QColor randomColor(int minV = 90, int maxV = 220) {
    auto* rng = QRandomGenerator::global();
    return QColor(rng->bounded(minV, maxV), rng->bounded(minV, maxV), rng->bounded(minV, maxV));
}

}  // namespace

SliderCaptchaWidget::SliderCaptchaWidget(QWidget* parent) : QWidget(parent) {
    setFixedSize(kImageW + 20, kImageH + 62);
    setCursor(Qt::ArrowCursor);
    generate();
}

void SliderCaptchaWidget::refresh() {
    attempts_ = 0;
    passed_ = false;
    generate();
    update();
}

void SliderCaptchaWidget::generate() {
    auto* rng = QRandomGenerator::global();

    // 随机背景：渐变 + 彩色图形
    QPixmap bg(kImageW, kImageH);
    QPainter p(&bg);
    p.setRenderHint(QPainter::Antialiasing, true);
    QLinearGradient grad(0, 0, kImageW, kImageH);
    grad.setColorAt(0, randomColor(130, 220));
    grad.setColorAt(1, randomColor(100, 190));
    p.fillRect(bg.rect(), grad);
    for (int i = 0; i < 12; ++i) {
        p.setBrush(QColor(randomColor(60, 200).red(), randomColor(60, 200).green(),
                          randomColor(60, 200).blue(), 70));
        p.setPen(Qt::NoPen);
        const int kind = rng->bounded(3);
        const int x = rng->bounded(kImageW);
        const int y = rng->bounded(kImageH);
        if (kind == 0) {
            p.drawEllipse(QPoint(x, y), rng->bounded(12, 34), rng->bounded(12, 34));
        } else if (kind == 1) {
            p.drawRect(x, y, rng->bounded(20, 60), rng->bounded(12, 32));
        } else {
            p.drawLine(x, y, rng->bounded(kImageW), rng->bounded(kImageH));
        }
    }
    // 随机线条纹理
    p.setPen(QPen(QColor(255, 255, 255, 50), 1));
    for (int i = 0; i < 8; ++i) {
        p.drawLine(rng->bounded(kImageW), 0, rng->bounded(kImageW), kImageH);
    }

    // 缺口位置（背景坐标系内，保证滑块可到达）
    const int gapX = rng->bounded(0, kImageW - kGapSize + 1);
    const int gapY = rng->bounded(22, kImageH - kGapSize - 8);
    gapRect_ = QRect(gapX, gapY, kGapSize, kGapSize);

    // 先复制拼图块，再画缺口
    piece_ = bg.copy(gapRect_);
    p.fillRect(gapRect_, QColor(0, 0, 0, 100));
    p.setPen(QPen(QColor(255, 255, 255, 190), 2));
    p.drawRect(gapRect_);
    p.end();

    background_ = bg;
    pieceBgX_ = 0;
    trailX_.clear();
    trailTimes_.clear();
    update();
}

void SliderCaptchaWidget::paintEvent(QPaintEvent* event) {
    Q_UNUSED(event)
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    // 背景图 + 缺口
    p.drawPixmap(kImageLeft, kImageTop, background_);

    // 拼图块（跟随滑块移动）
    if (!passed_) {
        p.drawPixmap(kImageLeft + pieceBgX_, kImageTop + gapRect_.y(), piece_);
        p.setPen(QPen(QColor(255, 255, 255, 220), 2));
        p.drawRect(kImageLeft + pieceBgX_, kImageTop + gapRect_.y(), kGapSize, kGapSize);
    }

    // 滑块轨道
    const int trackY = kImageH + 28;
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(0x21, 0x2a, 0x3b));
    p.drawRoundedRect(QRect(kImageLeft, trackY, kImageW, 18), 9, 9);
    p.setBrush(QColor(0x2b, 0x6c, 0xb0));
    p.drawRoundedRect(QRect(kImageLeft, trackY, pieceBgX_ + kKnobW, 18), 9, 9);

    // 滑块按钮
    p.setBrush(QColor(0xe6, 0xed, 0xf3));
    p.drawRoundedRect(QRect(kImageLeft + pieceBgX_, trackY - 3, kKnobW, 24), 8, 8);
    p.setPen(QPen(QColor(0x2b, 0x6c, 0xb0), 2));
    const int cy = trackY + 9;
    const int knobLeft = kImageLeft + pieceBgX_;
    p.drawLine(knobLeft + 12, cy - 4, knobLeft + 18, cy);
    p.drawLine(knobLeft + 18, cy, knobLeft + 12, cy + 4);
    p.drawLine(knobLeft + 24, cy - 4, knobLeft + 30, cy);
    p.drawLine(knobLeft + 30, cy, knobLeft + 24, cy + 4);

}

void SliderCaptchaWidget::mousePressEvent(QMouseEvent* event) {
    if (passed_) return;
    const int trackY = kImageH + 28;
    const QRect knobRect(kImageLeft + pieceBgX_, trackY - 3, kKnobW, 24);
    if (!knobRect.contains(event->pos())) return;
    dragging_ = true;
    pressOffset_ = event->pos().x() - (kImageLeft + pieceBgX_);
    dragStartMs_ = QDateTime::currentMSecsSinceEpoch();
    trailX_.clear();
    trailTimes_.clear();
    trailX_.append(pieceBgX_);
    trailTimes_.append(dragStartMs_);
    setCursor(Qt::ClosedHandCursor);
}

void SliderCaptchaWidget::mouseMoveEvent(QMouseEvent* event) {
    if (!dragging_ || passed_) return;
    const int newX = qBound(0, event->pos().x() - pressOffset_ - kImageLeft,
                            kImageW - kGapSize);
    if (newX != pieceBgX_) {
        pieceBgX_ = newX;
        trailX_.append(pieceBgX_);
        trailTimes_.append(QDateTime::currentMSecsSinceEpoch());
        update();
    }
}

void SliderCaptchaWidget::mouseReleaseEvent(QMouseEvent* event) {
    Q_UNUSED(event)
    if (!dragging_ || passed_) return;
    dragging_ = false;
    setCursor(Qt::ArrowCursor);

    const int humanScore = analyzeTrail();
    if (qAbs(pieceBgX_ - gapRect_.x()) <= kTolerance) {
        passed_ = true;
        humanScore_ = humanScore;
        update();
        emit passed(humanScore_);
        return;
    }

    // 未对齐：提示并复位，超过次数重新生成
    ++attempts_;
    if (attempts_ >= kMaxAttempts) {
        refresh();
    } else {
        pieceBgX_ = 0;
        trailX_.clear();
        trailTimes_.clear();
        update();
    }
}

int SliderCaptchaWidget::analyzeTrail() const {
    if (trailX_.size() < 2) return 100;
    const qint64 duration = trailTimes_.last() - trailTimes_.first();
    int moveCount = 0;
    int reversals = 0;
    int pauses = 0;
    int maxSpeed = 0;
    int prevDir = 0;

    for (int i = 1; i < trailX_.size(); ++i) {
        const int dx = trailX_[i] - trailX_[i - 1];
        if (dx == 0) continue;
        ++moveCount;
        const int dir = dx > 0 ? 1 : -1;
        if (prevDir != 0 && dir != prevDir) ++reversals;
        prevDir = dir;

        const qint64 dt = trailTimes_[i] - trailTimes_[i - 1];
        if (dt > 120) ++pauses;
        if (dt > 0) maxSpeed = qMax(maxSpeed, qAbs(dx) * 1000 / int(dt));
    }

    int score = 100;
    if (duration < 300) score -= 30;          // 太快，疑似机器
    if (moveCount <= 3) score -= 30;          // 轨迹过于直线
    if (reversals == 0) score -= 10;          // 无任何回撤
    if (pauses == 0) score -= 10;             // 无停顿
    if (maxSpeed > 2500) score -= 10;         // 瞬时速度异常
    if (duration > 15000) score -= 20;        // 过慢，异常等待
    return qBound(0, score, 100);
}
