#include "tutorial_script_portuguese.h"
#include <stdbool.h>

#define STEP_COUNT(steps) (sizeof(steps) / sizeof((steps)[0]))

const char *const tutorial_speaker_portuguese = "Sargento Aldric, dos Guardas";

static const TutorialStep stage_intro[] = {
    {TUTORIAL_WAIT_READ, TUTORIAL_TARGET_NONE, TUTORIAL_BOX_TOP,
        "Bem-vindo, comandante. Sou o Sargento Aldric, dos Guardas. Antes de você liderar uma campanha de verdade, vou te guiar por uma batalha de treino.", {{0}}},
    {TUTORIAL_WAIT_READ, TUTORIAL_TARGET_STAGE_CURRENT, TUTORIAL_BOX_TOP,
        "Este é o mapa da campanha. Cada caixa é uma batalha, e vencer uma libera a próxima. A caixa brilhante é onde lutamos hoje.", {{0}}},
    {TUTORIAL_WAIT_CHOICE, TUTORIAL_TARGET_NONE, TUTORIAL_BOX_TOP,
        "Agora a parte importante: você posiciona seus generais, e depois os dois exércitos lutam sozinhos. Sua habilidade está no plano, não em gritar ordens no meio da batalha. Pronto?",
        {{"Pronto", "Ótimo. Não vamos deixar o inimigo esperando."},
         {"Quem luta por mim?", "Cada general lidera um batalhão de cinquenta homens. Os dois exércitos são comandados pela mesma mente experiente, então é o seu plano que decide a batalha."}}},
    {TUTORIAL_WAIT_SCENE_CHANGE, TUTORIAL_TARGET_STAGE_CURRENT, TUTORIAL_BOX_TOP,
        "Clique na fase brilhante para planejar a batalha.", {{0}}}
};

static const TutorialStep deploy[] = {
    {TUTORIAL_WAIT_READ, TUTORIAL_TARGET_PLAN_PLAYER_GRID, TUTORIAL_BOX_BOTTOM,
        "Esta é a mesa de guerra. A grade da esquerda é o seu lado do campo. Cada quadrado é um lugar onde um general e seu batalhão começam a batalha.", {{0}}},
    {TUTORIAL_WAIT_READ, TUTORIAL_TARGET_PLAN_ENEMY_GRID, TUTORIAL_BOX_BOTTOM,
        "À direita está o inimigo. Você sempre vê a formação dele antes de posicionar a sua, então aproveite.", {{0}}},
    {TUTORIAL_WAIT_READ, TUTORIAL_TARGET_PLAN_PLAYER_HEADER, TUTORIAL_BOX_MIDDLE,
        "Você precisa posicionar exatamente o mesmo número de generais que o inimigo. Este contador mostra quantos você já posicionou.", {{0}}},
    {TUTORIAL_WAIT_GENERAL_PLACED, TUTORIAL_TARGET_PLAN_RESERVES, TUTORIAL_BOX_MIDDLE,
        "Seus generais esperam nas reservas, na parte de baixo da tela. Clique e segure um deles, depois arraste-o para um quadrado da sua grade.", {{0}}},
    {TUTORIAL_WAIT_GENERAL_INSPECTED, TUTORIAL_TARGET_PLAN_PLAYER_GRID, TUTORIAL_BOX_TOP,
        "Bem posicionado. Agora clique uma vez em um general, sem segurar, para ver seus atributos.", {{0}}},
    {TUTORIAL_WAIT_READ, TUTORIAL_TARGET_PLAN_STATS, TUTORIAL_BOX_TOP,
        "Estes são os números do batalhão. Repare nas características embaixo: tropas anti grande causam metade a mais de dano na cavalaria, perfura armadura ignora metade da armadura, e escudos bloqueiam flechas vindas da frente.", {{0}}},
    {TUTORIAL_WAIT_READ, TUTORIAL_TARGET_PLAN_ENEMY_GRID, TUTORIAL_BOX_BOTTOM,
        "Você também pode clicar nos generais inimigos. Clique no mesmo general de novo ou pressione Esc para fechar o painel.", {{0}}},
    {TUTORIAL_WAIT_READ, TUTORIAL_TARGET_PLAN_RESERVES, TUTORIAL_BOX_MIDDLE,
        "Para mover um general, arraste-o para outro quadrado. Arraste-o de volta para as reservas para tirá-lo do campo.", {{0}}},
    {TUTORIAL_WAIT_ARMY_READY, TUTORIAL_TARGET_PLAN_PLAYER_HEADER, TUTORIAL_BOX_BOTTOM,
        "Agora posicione o resto do seu exército até o contador igualar o do inimigo.", {{0}}},
    {TUTORIAL_WAIT_SCENE_CHANGE, TUTORIAL_TARGET_PLAN_START_BUTTON, TUTORIAL_BOX_BOTTOM,
        "Seu exército está pronto. Pressione Iniciar batalha, no canto inferior direito, para começar.", {{0}}}
};

