// SPDX-License-Identifier: GPL-3.0-or-later
#include "tuonti.h"
#include "validator/ibanvalidator.h"
#include "validator/viitevalidator.h"
#include "validator/ytunnusvalidator.h"
#include <QMap>
#include <QRegularExpression>
#include <QXmlStreamReader>

namespace Finvoice {
namespace {
using Arvot = QMap<QString, QString>;

bool sentit(QString arvo, qint64 &tulos)
{
    static const QRegularExpression luku(R"(^([+-]?)([0-9]{1,12})(?:[,.]([0-9]{1,2})0*)?$)");
    const auto osuma = luku.match(arvo);
    if (!osuma.hasMatch())
        return false;
    tulos = osuma.captured(2).toLongLong() * 100 + osuma.captured(3).leftJustified(2, '0').toInt();
    if (osuma.captured(1) == "-")
        tulos = -tulos;
    return true;
}

QString tunnus(QString arvo)
{
    arvo = arvo.toUpper().remove(' ').remove('-');
    if (arvo.startsWith("FI"))
        arvo.remove(0, 2);
    if (arvo.size() != 8 || !YTunnusValidator::kelpaako(arvo.left(7) + "-" + arvo.right(1)))
        return {};
    return "FI" + arvo;
}

QString tarkista(const Arvot &kentat, const QList<Arvot> &ryhmat, Ostolasku &lasku)
{
    const QString myyja = "SellerPartyDetails/";
    const QString tiedot = "InvoiceDetails/";
    const QString maksu = "EpiDetails/EpiPaymentInstructionDetails/";
    const QString id = kentat.value(myyja + "SellerPartyIdentifier");
    const QString alv = kentat.value(myyja + "SellerOrganisationTaxCode");
    lasku.myyja = kentat.value(myyja + "SellerOrganisationName");
    lasku.tunnus = tunnus(id.isEmpty() ? alv : id);
    if (lasku.myyja.isEmpty() || lasku.tunnus.isEmpty() || (!alv.isEmpty() && tunnus(alv) != lasku.tunnus))
        return "Myyjän nimi tai Y-tunnus puuttuu tai tunnukset ovat ristiriidassa.";

    const QString tyyppi = kentat.value(tiedot + "InvoiceTypeCode");
    lasku.hyvitys = tyyppi == "INV02";
    if (!lasku.hyvitys && tyyppi != "INV01")
        return "Laskutyyppiä ei tueta.";
    lasku.numero = kentat.value(tiedot + "InvoiceNumber");
    lasku.paiva = QDate::fromString(kentat.value(tiedot + "InvoiceDate"), "yyyyMMdd");
    const QString era = kentat.value(tiedot + "InvoiceDueDate");
    const QString epiEra = kentat.value(maksu + "EpiDateOptionDate");
    lasku.erapaiva = QDate::fromString(era.isEmpty() ? epiEra : era, "yyyyMMdd");
    if (lasku.numero.isEmpty() || !lasku.paiva.isValid() || !lasku.erapaiva.isValid() ||
        (!era.isEmpty() && !epiEra.isEmpty() && era != epiEra))
        return "Laskun numero, päiväys tai eräpäivä puuttuu tai on virheellinen.";

    const QString tili = kentat.value("SellerInformationDetails/SellerAccountDetails/SellerAccountID");
    lasku.iban = kentat.value("EpiDetails/EpiPartyDetails/EpiBeneficiaryPartyDetails/EpiAccountID", tili);
    lasku.viite = kentat.value(maksu + "EpiRemittanceInfoIdentifier");
    if ((!lasku.iban.isEmpty() && !IbanValidator::kelpaako(lasku.iban)) ||
        (!tili.isEmpty() && tili != lasku.iban) ||
        (!lasku.viite.isEmpty() && !ViiteValidator::kelpaako(lasku.viite)))
        return "Tarkista laskun IBAN ja maksuviite.";

    qint64 netto, vero;
    const QString virhe = "Laskun summat tai ALV-erittely eivät täsmää.";
    if (!sentit(kentat.value(tiedot + "InvoiceTotalVatExcludedAmount"), netto) ||
        !sentit(kentat.value(tiedot + "InvoiceTotalVatAmount"), vero) ||
        !sentit(kentat.value(tiedot + "InvoiceTotalVatIncludedAmount"), lasku.summa) ||
        lasku.summa != netto + vero || (lasku.hyvitys ? lasku.summa >= 0 : lasku.summa <= 0))
        return virhe;
    const QString maksettava = kentat.value(maksu + "EpiInstructedAmount");
    qint64 maksettavaSnt;
    if (!maksettava.isEmpty() && (!sentit(maksettava, maksettavaSnt) || maksettavaSnt != lasku.summa))
        return virhe;

    for (const auto &r : ryhmat) {
        Veroryhma v;
        if (!sentit(r.value("VatBaseAmount"), v.netto) || !sentit(r.value("VatRateAmount"), v.vero))
            return virhe;
        if (!v.netto && !v.vero)
            continue;
        bool ok;
        v.prosentti = QString(r.value("VatRatePercent")).replace(',', '.').toDouble(&ok);
        v.koodi = r.value("VatCode");
        if (!ok || !(v.prosentti >= 0 && v.prosentti <= 100) ||
            qAbs(qRound64(v.prosentti * 100) - v.prosentti * 100) > 0.000001 ||
            (v.koodi == "S" ? v.prosentti == 0 || qRound64(v.netto * v.prosentti / 100) != v.vero
                             : v.koodi != "Z" || v.prosentti != 0 || v.vero != 0))
            return "ALV-koodia, verokantaa tai pyöristystä ei tueta.";
        netto -= v.netto;
        vero -= v.vero;
        lasku.verot.append(v);
    }
    return netto || vero || lasku.verot.isEmpty() ? virhe : QString();
}
}

QString lueXml(const QByteArray &data, Ostolasku &lasku)
{
    const QString virhe = "Virheellinen tai moniosainen Finvoice 3.0 -asiakirja.";
    if (data.size() > 4 * 1024 * 1024)
        return "XML-tiedosto on yli 4 Mt.";
    QXmlStreamReader xml;
    const auto alku = data.left(512).toLower();
    if (alku.startsWith("<?xml") && alku.split('>').first().contains("iso-8859-15")) {
        QString teksti = QString::fromLatin1(data);
        const QString korvaavat = QStringLiteral("€ŠšŽžŒœŸ");
        const int merkit[] = {164, 166, 168, 180, 184, 188, 189, 190};
        for (int i = 0; i < 8; ++i)
            teksti.replace(QChar(merkit[i]), korvaavat.at(i));
        teksti.replace(alku.indexOf("iso-8859-15"), 11, "UTF-8");
        xml.addData(teksti.toUtf8());
    } else {
        xml.addData(data);
    }
    Arvot kentat;
    QList<Arvot> ryhmat;
    QStringList polku;
    QString arvo;
    int juuri = 0;
    bool loytyi = false;
    while (!xml.atEnd()) {
        const auto tapahtuma = xml.readNext();
        if (tapahtuma == QXmlStreamReader::DTD || tapahtuma == QXmlStreamReader::EntityReference)
            return virhe;
        if (tapahtuma == QXmlStreamReader::StartElement) {
            const QString nimi = xml.name().toString();
            polku.append(nimi);
            if (polku.size() > 32)
                return virhe;
            if (nimi == "Finvoice") {
                if (loytyi || (polku.size() != 1 && polku.join('/') != "Envelope/Body/Finvoice") ||
                    xml.attributes().value("Version") != u"3.0")
                    return virhe;
                juuri = polku.size();
                loytyi = true;
            }
            if (juuri && polku.size() == juuri + 2 && nimi == "VatSpecificationDetails" &&
                polku.at(juuri) == "InvoiceDetails")
                ryhmat.append(Arvot{});
            if (juuri && nimi.endsWith("Amount") && xml.attributes().value("AmountCurrencyIdentifier") != u"EUR")
                return "Vain euromääräisiä laskuja tuetaan.";
            arvo.clear();
        } else if (tapahtuma == QXmlStreamReader::Characters) {
            arvo += xml.text();
        } else if (tapahtuma == QXmlStreamReader::EndElement) {
            if (juuri && polku.size() == juuri)
                juuri = 0;
            if (juuri && !arvo.trimmed().isEmpty()) {
                const QString avain = polku.mid(juuri).join('/');
                const QString nimi = polku.last();
                QString teksti = arvo.trimmed();
                if (nimi == "ArticleName" || nimi == "ArticleDescription" || nimi == "RowFreeText") {
                    if (lasku.kuvaukset.size() < 100)
                        lasku.kuvaukset.append(teksti.left(256));
                } else if (avain.startsWith("InvoiceDetails/VatSpecificationDetails/")) {
                    if (ryhmat.isEmpty() || ryhmat.last().contains(nimi))
                        return virhe;
                    ryhmat.last().insert(nimi, teksti);
                } else if (!avain.startsWith("InvoiceRow/")) {
                    if (nimi == "EpiAccountID" || nimi == "SellerAccountID" || nimi == "EpiRemittanceInfoIdentifier")
                        teksti = teksti.remove(QRegularExpression("\\s")).toUpper();
                    if (kentat.contains(avain) && kentat.value(avain) != teksti &&
                        (avain.startsWith("InvoiceDetails/") || avain.startsWith("EpiDetails/") ||
                         nimi == "SellerPartyIdentifier" || nimi == "SellerOrganisationTaxCode" ||
                         nimi == "SellerOrganisationName" || nimi == "SellerAccountID"))
                        return virhe;
                    kentat.insert(avain, teksti);
                }
            }
            arvo.clear();
            polku.removeLast();
        }
    }
    if (xml.hasError() || !loytyi)
        return virhe;
    return tarkista(kentat, ryhmat, lasku);
}
}
