# Twitch 1.35 — PS Vita

Unofficial Twitch live-stream client for PS Vita, based on [VitaTwitch by Dexlei](https://github.com/Dexlei/VitaTwitch). MIT license. This fork is not affiliated with Twitch or Sony.

**[Download Twitch 1.35](https://github.com/joaopedr00000/TwitchonVita/releases/latest)**

## Requirements / Requisitos

- PS Vita with HENkaku/Ensō and VitaShell; working internet connection.
- **To send chat messages / Para enviar mensagens / Para enviar mensajes:** install [vita_tls_fixer 0.2.3 or newer](https://github.com/devnoname120/vita_tls_fixer/releases/latest) by devnoname120, using Full or System + updated certificates. Reboot the console. Browser-only is insufficient. Do not combine it with iTLS-Enso or vitals.
- Sign in to Twitch. Sign out and sign in again if the existing account token does not grant `user:write:chat`. Never share `ux0:data/VitaTwitch/auth.txt`.

## Installation / Instalação / Instalación

1. Download `Twitch-1.35.vpk` from Releases.
2. Transfer via VitaShell USB/FTP and install with X. The title ID remains `VTWI00001`; it can update an existing compatible installation.
3. Open the app, sign in via the Twitch activation code if necessary, and select a live channel.

## Features

- Classic dark purple Twitch interface with larger typography, PlayStation button symbols and touch controls.
- Custom LiveArea icon, background and startup artwork stored directly in `sce_sys/`.
- Followed channels, Explore, games, search, and broadcast-language filters.
- Hardware H.264/AAC playback, TS/fMP4, playback profiles, quality switching from the player, viewer count and diagnostics.
- Twitch/7TV emotes, badges and read/write chat. R or touch Write opens the native keyboard. SELECT opens player actions.
- 19 interface languages with automatic system detection.
- Improved buffering/reconnection, safe queue lifecycle and OAuth/chat error diagnostics.

## Português (Brasil)

A versão 1.35 corrige a conexão do chat, o filtro de categorias, o carregamento de miniaturas e a inicialização de áudio/vídeo em VODs e clipes. A sessão persistente é criptografada e o cofre com senha é opcional. Consulte [as notas da versão](RELEASE-1.35.md) para os testes e limitações.

## Español

La versión 1.35 corrige la conexión del chat, el filtro de categorías, la carga de miniaturas y el inicio de audio/vídeo en VOD y clips. La sesión persistente se cifra y la bóveda con contraseña es opcional.

## Security and limitations

See [release notes](RELEASE-1.35.md), [privacy policy](PRIVACY.md) and [security documentation](SECURITY.md). This release is not a complete security audit. The VPK has a checksum but no production Ed25519 signature. Do not share credential files or crash dumps.

## Build

VitaSDK, CMake, libvita2d, libpng, libjpeg-turbo, libcurl, OpenSSL 1.1.1, zlib and zstd. Supply the Mozilla CA bundle at `assets/cacert.pem` (see [curl CA extract](https://curl.se/ca/)); the CI workflow obtains it over verified HTTPS.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j4
```

The original decoder architecture is preserved. The custom LiveArea files are versioned with the source. GitHub Actions runs automated regression tests and validates the VPK. The 1.35 release builds the hardware-tested diag04 code with updated version metadata. See `RELEASE-1.35.md` and the release checksum. Use the PS system button to leave the app.

## Diagnostics

Logs: `ux0:data/VitaTwitch/log-tls-diag04.txt` and `log-tls-diag04-prev.txt`. Share relevant logs only, never credential files.

## Credits and license

Original project: [Dexlei/VitaTwitch](https://github.com/Dexlei/VitaTwitch). TLS Fixer: [devnoname120/vita_tls_fixer](https://github.com/devnoname120/vita_tls_fixer). MIT — see [LICENSE](LICENSE).


## What's new in 1.34

- Handheld and Smart TV layouts, eight Explore cards, category covers and local favorites.
- Channel/account profiles with videos, clips, About and biography header; paginated media catalogs and touch swipes.
- Recorded HLS playback, resume history, seeking, quality switching and frozen last frame while seeking.
- Experimental direct MP4 clips with bounded HTTP Range playback, source VOD fallback and clip editor with explicit publication and confirmation.
- Independent authenticated chat sender, token/scope validation and refresh, verified native HTTPS fallback for supported media and clip API operations.
- Bounded thumbnail decoding, GPU-fenced texture reuse and memory diagnostics.


See [release notes](RELEASE-1.34.md) for limitations and multilingual details.
