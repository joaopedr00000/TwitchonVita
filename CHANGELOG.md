# Changelog
## Unreleased — experimental security branch
- Enforce verified curl TLS 1.2 minimum; no anonymous IRC bypass.
- Restrict custom headers and POST requests to Twitch API endpoints; bound redirects and disable proxy discovery.
- Use existing verified native read fallback for live playback and read-only GraphQL.
- Redact string arguments in diagnostics and guard buffer arithmetic.
- Add source checks and host buffer tests; build experimental artifacts only.
- Hardware compatibility, credentials vault and other privacy features remain pending.
