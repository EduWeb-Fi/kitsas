#include "liite.h"


#include "db/kirjanpito.h"
#include "liitecache.h"
#include "inboxarkisto.h"

#include "liitteetmodel.h"
#include "sqlite/sqlitemodel.h"
#include <QCryptographicHash>
#include <QDir>
#include <QVariantMap>
#include <QMessageBox>
#include <QSettings>

/*
Liite::Liite() :
    cache_{new CacheLiite()}
{

}
*/

Liite::Liite(LiitteetModel *model, const QVariantMap &map) :
    model_(model)
{
    liiteId_ = map.value("id").toInt();
    nimi_ = map.value("nimi").toString();
    rooli_ = map.value("roolinimi").toString();
    tyyppi_ = map.value("tyyppi").toString();
    cache_ = kp()->liiteCache()->liite(liiteId_);
    cache_->lukitse();
}

Liite::Liite(LiitteetModel *model, const QByteArray &ba, const QString &polku, const QString& rooli) :
    model_(model)
{
    QFileInfo info(polku);
    tila_ = TALLENNETTAVA;

    liiteId_ = 0;
    nimi_ = info.fileName();
    polku_ = polku;
    rooli_ = rooli;    
    tyyppi_ = KpKysely::tiedostotyyppi(ba);
    cache_ = new CacheLiite();
    cache_->lukitse();
    cache_->setData(ba);

}

/*
Liite::Liite(const Liite &liite)
{
    liiteId_ = liite.liiteId_;
    nimi_ = liite.nimi_;
    rooli_ = liite.rooli_;
    tyyppi_ = liite.tyyppi_;
    tila_ = liite.tila_;
    cache_ = liite.cache_;
    cache_->lukitse();
}
*/

Liite::~Liite()
{
    cache_->vapauta();
    if( !liiteId_)
        delete cache_;
}

bool Liite::kaytettavissa() const
{
    return cache_->kaytettavissa();
}

Liite::LiiteTila Liite::tila() const
{
    if( tila_ == HAETAAN && kaytettavissa()) {
        return HAETTU;
    } else {
        return tila_;
    }
}

QPixmap Liite::thumb() const
{
    return cache_->thumb();
}

QByteArray *Liite::dataPtr() const
{
    return cache_->dataPtr();
}

void Liite::liita(bool ocr)
{
    vaihdaTila(LIITETAAN);
    KpKysely* liitekysely = kpk("/liitteet", KpKysely::POST);

    if(ocr)
        liitekysely->lisaaAttribuutti("ocr", "json");

    connect( liitekysely, &KpKysely::lisaysVastaus, this, &Liite::liitetty);
    connect( liitekysely, &KpKysely::virhe, this, &Liite::tallennusVirhe);

    QMap<QString,QString> meta;
    meta.insert("Filename", nimi());
    meta.insert("Content-type", tyyppi());
    liitekysely->lahetaTiedosto( *dataPtr(), meta);
}

void Liite::tallenna(int tositeId)
{
    KpKysely* liitekysely = rooli().isEmpty() ?
                kpk(QString("/liitteet/%1").arg(tositeId), KpKysely::POST) :
                kpk(QString("/liitteet/%1/%2").arg(tositeId).arg(rooli()), KpKysely::PUT);

    connect( liitekysely, &KpKysely::vastaus, this, &Liite::tallennettu);
    connect( liitekysely, &KpKysely::virhe, this, &Liite::tallennusVirhe);

    QMap<QString,QString> meta;
    meta.insert("Filename", nimi());
    meta.insert("Content-type", tyyppi());
    liitekysely->lahetaTiedosto( *dataPtr(), meta);

}

void Liite::poista()
{
    if( !liiteId_) return;

    if (qobject_cast<SQLiteModel*>(kp()->yhteysModel()))
        kp()->settings()->remove(kp()->asetukset()->uid() + "/KirjattavienLahteet/" + QString::number(liiteId_));

    KpKysely* poisto = kpk( QString("/liitteet/%1").arg( liiteId_ ), KpKysely::DELETE);
    poisto->kysy();

    kp()->liiteCache()->poistaPoistettu(liiteId_);
    liiteId_ = 0;

}

namespace {
QString inboxAvain(int id, const QString &sha)
{
    return kp()->asetukset()->uid() + "/KirjattavienLahteet/" + QString::number(id) + "/" + sha;
}
}

