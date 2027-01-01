# Plano: o v24 foi feito; roteiro do v25 em diante

**Atualizado: 29/12/2026.** Decisão do autor (29/12): v24 = Tactics inicial + otimização; **v25 = RTX + resto do Tactics**.
O v23.7 proposto abaixo entrou no v24. O que foi feito está em `CONFERENCIA_V24.txt`. As seções numeradas são o plano de 27/11, guardado.

## Antes do v25: testes nos aparelhos do autor
- Compilar o Android (`android\build_so.bat`) e mandar o log se der erro.
- Adreno 825: HUD completo no Junktown nos perfis Phone e Weak. Galaxy A12: se abre; se fechar, mandar `logs/`.
- RTX 3050: Vulkan e D3D12, e o Tactics com a pasta da Epic.

## v25
1. **RTX (só Windows, só RTX 3050):** sombras por raio, depois oclusão, depois reflexos. Desligado por padrão.
2. **Resto do Tactics:** medir no jogo original as hipóteses de `TACTICS.md` (AP, acerto, visão, quem é inimigo); esquadrão; objetivos,
   gatilhos e falas; turnos; perícias e perks; salvar; música `.mp3`; veículos.
3. **O que o v24 não fez da otimização:** níveis de detalhe (LOD), ossos na placa, cache ASTC em disco, ritmo fixo de quadros,
   `RenderScale` no Direct3D 12.
4. **Controles:** tela para trocar teclas e botões; perfil Clássico/Moderno; base de controles do SDL.
5. **Sobras da demo:** `FALTA_NO_JOGO.md`.

**Decisões pendentes do autor:** licença do projeto, perfil de teclado padrão, repositório público.

---------------------------------------------------------------------------------------------------------------------------------
# Plano de 27/11/2026 (guardado)

Primeira versão: 24/11/2026 (base v23.3). **Atualizado: 27/11/2026, depois do v23.6** e dos testes do autor no Windows (RTX 3050),
no Android (Adreno 825) e no Galaxy A12 (PowerVR GE8320). O diagnóstico completo está em **`RELATORIO_V23_6.md`**.

**Pedidos do autor que este plano cobre:**
- v24 = **Fallout Tactics de verdade** + **RTX** (só Windows, testada na RTX 3050).
- **Android de verdade** (27/11 21:49):
  - FPS bom;
  - resolução ajustável;
  - HUD configurável com driver, temperatura, CPU e RAM;
  - controles iguais ao PC, com teclas de PC virtuais;
  - otimização para Vulkan 1.0/1.1 e GPUs fracas (Galaxy A12 a 60 FPS sem sombras em tempo real);
  - culling, LOD e validação.
- O que falta da demo, e o futuro do projeto (v25, v26…).

O autor disse (27/11 18:10): "Quando finalizar [o v23.6] e ele estiver corrigido junto com o Android a gente parte pro v24".
Os testes de hoje mostram que o **Android ainda não está bom**: 16 FPS no Adreno 825 e o A12 fecha. Por isso este plano propõe um
passo antes do v24 (seção 1). **Decisão do autor**, seção 10.

---------------------------------------------------------------------------------------------------------------------------------
## 0. Onde estamos (depois do v23.6)
| Área | Estado |
|---|---|
| Renderização | Vulkan (Windows/Linux/Android) + Direct3D 12 (Windows); OpenGL removido. ASTC 4×4 sempre no Android, BC1/BC3 no PC. |
| Jogo da demo | Menu, criação (com o painel NOME/IDADE/SEXO), Junktown, Vault inteiro (portas, kits, gerador, computador), combate, diálogos, inventário, Pip-Boy, save/load, scripts AMX, efeitos `.veg`, vídeos Bink. |
| Testes | 4 autotestes de 160 itens (Linux Vulkan, Linux+ASTC, Wine Vulkan, Wine D3D12) + teste do Vault (22) + testes de unidade e Python. |
| Windows RTX 3050 | 60 FPS em Vulkan e D3D12 (prints do autor). |
| Android Adreno 825 | **13–17 FPS** no Junktown (resolução cheia 2640×1280, MSAA 4x, PBR + sombra, sem culling). |
| Android PowerVR GE8320 | **fecha** no primeiro quadro (Vulkan 1.1.131). |
| Controles | Teclado completo; controle sem várias ações; toque com 4 botões + gestos. |
| Fallout Tactics | Leitor `.bos` + inflate próprios (v23.4); o resto não começou. |
| Licença do projeto | **Não escolhida** (decisão do autor). |

