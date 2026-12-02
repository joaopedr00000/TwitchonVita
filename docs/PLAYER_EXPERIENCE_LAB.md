# Experimental player experience
No public release or main-branch merge. Install separately using the new Title ID TWHV00001; preserve the published 1.33 installation. New strings use English pending localization.

- Select the audio-only HLS variant when Twitch advertises one. No video decoder, no video textures or worker; if absent, no synthetic audio mode. Foreground only.
- L toggles cinema (hide chat and diagnostics; Triangle exits cinema); Square cycles off / side panel / transparent overlay. R opens chat composer. SELECT keeps existing player actions. Overlay uses direct rendering: benchmark busy chat at 60 fps.
- Automatic quality: existing downshift plus cautious next-rung upgrade after 60 s of stable intervals and 50% measured throughput headroom; at most two upgrades per session, none after a downshift. Switch restarts HLS.
- Settings > Watch history: opt-in; local last 24 unique channel logins, no tokens or titles; records sessions lasting at least 10 seconds, not a confirmed decoded-frame event. Square enables/disables, Triangle clears, X opens the selected channel.
- Thumbnail prefetch: narrower viewport margin, visible decode priority, delayed retries, reject oversized completed responses.
- Chat translation remains pending: choose a consent-based translation provider with verified TLS, no bundled secrets, bounded requests and original-text fallback. No chat text is transmitted to a translation service by this branch.

## Hardware acceptance
Test live HLS TS and fMP4 audio, audio/video switching, exit/reconnect, low memory, busy overlay, normal chat send, cinema toggle, quality down/up under throttling, history disabled/enabled/cleared/restarted, thumbnail fast scrolling. Collect ux0:data/TwitchonVita/log.txt (never auth.txt). CI only verifies build and host regressions; real Vita validation is required.
