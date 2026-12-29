/*
   Copyright (C) 2019 Arto Hyvättinen

   This program is free software: you can redistribute it and/or modify
   it under the terms of the GNU General Public License as published by
   the Free Software Foundation, either version 3 of the License, or
   (at your option) any later version.

   This program is distributed in the hope that it will be useful,
   but WITHOUT ANY WARRANTY; without even the implied warranty of
   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
   GNU General Public License for more details.

   You should have received a copy of the GNU General Public License
   along with this program. If not, see <http://www.gnu.org/licenses/>.
*/
#include "laskulistawidget.h"
#include "ui_laskulistawidget.h"

#include "model/laskutaulumodel.h"

#include "toimittaja/laskuntoimittaja.h"

#include "db/kirjanpito.h"
#include "lisaikkuna.h"
#include "naytin/naytinikkuna.h"
#include "laskudlg/uusimaksumuistutusdialogi.h"

#include "raportti/raportinkirjoittaja.h"
#include "naytin/naytinikkuna.h"
#include "db/yhteysmodel.h"

#include "laskuproxymodel.h"
#include "laskudlg/laskudialogitehdas.h"
#include "laskudlg/kantalaskudialogi.h"
#include "model/lasku.h"

#include "alv/alvilmoitustenmodel.h"

#include <QDebug>
#include <QMessageBox>
#ifdef Q_OS_WIN
#include "finvoice/vienti.h"
#include "finvoice/tuonti.h"
#include <QDragEnterEvent>
#include <QFileDialog>
#include <QFile>
#include <QFileInfo>
#include <QMimeData>
#include <QUrl>
#include <functional>
#include <utility>
#include "sqlite/sqlitemodel.h"
#include <QMenu>

namespace {
class Tuontipainike : public QPushButton
{
public:
    Tuontipainike(const QString &teksti, QWidget *widget, std::function<void(const QStringList &)> tuo)
        : QPushButton(teksti, widget), tuo_(std::move(tuo)) {}

private:
    std::function<void(const QStringList &)> tuo_;

protected:
    void dragEnterEvent(QDragEnterEvent *event) override
    {
        if (event->mimeData()->hasUrls())
            event->acceptProposedAction();
    }

    void dropEvent(QDropEvent *event) override
    {
        QStringList polut;
        for (const auto &url : event->mimeData()->urls()) {
            if (!url.isLocalFile())
                return;
            polut.append(url.toLocalFile());
        }
        event->setDropAction(Qt::CopyAction);
        event->accept();
        tuo_(polut);
    }
};
}
#endif

LaskulistaWidget::LaskulistaWidget(QWidget *parent) :
    QWidget(parent),
    ui(new Ui::LaskulistaWidget),
    laskut_(new LaskuTauluModel(this)),
    proxy_(new LaskuProxyModel(this))

