#include "logdashboard.h"

#include <QColor>
#include <QDateTime>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>

#include "userdb.h"

LogDashboard::LogDashboard(UserDb* db, QWidget* parent)
    : QDialog(parent), db_(db) {
    setWindowTitle(QStringLiteral("登录日志仪表盘"));
    resize(760, 480);

    setStyleSheet(
        "QDialog { background-color: #0d1117; }"
        "QLabel#title { color: #e6edf3; font-size: 18px; font-weight: 700; }"
        "QLabel#summary { color: #8b949e; font-size: 13px; }"
        "QTableWidget {"
        "  background-color: #161b27; alternate-background-color: #1b2230;"
        "  color: #c9d1d9; border: 1px solid #2a3346; border-radius: 8px;"
        "  gridline-color: #232a3a; font-size: 13px;"
        "}"
        "QHeaderView::section {"
        "  background-color: #212a3b; color: #e6edf3; border: none;"
        "  padding: 8px; font-weight: 600;"
        "}"
        "QPushButton {"
        "  background-color: #2b6cb0; color: white; border: none; border-radius: 6px;"
        "  padding: 8px 16px; font-size: 13px;"
        "}"
        "QPushButton:hover { background-color: #3182ce; }");

    auto* title = new QLabel(QStringLiteral("📊 登录日志仪表盘"), this);
    title->setObjectName(QStringLiteral("title"));
    summaryLabel_ = new QLabel(this);
    summaryLabel_->setObjectName(QStringLiteral("summary"));

    table_ = new QTableWidget(this);
    table_->setColumnCount(5);
    table_->setHorizontalHeaderLabels(
        {QStringLiteral("时间"), QStringLiteral("用户名"), QStringLiteral("方式"),
         QStringLiteral("结果"), QStringLiteral("说明")});
    table_->horizontalHeader()->setStretchLastSection(true);
    table_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    table_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    table_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    table_->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table_->setSelectionBehavior(QAbstractItemView::SelectRows);
    table_->setAlternatingRowColors(true);

    refreshButton_ = new QPushButton(QStringLiteral("刷新"), this);
    refreshButton_->setCursor(Qt::PointingHandCursor);

    auto* headerLayout = new QHBoxLayout;
    headerLayout->addWidget(title);
    headerLayout->addStretch(1);
    headerLayout->addWidget(refreshButton_);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(20, 18, 20, 18);
    layout->addLayout(headerLayout);
    layout->addWidget(summaryLabel_);
    layout->addWidget(table_, 1);

    connect(refreshButton_, &QPushButton::clicked, this, &LogDashboard::refresh);
    refresh();
}

void LogDashboard::refresh() {
    const QVector<LogEntry> logs = db_->loginLogs(300);
    int success = 0, fail = 0;
    for (const LogEntry& e : logs) {
        if (e.success) ++success; else ++fail;
    }
    summaryLabel_->setText(
        QStringLiteral("共 %1 条记录　·　成功 %2　·　失败 %3")
            .arg(logs.size()).arg(success).arg(fail));

    table_->setRowCount(logs.size());
    for (int i = 0; i < logs.size(); ++i) {
        const LogEntry& e = logs.at(i);
        auto* timeItem = new QTableWidgetItem(e.time);
        auto* userItem = new QTableWidgetItem(e.username);
        auto* methodItem = new QTableWidgetItem(e.method);
        auto* resultItem = new QTableWidgetItem(e.success ? QStringLiteral("✅ 成功") : QStringLiteral("❌ 失败"));
        auto* msgItem = new QTableWidgetItem(e.message);
        resultItem->setForeground(e.success ? QColor(0x3f, 0xb9, 0x50) : QColor(0xf8, 0x51, 0x49));
        table_->setItem(i, 0, timeItem);
        table_->setItem(i, 1, userItem);
        table_->setItem(i, 2, methodItem);
        table_->setItem(i, 3, resultItem);
        table_->setItem(i, 4, msgItem);
    }
    table_->resizeRowsToContents();
}
