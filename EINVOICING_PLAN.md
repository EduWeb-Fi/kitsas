# Offline Finvoice 3.0 implementation plan

## Phase 1 handoff — offline Apix file exchange

**Resume after Jari reports the Windows build has finished.** The approved push to `kitsas-ew/finvoice-files` advanced from `f1aee042` to `030b8ef7` (`030b8ef7381caa28de0af11dcc93bc8526535a07`). This triggers the Windows x64 workflow. Results for this commit are pending. Read `AGENTS.md` first. Use Git, GitHub tools and the command line. Ask Jari before any Computer Use or further push. Leave the run alone until he resumes the work. Local documentation can be ahead of the build commit.

### Completed work

- The upstream 5.12 A baseline built and opened a disposable Testi Oy copy outside the protected repository folder. The branch includes the upstream attachment, statement, CSV and report fixes, pinned Node 24 actions and the MSVC x64 / Qt 6.8.3 build. The previous Windows build at `f1aee042` passed the export checks and reported **5.12 EW 0.1**.
- Sales export uses saved vouchers, local Finvoice 3.0 schema validation and the native PDF renderer. **Vie Finvoice** offers XML and a single-invoice XML + PDF ZIP. Sender details are reused per database, recipient details come from the customer and validation identifies missing fields. Export history is separate from delivery status.
- `baefed7c` added the local XML/ZIP reader, purchase draft persistence and tests. `030b8ef7` added **Tuo verkkolasku** on the local purchase list, multi-file selection, drop onto the button and per-file results. The first draft opens for editing. Find the others in **Selaa → Luonnokset**. Posting requires explicit review.
- Each file has its own SQLite transaction. The voucher, balanced entries, log, originals and duplicate record are saved together. The new `EwFinvoiceTuonti` table checks XML SHA-256 and supplier + invoice number + type per database. Changed revisions are flagged. Supplier matching uses a validated Finnish identifier. The importer suggests an account and warns about ambiguous identity or an unfamiliar IBAN without editing supplier records.
- Local SQL smoke checks against the Kitsas schema passed for balanced €124.35 entries, forced attachment rollback and duplicate prevention. The Qt C++ tests and Windows UI for the import still require verification.

### Next session

1. After Jari confirms completion, check both jobs for the exact SHA. Verify `ostolaskuXml`, `ostolaskuZip`, `luonnosTuonti`, `tiedostovienti`, `zipVienti`, `finvoiceLaskukuva`, the upstream tests, package startup, version and ZIP artifact. Fix failures locally and ask before pushing.
2. Follow [the Windows acceptance checks](FINVOICE_FILES.md) using disposable databases. Check editable fields and attachments after reopening, duplicate XML/ZIP downloads, two organisations, credits, mixed VAT and changed payment details. Confirm that drafts stay out of posted balances.
3. Actual Apix acceptance and a full round trip remain open. Jari handles portal upload and download. Use sanitized examples for debugging. Current import supports EUR Finvoice 3.0, Finnish business identifiers, INV01 and negative INV02, standard and zero-rated VAT with reconciled totals. Review unsupported cases against real examples. Explicit manual sent confirmation and a reviewable PR remain outstanding. Keep direct API integration for Phase 2.

## Scope and estimates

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
