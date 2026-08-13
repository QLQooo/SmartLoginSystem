#pragma once

#include <QVector>
#include <QWidget>

class QLabel;
class QMouseEvent;
class QPaintEvent;

// AI 行为式滑块验证码：
//  - 拼图式滑块：拖动滑块，使拼图块与背景上的缺口对齐
//  - AI 行为分析：记录拖动轨迹（时长、速度、停顿、回撤），计算"真人指数"
class SliderCaptchaWidget : public QWidget {
    Q_OBJECT
public:
    explicit SliderCaptchaWidget(QWidget* parent = nullptr);

    void refresh();  // 重新生成一张拼图

signals:
    void passed(int humanScore);  // 验证通过（humanScore 为真人指数 0-100）

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;

private:
    void generate();
    int analyzeTrail() const;  // 行为轨迹分析，返回真人指数

    static constexpr int kImageW = 320;
    static constexpr int kImageH = 160;
    static constexpr int kImageLeft = 10;   // 背景图在控件里的水平偏移
    static constexpr int kImageTop = 10;    // 背景图在控件里的垂直偏移
    static constexpr int kGapSize = 56;
    static constexpr int kKnobW = 44;
    static constexpr int kTolerance = 8;
    static constexpr int kMaxAttempts = 3;

    QPixmap background_;
    QPixmap piece_;
    QRect gapRect_;
    int pieceBgX_ = 0;        // 拼图块在背景坐标系中的水平位置（0 ~ 宽-块宽）

    bool dragging_ = false;
    int pressOffset_ = 0;     // 按下点相对滑块中心的偏移
    int attempts_ = 0;
    bool passed_ = false;
    int humanScore_ = 100;  // 最近一次通过的真人指数

    // 拖动轨迹
    QVector<int> trailX_;
    QVector<qint64> trailTimes_;
    qint64 dragStartMs_ = 0;
};
