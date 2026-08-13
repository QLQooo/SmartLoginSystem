#pragma once

#include <QDialog>

class QLabel;
class QPushButton;
class SliderCaptchaWidget;

// AI 行为验证对话框：拖滑块完成拼图，通过后显示真人指数
class SliderCaptchaDialog : public QDialog {
    Q_OBJECT
public:
    explicit SliderCaptchaDialog(QWidget* parent = nullptr);

private slots:
    void onPassed(int humanScore);
    void onRefresh();

private:
    SliderCaptchaWidget* captcha_ = nullptr;
    QLabel* statusLabel_ = nullptr;
    QPushButton* refreshButton_ = nullptr;
};
