// SPDX-License-Identifier: GPL-3.0-or-later
#include "tuonti.h"
#include "db/tositetyyppimodel.h"
#include "kitsas.h"
#include "model/tosite.h"
#include "model/tositevienti.h"
#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMimeDatabase>
#include <QScopeGuard>
#include <QSqlError>
#include <QSqlQuery>

namespace Finvoice {
namespace {
QString hash(const QByteArray &data)
{
    return QString::fromLatin1(QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex());
}

bool suorita(QSqlQuery &kysely, const QString &sql, const QVariantList &arvot)
{
    if (!kysely.prepare(sql))
        return false;
    for (const auto &arvo : arvot)
        kysely.addBindValue(arvo);
    return kysely.exec();
}

bool kirjaa(QSqlQuery &kysely, int tosite, int rivi, const QDate &paiva, int tili,
            int kumppani, const QString &selite, qint64 debet, int alv, double prosentti)
{
    const bool vasta = rivi == 0;
    const int tyyppi = TositeVienti::OSTO + (vasta ? TositeVienti::VASTAKIRJAUS : TositeVienti::KIRJAUS);
    if (!suorita(kysely, "INSERT INTO Vienti(tosite,rivi,tyyppi,pvm,tili,selite,debetsnt,kreditsnt,"
                         "alvkoodi,alvprosentti,kumppani) VALUES(?,?,?,?,?,?,?,?,?,?,?)",
                 {tosite, rivi, tyyppi, paiva, tili ? QVariant(tili) : QVariant(), selite,
                  qMax<qint64>(debet, 0), qMax<qint64>(-debet, 0), alv, prosentti,
                  kumppani ? QVariant(kumppani) : QVariant()}))
        return false;
    return !vasta || suorita(kysely, "UPDATE Vienti SET eraid=id WHERE id=?", {kysely.lastInsertId()});
}
}

Tuontitulos tallennaLuonnos(QSqlDatabase db, const Ostolasku &l, const Kirjausasetukset &asetukset)
{
    const Tuontitulos virhe{0, "Luonnoksen tallennus epäonnistui. Tarkista tietokanta ja tilit."};
    if (l.liitteet.isEmpty() || db.driverName() != "QSQLITE" || !db.transaction())
        return virhe;
    auto peru = qScopeGuard([&] { db.rollback(); });
    QSqlQuery q(db);
    if (!q.exec("CREATE TABLE IF NOT EXISTS EwFinvoiceTuonti("
                "hash TEXT NOT NULL UNIQUE,tunnus TEXT NOT NULL UNIQUE,"
                "tosite INTEGER PRIMARY KEY REFERENCES Tosite(id) ON DELETE CASCADE)"))
        return virhe;
    const QString tiiviste = hash(l.liitteet.first().data);
    const QString tunnus = l.tunnus + (l.hyvitys ? "/H/" : "/L/") + l.numero;
    if (!suorita(q, "SELECT hash,tosite FROM EwFinvoiceTuonti WHERE hash=? OR tunnus=?", {tiiviste, tunnus}))
        return virhe;
    if (q.next()) {
        const QString viesti = q.value(0).toString() == tiiviste
            ? "Lasku on jo tuotu." : "Samalla numerolla on tuotu eri versio laskusta.";
        return {0, viesti + " " + QString("Tosite %1.").arg(q.value(1).toInt())};
    }
    if (q.lastError().isValid())
        return virhe;

    Tuontitulos tulos;
    int kumppani = 0;
    int menotili = asetukset.menotili;
    if (!suorita(q, "SELECT id,nimi,json FROM Kumppani WHERE upper(replace(replace(alvtunnus,'-',''),' ','')) IN (?,?)",
                 {l.tunnus, l.tunnus.mid(2)}))
        return virhe;
    if (q.next()) {
        kumppani = q.value(0).toInt();
        if (q.value(1).toString().simplified().compare(l.myyja.simplified(), Qt::CaseInsensitive))
            tulos.huomiot << "Toimittajan nimi poikkeaa rekisteristä.";
        const auto tiedot = QJsonDocument::fromJson(q.value(2).toByteArray()).object();
        if (q.next()) {
            kumppani = 0;
            tulos.huomiot << "Useita toimittajia samalla tunnuksella. Valitse toimittaja.";
        } else {
            menotili = tiedot.value("menotili").toVariant().toInt();
            if (!menotili)
                menotili = asetukset.menotili;
        }
    } else {
        tulos.huomiot << "Uusi toimittaja. Tarkista tiedot.";
    }
    if (q.lastError().isValid())
        return virhe;
    if (!suorita(q, "SELECT kumppani FROM KumppaniIban WHERE replace(upper(iban),' ','')=?", {l.iban}))
        return virhe;
    if (l.iban.isEmpty() || !q.next() || !kumppani || q.value(0).toInt() != kumppani)
        tulos.huomiot << "Tarkista laskun tilinumero " + l.iban;
    if (q.lastError().isValid())
        return virhe;
    if (l.viite.isEmpty())
        tulos.huomiot << "Laskulla ei ole maksuviitettä.";
    if (!suorita(q, "SELECT numero FROM Tili WHERE numero=?", {menotili}))
        return virhe;
    if (!q.next())
        menotili = 0;
    if (q.lastError().isValid())
        return virhe;
    if (!menotili)
        tulos.huomiot << "Valitse menotili.";
    if (!asetukset.ostovelkatili)
        return {0, "Määritä ostovelkatili ennen tuontia."};

    const QString otsikko = l.myyja + (l.hyvitys ? " – Hyvityslasku " : " – Lasku ") + l.numero;
    QJsonObject tiedot{
        {"lasku", QJsonObject{{"numero", l.numero}, {"iban", l.iban}}},
        {"ewFinvoice", QJsonObject{{"myyja", l.myyja}, {"alvtunnus", l.tunnus},
                                   {"huomiot", QJsonArray::fromStringList(tulos.huomiot)},
                                   {"kuvaukset", QJsonArray::fromStringList(l.kuvaukset)}}}
    };
    if (!kumppani)
        tiedot.insert("kumppani", QJsonObject{{"nimi", l.myyja}, {"alvtunnus", l.tunnus}});
    const auto json = QString::fromUtf8(QJsonDocument(tiedot).toJson(QJsonDocument::Compact));
    if (!suorita(q, "INSERT INTO Tosite(pvm,tyyppi,tila,tunniste,otsikko,kumppani,laskupvm,erapvm,viite,json)"
                    " VALUES(?,?,?,0,?,?,?,?,?,?)",
                 {l.paiva, int(TositeTyyppi::MENO), int(Tosite::LUONNOS), otsikko,
                  kumppani ? QVariant(kumppani) : QVariant(), l.paiva, l.erapaiva, l.viite, json}))
        return virhe;
    const int id = q.lastInsertId().toInt();
    if (!id || !suorita(q, "INSERT INTO EwFinvoiceTuonti(hash,tunnus,tosite) VALUES(?,?,?)", {tiiviste, tunnus, id}) ||
        !suorita(q, "INSERT INTO Tositeloki(tosite,tila) VALUES(?,?)", {id, int(Tosite::LUONNOS)}) ||
        !kirjaa(q, id, 0, l.paiva, asetukset.ostovelkatili, kumppani, otsikko, -l.summa, 0, 0))
        return virhe;

    int rivi = 0;
    const QString selite = l.kuvaukset.join(" / ").left(250);
    for (const auto &v : l.verot) {
        const int alv = !asetukset.alvvelvollinen ? AlvKoodi::EIALV
                       : v.koodi == "Z" ? AlvKoodi::ALV0 : AlvKoodi::OSTOT_BRUTTO;
        if (!kirjaa(q, id, ++rivi, l.paiva, menotili, kumppani, selite, v.netto + v.vero,
                    alv, asetukset.alvvelvollinen ? v.prosentti : 0))
            return virhe;
    }
    QMimeDatabase mime;
    for (const auto &liite : l.liitteet) {
        const QString tyyppi = mime.mimeTypeForFile(liite.nimi, QMimeDatabase::MatchExtension).name();
        if (!suorita(q, "INSERT INTO Liite(tosite,nimi,tyyppi,sha,data) VALUES(?,?,?,?,?)",
                     {id, liite.nimi, tyyppi, hash(liite.data), liite.data}))
            return virhe;
    }
    if (!db.commit())
        return virhe;
    peru.dismiss();
    tulos.tosite = id;
    return tulos;
}
}