{
    ui->setupUi(this);
#ifdef Q_OS_WIN
    finvoiceVienti_ = new QPushButton(tr("Vie Finvoice"), this);
    finvoiceTuonti_ = new Tuontipainike(tr("Tuo verkkolasku"), this,
                                       [this](const QStringList &polut) { tuoVerkkolaskut(polut); });
    finvoiceTuonti_->setAcceptDrops(true);
    finvoiceTuonti_->setToolTip(tr("Valitse tai pudota tähän Finvoice XML- tai Apix ZIP -tiedostoja"));
    ui->horizontalLayout->addWidget(finvoiceTuonti_);
    connect(finvoiceTuonti_, &QPushButton::clicked, this, [this] {
        tuoVerkkolaskut(QFileDialog::getOpenFileNames(this, tr("Tuo verkkolasku"), {},
                                                       tr("Verkkolaskut (*.xml *.zip)")));
    });
    ui->horizontalLayout->addWidget(finvoiceVienti_);
    auto *valikko = new QMenu(finvoiceVienti_);
    finvoiceVienti_->setMenu(valikko);
    const auto vie = [this](Finvoice::Muoto muoto) {
        const auto rivi = ui->view->selectionModel()->selectedRows().value(0);
        Finvoice::vieLasku(this, rivi.data(LaskuTauluModel::TositeIdRooli).toInt(), muoto);
    };
    valikko->addAction(tr("Vie Finvoice (XML)"), this, [vie] { vie(Finvoice::Muoto::Xml); });
    valikko->addAction(tr("Vie Finvoice ja laskukuva (ZIP)"), this, [vie] {
        vie(Finvoice::Muoto::Zip);
    });
    valikko->addSeparator();
    valikko->addAction(tr("Lähettäjän verkkolaskutiedot…"), this, [this] {
        Finvoice::muokkaaLahettajaa(this);
    });
#endif

    ui->tabs->addTab(QIcon(":/pic/kaytossa.png"),tr("&Kirjanpidossa"));
    ui->tabs->addTab(QIcon(":/pic/keltainen.png"),tr("&Avoimet"));
    ui->tabs->addTab(QIcon(":/pic/punainen.png"),tr("&Erääntyneet"));
    ui->tabs->setCurrentIndex(1);   // Oletuksena avoimet

    proxy_->setSourceModel( laskut_ );
    ui->view->setModel( proxy_ );

    connect( ui->viiteEdit, &QLineEdit::textEdited,
             proxy_, &LaskuProxyModel::suodataNumerolla);

    connect( ui->alkupvm, &KpDateEdit::dateChanged, this, &LaskulistaWidget::paivita);
    connect( ui->loppupvm, &KpDateEdit::dateChanged, this, &LaskulistaWidget::paivita);
    connect( ui->tabs, &QTabBar::currentChanged, this, &LaskulistaWidget::paivita);

    nayta( MYYNTI );

    connect( kp(), &Kirjanpito::tietokantaVaihtui, this, &LaskulistaWidget::alusta );

    connect( ui->naytaNappi, &QPushButton::clicked, this, &LaskulistaWidget::naytaLasku);
    connect( ui->kopioiNappi, &QPushButton::clicked, this, &LaskulistaWidget::kopioi);
    connect( ui->lahetaNappi, &QPushButton::clicked, this, &LaskulistaWidget::laheta);

    connect( ui->uusiNappi, &QPushButton::clicked, this, [this] {this->uusilasku(false);});
    connect( ui->ryhmalaskuNappi, &QPushButton::clicked, this, [this] {this->uusilasku(true);});

    connect( ui->muokkaaNappi, &QPushButton::clicked, this, &LaskulistaWidget::muokkaa);    
    connect( ui->poistaNappi, &QPushButton::clicked, this, &LaskulistaWidget::poista);

    connect( ui->hyvitysNappi, &QPushButton::clicked, this, &LaskulistaWidget::hyvita);
    connect( ui->muistutusNappi, &QPushButton::clicked, this, &LaskulistaWidget::muistuta);

    connect( ui->view, &QTableView::doubleClicked, this, &LaskulistaWidget::muokkaa);

    connect( ui->view->selectionModel(), &QItemSelectionModel::selectionChanged, this, &LaskulistaWidget::paivitaNapit);
    connect( ui->view->selectionModel(), &QItemSelectionModel::currentRowChanged, this, &LaskulistaWidget::paivitaNapit);
    connect( ui->view, &QTableView::clicked, this, &LaskulistaWidget::paivitaNapit);
    connect( ui->vainlaskuNappi, &QPushButton::toggled, proxy_, &LaskuProxyModel::suodataLaskut);

    connect( ui->tulostaButton, &QPushButton::clicked, this, &LaskulistaWidget::raportti);

    connect( laskut_, &QAbstractTableModel::modelReset, this, [this] { ui->view->resizeColumnToContents(LaskuTauluModel::ASIAKASTOIMITTAJA); } );

    ui->muistutusNappi->hide();
}

LaskulistaWidget::~LaskulistaWidget()
{
    delete ui;
}

