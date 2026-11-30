#include <peakemi/reporting/NearFieldRender.h>
#include <peakemi/ui/NearFieldDialog.h>

#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QVBoxLayout>

#include <algorithm>
#include <cstring>

namespace peakemi::ui {

/// The map, scaled to fit, and where it was clicked as 0..1 across the photo.
class BoardView : public QWidget
{
    Q_OBJECT

public:
    explicit BoardView(QWidget* parent) : QWidget{parent}
    {
        setObjectName(QStringLiteral("boardView"));
        setMinimumSize(320, 240);
        setCursor(Qt::CrossCursor);
    }

    void setMap(const NearFieldMap& map)
    {
        m_image = reporting::renderNearFieldMap(map, 1200);
        // The photo is the image less the scale on its right.
        m_photoFraction = m_image.isNull() ? 1.0
                                           : static_cast<double>(m_image.width() - 70) /
                                                 static_cast<double>(m_image.width());
        update();
    }

signals:
    void clicked(double x, double y);

protected:
    void paintEvent(QPaintEvent* /*event*/) override
    {
        QPainter painter{this};
        painter.fillRect(rect(), palette().color(QPalette::Base));
        if (m_image.isNull()) {
            return;
        }
        painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
        painter.drawImage(target(), m_image);
    }

    void mousePressEvent(QMouseEvent* event) override
    {
        const QRectF area = target();
        const double photoWidth = area.width() * m_photoFraction;
        const double x = (event->position().x() - area.left()) / photoWidth;
        const double y = (event->position().y() - area.top()) / area.height();
        if (event->button() == Qt::LeftButton && x >= 0.0 && x <= 1.0 && y >= 0.0 && y <= 1.0) {
            emit clicked(x, y);
        }
    }

private:
    [[nodiscard]] QRectF target() const
    {
        if (m_image.isNull()) {
            return {};
        }
        const QSizeF size =
            QSizeF{m_image.size()}.scaled(QSizeF{this->size()}, Qt::KeepAspectRatio);
        return QRectF{QPointF{(width() - size.width()) / 2.0, (height() - size.height()) / 2.0},
                      size};
    }

