# TwitchOnVita 1.36 Lab01 — Public preview

## English

- Integrated ThePurpleChat-style native inline keyboard for chat and text input; password entry retains the masked system dialog.
- Bounded persistent thumbnail cache (128 slots, up to 256 KiB each, three-minute TTL), disabled in private mode.
- Reuse of native HTTPS runtime for eligible read-only requests.
- Cinema mode, transparent chat overlay, bidirectional adaptive quality and optional local watch history.
- Optional on-demand chat translation using a user-configured, trusted HTTPS LibreTranslate endpoint; no default provider.
- Adaptive CPU clock policy and six-round automatic performance benchmark. Open Settings > Extras > Automatic benchmark and select a live channel. Each round measures 60 seconds after the first picture.
- Audio-only remains deferred until background operation is validated in PurpleChat and Fluxer.

## Português (Brasil)

- Teclado integrado inspirado no ThePurpleChat, com teclado de senha protegido separado.
- Cache persistente de miniaturas (até 32 MiB de conteúdo, 128 entradas, validade de três minutos), desativado no modo privado.
- Reutilização de recursos HTTPS para consultas compatíveis.
- Modo cinema, chat transparente, qualidade adaptativa bidirecional e histórico local opcional.
- Tradução opcional do chat mediante configuração de servidor HTTPS LibreTranslate confiável.
- Ajuste adaptativo de frequência da CPU e laboratório automático com seis rodadas de 60 segundos de reprodução medida.
- Modo somente áudio adiado até a validação da execução em segundo plano do PurpleChat e Fluxer.

## Installation / Instalação

Install `Twitch-1.36-Lab01.vpk` using VitaShell. Title ID VTWI00001 is unchanged; installing replaces the existing app. Back up important user data first. The stable 1.35 release remains available.

## Validation / Limitações

This public pre-release promotes the exact CI artifact from [run 49082208848](https://github.com/joaopedr00000/TwitchonVita/actions/runs/49082208848), source commit `a361f8617780ca7c4b490ba68d8a99d2384e1964`. Host tests and VitaSDK packaging passed. New functionality has not yet been validated on physical Vita. The benchmark uses available live variants, not identical controlled footage; real CPU/GPU utilization, RAM measurements and NV12/RGBA comparisons are not included. Full dependency audit and production Ed25519 signing remain pending. SHA-256 verifies integrity, not publisher identity.

Agradecimentos / Credits: Dexlei (original VitaTwitch), ThePurpleChat/Cordless contributors (inline keyboard), devnoname120 (Vita TLS Fixer), OlitroxBoii134 and the community testers.