void LaskulistaWidget::nayta(int paalehti)
{
    paalehti_ = paalehti;
    proxy_->nollaaSuodatus();

    if( paalehti == MYYNTI || paalehti == ASIAKAS) {
        if( ui->tabs->count() < 5) {
            ui->tabs->insertTab(LUONNOKSET,QIcon(":/pic/harmaa.png"),tr("Luonnokset"));
            ui->tabs->insertTab(LAHETETTAVAT,QIcon(":/pic/email.png"),tr("Lähetettävät"));
            ui->tabs->setTabText(KAIKKI, tr("Kirjanpidossa"));
            ui->vainlaskuNappi->setVisible(true);
            ui->lahetaNappi->setVisible(true);
            ui->kopioiNappi->setVisible(true);
        }
    } else {
        if( ui->tabs->count() == 5) {
            ui->tabs->setTabText(KAIKKI, tr("Kaikki"));
            ui->tabs->removeTab(LAHETETTAVAT);
            ui->tabs->removeTab(LUONNOKSET);
            ui->vainlaskuNappi->setVisible(false);
            ui->lahetaNappi->setVisible(false);
            ui->kopioiNappi->setVisible(false);
        }
    }

    if(paalehti == HUONEISTO) {
        proxy_->suodataViiteTyypilla(ViiteNumero::HUONEISTO);
    } else if( paalehti == VAKIOVIITE) {
        proxy_->suodataViiteTyypilla(ViiteNumero::VAKIOVIITE);
    }

    paivita();
}

void LaskulistaWidget::alalehti(int alalehti)
{
    ui->tabs->setCurrentIndex(alalehti);
    paivita();
}

void LaskulistaWidget::paivita()
{
    int laji = ui->tabs->count() == 5 ? ui->tabs->currentIndex() : ui->tabs->currentIndex() + 2;

//    ui->view->setColumnHidden( LaskuTauluModel::NUMERO,  laji < KAIKKI);
    ui->view->setColumnHidden( LaskuTauluModel::MAKSAMATTA, laji < KAIKKI);
    ui->view->setColumnHidden( LaskuTauluModel::LAHETYSTAPA, laji >= KAIKKI );

    laskut_->paivita( paalehti_ == OSTO || paalehti_  == TOIMITTAJA,
                      laji, ui->alkupvm->date(), ui->loppupvm->date() );

    paivitaNapit();
}

void LaskulistaWidget::suodataAsiakas(const QString &nimi, int asiakas)
{
    if(asiakas) {
        proxy_->suodataKumppani(asiakas);
    } else {
        proxy_->suodataTekstilla(nimi);
        asiakas_ = 0;
    }
}

void LaskulistaWidget::suodataViite(const QString &viite)
{
    proxy_->suodataViittella(viite);
}

