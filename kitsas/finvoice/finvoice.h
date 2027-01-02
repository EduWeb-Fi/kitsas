// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "model/euro.h"
#include <QDate>
#include <QList>

namespace Finvoice {
struct Osapuoli {
    QString nimi, ytunnus, alvtunnus, katu, kaupunki, postinumero, maa;
    QString osoite, valittaja;
};

struct Rivi {
    QString nimike, kuvaus, yksikko, unKoodi;
    double maara = 0;
    double yksikkohinta = 0;
    double alennusProsentti = 0;
    Euro alennus;
    int alvKoodi = 0;
    double alvProsentti = 0;
    Euro netto;
    Euro brutto;
};

struct Laskutiedot {
    Osapuoli myyja, ostaja;
    QString numero, viite, iban, bic, tilausnumero, asiakasViite, alkuperainen;
    QDate paiva, erapaiva, alkuperainenPaiva;
    bool hyvitys = false;
    bool bruttoperuste = false;
    Euro summa;
    QList<Rivi> rivit;
};

struct Tulos {
    QByteArray xml;
    QString virhe;
};

Tulos kirjoita(const Laskutiedot &lasku);
QString tallennaXml(const QString &polku, const QByteArray &xml);
QString tallennaZip(const QString &polku, const QString &numero, const QByteArray &xml, const QByteArray &pdf);
QString tiedostonimi(const QString &numero);
QString tarkistaSkeema(const QByteArray &xml);
}
