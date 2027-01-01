# Análise do v23.3: o jogo original rodando no Wine, compressão de texturas e o erro do MSVC (23/11/2026)

Este documento junta o que foi **medido no jogo original** (o `F3.exe` da demo rodando no Wine, nesta máquina de testes, nunca no PC do
autor) e o que mudou no F3VB por causa disso. Cada item diz como foi medido e onde ficou no código. **HIPÓTESE** marca o que não deu
para provar.

---------------------------------------------------------------------------------------------------------------------------------------
## 1. Como o original foi testado (método)
- Wine 9 com área de trabalho virtual (`wine explorer /desktop=vb,1280x800 F3.exe`), janela do jogo 800×600 em 32 bits, filmes de abertura
  desligados no `F3.ini` (cópia de segurança do original guardada antes).
- O Wine desta máquina quebra com o ambiente grande da sessão: roda com `env -i` (só `HOME`, `PATH`, `DISPLAY`).
- O jogo lê o mouse por movimento **relativo** (XTest): o cursor é levado com `mousemove_relative`, e os cliques são **segurados** 0,6–2 s
  (o original roda devagar no software e perde cliques curtos).
- Cada passo vira um print (`import` da janela) que foi **lido** antes do próximo passo.
- Teclas do original (`F3.ini [Keys]`): `Home` = CameraReset, `Left/Right` = girar a câmera, `Up/Down` = subir/descer a câmera, crase = console.

O que não deu para fazer (e por quê) está na seção 9.

---------------------------------------------------------------------------------------------------------------------------------------
## 2. Perícias, atributos derivados e idade (criação de personagem)
Variei **um atributo por vez** (1, 5 e 10) e li a coluna Total de cada perícia.

| Perícia | Fórmula medida (bônus sobre a Base) | Antes no F3VB |
|---|---|---|
| Firearms, Melee | +50 fixo (não muda com nenhum atributo) | 10×AG (dava 200 em vez de 150 com AG 10) |
| Unarmed | 2×ST + EN | |
| Barter, Persuasion | 3×CH | |
| Deception | 2×CH + IN | |
| Mechanics, Medic | 2×IN + PE | |
| Outdoorsman | 2×PE + EN | |
| Science | 3×IN | |
| Security, Sneak | 2×PE + AG | |
| Steal | PE + 2×AG | |
| (LK) | não entra em nenhuma perícia | |
| Marcar (tag) | +20 | |

Derivados conferidos: AP 20+AG; Carga 25+25×ST; Sequência 2×PE; Crítico LK%; Cura EN; Dano corpo a corpo +ST; Alcance de percepção
40+3×PE; Taxa de perícia 5+2×IN /1; Arremesso 3×ST; resistências "-0%". Idade padrão 21.

Código: `Character::skill_bonus()` e `derived()` em `chargen.cpp`; teste `test_ui` (bloco "medido no original").

**Conflito com um print antigo** (`test_v21`, caso "AG/LK 6"): o print mostra Firearms/Melee 140 com AG e LK em 6; a medição no Wine dá
130 com AG 1, 5 ou 10 e LK 1 ou 10. Ver a seção 10 (conferido de novo no original).

---------------------------------------------------------------------------------------------------------------------------------------
## 3. Câmera do começo do jogo
Print do original logo depois do DONE da criação de personagem (Junktown), comparado com o F3VB:
- **Azimute 0.** O meio-fio e a rua ficam ABAIXO do jogador, o semáforo à direita do poste, o latão à direita do semáforo. O F3VB usava o
  ângulo do ponto de entrada (π = 180°) e mostrava tudo girado 180°.
- **Alvo = o jogador**, no meio da janela.
- **Fora do mapa é preto.** O F3VB empurrava a câmera para dentro do mapa (a "pegada" da tela cabendo na geometria) e pintava o fundo com
  a cor A do cabeçalho do mapa (hipótese antiga), que aparecia como faixa azul-acinzentada e areia no alto da tela.
- **A câmera do original NÃO segue o jogador.** Andando, o jogador sai da tela; `Home` (CameraReset) centra nele de novo. Girar
  (`Left`/`Right`) gira em volta do alvo, sem recentrar. A rolagem pela borda e pelo teclado numérico não respondeu no Wine (**HIPÓTESE**:
  o tutorial trava a rolagem, ou o Wine não entrega a tecla segurada).

