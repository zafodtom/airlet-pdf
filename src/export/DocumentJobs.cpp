#include "DocumentJobs.h"
#include "PageExport.h"
#include "PrintLayout.h"
#include "core/Geometry.h"
#include "core/PdfEngine.h"
#include "i18n/Language.h"
#include <QDir>
#include <QFileInfo>
#include <QImageReader>
#include <QJsonArray>
#include <QJsonDocument>
#include <QPageLayout>
#include <QPainter>
#include <QPdfWriter>
#include <QPrinter>
#include <QPrinterInfo>
#include <QSet>
#include <QTemporaryFile>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>

namespace airlet {
static void report(const QJsonObject &o) {
    const auto bytes = QJsonDocument(o).toJson(QJsonDocument::Compact) + '\n';
    std::fwrite(bytes.constData(), 1, bytes.size(), stdout);
    std::fflush(stdout);
}
static int fail(const QString &message) {
    report({{"error", message}});
    return 1;
}
static QRectF fitRect(QSizeF size, QRectF area) {
    size.scale(area.size(), Qt::KeepAspectRatio);
    return {area.center() - QPointF(size.width() / 2, size.height() / 2), size};
}
static QString createImagesPdf(const QJsonArray &files, const QString &target,
                               const QString &temporary, int dpi, int paper,
                               const std::function<void(int)> &progress = {}) {
    QTemporaryFile file(QDir(temporary).filePath("images-XXXXXX.part"));
    if (!file.open())
        return file.errorString();
    QImageReader::setAllocationLimit(256);
    {
        QPdfWriter writer(&file);
        writer.setCreator(QStringLiteral("Airlet PDF"));
        writer.setTitle(QFileInfo(target).completeBaseName());
        writer.setResolution(150);
        QPainter painter;
        for (int i = 0; i < files.size(); ++i) {
            QImageReader reader(files[i].toString());
            reader.setAutoTransform(true);
            const auto size = reader.size();
            if (!size.isValid() || size.width() > 32768 || size.height() > 32768 ||
                qint64(size.width()) * size.height() > 64LL * 1024 * 1024)
                return uiText(QStringLiteral(
                                  "Obrázek %1 má neplatné rozměry nebo přesahuje 64 megapixelů."))
                    .arg(i + 1);
            auto image = reader.read();
            if (image.isNull())
                return uiText(QStringLiteral("Obrázek %1 nelze načíst: %2"))
                    .arg(i + 1)
                    .arg(reader.errorString());
            const QPageSize pageSize =
                paper == 0 ? QPageSize(QSizeF(image.size()) * (72. / dpi), QPageSize::Point)
                           : QPageSize(QPageSize::A4);
            const auto orientation = paper == 2 ? QPageLayout::Landscape : QPageLayout::Portrait;
            const auto margin = paper == 0 ? 0. : 10.;
            if (!writer.setPageLayout(QPageLayout(pageSize, orientation,
                                                  QMarginsF(margin, margin, margin, margin),
                                                  QPageLayout::Millimeter)))
                return uiText(QStringLiteral("Nelze nastavit velikost stránky."));
            if (i == 0) {
                if (!painter.begin(&writer))
                    return uiText(QStringLiteral("Nelze vytvořit PDF."));
            } else if (!writer.newPage())
                return uiText(QStringLiteral("Nelze přidat stránku PDF."));
            const QRectF area(0, 0, writer.width(), writer.height());
            painter.fillRect(area, Qt::white);
            painter.setRenderHint(QPainter::SmoothPixmapTransform);
            painter.drawImage(fitRect(image.size(), area), image);
            if (progress)
                progress(i + 1);
        }
        if (!painter.end())
            return uiText(QStringLiteral("PDF se nepodařilo dokončit."));
    }
    if (!file.flush())
        return file.errorString();
    // Use the owning QTemporaryFile to close its native handle on Windows.
    // The final name becomes visible only for a complete PDF; no overwrite.
    if (!file.rename(target))
        return file.errorString();
    file.setAutoRemove(false);
    return {};
}
static int imagesPdf(const QJsonObject &job) {
    const auto files = job["images"].toArray();
    const auto target = job["output"].toString(), temporary = job["temporary"].toString();
    const bool separate = job["separate"].toBool();
    const int dpi = job["dpi"].toInt(150), paper = job["paper"].toInt();
    if (files.isEmpty() || files.size() > 10000 || dpi < 72 || dpi > 600 || paper < 0 ||
        paper > 2 || target.isEmpty() || temporary.isEmpty())
        return fail(uiText(QStringLiteral("Neplatné parametry obrázků.")));
    if (!QDir(temporary).exists())
        return fail(uiText(QStringLiteral("Nelze vytvořit pracovní složku.")));
    QStringList outputs;
    if (separate) {
        const QDir directory(target);
        if (!directory.exists())
            return fail(uiText(QStringLiteral("Výstupní složka neexistuje.")));
        QSet<QString> names;
        // Check the entire destination plan before publishing the first file.
        for (const auto &input : files) {
            const auto base = QFileInfo(input.toString()).completeBaseName();
            if (base.isEmpty() || base == "." || base == "..")
                return fail(uiText(QStringLiteral("Neplatné parametry obrázků.")));
            const auto name = base + ".pdf";
            const auto key = name.normalized(QString::NormalizationForm_C).toCaseFolded();
            if (names.contains(key))
                return fail(uiText(QStringLiteral("Více obrázků má stejný výstupní název: %1. "
                                                  "Změňte výběr nebo názvy obrázků."))
                                .arg(name));
            names.insert(key);
            const auto path = directory.filePath(name);
            const QFileInfo output(path);
            if (output.exists() || output.isSymLink())
                return fail(uiText(QStringLiteral("Soubor už existuje: %1. Vyberte jinou složku "
                                                  "nebo přesuňte původní export."))
                                .arg(name));
            outputs.append(path);
        }
    } else {
        if (QFileInfo::exists(target))
            return fail(uiText(QStringLiteral("Výstup již existuje. Zvolte nový název.")));
        outputs.append(target);
    }
    for (int i = 0; i < outputs.size(); ++i) {
        const auto error = createImagesPdf(
            separate ? QJsonArray{files[i]} : files, outputs[i], temporary, dpi, paper,
            separate ? std::function<void(int)>()
                     : [&](int done) { report({{"completed", done}, {"total", files.size()}}); });
        if (!error.isEmpty())
            return fail(separate ? uiText(QStringLiteral("Soubor %1: %2"))
                                       .arg(QFileInfo(files[i].toString()).fileName(), error)
                                 : error);
        if (separate)
            report({{"completed", i + 1}, {"total", files.size()}, {"file", outputs[i]}});
    }
    report({{"success", true}, {"files", outputs.size()}});
    return 0;
}
static int searchPdf(PdfEngine &engine, int count, const QJsonObject &job) {
    const auto query = job["query"].toString().simplified();
    if (query.isEmpty() || query.size() > 256)
        return fail(uiText(QStringLiteral("Zadejte nejvýše 256 znaků.")));
    int hits = 0, textPages = 0;
    for (int p = 0; p < count; ++p) {
        const auto page = engine.text(p);
        if (!page.copyAllowed)
            return fail(uiText(QStringLiteral("Dokument nepovoluje získání textu.")));
        QString text;
        QVector<int> glyphs;
        for (int g = 0; g < page.glyphs.size(); ++g) {
            for (const auto ch : page.glyphs[g].text) {
                if (ch.isSpace()) {
                    if (text.isEmpty() || text.back() == QChar(' '))
                        continue;
                    text += QChar(' ');
                } else
                    text += ch;
                glyphs.append(g);
            }
        }
        if (!text.isEmpty())
            ++textPages;
        QJsonArray matches;
        for (int start = 0; (start = text.indexOf(query, start, Qt::CaseInsensitive)) >= 0;
             start += query.size()) {
            QJsonArray rects;
            for (int g = glyphs[start]; g <= glyphs[start + query.size() - 1]; ++g) {
                const auto r = page.glyphs[g].bounds;
                if (!r.isEmpty())
                    rects.append(QJsonArray{r.x(), r.y(), r.width(), r.height()});
            }
            if (!rects.isEmpty()) {
                matches.append(
                    QJsonObject{{"page", p},
                                {"rects", rects},
                                {"size", QJsonArray{engine.pageInfo(p).points.width(),
                                                    engine.pageInfo(p).points.height()}}});
                ++hits;
            }
            if (hits >= 2000)
                break;
        }
        report({{"matches", matches}, {"completed", p + 1}, {"total", count}});
        if (hits >= 2000)
            break;
    }
    report({{"success", true}, {"limited", hits >= 2000}, {"textPages", textPages}});
    return 0;
}
static int printPdf(PdfEngine &engine, int count, const QJsonObject &job) {
    if (engine.printDpi() == 0)
        return fail(uiText(QStringLiteral("Dokument nepovoluje tisk.")));
    QString error;
    auto pages = parsePageRange(job["range"].toString(), count, &error);
    if (!error.isEmpty())
        return fail(error);
    if (job["reverse"].toBool())
        std::reverse(pages.begin(), pages.end());
    const bool pdf = job["pdf"].toBool();
    const auto name = job["printer"].toString();
    const auto info = pdf ? QPrinterInfo() : QPrinterInfo::printerInfo(name);
    if (!pdf && (name.isEmpty() || info.isNull() || info.printerName() != name))
        return fail(uiText(QStringLiteral("Tiskárna není dostupná.")) + " " + name);
    // Construct the engine for this queue. Switching from the system default
    // can transfer the other device's paper, margins and orientation on Windows.
    auto printerOwner = std::make_unique<QPrinter>(info, QPrinter::HighResolution);
    auto &printer = *printerOwner;
    const auto target = job["output"].toString();
    QTemporaryFile file(QDir(job["temporary"].toString()).filePath("print-XXXXXX.pdf"));
    if (pdf) {
        if (target.isEmpty() || QFileInfo::exists(target))
            return fail(uiText(QStringLiteral("Výstup již existuje nebo není zadán.")));
        if (!file.open())
            return fail(file.errorString());
        file.setAutoRemove(false);
        const auto tempPath = file.fileName();
        file.remove();
        printer.setOutputFormat(QPrinter::PdfFormat);
        printer.setOutputFileName(tempPath);
        printer.setResolution(std::clamp(job["resolution"].toInt(300), 72, 1200));
    } else if (!printer.isValid() || printer.outputFormat() != QPrinter::NativeFormat ||
               printer.printerName() != name) {
        return fail(uiText(QStringLiteral("Tiskárna není dostupná.")) + " " + name);
    }
    printer.setDocName(QFileInfo(job["source"].toString()).fileName());
    const int color = job["colorMode"].toInt(-1);
    const int duplex = job["duplex"].toInt(-1);
    if (!pdf && color >= 0)
        printer.setColorMode(QPrinter::ColorMode(color));
    if (!pdf && duplex >= 0)
        printer.setDuplex(QPrinter::DuplexMode(duplex));
    const int copies = std::clamp(job["copies"].toInt(1), 1, 99);
    const bool hardwareCopies = !pdf && printer.supportsMultipleCopies();
    if (!pdf) {
        printer.setCopyCount(hardwareCopies ? copies : 1);
        if (hardwareCopies && copies > 1)
            printer.setCollateCopies(job["collate"].toBool());
    }
    const auto rotations = job["rotations"].toArray();
    const int requested = job["orientation"].toInt(-2);
    const bool automatic = requested == -1;
    if (requested < -1 || requested > 1)
        return fail(uiText(QStringLiteral("Neplatný formát papíru.")));
    const auto firstSize =
        rotatedSize(engine.pageInfo(pages.first()).points, rotations.at(pages.first()).toInt());
    const auto orientation = automatic
                                 ? (firstSize.width() > firstSize.height() ? QPageLayout::Landscape
                                                                           : QPageLayout::Portrait)
                                 : QPageLayout::Orientation(requested);
    QPageSize selected;
    if (pdf || job.contains("paperMm")) {
        auto spec = job;
        spec["orientation"] = int(orientation);
        QPageLayout layout;
        if (!deserializePrintLayout(spec, layout))
            return fail(uiText(QStringLiteral("Neplatný formát papíru.")));
        selected = layout.pageSize();
        if (pdf) {
            if (!printer.setPageLayout(layout))
                return fail(uiText(QStringLiteral("Neplatný formát papíru.")));
        } else {
            // Recover the driver's own form, including its Windows paper ID.
            const auto forms = info.supportedPageSizes();
            const auto match = std::find_if(forms.begin(), forms.end(), [&](const QPageSize &form) {
                return form.key() == job["paperKey"].toString() && form.isEquivalentTo(selected);
            });
            if (match == forms.end() || !printer.setPageSize(*match))
                return fail(uiText(QStringLiteral("%1 nepřijala formát %2. Zkuste výchozí papír."))
                                .arg(name, selected.name()));
        }
    }
    // Never replay margins, tray or resolution from another device. For auto
    // rotation, fit the content to the actual printable area of each sheet.
    if (!pdf && !automatic && printer.pageLayout().orientation() != orientation)
        printer.setPageOrientation(orientation);
    if ((!automatic && printer.pageLayout().orientation() != orientation) ||
        (selected.isValid() && !printer.pageLayout().pageSize().isEquivalentTo(selected)))
        return fail(
            name + "\n" +
            uiText(QStringLiteral("Tiskárna nepřijala zvolený formát nebo orientaci papíru.")));
    const int manualCopies = hardwareCopies ? 1 : copies;
    QVector<int> sequence;
    if (job["collate"].toBool())
        for (int c = 0; c < manualCopies; ++c)
            sequence += pages;
    else
        for (int p : pages)
            for (int c = 0; c < manualCopies; ++c)
                sequence.append(p);
    const auto context = pdf ? QString()
                             : QStringLiteral("%1 · %2 · %3\n")
                                   .arg(name, printer.pageLayout().pageSize().name(),
                                        printer.pageLayout().orientation() == QPageLayout::Landscape
                                            ? uiText(QStringLiteral("Na šířku"))
                                            : uiText(QStringLiteral("Na výšku")));
    QPainter painter;
    if (!painter.begin(&printer))
        return fail(context + uiText(QStringLiteral("Tisk se nepodařilo zahájit.")));
    for (int i = 0; i < sequence.size(); ++i) {
        if (i && !printer.newPage()) {
            printer.abort();
            return fail(context + uiText(QStringLiteral("Tisk stránky selhal.")));
        }
        const int p = sequence[i];
        int rotation = rotations.at(p).toInt();
        const auto area = printer.pageRect(QPrinter::DevicePixel);
        auto size = rotatedSize(engine.pageInfo(p).points, rotation);
        if (area.isEmpty() || size.isEmpty()) {
            printer.abort();
            return fail(name + "\n" + uiText(QStringLiteral("Neplatná tisknutelná oblast.")));
        }
        if (automatic && (size.width() > size.height()) != (area.width() > area.height())) {
            rotation = (rotation + 1) % 4;
            size.transpose();
        }
        // Bound raster work by output size even for a large drawing reduced to A4.
        const auto dest = fitRect(size, QRectF(0, 0, area.width(), area.height()));
        const double dpi = std::min(engine.printDpi(), printer.resolution());
        const double scale = std::min(dpi / 72., dest.width() / size.width() * dpi /
                                                     std::max(1, printer.resolution()));
        const auto full = QSize(qCeil(size.width() * scale), qCeil(size.height() * scale));
        if (full.width() <= 0 || full.height() <= 0 || full.width() > 32768 ||
            full.height() > 32768) {
            printer.abort();
            return fail(uiText(QStringLiteral("Stránka je pro tisk příliš velká.")));
        }
        for (int y = 0; y < full.height(); y += 512)
            for (int x = 0; x < full.width(); x += 512) {
                const auto tile = QRect(x, y, 512, 512).intersected(QRect(QPoint(), full));
                const auto image =
                    engine.render({p, rotation, full, tile, false, {}}, [] { return false; });
                if (image.isNull()) {
                    printer.abort();
                    return fail(uiText(QStringLiteral("Stránku nelze vykreslit pro tisk.")));
                }
                painter.drawImage(QRectF(dest.x() + x * dest.width() / full.width(),
                                         dest.y() + y * dest.height() / full.height(),
                                         tile.width() * dest.width() / full.width(),
                                         tile.height() * dest.height() / full.height()),
                                  image);
            }
        report({{"completed", i + 1}, {"total", sequence.size()}});
    }
    if (!painter.end() || printer.printerState() == QPrinter::Error ||
        printer.printerState() == QPrinter::Aborted)
        return fail(context + uiText(QStringLiteral("Tisk nebyl dokončen.")));
    const auto printedPath = printer.outputFileName();
    printerOwner.reset(); // close the native output handle before finalizing on Windows
    if (pdf) {
        // QPrinter has closed its output. No copy/delete fallback or overwrite.
        // Rename the closed native file in the same destination filesystem.
        if (!QFile::rename(printedPath, target))
            return fail(uiText(QStringLiteral("PDF nelze dokončit.")));
    }
    report({{"success", true}});
    return 0;
}
int runDocumentJob(const QJsonObject &job) {
    const auto mode = job["mode"].toString();
    if (mode == "images")
        return imagesPdf(job);
    auto engine = makePdfiumEngine();
    const auto opened = engine->open(job["source"].toString(), job["password"].toString());
    if (opened.error != OpenError::None)
        return fail(opened.message);
    if (mode == "search")
        return searchPdf(*engine, opened.pages, job);
    if (mode == "print")
        return printPdf(*engine, opened.pages, job);
    return fail(uiText(QStringLiteral("Neznámá operace.")));
}
} // namespace airlet
