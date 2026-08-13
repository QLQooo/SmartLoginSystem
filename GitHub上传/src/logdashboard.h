#pragma once

#include <QDialog>

class QTableWidget;
class QLabel;
class QPushButton;
class UserDb;

// 登录日志仪表盘：表格展示 + 成功/失败统计
class LogDashboard : public QDialog {
    Q_OBJECT
public:
    explicit LogDashboard(UserDb* db, QWidget* parent = nullptr);

private slots:
    void refresh();

private:
    UserDb* db_ = nullptr;
    QTableWidget* table_ = nullptr;
    QLabel* summaryLabel_ = nullptr;
    QPushButton* refreshButton_ = nullptr;
};