Mudanças:
- `place_camera_at_start()`: azimute 0 e alvo no jogador (`CameraStyle=original`, o padrão).
- `clamp_camera()`: no estilo original não empurra a pegada para dentro do mapa (o estilo `f3vb` continua como era).
- `set_3d()`: no mapa do jogo o fundo é preto; a névoa de guerra também escurece os translúcidos da borda (`draw_geometry_only(true)`).
- `Home` centra a câmera no jogador (antes só voltava o giro).
- `CameraFollow` continua 1 por padrão (comodidade do F3VB); a descrição no `.ini` diz que 0 é como o original.
- Autoteste: "camera do comeco como o original: azimute 0, alvo no jogador".

---------------------------------------------------------------------------------------------------------------------------------------
## 4. Interface: o que o original mostra
| Coisa | Original (print) | F3VB v23.3 |
|---|---|---|
| Nome ao passar o mouse | Caixa escura translúcida, texto branco, ao lado do cursor; nome do protótipo (`GENT[0]`, "GMC Soldier" no Armstrong, stf 427) | igual |
| Fala no mundo | Caixa escura translúcida com texto branco acima da cabeça; **não** vai para o registro | igual (a fala saiu do registro) |
| Registro | Ações do jogador em verde (0,255,0); "-Welcome to Fallout" e textos de script em branco | igual (autoteste confere) |
| Morte de NPC | Não escreve nada no registro | a linha "died." saiu |
| Número de dano | Vermelho, flutuando acima de quem apanhou | já era assim |
| Menu de contexto | Caixa preta, borda cinza fina, texto branco (Talk/Look/Inv/Skill/Cancel) | igual |
| Diálogo | Opções brancas, amarelas com o mouse; os códigos `{c...}` não aparecem; o cabeçalho do original mostra "NPC Name"/"PC Name" | opções iguais; mantivemos os nomes de verdade no cabeçalho (o original mostra o texto provisório) |
| Inventário | "Head: None", "Hand2: Unarmed", "Damage 1-2", "Range: -/-", "Ammo: -/-"; Cattle Prod "12-20 Elec, Range 6, Ammo 20/20", peso 0; "Total Weight 0/150" | igual |
| Perícias marcadas | Desenhadas em (123,149,155) | igual |
| "OPTIONAL TRAITS" | O título aparece inteiro sobre a aba marrom; sem a faixa cinza de cima e sem setas de rolar (os 16 traços cabem) | era coberto pela moldura cinza do `winTraits`; agora igual |
| "AGE 21" | O original corta o texto ("AGE 2") | mantido inteiro (o corte é defeito do original) |
| Pesos dos itens | `GENT[5]` é 0 em todos os itens, menos a Minigun (70); o original mostra peso 0 | igual (o dado é 0 mesmo) |

---------------------------------------------------------------------------------------------------------------------------------------
## 5. Fogo (tamanho das chamas)
**Fogo médio do tambor** (`FX_FireMedium_01`, perto de (82, 2, 150) no Junktown), visto no original e no F3VB no mesmo lugar e com a
mesma escala na tela (medida pelo pneu ao lado):
- largura da chama: original ≈ 55 px, F3VB ≈ 37 px (no print 2×);
- altura: original ≈ 80 px, F3VB ≈ 92 px; corrigindo a diferença de inclinação da câmera (o original estava mais de cima), ≈ 67 px.

Conclusão: o tamanho bate dentro de ~±30%. A hipótese antiga ("as partículas estão ×10 grandes demais") está **errada**: um erro de ×10
apareceria como chama 10 vezes maior. A unidade ×10 do VEG (tamanho, velocidade, aceleração) está certa. O original tem um brilho
laranja forte no tambor e no chão em volta (a luz do efeito).

**Carro em chamas** (`FX_FireExtraLarge_01`): segue as mesmas regras com partículas de 2–6 unidades (o dobro do fogo médio), luz de alcance
15. **Não consegui ver no original** (seção 9). Pelo dado, o fogo do carro é cerca de 2× o do tambor.

**Tocha** (`FX_FireTorch_01`): partículas de 0,3–0,5 unidade e luz de alcance 0,4: uma chama pequena. Também não vista no original.

**Lança-chamas** (visto no original durante um combate): jato amarelo com borda laranja, ~100 px de comprimento e ~40 px de largura na
janela 800×600, e brilho no chão.

---------------------------------------------------------------------------------------------------------------------------------------
## 6. Combate visto no original
- Um insurgente vermelho ataca o jogador perto do tambor em chamas: a vida caiu 100 → 77 → … → 30 → 14 → 0 (cerca de 15–23 por golpe).
- O número de dano aparece em vermelho acima do alvo ("5" num golpe do jogador desarmado).
- Na morte do jogador o mundo continua desenhado; nada é escrito no registro além das ações.
- Armstrong morreu com cerca de 3 golpes do Cattle Prod (teste do v23.2).

