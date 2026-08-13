#include "registerdialog.h"

#include <QCoreApplication>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QStackedWidget>
#include <QVBoxLayout>

#include "facewidget.h"
#include "facerecognizer.h"
#include "userdb.h"

RegisterDialog::RegisterDialog(UserDb* db, QWidget* parent)
    : QDialog(parent), db_(db) {
    setWindowTitle(QStringLiteral("注册账号"));
    setModal(true);
    setMinimumSize(620, 520);

    stack_ = new QStackedWidget(this);
    stack_->addWidget(buildFormPage());  // index 0
    stack_->addWidget(buildFacePage());  // index 1

    auto* layout = new QVBoxLayout(this);
    layout->addWidget(stack_);
}

QWidget* RegisterDialog::buildFormPage() {
    auto* page = new QWidget(this);
    page->setStyleSheet(
        "QLineEdit {"
        "  background-color: #161b27; border: 1px solid #2a3346; border-radius: 8px;"
        "  color: #e6edf3; padding: 10px 12px; font-size: 14px;"
        "}"
        "QLineEdit:focus { border-color: #2b6cb0; }"
        "QPushButton {"
        "  background-color: #2b6cb0; color: white; border: none; border-radius: 8px;"
        "  padding: 11px; font-size: 14px; font-weight: 600;"
        "}"
        "QPushButton:hover { background-color: #3182ce; }"
        "QPushButton#plainBtn {"
        "  background-color: transparent; color: #58a6ff; border: 1px solid #2a3346;"
        "  font-weight: 400;"
        "}"
        "QPushButton#plainBtn:hover { background-color: #161b27; }"
        "QLabel#err { color: #f85149; font-size: 13px; }");

    auto* title = new QLabel(QStringLiteral("注册新账号"), page);
    title->setStyleSheet("color: #e6edf3; font-size: 22px; font-weight: 700;");
    auto* subtitle = new QLabel(
        QStringLiteral("密码将使用 SHA-256 加盐加密存储；注册后可选录入人脸，用于“人脸识别登录”。"),
        page);
    subtitle->setStyleSheet("color: #6e7681; font-size: 13px;");
    subtitle->setWordWrap(true);

    usernameEdit_ = new QLineEdit(page);
    usernameEdit_->setPlaceholderText(QStringLiteral("用户名（唯一）"));
    passwordEdit_ = new QLineEdit(page);
    passwordEdit_->setPlaceholderText(QStringLiteral("密码"));
    passwordEdit_->setEchoMode(QLineEdit::Password);
    confirmEdit_ = new QLineEdit(page);
    confirmEdit_->setPlaceholderText(QStringLiteral("确认密码"));
    confirmEdit_->setEchoMode(QLineEdit::Password);

    auto* passwordHint = new QLabel(QStringLiteral("密码要求：至少 8 位，且必须同时包含字母和数字"), page);
    passwordHint->setStyleSheet("color: #6e7681; font-size: 12px;");

    errorLabel_ = new QLabel(page);
    errorLabel_->setObjectName(QStringLiteral("err"));
    errorLabel_->setWordWrap(true);
    errorLabel_->hide();

    auto* withFaceBtn = new QPushButton(QStringLiteral("注册并录入人脸（推荐）"), page);
    auto* onlyBtn = new QPushButton(QStringLiteral("仅注册账号"), page);
    onlyBtn->setObjectName(QStringLiteral("plainBtn"));

    auto* form = new QFormLayout;
    form->setVerticalSpacing(14);
    form->setHorizontalSpacing(16);
    form->addRow(QStringLiteral("用户名"), usernameEdit_);
    form->addRow(QStringLiteral("密  码"), passwordEdit_);
    form->addRow(QStringLiteral("确  认"), confirmEdit_);

    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(36, 32, 36, 32);
    layout->addWidget(title);
    layout->addWidget(subtitle);
    layout->addSpacing(24);
    layout->addLayout(form);
    layout->addWidget(passwordHint);
    layout->addWidget(errorLabel_);
    layout->addSpacing(12);
    layout->addWidget(withFaceBtn);
    layout->addWidget(onlyBtn);
    layout->addStretch(1);

    connect(withFaceBtn, &QPushButton::clicked, this, &RegisterDialog::onRegisterWithFace);
    connect(onlyBtn, &QPushButton::clicked, this, &RegisterDialog::onRegisterOnly);
    return page;
}

