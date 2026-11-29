#pragma once

#include <peakemi/core/Error.h>
#include <peakemi/core/Session.h>

#include <QByteArray>
#include <QString>

namespace peakemi::reporting {

/// An Excel workbook (.xlsx) of a session, for those who go on in Excel: a
/// Summary sheet -- the equipment, the limits, the verdict, the bench check,
/// the uncertainty, the warnings -- the verified points on Results, the
/// comparison with an earlier run on Compared when there is one, and the
/// last scan on Trace. Numbers are numbers, not text, so they sort and chart.
namespace xlsx {

[[nodiscard]] QByteArray workbook(const Session& session);
[[nodiscard]] Status write(const Session& session, const QString& path);

} // namespace xlsx

} // namespace peakemi::reporting
