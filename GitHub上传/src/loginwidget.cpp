#include "loginwidget.h"

#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QVBoxLayout>

#include "registerdialog.h"
#include "slidercaptchadialog.h"
#include "userdb.h"

LoginWidget::LoginWidget(UserDb* db, QWidget* parent)
    : QWidget(parent), db_(db) {

    setStyleSheet(
        "QWidget#loginPanel { background-color: #0d1117; }"
        "QLabel#loginTitle { color: #e6edf3; font-size: 26px; font-weight: 700; }"
        "QLabel#loginSub { color: #6e7681; font-size: 13px; }"
        "QLineEdit {"
        "  background-color: #161b27; border: 1px solid #2a3346; border-radius: 8px;"
        "  color: #e6edf3; padding: 10px 12px; font-size: 14px;"
        "}"
        "QLineEdit:focus { border-color: #2b6cb0; }"
        "QLabel#formLabel { color: #8b949e; font-size: 13px; }"
        "QPushButton#loginBtn {"
        "  background-color: #2b6cb0; color: white; border: none; border-radius: 8px;"
        "  padding: 12px; font-size: 15px; font-weight: 600;"
        "}"
        "QPushButton#loginBtn:hover { background-color: #3182ce; }"
        "QPushButton#registerBtn {"
        "  background-color: transparent; color: #58a6ff; border: 1px solid #2a3346;"
        "  border-radius: 8px; padding: 10px; font-size: 13px;"
        "}"
        "QPushButton#registerBtn:hover { background-color: #161b27; }"
        "QLabel#errorLabel { color: #f85149; font-size: 13px; }");

    auto* panel = new QWidget(this);
    panel->setObjectName(QStringLiteral("loginPanel"));
    panel->setFixedWidth(420);

    auto* title = new QLabel(QStringLiteral("账号密码登录"), panel);
    title->setObjectName(QStringLiteral("loginTitle"));
    auto* subtitle = new QLabel(
        QStringLiteral("密码使用 SHA-256 加盐加密存储于本地 SQLite 数据库"), panel);
    subtitle->setObjectName(QStringLiteral("loginSub"));
    subtitle->setWordWrap(true);

    usernameEdit_ = new QLineEdit(panel);
    usernameEdit_->setPlaceholderText(QStringLiteral("请输入用户名"));
    passwordEdit_ = new QLineEdit(panel);
    passwordEdit_->setPlaceholderText(QStringLiteral("请输入密码"));
    passwordEdit_->setEchoMode(QLineEdit::Password);
    passwordEdit_->setClearButtonEnabled(true);

    errorLabel_ = new QLabel(panel);
    errorLabel_->setObjectName(QStringLiteral("errorLabel"));
    errorLabel_->setWordWrap(true);
    errorLabel_->hide();

    auto* loginBtn = new QPushButton(QStringLiteral("登 录"), panel);
    loginBtn->setObjectName(QStringLiteral("loginBtn"));
    loginBtn->setCursor(Qt::PointingHandCursor);
    loginBtn->setDefault(true);

    auto* registerBtn = new QPushButton(QStringLiteral("注册新账号（可同时录入人脸）"), panel);
    registerBtn->setObjectName(QStringLiteral("registerBtn"));
    registerBtn->setCursor(Qt::PointingHandCursor);

    auto* form = new QFormLayout;
    form->setHorizontalSpacing(16);
    form->setVerticalSpacing(14);
    form->addRow(QStringLiteral("用户名"), usernameEdit_);
    form->addRow(QStringLiteral("密  码"), passwordEdit_);

    auto* layout = new QVBoxLayout(panel);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(title);
    layout->addWidget(subtitle);
    layout->addSpacing(28);
    layout->addLayout(form);
    layout->addWidget(errorLabel_);
    layout->addSpacing(12);
    layout->addWidget(loginBtn);
    layout->addSpacing(8);
    layout->addWidget(registerBtn);

    auto* outer = new QVBoxLayout(this);
    outer->addStretch(1);
    outer->addWidget(panel, 0, Qt::AlignHCenter);
    outer->addStretch(2);

    connect(loginBtn, &QPushButton::clicked, this, &LoginWidget::onLoginClicked);
    connect(registerBtn, &QPushButton::clicked, this, &LoginWidget::onRegisterClicked);
    connect(passwordEdit_, &QLineEdit::returnPressed, this, &LoginWidget::onLoginClicked);
    connect(usernameEdit_, &QLineEdit::returnPressed, this, &LoginWidget::onLoginClicked);
}

void LoginWidget::clearPassword() {
    passwordEdit_->clear();
    errorLabel_->hide();
}

void LoginWidget::onLoginClicked() {
    const QString username = usernameEdit_->text().trimmed();
    const QString password = passwordEdit_->text();
    if (username.isEmpty() || password.isEmpty()) {
        errorLabel_->setText(QStringLiteral("请输入用户名和密码"));
        errorLabel_->show();
        return;
    }
    QString err;
    if (!db_->verifyPassword(username, password, &err)) {
        errorLabel_->setText(err);
        errorLabel_->show();
        db_->addLoginLog(username, QStringLiteral("账号密码"), false, err);
        return;
    }

    // AI 行为式滑块验证码（拖动拼图 + 行为轨迹分析）
    SliderCaptchaDialog captcha(this);
    if (captcha.exec() != QDialog::Accepted) {
        errorLabel_->setText(QStringLiteral("AI 行为验证未通过，请重试"));
        errorLabel_->show();
        db_->addLoginLog(username, QStringLiteral("账号密码"), false,
                         QStringLiteral("AI 行为验证未通过"));
        return;
    }

    db_->addLoginLog(username, QStringLiteral("账号密码"), true,
                     QStringLiteral("密码校验 + AI 行为验证通过"));
    emit loginSucceeded(username);
}

void LoginWidget::onRegisterClicked() {
    RegisterDialog dialog(db_, this);
    if (dialog.exec() == QDialog::Accepted) {
        errorLabel_->hide();
        usernameEdit_->setText(dialog.username());
        passwordEdit_->clear();
    }
}