void LaskulistaWidget::paivitaNapit()
{
    QModelIndex index = ui->view->selectionModel()->selectedRows().value(0);
    bool validi = index.isValid() && kp()->yhteysModel();

    int tyyppi = index.data(LaskuTauluModel::TyyppiRooli).toInt();
    int laskutustapa = index.data(LaskuTauluModel::LaskutustapaRooli).toInt();
    const int maksutapa = index.data(LaskuTauluModel::MaksutapaRooli).toInt();
    int tila = index.data(LaskuTauluModel::TilaRooli).toInt();
#ifdef Q_OS_WIN
    finvoiceVienti_->setVisible(kp()->yhteysModel() == kp()->sqlite() && (paalehti_ == MYYNTI || paalehti_ == ASIAKAS));
    finvoiceTuonti_->setVisible(paalehti_ == OSTO && kp()->sqlite() && kp()->yhteysModel() == kp()->sqlite()
                               && kp()->yhteysModel()->onkoOikeutta(YhteysModel::TOSITE_LUONNOS));
    const bool voiVieda = validi && ui->view->selectionModel()->selectedRows().size() == 1
        && tila >= Tosite::VALMISLASKU
        && (tyyppi == TositeTyyppi::MYYNTILASKU || tyyppi == TositeTyyppi::HYVITYSLASKU);
    const auto toiminnot = finvoiceVienti_->menu()->actions();
    toiminnot.at(0)->setEnabled(voiVieda);
    toiminnot.at(1)->setEnabled(voiVieda);
#endif

    QDate pvm = index.data(LaskuTauluModel::LaskuPvmRooli).toDate();
    bool lukittu = ( pvm <= kp()->tilitpaatetty()) || kp()->alvIlmoitukset()->onkoIlmoitettu(pvm);

    ui->lahetaNappi->setEnabled( index.isValid()
                                 && tyyppi >= TositeTyyppi::MYYNTILASKU && tyyppi <= TositeTyyppi::MAKSUMUISTUTUS &&
                                 kp()->yhteysModel() && kp()->yhteysModel()->onkoOikeutta(YhteysModel::LASKU_LAHETTAMINEN) &&
                                 pvm > kp()->tilitpaatetty()
                                );
    ui->kopioiNappi->setEnabled( index.isValid() && tyyppi == TositeTyyppi::MYYNTILASKU && kp()->yhteysModel() && kp()->yhteysModel()->onkoOikeutta(YhteysModel::LASKU_LAATIMINEN));

    ui->hyvitysNappi->setVisible( validi
                               && tyyppi == TositeTyyppi::MYYNTILASKU
                               && tila >= Tosite::KIRJANPIDOSSA
                               && maksutapa != Lasku::Maksutapa::ENNAKKOLASKU
                               && kp()->yhteysModel()->onkoOikeutta(YhteysModel::LASKU_LAATIMINEN) );

    ui->naytaNappi->setEnabled( index.isValid() && kp()->yhteysModel() && kp()->yhteysModel()->onkoOikeutta(YhteysModel::LASKU_SELAUS));
    ui->muokkaaNappi->setEnabled( index.isValid() && !lukittu &&
                                  (laskutustapa != Lasku::TUOTULASKU ||
                                   tyyppi == TositeTyyppi::MYYNTILASKU));
    ui->muistutusNappi->setVisible( index.isValid() && (tyyppi == TositeTyyppi::MYYNTILASKU
                                                        || ( tyyppi == TositeTyyppi::MAKSUMUISTUTUS &&
                                                             laskutustapa != Lasku::TUOTULASKU))
                                    && index.data(LaskuTauluModel::EraPvmRooli).toDate() < kp()->paivamaara()
                                    && index.data(LaskuTauluModel::AvoinnaRooli).toDouble() > 1e-5
                                    && tila >= Tosite::KIRJANPIDOSSA
                                    && kp()->yhteysModel() && kp()->yhteysModel()->onkoOikeutta(YhteysModel::LASKU_LAATIMINEN));
    ui->ryhmalaskuNappi->setVisible(paalehti_ == MYYNTI || paalehti_ == ASIAKAS);

    ui->uusiNappi->setEnabled( kp()->yhteysModel() && kp()->yhteysModel()->onkoOikeutta(YhteysModel::LASKU_LAATIMINEN));
    ui->ryhmalaskuNappi->setEnabled( kp()->yhteysModel() && kp()->yhteysModel()->onkoOikeutta(YhteysModel::LASKU_LAATIMINEN));

    if( paalehti_ == OSTO || (paalehti_ == MYYNTI && ui->tabs->currentIndex() >= LAHETETTAVAT) ) {
        if( !validi || !kp()->yhteysModel()) {
            ui->poistaNappi->setEnabled(false);
        } else if( tila < Tosite::Tila::KIRJANPIDOSSA) {
            ui->poistaNappi->setEnabled( kp()->yhteysModel()->onkoOikeutta(YhteysModel::LASKU_LAATIMINEN));
        } else {
            const QString summa = index.data(LaskuTauluModel::SummaRooli).toString();
            const QString avoinna = index.data(LaskuTauluModel::AvoinnaRooli).toString();
            ui->poistaNappi->setEnabled( kp()->yhteysModel()->onkoOikeutta(YhteysModel::LASKU_LAHETTAMINEN) &&
                                        !lukittu &&
                                        summa == avoinna );
        }
    } else
        // Luonnoksen voi aina poistaa
        ui->poistaNappi->setEnabled( validi && kp()->yhteysModel() && kp()->yhteysModel()->onkoOikeutta(YhteysModel::LASKU_LAATIMINEN));
}

