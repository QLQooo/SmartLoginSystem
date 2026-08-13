#include <QApplication>

#include "mainwindow.h"

int main(int argc, char* argv[]) {
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("SmartLoginSystem"));
    app.setOrganizationName(QStringLiteral("SmartLogin"));

    // 全局深色主题
    app.setStyleSheet(QString::fromUtf8(R"(
        QMainWindow, QWidget {
            background-color: #0d1117;
            color: #c9d1d9;
            font-family: "Microsoft YaHei UI", "Microsoft YaHei", sans-serif;
            font-size: 14px;
        }
        QMessageBox { background-color: #161b27; }
        QMessageBox QLabel { color: #e6edf3; }
        QMessageBox QPushButton {
            background-color: #2b6cb0; color: white; border: none;
            border-radius: 6px; padding: 6px 18px; min-width: 64px;
        }
        QStatusBar { background-color: #161b27; color: #8b949e; }
        QToolTip { background-color: #161b27; color: #e6edf3; border: 1px solid #2a3346; }
    )"));

    MainWindow window;
    window.show();
    return app.exec();
}
