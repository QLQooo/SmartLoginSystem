#pragma once

#include <QMainWindow>

class QStackedWidget;
class QPushButton;
class QLabel;
class LoginWidget;
class FaceWidget;
class LogDashboard;
class UserDb;
class FaceRecognizer;

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget* parent = nullptr);
    ~MainWindow() override;

private slots:
    void showAccountLogin();
    void showFaceLogin();
    void showLogs();
    void onLoginSucceeded(const QString& username);
    void onFaceLoginSucceeded(const QString& username, float similarity);
    void onFaceLoginManualResult(bool ok, const QString& username, float similarity,
                                 const QString& message);
    void logout();

private:
    QWidget* buildSidebar();
    QWidget* buildWelcomePage();

    UserDb* db_ = nullptr;
    FaceRecognizer* recognizer_ = nullptr;

    QStackedWidget* stack_ = nullptr;
    LoginWidget* loginWidget_ = nullptr;
    FaceWidget* faceWidget_ = nullptr;
    QPushButton* accountButton_ = nullptr;
    QPushButton* faceButton_ = nullptr;
    QLabel* welcomeLabel_ = nullptr;
    QString currentUser_;
};
