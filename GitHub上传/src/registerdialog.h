#pragma once

#include <QDialog>

class QLineEdit;
class QPushButton;
class QLabel;
class QStackedWidget;
class FaceWidget;
class UserDb;

// 注册对话框：第一步填账号密码，第二步（可选）录入人脸
class RegisterDialog : public QDialog {
    Q_OBJECT
public:
    explicit RegisterDialog(UserDb* db, QWidget* parent = nullptr);

    QString username() const { return username_; }

private slots:
    void onRegisterOnly();
    void onRegisterWithFace();
    void onFaceEnrolled(const QString& username, const QByteArray& embeddingBytes);

private:
    QWidget* buildFormPage();
    QWidget* buildFacePage();
    void goToFacePage();
    bool validateAndCollect();  // 校验输入并保存到 username_/password_

    UserDb* db_ = nullptr;
    QLineEdit* usernameEdit_ = nullptr;
    QLineEdit* passwordEdit_ = nullptr;
    QLineEdit* confirmEdit_ = nullptr;
    QLabel* errorLabel_ = nullptr;
    QStackedWidget* stack_ = nullptr;
    FaceWidget* faceWidget_ = nullptr;
    QPushButton* finishButton_ = nullptr;
    QLabel* faceStatus_ = nullptr;

    QString username_;
    QString password_;
    bool faceSaved_ = false;
};
