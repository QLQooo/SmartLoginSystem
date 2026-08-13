#pragma once

#include <QWidget>

class QLineEdit;
class QPushButton;
class QLabel;
class UserDb;

// 账号密码登录面板
class LoginWidget : public QWidget {
    Q_OBJECT
public:
    explicit LoginWidget(UserDb* db, QWidget* parent = nullptr);

    void clearPassword();

signals:
    void loginSucceeded(const QString& username);

private slots:
    void onLoginClicked();
    void onRegisterClicked();

private:
    UserDb* db_ = nullptr;
    QLineEdit* usernameEdit_ = nullptr;
    QLineEdit* passwordEdit_ = nullptr;
    QLabel* errorLabel_ = nullptr;
};
