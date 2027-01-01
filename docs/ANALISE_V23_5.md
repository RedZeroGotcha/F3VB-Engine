# Análise do v23.5: o Vault inteiro e o que faltou do v23.4

Pedido do autor (26/11 21:40 e 27/11 09:02): portas, computadores, motores, scripts, "tudo do Vault", o que faltou do v23.4, o mais
fiel possível à demo original, depurando os arquivos e a VM originais.

## Como foi conferido
- **Demo original no Wine, começando direto no Vault.** Um `Override/sys.ini` na cópia da sandbox troca o `Start map` para
  `00_04_Tutorial_Vault.map`; a pasta do autor não é tocada. O jogador foi levado até a prateleira, o inventário, as portas e o
  computador.
- **Scripts originais desmontados** (`f3vb amxdis`):
  - `Player.amx`;
  - `00_TutorialGenerator01.amx`;
  - `00_TutorialGeneratorRoomDoor01.amx`;
  - `00_TutorialDefault_VaultDoor.amx`;
  - `00_TutorialComputer01.amx`.
- **Teste novo `F3VB_VAULTTEST=1`:** passa por cada objeto do mapa com o clique de verdade (mouse na caixa do modelo projetada →
  `gameplay_click`) e depois refaz o caminho do jogador. Resultado: 22 verificações, `logs/autoteste_vault.txt`.

## O que estava errado e foi corrigido

### 1. As portas do Vault pareciam sempre abertas (a folha da porta não aparecia)
São duas causas juntas.

**Escala da malha.** O modelo `DS_Vault13_Doors{1}Door01` tem 2 juntas paradas na origem, então o `guess_mesh_scale` não tinha
medida e aplicava 100/1024. A folha ficava 10 vezes menor (0,6 x 0,8 unidades). Agora, com o esqueleto parado, quem decide é a
malha: se com 100/1024 ela ficaria menor que 2,5 unidades, ela já está na escala crua (1,0), como os props v3.

**Alfa da textura.** A textura `VL_Vault13_Door` tem alfa 0, e o desenho dos modelos cortava pelo alfa em 0,5. No D3D do
original, só os materiais `*IMAGE_ALPHA*` recortam (cabelo, barba). Os outros (`BASE_2X` etc.) agora ignoram o alfa da textura.

Resultado: os painéis das portas fechadas aparecem como no original. A caixa de clique e o bloqueio da porta fechada também
passaram a ter o tamanho certo (6 x 8 unidades).

### 2. Clique nas portas e nos objetos
- Antes, o clique só pegava uma coluna estreita em volta da origem do modelo. Agora vale a caixa inteira do modelo projetada
  na tela.
- **Porta do elevador:** no original, a porta sem script com clipe de abrir abre no clique (conferido no Wine). O F3VB só
  aceitava portas com script.

### 3. Kits na mão: o caminho do original pelo Player.amx
Pelos scripts desmontados, o caminho do original é este:
1. O objeto (gerador ou porta) recebe `UseSkill(quem usa, perícia)` e manda a **mensagem 2 para quem usou**.
2. O `OnMessage` do `Player.amx` confere `IsItemEquipped` com um dos três kits:
   - `KitsTool_Kit.ITM` (perícia tipo 1);
   - `KitsFirst_Aid_Kit.ITM` (tipo 2);
   - `KitsSecurity_Kit.ITM` (tipo 3).
3. Se o kit não está na mão, mostra 845, 847 ou 846 com `DisplayStringRef(…, 255, 0, 0)`, em vermelho.
4. Se está, responde a mensagem 3 ao objeto, que então age.

Antes o F3VB pulava o `Player.amx`: o gerador consertava sem kit, e a porta só pedia o kit no inventário. Agora:
- o `Player.amx` da demo é ligado ao jogador (só o `OnMessage`);
- `IsItemEquipped` confere as mãos, a cabeça e o corpo;
- os kits podem ir para a mão: clicar duas vezes coloca na mão 2.

Os nomes dos itens nos scripts juntam a pasta e o arquivo ("KitsTool_Kit.ITM"); a comparação é feita só por letras e números.

### 4. Itens da prateleira
O original mostra 3 itens: Power Helmet, Security Kit e Tool Kit. É a lista **da instância no mapa**. O protótipo tem 11, que era
o que o F3VB mostrava. Agora a lista do mapa manda e, se o mapa não tiver lista, vale a do protótipo. O título é "Storage Shelf",
o nome do `.stf`, como no original.

### 5. Computador sumindo
O computador (e o gerador, a prateleira...) não era desenhado fora do disco de luz do jogador. No original os objetos continuam
no mapa, só mais escuros; só personagens somem no escuro.

### 6. Cursor
Como no original:
- `UseCursor` (mão) em cima de objetos usáveis;
- `PickupCursor` em cima de itens no chão.

## O caminho completo do Vault (teste e original)

| passo | o que acontece |
|---|---|
| prateleira | 3 itens; Take All |
| gerador, sem kit na mão | "You must have a Tool Kit equipped." (vermelho) |
| gerador, Tool Kit na mão | "You successfully repair the malfunctioning generator." O script manda a mensagem 20 a todos (`MatchEntity("*")` + `A_SendMessage`) e o computador recebe energia ("Powering Up") |
| computador | antes do gerador: "Needs Power"; depois: "You successfully activate the vault's life support system." |
| porta do gerador, sem kit | "You must have a Security Kit equipped." |
| porta do gerador, Security Kit na mão | "You unlocked the door." (branco) e a porta abre |
| 8 portas Door01 | abrem e fecham pelo script (`00_TutorialDefault_VaultDoor`) |
| elevador | a porta abre e o gatilho leva a Junktown |
| porta do Supervisor | ver abaixo |

**Porta do Supervisor (`DS_VaultOverseer_Door01`):** não tem script, e o modelo não tem clipe de abrir (nenhum `.gr2` de
abertura nos dados). Nos dados da demo ela não abre. O F3VB a deixa fechada e mostra o nome e o Look.

## Pendências do v23.4 resolvidas aqui

### Fogo dos carros
Comparado lado a lado com o original no Wine, no carro de Junktown. Duas correções:
- **Limite de partículas.** O `MaxParticles` do `.veg` é o limite do sistema sempre: 50 no fogo, em vez de um teto de 600. O
  fogo grande tinha cerca de 150 partículas somando e virava uma bola amarela-branca; agora fica laranja, e dá para ver o carro.
- **Altura dos decalques do chão** (`heat_mark` e `burn_mark`): agora são postos no chão sob o efeito. Antes iam para a
  superfície mais alta, o teto do carro, e o anel brilhante ficava por cima dele.

Os fogos médio e do barril já conferiam com o original.

### Linha vermelha de dano
Na demo rodando no Wine, o jogador levou dano do fogo e dos insurgentes sem nenhuma linha no registro. O vídeo do walkthrough
mostra a linha. A linha ficou, porque o autor pediu, e `DamageLog=0` no `.ini` desliga.

### Resistências
O original no Wine mostra "-0%" de novo na criação de personagem; a conferência do v23.3 vale.

### OpenGL no PC do autor
Continua dependendo do log com `GLDebug=1` (ver ANALISE_V23_4.md).

### Android
`libf3vb.so` compila e linka. O APK no aparelho depende do build do autor.
