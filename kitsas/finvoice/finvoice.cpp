// SPDX-License-Identifier: GPL-3.0-or-later
// XML approach based on Arto Hyvättinen's Kitupiikki Finvoice writer (2018).
#include "finvoice.h"
#include "kitsas.h"
#include "validator/ibanvalidator.h"
#include "validator/viitevalidator.h"
#include "validator/ytunnusvalidator.h"
#include <QDateTime>
#include <QMap>
#include <QRegularExpression>
#include <QXmlStreamWriter>
#include <cmath>
#include <utility>

namespace Finvoice {
namespace {
QString desimaali(double arvo, int tarkkuus)
{
    QString teksti = QString::number(arvo, 'f', tarkkuus);
    while (teksti.endsWith('0') && !teksti.endsWith(".00") && !teksti.endsWith(".0"))
        teksti.chop(1);
    return teksti.replace('.', ',');
}

void raha(QXmlStreamWriter &xml, const QString &nimi, Euro summa)
{
    xml.writeStartElement(nimi);
    xml.writeAttribute("AmountCurrencyIdentifier", "EUR");
    xml.writeCharacters(summa.toString().replace('.', ','));
    xml.writeEndElement();
}

void paiva(QXmlStreamWriter &xml, const QString &nimi, QDate pvm)
{
    xml.writeStartElement(nimi);
    xml.writeAttribute("Format", "CCYYMMDD");
    xml.writeCharacters(pvm.toString("yyyyMMdd"));
    xml.writeEndElement();
}

void tunnus(QXmlStreamWriter &xml, const QString &nimi, const QString &laji, const QString &arvo)
{
    xml.writeStartElement(nimi);
    xml.writeAttribute("IdentificationSchemeName", laji);
    xml.writeCharacters(arvo);
    xml.writeEndElement();
}

void osapuoli(QXmlStreamWriter &xml, const QString &etuliite, const Osapuoli &tiedot)
{
    xml.writeStartElement(etuliite + "PartyDetails");
    if (!tiedot.ytunnus.isEmpty())
        xml.writeTextElement(etuliite + "PartyIdentifier", tiedot.ytunnus);
    xml.writeTextElement(etuliite + "OrganisationName", tiedot.nimi);
    if (!tiedot.alvtunnus.isEmpty())
        xml.writeTextElement(etuliite + "OrganisationTaxCode", tiedot.alvtunnus);
    xml.writeStartElement(etuliite + "PostalAddressDetails");
    xml.writeTextElement(etuliite + "StreetName", tiedot.katu);
    xml.writeTextElement(etuliite + "TownName", tiedot.kaupunki);
    xml.writeTextElement(etuliite + "PostCodeIdentifier", tiedot.postinumero);
    xml.writeTextElement("CountryCode", tiedot.maa);
    xml.writeEndElement();
    xml.writeEndElement();
}

QString tarkistaOsapuoli(const Osapuoli &osapuoli, bool myyja)
{
    QStringList puuttuvat;
    if (osapuoli.nimi.trimmed().isEmpty()) puuttuvat << "nimi";
    if (myyja && osapuoli.ytunnus.trimmed().isEmpty()) puuttuvat << "Y-tunnus";
    if (osapuoli.katu.trimmed().isEmpty()) puuttuvat << "katuosoite";
    if (osapuoli.postinumero.trimmed().isEmpty()) puuttuvat << "postinumero";
    if (osapuoli.kaupunki.trimmed().isEmpty()) puuttuvat << "postitoimipaikka";
    if (osapuoli.osoite.trimmed().isEmpty()) puuttuvat << "verkkolaskuosoite";
    if (osapuoli.valittaja.trimmed().isEmpty()) puuttuvat << "välittäjätunnus";
    const QString nimi = myyja ? "Myyjän" : "Ostajan";
    if (!puuttuvat.isEmpty())
        return nimi + " tiedoista puuttuu: " + puuttuvat.join(", ") + ".";
    if (osapuoli.maa != "FI")
        return nimi + " maakoodin on oltava FI.";
    if (!osapuoli.ytunnus.isEmpty() && !YTunnusValidator::kelpaako(osapuoli.ytunnus))
        return nimi + " Y-tunnus on virheellinen.";
    if (!osapuoli.alvtunnus.isEmpty() &&
        (!osapuoli.alvtunnus.startsWith("FI") || !YTunnusValidator::kelpaako(osapuoli.alvtunnus, true)
         || (!osapuoli.ytunnus.isEmpty() && osapuoli.alvtunnus != "FI" + QString(osapuoli.ytunnus).remove('-'))))
        return nimi + " ALV-tunnus on virheellinen tai ei vastaa Y-tunnusta.";
    return {};
}

QString verokoodi(const Rivi &rivi)
{
    if (rivi.alvKoodi == AlvKoodi::ALV0 && rivi.alvProsentti == 0)
        return "Z";
    if ((rivi.alvKoodi == AlvKoodi::MYYNNIT_NETTO || rivi.alvKoodi == AlvKoodi::MYYNNIT_BRUTTO)
        && rivi.alvProsentti > 0 && rivi.alvProsentti <= 100)
        return "S";
    return {};
}

struct Veroryhma {
    Euro netto, vero;
};

void kirjoitaRivi(QXmlStreamWriter &xml, const Rivi &rivi)
{
    xml.writeStartElement("InvoiceRow");
    xml.writeTextElement("ArticleName", rivi.nimike);
    if (!rivi.kuvaus.isEmpty())
        xml.writeTextElement("ArticleDescription", rivi.kuvaus);
    xml.writeStartElement("InvoicedQuantity");
    if (!rivi.yksikko.isEmpty())
        xml.writeAttribute("QuantityUnitCode", rivi.yksikko);
    if (!rivi.unKoodi.isEmpty())
        xml.writeAttribute("QuantityUnitCodeUN", rivi.unKoodi);
    xml.writeCharacters(desimaali(rivi.maara, 5));
    xml.writeEndElement();
    xml.writeStartElement("UnitPriceAmount");
    xml.writeAttribute("AmountCurrencyIdentifier", "EUR");
    xml.writeCharacters(desimaali(rivi.yksikkohinta, 5));
    xml.writeEndElement();
    if (rivi.alennusProsentti > 0)
        xml.writeTextElement("RowDiscountPercent", desimaali(rivi.alennusProsentti, 3));
    if (rivi.alennus.cents())
        raha(xml, "RowDiscountAmount", rivi.alennus);
    xml.writeTextElement("RowVatRatePercent", desimaali(rivi.alvProsentti, 3));
    xml.writeTextElement("RowVatCode", verokoodi(rivi));
    raha(xml, "RowVatAmount", rivi.brutto - rivi.netto);
    raha(xml, "RowVatExcludedAmount", rivi.netto);
    raha(xml, "RowAmount", rivi.brutto);
    xml.writeEndElement();
}
}

Tulos kirjoita(const Laskutiedot &lasku)
{
    const auto &myyja = lasku.myyja;
    const auto &ostaja = lasku.ostaja;
    const QString myyjanVirhe = tarkistaOsapuoli(myyja, true);
    if (!myyjanVirhe.isEmpty())
        return {{}, myyjanVirhe};
    const QString ostajanVirhe = tarkistaOsapuoli(ostaja, false);
    if (!ostajanVirhe.isEmpty())
        return {{}, ostajanVirhe};
    if (lasku.numero.trimmed().isEmpty() || !lasku.paiva.isValid() || !lasku.erapaiva.isValid()
        || lasku.rivit.isEmpty() || (lasku.hyvitys && lasku.alkuperainen.isEmpty()))
        return {{}, "Tarkista laskun numero, päivämäärät, rivit ja hyvityksen alkuperäinen lasku."};
    if (lasku.iban.isEmpty())
        return {{}, "Laskun IBAN puuttuu. Lisää pankkitilin IBAN kohdassa Tililuettelo ja valitse "
                    "yksi tilinumero kohdassa Laskutus → Tulosta laskuille → Tilinumerot."};
    if (!IbanValidator::kelpaako(lasku.iban))
        return {{}, "Tarkista laskun IBAN."};
    if (!QRegularExpression("^[A-Z]{6}[A-Z0-9]{2}([A-Z0-9]{3})?$").match(lasku.bic).hasMatch())
        return {{}, "Pankin BIC puuttuu tai on virheellinen. Tarkista BIC pankkitilin tiedoista kohdassa Tililuettelo."};
    if (!ViiteValidator::kelpaako(lasku.viite))
        return {{}, "Tarkista laskun viitenumero."};

    QMap<double, Veroryhma> ryhmat;
    Euro netto, vero;
    auto rivit = lasku.rivit;
    for (auto &rivi : rivit) {
        if (verokoodi(rivi).isEmpty() || (rivi.alvProsentti > 0 && myyja.alvtunnus.isEmpty()))
            return {{}, "Laskun ALV-käsittelyä ei tueta tai myyjän ALV-tunnus puuttuu."};
        if (rivi.nimike.trimmed().isEmpty())
            return {{}, "Laskuriviltä puuttuu nimike. Täytä Nimike-kenttä laskun rivillä."};
        if ((rivi.yksikko.isEmpty() && rivi.unKoodi.isEmpty())
            || !std::isfinite(rivi.maara) || !std::isfinite(rivi.yksikkohinta)
            || !std::isfinite(rivi.alennusProsentti) || rivi.maara == 0 || rivi.yksikkohinta < 0
            || rivi.alennusProsentti < 0 || rivi.alennusProsentti > 100)
            return {{}, "Tarkista laskurivin yksikkö, määrä, hinta ja alennus."};
        const Euro rivivero = rivi.brutto - rivi.netto;
        const double nettoEnnenPyoristysta = rivi.maara * rivi.yksikkohinta;
        const Euro odotettuNetto = rivi.alennusProsentti > 0
            ? Euro::fromDouble(nettoEnnenPyoristysta * (100.0 - rivi.alennusProsentti) / 100.0)
            : Euro::fromDouble(nettoEnnenPyoristysta) - rivi.alennus;
        const Euro odotettuVero = rivi.netto * (rivi.alvProsentti / 100.0);
        const int sallittuEro = lasku.bruttoperuste && rivi.alvProsentti > 0 ? 1 : 0;
        if (rivi.netto != odotettuNetto || qAbs((rivivero - odotettuVero).cents()) > sallittuEro)
            return {{}, "Laskurivin summa tai vero ei täsmää."};
        auto &ryhma = ryhmat[rivi.alvProsentti];
        ryhma.netto += rivi.netto;
        // Allocate each rate's rounding difference to the row where it arises.
        if (lasku.bruttoperuste) {
            ryhma.vero += rivivero;
        } else {
            const Euro ryhmanVero = ryhma.netto * (rivi.alvProsentti / 100.0);
            rivi.brutto = rivi.netto + (ryhmanVero - ryhma.vero);
            ryhma.vero = ryhmanVero;
        }
        netto += rivi.netto;
    }
    for (const auto &ryhma : std::as_const(ryhmat))
        vero += ryhma.vero;
    if (netto + vero != lasku.summa || (lasku.hyvitys ? lasku.summa.cents() > 0 : lasku.summa.cents() <= 0))
        return {{}, "Laskun loppusumma ei täsmää riveihin tai laskun tyyppiin."};

    QByteArray data;
    QXmlStreamWriter xml(&data);
    xml.setAutoFormatting(true);
    xml.writeStartDocument();
    xml.writeStartElement("Finvoice");
    xml.writeAttribute("Version", "3.0");
    xml.writeNamespace("http://www.w3.org/2001/XMLSchema-instance", "xsi");
    xml.writeAttribute("xsi:noNamespaceSchemaLocation", "Finvoice3.0.xsd");
    xml.writeStartElement("MessageTransmissionDetails");
    xml.writeStartElement("MessageSenderDetails");
    xml.writeTextElement("FromIdentifier", myyja.osoite);
    xml.writeTextElement("FromIntermediator", myyja.valittaja);
    xml.writeEndElement();
    xml.writeStartElement("MessageReceiverDetails");
    xml.writeTextElement("ToIdentifier", ostaja.osoite);
    xml.writeTextElement("ToIntermediator", ostaja.valittaja);
    xml.writeEndElement();
    xml.writeStartElement("MessageDetails");
    xml.writeTextElement("MessageIdentifier", myyja.ytunnus + "-" + lasku.numero);
    xml.writeTextElement("MessageTimeStamp", QDateTime::currentDateTimeUtc().toString(Qt::ISODate));
    xml.writeEndElement();
    xml.writeEndElement();

    osapuoli(xml, "Seller", myyja);
    xml.writeStartElement("SellerInformationDetails");
    xml.writeStartElement("SellerAccountDetails");
    tunnus(xml, "SellerAccountID", "IBAN", lasku.iban);
    tunnus(xml, "SellerBic", "BIC", lasku.bic);
    xml.writeEndElement();
    xml.writeEndElement();
    osapuoli(xml, "Buyer", ostaja);

    xml.writeStartElement("InvoiceDetails");
    xml.writeTextElement("InvoiceTypeCode", lasku.hyvitys ? "INV02" : "INV01");
    xml.writeTextElement("InvoiceTypeCodeUN", lasku.hyvitys ? "381" : "380");
    xml.writeTextElement("InvoiceTypeText", lasku.hyvitys ? "Hyvityslasku" : "Lasku");
    xml.writeTextElement("OriginCode", "Original");
    xml.writeTextElement("InvoiceNumber", lasku.numero);
    paiva(xml, "InvoiceDate", lasku.paiva);
    if (lasku.hyvitys) {
        xml.writeTextElement("OriginalInvoiceNumber", lasku.alkuperainen);
        if (lasku.alkuperainenPaiva.isValid())
            paiva(xml, "OriginalInvoiceDate", lasku.alkuperainenPaiva);
    }
    if (!lasku.tilausnumero.isEmpty())
        xml.writeTextElement("OrderIdentifier", lasku.tilausnumero);
    if (!lasku.asiakasViite.isEmpty())
        xml.writeTextElement("BuyerReferenceIdentifier", lasku.asiakasViite);
    raha(xml, "RowsTotalVatExcludedAmount", netto);
    raha(xml, "InvoiceTotalVatExcludedAmount", netto);
    raha(xml, "InvoiceTotalVatAmount", vero);
    raha(xml, "InvoiceTotalVatIncludedAmount", lasku.summa);
    for (auto it = ryhmat.cbegin(); it != ryhmat.cend(); ++it) {
        xml.writeStartElement("VatSpecificationDetails");
        raha(xml, "VatBaseAmount", it.value().netto);
        xml.writeTextElement("VatRatePercent", desimaali(it.key(), 3));
        xml.writeTextElement("VatCode", it.key() == 0 ? "Z" : "S");
        raha(xml, "VatRateAmount", it.value().vero);
        xml.writeEndElement();
    }
    xml.writeStartElement("PaymentTermsDetails");
    paiva(xml, "InvoiceDueDate", lasku.erapaiva);
    xml.writeEndElement();
    xml.writeEndElement();

    for (const auto &rivi : std::as_const(rivit))
        kirjoitaRivi(xml, rivi);
    xml.writeStartElement("EpiDetails");
    xml.writeStartElement("EpiIdentificationDetails");
    paiva(xml, "EpiDate", lasku.paiva);
    xml.writeTextElement("EpiReference", lasku.numero);
    xml.writeEndElement();
    xml.writeStartElement("EpiPartyDetails");
    xml.writeStartElement("EpiBfiPartyDetails");
    tunnus(xml, "EpiBfiIdentifier", "BIC", lasku.bic);
    xml.writeEndElement();
    xml.writeStartElement("EpiBeneficiaryPartyDetails");
    xml.writeTextElement("EpiNameAddressDetails", myyja.nimi);
    tunnus(xml, "EpiAccountID", "IBAN", lasku.iban);
    xml.writeEndElement();
    xml.writeEndElement();
    xml.writeStartElement("EpiPaymentInstructionDetails");
    tunnus(xml, "EpiRemittanceInfoIdentifier", lasku.viite.startsWith("RF") ? "ISO" : "SPY", lasku.viite);
    raha(xml, "EpiInstructedAmount", lasku.summa);
    xml.writeStartElement("EpiCharge");
    xml.writeAttribute("ChargeOption", "SLEV");
    xml.writeEndElement();
    paiva(xml, "EpiDateOptionDate", lasku.erapaiva);
    xml.writeEndElement();
    xml.writeEndElement();
    xml.writeEndElement();
    xml.writeEndDocument();

    if (xml.hasError())
        return {{}, "Finvoice XML:n kirjoitus epäonnistui."};
    const QString virhe = tarkistaSkeema(data);
    return virhe.isEmpty() ? Tulos{data, {}} : Tulos{{}, virhe};
}
}
