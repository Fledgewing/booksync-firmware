# BookSync positive local acquisition seam (F40w-3)

DownloadJobs reports a first acquisition only after digest verification, durable file publication and successful identity/path linking. A recovered already-present destination cannot reissue this observation. A partial acquisition resumed while its destination is still absent may report completion. Copy replacements do not qualify. The callback is optional and its metadata outcome cannot change native reading or download success. The serialized download owner also excludes reader opens during publication; callbacks must stay inside that storage lifetime.

SourceFile retains its existing synchronous verifier and adds a cooperative alternative for cold workers. Each step reads at most 256 bytes, checks admission, checks size and closes its handle. Only the complete matching SHA-256 can become proof. No step creates another file, issues source identity or retains an open file between calls. The fixed buffer and reusable fallible hash context stay in the existing bounded optional worker object.

This prerequisite does not infer never-opened status from missing history, does not use filesystem time as an acquisition date and does not introduce a sync writer. Gathering dust publication and its approved UI follow separately.

Tests cover first publication, failed linking and explicit retry, digest rejection, partial recovery, completed recovery replay refusal, bounded reads, whole-content mismatch and admission/close failures. The native acquisition scenario runs on all three simulator profiles. Later hardware acceptance uses an explicitly selected download on X4 Pro/Classic, verifies the local EPUB and retries its link without a second acquisition claim. No device or serial access is performed here.
