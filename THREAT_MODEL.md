# Threat model
Assets: OAuth access/refresh tokens, device codes, signed playback URLs, account identifiers and local preferences.
Threats: hostile Wi-Fi/DNS, untrusted redirects, malformed media and images, stolen memory cards, malicious plugins and compromised build dependencies.
Trust boundaries: Twitch identity/API/CDNs, external emote providers, the Vita OS and user-installed kernel plugins, GitHub Actions and VitaSDK.
Controls in this experimental branch: strict curl TLS, credential endpoint restrictions, bounded redirects, verified native read fallback, conservative log redaction and arithmetic guards. Native protocol minimum, physical device trust, session locking, vault hardware validation, parser fuzzing, signed releases and dependency inventory remain verification or implementation tasks. A modified console with arbitrary kernel code cannot guarantee secrecy of unlocked RAM.

Private-mode controls cover new history, bookmarks, token persistence and diagnostic logs; prior data is not automatically erased. Local deletion is logical, not guaranteed forensic erasure on flash. Native HTTP trust and all account transitions require physical-device regression testing.
