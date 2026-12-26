// SPDX-License-Identifier: GPL-3.0-or-later
#include "vienti.h"
#include "finvoice.h"
#include "db/kirjanpito.h"
#include "db/tositetyyppimodel.h"
#include "model/tosite.h"
#include "model/tositerivit.h"
#include "sqlite/sqlitemodel.h"
#include <QCryptographicHash>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QLineEdit>
#include <QMessageBox>
#include <QPointer>
#include <QDateTime>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSettings>

namespace Finvoice {
namespace {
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
    tiedot.tilausnumero = lasku.tilausNumero();
    tiedot.asiakasViite = lasku.asiakasViite();
    tiedot.hyvitys = tosite.tyyppi() == TositeTyyppi::HYVITYSLASKU;
    if (lasku.alkuperaisNumero())
        tiedot.alkuperainen = QString::number(lasku.alkuperaisNumero());
    tiedot.alkuperainenPaiva = lasku.alkuperaisPvm();
    tiedot.summa = lasku.summa();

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
                             rivi.alvProsentti(), netto, rivi.bruttoYhteensa()});
    }
    return tiedot;
}

bool paikallinen(const QString &uid, const QString &polku)
{
    return kp()->yhteysModel() == kp()->sqlite() && !uid.isEmpty()
        && kp()->asetukset()->uid() == uid && kp()->sqlite()->tiedostopolku() == polku;
}

void tallenna(QWidget *ikkuna, Tosite &tosite, const QString &uid, const QString &polku)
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

    const QString nimi = QString(tiedot.numero).replace(QRegularExpression("[^a-zA-Z0-9_-]"), "_");
    const QDir hakemisto(asetukset->value(avain + "Hakemisto", QDir::homePath()).toString());
    const QString kohde = QFileDialog::getSaveFileName(ikkuna, "Vie Finvoice (XML)",
        hakemisto.filePath("lasku-" + nimi + ".xml"), "Finvoice (*.xml)");
    if (kohde.isEmpty() || !paikallinen(uid, polku))
        return;
    QSaveFile tiedosto(kohde);
    if (!tiedosto.open(QIODevice::WriteOnly) || tiedosto.write(tulos.xml) != tulos.xml.size() || !tiedosto.commit()) {
        QMessageBox::warning(ikkuna, "Finvoice", "Tiedoston tallentaminen epäonnistui. " + tiedosto.errorString());
        return;
    }
    asetukset->setValue(avain + "Osoite", tiedot.myyja.osoite);
    asetukset->setValue(avain + "Valittaja", tiedot.myyja.valittaja);
    asetukset->setValue(avain + "Hakemisto", QFileInfo(kohde).absolutePath());
    const QString vienti = avain + "Vienti/" + QString::number(tositeId) + "/";
    asetukset->setValue(vienti + "Aika", QDateTime::currentDateTimeUtc());
    asetukset->setValue(vienti + "SHA256", QCryptographicHash::hash(tulos.xml, QCryptographicHash::Sha256).toHex());
    QMessageBox::information(ikkuna, "Finvoice", "Lasku vietiin tiedostoon. Lähetä se erikseen Laskumapissa.");
}
}

void vieLasku(QWidget *ikkuna, int tositeId)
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
            tallenna(ikkuna, *tosite, uid, polku);
        if (tarkistus)
            tarkistus->deleteLater();
    });
    tosite->lataa(tositeId);
}
}
