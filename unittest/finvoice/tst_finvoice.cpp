// SPDX-License-Identifier: GPL-3.0-or-later
#include "finvoice/finvoice.h"
#include "kitsas.h"
#include "laskutus/viitenumero.h"
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>
#define MINIZ_NO_ZLIB_COMPATIBLE_NAMES
#include <miniz.h>

class FinvoiceTest : public QObject
{
    Q_OBJECT
    static Finvoice::Laskutiedot lasku()
    {
        Finvoice::Laskutiedot tiedot;
        tiedot.myyja = {"Ääni & Öljy Oy", "1234567-1", "FI12345671", "Testikatu 1",
                         "Helsinki", "00100", "FI", "003712345671", "003721291126"};
        tiedot.ostaja = {"Åbo Test", {}, {}, "Testikuja 2", "Turku", "20100", "FI",
                         "003712345678", "003723327487"};
        tiedot.numero = "1001";
        tiedot.paiva = QDate(2026, 1, 1);
        tiedot.erapaiva = QDate(2026, 1, 15);
        tiedot.iban = "FI8347824837000163";
        tiedot.bic = "HELSFIHH";
        tiedot.viite = "1232";
        tiedot.rivit.append({"Työ", "Käyttö & tuki", "kpl", "C62", 2.5, 40, 10,
                             Euro(1000), AlvKoodi::MYYNNIT_NETTO, 25.5, Euro(9000), Euro(11295)});
        tiedot.rivit.append({"Kirja", {}, "kpl", "C62", 1, 10, 0, Euro(),
                             AlvKoodi::MYYNNIT_NETTO, 14, Euro(1000), Euro(1140)});
        tiedot.summa = Euro(12435);
        return tiedot;
    }

private slots:
    void laskuXml()
    {
        const auto tulos = Finvoice::kirjoita(lasku());
        QVERIFY2(tulos.virhe.isEmpty(), qPrintable(tulos.virhe));
        QVERIFY(tulos.xml.contains(QString("Ääni &amp; Öljy Oy").toUtf8()));
        QVERIFY(tulos.xml.contains("124,35</InvoiceTotalVatIncludedAmount>"));
        QVERIFY(tulos.xml.contains("20260115</InvoiceDueDate>"));
        QCOMPARE(tulos.xml.count("<VatSpecificationDetails>"), 2);
        QVERIFY(tulos.xml.contains("25,5</RowVatRatePercent>"));
        QVERIFY(tulos.xml.contains("10,00</RowDiscountAmount>"));
        QVERIFY(!tulos.xml.contains("SOAP"));
    }

    void tiedostovienti()
    {
        QTemporaryDir kansio;
        QVERIFY(kansio.isValid());
        auto tiedot = lasku();
        tiedot.viite = ViiteNumero(tiedot.viite).rfviite().remove(' ');
        QCOMPARE(tiedot.viite, QString("RF111232"));
        const auto tulos = Finvoice::kirjoita(tiedot);
        QVERIFY2(tulos.virhe.isEmpty(), qPrintable(tulos.virhe));
        const QString polku = kansio.filePath("lasku-1001.xml");
        QVERIFY(Finvoice::tallennaXml(polku, tulos.xml).isEmpty());
        QFile tiedosto(polku);
        QVERIFY(tiedosto.open(QIODevice::ReadOnly));
        const auto xml = tiedosto.readAll();
        tiedosto.close();
        QCOMPARE(xml, tulos.xml);
        QVERIFY(Finvoice::tarkistaSkeema(xml).isEmpty());
        QVERIFY(xml.contains("IdentificationSchemeName=\"ISO\">" + tiedot.viite.toUtf8()));
        QVERIFY(xml.contains("20260101</InvoiceDate>"));
        QVERIFY(xml.contains("124,35</EpiInstructedAmount>"));
        QVERIFY(!Finvoice::tallennaXml(polku, {}).isEmpty());
        QVERIFY(!Finvoice::tallennaXml(kansio.filePath("puuttuu/lasku.xml"), xml).isEmpty());
        QVERIFY(tiedosto.open(QIODevice::ReadOnly));
        QCOMPARE(tiedosto.readAll(), xml);
    }

