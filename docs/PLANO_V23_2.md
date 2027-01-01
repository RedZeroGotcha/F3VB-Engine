# Plano do v23.2 — o que errei no v23.1 e o que falta (19/11/2026)

> **Situação final (20/11):** o que foi feito de cada item está em `docs/CONFERENCIA_V23_2.txt`. O que sobrou para o v24 está em
> `docs/FALTA_NO_JOGO.md`, seção 9.

Base: os 5 prints do vídeo do original que você mandou em 19/11 21:12 (porta do Vault fechada, abrindo e aberta; Junktown com o
jogador "Shaun"), mais uma conferência nova dos dados da demo, feita agora.

---------------------------------------------------------------------------------------------------------------------------------------
## 1. O que eu errei na análise (e por quê)

1. **A porta grande do Vault.** Na conferência do v23.1 escrevi que ela "não está em nenhum mapa". Errado: procurei só pelo nome do
   modelo `DS_Vault13_Doors{2}MainDoor`. A porta do seu vídeo é outra entidade: **`DS_Mesa_VEntrance`** (protótipo
   `DS_DoorsOuter_Entrance.DOR`, entidade #27 do `00_03_Tutorial_Junktown`, em x 83 z 38). O terminal ao lado é o **`DS_Mesa_Console`**
   (#23, x 95 z 38, script `00_Tutorial_Vault_Door_Console`). Você já tinha me mandado uma imagem dessa porta abrindo, e eu não a usei.
2. **O autoteste da porta passou com a porta errada.** O passo "console da Mesa: o script abriu a porta do Vault" só confere um *flag*
   (`door_open`). Ninguém olhou a imagem. Tirei um print agora: no F3VB **a engrenagem não aparece no buraco** (o buraco fica escuro, só
   com a moldura dentada). Na demo a engrenagem é cinza-clara e tem o pistão no meio; ao abrir, ela **rola para a esquerda girando**.
   Medi o modelo: é 1 malha (3.068 vértices, material `dormen1`) com 18 ossos e o clipe `DS_Mesa_VEntrance_Open_In_01` (11,67 s).
   Até os 6 s a caixa da malha não muda; no fim do clipe ela "encolhe" (x 0..0,8 → 0..0,4; z −0,6..2,1 → 0,8..2,1). Ou seja, vértices
   estão indo para o lugar errado: erro de skinning/pose de bind neste modelo (ou osso com escala/rotação lida errada).
3. **Avisos inventados no lugar dos do original.** O `F3.exe` tem os textos do registro escritos no código (achei agora com `strings`):
   `Reload!`, `You begin to sneak.`, `You stop sneaking.`, `Targeted attack on floor.`, `Targeted attack on entity.`,
   `You start to attack yourself, but think better of it.`, `You talk to yourself, but recieve no answer.`, `Out of ammo for this weapon.`
   (o print mostra exatamente "-Reload!" e "-Targeted attack on entity"). No v23.1 eu inventei "Reloaded: <munição>" e "Out of ammo.".
4. **Conferi por estado, não por imagem.** Vários "OK" do autoteste eram de estado (flag ligado, clipe escolhido). Os primeiros prints do
   Eyebot e da seleção estavam escuros/tapados e eu só percebi depois. Faltou regra: **todo evento com script precisa de print do antes e do
   depois, comparado com um print do original**.
5. **Bugs de script que passaram por várias versões:** o heap da VM não zerado (lista de perícias crescendo) e objetos "feridos" (gerador
   oferecendo Medic) só foram achados no v23.1, porque antes eu não testava o fluxo *dentro do jogo*, só no `test_world`.

---------------------------------------------------------------------------------------------------------------------------------------
## 2. v23.2 — itens (em ordem)

### A. Porta do Vault na mesa (Junktown) + terminal — PRIORIDADE
- [ ] Achar por que a engrenagem some: comparar ossos/pesos do `DS_Mesa_VEntrance` (B3D + GR2) com a pose do primeiro quadro do clipe;
      conferir escala/rotação dos 18 ossos, ossos sem peso, índices de osso > 255, vértices com 4 pesos.
- [ ] Porta **fechada** no começo (quadro 0), **abrindo** em 11,67 s (engrenagem rolando para a esquerda + pistão), **aberta** parada no
      último quadro; som `DS_Mesa_VEntrance_Open`. Fechar = clipe ao contrário (como as outras portas).
- [ ] Terminal (`DS_Mesa_Console`): seleção ciano com o mouse, "Use" no menu de contexto, o jogador anda até ele e usa (animação de usar);
      o script (`OnOpen` → `FindEntity` + `IsLocked` + `A_PlayAnim`) abre/fecha a porta. Conferir onde o terminal fica (no print do
      F3VB aparece algo branco no canto direito de cima da porta; no original, a caixa com o logo do Vault).
- [ ] Colisão: com a porta aberta o jogador entra pelo buraco (no vídeo ele passa pela engrenagem); fechada, bloqueia.
- [ ] Autoteste com 3 prints (fechada / no meio / aberta) e comparação com os seus prints; não vale mais só o flag.

### B. Textos do registro iguais ao original
- [ ] Trocar "Reloaded: ..." por `Reload!`, e "Out of ammo." pelo texto do original (`Out of ammo for this weapon.` ou a fala 3063/3064
      do `.stf`, conferir qual aparece no registro e qual é fala).
- [ ] `You begin to sneak.` / `You stop sneaking.` no botão Sneak; `Targeted attack on entity.` / `Targeted attack on floor.` ao atacar;
      `You start to attack yourself...` / `You talk to yourself...` ao clicar no próprio jogador.
- [ ] Linha vermelha no registro (no print há uma linha em vermelho): achar quando o original usa vermelho.

### C. Modos de ataque do HUD
- [ ] `BURST` (texto 349), `TARGETED` (885, tiro mirado), `RELOAD` (389) na mão da barra, AP de cada modo (o print mostra "BURST AP18").
      Hoje o F3VB mostra só o ataque simples.

### D. Varredura de todas as entidades com script da demo (achadas agora) — print do antes/depois de cada uma
| Mapa | Entidades | Conferir |
|---|---|---|
| Junktown | 15 janelas `00_Shattering_Window` | o vidro quebra com tiro (efeito `FX_GlassShatter*` + som) |
| Junktown | 6 barris `00_Exploding_Barrels` | explodem (efeito `FX_Explosion*`, dano em área) |
| Junktown | 4 cães `00_Animals_Dog_Stray01` | andar, latir, fugir/atacar |
| Junktown | insurgente com lança-chamas (`..._Flamer`) | efeito do lança-chamas (`FX_FlamerCone*`, falta desde o v23) |
| Junktown | prateleira `00_Tutorial_Junktown_Container` | o que o script faz ao abrir |
| Vault | porta do Supervisor (sem animação), porta do elevador | se o original anima / abre |
| Spelunking | 21 coiotes, 16 radescorpiões pequenos | animações, ataques, sons |
| Mainmenu | vagão `00_MainMenu_Train` | já conferido no v20 |

### E. Pendências que já estavam listadas
- [ ] Tamanho do fogo do carro / da tocha (com print do original).
- [ ] Mapa da área (`AreaMap.int`): gerar a imagem do mapa.
- [ ] Soltar item no chão, ordenar o inventário.
- [ ] Morte do jogador: no meu print de hoje (nascendo no meio do tiroteio com `--pos`) apareceu "You have died" com o boneco em pé:
      conferir a animação de morte do **jogador**.
- [ ] Metal (macOS/iOS): depois, como combinado.

---------------------------------------------------------------------------------------------------------------------------------------
## 3. Regras novas de verificação (para não repetir)
1. Toda imagem que você manda vira item na conferência, com o que mostra lido por escrito (textos do HUD/registro inclusive).
2. Nada de "não existe na demo" sem listar **todas** as entidades de **todos** os mapas (ferramenta de listagem usada hoje) e procurar
   pelo que aparece na imagem, não só pelo nome que eu imagino.
3. Evento com script = print antes/depois no autoteste, olhado por mim e comparado com o original.
4. Textos que o jogador vê: procurar primeiro no `English.stf` **e** no `F3.exe` antes de escrever um texto nosso.
