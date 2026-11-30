#pragma once

#include <QObject>
#include <QString>

#include <functional>

class QTcpServer;
class QTcpSocket;

namespace peakemi::ui {

/// A text interface for scripts and test sequencers: one command a line,
/// SCPI-style, one answer a line for each query. It listens on this PC only
/// (127.0.0.1) and only when switched on, since whatever connects can start
/// runs on the bench.
class ScriptServer : public QObject
{
    Q_OBJECT

public:
    /// Answers one command line: the reply to a query, or an empty string.
    using Handler = std::function<QString(const QString& command)>;

    explicit ScriptServer(Handler handler, QObject* parent = nullptr);
    ~ScriptServer() override;

    ScriptServer(const ScriptServer&) = delete;
    ScriptServer& operator=(const ScriptServer&) = delete;
    ScriptServer(ScriptServer&&) = delete;
    ScriptServer& operator=(ScriptServer&&) = delete;

    /// Listen on @p port of 127.0.0.1; 0 picks a free one.
    [[nodiscard]] bool start(quint16 port);
    void stop();
    [[nodiscard]] bool isListening() const;
    [[nodiscard]] quint16 port() const;

    /// The port it listens on by default, one above SCPI's 5025.
    static constexpr quint16 DefaultPort = 5026;

signals:
    void commandReceived(const QString& command);

private:
    void accept();
    void read(QTcpSocket* socket);

    Handler m_handler;
    QTcpServer* m_server{nullptr};
};

} // namespace peakemi::ui
