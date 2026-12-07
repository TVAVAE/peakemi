#include <peakemi/ui/LiveViewServer.h>

#include <QBuffer>
#include <QDateTime>
#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkInterface>
#include <QTcpServer>
#include <QTcpSocket>
#include <QUrlQuery>

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace peakemi::ui {
namespace {

/// A request line and headers longer than this are not a browser's.
constexpr qsizetype MaximumRequest = qsizetype{16} * 1024;

[[nodiscard]] QByteArray
response(const QByteArray& status, const QByteArray& type, const QByteArray& body)
{
    return "HTTP/1.1 " + status + "\r\nContent-Type: " + type +
           "\r\nContent-Length: " + QByteArray::number(body.size()) +
           "\r\nCache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\n"
           "Connection: close\r\n\r\n" +
           body;
}

/// [[frequency, level], ...], no more than MaximumPoints: of each group of
/// neighbours the highest, as an analyzer's peak detector would show them.
[[nodiscard]] QJsonArray tracePoints(const Trace& trace)
{
    QJsonArray points;
    const int size = trace.size();
    if (size == 0) {
        return points;
    }
    const int group =
        std::max(1, (size + LiveViewServer::MaximumPoints - 1) / LiveViewServer::MaximumPoints);
    for (int first = 0; first < size; first += group) {
        const int last = std::min(size, first + group);
        int highest = first;
        for (int i = first + 1; i < last; ++i) {
            if (trace.amplitudes[static_cast<std::size_t>(i)] >
                trace.amplitudes[static_cast<std::size_t>(highest)])
            {
                highest = i;
            }
        }
        const double level = trace.amplitudes[static_cast<std::size_t>(highest)];
        if (!std::isfinite(level)) {
            continue;
        }
        points.append(QJsonArray{static_cast<double>(trace.axis.frequencyAt(highest).value()),
                                 std::round(level * 100.0) / 100.0});
    }
    return points;
}

} // namespace

LiveViewServer::LiveViewServer(QObject* parent) : QObject{parent} {}

LiveViewServer::~LiveViewServer()
{
    stop();
}

std::optional<QString> LiveViewServer::start(quint16 port)
{
    stop();
    m_server = new QTcpServer{this};
    if (!m_server->listen(QHostAddress::Any, port)) {
        auto reason = m_server->errorString();
        delete m_server;
        m_server = nullptr;
        return reason;
    }
    connect(m_server, &QTcpServer::newConnection, this, [this] {
        while (auto* socket = m_server->nextPendingConnection()) {
            connect(socket, &QTcpSocket::readyRead, this, [this, socket] { handle(socket); });
            connect(socket, &QTcpSocket::disconnected, this, [this, socket] {
                m_requests.remove(socket);
                socket->deleteLater();
            });
        }
    });
    return std::nullopt;
}

void LiveViewServer::stop()
{
    if (m_server == nullptr) {
        return;
    }
    m_server->close();
    delete m_server;
    m_server = nullptr;
    m_requests.clear();
}

bool LiveViewServer::isListening() const
{
    return m_server != nullptr && m_server->isListening();
}

quint16 LiveViewServer::port() const
{
    return m_server != nullptr ? m_server->serverPort() : 0;
}

QStringList LiveViewServer::addresses() const
{
    QStringList urls;
    for (const auto& address : QNetworkInterface::allAddresses()) {
        if (address.protocol() == QAbstractSocket::IPv4Protocol && !address.isLoopback() &&
            !address.isLinkLocal())
        {
            urls.append(QStringLiteral("http://%1:%2/").arg(address.toString()).arg(port()));
        }
    }
    return urls;
}

void LiveViewServer::setTrace(const Trace& trace)
{
    m_trace = trace;
    m_updatedMs = QDateTime::currentMSecsSinceEpoch();
}

QByteArray LiveViewServer::snapshot() const
{
    QJsonObject data;
    data.insert(QStringLiteral("title"), m_title);
    data.insert(QStringLiteral("status"), m_status);
    data.insert(QStringLiteral("logarithmic"), m_logarithmic);
    data.insert(QStringLiteral("updated"), static_cast<double>(m_updatedMs));
    // The page shows the window's graph when there is one to show.
    data.insert(QStringLiteral("plot"), static_cast<bool>(m_renderer));
    // The page works out the age on this clock, not the tablet's.
    data.insert(QStringLiteral("now"), static_cast<double>(QDateTime::currentMSecsSinceEpoch()));
    if (m_trace) {
        const auto unit = amplitudeUnitKey(m_trace->unit);
        data.insert(QStringLiteral("unit"),
                    QString::fromUtf8(unit.data(), static_cast<qsizetype>(unit.size())));
        data.insert(QStringLiteral("points"), tracePoints(*m_trace));
    } else {
        data.insert(QStringLiteral("points"), QJsonArray{});
    }
    QJsonArray limits;
    for (const auto& limit : m_limits) {
        QJsonArray points;
        for (std::size_t i = 0; i < limit.points.size(); ++i) {
            const auto& point = limit.points[i];
            points.append(
                QJsonArray{static_cast<double>(point.frequency.value()), point.amplitude});
            // A step holds its level up to the next breakpoint, then jumps.
            if (point.interpolationToNext == Interpolation::Step && i + 1 < limit.points.size()) {
                points.append(QJsonArray{static_cast<double>(limit.points[i + 1].frequency.value()),
                                         point.amplitude});
            }
        }
        limits.append(QJsonObject{{QStringLiteral("name"), QString::fromStdString(limit.name)},
                                  {QStringLiteral("points"), points}});
    }
    data.insert(QStringLiteral("limits"), limits);
    return QJsonDocument{data}.toJson(QJsonDocument::Compact);
}

QByteArray LiveViewServer::plotPng(int width, int height, qreal scale)
{
    if (!m_renderer) {
        return {};
    }
    constexpr int SmallestWidth = 240;
    constexpr int SmallestHeight = 160;
    constexpr int LargestSide = 2560;
    constexpr qreal SharpestScale = 3.0;
    constexpr qint64 ReuseMs = 400;
    const QSize size{std::clamp(width, SmallestWidth, LargestSide),
                     std::clamp(height, SmallestHeight, LargestSide)};
    const qreal sharpness = std::isfinite(scale) ? std::clamp(scale, 1.0, SharpestScale) : 1.0;
    const auto key = QStringLiteral("%1x%2@%3").arg(size.width()).arg(size.height()).arg(sharpness);
    const auto now = QDateTime::currentMSecsSinceEpoch();
    if (key == m_pngKey && now - m_pngMs < ReuseMs) {
        return m_png;
    }
    QByteArray png;
    QBuffer buffer{&png};
    buffer.open(QIODevice::WriteOnly);
    m_renderer(size, sharpness).save(&buffer, "PNG");
    m_png = png;
    m_pngKey = key;
    m_pngMs = now;
    return png;
}

void LiveViewServer::handle(QTcpSocket* socket)
{
    auto& request = m_requests[socket];
    request.append(socket->readAll());
    if (request.size() > MaximumRequest) {
        socket->write(response("413 Content Too Large", "text/plain", "Too large\n"));
        socket->disconnectFromHost();
        return;
    }
    const auto end = request.indexOf("\r\n\r\n");
    if (end < 0) {
        return;
    }
    const auto line = request.left(request.indexOf("\r\n")).split(' ');
    const auto method = line.value(0);
    auto path = line.value(1);
    QUrlQuery query;
    if (const auto start = path.indexOf('?'); start >= 0) {
        query.setQuery(QString::fromLatin1(path.mid(start + 1)));
        path.truncate(start);
    }
    request.clear();

    if (method != "GET" && method != "HEAD") {
        // Watching only: nothing here takes a request to change anything.
        socket->write(response("405 Method Not Allowed", "text/plain", "Read-only\n"));
    } else if (path == "/" || path == "/index.html") {
        socket->write(response("200 OK", "text/html; charset=utf-8", page()));
    } else if (path == "/data.json") {
        socket->write(response("200 OK", "application/json", snapshot()));
    } else if (const auto png = path == "/plot.png"
                                    ? plotPng(query.queryItemValue(QStringLiteral("w")).toInt(),
                                              query.queryItemValue(QStringLiteral("h")).toInt(),
                                              query.queryItemValue(QStringLiteral("s")).toDouble())
                                    : QByteArray{};
               !png.isEmpty())
    {
        socket->write(response("200 OK", "image/png", png));
    } else {
        socket->write(response("404 Not Found", "text/plain", "Not found\n"));
    }
    socket->disconnectFromHost();
    emit served(socket->peerAddress().toString());
}

QByteArray LiveViewServer::page()
{
    return QByteArrayLiteral(R"PAGE(<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>PeakEmi live view</title>
<style>
  :root { --bg: #f6f7f9; --panel: #ffffff; --text: #1d2430; --muted: #687385; --grid: #e3e6eb;
          --trace: #0b63ce; --limit: #c0392b; --accent: #0b63ce; }
  @media (prefers-color-scheme: dark) {
    :root { --bg: #14171c; --panel: #1c2027; --text: #e6e9ee; --muted: #8b95a5; --grid: #2b313b;
            --trace: #5b9cf8; --limit: #ef6b5b; --accent: #5b9cf8; }
  }
  html, body { margin: 0; height: 100%; background: var(--bg); color: var(--text);
               font: 15px/1.4 system-ui, -apple-system, "Segoe UI", sans-serif; }
  body { display: flex; flex-direction: column; }
  header { display: flex; flex-wrap: wrap; gap: 4px 16px; align-items: baseline;
           padding: 10px 16px; background: var(--panel); border-bottom: 1px solid var(--grid); }
  #title { font-weight: 600; }
  #status, #age { color: var(--muted); }
  #age.stale { color: var(--limit); font-weight: 600; }
  main { flex: 1; position: relative; min-height: 240px; }
  canvas, #graph { position: absolute; inset: 0; width: 100%; height: 100%; }
  #graph { object-fit: contain; display: none; }
  footer { padding: 6px 16px; color: var(--muted); font-size: 13px; }
</style>
</head>
<body>
<header><span id="title">PeakEmi</span><span id="status"></span><span id="age"></span></header>
<main><canvas id="plot"></canvas><img id="graph" alt="The PeakEmi graph"></main>
<footer>Read-only view of the PeakEmi window. Pre-compliance data only.</footer>
<script>
"use strict";
const canvas = document.getElementById("plot");
const graph = document.getElementById("graph");
let data = null;
let lastFetch = 0;
let loading = false;
// The window's graph as an image, drawn for this screen: one at a time, so a
// slow network never piles them up.
function loadGraph() {
  if (loading) return;
  const main = graph.parentElement;
  const w = Math.round(main.clientWidth), h = Math.round(main.clientHeight);
  if (w < 1 || h < 1) return;
  const scale = Math.min(window.devicePixelRatio || 1, 3);
  const next = new Image();
  loading = true;
  next.onload = () => { graph.src = next.src; graph.style.display = "block";
                        canvas.style.display = "none"; loading = false; };
  next.onerror = () => { loading = false; };
  next.src = "plot.png?w=" + w + "&h=" + h + "&s=" + scale + "&t=" + Date.now();
}

function css(name) { return getComputedStyle(document.documentElement).getPropertyValue(name).trim(); }

function draw() {
  const ratio = window.devicePixelRatio || 1;
  const width = canvas.clientWidth, height = canvas.clientHeight;
  canvas.width = Math.round(width * ratio);
  canvas.height = Math.round(height * ratio);
  const g = canvas.getContext("2d");
  g.setTransform(ratio, 0, 0, ratio, 0, 0);
  g.clearRect(0, 0, width, height);
  if (!data || data.points.length < 2) {
    g.fillStyle = css("--muted");
    g.font = "16px system-ui, sans-serif";
    g.fillText("Waiting for a sweep…", 24, 40);
    return;
  }
  const left = 56, right = 12, top = 12, bottom = 30;
  const w = width - left - right, h = height - top - bottom;
  const points = data.points;
  let fMin = points[0][0], fMax = points[points.length - 1][0];
  let aMin = Infinity, aMax = -Infinity;
  for (const p of points) { aMin = Math.min(aMin, p[1]); aMax = Math.max(aMax, p[1]); }
  for (const limit of data.limits)
    for (const p of limit.points)
      if (p[0] >= fMin && p[0] <= fMax) { aMin = Math.min(aMin, p[1]); aMax = Math.max(aMax, p[1]); }
  aMin = Math.floor((aMin - 5) / 10) * 10;
  aMax = Math.ceil((aMax + 5) / 10) * 10;
  const log = data.logarithmic && fMin > 0;
  const fx = f => left + w * (log ? Math.log(f / fMin) / Math.log(fMax / fMin) : (f - fMin) / (fMax - fMin));
  const ay = a => top + h * (1 - (a - aMin) / (aMax - aMin));

  g.strokeStyle = css("--grid"); g.fillStyle = css("--muted");
  g.lineWidth = 1; g.font = "12px system-ui, sans-serif";
  for (let a = aMin; a <= aMax; a += 10) {
    const y = Math.round(ay(a)) + 0.5;
    g.beginPath(); g.moveTo(left, y); g.lineTo(left + w, y); g.stroke();
    g.fillText(String(a), 8, y + 4);
  }
  const ticks = [];
  if (log) {
    for (let decade = Math.pow(10, Math.floor(Math.log10(fMin))); decade <= fMax; decade *= 10)
      for (const m of [1, 2, 5]) { const f = decade * m; if (f >= fMin && f <= fMax) ticks.push(f); }
  } else {
    for (let i = 0; i <= 5; i++) ticks.push(fMin + (fMax - fMin) * i / 5);
  }
  for (const f of ticks) {
    const x = Math.round(fx(f)) + 0.5;
    g.beginPath(); g.moveTo(x, top); g.lineTo(x, top + h); g.stroke();
    const mhz = f / 1e6;
    g.fillText(mhz >= 100 ? mhz.toFixed(0) : mhz >= 1 ? mhz.toFixed(1) : mhz.toFixed(3), x - 12, top + h + 18);
  }
  g.fillText((data.unit || "") + " / MHz", left + w - 70, top + h + 18);

  g.strokeStyle = css("--limit"); g.lineWidth = 2;
  for (const limit of data.limits) {
    g.beginPath();
    let started = false;
    for (const p of limit.points) {
      const x = fx(Math.min(Math.max(p[0], fMin), fMax)), y = ay(p[1]);
      if (!started) { g.moveTo(x, y); started = true; } else g.lineTo(x, y);
    }
    g.stroke();
  }
  g.strokeStyle = css("--trace"); g.lineWidth = 1.5;
  g.beginPath();
  points.forEach((p, i) => i ? g.lineTo(fx(p[0]), ay(p[1])) : g.moveTo(fx(p[0]), ay(p[1])));
  g.stroke();
}

function age() {
  const label = document.getElementById("age");
  if (!data || !data.updated) { label.textContent = ""; return; }
  const seconds = Math.max(0, Math.round((data.now - data.updated + Date.now() - lastFetch) / 1000));
  label.textContent = seconds < 2 ? "just now" : seconds + " s ago";
  label.classList.toggle("stale", Date.now() - lastFetch > 5000);
}

async function refresh() {
  try {
    const answer = await fetch("data.json", { cache: "no-store" });
    data = await answer.json();
    lastFetch = Date.now();
    document.getElementById("title").textContent = data.title || "PeakEmi";
    document.getElementById("status").textContent = data.status || "";
    if (data.plot) loadGraph(); else draw();
  } catch (e) {
    document.getElementById("status").textContent = "PeakEmi does not answer";
  }
  age();
}

window.addEventListener("resize", () => { if (data && data.plot) loadGraph(); else draw(); });
setInterval(refresh, 1000);
setInterval(age, 1000);
refresh();
</script>
</body>
</html>
)PAGE");
}

} // namespace peakemi::ui
