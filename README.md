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
## Compilar a partir do código

**Linux:** `./install.sh` instala as dependências (gcc, SDL2, Python com PyTorch), compila e gera `./game`.

**Windows:** dê dois cliques em `install.bat`. Ele instala o MSYS2 e o Python 3.12 se faltarem, compila e gera `game.exe`.

## Gerar os pacotes para distribuição

- Linux: `linux/package.sh` gera `dist/FuryOfTheSmall-linux-<arch>.tar.gz`
- Windows (terminal MSYS2 UCRT64): `bash windows/package.sh` gera `dist/FuryOfTheSmall-windows-x64.zip`