void LaskulistaWidget::laheta()
{
    QModelIndexList lista = ui->view->selectionModel()->selectedRows();
    QList<int> idLista;
    for( const auto& item :  qAsConst( lista )) {
        idLista.append(item.data(LaskuTauluModel::TositeIdRooli).toInt());
    }
    LaskunToimittaja::toimita(idLista);
}

void LaskulistaWidget::alusta()
{
    ui->alkupvm->setDate(kp()->tilikaudet()->kirjanpitoAlkaa());
    ui->loppupvm->setDate(kp()->tilikaudet()->kirjanpitoLoppuu());
}

void LaskulistaWidget::uusilasku(bool ryhmalasku)
{
    if( kp()->tilitpaatetty() == kp()->tilikaudet()->kirjanpitoLoppuu() ) {
        QMessageBox::critical(this, tr("Laskua ei voi luoda"), tr("Kirjanpidossa ei ole avoinna olevaa tilikautta"));
        return;
    }

    if( paalehti_ == MYYNTI || paalehti_ == ASIAKAS ||
        paalehti_ >= VAKIOVIITE) {
        KantaLaskuDialogi *dlg = ryhmalasku ?
                    LaskuDialogiTehdas::ryhmalasku() :
                    LaskuDialogiTehdas::myyntilasku(asiakas_);
        connect( dlg, &KantaLaskuDialogi::tallennettuValmiina, [this] { this->ui->tabs->setCurrentIndex(LAHETETTAVAT); });
    } else {
        LisaIkkuna *lisa = new LisaIkkuna(this);
        lisa->kirjaa(-1, TositeTyyppi::MENO);
    }
}

void LaskulistaWidget::poistaSeuraava()
{
    if( poistolista_.isEmpty()) {
        paivita();
    } else {
        int tositeId = poistolista_.dequeue();

        KpKysely *kysely = kpk(QString("/tositteet/%1").arg(tositeId), KpKysely::DELETE );
        connect( kysely, &KpKysely::vastaus, this, &LaskulistaWidget::poistaSeuraava );
        kysely->kysy();
    }
}

