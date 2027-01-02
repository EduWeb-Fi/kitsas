# Local Finvoice files on Windows 11

When preparing disposable test databases, give each organisation a distinct name and database UID. Prepopulate the seller's Finnish business ID, VAT status, postal address, bank account with IBAN and BIC, and the single invoice account selection. Use synthetic data and verify the saved settings before testing.

Check the account names in the selected chart before setting the supplier's expense account. In the `oy.kitsas` sample, use **4000 Ostot** for ordinary purchases or **4010 Ostot 2** to test a supplier override of the 4000 default. Account 4100 covers taxes and fees on imports from Åland.

## Purchase import

In a local database, open the purchase list and select **Tuo verkkolasku**. Choose one or more files or drop them onto the button. Each successful file creates a separate **Meno** draft. The first draft opens for editing. Find the others in **Selaa → Luonnokset**. The purchase ledger lists posted entries.

Review the supplier, IBAN, reference, due date, expense account, VAT and dimensions before posting. Import uses the invoice date for the voucher date and the configured purchase payable account. It suggests the matched supplier's expense account or the database default. A missing expense account requires manual selection. Import leaves supplier records untouched. The XML and available attachments are stored as original bytes in the voucher.

The reader accepts Finvoice 3.0 in EUR with a validated Finnish business identifier, invoice number, invoice and due dates, and reconciled VAT groups. It supports INV01 and negative INV02, standard and zero-rated VAT, UTF-8 and ISO-8859-15. Unsupported tax treatments, inconsistent payment details and amounts that require different rounding are rejected. ZIP files must contain one XML and may include PDF, PNG, JPEG and text attachments with simple filenames. Limits are 32 entries, 32 MiB per file and per expanded package, and 4 MiB per XML.

The first successful import creates the local `EwFinvoiceTuonti` table in the same transaction as the voucher, entries, log and attachments. The XML SHA-256 identifies repeat downloads. The supplier identifier, invoice number and invoice type identify a changed revision. Both checks apply within the current database. The importer leaves existing vouchers in place.

### Windows acceptance checks

1. Use a disposable test database with an expense account and purchase payable account. In **Selaa → Luonnokset**, select a date range covering both invoice dates. Import an Apix XML and a different invoice's ZIP together. Review the file results and close the first draft with **Peru**. Return to **Selaa → Luonnokset** and check that both drafts appear without clicking the calendar. Open both drafts and check the payment fields, attachments and balanced totals. Confirm the purchase ledger has no new posted entries.
2. Change the account or project and save the draft. Close and reopen the database. Check the edits, then import the corresponding XML and ZIP again. Verify that neither creates another draft. Repeat with a second test database to check isolation.
3. Check a credit, a mixed-rate invoice and a changed supplier IBAN. Reopen the draft and compare **Laskun IBAN** with the XML. Check that the warning appears below the invoice IBAN and that the supplier record still has the original IBAN. Test malformed XML and a ZIP with two XML files. Confirm that each failed file leaves no draft or attachments.

## Sales export

The local sales list offers two export formats for one saved sales invoice or credit note. Both preserve the voucher's delivery status. The ZIP contains exactly one UTF-8 Finvoice 3.0 XML file and its PDF invoice image, as documented for Laskumappi. [Apix Laskumappi guide, page 11](https://apix.fi/wp-content/uploads/2025/06/APIX_Laskumappi_kayttoohje_v4.2.pdf#page=11)

## Manual smoke test

1. Extract the Windows x64 package. Open a writable copy of a synthetic local database outside protected folders. Keep the network disconnected and use the free local workflow.
2. Set up a Finnish seller with a valid business ID and postal address. In **Tililuettelo**, edit the bank account and enter the IBAN under **Pankkitili**. Check the BIC that Kitsas fills in and enter it manually if needed. In **Laskutus → Tulosta laskuille → Tilinumerot**, select one account for the test. Use a customer with a Finnish address, e-invoice address and intermediary. Save an ordinary sales invoice with a reference, a due date and a standard VAT line.
3. Fill in **Nimike** on the priced line and save. Reopen the invoice and leave the empty input row in place. Select the saved invoice in **Laskutus**. Open **Vie Finvoice** and choose **Vie Finvoice (XML)**. If prompted, enter your organization's sender address and intermediary. Check that the XML contains only the saved invoice lines, then check the invoice date, terms, reference, recipient and totals. Repeat the export and verify that the save dialog opens directly. Use **Vie Finvoice → Lähettäjän verkkolaskutiedot…** to edit the sender details for the current database.
4. Cancel a repeat export at the overwrite prompt and verify the earlier file is intact. Export again to another path and check the invoice number, voucher count and delivery status. Switch to a second database and check that the first organization's sender settings are absent.
5. Test a missing address and an unsupported VAT treatment. Expect a Finnish error and no new output file. Check an ordinary credit note against its original invoice.
6. Select the same invoice and choose **Vie Finvoice ja laskukuva (ZIP)**. Open the archive and check that it contains only `lasku-1001.xml` and `lasku-1001.pdf` for invoice 1001. Confirm the invoice number, amount, reference and recipient agree across both files. Cancel an overwrite and verify the previous ZIP is intact.

Only the owner should test portal acceptance through **Myyntilasku → Lataa**. Actual Apix acceptance and a complete round trip are pending. [Apix sales format](https://apix.fi/asiakastuki/ohje/finvoice-3-0-formaatin-mukainen-myyntilaskuaineisto/)

## Current boundaries

The first writer supports Finnish parties, EUR, standard VAT and explicit zero-rated sales. It requires a valid reference and a single unambiguous payment account. It rejects unsupported invoice types, auxiliary business names, unsupported VAT codes and non-reconciling sums. The XML uses the configured Finnish or RF reference. For net-based invoices, VAT is rounded by rate group and the rounding difference is included in the row where it arises. Gross-based invoices use the saved row amounts. Further work covers other tax treatments, purchase imports and manual sent confirmation.

Both exports use atomic saves. The ZIP uses `LaskunTulostaja::pdf()` on the same voucher as the XML and excludes other attachments. The export record stores the format, time and XML digest separately from delivery status. The focused `zipVienti` test verifies both entries, byte preservation above 65,535 bytes, XML validity and failed saves. The `finvoiceLaskukuva` test uses a synthetic voucher and checks the extracted PDF with Qt PDF.

The implementation lives in `kitsas/finvoice/`. `kitsas/sources.pri` includes it for Windows. The sales widget adds a button and selection conditions. The export dialog stores sender settings, last folder, time and XML digest in QSettings keyed by database UID and voucher ID. The codec uses the official [Finvoice 3.0 XSD](https://file.finanssiala.fi/finvoice/css/270923/Finvoice3.0.xsd) and the local XML approach of [Arto Hyvättinen's historical writer](https://github.com/artoh/kitupiikki/blob/a55b661dff085c8590fcfbe6a10d838122430f44/kitupiikki/laskutus/finvoice.cpp).
