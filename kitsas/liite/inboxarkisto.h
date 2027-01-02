// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QDir>
#include <QFile>
#include <QRegularExpression>

namespace InboxArkisto {

inline QString arkistonimi(const QString &nimi, const QString &sarja, int tunniste)
{
    const QString alku = sarja.isEmpty() ? QString() : sarja + "-";
    const QString tunnus = alku + QString::number(tunniste).rightJustified(2, '0');
    if (nimi.startsWith(tunnus + " "))
        return nimi;

    QString kuvaus = nimi;
    if (!alku.isEmpty()) {
        const QRegularExpression etuliite("^" + QRegularExpression::escape(alku)
                                          + R"([0-9]*\s+(?=\S))");
        kuvaus.remove(etuliite);
    }
    return tunnus + " " + kuvaus;
}

inline bool siirraNimella(QFile &lahde, const QDir &kohde, const QString &nimi)
{
    if (!kohde.exists() || QFileInfo(nimi).fileName() != nimi)
        return false;
    const QFileInfo info(lahde);
    QString polku = kohde.absoluteFilePath(nimi);
    if (polku == info.absoluteFilePath())
        return true;

    const int piste = nimi.lastIndexOf('.');
    const int loppu = piste < 0 ? nimi.size() : piste;
    for (int numero = 1; QFileInfo::exists(polku); ++numero)
        polku = kohde.absoluteFilePath(nimi.left(loppu) + "_" + QString::number(numero)
                                       + nimi.mid(loppu));
    return lahde.rename(polku);
}

inline bool siirra(QFile &lahde, const QDir &kohde, const QString &sarja, int tunniste)
{
    if (tunniste <= 0)
        return false;
    return siirraNimella(lahde, kohde, arkistonimi(QFileInfo(lahde).fileName(), sarja, tunniste));
}

}
