// SPDX-License-Identifier: GPL-3.0-or-later
#include "liite/inboxarkisto.h"
#include <QTemporaryDir>
#include <QtTest>

class InboxArkistoTest : public QObject
{
    Q_OBJECT
private slots:
    void nimet()
    {
        for (const QString &nimi : QStringList{"toimittaja.pdf", "OS- toimittaja.pdf",
                                               "OS-07 toimittaja.pdf", "OS-03 toimittaja.pdf",
                                               "OS-7 toimittaja.pdf"}) {
            QCOMPARE(InboxArkisto::arkistonimi(nimi, "OS", 7), QString("OS-07 toimittaja.pdf"));
        }
        QCOMPARE(InboxArkisto::arkistonimi("toimittaja lasku 12345.pdf", "OS", 7),
                 QString("OS-07 toimittaja lasku 12345.pdf"));
        QCOMPARE(InboxArkisto::arkistonimi("OS-07 toimittaja.pdf", "OS", 105),
                 QString("OS-105 toimittaja.pdf"));
        QCOMPARE(InboxArkisto::arkistonimi("OS-03 toimittaja.pdf", "A+", 1),
                 QString("A+-01 OS-03 toimittaja.pdf"));
        QCOMPARE(InboxArkisto::arkistonimi("A+-2 lasku.PDF", "A+", 99), QString("A+-99 lasku.PDF"));
        QCOMPARE(InboxArkisto::arkistonimi("OS-12345.pdf", "OS", 7), QString("OS-07 OS-12345.pdf"));
        QCOMPARE(InboxArkisto::arkistonimi("OS-07  lasku.pdf", "OS", 7), QString("OS-07  lasku.pdf"));
    }

    void siirto()
    {
        QTemporaryDir kansio;
        QVERIFY(kansio.isValid());
        QDir inbox(kansio.path());
        QVERIFY(inbox.mkdir("arkisto"));
        QDir arkisto(inbox.filePath("arkisto"));
        QFile vanha(arkisto.filePath("OS-07 lasku.1.pdf"));
        QVERIFY(vanha.open(QIODevice::WriteOnly));
        QCOMPARE(vanha.write("vanha"), 5);
        vanha.close();

        for (int i = 1; i <= 2; ++i) {
            const QString polku = inbox.filePath("lasku.1.pdf");
            QFile lahde(polku);
            QVERIFY(lahde.open(QIODevice::WriteOnly));
            const QByteArray data = QByteArray::number(i);
            QCOMPARE(lahde.write(data), data.size());
            lahde.close();
            QVERIFY(!InboxArkisto::siirra(lahde, arkisto, "OS", 0));
            QVERIFY(!InboxArkisto::siirra(lahde, QDir(inbox.filePath("puuttuu")), "OS", 7));
            QVERIFY(QFile::exists(polku));
            QVERIFY(InboxArkisto::siirra(lahde, arkisto, "OS", 7));
            QVERIFY(!QFile::exists(polku));
            QVERIFY(InboxArkisto::siirra(lahde, arkisto, "OS", 7));
            QFile tulos(arkisto.filePath(QString("OS-07 lasku.1_%1.pdf").arg(i)));
            QVERIFY(tulos.open(QIODevice::ReadOnly));
            QCOMPARE(tulos.readAll(), data);
        }
        QVERIFY(vanha.open(QIODevice::ReadOnly));
        QCOMPARE(vanha.readAll(), QByteArray("vanha"));
        QCOMPARE(arkisto.entryList(QDir::Files).size(), 3);
    }
};

QTEST_GUILESS_MAIN(InboxArkistoTest)
#include "tst_inboxarkisto.moc"
