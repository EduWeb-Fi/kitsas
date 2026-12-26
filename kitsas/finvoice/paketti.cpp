// SPDX-License-Identifier: GPL-3.0-or-later
#include "finvoice.h"
#include <QRegularExpression>
#include <QSaveFile>

#define MINIZ_NO_ZLIB_COMPATIBLE_NAMES
#include <miniz.h>

namespace Finvoice {
namespace {
QString tallennaTiedosto(const QString &polku, const QByteArray &data)
{
    QSaveFile tiedosto(polku);
    if (!tiedosto.open(QIODevice::WriteOnly) || tiedosto.write(data) != data.size() || !tiedosto.commit())
        return "Tiedoston tallentaminen epäonnistui. " + tiedosto.errorString();
    return {};
}
}

QString tiedostonimi(const QString &numero)
{
    return "lasku-" + QString(numero).replace(QRegularExpression("[^a-zA-Z0-9_-]"), "_");
}

QString tallennaXml(const QString &polku, const QByteArray &xml)
{
    if (xml.isEmpty())
        return "Finvoice XML puuttuu.";
    return tallennaTiedosto(polku, xml);
}

QString tallennaZip(const QString &polku, const QString &numero, const QByteArray &xml, const QByteArray &pdf)
{
    if (xml.isEmpty() || numero.trimmed().isEmpty())
        return "Finvoice XML tai laskun numero puuttuu.";
    if (!pdf.startsWith("%PDF-") || !pdf.trimmed().endsWith("%%EOF"))
        return "Laskun PDF-kuvan muodostaminen epäonnistui.";

    const QByteArray nimi = tiedostonimi(numero).toLatin1();
    mz_zip_archive paketti{};
    if (!mz_zip_writer_init_heap(&paketti, 0, 0))
        return "ZIP-paketin luominen epäonnistui.";

    void *data = nullptr;
    size_t koko = 0;
    const bool valmis =
        mz_zip_writer_add_mem(&paketti, (nimi + ".xml").constData(), xml.constData(), xml.size(), MZ_DEFAULT_LEVEL)
        && mz_zip_writer_add_mem(&paketti, (nimi + ".pdf").constData(), pdf.constData(), pdf.size(), MZ_DEFAULT_LEVEL)
        && mz_zip_writer_finalize_heap_archive(&paketti, &data, &koko);
    const bool suljettu = mz_zip_writer_end(&paketti);
    const QString virhe = valmis && suljettu
        ? tallennaTiedosto(polku, QByteArray::fromRawData(static_cast<const char *>(data), qsizetype(koko)))
        : QString("ZIP-paketin muodostaminen epäonnistui.");
    mz_free(data);
    return virhe;
}
}
