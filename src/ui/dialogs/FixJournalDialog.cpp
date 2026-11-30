#include <peakemi/ui/FixJournalDialog.h>

#include <QBuffer>
#include <QDateTime>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMessageBox>
#include <QPixmap>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>

#include <chrono>
#include <cstring>
#include <utility>

namespace peakemi::ui {
namespace {

constexpr int MaximumPhotoSide = 1280;
constexpr int PhotoQuality = 85;

[[nodiscard]] QString marginText(const std::optional<FixOutcome>& outcome)
{
    if (!outcome) {
        return QStringLiteral("—");
    }
    return FixJournalDialog::tr("%1 dB at %2 MHz (%3 fail, %4 marginal)")
        .arg(QLocale{}.toString(outcome->worstMarginDb, 'f', 1))
        .arg(QLocale{}.toString(toMegahertz(outcome->worstFrequency), 'f', 3))
        .arg(outcome->failing)
        .arg(outcome->marginal);
}

} // namespace

FixJournalDialog::FixJournalDialog(std::vector<FixAttempt> fixes,
                                   std::optional<FixOutcome> now,
                                   QWidget* parent)
    : QDialog{parent}
    , m_fixes{std::move(fixes)}
    , m_now{now}
{
    setObjectName(QStringLiteral("fixJournalDialog"));
    setWindowTitle(tr("Fix journal"));
    resize(900, 420);

    auto* layout = new QVBoxLayout{this};
    auto* intro = new QLabel{tr("Log each fix before the run that measures it: the worst margin "
                                "now is kept as its \"before\", and the next run or re-measure "
                                "fills in the \"after\". The report lists what each fix gained."),
                             this};
    intro->setWordWrap(true);
    layout->addWidget(intro);

    m_table = new QTableWidget{0, 5, this};
    m_table->setObjectName(QStringLiteral("fixJournalTable"));
    m_table->setHorizontalHeaderLabels(
        {tr("Logged"), tr("Fix"), tr("Worst margin before"), tr("After"), tr("Gained")});
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->verticalHeader()->setVisible(false);
    m_table->horizontalHeader()->setStretchLastSection(true);
    connect(
        m_table, &QTableWidget::cellDoubleClicked, this, [this](int row, int) { showPhoto(row); });
    layout->addWidget(m_table, 1);

    auto* buttons = new QDialogButtonBox{QDialogButtonBox::Close, this};
    auto* log = buttons->addButton(tr("Log a fix…"), QDialogButtonBox::ActionRole);
    log->setObjectName(QStringLiteral("logFix"));
    auto* photo = buttons->addButton(tr("Show photo"), QDialogButtonBox::ActionRole);
    auto* remove = buttons->addButton(tr("Remove"), QDialogButtonBox::ActionRole);
    connect(log, &QPushButton::clicked, this, &FixJournalDialog::logFix);
    connect(photo, &QPushButton::clicked, this, [this] { showPhoto(m_table->currentRow()); });
    connect(remove, &QPushButton::clicked, this, [this] {
        const int row = m_table->currentRow();
        if (row < 0 || row >= static_cast<int>(m_fixes.size())) {
            return;
        }
        m_fixes.erase(m_fixes.begin() + row);
        refresh();
    });
    // Closing keeps what was logged: the journal is a record, not a form.
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::accept);
    layout->addWidget(buttons);
    refresh();
}

