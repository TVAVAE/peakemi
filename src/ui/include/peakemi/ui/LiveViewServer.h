#pragma once

#include <peakemi/core/LimitLine.h>
#include <peakemi/core/Trace.h>

#include <QByteArray>
#include <QHash>
#include <QImage>
#include <QObject>
#include <QString>
#include <QStringList>

#include <functional>
#include <optional>
#include <vector>

class QTcpServer;
class QTcpSocket;

namespace peakemi::ui {

/// The spectrum on screen, shown on a tablet or phone on the lab network: a
/// web page that shows the graph of the PeakEmi window -- every trace on it,
/// the references, markers and legend, as zoomed -- and asks for it again
/// every second. Without a graph to show, it draws the latest trace and the
/// limit lines itself.
///
/// Read-only by design: it answers GET for the page and for the data, and
/// nothing else, so whoever opens it can watch but not change the run or the
/// analyzer. It listens only while switched on (Tools > Live view on a tablet).
class LiveViewServer : public QObject
{
    Q_OBJECT

public:
    static constexpr quint16 DefaultPort = 8765;
    /// The page draws no more points than this; a longer trace keeps the
    /// highest of each group, so no peak goes missing.
    static constexpr int MaximumPoints = 1500;

    explicit LiveViewServer(QObject* parent = nullptr);
    ~LiveViewServer() override;

    /// Listen on every network of this computer; 0 for a free port.
    /// Returns why not, if it cannot.
    [[nodiscard]] std::optional<QString> start(quint16 port = DefaultPort);
    void stop();
    [[nodiscard]] bool isListening() const;
    [[nodiscard]] quint16 port() const;
    /// Where to point a browser: one address per network of this computer.
    [[nodiscard]] QStringList addresses() const;

    void setTitle(const QString& title) { m_title = title; }

    void setStatus(const QString& status) { m_status = status; }

    void setTrace(const Trace& trace);

    void clearTrace() { m_trace.reset(); }

    void setLimits(std::vector<LimitLine> limits) { m_limits = std::move(limits); }

    void setLogarithmic(bool logarithmic) { m_logarithmic = logarithmic; }

    /// Draws the window's graph for a screen of a size, at a sharpness.
    using Renderer = std::function<QImage(QSize size, qreal scale)>;

    /// The graph /plot.png shows; without one the page draws the trace itself.
    void setRenderer(Renderer renderer) { m_renderer = std::move(renderer); }

    /// /plot.png for a screen @p width by @p height at @p scale, kept within
    /// sensible bounds; empty without a renderer.
    [[nodiscard]] QByteArray plotPng(int width, int height, qreal scale);

    /// What /data.json answers with now.
    [[nodiscard]] QByteArray snapshot() const;
    /// The page, self-contained: no script or font from anywhere else.
    [[nodiscard]] static QByteArray page();

signals:
    /// A browser asked for something, for the status line.
    void served(const QString& peer);

private:
    void handle(QTcpSocket* socket);

    QTcpServer* m_server{nullptr};
    QHash<QTcpSocket*, QByteArray> m_requests;
    QString m_title;
    QString m_status;
    std::optional<Trace> m_trace;
    std::vector<LimitLine> m_limits;
    bool m_logarithmic{true};
    qint64 m_updatedMs{0};
    Renderer m_renderer;
    /// Several tablets, or a slow one asking again, share one drawing.
    QByteArray m_png;
    QString m_pngKey;
    qint64 m_pngMs{0};
};

} // namespace peakemi::ui