    QImage m_image;
    double m_photoFraction{1.0};
};

NearFieldDialog::NearFieldDialog(QWidget* parent) : QDialog{parent}
{
    setObjectName(QStringLiteral("nearFieldDialog"));
    setWindowTitle(tr("Near-field map"));
    resize(900, 700);
    auto* layout = new QVBoxLayout{this};

    auto* top = new QHBoxLayout;
    auto* load = new QPushButton{tr("Board photo…"), this};
    load->setToolTip(tr("A photo of the board, taken from straight above"));
    top->addWidget(load);
    top->addWidget(new QLabel{tr("Band"), this});
    const auto megahertzBox = [this](double value) {
        auto* box = new QDoubleSpinBox{this};
        box->setRange(0.009, 40000.0);
        box->setDecimals(3);
        box->setSuffix(tr(" MHz"));
        box->setValue(value);
        return box;
    };
    m_start = megahertzBox(30.0);
    m_stop = megahertzBox(1000.0);
    m_start->setToolTip(tr("The highest level in this band, at each spot: the whole span, or "
                           "around the emission being chased"));
    top->addWidget(m_start);
    top->addWidget(new QLabel{QStringLiteral("–"), this});
    top->addWidget(m_stop);
    top->addStretch(1);
    auto* undo = new QPushButton{tr("Undo last spot"), this};
    auto* clear = new QPushButton{tr("Clear spots"), this};
    top->addWidget(undo);
    top->addWidget(clear);
    layout->addLayout(top);

    m_view = new BoardView{this};
    layout->addWidget(m_view, 1);
    m_status = new QLabel{this};
    m_status->setObjectName(QStringLiteral("nearFieldStatus"));
    m_status->setWordWrap(true);
    layout->addWidget(m_status);
    auto* buttons = new QDialogButtonBox{QDialogButtonBox::Close, this};
    layout->addWidget(buttons);

    connect(load, &QPushButton::clicked, this, [this] {
        const auto path = QFileDialog::getOpenFileName(
            this, tr("Board photo"), {}, tr("Images (*.png *.jpg *.jpeg *.bmp)"));
        if (!path.isEmpty()) {
            loadPhoto(path);
        }
    });
    connect(m_view, &BoardView::clicked, this, [this](double x, double y) { addSpot(x, y); });
    connect(undo, &QPushButton::clicked, this, [this] {
        if (!m_map.spots.empty()) {
            m_map.spots.pop_back();
            changed();
        }
    });
    connect(clear, &QPushButton::clicked, this, [this] {
        m_map.spots.clear();
        changed();
    });
    for (auto* box : {m_start, m_stop}) {
        connect(box, &QDoubleSpinBox::valueChanged, this, [this] {
            m_map.band = FrequencyRange{megahertz(m_start->value()), megahertz(m_stop->value())};
            m_held.reset();
            showHeld();
        });
    }
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    m_map.band = FrequencyRange{megahertz(m_start->value()), megahertz(m_stop->value())};
    m_view->setMap(m_map);
    showHeld();
}

void NearFieldDialog::setMap(const NearFieldMap& map)
{
    m_map = map;
    if (map.band.isValid()) {
        const QSignalBlocker startBlocker{m_start};
        const QSignalBlocker stopBlocker{m_stop};
        m_start->setValue(toMegahertz(map.band.start));
        m_stop->setValue(toMegahertz(map.band.stop));
    }
    m_view->setMap(m_map);
    showHeld();
}

void NearFieldDialog::setBand(FrequencyRange band)
{
    if (!band.isValid()) {
        return;
    }
    m_start->setValue(toMegahertz(band.start));
    m_stop->setValue(toMegahertz(band.stop));
}

void NearFieldDialog::addSweep(const Trace& sweep)
{
    double highest = -1e300;
    for (int i = 0; i < sweep.size(); ++i) {
        if (m_map.band.contains(sweep.axis.frequencyAt(i))) {
            highest = std::max(highest, sweep.amplitudes[static_cast<std::size_t>(i)]);
        }
    }
    if (highest < -1e299) {
        return;
    }
    m_map.unit = sweep.unit;
    m_held = m_held ? std::max(*m_held, highest) : highest;
    showHeld();
}

bool NearFieldDialog::addSpot(double x, double y)
{
    const auto held = m_held;
    if (!held) {
        m_status->setText(tr("No reading yet: start Live (F7), hold the probe over the spot for a "
                             "sweep or two, then click it on the photo."));
        return false;
    }
    m_map.spots.push_back(NearFieldSpot{.x = x, .y = y, .level = *held});
    m_held.reset();
    changed();
    return true;
}

void NearFieldDialog::loadPhoto(const QString& path)
{
    QFile file{path};
    if (!file.open(QIODevice::ReadOnly)) {
        m_status->setText(tr("%1 cannot be read.").arg(path));
        return;
    }
    const auto bytes = file.readAll();
    m_map.photo.resize(static_cast<std::size_t>(bytes.size()));
    std::memcpy(m_map.photo.data(), bytes.constData(), m_map.photo.size());
    m_map.title = QFileInfo{path}.completeBaseName().toStdString();
    changed();
}

void NearFieldDialog::changed()
{
    m_view->setMap(m_map);
    showHeld();
    emit mapChanged(m_map);
}

void NearFieldDialog::showHeld()
{
    const auto unit = amplitudeUnitKey(m_map.unit);
    const auto unitText = QString::fromUtf8(unit.data(), static_cast<qsizetype>(unit.size()));
    const auto held = m_held;
    const QString reading = held ? tr("Holding %1 %2 -- click the spot on the photo to keep it.")
                                       .arg(*held, 0, 'f', 1)
                                       .arg(unitText)
                                 : tr("Start Live (F7) and hold the probe over a spot.");
    m_status->setText(tr("%n spot(s). ", nullptr, static_cast<int>(m_map.spots.size())) + reading);
}

} // namespace peakemi::ui

#include "NearFieldDialog.moc"
