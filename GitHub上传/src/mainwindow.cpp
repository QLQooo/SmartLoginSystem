#include "mainwindow.h"

#include <QApplication>
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QStandardPaths>
#include <QStackedWidget>
#include <QStatusBar>
#include <QVBoxLayout>

#include "facewidget.h"
#include "facerecognizer.h"
#include "loginwidget.h"
#include "logdashboard.h"
#include "userdb.h"

MainWindow::MainWindow(QWidget* parent) : QMainWindow(parent) {
    setWindowTitle(QStringLiteral("智能登录认证系统"));
    resize(1024, 640);
    setMinimumSize(900, 560);

    const QString appDir = QCoreApplication::applicationDirPath();

    // 数据库：固定在用户数据目录，保证从 Qt Creator 或 exe 运行都共享同一份数据
    db_ = new UserDb(this);
    const QString dbDir =
        QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dbDir);
    const QString dbPath = dbDir + QStringLiteral("/login.db");

    // 迁移旧数据：如果新位置还没有数据库，而 exe 旁边存在旧数据库，则复制过来
    const QString legacyDb = appDir + QStringLiteral("/data/login.db");
    if (!QFile::exists(dbPath) && QFile::exists(legacyDb))
        QFile::copy(legacyDb, dbPath);

    if (!db_->open(dbPath)) {
        QMessageBox::critical(this, QStringLiteral("数据库错误"), db_->lastError());
    }

    // 人脸识别器
    recognizer_ = new FaceRecognizer();
    std::string err;
    if (!recognizer_->init((appDir + QStringLiteral("/models/face_detection_yunet_2023mar.onnx")).toStdString(),
                           (appDir + QStringLiteral("/models/face_recognition_sface_2021dec.onnx")).toStdString(),
                           &err)) {
        // 不阻塞启动：人脸登录页会提示具体错误
        statusBar()->showMessage(QStringLiteral("人脸识别初始化失败：%1").arg(QString::fromStdString(err)), 10000);
    } else {
        statusBar()->showMessage(QStringLiteral("人脸识别就绪（ONNX Runtime %1）")
                                     .arg(QString::fromStdString(FaceRecognizer::runtimeVersion())), 5000);
    }

    // 主布局
    auto* central = new QWidget(this);
    auto* rootLayout = new QHBoxLayout(central);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    rootLayout->setSpacing(0);

    rootLayout->addWidget(buildSidebar());

    stack_ = new QStackedWidget(this);
    loginWidget_ = new LoginWidget(db_, this);
    faceWidget_ = new FaceWidget(FaceWidget::LoginMode, recognizer_, db_, this);
    stack_->addWidget(loginWidget_);                 // index 0
    stack_->addWidget(faceWidget_);                  // index 1
    stack_->addWidget(buildWelcomePage());           // index 2
    rootLayout->addWidget(stack_, 1);

    setCentralWidget(central);

    connect(loginWidget_, &LoginWidget::loginSucceeded, this, &MainWindow::onLoginSucceeded);
    connect(faceWidget_, &FaceWidget::loginSucceeded,
            this, &MainWindow::onFaceLoginSucceeded);
    connect(faceWidget_, &FaceWidget::loginManualResult,
            this, &MainWindow::onFaceLoginManualResult);

    showAccountLogin();
}

MainWindow::~MainWindow() {
    if (faceWidget_) faceWidget_->stop();
    delete recognizer_;
}

QWidget* MainWindow::buildSidebar() {
    auto* sidebar = new QWidget(this);
    sidebar->setObjectName(QStringLiteral("sidebar"));
    sidebar->setFixedWidth(240);
    sidebar->setStyleSheet(
        "#sidebar { background-color: #161b27; border-right: 1px solid #232a3a; }"
        "QLabel#appTitle { color: #e6edf3; font-size: 19px; font-weight: 700; }"
        "QLabel#appSubtitle { color: #6e7681; font-size: 12px; }"
        "QPushButton[nav='true'] {"
        "  color: #c9d1d9; background: transparent; border: none;"
        "  text-align: left; padding: 12px 18px; font-size: 14px; border-radius: 8px;"
        "}"
        "QPushButton[nav='true']:hover { background: #212a3b; }"
        "QPushButton[nav='true']:checked { background: #2b6cb0; color: white; font-weight: 600; }"
        "QPushButton#logBtn {"
        "  color: #8b949e; background: #1b2230; border: 1px solid #2a3346;"
        "  border-radius: 8px; padding: 10px; font-size: 13px;"
        "}"
        "QPushButton#logBtn:hover { background: #232c3d; color: #c9d1d9; }");

    auto* title = new QLabel(QStringLiteral("🔐 智能登录认证系统"), sidebar);
    title->setObjectName(QStringLiteral("appTitle"));
    title->setWordWrap(true);
    auto* subtitle = new QLabel(QStringLiteral("账号密码 · 人脸识别 · AI 本地推理"), sidebar);
    subtitle->setObjectName(QStringLiteral("appSubtitle"));

    accountButton_ = new QPushButton(QStringLiteral("👤 账号密码登录"), sidebar);
    accountButton_->setProperty("nav", true);
    accountButton_->setCheckable(true);
    accountButton_->setCursor(Qt::PointingHandCursor);

    faceButton_ = new QPushButton(QStringLiteral("🙂 人脸识别登录"), sidebar);
    faceButton_->setProperty("nav", true);
    faceButton_->setCheckable(true);
    faceButton_->setCursor(Qt::PointingHandCursor);

    auto* logButton = new QPushButton(QStringLiteral("📊 登录日志仪表盘"), sidebar);
    logButton->setObjectName(QStringLiteral("logBtn"));
    logButton->setCursor(Qt::PointingHandCursor);

    auto* version = new QLabel(QStringLiteral("Qt %1").arg(QString::fromLatin1(qVersion())), sidebar);
    version->setStyleSheet("color: #484f58; font-size: 11px;");
    version->setAlignment(Qt::AlignCenter);

    auto* layout = new QVBoxLayout(sidebar);
    layout->setContentsMargins(18, 24, 18, 18);
    layout->setSpacing(12);
    layout->addWidget(title);
    layout->addWidget(subtitle);
    layout->addSpacing(18);
    layout->addWidget(accountButton_);
    layout->addWidget(faceButton_);
    layout->addStretch(1);
    layout->addWidget(logButton);
    layout->addWidget(version);

    connect(accountButton_, &QPushButton::clicked, this, &MainWindow::showAccountLogin);
    connect(faceButton_, &QPushButton::clicked, this, &MainWindow::showFaceLogin);
    connect(logButton, &QPushButton::clicked, this, &MainWindow::showLogs);
    return sidebar;
}

