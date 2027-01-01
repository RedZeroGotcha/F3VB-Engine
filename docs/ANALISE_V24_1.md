# Análise do v24.1

## 1. O original no Wine
`BOS.exe` 32 bits, 800×600, numa tela virtual. O jogo foi só observado e medido; nenhum código dele foi copiado.

### Orientação do mapa (erro do v24.0)
Montei o mesmo trecho nas 4 orientações e comparei com a tela do original. A certa é:
`x da tela = (x − z) × 6`, `y da tela = −(x + z) × 3 − altura × 7,348`; o (ox, oy) do ladrilho cai na quina de **x menor e z menor**.

### Luz
- Missão 1: razão entre a tela e a arte crua = 1,00. A luz guardada no `.mis` (azul escura) não é usada de dia.
- Borda: claro na área de jogo (`lo`/`hi` do `.mis`), preto 49,5 unidades (12 m) para fora, em linha reta. Não há névoa de visão no terreno.
- Quem o esquadrão não vê (inimigo **ou neutro**) não aparece.

### Regras
| Regra | Valor |
|---|---|
| Vida, AP, AC | 15 + ST + 2·EN; 5 + AG/2; AG + armadura |
| Dano corpo a corpo, crítico, carga | máx(1, ST − 5); LK; 25 + 25·ST |
| Pontos de perícia por nível, perícia marcada | 5 + 2·IN; +20 |
| Gambling | 3·LK + 2·IN (o texto do jogo diz 5·LK; 3 fichas mostram o contrário) |
| Chance de acerto | perícia − AC; atirador agachado +5, deitado +15; alvo agachado AC +2, deitado +4; máximo 95% |
| Tiro simples, estocada, faca | 4, 4, 3 AP |
| Contínuo | com 8 AP, 1 AP a cada ~0,87 s |
| Turnos | mudar postura 2 AP por degrau; andar 1 AP a cada ~5 unidades |

A ficha mostra 18 perícias; "Speech" existe só nos textos.

### Mochila inicial
Não está em nenhum arquivo do jogo: é uma tabela do executável, por perícia marcada. Conferida com o Mick: 72 balas = 48 fixas + 24 de
Small Guns, 3 lanças, 10 pedras, faca, garrafa, granada, MP5, armadura de couro.

### Corpo pela armadura
`Item Type` da armadura + sexo = o sprite. O Mick é `TribalMale` sem armadura e `LeatherMale` com a de couro.

### Onde o sprite é desenhado
A posição da entidade é o **centro** da caixa do sprite, e o (ox, oy) do desenho cai na quina da **frente** (x e z menores). Medido lado a
lado: Hummer (caixa 21×21) 63 pixels, caixote (4×4) 12, gente (3×3) 9 = (bx + bz) / 2 × 3. O v24.0 desenhava tudo isso para cima.

### Veículos
Quadro 0 = cima-esquerda, sentido horário, 32 direções. O caminho usa a largura do carro (código nosso; a física do original é outra).

### Passo da animação
O deslocamento por quadro vale 0 nos quadros do pé no chão. Ler o quadro do meio dava velocidade 0 em `RaiderMale`, `Ghoul`, `MutantArmour`, `Humanoid` e outros corpos.

## 2. Motor
- **Animação na placa:** o vértice fica fixo; `uv1` leva 4 ossos de 6 bits e 3 pesos de 8 bits. Até 63 ossos por malha (acima disso, CPU).
  `GpuSkinning=0` volta para a CPU.
- **LOD:** colapso de arestas por erro quadrico, com os mesmos vértices. Costura de UV anda dos dois lados ou não anda. `LOD=0` desliga.
- **RenderScale no D3D12:** cena num alvo menor, ampliada por um triângulo de tela cheia; interface no tamanho da tela.
- **Cache:** um arquivo que só cresce, chave pelo conteúdo da imagem, soma de verificação, limite de 768 MB. `TextureCache=0` desliga.

| Junktown, por quadro | CPU | Placa | Placa + LOD |
|---|---|---|---|
| CPU nos personagens | 1,55 ms | 0,16 ms | 0,16 ms |
| Triângulos dos personagens | 5,4 mil | 6,1 mil | 4,1 mil |

A placa desenha um pouco mais sem LOD porque o teste de "está na tela" usa a caixa dos ossos, mais folgada.

## 3. HIPÓTESES que ficaram
Visão, peso dos alvos na IA, hostilidade, mínimo de 25% de acerto dos NPCs, recarga 2 AP e uso 3 AP, brilho da noite, horas de viagem,
direção dos veículos, vida cheia na volta da missão.
