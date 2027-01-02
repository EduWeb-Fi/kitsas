// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QDate>
#include <QByteArray>
#include <QList>
#include <QSqlDatabase>
#include <QStringList>

namespace Finvoice {

struct LiiteTiedosto {
    QString nimi;
    QByteArray data;
};

struct Veroryhma {
    QString koodi;
    double prosentti = 0;
    qint64 netto = 0;
    qint64 vero = 0;
};

struct Ostolasku {
    QString myyja, tunnus, numero, iban, viite;
    QDate paiva, erapaiva;
    bool hyvitys = false;
    qint64 summa = 0;
    QStringList kuvaukset;
    QList<Veroryhma> verot;
    QList<LiiteTiedosto> liitteet; // Ensimmäinen on alkuperäinen XML.
};

struct Tuontitulos {
    int tosite = 0;
    QString virhe;
    QStringList huomiot;
};

struct Kirjausasetukset {
    int menotili;
    int ostovelkatili;
    bool alvvelvollinen;
};

QString lueOstolasku(const QString &nimi, const QByteArray &data, Ostolasku &lasku);
Tuontitulos tallennaLuonnos(QSqlDatabase db, const Ostolasku &lasku, const Kirjausasetukset &asetukset);
}