void Liite::asetaLahdetiedosto(const QByteArray &sisalto)
{
    if (!qobject_cast<SQLiteModel*>(kp()->yhteysModel()) || polku_.isEmpty())
        return;
    const QString inbox = kp()->settings()->value(kp()->asetukset()->uid() + "/KirjattavienKansio").toString();
    const QFileInfo info(polku_);
    if (inbox.isEmpty() || info.absoluteDir() != QDir(inbox) || !info.isFile() || info.isSymLink())
        return;
    polku_ = info.absoluteFilePath();
    lahdetiiviste_ = QCryptographicHash::hash(sisalto, QCryptographicHash::Sha256);
}

void Liite::arkistoiInboxista(const QVariantList &liitteet, const QString &sarja, int tunniste)
{
    if (tunniste <= 0 || !qobject_cast<SQLiteModel*>(kp()->yhteysModel()))
        return;
    QSettings *asetukset = kp()->settings();
    const QString uid = kp()->asetukset()->uid();
    const QString inbox = asetukset->value(uid + "/KirjattavienKansio").toString();
    if (inbox.isEmpty())
        return;
    const bool siirto = asetukset->value(uid + "/KirjattavienSiirto").toBool();
    const QString kansio = asetukset->value(uid + "/KirjattavienSiirtoKansio").toString();
    if (siirto && (kansio.isEmpty() || !QDir(kansio).exists()))
        return;

    for (const QVariant &liite : liitteet) {
        const QVariantMap tiedot = liite.toMap();
        const QString sha = tiedot.value("sha").toString();
        if (sha.isEmpty())
            continue;
        const QString avain = inboxAvain(tiedot.value("id").toInt(), sha);
        const QVariantMap lahde = asetukset->value(avain).toMap();
        if (lahde.isEmpty())
            continue;
        const QFileInfo info(lahde.value("polku").toString());
        if (info.absoluteDir() != QDir(inbox))
            continue;
        if (!info.exists()) {
            asetukset->remove(avain);
            continue;
        }
        QFile tiedosto(info.absoluteFilePath());
        QCryptographicHash tiiviste(QCryptographicHash::Sha256);
        if (info.isSymLink() || !tiedosto.open(QIODevice::ReadOnly) || !tiiviste.addData(&tiedosto)
                || tiiviste.result() != lahde.value("tiiviste").toByteArray())
            continue;
        tiedosto.close();

        if (!siirto) {
            if (tiedosto.remove())
                asetukset->remove(avain);
            continue;
        }
        if (InboxArkisto::siirra(tiedosto, QDir(kansio), sarja, tunniste))
            asetukset->remove(avain);
    }
}

void Liite::liitetty(const QVariant &reply, int lisattyId)
{
    liiteId_ = lisattyId;
    // Säilytä odottava siirto paikallisesti myös luonnoksen sulkemisen yli.
    if (!lahdetiiviste_.isEmpty() && liiteId_ > 0) {
        const QByteArray sha = QCryptographicHash::hash(*dataPtr(), QCryptographicHash::Sha256).toHex();
        const QVariantMap lahde{{"polku", polku_}, {"tiiviste", lahdetiiviste_}};
        kp()->settings()->setValue(inboxAvain(liiteId_, QString::fromLatin1(sha)), lahde);
    }
    vaihdaTila(LIITETTY);

    kp()->liiteCache()->lisaaTallennettu(liiteId_, cache_);

    QVariantMap map = reply.toMap();
    if(!map.isEmpty())
        model_->ocr(map);
}

void Liite::tallennettu(const QVariant *data)
{
    QVariantMap map = data->toMap();

    liiteId_ = map.value("liiteId").toInt();
    vaihdaTila(TALLENNETTU);

    kp()->liiteCache()->lisaaTallennettu(liiteId_, cache_);
}



void Liite::tallennusVirhe(int virhe, const QString selitys)
{
    if (tila_ == TALLENNETTAVA)
        emit model_->liitteenTallennusEpaonnistui(virhe);
    QMessageBox::critical(nullptr, tr("Liitteen tallentaminen epäonnistui"),
                                   tr("Liitteen tallentamisessa tapahtui virhe %1 : %2")
                          .arg(virhe).arg(selitys));
}

void Liite::vaihdaTila(LiiteTila uusiTila)
{
    tila_ = uusiTila;
    model_->liitteenTilaVaihtui(uusiTila);
}



