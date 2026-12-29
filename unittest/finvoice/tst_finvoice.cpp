// SPDX-License-Identifier: GPL-3.0-or-later
#include "finvoice/finvoice.h"
#include "finvoice/tuonti.h"
#include <QSqlQuery>
#include <QJsonDocument>
#include <QJsonObject>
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
    void ostolaskuXml()
    {
        const auto xml = Finvoice::kirjoita(lasku()).xml;
        Finvoice::Ostolasku osto;
        QVERIFY(Finvoice::lueOstolasku("lasku.xml", xml, osto).isEmpty());
        QCOMPARE(osto.myyja, lasku().myyja.nimi);
        QCOMPARE(osto.tunnus, QString("FI12345671"));
        QCOMPARE(osto.iban, lasku().iban);
        QCOMPARE(osto.viite, lasku().viite);
        QCOMPARE(osto.paiva, lasku().paiva);
        QCOMPARE(osto.erapaiva, lasku().erapaiva);
        QCOMPARE(osto.summa, 12435);
        QCOMPARE(osto.verot.size(), 2);
        QCOMPARE(osto.liitteet.first().data, xml);
        auto nolla = lasku();
        auto &rivi = nolla.rivit.last();
        rivi.alvKoodi = AlvKoodi::ALV0;
        rivi.alvProsentti = 0;
        rivi.brutto = rivi.netto;
        nolla.summa = Euro(12295);
        const auto nollaXml = Finvoice::kirjoita(nolla).xml;
        QVERIFY(Finvoice::lueOstolasku("lasku.xml", nollaXml, osto).isEmpty());
        QCOMPARE(osto.verot.first().koodi, QString("Z"));
        QCOMPARE(osto.verot.first().netto, 1000);
        const auto sisalto = xml.mid(xml.indexOf("<Finvoice"));
        const QByteArray soap = "<s:Envelope xmlns:s='http://schemas.xmlsoap.org/soap/envelope/'>"
                                "<s:Body>" + sisalto + "</s:Body></s:Envelope>";
        QVERIFY(Finvoice::lueOstolasku("lasku.xml", soap, osto).isEmpty());
        const QByteArray vanha = "<?xml version='1.0' encoding='ISO-8859-15'?>" +
                                QString::fromUtf8(sisalto).toLatin1();
        QVERIFY(Finvoice::lueOstolasku("lasku.xml", vanha, osto).isEmpty());
        QCOMPARE(osto.myyja, lasku().myyja.nimi);
        for (const auto &virhe : {xml + xml, xml.chopped(10),
                                  QByteArray("<!DOCTYPE Finvoice [<!ENTITY x SYSTEM 'file:///test'>]>") + sisalto,
                                  QByteArray(xml).replace("124,35", "125,35"),
                                  QByteArray(xml).replace("EUR", "USD")}) {
            QVERIFY(!Finvoice::lueOstolasku("lasku.xml", virhe, osto).isEmpty());
            QVERIFY(osto.liitteet.isEmpty());
        }
    }

    void ostolaskuZip()
    {
        const auto xml = Finvoice::kirjoita(lasku()).xml;
        const QByteArray pdf = "%PDF-1.4\n%%EOF";
        QTemporaryDir kansio;
        const auto nimi = kansio.filePath("lasku.zip");
        QVERIFY(Finvoice::tallennaZip(nimi, "1001", xml, pdf).isEmpty());
        QFile tiedosto(nimi);
        QVERIFY(tiedosto.open(QIODevice::ReadOnly));
        const auto data = tiedosto.readAll();
        Finvoice::Ostolasku osto;
        QVERIFY(Finvoice::lueOstolasku(nimi, data, osto).isEmpty());
        QCOMPARE(osto.liitteet.size(), 2);
        QCOMPARE(osto.liitteet.first().data, xml);
        QCOMPARE(osto.liitteet.last().data, pdf);
        for (const auto &virhe : {data.chopped(12), QByteArray(data).replace("lasku-", "../abc"),
                                  QByteArray(data).replace(".pdf", ".xml"),
                                  QByteArray(data).replace(".pdf", ".exe")})
            QVERIFY(!Finvoice::lueOstolasku(nimi, virhe, osto).isEmpty());
    }

    void luonnosTuonti()
    {
        QTemporaryDir kansio;
        auto db = QSqlDatabase::addDatabase("QSQLITE", "tuonti");
        db.setDatabaseName(kansio.filePath("testi.sqlite"));
        QVERIFY(db.open());
        QSqlQuery q(db);
        QVERIFY(q.exec("PRAGMA foreign_keys=ON"));
        QFile skeema(":/sqlite/luo.sql");
        QVERIFY(skeema.open(QIODevice::ReadOnly));
        for (const auto &sql : QString::fromUtf8(skeema.readAll()).split(';')) {
            if (!sql.trimmed().isEmpty())
                QVERIFY2(q.exec(sql), qPrintable(sql));
        }
        QVERIFY(q.exec("INSERT INTO Tili(numero,tyyppi) VALUES(2960,'B'),(4000,'D'),(4100,'D')"));
        QVERIFY(q.exec("INSERT INTO Kumppani(nimi,alvtunnus,json) VALUES('Testi','FI12345671','{\"menotili\":4100}')"));
        const auto xml = Finvoice::kirjoita(lasku()).xml;
        Finvoice::Ostolasku osto;
        QVERIFY(Finvoice::lueOstolasku("lasku.xml", xml, osto).isEmpty());
        const Finvoice::Kirjausasetukset asetukset{4000, 2960, true};
        osto.liitteet.append(Finvoice::LiiteTiedosto{"lasku.pdf", "%PDF-1.4\n%%EOF"});
        QVERIFY(q.exec("CREATE TRIGGER virhe BEFORE INSERT ON Liite WHEN NEW.nimi='lasku.pdf' "
                       "BEGIN SELECT RAISE(ABORT,'testi'); END"));
        QVERIFY(!Finvoice::tallennaLuonnos(db, osto, asetukset).tosite);
        QVERIFY(q.exec("SELECT count(*) FROM Tosite") && q.next());
        QCOMPARE(q.value(0).toInt(), 0);
        q.finish();
        QVERIFY(q.exec("DROP TRIGGER virhe"));
        const auto tulos = Finvoice::tallennaLuonnos(db, osto, asetukset);
        QVERIFY2(tulos.tosite, qPrintable(tulos.virhe));
        QVERIFY(!tulos.huomiot.isEmpty());
        QVERIFY(q.exec("SELECT tila,viite,json FROM Tosite") && q.next());
        QCOMPARE(q.value(0).toInt(), 50);
        QCOMPARE(q.value(1).toString(), osto.viite);
        const auto tiedot = QJsonDocument::fromJson(q.value(2).toByteArray()).toVariant().toMap();
        const auto laskutiedot = tiedot.value("lasku").toMap();
        QCOMPARE(laskutiedot.value("numero").toString(), osto.numero);
        QCOMPARE(laskutiedot.value("iban").toString(), osto.iban);
        const auto huomiot = tiedot.value("ewFinvoice").toMap().value("huomiot").toStringList();
        QCOMPARE(huomiot, tulos.huomiot);
        QVERIFY(huomiot.join("\n").contains(osto.iban));
        QVERIFY(q.exec("SELECT count(*),sum(debetsnt),sum(kreditsnt),max(tili) FROM Vienti") && q.next());
        QCOMPARE(q.value(0).toInt(), 3);
        QCOMPARE(q.value(1).toInt(), 12435);
        QCOMPARE(q.value(2).toInt(), 12435);
        QCOMPARE(q.value(3).toInt(), 4100);
        QVERIFY(q.exec("SELECT data FROM Liite ORDER BY id") && q.next());
        QCOMPARE(q.value(0).toByteArray(), xml);
        QVERIFY(q.next());
        QCOMPARE(q.value(0).toByteArray(), osto.liitteet.last().data);
        q.finish();
        db.close();
        QVERIFY(db.open());
        q = QSqlQuery(db);
        osto.liitteet.removeLast();
        QVERIFY(!Finvoice::tallennaLuonnos(db, osto, asetukset).tosite);
        QVERIFY(Finvoice::lueOstolasku("lasku.xml", xml + "\n", osto).isEmpty());
        QVERIFY(Finvoice::tallennaLuonnos(db, osto, asetukset).virhe.contains("versio"));
        QVERIFY(q.exec("SELECT count(*) FROM Tosite") && q.next());
        QCOMPARE(q.value(0).toInt(), 1);
        q.finish();
        db.close();
    }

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
        Finvoice::Ostolasku osto;
        QVERIFY(Finvoice::lueOstolasku("hyvitys.xml", tulos.xml, osto).isEmpty());
        QVERIFY(osto.hyvitys);
        QCOMPARE(osto.summa, -11295);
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
        tiedot.iban.clear();
        tiedot.bic.clear();
        QVERIFY(Finvoice::kirjoita(tiedot).virhe.contains("Tilinumerot"));
        tiedot = lasku();
        tiedot.bic.clear();
        QVERIFY(Finvoice::kirjoita(tiedot).virhe.contains("BIC"));
        tiedot = lasku();
        tiedot.viite = "1234";
        QVERIFY(Finvoice::kirjoita(tiedot).virhe.contains("viitenumero"));
        tiedot = lasku();
        tiedot.rivit.first().nimike.clear();
        QVERIFY(Finvoice::kirjoita(tiedot).virhe.contains("Nimike"));
        tiedot.rivit.first().nimike = "Palvelu";
        QVERIFY(Finvoice::kirjoita(tiedot).virhe.isEmpty());
        QVERIFY(!Finvoice::tarkistaSkeema("<Finvoice Version=\"3.0\"/>").isEmpty());
    }
};

QTEST_GUILESS_MAIN(FinvoiceTest)
#include "tst_finvoice.moc"
