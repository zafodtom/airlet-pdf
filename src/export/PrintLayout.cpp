#include "PrintLayout.h"
#include <QJsonArray>
#include <QSizeF>
#include <cmath>

namespace airlet {
QJsonObject serializePrintLayout(const QPageLayout &layout) {
    const auto paper = layout.pageSize();
    const auto mm = paper.size(QPageSize::Millimeter);
    const auto margins = layout.margins(QPageLayout::Millimeter);
    return {{"paperMm", QJsonArray{mm.width(), mm.height()}},
            {"pageSizeId", int(paper.id())},
            {"orientation", int(layout.orientation())},
            {"marginsMm", QJsonArray{margins.left(), margins.top(), margins.right(), margins.bottom()}}};
}
bool deserializePrintLayout(const QJsonObject &job, QPageLayout &layout) {
    const auto mm = job["paperMm"].toArray();
    const auto margins = job["marginsMm"].toArray();
    const int id = job["pageSizeId"].toInt(-1);
    const int orientation = job["orientation"].toInt(-1);
    if (mm.size() != 2 || margins.size() != 4 || id < 0 || id > QPageSize::LastPageSize ||
        (orientation != QPageLayout::Portrait && orientation != QPageLayout::Landscape))
        return false;
    for (const auto &v : mm)
        if (!v.isDouble() || !std::isfinite(v.toDouble()) || v.toDouble() <= 0)
            return false;
    for (const auto &v : margins)
        if (!v.isDouble() || !std::isfinite(v.toDouble()) || v.toDouble() < 0)
            return false;
    const QSizeF size(mm[0].toDouble(), mm[1].toDouble());
    const QPageSize paper = id == QPageSize::Custom
                               ? QPageSize(size, QPageSize::Millimeter, {}, QPageSize::ExactMatch)
                               : QPageSize(QPageSize::PageSizeId(id));
    const auto expected = paper.size(QPageSize::Millimeter);
    if (!paper.isValid() || std::abs(size.width() - expected.width()) > .1 ||
        std::abs(size.height() - expected.height()) > .1)
        return false;
    layout = QPageLayout(paper, QPageLayout::Orientation(orientation), {}, QPageLayout::Millimeter);
    return layout.setMargins(QMarginsF(margins[0].toDouble(), margins[1].toDouble(),
                                      margins[2].toDouble(), margins[3].toDouble())) && layout.isValid();
}
} // namespace airlet
