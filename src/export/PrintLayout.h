#pragma once
#include <QJsonObject>
#include <QPageLayout>

namespace airlet {
// Paper dimensions are always unrotated; orientation travels separately.
QJsonObject serializePrintLayout(const QPageLayout &layout);
bool deserializePrintLayout(const QJsonObject &job, QPageLayout &layout);
} // namespace airlet
