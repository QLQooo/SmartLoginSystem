#include "slidercaptchadialog.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QTimer>
#include <QVBoxLayout>

#include "slidercaptchawidget.h"

SliderCaptchaDialog::SliderCaptchaDialog(QWidget* parent) : QDialog(parent) {
    setWindowTitle(QStringLiteral("AI 行为验证"));
    setModal(true);
    setFixedSize(380, 300);
    setStyleSheet(
        "QDialog { background-color: #0d1117; }"
        "QLabel#capTitle { color: #e6edf3; font-size: 16px; font-weight: 700; }"
        "QLabel#capStatus { color: #8b949e; font-size: 13px; }"
        "QLabel#capPassed { color: #3fb950; font-size: 13px; font-weight: 600; }"
        "QPushButton {"
        "  background-color: #2b6cb0; color: white; border: none; border-radius: 6px;"
        "  padding: 8px 18px; font-size: 13px;"
        "}"
        "QPushButton:hover { background-color: #3182ce; }"
        "QPushButton:disabled { background-color: #212a3b; color: #6e7681; }"
        "QPushButton#plainBtn {"
        "  background-color: transparent; color: #58a6ff; border: 1px solid #2a3346;"
        "}"
        "QPushButton#plainBtn:hover { background-color: #161b27; }");

    auto* title = new QLabel(QStringLiteral("🧩 AI 行为验证"), this);
    title->setObjectName(QStringLiteral("capTitle"));

    statusLabel_ = new QLabel(QStringLiteral("请按住滑块向右拖动，使拼图块与缺口对齐"), this);
    statusLabel_->setObjectName(QStringLiteral("capStatus"));
    statusLabel_->setWordWrap(true);

    captcha_ = new SliderCaptchaWidget(this);

    refreshButton_ = new QPushButton(QStringLiteral("换一张"), this);
    refreshButton_->setObjectName(QStringLiteral("plainBtn"));
    refreshButton_->setCursor(Qt::PointingHandCursor);

    auto* buttonRow = new QHBoxLayout;
    buttonRow->addWidget(refreshButton_);
    buttonRow->addStretch(1);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(20, 18, 20, 18);
    layout->addWidget(title);
    layout->addWidget(statusLabel_);
    layout->addSpacing(8);
    layout->addWidget(captcha_, 0, Qt::AlignHCenter);
    layout->addStretch(1);
    layout->addLayout(buttonRow);

    connect(captcha_, &SliderCaptchaWidget::passed, this, &SliderCaptchaDialog::onPassed);
    connect(refreshButton_, &QPushButton::clicked, this, &SliderCaptchaDialog::onRefresh);
}

void SliderCaptchaDialog::onPassed(int humanScore) {
    statusLabel_->setObjectName(QStringLiteral("capPassed"));
    statusLabel_->setStyleSheet("color: #3fb950; font-size: 13px; font-weight: 600;");
    statusLabel_->setText(
        QStringLiteral("✅ 验证通过（AI 行为分析：真人指数 %1%）").arg(humanScore));
    refreshButton_->setEnabled(false);
    // 与主流滑块验证一致：显示“验证通过”后自动关闭弹窗
    QTimer::singleShot(900, this, &QDialog::accept);
}

void SliderCaptchaDialog::onRefresh() {
    captcha_->refresh();
    statusLabel_->setObjectName(QStringLiteral("capStatus"));
    statusLabel_->setStyleSheet("color: #8b949e; font-size: 13px;");
    statusLabel_->setText(QStringLiteral("请按住滑块向右拖动，使拼图块与缺口对齐"));
    refreshButton_->setEnabled(true);
}
