# Kitsas architecture assessment

Reviewed public upstream [`artoh/kitupiikki@7ac5560`](https://github.com/artoh/kitupiikki/tree/7ac5560d3f177d3a9b243b96c31520b955c6beb9), whose `versio.h` reports 5.12 A. The local `EduWeb-Fi/kitsas` clone was subsequently verified to have the same commit on `master`. Paths below refer to that source tree.

## Application and storage

| Area | Verified upstream implementation |
| --- | --- |
| Desktop application | Native Qt Widgets and C++. `kitsas/main.cpp` starts the application, constructs `Kirjanpito` and opens `KitupiikkiIkkuna`. Feature directories cover invoicing, recording, ledgers, reporting, VAT, registers, archiving and settings. |
| Data access | `db/kirjanpito.cpp` owns the active `YhteysModel` and Qt network manager. `kpk()` returns a `KpKysely` for the active connection. `SQLiteModel` dispatches local requests through `SQLiteKysely` and `sqlite/routes/`. For example, `/kumppanit` resolves to local SQL when a file is open. |
| Accounting database | `sqlite/sqlitemodel.cpp` uses Qt SQL's `QSQLITE` driver. `sqlite/sqlitealustaja.cpp` initializes a new database using `sqlite/luo.sql`. `Asetus` holds organization settings. `Tosite` holds the voucher, status, dates, payment reference, partner and JSON data. `Vienti` holds debit and credit amounts in cents, account, VAT and allocation data. `Rivi` holds invoice rows and `Liite` holds attachment data and metadata. `Tositeloki` records voucher history. |
| Versions | `SQLiteModel::TIETOKANTAVERSIO` is 24. The open path reads `Asetus.KpVersio`, rejects newer formats and prompts before upgrading older files. The current code has explicit pre-22, pre-23 and pre-24 changes. `db/kirjanpito.cpp` also contains older resource-based update logic. Test every supported upgrade path against copies. |
| Reports and registers | `raportti/`, `alv/`, `rekisteri/` and the local SQL routes already implement the report, account, supplier and VAT mechanisms. The integration should prepare inputs to these workflows and leave accounting calculations in Kitsas. |
| Cloud access | `pilvi/pilvimodel.cpp` handles Kitsas sessions and service discovery. `pilvi/pilvikysely.cpp` adds the Kitsas bearer token to service requests. A local database can coexist with a logged-in Kitsas session, which is why an operation on a local file can still depend on a hosted service. |

## Sales and purchase invoice flows

- `model/lasku.*` represents invoice metadata including delivery and payment details. `model/tosite.*`, `TositeRivit`, `TositeVienti` and `LiitteetModel` represent the voucher, invoice lines, postings and attachments.
- `laskutus/laskudlg/kantalaskudialogi.cpp` exposes draft, save, and save-and-send states. `Tosite::tallennaLasku()` and `Tosite::tallenna()` persist the accounting record. `sqlite/routes/tositeroute.cpp` includes the SQL transaction for voucher writes. `MyyntilaskutRoute` and `OstolaskutRoute` supply ledger views.
- `laskutus/toimittaja/laskuntoimittaja.cpp` dispatches delivery through `AbstraktiToimittaja` implementations. This is the first sales integration seam to evaluate. Reuse `LaskunTulostaja::pdf()` for the PDF. Add an independent availability check tied to the opened database's settings and credentials.
- `FinvoiceHaku` shows how to build a purchase voucher from supplier and invoice data and add PDF/XML attachments. The existing `kierto/` main page requires workflow permissions that `SQLiteModel::oikeudet()` omits. The independent flow needs a local review entry point that can call the existing voucher code.

## What runs on the desktop

| Operation | Local code | Kitsas-hosted dependency |
| --- | --- | --- |
| Finvoice export | `FinvoiceToimittaja::finvoiceJson()` assembles seller, buyer, IBAN/BIC, invoice and row data. `laskuSaapuu()` saves the returned bytes as XML. | `paikallinenVerkkolasku()` posts the JSON to the discovered Finvoice service's `/create` endpoint. `toimita()` requires a Kitsas cloud session in both Finvoice modes. |
| Maventa send | `aloitaMaventa()` renders the invoice PDF. `liiteLiitetty()` gathers attachment references. `maventaToimitettu()` records the returned ID and sets the sent state. | Attachments go to Kitsas `/attachment`. `lahetaMaventa()` posts to Kitsas `/invoices/{business-id}`. The client provides Kitsas authentication and never constructs a direct Maventa invoice request. |
| Maventa setup | `MaventaDialog::accept()` collects credentials and account data. `VerkkolaskuMaaritys` hosts the wizard and settings. `MaaritysSivu` includes a subscription availability check. | Setup uses Kitsas `/maventa/{business-id}`. Independent credentials require a direct adapter and a separate credential form. Omit diagnostic payload logging from the new flow. |
| Maventa receipt and status | `FinvoiceHaku::jsonSaapuu()` and `kumppaniSaapuu()` apply parsed fields to a voucher. `kuvaSaapuu()` and `xmlSaapuu()` attach returned bytes and save as `Tosite::SAAPUNUT`. | `haeUudetKayttajanPyynnosta()` requires a Kitsas cloud session, polls Kitsas `/invoices` and `/status`, and requests normalized JSON, image and XML separately. The XML is archived as bytes. The code contains no general attachment enumeration in this path. |

No Finvoice serializer, Finvoice schema validator, local Finvoice importer, or direct operator transport was found in the reviewed client tree. The observed XML generation, normalization, routing, account binding and upstream status handling occur behind Kitsas service calls. The server implementations and their deployment configuration are absent from this repository. Reuse invoice data mapping, PDF rendering and voucher integration, with new Finvoice and operator code. [Upstream invoice delivery and import sources](https://github.com/artoh/kitupiikki/tree/7ac5560d3f177d3a9b243b96c31520b955c6beb9/kitsas/laskutus/toimittaja)

## Build and test inventory

QMake uses `kitsas/kitsas.pro`, `kitsas.pri`, `sources.pri` and `pdftuonti.pri`. The root `kitsasproject.pro` groups the application and Qt Test targets. See [BUILD.md](BUILD.md) for modules, native Windows dependencies, testing and packaging.

The focused Qt Test targets cover Finnish reference numbers, IBAN and other validation, currency arithmetic, invoice rows, multilingual values, Code 128 and invoice barcodes. `AlvLaskelmaTesti` and `testit/testit.pro` cover additional VAT and accounting/import areas and contain older build declarations. The PDF and statement test utilities have separate project files. `unittest/data/oy.kitsas` is a checked-in database fixture. No standalone Finvoice or operator test project was found.

## Offline file integration seams

The sales list in laskutus/laskulistawidget.cpp can load a saved Tosite by ID without calling LaskunToimittaja. Its delivery queue calls tallennaLasku(LAHETETAAN) and may mark the voucher sent. Keep file export separate. Read Lasku, TositeRivit and organization settings, including OvtTunnus and Operaattori. Reuse LaskunTulostaja::pdf for a later ZIP. Existing VerkkolaskuMaaritys invokes hosted account setup and its settings page is subscription-gated.

The attachment path in liite/liitteetmodel.cpp checks subscription and XML prefixes before delegating to hosted /tojson. Use a new local file reader before creating a purchase draft. The existing TositeRoute transaction links previously created attachments. Verify staging and rollback before implementing atomic import and persistent deduplication.

Historical upstream kitupiikki/laskutus/finvoice.cpp at a55b661d used QXmlStreamWriter for Finvoice 2.01 and libzip with 16-bit length casts. Reuse the XML approach with the official 3.0 ordering and modern Qt. Keep full-sized byte counts for ZIP support. Test the historical ordering, amount, date and empty tax-row problems listed in issue #1.
