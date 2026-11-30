# Independent title ID — next regular update

Source ID and data directory changed to `TWHV00001` and `ux0:data/TwitchonVita/`. Old ID `VTWI00001` and legacy data remain untouched. No automatic deletion, uninstall, import or credential transfer.

- [x] Change packaging ID and isolate runtime storage.
- [x] Update experimental VPK identity check.
- [x] Provide local full backup tool and instructions.
- [ ] Verify ID availability in the homebrew ecosystem.
- [ ] Run host tests and VitaSDK build during the next normal update.
- [x] Add first-launch migration / backup notice; no uninstall or automatic transfer.
- [ ] Test backup, first-launch screen, fresh sign-in and side-by-side installation on a physical Vita.
- [ ] Update next release notes; do not overwrite published 1.33 assets.

See [backup instructions](docs/TITLE_ID_BACKUP.md). Historical 1.33 publication scripts and artifacts intentionally retain their original ID and checksums.