QWidget* MainWindow::buildWelcomePage() {
    auto* page = new QWidget(this);
    page->setStyleSheet(
        "QWidget { background-color: #0d1117; }"
        "QLabel#welcomeIcon { font-size: 64px; }"
        "QLabel#welcomeText { color: #e6edf3; font-size: 24px; font-weight: 600; }"
        "QLabel#welcomeDetail { color: #8b949e; font-size: 14px; }");

    auto* icon = new QLabel(QStringLiteral("🎉"), page);
    icon->setObjectName(QStringLiteral("welcomeIcon"));
    icon->setAlignment(Qt::AlignCenter);
    welcomeLabel_ = new QLabel(page);
    welcomeLabel_->setObjectName(QStringLiteral("welcomeText"));
    welcomeLabel_->setAlignment(Qt::AlignCenter);
    auto* detail = new QLabel(page);
    detail->setObjectName(QStringLiteral("welcomeDetail"));
    detail->setAlignment(Qt::AlignCenter);
    detail->setText(QStringLiteral("登录成功，已记录到登录日志。"));

    auto* logoutBtn = new QPushButton(QStringLiteral("退出登录"), page);
    logoutBtn->setCursor(Qt::PointingHandCursor);
    logoutBtn->setFixedSize(160, 42);

    auto* layout = new QVBoxLayout(page);
    layout->addStretch(2);
    layout->addWidget(icon);
    layout->addSpacing(8);
    layout->addWidget(welcomeLabel_);
    layout->addWidget(detail);
    layout->addSpacing(24);
    layout->addWidget(logoutBtn, 0, Qt::AlignHCenter);
    layout->addStretch(3);

    connect(logoutBtn, &QPushButton::clicked, this, &MainWindow::logout);
    return page;
}

void MainWindow::showAccountLogin() {
    accountButton_->setChecked(true);
    faceButton_->setChecked(false);
    faceWidget_->stop();
    stack_->setCurrentIndex(0);
    loginWidget_->clearPassword();
}

void MainWindow::showFaceLogin() {
    accountButton_->setChecked(false);
    faceButton_->setChecked(true);
    stack_->setCurrentIndex(1);
    faceWidget_->start();
}

void MainWindow::showLogs() {
    LogDashboard dialog(db_, this);
    dialog.exec();
}

void MainWindow::onLoginSucceeded(const QString& username) {
    currentUser_ = username;
    faceWidget_->stop();
    welcomeLabel_->setText(QStringLiteral("欢迎回来，%1").arg(username));
    stack_->setCurrentIndex(2);
    statusBar()->showMessage(
        QStringLiteral("%1 于 %2 登录成功")
            .arg(username)
            .arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"))));
}

void MainWindow::onFaceLoginSucceeded(const QString& username, float similarity) {
    db_->addLoginLog(username, QStringLiteral("人脸识别"), true,
                     QStringLiteral("相似度 %1").arg(similarity, 0, 'f', 2));
    onLoginSucceeded(username);
}

void MainWindow::onFaceLoginManualResult(bool ok, const QString& username, float similarity,
                                         const QString& message) {
    // 手动拍照识别失败时记录日志并提示；成功由 onFaceLoginSucceeded 统一记录
    if (!ok) {
        db_->addLoginLog(username.isEmpty() ? QStringLiteral("—") : username,
                         QStringLiteral("人脸识别"), false, message);
        QMessageBox::warning(this, QStringLiteral("登录失败"), message);
    }
}

void MainWindow::logout() {
    currentUser_.clear();
    showAccountLogin();
}
