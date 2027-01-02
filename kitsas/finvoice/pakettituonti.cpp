// SPDX-License-Identifier: GPL-3.0-or-later
#include "tuonti.h"
#include <QFileInfo>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QSet>
#define MINIZ_NO_ZLIB_COMPATIBLE_NAMES
#include <miniz.h>

namespace Finvoice {
namespace {
constexpr int maksimi = 32 * 1024 * 1024;

QString pura(const QByteArray &data, QList<LiiteTiedosto> &liitteet)
{
    mz_zip_archive zip{};
    const QString virhe = "Virheellinen tai liian suuri ZIP-paketti.";
    if (!data.startsWith("PK\x03\x04") || !mz_zip_reader_init_mem(&zip, data.constData(), data.size(), 0))
        return virhe;
    const auto sulje = qScopeGuard([&] { mz_zip_reader_end(&zip); });
    const auto maara = mz_zip_reader_get_num_files(&zip);
    if (!maara || maara > 32)
        return virhe;

    const QRegularExpression sallittu(R"(^[\p{L}\p{N}_ ()-][\p{L}\p{N}_. ()-]{0,119}$)");
    const QRegularExpression varattu("^(CON|PRN|AUX|NUL|COM[0-9]|LPT[0-9])(?:\\.|$)",
                                     QRegularExpression::CaseInsensitiveOption);
    QSet<QString> nimet;
    int jaljella = maksimi;
    for (mz_uint i = 0; i < maara; ++i) {
        mz_zip_archive_file_stat tieto{};
        if (!mz_zip_reader_file_stat(&zip, i, &tieto) || tieto.m_is_directory ||
            tieto.m_is_encrypted || !tieto.m_is_supported || !tieto.m_uncomp_size ||
            tieto.m_uncomp_size > unsigned(jaljella) || (tieto.m_external_attr >> 28) == 10)
            return virhe;
        const QByteArray raaka(tieto.m_filename);
        const QString nimi = QString::fromUtf8(raaka);
        if (mz_zip_reader_get_filename(&zip, i, nullptr, 0) != unsigned(raaka.size() + 1) ||
            nimi.toUtf8() != raaka || nimi != nimi.trimmed() || nimi.contains("..") ||
            !sallittu.match(nimi).hasMatch() || varattu.match(nimi).hasMatch() ||
            nimet.contains(nimi.toCaseFolded()))
            return "ZIP-paketissa on virheellinen tai toistuva tiedostonimi.";
        nimet.insert(nimi.toCaseFolded());
        const QString paate = QFileInfo(nimi).suffix().toLower();
        if (!QStringList{"xml", "pdf", "png", "jpg", "jpeg", "txt"}.contains(paate))
            return "ZIP-paketissa on tiedostotyyppi, jota ei tueta.";
        const int koko = int(tieto.m_uncomp_size);
        jaljella -= koko;
        QByteArray sisalto(koko, Qt::Uninitialized);
        if (!mz_zip_reader_extract_to_mem(&zip, i, sisalto.data(), koko, 0) ||
            sisalto.startsWith("PK") || sisalto.startsWith("MZ") ||
            (paate == "pdf" && !sisalto.startsWith("%PDF-")) ||
            (paate == "png" && !sisalto.startsWith("\x89PNG\r\n\x1a\n")) ||
            ((paate == "jpg" || paate == "jpeg") && !sisalto.startsWith("\xff\xd8\xff")) ||
            (paate == "txt" && sisalto.contains('\0')))
            return virhe;
        if (paate == "xml") {
            if (!liitteet.isEmpty() && liitteet.first().nimi.endsWith(".xml", Qt::CaseInsensitive))
                return "ZIP-paketissa on useampi kuin yksi XML-tiedosto.";
            liitteet.prepend({nimi, sisalto});
        } else {
            liitteet.append({nimi, sisalto});
        }
    }
    if (!liitteet.first().nimi.endsWith(".xml", Qt::CaseInsensitive))
        return "ZIP-paketista puuttuu XML-lasku.";
    return {};
}
}

QString lueXml(const QByteArray &data, Ostolasku &lasku);

QString lueOstolasku(const QString &nimi, const QByteArray &data, Ostolasku &lasku)
{
    lasku = {};
    if (data.isEmpty() || data.size() > maksimi)
        return "Tiedosto on tyhjä tai yli 32 Mt.";
    Ostolasku tulos;
    if (nimi.endsWith(".zip", Qt::CaseInsensitive)) {
        const QString virhe = pura(data, tulos.liitteet);
        if (!virhe.isEmpty())
            return virhe;
    } else if (nimi.endsWith(".xml", Qt::CaseInsensitive)) {
        tulos.liitteet.append({QFileInfo(nimi).fileName(), data});
    } else {
        return "Valitse XML- tai ZIP-tiedosto.";
    }
    const QString virhe = lueXml(tulos.liitteet.first().data, tulos);
    if (virhe.isEmpty())
        lasku = tulos;
    return virhe;
}
}
