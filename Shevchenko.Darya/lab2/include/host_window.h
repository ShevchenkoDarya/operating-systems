#pragma once
#include <QMainWindow>
#include <QListWidget>
#include <QLineEdit>
#include <QRadioButton>
#include <QPushButton>
#include <QLabel>
#include <QTimer>
#include <QColor>
#include <sys/types.h>

#include "ipc_link.h"

class HostWindow : public QMainWindow {
    Q_OBJECT
public:
    HostWindow(IpcLink& link, pid_t clientPid, QWidget* parent = nullptr);
    ~HostWindow() override;

private slots:
    void sendMessage();
    void pollIncoming();
    void checkClient();

private:
    void appendToLog(const QString& prefix, const QString& text, const QColor& color);
    void appendSystem(const QString& text);
    void handleLine(const std::string& line);

    IpcLink& m_link;
    pid_t m_clientPid;
    long long m_lastClientMsgMs = 0;

    QListWidget* m_log = nullptr;
    QLineEdit* m_input = nullptr;
    QRadioButton* m_toAll = nullptr;
    QRadioButton* m_toClient = nullptr;
    QPushButton* m_send = nullptr;
    QLabel* m_status = nullptr;
    QTimer* m_pollTimer = nullptr;
    QTimer* m_clientTimer = nullptr;
};