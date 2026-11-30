# Back up before installing the next TwitchonVita update

The new VPK uses `TWHV00001`. The old app `VTWI00001` is never uninstalled or modified by this migration. The new app writes to `ux0:data/TwitchonVita/` only. Sign in again; do not import the old OAuth tokens.

1. Close Twitch and any other app using the old data.
2. Connect VitaShell by USB or FTP. On a PC, locate or copy the ux0 root layout (including hidden/system files if necessary): `app/VTWI00001/`, `data/VitaTwitch/`, and any `user/<user>/savedata/VTWI00001/`. Keep the directory structure. Copy the old VPK from Releases separately if desired.
3. Run Python 3 on the PC, selecting a destination on an encrypted local drive outside the Vita root. Example:

       python scripts/backup_legacy.py /path/to/ux0 /path/to/encrypted-drive/twitch-old.zip --private-destination

   On Windows use quoted drive paths. The switch confirms you chose private storage; it does not encrypt the ZIP. The archive includes all files found in the listed directories, including credentials, and records missing optional paths. It must never be uploaded, shared or committed. Keep the original data in place.
4. The tool verifies archived bytes against a SHA-256 manifest, checks ZIP integrity, and refuses to overwrite a pre-existing archive. If an error occurs, keep the original files and retry after correcting the issue.
5. Install the new VPK via VitaShell only after backing up. Both bubbles remain. Set preferences and sign in separately. Nothing is automatically restored or removed.

This is an app-specific file backup, not a full Vita system backup. It does not guarantee reinstallability from the copied app directory; retain the original VPK. USB/FTP access restrictions can hide data, so verify the expected source folders before running the tool.
