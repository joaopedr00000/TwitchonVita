# Changelog
## Unreleased — experimental security branch
- Enforce verified curl TLS 1.2 minimum; no anonymous IRC bypass.
- Restrict custom headers and POST requests to Twitch API endpoints; bound redirects and disable proxy discovery.
- Use existing verified native read fallback for live playback and read-only GraphQL.
- Redact string arguments in diagnostics and guard buffer arithmetic.
- Add source checks and host buffer tests; build experimental artifacts only.
- Add password-protected AES-256-GCM vault, legacy migration with authenticated readback, temporary sessions by default and basic security/privacy settings. Hardware compatibility and automatic locking remain pending.

- Add HTTPS domain allowlist, bounded image/emote fallback, validated redirects, last HTTP transport status, access-token revocation API and minimized legacy chat scopes.

- Add private mode, individual external service switches, actual HTTP/vault status, access-token revocation UI, local deletion, diagnostic log controls, manual vault lock and home inactivity lock.

- Bound JSON DOM size, reject malformed strings and trailing content, clear freed strings, guard TS PES/AU memory growth, validate MP4 sample offsets and allocation failures, reject unsafe live playlist sequences/durations. Add parser fuzzing, log privacy and host negative TLS tests.

- Wipe device-login state on cancellation, timeout and errors; validate refreshed credentials before committing them to the active account. Clear chat credentials and outgoing buffers after use, block log export in private mode, offer explicit deletion of unmigrated legacy plaintext, and extend idle lock to active player loops. Add a tracked-text credential scan and Clang static analyzer report for portable C modules. Suspension, nested menus, hardware checks and full dependency/CVE review remain pending.

- Make the private vault explicitly optional: no startup password or legacy migration prompt, no automatic restoration, explicit enable/disable and unlock in settings. Normal Twitch login remains temporary without plaintext persistence.

- Restore chat connectivity attempts using an independently verified OpenSSL TLS 1.2+ IRC transport over a raw curl TCP socket when the ordinary cURL TLS path fails. Never transmit IRC before successful chain, hostname and date verification. Report connection failures and retry promptly on missing JOIN; add local positive and negative TLS tests for the new path.

- Add configurable automatic encrypted session restoration without a local password, keep the optional password vault separate, refuse plaintext fallback, and test safe-memory failure and tampering on host.

- Retry IRC using direct TLS first on Vita, import and cache individually parsed embedded CA roots instead of rejecting the entire store due to an unsupported root, test curl SSL context callback, restore verified native fallback for authenticated category reads and image workers, and retain queued/loading thumbnails long enough for slow connections.

- Evict stale, non-loading image slots when visible thumbnails encounter slot pressure; keep cache and GPU budgets unchanged. Add regression fixtures for both category directory formats.

- Handle hardware report of curl 27 on Twitch directory loading: prefer verified native API reads on Vita, recover read-only media/public GETs from allocation and CA initialization errors, remove shared X509_STORE reference counting and log native failure stages. Reduce curl transfer buffer to 16 KiB; keep peer and hostname verification enabled. Actual hardware cause of curl 27 still needs diagnostics.

- Fix category selection by carrying the exact category ID/name through the worker, querying the selected game by ID/name, rejecting unrelated stream rows and applying the same filter in TV and handheld interfaces.

- Use native Vita TCP sockets for the primary encrypted IRC path (no cURL allocation during native TCP connection); retain verified OpenSSL handshake and bounded connect timeout, log native failures and retain cURL fallback. Host tests cover shared TLS logic, not the native Vita socket API.

- Hardware logs show curl 27 before playback and IRC errors 27/35. Seed OpenSSL from the Vita kernel CSPRNG before initialization and connection attempts, keep verified TLS fail-closed, and log numeric native HTTPS/TLS stages and OpenSSL error codes without secret-bearing strings. Native HTTPS stages 0=module, 1=SSL init, 2=HTTP init, 3=verify, 4=template, 5=connection, 6=send, 7=read. IRC stages 1=RNG, 2=TCP, 3=SSL_CTX, 4=CA, 5=SSL object, 6=BIO, 7=handshake. The entropy hypothesis requires hardware confirmation.

- Give the diagnostic build a unique VPK filename, SHA manifest, visible Settings version and new log-tls-diag02.txt / diagnostics-tls-diag02.txt paths. Log a fixed build marker when private mode is off, expose log-open failures and remove old logs only on explicit deletion. No TLS transport change in this revision.

- Hardware diag02 reports SCE_KERNEL_ERROR_UID_RL_OVERFLOW (8002450D) and OpenSSL SSL_CTX_new malloc failure (140A9041). Experimental diag03 replaces per-object kernel-backed OpenSSL locks with process-memory exclusive locks and atomic refcounts, adds lock concurrency regression tests, releases per-thread OpenSSL resources at task exit, increases the native network arena to 2 MiB, and probes SSL_CTX allocation before workers start. No certificate verification or session encryption is relaxed. Source-level design inspired by the Vita TLS Fixer use of OpenSSL lock wrappers; the implementation here is independent. Physical-device verification remains required.

- diag04: start hardware AVC decoding with one output picture, reserve one texture per decode, hold recorded PCM output until the first new picture is presented, preserve the oldest initial frame, and stop the audio startup wait on teardown. Preserve existing live startup policy. Distinguish cancelled HTTPS/IRC operations from faults and log successful IRC join without user data. Host startup policy test added; actual A/V synchronization requires physical Vita testing.

## 1.35

Official maintenance release of the diag04 code following maintainer confirmation of category filtering and automatic session restoration. Version metadata updated; no new keyboard or playback changes. Full audit and production signing remain pending. See RELEASE-1.35.md.
