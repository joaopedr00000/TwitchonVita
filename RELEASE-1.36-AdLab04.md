## Hey everyone!

I've been working on making Twitch a little more enjoyable on the Vita, especially when ads interrupt a stream. This update tries a different approach: instead of immediately opening new playback sessions, the app first checks the other available video qualities for clean content. If that doesn't work, it looks for an alternative session in the background.

The idea is to keep the original stream responsive, switch to another quality when necessary, and return to your preferred quality once the original feed is clear again. I've also improved the logs so I can better understand what happens when Twitch refuses to cooperate.

This is still an experimental build. Twitch can insert ads into every available feed, so I can't promise that every ad will be skipped or that playback will never pause. No external ad-blocking proxy is used.

If you'd like to try it, download **Twitch-1.36-AdLab04.vpk** and install it with VitaShell. If you run into problems, feel free to send the log at `ux0:data/VitaTwitch/log-adlab04.txt` (please never share credential files). The stable 1.35 release is still available. Back up your app data before updating.

Thanks to everyone who's been testing, reporting issues and helping keep the Vita alive, especially OlitroxBoii134. I really appreciate it!

## Português (Brasil)

Fala, pessoal!

Venho tentando melhorar a experiência de assistir à Twitch no Vita, principalmente quando os anúncios interrompem a live. Nesta atualização, o aplicativo primeiro verifica as outras qualidades de vídeo que já estão disponíveis. Se não encontrar uma alternativa sem anúncios, tenta abrir outra sessão em segundo plano.

A ideia é evitar travamentos desnecessários, mudar temporariamente a qualidade quando for preciso e voltar à qualidade original assim que possível. Também melhorei os logs para entender melhor o que acontece quando a Twitch insiste em colocar anúncios.

Ainda é uma versão experimental. Não posso garantir que todos os anúncios serão pulados, nem que a reprodução nunca será interrompida. Não utilizamos proxies externos para o bloqueio.

Para testar, basta instalar o **Twitch-1.36-AdLab04.vpk** pelo VitaShell. Se encontrarem algum problema, podem me enviar o arquivo `ux0:data/VitaTwitch/log-adlab04.txt`, sem arquivos de credenciais. A versão estável 1.35 continua disponível. Façam um backup dos dados antes de atualizar.

Muito obrigado a todos que testam, enviam logs e ajudam a manter o Vita vivo, em especial ao OlitroxBoii134!

---

**Technical note:** Experimental preview; host tests and VitaSDK package validation are required by the publishing workflow. The new ad strategy is not yet verified on physical hardware. SHA-256 checks file integrity; production signing and the full dependency audit remain pending. Title ID: VTWI00001. Audio-only remains deferred.

Credits: Dexlei, ThePurpleChat/Cordless contributors, Vita homebrew community and all testers.
