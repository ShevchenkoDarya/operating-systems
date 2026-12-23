#include "client_window.h"
#include "packet.h"

#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QWidget>
#include <csignal>
#include <unistd.h>
#include <cerrno>

ClientWindow::ClientWindow(IpcLink& link, pid_t hostPid, QWidget* parent)
    : QMainWindow(parent), m_link(link), m_hostPid(hostPid)
{
    setWindowTitle("Чат — Клиент");
    resize(700, 500);

    auto* central = new QWidget(this);
    auto* vbox = new QVBoxLayout(central);

    m_log = new QListWidget(central);
    vbox->addWidget(m_log);

    m_input = new QLineEdit(central);
    m_input->setPlaceholderText("Сообщение и Enter");
    vbox->addWidget(m_input);

    auto* row = new QHBoxLayout();
    m_toAll = new QRadioButton("Всем", central);
    m_toHost = new QRadioButton("Лично", central);
    m_toAll->setChecked(true);
    m_send = new QPushButton("Отправить", central);
    row->addWidget(m_toAll);
    row->addWidget(m_toHost);
    row->addStretch();
    row->addWidget(m_send);
    vbox->addLayout(row);

    m_status = new QLabel("Соединение с хостом установлено", central);
    vbox->addWidget(m_status);
    setCentralWidget(central);

    connect(m_send, &QPushButton::clicked, this, &ClientWindow::sendMessage);
    connect(m_input, &QLineEdit::returnPressed, this, &ClientWindow::sendMessage);

    m_pollTimer = new QTimer(this);
    connect(m_pollTimer, &QTimer::timeout, this, &ClientWindow::pollIncoming);
    m_pollTimer->start(50);

    m_hostTimer = new QTimer(this);
    connect(m_hostTimer, &QTimer::timeout, this, &ClientWindow::checkHost);
    m_hostTimer->start(1000);

    appendSystem("Вы подключились к чату");
}

ClientWindow::~ClientWindow() {
    m_pollTimer->stop();
    m_hostTimer->stop();
}

void ClientWindow::appendToLog(const QString& prefix, const QString& text, const QColor& color) {
    auto* item = new QListWidgetItem(prefix + text);
    item->setForeground(color);
    m_log->addItem(item);
    m_log->scrollToBottom();
}

void ClientWindow::appendSystem(const QString& text) {
    appendToLog("[система] ", text, Qt::gray);
}

void ClientWindow::sendMessage() {
    const QString text = m_input->text();
    if (text.isEmpty()) return;

    Packet p;
    p.sender = 'C';
    p.recipient = m_toAll->isChecked() ? 'A' : 'H';
    p.kind = 'T';
    p.sentMs = Packet::nowMs();
    p.text = text.toStdString();

    if (m_link.writeLine(p.serialize()) != WriteStatus::Ok) {
        appendSystem("Ошибка отправки");
        return;
    }
    appendToLog("[Вы] ", text, Qt::black);
    m_input->clear();
}

void ClientWindow::pollIncoming() {
    std::string line;
    for (;;) {
        auto st = m_link.readLine(line);
        if (st == ReadStatus::Nothing) break;
        if (st == ReadStatus::Closed) {
            appendSystem("Хост закрыл соединение");
            m_pollTimer->stop();
            break;
        }
        if (st == ReadStatus::Error) {
            appendSystem("Ошибка чтения");
            m_pollTimer->stop();
            break;
        }
        handleLine(line);
    }
}

void ClientWindow::handleLine(const std::string& line) {
    auto p = Packet::parse(line);
    if (!p) return;
    if (p->kind == 'B') {
        appendSystem("Хост попрощался");
        return;
    }
    const QString text = QString::fromStdString(p->text);
    if (p->recipient == 'A')      appendToLog("[Хост] ", text, Qt::black);
    else if (p->recipient == 'C') appendToLog("[Хост→лично] ", text, Qt::darkBlue);
}

void ClientWindow::checkHost() {
    if (kill(m_hostPid, 0) < 0 && errno == ESRCH) {
        appendSystem("Хост завершился");
        m_pollTimer->stop();
        m_hostTimer->stop();
    }
}