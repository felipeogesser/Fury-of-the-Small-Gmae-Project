# Fury of the Small

Fury of the Small é um jogo de estratégia e simulação em desenvolvimento, focado em batalhas automáticas entre exércitos compostos por centenas de pequenas entidades.

O projeto combina elementos de gerenciamento de vila, progressão de campanha e auto battler, inspirado em jogos como Total War: Warhammer 3, Clash of Clans e Dota Auto Chess.

## Objetivo

Criar um jogo open source que permita estudar e experimentar:

- comportamento coletivo (swarm behavior)
- inteligência artificial aplicada a grandes grupos
- batalhas automáticas entre exércitos
- otimização para suportar até 1000 entidades em tempo real

## Funcionalidades Planejadas

- gerenciamento de vila
- campanha com 30 fases
- generais e pelotões
- batalhas automáticas
- sistema de recompensa e progressão
- suporte a Linux e Windows
- mínimo de 60 FPS

## Tecnologias

- Linguagem C
- SDL2
- Git e GitHub

## Status

Projeto em fase inicial de prototipagem.

## Documentação

- RFC do projeto
- GDD (Game Design Document)

## Jogar

- **Windows:** baixe `FuryOfTheSmall-Setup.exe` e dê dois cliques.
- **Linux:** baixe `FuryOfTheSmall-x86_64.AppImage`, depois `chmod +x FuryOfTheSmall-x86_64.AppImage && ./FuryOfTheSmall-x86_64.AppImage`.

## Compilar a partir do código

Veja `install/requirements.txt` para o que é necessário.

- **Linux:** `./install/install.sh` instala o que faltar, compila e gera `./game`. Para remover: `./install/uninstall.sh`.
- **Windows:** dê dois cliques em `install\install.bat`. Ele baixa Python, compilador e SDL2 portáteis para a pasta `deps` do projeto (nada é instalado no resto do computador), compila e gera `game.exe`. Para remover tudo: `install\uninstall.bat`.

## Gerar os executáveis prontos

- **Linux:** `packaging/package_linux.sh` gera `dist/FuryOfTheSmall-<arch>.AppImage`.
- **Windows** (terminal MSYS2 UCRT64): `bash packaging/package_windows.sh` gera `dist/FuryOfTheSmall-Setup.exe`.