static const TutorialStep deploy_retry[] = {
    {TUTORIAL_WAIT_READ, TUTORIAL_TARGET_PLAN_ENEMY_GRID, TUTORIAL_BOX_BOTTOM,
        "Mesmo inimigo, mesma formação. Pense no que nos derrotou e posicione seus generais para responder a isso.", {{0}}},
    {TUTORIAL_WAIT_SCENE_CHANGE, TUTORIAL_TARGET_NONE, TUTORIAL_BOX_TOP,
        "Posicione seu exército e pressione Iniciar batalha quando estiver pronto.", {{0}}}
};

static const TutorialStep battle_intro[] = {
    {TUTORIAL_WAIT_READ, TUTORIAL_TARGET_NONE, TUTORIAL_BOX_TOP,
        "Segurei a batalha para podermos conversar. Depois que ela começar, os dois exércitos lutam sozinhos. Você observa, entende a batalha e aprende para o próximo plano.", {{0}}},
    {TUTORIAL_WAIT_READ, TUTORIAL_TARGET_FIELD_POWER_BAR, TUTORIAL_BOX_TOP,
        "Este é o equilíbrio de forças: a parte da vida que cada exército ainda tem em campo. Azul é você, à esquerda, e vermelho é o inimigo, à direita.", {{0}}},
    {TUTORIAL_WAIT_READ, TUTORIAL_TARGET_FIELD_CARDS, TUTORIAL_BOX_BOTTOM,
        "Cada cartão é um dos seus batalhões, com a vida dele. Um cartão escurecido fugiu do campo ou foi aniquilado.", {{0}}},
    {TUTORIAL_WAIT_ENEMY_CARDS, TUTORIAL_TARGET_FIELD_TABS, TUTORIAL_BOX_BOTTOM,
        "Pressione Tab, ou clique na aba, para ver os cartões do inimigo.", {{0}}},
    {TUTORIAL_WAIT_CARD_SELECTED, TUTORIAL_TARGET_FIELD_CARDS, TUTORIAL_BOX_BOTTOM,
        "Clique em qualquer cartão para abrir os atributos. Clicar em um soldado no campo de batalha faz o mesmo.", {{0}}},
    {TUTORIAL_WAIT_READ, TUTORIAL_TARGET_FIELD_DETAIL, TUTORIAL_BOX_TOP,
        "Este painel mostra tudo sobre aquele batalhão, e os soldados dele ficam circulados no campo. Pressione Esc ou clique no cartão de novo para fechar.", {{0}}},
    {TUTORIAL_WAIT_READ, TUTORIAL_TARGET_NONE, TUTORIAL_BOX_TOP,
        "Mova a câmera com WASD ou as setas, segure Shift para mover mais rápido e use a roda do mouse para o zoom. Segure Q para circular cada soldado com a cor do seu exército.", {{0}}},
    {TUTORIAL_WAIT_READ, TUTORIAL_TARGET_FIELD_CONTROLS, TUTORIAL_BOX_TOP,
        "Espaço pausa e retoma a batalha. Pressione 1, 2 ou 3 para assistir na velocidade normal, dupla ou quádrupla.", {{0}}},
    {TUTORIAL_WAIT_HELP_OPENED, TUTORIAL_TARGET_NONE, TUTORIAL_BOX_TOP,
        "Você não precisa decorar nada disso. Pressione H a qualquer momento para ver todos os controles. Tente agora.", {{0}}},
    {TUTORIAL_WAIT_READ, TUTORIAL_TARGET_NONE, TUTORIAL_BOX_TOP,
        "Isso é tudo. Boa sorte, comandante. Que comece a batalha!", {{0}}}
};

static const TutorialStep battle_retry[] = {
    {TUTORIAL_WAIT_READ, TUTORIAL_TARGET_FIELD_CONTROLS, TUTORIAL_BOX_TOP,
        "Lá vamos nós de novo. Lembre-se: Espaço pausa, 1, 2 e 3 mudam a velocidade, e H mostra todos os controles.", {{0}}}
};

static const TutorialStep first_loss[] = {
    {TUTORIAL_WAIT_READ, TUTORIAL_TARGET_NONE, TUTORIAL_BOX_TOP,
        "Perdemos essa. Não se preocupe, ninguém vence todas as batalhas na primeira tentativa.", {{0}}},
    {TUTORIAL_WAIT_CHOICE, TUTORIAL_TARGET_NONE, TUTORIAL_BOX_TOP,
        "O que você acha que deu errado?",
        {{"Meu posicionamento", "Então coloque seus pontos fortes contra os pontos fracos deles. Ponha tropas anti grande onde a cavalaria deles vai investir, e mantenha os arqueiros atrás de uma linha resistente."},
         {"Eles eram mais fortes", "Eles têm tantos generais quanto nós. O que muda é quem enfrenta quem. Estude a formação deles e mude seu plano."}}},
    {TUTORIAL_WAIT_READ, TUTORIAL_TARGET_NONE, TUTORIAL_BOX_TOP,
        "Você tem mais duas tentativas. Vamos de novo.", {{0}}},
    {TUTORIAL_WAIT_SCENE_CHANGE, TUTORIAL_TARGET_STAGE_CURRENT, TUTORIAL_BOX_TOP,
        "Clique na fase para planejar sua próxima tentativa.", {{0}}}
};

