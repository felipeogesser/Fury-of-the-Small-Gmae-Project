# Como rodar o Fury of the Small

## Windows, pelo itch.io

Precisa de 800 MB livres.

1. Baixe `FuryOfTheSmall-Setup.exe` em https://felikeka.itch.io/fury-of-the-small
2. Dê dois cliques nele.
3. Se aparecer "O Windows protegeu o computador": clique em **Mais informações** e depois em **Executar assim mesmo**.
4. Siga o instalador. No fim, o jogo abre sozinho. Depois, abra pelo menu Iniciar.

Para remover: Configurações > Aplicativos > Fury of the Small > Desinstalar.

## Linux, pelo itch.io

Precisa de 400 MB livres.

1. Baixe `FuryOfTheSmall-x86_64.AppImage` em https://felikeka.itch.io/fury-of-the-small
2. No terminal, na pasta do download:

```
chmod +x FuryOfTheSmall-x86_64.AppImage
./FuryOfTheSmall-x86_64.AppImage
```

Se der erro de FUSE:

```
./FuryOfTheSmall-x86_64.AppImage --appimage-extract-and-run
```

Para remover: apague o arquivo.

## Windows, pelo código

Precisa de uns 4 GB livres e internet.

1. Desligue o Controle Inteligente de Aplicativos: Segurança do Windows > Controle de aplicativos e do navegador > Configurações do Controle Inteligente de Aplicativos > Desativado. Com ele ligado, o Windows bloqueia o instalador e o jogo compilado.
2. No GitHub, clique em **Code > Download ZIP**.
3. Extraia o ZIP numa pasta curta, como `C:\Jogos\cgame`. Evite pastas do OneDrive.
4. Abra a pasta `install` e dê dois cliques em `install.bat`.
5. Confirme com Enter. A primeira vez demora alguns minutos.
6. Quando terminar, dê dois cliques em `game.exe`, na pasta principal do projeto.

Para remover: `install\uninstall.bat`, depois apague a pasta.

## Linux, pelo código

Precisa de 2 GB livres e internet.

1. No GitHub, clique em **Code > Download ZIP** e extraia, ou use `git clone https://github.com/felipeogesser/Fury-of-the-Small-Gmae-Project.git`.
2. No terminal, na pasta principal do projeto, rode `bash install/install.sh`.
3. Confirme com Enter. A primeira vez demora alguns minutos. A senha só é pedida se faltar algum pacote do sistema (funciona com apt, dnf, pacman e zypper).
4. Quando terminar, rode `./game`, na pasta principal do projeto.

Para remover: `bash install/uninstall.sh`, depois apague a pasta.
