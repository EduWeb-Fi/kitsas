# Independent e-invoicing implementation plan

The first stage is the Windows baseline, source assessment and provider recommendation. Approve the approach and operator pilot before changes to application functionality. Production use then requires an independent operator agreement and verified sandbox round trips.

## Proposed architecture

```mermaid
flowchart LR
    Sales["Existing sales invoice and PDF"] --> Send["Outgoing queue and status"]
    Send --> Codec["Finvoice 3.0 writer, reader and validator"]
    Send --> Operator["Operator adapter"]
    Operator --> External["Agreed operator API"]
    Operator --> Receive["Incoming queue and original files"]
    Receive --> Codec
    Receive --> Draft["Local purchase invoice review"]
    Rules["Supplier and accounting rules"] --> Draft
    Draft --> Local["Existing vouchers, attachments and ledgers"]
    Send --> Local
```

- **Operator adapter.** Provide asynchronous connection check, address lookup, send, status, list and file download. Document acknowledgments, retry semantics and enabled capabilities per provider. The production path uses Qt Network and direct operator endpoints. Poll after database open, on explicit request and optionally while running. Apply backoff and the provider's rate limits. A public webhook receiver is unnecessary for the desktop pilot.
- **Organization isolation.** Bind each in-flight task to the open local database's UID plus a session generation. Cancel or discard responses on database close or switch. Keep operator, environment and a credential lookup key in the database. Keep secrets in Windows Credential Manager with distinct entries per database UID, operator and environment. Validate the authenticated operator company and invoice address before enabling jobs. Renew tokens in memory. Exclude credentials, invoice bodies and contact or account data from logs.
- **Format and attachments.** Map a stable invoice snapshot from Kitsas models without mutating invoice lines. Use decimal arithmetic and preserve accounting rounding. Emit official Finvoice 3.0 and validate against a pinned official XSD with offline resource resolution. Check message values and totals independently of structural validation. Archive original documents and available files through the local attachment mechanism. Parse XML and unpack archive data with size and entry limits, safe filenames and external XML resolution disabled. Where a provider converts a different original format, retain both original and parsed representations. Display unmapped invoices for review. [Finance Finland's Finvoice 3.0 schema and implementation guides](https://www.finanssiala.fi/en/topics/finvoice-standard/)
- **Outgoing state.** Save the sales invoice through the existing path, then persist an outgoing record and stable idempotency key with its immutable XML/PDF payload before contacting the operator. Use a unique active delivery per voucher and distinguish submitted, sent, delivered, confirmed, failed and uncertain. Persist the provider's ID and event times. Reconcile uncertain requests by ID before retry. Preserve operator-specific rules for retrying a known failure and require an explicit retry where reconciliation is inconclusive.
- **Incoming state.** Poll using a persisted cursor, overlap and stable operator IDs. Uniquely key the local inbox by operator, environment, operator account and invoice ID. Stage XML and attachments until complete. Creation of the draft and link to the inbox must share a local transaction or use a durable unique key with recoverable finalization. This requires checking the existing voucher and attachment saves, which may be separate. Acknowledge at the operator only after the complete local import commits. Support overlapping polls, restart after partially downloaded files and repeated acknowledgments.
- **Migrations.** Prefer namespaced additive tables in the local accounting file for configuration, queues, rules and per-module schema version. Provision only when enabling the module. Avoid changing `Asetus.KpVersio` unless the existing schema needs a change. Show that an upstream build can still open the file and that both upgrade and backup preserve independent integration metadata before claiming backward compatibility.
- **Purchase review.** In the free local UI, open incoming records as unposted drafts. Match suppliers by verified Finnish business ID or VAT ID and show ambiguities, changed payment details and unsupported VAT treatments to the reviewer. Reuse existing VAT and ledger logic. Use supplier defaults and ordered rules for supplier IDs, description or product, with expense account, VAT, cost center, project and per-invoice overrides. Show the matched rule and keep posting behind an explicit review action.
- **Finnish UI.** Put **Verkkolaskutus** under **Määritykset**, with operator, credentials, environment, connection test, automatic fetch, **Nouda nyt** and posting suggestions. In sales, use the established delivery controls and display time, status, error and retry. In purchases, surface a local incoming list, documents, suggestions and **Hyväksy ja kirjaa**. Existing `Kierto` visibility is driven by permissions absent from normal `SQLiteModel::oikeudet()`; use a small local review entry point and reuse suitable widgets.

## Implementation stages

Estimates are engineering days for one developer after baseline approval. They exclude operator contracting, waiting for access, data migration from Passeli Merit and a second production adapter.

| Stage | Complexity | Estimate | Exit check |
| --- | --- | --- | --- |
| Operator sandbox and fixtures | Medium | 2–4 days | Both directions, native Finvoice and file round trips, independent keys, proven lookup/status behavior and recorded retry semantics. |
| Local persistence, module settings and credentials | High | 3–5 days | Isolation between at least two databases and two environments. Migration, restore and upstream-read compatibility checks. |
| Finvoice writer, reader and validation | High | 4–7 days | Official XSD validation, credits, multiple VAT treatments, exact invoice totals and payment references. Fixture tests for malformed or unsupported documents. |
| Outgoing queue and first adapter | High | 4–7 days | Existing sales workflow emits valid XML/PDF, verifies recipient, archives the send and reconciles timeout and duplicate responses. |
| Inbox, purchase drafts and attachment review | High | 5–8 days | Open/manual/periodic polling, crash recovery, correct supplier and payment fields, complete original files, no duplicate or automatically posted voucher. |
| Accounting suggestions | Medium | 3–5 days | Configurable priority, VAT, dimensions and invoice override with visible review. |
| Windows regression and rollout | Medium | 3–5 days | Package and local database checks, simulated retries, sandbox workflow, accounting reports and a pilot before enabling the remaining organizations. |

Total estimate is 24–41 engineering days for the first operator. Re-estimate after the sandbox proves allowed formats and document lifecycle.