---------------------------------------------------------------------------------------------------------------------------------
## 1. v23.7 (proposta): Android e Vulkan de verdade, antes do v24
O v24 tem duas coisas grandes (Tactics e RTX). Misturar com o trabalho do Android deixaria o v24 enorme e difícil de testar.
Proposta: um **v23.7** só de Android/Vulkan/controles, que fecha a condição do autor ("corrigido junto com o Android").

### 1.1 Desempenho (todas as plataformas, foco no Android)
| # | O quê | Como | Meta / teste |
|---|---|---|---|
| P1 | **Escala de resolução** | `RenderScale` 50–100% (Setup + menu de vídeo). O backend já desenha numa imagem própria e copia para a tela: muda só o tamanho dessa imagem. | Adreno 825 a 75% |
| P2 | **Frustum culling** | caixa por lista do mapa e por entidade; testar contra a câmera e contra a luz (sombra) | contador "desenhados/total" no HUD e no log |
| P3 | **LOD** | o original não tem LOD nos modelos; o F3VB gera níveis simplificados das malhas grandes (decimação própria) e de sombra; LOD por distância para entidades e partículas | menos triângulos por quadro, imagem igual de perto |
| P4 | **Buffers fixos** | índices de cada lista do mapa num buffer da placa, enviados 1 vez; menos chamadas de desenho (juntar listas com a mesma textura) | CPU do quadro no HUD |
| P5 | **Skinning na GPU** | ossos num buffer por personagem; o shader deforma | 11 personagens sem custo de CPU |
| P6 | **Pré-rotação no Android** | swapchain com o `currentTransform` e projeção girada; refazer ao girar | tirar a rotação do compositor |
| P7 | **Perfis de gráfico** | Fraco / Celular / PC / Personalizado, escolhido pela GPU na 1ª vez (tabela em `RELATORIO_V23_6.md` 2.5) | cada perfil medido |
| P8 | **Shader "Lite"** | textura × lightmap × cor, sem PBR e sem sombra (o visual "Original (demo)") | PowerVR GE8320 |
| P9 | **Cache ASTC** | guardar as texturas já comprimidas (hoje são ~0,9 s a cada carga no celular) | 2ª carga mais rápida |
| P10 | **Ritmo de quadros** | 30/60 fixo, sem oscilar; menos calor | tempo do quadro estável |

**Metas:**
- Adreno 825: ≥ 60 FPS no Junktown (perfil Celular).
- Galaxy A12: 30 FPS estáveis, depois 60 (perfil Fraco, sem sombras em tempo real).

### 1.2 Vulkan 1.0/1.1 e aparelhos fracos (PowerVR GE8320)
| # | O quê |
|---|---|
| V1 | **Diagnóstico primeiro:** log com flush a cada linha, marcos dentro do 1º quadro, captura do sinal (SIGSEGV/SIGABRT) com a pilha no log, no Android. |
| V2 | **APK de teste com a camada de validação** (`VK_LAYER_KHRONOS_validation`, Apache-2.0) e opção "Vulkan validation" no Setup (avançado). |
| V3 | **Conferir formatos antes da cópia (blit):** `BLIT_SRC`/`BLIT_DST`/filtro linear; sem isso, cópia por triângulo de tela cheia. |
| V4 | Pools de descritores menores e sob demanda (hoje 16.384 de uma vez). |
| V5 | Shaders separados (interface, Lite, completo), em vez de um só pesado. |
| V6 | No perfil Fraco: sem MSAA, profundidade de 16/24 bits, anisotrópico desligado, sombras desligadas. |
| V7 | **Simular aparelho fraco no PC:** camada de perfis da Khronos (`VK_LAYER_KHRONOS_profiles`, perfil "Android Baseline") sobre o lavapipe/SwiftShader, forçando Vulkan 1.0/1.1 e poucas extensões. Vira mais um autoteste. |
| V8 | Tabela "o que o F3VB exige do Vulkan" no `PLATAFORMAS.md`: 1.0 + swapchain (+ maintenance1 só no 1.0); todo o resto opcional. |

