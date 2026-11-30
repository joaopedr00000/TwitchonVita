# Security release gate

This branch produces experimental artifacts only. Do not publish as a stable release or merge automatically.

- Require passing host tests, negative certificate tests, parser fuzz smoke test and VitaSDK build for the exact commit.
- Review the SDK library inventory, unresolved versions, transitive dependencies and CVEs (especially the SDK OpenSSL branch). The inventory is not a vulnerability audit.
- On physical Vita, verify live playback, VOD, clips, chat, profile, emotes, account login and logout, revocation, vault migration, wrong password, interruption during write, home lock, private mode, log export/deletion, external service toggles, ad blocking, touch/TV layout and suspend/resume. Measure RAM, CPU and vault unlock latency. Record firmware, plugin configuration and test results.
- Do not claim native HTTPS negotiates TLS 1.2 without measuring it on the device. Full application-wide locking and suspend locking require additional validation and implementation.
- Backup user data before testing; title ID VTWI00001 matches existing installations.
- Generate the maintainer Ed25519 key offline; keep the private key outside this repository. Distribute the public key fingerprint through an independently authenticated channel.
- Sign only a reviewed VPK after all required checks. Run scripts/release_sign.py sign VPK manifest.json manifest.sig PRIVATE_KEY VERSION FULL_COMMIT_SHA. Users verify with the same arguments, mode verify and the trusted PUBLIC_KEY. SHA-256 alone does not authenticate the publisher.
- No production signing key is configured and no release is signed or published by this workflow.

Review static-analysis.txt and tracked-text credential scan results. Audit transitive SDK components and historical secrets separately. Playback idle-lock behavior must be tested without losing unrelated settings or resuming a credentialed player after lock. Never treat a passing experimental build as production approval.

Verify normal encrypted login survives a restart on real Vita, verify AppUtil safe-memory accessibility and failure handling, verify password vault conversion removes automatic records, and verify logout deletes both modes. Do not claim hardware-backed key isolation.

## Maintainer-authorized 1.35 exception

The maintainer explicitly requested official publication after confirming category filtering and automatic account restoration. This functional release may publish only after the exact 1.35 commit passes CI and its VPK checksum is verified. The remaining audit, additional hardware scenarios and production signing are disclosed in RELEASE-1.35.md; this exception does not certify the security gate as fully satisfied or authorize future releases automatically.