#ifdef Q_OS_WIN
void LaskulistaWidget::tuoVerkkolaskut(const QStringList &polut)
{
    if (polut.isEmpty() || !kp()->sqlite() || kp()->yhteysModel() != kp()->sqlite() ||
        !kp()->yhteysModel()->onkoOikeutta(YhteysModel::TOSITE_LUONNOS))
        return;
    const auto db = kp()->sqlite()->tietokanta();
    const auto uid = kp()->asetukset()->uid();
    const auto polku = kp()->sqlite()->tiedostopolku();
    QStringList raportti;
    int ensimmainen = 0;
    for (const auto &nimi : polut) {
        QFile tiedosto(nimi);
        const QFileInfo tieto(tiedosto);
        QString viesti;
        Finvoice::Ostolasku lasku;
        if (nimi.startsWith("//") || nimi.startsWith("\\\\") || !tieto.isFile() ||
            tieto.isSymLink() || !tiedosto.open(QIODevice::ReadOnly)) {
            viesti = tr("Tiedostoa ei voi lukea.");
        } else {
            const auto data = tiedosto.read(32 * 1024 * 1024 + 1);
            viesti = tiedosto.error() == QFile::NoError ? Finvoice::lueOstolasku(tieto.fileName(), data, lasku)
                                                        : tr("Tiedoston lukeminen epäonnistui.");
        }
        if (viesti.isEmpty()) {
            const int meno = kp()->asetukset()->luku(AsetusModel::OletusMenotili);
            const int velka = kp()->asetukset()->luku("Ostovelkatili", 2960);
            const auto tulos = Finvoice::tallennaLuonnos(db, lasku, {
                kp()->tilit()->tiliNumerolla(meno).numero(),
                kp()->tilit()->tiliNumerolla(velka).numero(),
                kp()->onkoAlvVelvollinen(lasku.paiva)
            });
            viesti = tulos.virhe;
            if (tulos.tosite) {
                if (!ensimmainen)
                    ensimmainen = tulos.tosite;
                viesti = tr("Luonnos %1 tallennettu.").arg(tulos.tosite);
                if (!tulos.huomiot.isEmpty())
                    viesti += "\n" + tulos.huomiot.join("\n");
            }
        }
        raportti.append(tieto.fileName() + "\n" + viesti);
    }
    if (ensimmainen)
        emit kp()->kirjanpitoaMuokattu();

    QMessageBox ilmoitus(QMessageBox::Information, tr("Tuo verkkolasku"), {}, QMessageBox::Ok, this);
    ilmoitus.setTextFormat(Qt::PlainText);
    ilmoitus.setText(tr("Tarkista luonnokset ennen kirjaamista. Löydät ne Selaa-näkymän Luonnokset-välilehdeltä."));
    ilmoitus.setDetailedText(raportti.join("\n\n"));
    if (raportti.size() == 1)
        ilmoitus.setText(raportti.first());
    ilmoitus.exec();
    if (ensimmainen && kp()->sqlite() && kp()->yhteysModel() == kp()->sqlite() &&
        kp()->asetukset()->uid() == uid && kp()->sqlite()->tiedostopolku() == polku)
        (new LisaIkkuna(this))->naytaTosite(ensimmainen);
}
#endif

void LaskulistaWidget::muokkaa()
{
    // Hakee laskun tiedot ja näyttää dialogin
    int tositeId = ui->view->selectionModel()->selectedRows().value(0).data(LaskuTauluModel::TositeIdRooli).toInt();
    int tyyppi = ui->view->currentIndex().data(LaskuTauluModel::TyyppiRooli).toInt();

    if( tyyppi >= TositeTyyppi::MYYNTILASKU && tyyppi <= TositeTyyppi::MAKSUMUISTUTUS) {
        LaskuDialogiTehdas::naytaLasku(tositeId);
    } else {
        LisaIkkuna *lisa = new LisaIkkuna(this);
        lisa->naytaTosite(tositeId);
    }
}

void LaskulistaWidget::kopioi()
{
    int tositeId = ui->view->selectionModel()->selectedRows().value(0).data(LaskuTauluModel::TositeIdRooli).toInt();
    if( tositeId ) {
        LaskuDialogiTehdas::kopioi(tositeId);
    }
}

void LaskulistaWidget::hyvita()
{   
    int tositeId = ui->view->selectionModel()->selectedRows().value(0).data(LaskuTauluModel::TositeIdRooli).toInt();
    if( tositeId ) {
        LaskuDialogiTehdas::hyvityslasku(tositeId);
    }
}

void LaskulistaWidget::muistuta()
{
    if( kp()->onkoMaksuperusteinenAlv(kp()->paivamaara())) {
        QMessageBox::critical(this, tr("Maksuperusteinen arvonlisävero"),
                              tr("Kitsaalla ei voi laatia maksumuistutuksia, kun maksuperusteinen arvonlisävero on käytössä."));
        return;
    }

    QVariantList muistutettavat;
    for(const auto& item : ui->view->selectionModel()->selectedRows()) {
        muistutettavat.append( item.data(LaskuTauluModel::MapRooli) );
    }
    UusiMaksumuistutusDialogi* dlg = new UusiMaksumuistutusDialogi(muistutettavat, this);
    dlg->kaynnista();
    QTimer::singleShot(5000, this, &LaskulistaWidget::paivita);
}

