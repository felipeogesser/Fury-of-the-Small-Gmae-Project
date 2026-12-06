# Fury of the Small

Jogo de estratégia 2D em que você monta o plano e a batalha acontece sozinha. Feito em C com SDL2, com uma inteligência artificial em Python (PyTorch) que comanda os soldados durante o combate.

Projeto acadêmico de Felipe Obertier Gesser.

## O jogo

Antes de cada batalha você vê a formação do inimigo e posiciona seus generais numa grade. Cada general lidera um batalhão de 50 soldados. Quando a batalha começa, você não dá mais ordens: os dois exércitos são comandados pela mesma rede neural, então quem vence é o melhor posicionamento.

- Campanha de 10 fases. O inimigo começa com 7 generais e chega a 16 na última fase.
- Você tem 5 corações. Cada derrota custa um. Sem corações, a campanha acaba e o jogo salvo é apagado.
- Você começa com 9 generais. A cada vitória, escolhe mais um entre três opções.
- Cinco tipos de tropa: espadachins, guardas, templários, cavalaria e arqueiros. Cada um tem pontos fortes e fracos contra os outros (o glossário do jogo explica).
- Os batalhões têm moral, cansaço, armadura, investida e sofrem mais quando atacados pelo flanco ou pelas costas.
- Tutorial com uma batalha de treino, vários jogos salvos e textos em português e inglês.

## Como rodar

O passo a passo para Windows e Linux, baixando do itch.io ou compilando o código, está em [docs/como-rodar.md](docs/como-rodar.md).

Resumo:

| | Pronto para jogar ([itch.io](https://felikeka.itch.io/fury-of-the-small)) | A partir do código |
|---|---|---|
| Windows | `FuryOfTheSmall-Setup.exe` | `install\install.bat` |
| Linux | `FuryOfTheSmall-x86_64.AppImage` | `bash install/install.sh` |

## Dependências

O jogo pronto do [itch.io](https://felikeka.itch.io/fury-of-the-small) já vem com tudo.

Para compilar no Linux:

- gcc, make, pkg-config
- SDL2, SDL2_ttf, SDL2_image e SDL2_mixer (pacotes de desenvolvimento)
- Python 3.10 a 3.14 com numpy e torch (versão CPU)

O `install/install.sh` instala o que faltar. A lista completa está em [install/requisitos.txt](install/requisitos.txt).

No Windows, o `install\install.bat` baixa uma cópia portátil de Python, compilador (GCC) e SDL2 para a pasta `deps` do projeto. Nada é instalado fora dessa pasta. O Controle Inteligente de Aplicativos do Windows precisa estar desligado para compilar.

## Organização do código

| Pasta | Conteúdo |
|---|---|
| `src/core/` | início do jogo, loop principal, cenas, janela, memória e entrada |
| `src/platform/` | o que muda entre Windows e Linux, e leitura de arquivos |
| `src/ai/` | comunicação com a IA em Python |
| `src/data/` | leitura de JSON e INI, tabelas de unidades e carregamento dos exércitos |
| `src/simulation/` | soldados, batalhões, generais, combate, moral, cansaço e formações |
| `src/battle/` | tela da batalha: campo, painel, controles, câmera e resultado |
| `src/graphics/` | sprites, animações e cenário |
| `src/battleplan/` | mesa de guerra, onde os generais são posicionados |
| `src/campaign/` | campanha, mapa de fases, recompensas, inventário e jogos salvos |
| `src/ui/` | menus, painéis, textos, som e configurações |
| `src/tutorial/` | tutorial |
| `src/unused/` | código antigo que não é compilado |
| `data/` | exército inicial e dados do tutorial |
| `Makefile` | compilação |
| `python/` | IA que comanda os exércitos e o código de treinamento |
| `checkpoints/` | rede neural treinada usada pelo jogo |
| `assets/` | sprites, sons e fontes |
| `docs/` | GDD e o passo a passo para rodar o jogo |
| `install/` | scripts para compilar e instalar a partir do código |
| `packaging/` | scripts que geram o instalador do Windows e o AppImage do Linux |
| `windows/` | ícone e manifesto do executável do Windows |

## Créditos

- Sprites: Tiny RPG Character Asset Pack, de Zerie (zerie.itch.io)
- Música do menu e da batalha: feitas para o jogo
- Efeitos sonoros: Pixabay (lolo_s, existentialtaco, Dragon Studio, freesound_community)
- Fontes: DejaVu
- Bibliotecas: SDL2, SDL2_ttf, SDL2_image, SDL2_mixer, FreeType, HarfBuzz, Python, PyTorch, NumPy

Partes deste software são copyright (C) The FreeType Project (www.freetype.org). Todos os direitos reservados.

## Licença

O código, a rede treinada e a documentação estão sob a licença 0BSD (veja [LICENSE](LICENSE)): qualquer pessoa pode usar, copiar, modificar e distribuir, para qualquer fim, sem precisar pedir ou dar crédito. Os sprites, efeitos sonoros e fontes continuam com as licenças dos seus autores.