    void zipVienti()
    {
        QTemporaryDir kansio;
        QVERIFY(kansio.isValid());
        auto tiedot = lasku();
        tiedot.numero = "2026-1001";
        QCOMPARE(Finvoice::tiedostonimi("2026/1001"), QString("lasku-2026_1001"));
        const auto tulos = Finvoice::kirjoita(tiedot);
        QVERIFY2(tulos.virhe.isEmpty(), qPrintable(tulos.virhe));
        // Exercise full-sized byte counts with a synthetic PDF payload.
        const QByteArray pdf = QByteArray("%PDF-1.7\n") + QByteArray(80000, ' ') + "\n%%EOF\n";
        const QString polku = kansio.filePath("testi.zip");
        QVERIFY(Finvoice::tallennaZip(polku, tiedot.numero, tulos.xml, pdf).isEmpty());
        QFile tiedosto(polku);
        QVERIFY(tiedosto.open(QIODevice::ReadOnly));
        const QByteArray zip = tiedosto.readAll();
        tiedosto.close();
        mz_zip_archive paketti{};
        QVERIFY(mz_zip_reader_init_mem(&paketti, zip.constData(), zip.size(), 0));
        QCOMPARE(mz_zip_reader_get_num_files(&paketti), 2U);
        QVERIFY(mz_zip_validate_archive(&paketti, 0));
        const int xmlIndeksi = mz_zip_reader_locate_file(&paketti, "lasku-2026-1001.xml", nullptr, 0);
        const int pdfIndeksi = mz_zip_reader_locate_file(&paketti, "lasku-2026-1001.pdf", nullptr, 0);
        QVERIFY(xmlIndeksi >= 0 && pdfIndeksi >= 0);
        QByteArray xmlKopio(tulos.xml.size(), Qt::Uninitialized);
        QByteArray pdfKopio(pdf.size(), Qt::Uninitialized);
        QVERIFY(mz_zip_reader_extract_to_mem(&paketti, xmlIndeksi, xmlKopio.data(), xmlKopio.size(), 0));
        QVERIFY(mz_zip_reader_extract_to_mem(&paketti, pdfIndeksi, pdfKopio.data(), pdfKopio.size(), 0));
        QVERIFY(mz_zip_reader_end(&paketti));
        QCOMPARE(xmlKopio, tulos.xml);
        QCOMPARE(pdfKopio, pdf);
        QVERIFY(Finvoice::tarkistaSkeema(xmlKopio).isEmpty());

        QVERIFY(!Finvoice::tallennaZip(polku, tiedot.numero, tulos.xml, {}).isEmpty());
        QVERIFY(!Finvoice::tallennaZip(polku, tiedot.numero, {}, pdf).isEmpty());
        QVERIFY(!Finvoice::tallennaZip(kansio.filePath("puuttuu/testi.zip"), tiedot.numero, tulos.xml, pdf).isEmpty());
        QVERIFY(tiedosto.open(QIODevice::ReadOnly));
        QCOMPARE(tiedosto.readAll(), zip);
    }

    void veroryhmanPyoristys()
    {
        auto tiedot = lasku();
        const Finvoice::Rivi rivi{"Testi", {}, "kpl", "C62", 1, 0.01, 0, Euro(),
                                  AlvKoodi::MYYNNIT_NETTO, 25.5, Euro(1), Euro(1)};
        tiedot.rivit = {rivi, rivi};
        tiedot.summa = Euro(3);
        const auto tulos = Finvoice::kirjoita(tiedot);
        QVERIFY2(tulos.virhe.isEmpty(), qPrintable(tulos.virhe));
        QVERIFY(tulos.xml.contains("0,01</InvoiceTotalVatAmount>"));
        QVERIFY(tulos.xml.contains("0,01</RowVatAmount>"));
        QVERIFY(tulos.xml.contains("0,02</RowAmount>"));
        QCOMPARE(tiedot.rivit.last().brutto.cents(), 1LL);
        tiedot.bruttoperuste = true;
        tiedot.summa = Euro(2);
        const auto brutto = Finvoice::kirjoita(tiedot);
        QVERIFY2(brutto.virhe.isEmpty(), qPrintable(brutto.virhe));
        QVERIFY(brutto.xml.contains("0,00</InvoiceTotalVatAmount>"));
    }

    void hyvitys()
    {
        auto tiedot = lasku();
        tiedot.hyvitys = true;
        tiedot.alkuperainen = "999";
        tiedot.alkuperainenPaiva = QDate(2025, 12, 15);
        tiedot.rivit.removeLast();
        auto &rivi = tiedot.rivit.first();
        rivi.maara = -2.5;
        rivi.alennus = Euro(-1000);
        rivi.netto = Euro(-9000);
        rivi.brutto = tiedot.summa = Euro(-11295);
        const auto tulos = Finvoice::kirjoita(tiedot);
        QVERIFY2(tulos.virhe.isEmpty(), qPrintable(tulos.virhe));
        QVERIFY(tulos.xml.contains("INV02</InvoiceTypeCode>"));
        QVERIFY(tulos.xml.contains("999</OriginalInvoiceNumber>"));
        QVERIFY(tulos.xml.contains("-112,95</EpiInstructedAmount>"));
    }

    void virheellisetTiedot()
    {
        auto tiedot = lasku();
        tiedot.myyja.valittaja.clear();
        QCOMPARE(Finvoice::kirjoita(tiedot).virhe, QString("Myyjän tiedoista puuttuu: välittäjätunnus."));
        tiedot = lasku();
        tiedot.myyja.ytunnus.clear();
        tiedot.myyja.katu.clear();
        tiedot.myyja.postinumero.clear();
        tiedot.myyja.kaupunki.clear();
        QCOMPARE(Finvoice::kirjoita(tiedot).virhe,
                 QString("Myyjän tiedoista puuttuu: Y-tunnus, katuosoite, postinumero, postitoimipaikka."));
        tiedot = lasku();
        tiedot.ostaja.osoite.clear();
        QCOMPARE(Finvoice::kirjoita(tiedot).virhe, QString("Ostajan tiedoista puuttuu: verkkolaskuosoite."));
        tiedot = lasku();
        tiedot.summa += Euro(1);
        QVERIFY(Finvoice::kirjoita(tiedot).xml.isEmpty());
        tiedot = lasku();
        tiedot.rivit.first().alvKoodi = AlvKoodi::MYYNNIT_MARGINAALI;
        QVERIFY(Finvoice::kirjoita(tiedot).xml.isEmpty());
        tiedot = lasku();
        tiedot.viite = "1234";
        QVERIFY(Finvoice::kirjoita(tiedot).xml.isEmpty());
        QVERIFY(!Finvoice::tarkistaSkeema("<Finvoice Version=\"3.0\"/>").isEmpty());
    }
};

QTEST_GUILESS_MAIN(FinvoiceTest)
#include "tst_finvoice.moc"