std::optional<std::vector<std::byte>> FixJournalDialog::photoFrom(const QString& path)
{
    QImage image{path};
    if (image.isNull()) {
        return std::nullopt;
    }
    if (image.width() > MaximumPhotoSide || image.height() > MaximumPhotoSide) {
        image = image.scaled(
            MaximumPhotoSide, MaximumPhotoSide, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    }
    QByteArray bytes;
    QBuffer buffer{&bytes};
    buffer.open(QIODevice::WriteOnly);
    if (!image.save(&buffer, "JPG", PhotoQuality)) {
        return std::nullopt;
    }
    std::vector<std::byte> photo(static_cast<std::size_t>(bytes.size()));
    std::memcpy(photo.data(), bytes.constData(), photo.size());
    return photo;
}

std::optional<QString>
FixJournalDialog::addFix(const QString& what, const QString& note, const QString& photoPath)
{
    FixAttempt fix;
    fix.what = what.trimmed().toStdString();
    fix.note = note.trimmed().toStdString();
    fix.loggedAt =
        std::chrono::time_point_cast<std::chrono::seconds>(std::chrono::system_clock::now());
    fix.before = m_now;
    if (!photoPath.isEmpty()) {
        auto photo = photoFrom(photoPath);
        if (!photo) {
            return tr("%1 is not a picture PeakEmi can read.").arg(photoPath);
        }
        fix.photo = std::move(*photo);
    }
    m_fixes.push_back(std::move(fix));
    refresh();
    m_table->selectRow(static_cast<int>(m_fixes.size()) - 1);
    return std::nullopt;
}

void FixJournalDialog::logFix()
{
    QDialog dialog{this};
    dialog.setWindowTitle(tr("Log a fix"));
    auto* form = new QFormLayout{&dialog};
    auto* what = new QLineEdit{&dialog};
    what->setPlaceholderText(tr("Ferrite on the USB cable"));
    auto* note = new QPlainTextEdit{&dialog};
    note->setPlaceholderText(tr("Where, how, what with: whatever the next person needs to "
                                "do it again"));
    note->setMaximumHeight(120);
    auto* photoRow = new QHBoxLayout;
    auto* photoName = new QLabel{tr("No photo"), &dialog};
    auto* choose = new QPushButton{tr("Photo…"), &dialog};
    QString photoPath;
    connect(choose, &QPushButton::clicked, &dialog, [&] {
        const auto path = QFileDialog::getOpenFileName(
            &dialog, tr("Photo of the fix"), QString{}, tr("Pictures (*.jpg *.jpeg *.png)"));
        if (!path.isEmpty()) {
            photoPath = path;
            photoName->setText(QFileInfo{path}.fileName());
        }
    });
    photoRow->addWidget(photoName, 1);
    photoRow->addWidget(choose);
    form->addRow(tr("Fix"), what);
    form->addRow(tr("Note"), note);
    form->addRow(tr("Photo"), photoRow);
    form->addRow(new QLabel{tr("Before: %1").arg(marginText(m_now)), &dialog});
    auto* buttons = new QDialogButtonBox{QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog};
    connect(buttons, &QDialogButtonBox::accepted, &dialog, [&] {
        if (what->text().trimmed().isEmpty()) {
            what->setFocus();
            return;
        }
        dialog.accept();
    });
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    form->addRow(buttons);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    if (const auto refused = addFix(what->text(), note->toPlainText(), photoPath)) {
        QMessageBox::warning(this, tr("Log a fix"), *refused);
    }
}

void FixJournalDialog::showPhoto(int row)
{
    if (row < 0 || row >= static_cast<int>(m_fixes.size())) {
        return;
    }
    const auto& fix = m_fixes[static_cast<std::size_t>(row)];
    QPixmap pixmap;
    if (fix.photo.empty() || !pixmap.loadFromData(reinterpret_cast<const uchar*>(fix.photo.data()),
                                                  static_cast<uint>(fix.photo.size())))
    {
        QMessageBox::information(this, tr("Fix journal"), tr("This fix has no photo."));
        return;
    }
    QDialog viewer{this};
    viewer.setWindowTitle(QString::fromStdString(fix.what));
    auto* layout = new QVBoxLayout{&viewer};
    auto* label = new QLabel{&viewer};
    label->setPixmap(pixmap.scaled(900, 700, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    layout->addWidget(label);
    viewer.exec();
}

void FixJournalDialog::refresh()
{
    m_table->setRowCount(static_cast<int>(m_fixes.size()));
    for (std::size_t i = 0; i < m_fixes.size(); ++i) {
        const auto& fix = m_fixes[i];
        const auto row = static_cast<int>(i);
        const auto logged = QDateTime::fromSecsSinceEpoch(
            std::chrono::duration_cast<std::chrono::seconds>(fix.loggedAt.time_since_epoch())
                .count());
        auto* what = new QTableWidgetItem{QString::fromStdString(fix.what)};
        what->setToolTip(QString::fromStdString(fix.note));
        if (!fix.photo.empty()) {
            what->setText(what->text() + QStringLiteral("  📷"));
        }
        const auto gain = fix.gainDb();
        m_table->setItem(
            row, 0, new QTableWidgetItem{QLocale{}.toString(logged, QLocale::ShortFormat)});
        m_table->setItem(row, 1, what);
        m_table->setItem(row, 2, new QTableWidgetItem{marginText(fix.before)});
        m_table->setItem(row,
                         3,
                         new QTableWidgetItem{fix.awaitingRun() ? tr("after the next run")
                                                                : marginText(fix.after)});
        m_table->setItem(
            row,
            4,
            new QTableWidgetItem{gain ? tr("%1%2 dB")
                                            .arg(*gain >= 0.0 ? QStringLiteral("+") : QString{})
                                            .arg(QLocale{}.toString(*gain, 'f', 1))
                                      : QStringLiteral("—")});
    }
    m_table->resizeColumnsToContents();
}

} // namespace peakemi::ui
