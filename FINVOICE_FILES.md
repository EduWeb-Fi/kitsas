# Local Finvoice XML export on Windows 11

This first increment of [issue #1](https://github.com/EduWeb-Fi/kitsas/issues/1) supports a single saved sales invoice or credit note. The action appears in the local sales list. It saves a UTF-8 file without changing the voucher's delivery status.

## Manual smoke test

1. Extract the Windows x64 package. Open a writable copy of a synthetic local database outside protected folders. Keep the network disconnected and use the free local workflow.
2. Set up a Finnish seller with a valid business ID, postal address, invoice IBAN and BIC. Use a customer with a Finnish address, e-invoice address and intermediary. Save an ordinary sales invoice with a reference, a due date and a standard VAT line.
3. Select the saved invoice in **Laskutus** and click **Vie Finvoice (XML)**. Enter the sender address and intermediary in **Paikallinen verkkolaskutus**. Select an output path and check the XML for the invoice date, terms, reference, recipient and totals.
4. Cancel a repeat export at the overwrite prompt and verify the earlier file is intact. Export again to another path and check the invoice number, voucher count and delivery status. Switch to a second database and check that the first organization's sender settings are absent.
5. Test a missing address and an unsupported VAT treatment. Expect a Finnish error and no new output file. Check an ordinary credit note against its original invoice.

Only the owner should test portal acceptance through **Myyntilasku → Lataa**. Actual Apix acceptance and a complete round trip are pending. [Apix sales format](https://apix.fi/asiakastuki/ohje/finvoice-3-0-formaatin-mukainen-myyntilaskuaineisto/)

## Current boundaries

The first writer supports Finnish parties, EUR, standard VAT and explicit zero-rated sales. It requires a valid reference and a single unambiguous payment account. It rejects unsupported invoice types, auxiliary business names, unsupported VAT codes and non-reconciling sums. The XML uses the configured Finnish or RF reference. For net-based invoices, VAT is rounded by rate group and the rounding difference is included in the row where it arises. Gross-based invoices use the saved row amounts. Further work covers other tax treatments, ZIP/PDF, purchase imports and manual sent confirmation.

The implementation lives in `kitsas/finvoice/`. `kitsas/sources.pri` includes it for Windows. The sales widget adds a button and selection conditions. The export dialog stores sender settings, last folder, time and XML digest in QSettings keyed by database UID and voucher ID. The codec uses the official [Finvoice 3.0 XSD](https://file.finanssiala.fi/finvoice/css/270923/Finvoice3.0.xsd) and the local XML approach of [Arto Hyvättinen's historical writer](https://github.com/artoh/kitupiikki/blob/a55b661dff085c8590fcfbe6a10d838122430f44/kitupiikki/laskutus/finvoice.cpp).
