# Offline Finvoice 3.0 implementation plan

[Issue #1](https://github.com/EduWeb-Fi/kitsas/issues/1) sets the order of work. Phase 1 uses local Kitsas and manual Finago Apix Laskumappi exchange. The owner has verified Myyntilasku → Lataa and has an active account. Portal acceptance of generated documents and the full round trip are pending user verification. Phase 2 will evaluate direct Apix REST access separately.

## Phase 1

Use a saved sales voucher to create a plain UTF-8 Finvoice 3.0 file or a single-invoice ZIP with its PDF. The user uploads and submits in **Myyntilasku → Lataa**. Record an export separately from an explicit sent confirmation. Preserve numbering, postings and delivery state across repeat exports. For purchases, download a single XML or XML/PDF ZIP from **Ostolaskut** and import into a local editable draft. Review supplier, payment, account, VAT and dimensions before posting. [Apix manual, pages 6 and 11](https://apix.fi/wp-content/uploads/2025/06/APIX_Laskumappi_kayttoohje_v4.2.pdf)

| Work | Complexity | Engineering days | Completion criteria |
| --- | --- | --- | --- |
| Codec and offline validation | High | 4–7 | Official XSD, correct ordering, UTF-8, field and amount validation, reference and credit handling, supported VAT categories, mixed rates and discounts. |
| Local sales export | Medium | 2–4 | Finnish actions, isolated database settings, safe filenames, overwrite confirmation, atomic saves and export history. Use existing PDF renderer. |
| ZIP exchange | High | 2–4 | Outgoing ZIP uses pinned miniz and the existing PDF renderer. Verify both entries on Windows. For incoming files, enforce one XML, safe filenames, size and entry limits, bounded decompression, attachment policies and byte preservation. |
| Purchase review and persistence | High | 5–8 | Local XML parsing, validated supplier match and changed payment warnings, correct dates and VAT, unposted draft with originals. Prevent duplicates and flag conflicting revisions across restart. |
| Verification | Medium | 3–5 | Synthetic fixtures, two databases, failure recovery, offline tests, Windows ZIP and manual smoke instructions. |

Estimates exclude portal testing by the owner. Phase 1 requires no credentials, network requests, subscription or polling. Keep account data local and retain upstream cloud workflows. Preserve manual exchange as a fallback in future releases.

### Implementation boundaries

- Keep codec independent of the database. Map a read-only voucher snapshot with the saved invoice date, rows, bank details and seller/buyer routing. Reject unsupported cases and discrepancies rather than inventing data. Reuse Euro cents and the existing IBAN, reference and business ID checks. Check totals independently of XSD validity.
- Keep output settings and export history keyed by database UID. Check the database again after asynchronous voucher loading and file selection. Never send the invoice through the existing delivery queue. Archive a hash and export time, with explicit user confirmation for a later delivery status change.
- Decode incoming XML without assuming a particular prefix or declaration. Handle BOM and supported legacy encodings. Reject DTD, external resources, ambiguous documents and unsupported envelopes. Preserve original bytes. Handle mixed rates, credit signs and zero-rated amounts while ignoring redundant empty tax summaries.
- Stage incoming data before writes. Check XML hash and supplier/invoice identity including credit type. Flag conflicts and changed bank details. Persist the voucher, attachment links and deduplication record atomically, or provide recoverable finalization. Prefer existing voucher storage and namespaced additions with separate migration tests if needed. Keep upstream KpVersio unchanged.
- Add **Tuo verkkolasku** in the purchase workflow with file selection, drag-and-drop and per-file results. Reuse local accounting defaults. Require explicit posting. Test rollback, duplicate XML/ZIP, conflicting revisions, database switching and unchanged ledger totals.
- Keep actual Apix submissions, routing changes and credit purchases under the owner's control. Use only synthetic data in CI. See [project acceptance criteria](https://github.com/EduWeb-Fi/kitsas/issues/1).

## Phase 2

Confirm direct Apix API eligibility, agreements, test access, authentication, provisioning, send/status/list/download, file formats, polling and acknowledgments, rate limits and retry behavior. Laskumappi access alone does not establish REST access. Reuse Phase 1 codecs, isolate credentials in Windows Credential Manager per database and environment, and store stable request IDs and status history. Reconcile uncertain sends before retrying. Inexchange remains an optional later adapter. See [operator research](EINVOICING_ANALYSIS.md).
