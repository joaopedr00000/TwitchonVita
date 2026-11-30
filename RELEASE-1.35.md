# Twitch 1.35 — PS Vita

A maintenance and security-hardening release based on the hardware-tested diag04 revision (`51c0659e87c63f928b482d11822355ee1b061c1b`). The maintainer confirmed category filtering and automatic account restoration after reopening the app. Hardware logs confirm IRC joins, TLS initialization and the first picture being presented before recorded audio output in two playback starts.

## What's new

- Fixed chat connection failures and kernel resource exhaustion observed as cURL errors 27 and 77; reduced OpenSSL lock overhead and added native TCP/TLS recovery.
- Restored game category filtering by category ID and name in both handheld and TV layouts.
- Improved thumbnail scheduling, retry behavior and cache eviction while retaining memory budgets.
- Fixed recorded video and clip startup: audio waits until the first decoded picture is displayed, and the first picture is preserved. Start AVC decoding with a single output picture to avoid the observed invalid-parameter errors.
- Added automatic encrypted session persistence (AES-256-GCM), with a separate random key stored through Vita AppUtil safe memory; an optional password vault remains available.
- Strengthened certificate validation, HTTPS domain policy, token handling, private mode, log redaction and diagnostic controls.
- Added regression tests for TLS certificate rejection, concurrency, encryption, category filtering, media parsing, startup synchronization, and more.

## Installation

Download `Twitch-1.35.vpk`, transfer it with VitaShell and install over the existing app (Title ID VTWI00001). Back up important settings first. Use the SHA-256 file to verify the download. Existing saved sessions and settings are retained where compatible. For authenticated chat sending, the system TLS provider may require Vita TLS Fixer (Full or System with current certificates); do not stack incompatible TLS plugins.

## Security limitations

This is an official functional maintenance release authorized by the maintainer, not a completed independent security audit. Host tests and the VitaSDK build must pass before publication. The tested diag04 logs and maintainer confirmation do not establish complete A/V synchronization under every condition, nor validate every login, logout, revocation, password-vault, private-mode, suspend/resume or migration scenario. Native TLS negotiated versions have not been measured. AppUtil safe memory is not a verified hardware-backed keystore; the optional password vault provides stronger offline protection. A full SDK dependency/CVE audit remains pending. The VPK is not Ed25519-signed; the SHA-256 checksum is an integrity check, not publisher authentication. Never share credential files.

The DiscordOnVita inline keyboard is not included in this release.
