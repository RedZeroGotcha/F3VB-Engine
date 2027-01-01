# Análise do v23: efeitos, interface, animações, som e vídeo da demo original

Este documento junta o que foi estudado no v23 antes de implementar. As fontes são:
- os prints do vídeo da demo original que você mandou (insurgente com o Cattle Prod, GMC Soldier selecionado, porta do Vault, menu);
- os dados da própria demo, lidos pelo `Vfs` (`.veg`, `.psf`, `.gsf`, `.gls`, `.pce`, `.sco`, `.map`, protótipos);
- os textos de dentro do `F3.exe` (nomes de classes, mensagens de erro e o esquema do VEG com os valores padrão).

Legenda: **[confirmado]** visto nos dados ou no executável · **[hipótese]** deduzido, ainda sem prova direta.

---

## 1. Animações
| O que se vê no original | O que a demo tem | O que o F3VB faz agora |
|---|---|---|
| Troca de pose sem "pulo" | O `F3.exe` importa `EaseControlIn/Out` e máscaras de trilha do Granny [confirmado] | Mistura de 0,25 s entre o clipe velho e o novo (posição e escala lineares, rotação por slerp, curva smoothstep). Portas não misturam. |
| Pose parada diferente em combate | Estados `Default/Combat/Crouch/Prone` no executável; clipes `Def_*` e `Com_*` [confirmado] | Parado fora de combate (`Def_Una_Idle`) e parado em combate (`Com_<arma>_Idle`), com as transições `Def_<arma>_to_Com` e `Com_<arma>_to_Def`. |
| Personagem "vivo" parado | `Def_Una_Fidget_MedSkill_01/02` [confirmado] | Variação a cada 12–25 s (a primeira entre 6 e 21 s, para não ficarem todos iguais). Os intervalos são [hipótese]. |
| Mancando ferido | `Com_Una_Limp_01` [confirmado] | Com menos de 1/3 da vida, anda mancando (velocidade 3,5). O limite de 1/3 é [hipótese]. |
| Pegar e usar | `Def_Una_Pickup_01`, `Def_Una_Use_01` [confirmado] | Abrir container toca "pegar"; usar objeto de script toca "usar". |
| Outros | `Com_*_Dodge_01`, `Com_Una_PanicRun_01` [confirmado] | Papéis ligados (esquiva e pânico), prontos para o combate usar. |

Resultado: 16 papéis por personagem (eram 7). O humano acha 15 dos 16 nos clipes da demo (autoteste).

## 2. Seleção sob o mouse (print do GMC Soldier)
- O `F3.exe` cita **`FX_Selection_Critter_Medium_01.veg`** direto no código [confirmado].
- Esse `.veg` tem:
  - um `modeleffect` chamado `highlight`: cor 70,255,251 ↔ cor final 0,193,188, onda **SINE**, `IgnoreLighting` [confirmado] →
    o personagem fica ciano pulsando;
  - dois modelos `Disc_select_01/02.b3d` com as texturas `select_01/02.tga` [confirmado]. O desenho do anel está no **canal alfa** e o
    RGB é branco; os discos somam luz; a cor anda em **LINEAR** do ciano ao preto.
- Detalhe que fazia os discos sumirem: com `Duration = -1` (efeito sem fim), a onda LINEAR **recomeça a cada ciclo** (dente de serra).
  Sem isso a cor ia a preto depois de 1 s e ficava preta.
- O mesmo efeito vale para portas, objetos usáveis e containers (o "brilho ciano da porta" do print).
- Falta: a cabeça (parte separada do modelo) não recebe a tinta.

## 3. Menu de contexto (clique direito)
- No `F3.exe`: `GameCSMenuInterface` (context-sensitive menu) [confirmado]. Não há `.int` para ele: é desenhado pelo código.
- Textos do `English.stf`: 154 Talk, 155 Look, 156 Inv, 157 Skill, 158 Cancel, 990 Open, 991 Close [confirmado].
- Pele: as imagens do `quickslot` (9 partes), fonte Fallouty 14. A pele exata do original é [hipótese] (a mais parecida com o print).
- No F3VB: clique direito **sem arrastar** (arrastar continua girando a câmera). Cada item faz a ação: falar, olhar (descrição no log),
  inventário, perícia (entra no modo de perícia), abrir/fechar a porta, usar, cancelar. Esc fecha.

## 4. Efeitos das armas e impactos
- Cada protótipo de arma cita `.veg` nos textos [confirmado]:
  - o de **idle**, sempre ligado (ex.: `FX_WP_CattleProd_Idle_01`: um raio no osso `Weapon_1`, de (0,0,0,22) a (0,0,0,25));
  - o de **ataque** (ex.: `FX_WP_CattleProd_Thrust_01`, `FX_WP_223Minigun_Burst_01`).
- Os raios (`VFXEFFECTTYPE_LIGHTNING`) são desenhados como faixas viradas para a câmera, por fora e por dentro, somando luz, com
  galhos (até 3, em 2 níveis). O número de segmentos por pé é [hipótese] (o executável só mostra os nomes dos campos); limite de 2 a
  32 segmentos por raio (o Cattle Prod caiu de 6.240 para ~540 vértices).
- Impacto pelo tipo de dano: elétrico → `FX_HitElectrical_01`, fogo → `FX_HitFire_01`, bala → `FX_HitBloodHighVelocity_01`,
  corpo a corpo → `FX_HitBloodStandard_01`. A escolha é [hipótese]; os nomes vêm da demo.
- Luzes dos efeitos (`VFXEFFECTTYPE_LIGHT`, alcance × 10) iluminam os personagens próximos (fogo, tocha).

## 5. Som
Tudo em texto ("FO3 Sound File v. 1.0.1", Black Isle 2002) [confirmado]:

| Arquivo | Campos | Exemplo |
|---|---|---|
| `.psf` (19) | `PlaySequencing`, `FullSoundRadius`, `NoSoundRadius` e cada `.wav` com `BaseVolume/RandomVolume`, `BasePitch/RandomPitch`, `BaseOffset/RandomOffset` | `AMB_CoyoteHowl`: seq 2, raios 40/60, volume 80±20, tom 90±20, intervalo 300 + 0..10000 ms |
| `.gsf` (3) | `MaxSounds`, `DuckInTime`, `DuckOutTime`, `VolumeAdjust`, `PitchAdjust`, raios, `MaxDucking`, `Presets { }` | `Sfx01`: no máximo 5, só `footstep01.psf` |
| `FO3.gls` | lista de grupos + matriz de "ducking" | 3 grupos (`Sfx01`, `Dialog`, `Music`); matriz toda 0 |
| `.pce` | segmentos `start`/`loop` e o final de cada um | `MA1_PS2`: start `MA1_A1`, `MA1_A2`, loop `MA1_A3`, final `MA1_END` |
| `F3.sco` | lista das peças | 12 peças (`MA1_PS2` ... `MWB_PS2`) |

O que cada campo faz (deduzido comparando os valores da demo) [hipótese bem amarrada]:
- volume = `BaseVolume ± RandomVolume` (%); tom = (`BasePitch ± RandomPitch`)/100, a velocidade de reprodução;
- `Offset` = milissegundos de espera **antes de cada repetição**: os coiotes uivam de vez em quando (0,3–10,3 s), os bipes do
  computador vêm seguidos (0–0,1 s), vento e fogo são contínuos (0);
- `PlaySequencing 2` = sorteia o próximo `.wav` (os 4 passos, os 8 bipes); 0 e 1 = na ordem;
- distância: volume cheio até `FullSoundRadius`, cai em linha reta até 0 no `NoSoundRadius`, em unidades do mapa (o Junktown tem ~250).

De onde o som sai no original [confirmado pelo executável e pelos dados]:
- **instâncias de som do mapa** (`Map::ReadMapSound`, `MapSoundSetActive`): o Junktown tem 10 de vento, 5 de coiote e 1 de fogo grande;
  o Vault tem 6 de bipes de computador. Os outros mapas não têm nenhuma. (Até o v22.4 o F3VB tocava o vento fixo em todo mapa, até no
  Vault.)
- **efeitos `.veg` do tipo SOUND** (`VFX_Sound`, `PresetFile`/`WAVFile`, `Looping`): fogo do barril, gerador, poeira, passos, armas
  (a rajada silenciada da 9mm são 11 tiros a cada 0,1 s), explosões;
- **scripts**: `AttachSound`, `RemoveSound`, `MapSoundSetActive`;
- **música**: só no menu; no jogo o `F3.exe` diz "PlayMusic() unimplemented".
- Porta grande do Vault na Mesa: há `DS_Mesa_VEntrance_Open.psf` com o nome do modelo da porta. Nenhum protótipo cita esse preset (deve
  vir de uma marca da animação) — o F3VB usa a regra `<modelo>_Open.psf` [hipótese].

## 6. Vídeo
- Os `.mve` são **Bink 1** (assinatura `BIKi`) [confirmado]: `IPlogo` 640x320, 14,99 qps, 230 quadros, 15,35 s; `BISlogo` 640x320,
  15 qps, 185 quadros. Áudio Bink DCT 22050 Hz estéreo.
- Formato do arquivo (lido no demuxer do FFmpeg): cabeçalho com quadros, tamanho, qps e faixas de áudio; índice dos quadros (bit 0 =
  quadro-chave); em cada quadro, primeiro o pacote de cada faixa de áudio (tamanho u32 + dados), depois o vídeo.
- No Linux e no Android não há a `binkw32.dll`. O F3VB traz o decodificador do FFmpeg portado (LGPL, `third_party/ffmpeg-bink/`) e, na
  primeira vez, grava os vídeos no formato próprio `.f3v` (diferença do quadro anterior + PCM). O vídeo sai idêntico ao do FFmpeg.

## 7. Configurações "dentro do executável"
O pedido era guardar as configurações dentro do próprio executável, sem `.ini`. Isso não dá, nas três plataformas:
- **Windows:** o `.exe` aberto fica travado pelo sistema (não dá para gravar nele enquanto roda), e um `.exe` que muda sozinho é visto
  como vírus pelos antivírus.
- **Linux (AppImage):** a imagem é só leitura.
- **Android:** o APK é assinado; mudar um byte invalida a assinatura e o Android não abre mais o app.

A solução do v23: uma **tela de pré-configuração** antes do menu, que grava tudo sozinha na hora. A pessoa não precisa abrir nem editar
o `F3VB.ini` nunca mais (ele continua existindo, só que é a tela que cuida dele).

## 8. Letras quebradas no Android (MAP BROWSER / OBJECT BROWSER no POCO F7)
- Causa achada: o `GuiGL` guardava a textura de cada atlas de fonte pelo **endereço** do atlas. Quando fontes do sistema eram
  acrescentadas (o seletor de pasta do Android faz isso, e depois o carregamento do jogo de novo), os atlas eram apagados e um atlas
  novo podia nascer no **mesmo endereço**. O `GuiGL` achava a textura velha (outra fonte ou outro tamanho) e desenhava com as
  coordenadas do atlas novo = pedaços de outras letras. Provado aqui: depois de apagar, o atlas novo nasceu no mesmo endereço em 4 de
  15 tamanhos.
- Correção: um contador de "geração" dos atlas; quando muda, o `GuiGL` apaga as texturas antigas e refaz.