---------------------------------------------------------------------------------------------------------------------------------------
## 7. Compressão de texturas (novo)
A demo guarda as texturas em TGA sem compressão. Até o v23.2 tudo subia como RGBA8: 240,9 MB na placa para todas as texturas da demo.

**Regra (pedida pelo autor):**
- **Android** (OpenGL ES 3.2 e Vulkan): **ASTC 4×4**, que toda GPU Android tem.
- **PC** (Windows: OpenGL 4.6 / Vulkan / Direct3D 12; Linux: OpenGL 4.6 / OpenGL ES / Vulkan): **BC1** (opaca) e **BC3** (com alfa).
  ASTC não é usado no PC (o Direct3D 12 nem tem ASTC, e as placas de PC não têm na prática).
- A placa sem o formato, ou `TextureCompression=off`: RGBA8, como antes.

**Codificadores próprios** (`texcomp.cpp`, sem biblioteca de terceiros, nada baixado na compilação):
- BC1: pontas por PCA, refino por mínimos quadrados, modo de 4 cores.
- BC3: bloco de alfa de 8 valores + bloco de cor BC1.
- ASTC 4×4, uma partição, só modos de bits puros: opaca CEM 8 com pesos de 3 bits; com alfa CEM 12 com pesos de 2 bits; pontas de 8 bits.
- Imagens grandes usam várias threads.
- Conferência: decodificador próprio e o decodificador independente `texture2ddecoder` (pip, usado **só** no teste, não vai no pacote):
  diferença máxima de 1 nível. PSNR médio nas texturas da demo: BC1 40,9 dB, ASTC 45 dB.
- Memória: 240,9 MB → BCn ~34–47 MB, ASTC 60,3 MB.

Backends: OpenGL (`GL_EXT_texture_compression_s3tc` / ES 3.2 ou `KHR_texture_compression_astc_ldr`), Vulkan (recursos
`textureCompressionBC` / `textureCompressionASTC_LDR` ligados na criação do dispositivo + conferência do formato), Direct3D 12 (BC1/BC3,
com a "pegada" alinhada a 4). A interface continua RGBA8.

Opção do menu: "Texture compression: On (BC1/BC3) / Off (RGBA8)" no PC; "On (ASTC 4×4) / Off" no Android. `F3VB_TEST_ASTC=1` existe **só
para o autoteste** exercitar no Linux (OpenGL ES da Mesa) o mesmo caminho do Android.

---------------------------------------------------------------------------------------------------------------------------------------
## 8. Erro do MSVC (C2589 em `test_v23_1`)
O `windows.h` do SDK define as macros `min`/`max`, que quebram `std::min`/`std::max`. O compilador cruzado (zig/mingw) não define essas
macros, por isso o erro não aparecia aqui.
- Correção: `NOMINMAX` antes de todo `#include <windows.h>` e `add_compile_definitions(NOMINMAX)` no CMake do MSVC.
- Para pegar isso aqui: `tools/wincross/sim/windows.h` imita o SDK (define `min`/`max` sem `NOMINMAX`), e
  `tools/wincross/checar_windows.sh` compila os 99 alvos para Windows com ele.
- Teste `tools/py/tests/test_windows_headers.py`: todo `windows.h` precisa do `NOMINMAX` antes.

---------------------------------------------------------------------------------------------------------------------------------------
## 9. O que não deu para ver no original (e por quê)
- **Carro em chamas e tocha do Vault.** Três tentativas de andar até o carro: (1) o jogador morreu para um insurgente perto do tambor;
  (2) o jogo travou (100% de CPU, tela parada) quando o jogador chegou perto do insurgente com o Armstrong vivo; (3) por outro caminho, o
  `F3.exe` fechou com erro do Wine ("encountered a serious problem") no meio de um combate com lança-chamas. Fica a comparação do fogo
  médio (seção 5), que usa as mesmas regras.
- **Rolagem da câmera** pela borda e pelo teclado numérico: sem resposta no Wine.
- **Rajada, tiro mirado ×2 e AP da recarga**: não houve arma de fogo na mão do jogador nas sessões do original; continuam **HIPÓTESE**
  (documentadas no v23.2).

---------------------------------------------------------------------------------------------------------------------------------------
## 10. Conferência final das perícias com AG e LK em 6
Conferido de novo no original (24/11, Wine): AG 6, LK 6, o resto 5, sem marcar nada → Firearms **130**, Melee **130**, Security 16,
Sneak 16, Steal 17. O print antigo do caso "AG/LK 6" (Firearms/Melee 140) não bate com o jogo; o `test_v21` agora usa 130.
O caso 4 do `test_v21` era um print do **próprio F3VB v21** (fórmulas antigas), não do original: os valores agora vêm das fórmulas
medidas. Também visto: marcar uma perícia soma +20 na coluna **Base** (Firearms Base 80 → 100, Total 150), igual ao F3VB.