void LaskulistaWidget::poista()
{

    const int lkm = ui->view->selectionModel()->selectedRows().count();

    if( lkm == 1) {
        QModelIndex index = ui->view->selectionModel()->selectedRows().value(0);
        int tositeId = index.data(LaskuTauluModel::TositeIdRooli).toInt();
        if( tositeId ) {
            QString viitenumero = index.data(LaskuTauluModel::ViiteRooli).toString();
            QString asiakas = index.data(LaskuTauluModel::AsiakasToimittajaNimiRooli).toString();
            if( QMessageBox::question(this, tr("Laskun poistaminen"),
                                      tr("Haluatko todella poistaa laskun%1%2?")
                                      .arg( viitenumero.isEmpty() ? "" : tr(" viitenumerolla %1").arg(viitenumero)  )
                                      .arg( asiakas.isEmpty() ? "" : tr(" asiakkaalle %1").arg(asiakas) ) )
                    == QMessageBox::Yes) {
                poistolista_.enqueue(tositeId);
                poistaSeuraava();
            }
       }
    } else if( lkm > 1) {
        if( QMessageBox::question(this, tr("Laskujen poistaminen"),
                                  tr("Haluatko todellakin poistaa %1 laskua?").arg(lkm))
            == QMessageBox::Yes ) {

            for(const auto& index : ui->view->selectionModel()->selectedRows()) {
                poistolista_.append( index.data(LaskuTauluModel::TositeIdRooli).toInt() );
            }
            poistaSeuraava();
        }
    }
}

void LaskulistaWidget::naytaLasku()
{
    int tositeId = ui->view->selectionModel()->selectedRows().value(0).data(LaskuTauluModel::TositeIdRooli).toInt();
    int tyyppi = ui->view->currentIndex().data(LaskuTauluModel::TyyppiRooli).toInt();
    if( tyyppi >= TositeTyyppi::MYYNTILASKU && tyyppi <= TositeTyyppi::MAKSUMUISTUTUS && tositeId) {
        NaytinIkkuna::naytaLasku(tositeId);
    } else if( tositeId) {
        LisaIkkuna *lisa = new LisaIkkuna(this);
        lisa->naytaTosite(tositeId);
    }
}

void LaskulistaWidget::raportti()
{
    QAbstractItemModel *model = ui->view->model();
    RaportinKirjoittaja rk;

    if( paalehti_ == MYYNTI || paalehti_ == ASIAKAS)
        rk.asetaOtsikko(tr("Myyntilaskut"));
    else if( paalehti_ == OSTO || paalehti_ == TOIMITTAJA)
        rk.asetaOtsikko(tr("Ostolaskut"));

    for(int i=2; i<model->columnCount(); i++)
        rk.lisaaEurosarake();
    rk.lisaaVenyvaSarake();

    RaporttiRivi otsikko;
    for(int i=0; i<model->columnCount(); i++) {
        if( i == LaskuTauluModel::LAHETYSTAPA) continue;
        otsikko.lisaa( model->headerData(i, Qt::Horizontal).toString());
    }
    rk.lisaaOtsake(otsikko);

    for(int i=0; i<model->rowCount();i++) {
        RaporttiRivi rivi;
        for(int j=0; j<model->columnCount(); j++) {
            if( j == LaskuTauluModel::LAHETYSTAPA) continue;
            QString teksti = model->index(i,j).data().toString();
            if(QDate::fromString(teksti,Qt::ISODate).isValid())
                rivi.lisaa(QDate::fromString(teksti, Qt::ISODate));
            else
                rivi.lisaa(teksti,1, teksti.contains("€"));
        }
        rk.lisaaRivi(rivi);
    }

    NaytinIkkuna::naytaRaportti(rk);
}