QWidget* RegisterDialog::buildFacePage() {
    auto* page = new QWidget(this);
    auto* title = new QLabel(QStringLiteral("人脸录入（可选，可跳过）"), page);
    title->setStyleSheet("color: #e6edf3; font-size: 18px; font-weight: 700;");
    title->setAlignment(Qt::AlignCenter);

    // FaceWidget 需要独立的识别器实例（与主窗口共享同一个即可）
    // 这里由外部传入——但对话框被 LoginWidget 创建，拿不到主窗口的识别器。
    // 简化方案：人脸录入在对话框内直接创建 FaceRecognizer。
    auto* recognizer = new FaceRecognizer();
    std::string err;
    const QString appDir = QCoreApplication::applicationDirPath();
    recognizer->init((appDir + QStringLiteral("/models/face_detection_yunet_2023mar.onnx")).toStdString(),
                     (appDir + QStringLiteral("/models/face_recognition_sface_2021dec.onnx")).toStdString(),
                     &err);

    faceWidget_ = new FaceWidget(FaceWidget::EnrollMode, recognizer, db_, page);
    faceStatus_ = new QLabel(page);
    faceStatus_->setAlignment(Qt::AlignCenter);
    faceStatus_->setStyleSheet("color: #8b949e; font-size: 13px;");
    faceStatus_->hide();

    finishButton_ = new QPushButton(QStringLiteral("完成"), page);
    finishButton_->setCursor(Qt::PointingHandCursor);
    finishButton_->setEnabled(false);
    finishButton_->setFixedWidth(160);

    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(20, 20, 20, 20);
    layout->addWidget(title);
    layout->addWidget(faceWidget_, 1);
    layout->addWidget(faceStatus_);
    layout->addWidget(finishButton_, 0, Qt::AlignHCenter);

    connect(faceWidget_, &FaceWidget::faceEnrolled, this, &RegisterDialog::onFaceEnrolled);
    connect(finishButton_, &QPushButton::clicked, this, &QDialog::accept);
    return page;
}

void RegisterDialog::goToFacePage() {
    stack_->setCurrentIndex(1);
    faceWidget_->setEnrollUser(username_);
    faceWidget_->start();
}

void RegisterDialog::onRegisterOnly() {
    if (!validateAndCollect()) return;
    QString err;
    if (!db_->registerUser(username_, password_, &err)) {
        errorLabel_->setText(err);
        errorLabel_->show();
        return;
    }
    accept();
}

void RegisterDialog::onRegisterWithFace() {
    // 先校验输入，账号等到人脸录入成功后再创建（人脸重复时不会留下半成品账号）
    if (!validateAndCollect()) return;
    goToFacePage();
}

void RegisterDialog::onFaceEnrolled(const QString& username, const QByteArray& embeddingBytes) {
    Q_UNUSED(username)
    // 人脸唯一性已由工作线程校验通过，这里才真正创建账号并保存人脸
    QString err;
    if (!db_->registerUser(username_, password_, &err)) {
        faceStatus_->setText(QStringLiteral("账号注册失败：%1").arg(err));
        faceStatus_->show();
        return;
    }
    std::vector<float> emb = UserDb::bytesToFloatVec(embeddingBytes);
    if (!db_->saveFaceEmbedding(username_, emb)) {
        faceStatus_->setText(QStringLiteral("人脸保存失败，请重试"));
        faceStatus_->show();
        return;
    }
    faceSaved_ = true;
    faceStatus_->setText(QStringLiteral("✅ 人脸已保存，点击“完成”结束注册"));
    faceStatus_->setStyleSheet("color: #3fb950; font-size: 13px;");
    faceStatus_->show();
    finishButton_->setEnabled(true);
    faceWidget_->stop();
}

bool RegisterDialog::validateAndCollect() {
    const QString name = usernameEdit_->text().trimmed();
    const QString pw = passwordEdit_->text();
    const QString confirm = confirmEdit_->text();

    if (name.isEmpty()) {
        errorLabel_->setText(QStringLiteral("用户名不能为空"));
        errorLabel_->show();
        return false;
    }
    if (pw != confirm) {
        errorLabel_->setText(QStringLiteral("两次输入的密码不一致"));
        errorLabel_->show();
        return false;
    }
    const QString policyErr = UserDb::passwordPolicyError(pw);
    if (!policyErr.isEmpty()) {
        errorLabel_->setText(policyErr);
        errorLabel_->show();
        return false;
    }
    username_ = name;
    password_ = pw;
    return true;
}