O original também não deixa sair da criação sem gastar todos os pontos e marcar 3 perícias ("You must spend all character points and
tag skills before starting the game!"); o F3VB já faz o mesmo.

---------------------------------------------------------------------------------------------------------------------------------------
## 11. Pip-Boy (refeito como o original)
Prints do original (Wine, 23/11) de cada tela:
- **Ao abrir:** as duas telas com o logo "Lil-Pip 3000", sem texto. Data **18 OCT 2253** e hora **13:13 PST** nos dígitos
  (`f3_digit_N.tga`, `f3_month10.tga`).
- **ALARM:** "ALARM CLOCK", "Health: 100/100" no meio, 8 opções de descanso à esquerda e 6 à direita (textos 390–405).
- **TASKS:** "AREA:" / "Area 0"; escolhida a área: "OPEN TASKS:" / "Reach the Vault Entrance"; escolhida a tarefa: as entradas
  do diário na tela de cima ("Corporal Armstrong told me that we need to reach the entrance to the vault. ...").
- **MAPS:** "AREA:" / "Area 0"; ADD NOTE, EDIT NOTE, DELETE NOTE, ZOOM IN, ZOOM OUT (cinza até escolher o mapa, verde depois);
  "MAP:" / "<unnamed map 1>"; "FULL MAP MODE" no canto da tela de cima.
  - **O mapa automático da demo não tem imagem do terreno:** fundo verde-escuro da tela, o que o jogador já viu em **preto** (disco
    de borda suave), um **trapézio vermelho** (o que a câmera mostra), o quadrado **"1"** (o jogador) e um ponto verde (no F3VB:
    personagens à vista, **HIPÓTESE**). ZOOM IN aproxima cerca de 2×.
- **DOWNLOADS:** "HOLODISCS:" / "Holodisc 1" … "Holodisc 5"; a coluna da direita fica vazia.
- O escolhido fica **azul** com "*" à esquerda; as linhas ficam ~24 pontos para dentro.
- "Area %d", "Holodisc %d" e "<unnamed map %d>" estão no próprio `F3.exe`, não no `.stf`.

No F3VB: cada modo usa a sua janela do `PipBoy.int` (`winAlarm`, `winTasks1`, `winMaps1a`/`winMaps2`, `winDownloads1`); as outras ficam
escondidas. Descansar ainda não passa o tempo, as notas do mapa não existem e os holodiscos não tocam (a demo não tem nenhum).
Autoteste: "Pip-Boy como o original".

---------------------------------------------------------------------------------------------------------------------------------------
## 12. Sobras do v23.2 terminadas
- **Porta fechada bloqueia o caminho.** A grade `.col` do mapa não tem as portas. Cada porta fechada vira um retângulo do próprio modelo
  (a caixa da pose de bind, girada e escalada como no desenho) que o `Ground` usa no andar e no A*. Aberta, libera.
  Autoteste: "Vault: porta …: fechada bloqueia o caminho, aberta libera".
- **Largar no chão** ("Drop to world", lixeira do inventário). O item vai para um monte aos pés do jogador, com o modelo do próprio
  item. Clicar no monte abre a janela Container ("On the ground") para pegar de volta. Autoteste: "largou … no chão … pegou de volta".
- **Mapa da área:** é o mapa automático do Pip-Boy (seção 11). A demo não tem outra tela de mapa.
- **Linha vermelha no registro:** não apareceu em nenhuma das sessões no original (criação, conversa, combate corpo a corpo, morte do
  jogador). Continua sem cor vermelha no F3VB.

---------------------------------------------------------------------------------------------------------------------------------------
## 13. Sombras diferentes no Vulkan (corrigido)
No mesmo lugar do Vault, o Vulkan desenhava as sombras em outros lugares que o OpenGL (o corredor escuro em vez da parede da esquerda).
Causa: o shader do Vulkan invertia o `uv.y` ao ler a imagem de sombra, copiando o Direct3D 12. No Vulkan o NDC y=-1 cai na linha 0 da
imagem e o v=0 da textura também é a linha 0, igual ao OpenGL; só no Direct3D 12 (NDC y=+1 em cima) a inversão é necessária.
Tirada a inversão (`shaders_glsl.h`, SPIR-V gerado de novo com `viewer/tools/gerar_spirv.sh`), os prints do OpenGL e do Vulkan ficam
iguais. Vale também para o Vulkan do Android.