### 1.3 Tela e HUD no Android (e nas 3 plataformas)
- Tela cheia imersiva e margens do recorte (o título do Setup fica embaixo da barra de status hoje).
- Escala da interface (100–200%) separada da resolução 3D.
- Setup só oferece o MSAA que a placa aceita.
- O `.ini` gravado na pasta do app até ter a permissão de arquivos.
- **HUD novo:**
  - posição (4 cantos), tamanho, em pé/deitado, opacidade;
  - API + versão do driver Vulkan (não no D3D12);
  - FPS, média, 1% low, tempo do quadro;
  - CPU do sistema e do jogo;
  - RAM do sistema e **memória do app**;
  - memória da GPU (se houver);
  - temperatura (o que cada sistema deixa ler: hwmon no Linux, bateria + margem térmica no Android, NVAPI/"?" no Windows);
  - triângulos e desenhos por quadro (para o culling).
  Detalhes em `RELATORIO_V23_6.md` 2.6.

### 1.4 Controles iguais no teclado, no controle e no toque
- Tabela única de **ações** (~40, todas as teclas do `F3.ini` + extras), `[Controls]` no `.ini`, tela **CONTROLS** para remapear.
- Conflito do **A** resolvido por perfil: "Clássico" (A = ataque, como o original) ou "Moderno" (W A S D anda).
- Controle:
  - camada com LB;
  - roda de ações;
  - base de controles do SDL (`gamecontrollerdb.txt`, zlib) para os botões trocados no Android;
  - remapeamento.
- **Toque = teclas de PC virtuais:**
  - teclas desenhadas com o mesmo rótulo e o mesmo código das teclas reais (W A S D, I, P, C, A, F, F5, F9, Esc, Espaço,
    Shift, Home, setas, PgUp/PgDn);
  - layout editável (posição, tamanho, transparência), com 2 layouts prontos;
  - joystick virtual;
  - os gestos atuais continuam.
- Autoteste: toda ação alcançável pelos 3 dispositivos.

### 1.5 Entrega do v23.7
- `CONFERENCIA_V23_7.txt` com os FPS medidos.
- **Aparelhos:** o autor testa no Adreno 825 e no A12 e manda os logs. Na sandbox: SwiftShader, lavapipe e a camada de perfis.

---------------------------------------------------------------------------------------------------------------------------------
## 2. v24: Fallout Tactics de verdade + RTX (Windows)

### 2.1 Parte A do plano de 24/11 (Vault): **feita no v23.4/v23.5**
Portas (a folha da porta, o clique e o bloqueio), os kits na mão (845/846/847 em vermelho), o gerador com Tool Kit, o computador e o
suporte de vida, a prateleira, o nome ao lado do cursor, Look, a janela de saque e as cores do registro: tudo entregue e coberto pelo
`F3VB_VAULTTEST` (22 itens). Fica no v24 só o que ainda não foi medido (seção 2.4).

### 2.2 Fallout Tactics (Parte B): análise do FreeFT e etapas
Decisão do autor (24/11, opção A): recriar com **código próprio** a partir da leitura do FreeFT (GPL-3.0), sem copiar código.
O F3VB não vira GPL. A análise técnica (de 24/11, ainda válida) está na seção 4.
**No v24:**
- **B1:** leitores `.bos`/`.zar`/`.til`/`.spr`/`.mis`.
- **B2:** visualizador do mapa isométrico.
- **B3:** personagem andando nas 3 posturas.
- Na tela Setup, escolher o jogo: Van Buren ou Tactics.

Combate, entidades das missões e som do FT: v25.
**Para testar:** os arquivos do FT do autor (pasta `core/`, só leitura).

### 2.3 RTX (só Windows, testada só na RTX 3050)
- Opção desligada por padrão; não muda o visual "Original (demo)". Linux e Android sem RTX por enquanto (pedido do autor).
- Ordem:
  1. sombras por raio (comparar com o mapa de sombra atual);
  2. oclusão ambiente;
  3. reflexos.
