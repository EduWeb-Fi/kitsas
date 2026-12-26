// SPDX-License-Identifier: GPL-3.0-or-later
#include "finvoice.h"
#include <QFile>

#ifdef Q_OS_WIN
#include <windows.h>
#include <msxml6.h>
#include <wrl/client.h>

namespace {
using Microsoft::WRL::ComPtr;

struct ComIstunto {
    HRESULT tila = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    ~ComIstunto() { if (SUCCEEDED(tila)) CoUninitialize(); }
};

bool lataa(IXMLDOMDocument2 *asiakirja, const QByteArray &xml)
{
    if (FAILED(asiakirja->put_async(VARIANT_FALSE)) ||
        FAILED(asiakirja->put_resolveExternals(VARIANT_FALSE)) ||
        FAILED(asiakirja->put_validateOnParse(VARIANT_FALSE)))
        return false;
    const QString teksti = QString::fromUtf8(xml);
    BSTR data = SysAllocStringLen(reinterpret_cast<const wchar_t *>(teksti.utf16()), UINT(teksti.size()));
    if (!data)
        return false;
    VARIANT_BOOL ok = VARIANT_FALSE;
    const HRESULT tila = asiakirja->loadXML(data, &ok);
    SysFreeString(data);
    return SUCCEEDED(tila) && ok == VARIANT_TRUE;
}
}
#endif

QString Finvoice::tarkistaSkeema(const QByteArray &xml)
{
#ifdef Q_OS_WIN
    const QString virhe = QStringLiteral("Finvoice 3.0 -skeeman tarkistus epäonnistui.");
    ComIstunto istunto;
    if (FAILED(istunto.tila) && istunto.tila != RPC_E_CHANGED_MODE)
        return virhe;

    QFile tiedosto(":/finvoice/Finvoice3.0.xsd");
    if (!tiedosto.open(QIODevice::ReadOnly))
        return virhe;

    ComPtr<IXMLDOMDocument2> skeema, lasku;
    ComPtr<IXMLDOMSchemaCollection2> kokoelma;
    if (FAILED(CoCreateInstance(__uuidof(DOMDocument60), nullptr, CLSCTX_INPROC_SERVER,
                                IID_PPV_ARGS(skeema.GetAddressOf()))) ||
        FAILED(CoCreateInstance(__uuidof(DOMDocument60), nullptr, CLSCTX_INPROC_SERVER,
                                IID_PPV_ARGS(lasku.GetAddressOf()))) ||
        FAILED(CoCreateInstance(__uuidof(XMLSchemaCache60), nullptr, CLSCTX_INPROC_SERVER,
                                IID_PPV_ARGS(kokoelma.GetAddressOf()))) ||
        !lataa(skeema.Get(), tiedosto.readAll()) || !lataa(lasku.Get(), xml))
        return virhe;

    VARIANT arvo;
    VariantInit(&arvo);
    arvo.vt = VT_DISPATCH;
    arvo.pdispVal = skeema.Get();
    BSTR nimiavaruus = SysAllocString(L"");
    const HRESULT lisatty = kokoelma->add(nimiavaruus, arvo);
    SysFreeString(nimiavaruus);
    arvo.pdispVal = kokoelma.Get();
    if (FAILED(lisatty) || FAILED(lasku->putref_schemas(arvo)))
        return virhe;

    ComPtr<IXMLDOMParseError> tulos;
    long koodi = -1;
    if (FAILED(lasku->validate(tulos.GetAddressOf())) || !tulos ||
        FAILED(tulos->get_errorCode(&koodi)))
        return virhe;
    if (koodi == 0)
        return {};
    BSTR syy = nullptr;
    tulos->get_reason(&syy);
    const QString kuvaus = QString::fromWCharArray(syy);
    SysFreeString(syy);
    return virhe + " " + kuvaus;
#else
    Q_UNUSED(xml)
    return QStringLiteral("Finvoice-skeeman tarkistus edellyttää Windowsia.");
#endif
}
