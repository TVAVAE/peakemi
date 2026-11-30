#include <peakemi/ui/ScriptServer.h>

#include <QHostAddress>
#include <QTcpServer>
#include <QTcpSocket>

#include <utility>

namespace peakemi::ui {

ScriptServer::ScriptServer(Handler handler, QObject* parent)
    : QObject{parent}
    , m_handler{std::move(handler)}
    , m_server{new QTcpServer{this}}
{
    connect(m_server, &QTcpServer::newConnection, this, &ScriptServer::accept);
}

ScriptServer::~ScriptServer() = default;

bool ScriptServer::start(quint16 port)
{
    stop();
    return m_server->listen(QHostAddress::LocalHost, port);
}

void ScriptServer::stop()
{
    if (m_server->isListening()) {
        m_server->close();
    }
}

bool ScriptServer::isListening() const
{
    return m_server->isListening();
}

quint16 ScriptServer::port() const
{
    return m_server->serverPort();
}

void ScriptServer::accept()
{
    while (auto* socket = m_server->nextPendingConnection()) {
        connect(socket, &QTcpSocket::readyRead, this, [this, socket] { read(socket); });
        connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
    }
}

void ScriptServer::read(QTcpSocket* socket)
{
    while (socket->canReadLine()) {
        const auto command = QString::fromUtf8(socket->readLine()).trimmed();
        if (command.isEmpty()) {
            continue;
        }
        emit commandReceived(command);
        const auto reply = m_handler ? m_handler(command) : QString{};
        if (!reply.isEmpty()) {
            socket->write(reply.toUtf8() + '\n');
        }
    }
}

} // namespace peakemi::ui
