// SPDX-License-Identifier: GPL-3.0-or-later
#include "vienti.h"
#include "finvoice.h"
#include "db/kirjanpito.h"
#include "db/tositetyyppimodel.h"
#include "laskutus/tulostus/laskuntulostaja.h"
#include "model/tosite.h"
#include "model/tositerivit.h"
#include "sqlite/sqlitemodel.h"
#include "validator/viitevalidator.h"
#include <QCryptographicHash>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPointer>
#include <QDateTime>
#include <QFileInfo>
#include <QSettings>

namespace Finvoice {
Laskutiedot laskutiedot(Tosite &tosite)
{
    const auto *asetukset = kp()->asetukset();
    const auto lasku = tosite.constLasku();
    Laskutiedot tiedot;
    auto &myyja = tiedot.myyja;
    myyja.nimi = asetukset->nimi();
    myyja.ytunnus = asetukset->ytunnus();
    if (asetukset->onko(AsetusModel::AlvVelvollinen))
        myyja.alvtunnus = "FI" + QString(myyja.ytunnus).remove('-');
    myyja.katu = asetukset->asetus(AsetusModel::Katuosoite);
    myyja.kaupunki = asetukset->asetus(AsetusModel::Kaupunki);
    myyja.postinumero = asetukset->asetus(AsetusModel::Postinumero);
    myyja.maa = "FI";

    const auto asiakas = tosite.kumppanimap();
    auto &ostaja = tiedot.ostaja;
    ostaja.nimi = asiakas.value("nimi").toString();
    ostaja.alvtunnus = asiakas.value("alvtunnus").toString();
    if (ostaja.alvtunnus.startsWith("FI") && ostaja.alvtunnus.size() == 10)
        ostaja.ytunnus = ostaja.alvtunnus.mid(2).insert(7, '-');
    ostaja.katu = asiakas.value("osoite").toString();
    ostaja.kaupunki = asiakas.value("kaupunki").toString();
    ostaja.postinumero = asiakas.value("postinumero").toString();
    ostaja.maa = asiakas.value("maa", "fi").toString().toUpper();
    ostaja.osoite = asiakas.value("ovt").toString();
    ostaja.valittaja = asiakas.value("operaattori").toString();

    tiedot.numero = lasku.numero();
    tiedot.paiva = tosite.laskupvm();
    tiedot.erapaiva = tosite.erapvm();
    tiedot.viite = QString(tosite.viite()).remove(' ');
    if (asetukset->onko(AsetusModel::LaskuRF) && !tiedot.viite.startsWith("RF")
        && ViiteValidator::kelpaako(tiedot.viite))
        tiedot.viite = ViiteNumero(tiedot.viite).rfviite().remove(' ');
    tiedot.tilausnumero = lasku.tilausNumero();
    tiedot.asiakasViite = lasku.asiakasViite();
    tiedot.hyvitys = tosite.tyyppi() == TositeTyyppi::HYVITYSLASKU;
    if (lasku.alkuperaisNumero())
        tiedot.alkuperainen = QString::number(lasku.alkuperaisNumero());
    tiedot.alkuperainenPaiva = lasku.alkuperaisPvm();
    tiedot.summa = lasku.summa();
    tiedot.bruttoperuste = lasku.riviTyyppi() != Lasku::NETTORIVIT;

    const auto tilit = asetukset->asetus(AsetusModel::LaskuIbanit).split(',', Qt::SkipEmptyParts);
    tiedot.iban = lasku.iban();
    if (tiedot.iban.isEmpty() && tilit.size() == 1)
        tiedot.iban = tilit.first();
    tiedot.iban.remove(' ');
    const auto tili = kp()->tilit()->tiliIbanilla(tiedot.iban);
    tiedot.bic = tili.bic();
    if (tiedot.bic.isEmpty())
        tiedot.bic = Iban(tiedot.iban).bic();

    // The editor also contains an empty input row. Export the same rows as the saved voucher.
    const auto rivit = tosite.rivit()->rivit();
    for (const auto &rivitiedot : rivit) {
        const TositeRivi rivi(rivitiedot.toMap());
        const auto netto = Euro::fromDouble(rivi.nettoYhteensa());
        tiedot.rivit.append({rivi.nimike(), rivi.kuvaus(), rivi.yksikko(), rivi.unKoodi(),
                             rivi.myyntiKpl(), rivi.aNetto(), rivi.aleProsentti(),
                             Euro::fromDouble(rivi.laskennallinenEuroAlennus()), rivi.alvkoodi(),
                             rivi.alvProsentti(), netto, tiedot.bruttoperuste
                                 ? rivi.bruttoYhteensa() : netto + netto * (rivi.alvProsentti() / 100.0)});
    }
    return tiedot;
}

namespace {
bool paikallinen(const QString &uid, const QString &polku)
{
    return kp()->yhteysModel() == kp()->sqlite() && !uid.isEmpty()
        && kp()->asetukset()->uid() == uid && kp()->sqlite()->tiedostopolku() == polku;
}

bool lahettaja(QWidget *ikkuna, Osapuoli &myyja, const QString &avain, bool muokkaa)
{
    const auto tieto = [&](const QString &nimi, int asetus) {
        const QString arvo = kp()->settings()->value(avain + nimi).toString().trimmed();
        return arvo.isEmpty() ? kp()->asetukset()->asetus(asetus).trimmed() : arvo;
    };
    myyja.osoite = tieto("Osoite", AsetusModel::OvtTunnnus);
    myyja.valittaja = tieto("Valittaja", AsetusModel::Operaattori);
    if (!muokkaa && !myyja.osoite.isEmpty() && !myyja.valittaja.isEmpty())
        return true;

    QDialog valinnat(ikkuna);
    valinnat.setWindowTitle("Lähettäjän verkkolaskutiedot");
    QFormLayout lomake(&valinnat);
    lomake.addRow(new QLabel(kp()->asetukset()->nimi()));
    QLineEdit osoite(myyja.osoite);
    QLineEdit valittaja(myyja.valittaja);
    lomake.addRow("Lähettäjän verkkolaskuosoite", &osoite);
    lomake.addRow("Lähettäjän välittäjätunnus", &valittaja);
    QDialogButtonBox napit(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    lomake.addRow(&napit);
    QObject::connect(&napit, &QDialogButtonBox::accepted, &valinnat, &QDialog::accept);
    QObject::connect(&napit, &QDialogButtonBox::rejected, &valinnat, &QDialog::reject);
    if (valinnat.exec() != QDialog::Accepted)
        return false;
    myyja.osoite = osoite.text().trimmed();
    myyja.valittaja = valittaja.text().trimmed();
    if (myyja.osoite.isEmpty() || myyja.valittaja.isEmpty()) {
        QMessageBox::warning(ikkuna, "Finvoice", "Anna lähettäjän verkkolaskuosoite ja välittäjätunnus.");
        return false;
    }
    return true;
}

void tallennaLahettaja(const QString &avain, const Osapuoli &myyja)
{
    kp()->settings()->setValue(avain + "Osoite", myyja.osoite);
    kp()->settings()->setValue(avain + "Valittaja", myyja.valittaja);
}

void tallenna(QWidget *ikkuna, Tosite &tosite, const QString &uid, const QString &polku, Muoto muoto)
{
    const auto lasku = tosite.constLasku();
    if (tosite.tila() < Tosite::VALMISLASKU || lasku.toiminimi()
        || (tosite.tyyppi() != TositeTyyppi::MYYNTILASKU && tosite.tyyppi() != TositeTyyppi::HYVITYSLASKU)
        || (lasku.maksutapa() != Lasku::LASKU && lasku.maksutapa() != Lasku::SUORITEPERUSTE)) {
        QMessageBox::warning(ikkuna, "Finvoice", "Tätä laskutyyppiä ei voi vielä viedä Finvoice-tiedostona.");
        return;
    }
    const int tositeId = tosite.id();
    auto tiedot = laskutiedot(tosite);
    const QString avain = "FinvoiceTiedostot/" + uid + "/";
    auto *asetukset = kp()->settings();
    if (!lahettaja(ikkuna, tiedot.myyja, avain, false) || !paikallinen(uid, polku))
        return;
    const auto tulos = kirjoita(tiedot);
    if (!tulos.virhe.isEmpty()) {
        QMessageBox::warning(ikkuna, "Finvoice", tulos.virhe);
        return;
    }

    const bool zip = muoto == Muoto::Zip;
    const QString nimi = tiedostonimi(tiedot.numero) + (zip ? ".zip" : ".xml");
    const QDir hakemisto(asetukset->value(avain + "Hakemisto", QDir::homePath()).toString());
    const QByteArray pdf = zip ? LaskunTulostaja(kp()).pdf(tosite) : QByteArray();
    const QString kohde = QFileDialog::getSaveFileName(ikkuna,
        zip ? "Vie Finvoice ja laskukuva (ZIP)" : "Vie Finvoice (XML)",
        hakemisto.filePath(nimi), zip ? "ZIP-arkisto (*.zip)" : "Finvoice (*.xml)");
    if (kohde.isEmpty() || !paikallinen(uid, polku))
        return;
    const QString virhe = zip ? tallennaZip(kohde, tiedot.numero, tulos.xml, pdf)
                              : tallennaXml(kohde, tulos.xml);
    if (!virhe.isEmpty()) {
        QMessageBox::warning(ikkuna, "Finvoice", virhe);
        return;
    }
    tallennaLahettaja(avain, tiedot.myyja);
    asetukset->setValue(avain + "Hakemisto", QFileInfo(kohde).absolutePath());
    const QString vienti = avain + "Vienti/" + QString::number(tositeId) + "/";
    asetukset->setValue(vienti + "Aika", QDateTime::currentDateTimeUtc());
    asetukset->setValue(vienti + "Muoto", zip ? "ZIP" : "XML");
    asetukset->setValue(vienti + "SHA256", QCryptographicHash::hash(tulos.xml, QCryptographicHash::Sha256).toHex());
    QMessageBox::information(ikkuna, "Finvoice", "Lasku vietiin tiedostoon. Lähetä se erikseen Laskumapissa.");
}
}

void muokkaaLahettajaa(QWidget *ikkuna)
{
    const QString uid = kp()->asetukset()->uid();
    const QString polku = kp()->sqlite()->tiedostopolku();
    const QString avain = "FinvoiceTiedostot/" + uid + "/";
    Osapuoli myyja;
    if (paikallinen(uid, polku) && lahettaja(ikkuna, myyja, avain, true) && paikallinen(uid, polku))
        tallennaLahettaja(avain, myyja);
}

void vieLasku(QWidget *ikkuna, int tositeId, Muoto muoto)
{
    const QString uid = kp()->asetukset()->uid();
    const QString polku = kp()->sqlite()->tiedostopolku();
    if (!paikallinen(uid, polku) || !tositeId)
        return;
    auto *tosite = new Tosite(ikkuna);
    QObject::connect(kp(), &Kirjanpito::tietokantaVaihtui, tosite, &QObject::deleteLater);
    QObject::connect(tosite, &Tosite::latausvirhe, ikkuna, [tosite, ikkuna] {
        tosite->deleteLater();
        QMessageBox::warning(ikkuna, "Finvoice", "Laskun lataaminen epäonnistui.");
    });
    QObject::connect(tosite, &Tosite::ladattu, ikkuna, [=] {
        QPointer<Tosite> tarkistus(tosite);
        if (paikallinen(uid, polku))
            tallenna(ikkuna, *tosite, uid, polku, muoto);
        if (tarkistus)
            tarkistus->deleteLater();
    });
    tosite->lataa(tositeId);
}
}
