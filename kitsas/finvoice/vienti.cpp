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

    for (int i = 0; i < tosite.rivit()->rowCount(); ++i) {
        const auto rivi = tosite.rivit()->rivi(i);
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
    QDialog valinnat(ikkuna);
    valinnat.setWindowTitle("Paikallinen verkkolaskutus");
    QFormLayout lomake(&valinnat);
    QLineEdit osoite(asetukset->value(avain + "Osoite", kp()->asetukset()->asetus(AsetusModel::OvtTunnnus)).toString());
    QLineEdit valittaja(asetukset->value(avain + "Valittaja", kp()->asetukset()->asetus(AsetusModel::Operaattori)).toString());
    lomake.addRow("Lähettäjän verkkolaskuosoite", &osoite);
    lomake.addRow("Lähettäjän välittäjätunnus", &valittaja);
    QDialogButtonBox napit(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    lomake.addRow(&napit);
    QObject::connect(&napit, &QDialogButtonBox::accepted, &valinnat, &QDialog::accept);
    QObject::connect(&napit, &QDialogButtonBox::rejected, &valinnat, &QDialog::reject);
    if (valinnat.exec() != QDialog::Accepted || !paikallinen(uid, polku))
        return;
    tiedot.myyja.osoite = osoite.text().trimmed();
    tiedot.myyja.valittaja = valittaja.text().trimmed();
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
    asetukset->setValue(avain + "Osoite", tiedot.myyja.osoite);
    asetukset->setValue(avain + "Valittaja", tiedot.myyja.valittaja);
    asetukset->setValue(avain + "Hakemisto", QFileInfo(kohde).absolutePath());
    const QString vienti = avain + "Vienti/" + QString::number(tositeId) + "/";
    asetukset->setValue(vienti + "Aika", QDateTime::currentDateTimeUtc());
    asetukset->setValue(vienti + "Muoto", zip ? "ZIP" : "XML");
    asetukset->setValue(vienti + "SHA256", QCryptographicHash::hash(tulos.xml, QCryptographicHash::Sha256).toHex());
    QMessageBox::information(ikkuna, "Finvoice", "Lasku vietiin tiedostoon. Lähetä se erikseen Laskumapissa.");
}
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