static const TutorialStep second_loss[] = {
    {TUTORIAL_WAIT_READ, TUTORIAL_TARGET_NONE, TUTORIAL_BOX_TOP,
        "Outra derrota. Esse inimigo é mais duro do que parece.", {{0}}},
    {TUTORIAL_WAIT_CHOICE, TUTORIAL_TARGET_NONE, TUTORIAL_BOX_TOP,
        "Quer uma dica?",
        {{"Sim, por favor", "Deixe seus batalhões mais resistentes receberem o primeiro golpe e mantenha os frágeis fora de alcance. Depois pause e veja quem foge primeiro."},
         {"Eu me viro", "Esse é o espírito. Confie no que você viu nas últimas duas batalhas."}}},
    {TUTORIAL_WAIT_READ, TUTORIAL_TARGET_NONE, TUTORIAL_BOX_TOP,
        "Uma última tentativa. Faça valer.", {{0}}},
    {TUTORIAL_WAIT_SCENE_CHANGE, TUTORIAL_TARGET_STAGE_CURRENT, TUTORIAL_BOX_TOP,
        "Clique na fase para planejar sua tentativa final.", {{0}}}
};

static const TutorialStep farewell_won[] = {
    {TUTORIAL_WAIT_READ, TUTORIAL_TARGET_NONE, TUTORIAL_BOX_TOP,
        "Vitória! Você entendeu o inimigo e posicionou bem seus homens. Essa é toda a arte da guerra.", {{0}}},
    {TUTORIAL_WAIT_CHOICE, TUTORIAL_TARGET_NONE, TUTORIAL_BOX_TOP,
        "Como foi?",
        {{"Fácil", "Então a campanha vai combinar com você. Os inimigos de verdade não serão tão gentis."},
         {"Foi por pouco", "As vitórias apertadas são as que mais ensinam. Lembre-se do que virou a batalha."}}},
    {TUTORIAL_WAIT_READ, TUTORIAL_TARGET_NONE, TUTORIAL_BOX_TOP,
        "Os generais com quem você treinou agora são seus. Eles vão esperar nas suas reservas durante a campanha.", {{0}}},
    {TUTORIAL_WAIT_READ, TUTORIAL_TARGET_STAGE_CURRENT, TUTORIAL_BOX_TOP,
        "É aqui que eu te deixo, comandante. Dez batalhas separam você da vitória. Boa sorte lá fora.", {{0}}}
};

static const TutorialStep farewell_spared[] = {
    {TUTORIAL_WAIT_READ, TUTORIAL_TARGET_NONE, TUTORIAL_BOX_TOP,
        "Caímos de novo, mas você os segurou por tempo suficiente. Eles recuaram para lamber as feridas, e eu conto isso como uma vitória.", {{0}}},
    {TUTORIAL_WAIT_CHOICE, TUTORIAL_TARGET_NONE, TUTORIAL_BOX_TOP,
        "Como você está?",
        {{"Frustrado", "Todo comandante começa assim. Você viu como uma batalha se desenrola, e isso vale mais do que um resultado."},
         {"Pronto para mais", "Ótimo. Essa teimosia vai te levar longe."}}},
    {TUTORIAL_WAIT_READ, TUTORIAL_TARGET_NONE, TUTORIAL_BOX_TOP,
        "Os generais com quem você treinou agora são seus. Eles vão esperar nas suas reservas durante a campanha.", {{0}}},
    {TUTORIAL_WAIT_READ, TUTORIAL_TARGET_STAGE_CURRENT, TUTORIAL_BOX_TOP,
        "É aqui que eu te deixo, comandante. Dez batalhas separam você da vitória. Boa sorte lá fora.", {{0}}}
};

const TutorialChapterScript tutorial_chapters_portuguese[TUTORIAL_CHAPTER_COUNT] = {
    [TUTORIAL_CHAPTER_STAGE_INTRO] = {stage_intro, STEP_COUNT(stage_intro), false, false},
    [TUTORIAL_CHAPTER_DEPLOY] = {deploy, STEP_COUNT(deploy), false, false},
    [TUTORIAL_CHAPTER_DEPLOY_RETRY] = {deploy_retry, STEP_COUNT(deploy_retry), false, false},
    [TUTORIAL_CHAPTER_BATTLE_INTRO] = {battle_intro, STEP_COUNT(battle_intro), true, false},
    [TUTORIAL_CHAPTER_BATTLE_RETRY] = {battle_retry, STEP_COUNT(battle_retry), true, false},
    [TUTORIAL_CHAPTER_FIRST_LOSS] = {first_loss, STEP_COUNT(first_loss), false, false},
    [TUTORIAL_CHAPTER_SECOND_LOSS] = {second_loss, STEP_COUNT(second_loss), false, false},
    [TUTORIAL_CHAPTER_FAREWELL_WON] = {farewell_won, STEP_COUNT(farewell_won), false, true},
    [TUTORIAL_CHAPTER_FAREWELL_SPARED] = {farewell_spared, STEP_COUNT(farewell_spared), false, true}
};