- API: decidir no começo do v24 entre D3D12 (DXR 1.1) e Vulkan (`VK_KHR_ray_query`). As duas existem na RTX 3050. A placa sem o
  recurso esconde a opção.
- Depende do culling/buffers fixos do v23.7: a estrutura de aceleração (BLAS/TLAS) usa os mesmos buffers fixos do mapa.

### 2.4 Sobras pequenas no v24
- Rajada, tiro mirado ×2, AP da recarga, bônus corpo a corpo: medir no Wine com arma de fogo.
- Carro e tocha em chamas: conferir no Wine.
- "UNABLE TO PATROL" no Vault (print 20:37:37) e a seleção sem nome (log): conferir no original.
- Registro de dano mais curto no celular.
- Atualizar `LICENCAS_E_DIREITOS.md` (linha do EGL/GLES) e marcar como histórico os documentos do `F3VBMapViewer`.

### 2.5 Entrega do v24
- Pasta nova `F:\F3VB Engine\M1\f3vb_24_zip\`, nomes únicos, nada sobrescrito.
- `CONFERENCIA_V24.txt` item por item.
- `ANALISE_V24.md`, `FREEFT.md`, CHANGELOG, README, licenças.
- Os mesmos testes do v23.6, mais os do FT e o da RTX (este no PC do autor, com o log).

---------------------------------------------------------------------------------------------------------------------------------
## 3. O que falta da demo do Van Buren (vai sendo feito no v24/v25)
Lista completa e atual em `FALTA_NO_JOGO.md`. Resumo:
- **Interface:**
  - mapa da área com notas (`AreaMap`/`MiniMap`/`AddNote`);
  - `Feedback.int` no lugar do aviso próprio;
  - ficha `.CRT` salva no DONE com a pergunta de sobrescrever;
  - telas de ferramenta (`EditToken`, `Debug`, `DebugTools`).
- **Efeitos:** lança-chamas, laser, explosões, vidro, faíscas, chuva.
- **Animações:** transições e mistura (o "liso" do original), variações paradas.
- **Áudio:** passos por material, sons por animação, ducking.
- **Combate:** os números da seção 2.4.
- **Mundo:** navmesh do original (pesquisa).

---------------------------------------------------------------------------------------------------------------------------------
## 4. Fallout Tactics: análise técnica do FreeFT (de 24/11, ainda válida)

### 4.1 O que é o FreeFT (analisado nos zips que você mandou e no GitHub)
- Autor: Krzysztof Jakubowski (nadult). **Licença GPL-3.0.** ~22 mil linhas de C++ (sem a parte de rede e o editor: ~15 mil).
- Usa a **libfwk** do mesmo autor (**MIT**), que hoje depende de **SDL3, Vulkan, OpenAL, FreeType, shaderc, Vorbis, zlib**, baixados por
  um gerenciador próprio na hora de compilar. O FreeFT ainda usa **mpg123** (LGPL-2.1) e **libzip** (BSD-3).
- Os `.lib` do mpg123 e do libzip que você mandou são **binários só para MSVC/Windows**: não servem para o Linux, o Android nem o
  compilador cruzado, e o F3VB não baixa nem usa binários de terceiros. **Não vou usá-los** (seção 4.4 diz o que entra no lugar).
- Rodar o FreeFT exige converter os dados do FT com o `convert` dele (`.spr`→`.sprite`, `.til`→`.tile`, `.mis`→`.xml`).
  O F3VB lê **direto** dos arquivos do FT, como já faz com a demo do Van Buren.

### 4.2 O que o FreeFT lê do Fallout Tactics (formatos)
| Arquivo do FT | Onde | O que é | Notas do FreeFT |
|---|---|---|---|
| `.bos` | `core/` | Arquivos-pacote | São **ZIP** (abertos com libzip). |
| `.spr` | `sprites/` | Personagens, itens, portas, efeitos | `<sprite>` + sequências (animações por nome, ex. `walk`, `fallback`, `recoil`) + coleções `<spranim>` + imagens `<spranim_img>` (tipo `'1'` cru, tipo `'2'` **gzip**); 4 camadas com paleta própria cada; 8 direções. |
| `.til` | `tiles/` | Ladrilhos do mapa (chão, parede, objeto, escada, teto) | `<tile>` + `<tiledata>` + imagens `<zar>`; caixa 3D (x,y,z), tipo, material (pedra, cascalho, metal...), "dá para ver através". |
| `.zar` | `gui/` e dentro de `.til`/`.spr` | Imagem com paleta e RLE | tipos `0x33`/`0x34`, paleta opcional de até 256 cores. |
| `.mis` | `campaigns/missions/...`, `missions/` | Mapa | `<world>` + **gzip**; o FreeFT só lê o `<mapManager>`: lista de `.til` + regiões com a posição de cada ladrilho. **As entidades do `.mis` (inimigos, itens, portas) ele NÃO lê.** |
| `.wav`, `.mp3` | `sound/game/`, `music/` | Sons e música | mp3 pelo mpg123. |

### 4.3 O que o FreeFT tem de gameplay (o que dá para trazer)
| Sistema | FreeFT | Observação |
|---|---|---|
| Mapa | grade de ladrilhos com caixa 3D, oclusores (teto/paredes que somem), visibilidade (névoa) | `tile_map`, `occluder_map`, `visibility` |
| Andar | navmesh por altura + caminho (`navi_map`, `navi_heightmap`, `path`) | inclui escadas |
| Personagens | 3 posturas (em pé, agachado, deitado), andar/correr, cair para trás/frente, levantar, recuo, esquiva, pegar item | `actor`, `actor_proto`, `orders/` |
| Combate | **em tempo real**: tiro simples, rajada, corte, golpe, arremesso, soco, chute; projéteis, impactos, 8 tipos de morte (buraco, cortado ao meio, eletrocutado, explodido, queimado, derretido, crivado) | `weapon`, `projectile`, `impact` |
| Itens | inventário, armas, munição, armaduras, containers | `inventory`, `container`, `item` |
| Mundo | portas (giratórias e de correr), torres (turrets), gatilhos (zona de nascer) | `door`, `turret`, `trigger` |
| IA | "cérebro" simples (atacar quem vê, perseguir) | `brain` |
| Modos | um jogador, deathmatch (rede) | rede **fora** do v24 |

**Importante — o que o FreeFT NÃO é:**
- **As regras não são as do FT original.** Vida, dano, precisão e pesos vêm de uma planilha **feita pelo autor do FreeFT**
  (`data/tables.fods`: 27 armas, 12 atores, 8 portas...), com valores simplificados (ex.: humano 100 de vida, `damage_mod` 1,5).
  Não há SPECIAL, perícias, perks, nem turnos.
- **Os inimigos e itens dos mapas** vêm de 4 mapas **montados à mão** pelo autor do FreeFT (`mission02/05/06.mod` e `Lost Vault`),
  não das missões do FT.
- Sem diálogos, sem scripts, sem luz, sem campanha.

### 4.4 Como trazer para o F3VB (proposta)
O FreeFT inteiro não entra como está: a libfwk baixa SDL3/OpenAL/etc. e não roda no nosso Android/Direct3D 12. A parte do FT vira um
**módulo do F3VB** em cima do que já temos (janela, Vulkan/D3D12, som, controle, compressão BC/ASTC, autoteste).

| Etapa | O que | Teste |
|---|---|---|
| B1 Leitores | `.bos` (ZIP: leitor próprio + **inflate próprio** pela RFC 1951), `.zar`, `.til`, `.spr` (4 camadas + paletas + gzip), `.mis` (ladrilhos) | `F3VBCheck --ft`: abre todos os arquivos do FT da sua cópia e confere contagens |
| B2 Visualizador | Mapa isométrico 2D (ladrilhos + sprites ordenados por profundidade), oclusores, câmera do FT; texturas em atlas com BC1/BC3 (PC) e ASTC (Android) | prints de cada missão |
| B3 Personagem | Personagem do jogador com sprite do FT, andar/correr, 3 posturas, caminho no navmesh | autoteste: anda de A a B em cada mapa |
| B4 Combate em tempo real | armas, projéteis, impactos, mortes, inventário, portas, containers, torres, IA simples | autoteste: mata e morre |
| B5 Entidades das missões | **ler as entidades do `.mis` do FT** (o FreeFT não faz; pesquisa nova) para ter inimigos/itens/portas das missões originais | comparar com o FT original no Wine |
| B6 Escolher o jogo | Tela de pré-configuração: "Van Buren demo" ou "Fallout Tactics", pasta do FT (GOG/Steam no Windows pelo registro, Wine/Steam no Linux, pasta no Android) | os 3 sistemas |
| B7 Som | `.wav` (já lemos), música `.mp3` (decodificador: **minimp3**, domínio público CC0, código dentro do projeto, ou próprio) | ouvir |

Sem VM e sem scripts (como você pediu). Rede (deathmatch) e o editor do FreeFT ficam fora.

**Tamanho:** B1–B3 no v24; B4–B7 no v25 (ver o roteiro, seção 8). B1 já começou no v23.4 (leitor `.bos` + inflate próprio).

### 4.5 Para testar eu preciso dos arquivos do Fallout Tactics
Não tenho o FT aqui. Preciso de uma cópia sua (GOG ou Steam), do mesmo jeito que a demo do Van Buren:
- **Pelo PC (só leitura, como combinado):** você me diz a pasta do FT instalado e eu copio a pasta `core/` para cá (sem executar nada aí).
  O limite é 400 MB por arquivo; alguns `.bos` podem passar disso — se passar, você me manda separado.
- Com o **jogo inteiro**, também consigo rodar o FT original no Wine aqui e comparar (como fiz com o Van Buren).
- Nenhum arquivo do FT entra nos pacotes (`verificar_sem_assets.py` vai procurar também `.bos/.spr/.til/.mis/.zar`).


---------------------------------------------------------------------------------------------------------------------------------
## 5. v25: a demo completa e o Tactics jogável
- **Van Buren:**
  - tudo da seção 3 (mapa da área, Feedback, ficha `.CRT`, efeitos de arma, animações de transição, números do combate, áudio);
  - Sneak e perícias completos nos 3 dispositivos.
- **Fallout Tactics:**
  - **B4** combate em tempo real (armas, projéteis, impactos, 8 mortes), inventário, portas, containers, torres, IA simples;
  - **B5** entidades das missões lidas do `.mis` (pesquisa nova, o FreeFT não faz);
  - **B6** escolha do jogo e da pasta (GOG/Steam/Android);
  - **B7** som e música (`.mp3` pelo minimp3, CC0).
- **Android:** perfis afinados com os logs da comunidade; lista de aparelhos (`APARELHOS.md`).
- **Comunidade:** repositório público (se o autor quiser), README em inglês, `CONTRIBUTING.md`, modelo de relato de erro com o log.

## 6. v26: engine moderna (sem mudar o visual original)
- **Renderização:**
  - desenho guiado pela GPU (indireto), oclusão (Hi-Z) além do frustum;
  - streaming de texturas e carregamento em segundo plano (sem tela travada);
  - upscaler espacial (AMD FSR 1, licença MIT) como opção da escala de resolução.
- **RTX:**
  - reflexos e iluminação global como opção no Windows;
  - estudar RT no Linux (Vulkan) e em Android com suporte (Adreno 8xx e Xclipse 920 têm ray query), só se o autor quiser.
- **Ferramentas:**
  - editor de mapas e entidades em cima do MAP/OBJECT BROWSER;
  - aba **MODS** do Setup funcionando (pastas de mod que substituem arquivos da demo sem tocar nela).
- **Save** com versão e compatibilidade entre versões; nuvem opcional (pasta escolhida).
- **Acessibilidade:** tamanho da fonte, cores do registro, legendas, controle só com uma mão no toque.

## 7. Depois do v26 (futuro, para decidir juntos)
- **"Play with a friend"** (o botão existe no menu da demo): cooperativo em rede local/internet, começando pelo Van Buren.
- Fallout Tactics: **scripts e campanha** (o pedido atual é só gameplay), multiplayer do FT (o FreeFT tem deathmatch).
- Van Buren além da demo: conteúdo de fãs (mapas e missões feitos com o editor), sempre sem dados de terceiros no projeto.
- Mais plataformas: Linux ARM (Raspberry Pi 5 / celulares Linux), Steam Deck (já é Linux + Vulkan; falta o perfil de controle).
  iOS/macOS só por MoltenVK (Vulkan sobre Metal), se houver interesse.
- Fallout 1/2: **fora** (decisão do autor de 24/11).

---------------------------------------------------------------------------------------------------------------------------------
## 8. Roteiro em uma tabela
| Versão | Tema | Principais itens |
|---|---|---|
| **v23.7** (proposta) | Android e Vulkan de verdade | resolução, culling, LOD, buffers fixos, skinning GPU, pré-rotação, perfis, shader Lite, PowerVR (diagnóstico + correções), HUD novo, controles unificados com teclas virtuais |
| **v24** | Fallout Tactics + RTX | FT B1–B3 (leitores, mapa, personagem), RTX no Windows (sombras → AO → reflexos), sobras do Van Buren |
| **v25** | Demo completa + Tactics jogável | FALTA_NO_JOGO inteiro, FT B4–B7, comunidade |
| **v26** | Engine moderna | GPU-driven, oclusão, streaming, FSR 1, editor, mods, saves |
| **futuro** | Juntos | cooperativo, campanha/scripts do FT, conteúdo de fãs, mais plataformas |

---------------------------------------------------------------------------------------------------------------------------------
## 9. Decisões já tomadas e pendentes (licença e escolhas do FT)

### 9.1 Licença (obrigatória) — o FreeFT é **GPL-3.0**
Hoje o F3VB está "licença a definir pelo autor" e o projeto sempre evitou GPL (`LICENCAS_E_DIREITOS.md`). Três caminhos:

| Opção | Como | Prós | Contras |
|---|---|---|---|
| **A. Código próprio** — **ESCOLHIDA (24/11)** | Uso o FreeFT só como **documentação dos formatos** (fatos: tamanhos, ordem dos campos), como fiz com o open-vanburen e o Pawn. Todo o código é escrito para o F3VB. Os valores de jogo vêm dos arquivos do **próprio FT** (pesquisa nova), não da planilha do FreeFT. | O F3VB continua com a licença que você escolher. | Mais trabalho; regras de jogo precisam de pesquisa própria. |
| **B. F3VB inteiro vira GPL-3.0** | Porto o código do FreeFT (adaptado ao F3VB), com os créditos. | Mais rápido e mais fiel ao FreeFT; os 4 mapas montados e a planilha podem vir junto. | Todo o F3VB passa a ser GPL-3 para sempre (quem distribuir tem que dar o código). As outras partes são compatíveis (FFmpeg LGPL, MIT, Apache-2.0). |
| **C. Programa separado GPL** | `F3VBTactics.exe` separado, GPL-3, usando o código do F3VB que você libera também como GPL. | O `F3VB.exe` do Van Buren fica fora da GPL. | Dois executáveis; o código comum fica com duas licenças. |

### 9.2 Outras escolhas
1. **Regras do jogo:** as do FreeFT (tempo real simplificado, prontas) ou as do FT original (SPECIAL/turnos, pesquisa longa)?
   Proposta: começar com as do FreeFT (opção B) ou com regras do FT medidas no original (opção A).
2. **MP3 da música:** minimp3 (CC0, código dentro do projeto) ou decodificador próprio?
3. **Interface do FT:** a do FreeFT (simples) ou a do FT original (imagens `.zar` do `gui/`)? Proposta: a do FT original.


---------------------------------------------------------------------------------------------------------------------------------
## 10. Decisões do autor para começar
1. **v23.7 antes do v24** (Android/Vulkan/controles), ou tudo dentro do v24?
2. **Licença do código do F3VB:** MIT, Apache-2.0 ou GPL-3.0 (detalhes em `RELATORIO_V23_6.md` 4.2). A opção A do FreeFT
   continua valendo com qualquer uma.
3. **Teclado no perfil padrão:** "Clássico" (A = ataque, como o original) ou "Moderno" (W A S D)?
4. **Repositório público** para a comunidade: sim/não e quando.
5. Arquivos do Fallout Tactics (pasta `core/`) para o v24.
