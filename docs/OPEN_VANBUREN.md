# open-vanburen: o que aprendemos e o que entrou no F3VB (v22)

O **open-vanburen** (https://github.com/sulkytroll/open-vanburen, licença **MIT**, "Open Van Buren contributors") é outro projeto aberto
sobre a demo do Van Buren. Ele usa SDL2, GLEW, FreeType e OpenAL. O F3VB não usa nada disso: **nenhum código dele foi copiado**. Usamos os
**fatos** dos documentos dele (formatos, valores medidos), conferimos na demo da sandbox e implementamos do nosso jeito. Crédito e licença em
`third_party/open-vanburen/`.

## Entrou no v22
| Achado | Conferido na sandbox | No F3VB |
|---|---|---|
| `.col` (o nosso "RLE", tipo 1700): `u32 largura, u32 altura` e as linhas em pares `(u32, u8)`. 2 células por unidade, linha 0 = Z mínimo | Sim. O nosso leitor perdia a linha 0 (tratava 5 bytes como cabeçalho). Vault 384×334, Junktown 384×624 | `parse_rle` corrigido; `test_v20` atualizado |
| Valores: 44 = pegada de objetos/veículos, 47 = bloqueado | Sim: os pontos de entrada do Junktown e do Vault caem 0 de 18 vezes em célula bloqueada, e os NPCs 4 de 37 vezes (encostados em objetos) | `Ground::blocked`: o caminho (A*) e o passo desviam de objetos e paredes. `ColGrid=1` |
| Nos mapas sem ponto de entrada a grade não bate | Medido: cavernas `04_*` e abrigo `02_05` têm 60-70% do chão "bloqueado" | Grade desligada nesses mapas (log explica) |
| Opcodes AMX: `PUSH_R` depois de `PUSH_ALT`; `SWAP_PRI SWAP_ALT PUSHADDR NOP` no fim | A nossa VM já tinha a mesma numeração | Nada a mudar |
| Portas: clipe `<modelo>_Open_In_01`; hooks `OnOpen`/`OnClose` | Sim: 13 `.DOR`, 10 portas animadas no Vault | Portas abrem/fecham (clique) com som |

## Entrou no v22.1
| Achado | No F3VB |
|---|---|
| `GENT`: [0] nome, [1] descrição (ids do `.stf`), [6]/[7] vida | Nomes dos NPCs e itens, vida dos NPCs (`proto.cpp`) |
| `GCRE`: SPECIAL e time | Insurgentes (time 3) atacam sozinhos; percepção 40 + 3×PE |
| `GIWP`/`GWAM`: dano, alcance [6], AP [12] (16.16), dano corpo a corpo [9]/[10] | Armas de verdade no combate e no inventário |
| `GDOR`: 256 = trancada (medido por nós: só a Door02 do Vault difere) | Porta da sala do gerador trancada |
| Portas usáveis só com script; console da Mesa abre a porta grande | Igual |
| G3D cru geral (vértice variável, vários grupos), máscara f64 do material, textos n2 do material convertido | **3911/3916** B3D (deles: 3912/3916); vaca e console da Mesa montam |
| Névoa de guerra: 1 − smoothstep(27, 34), piso | `draw_fog_of_war` (texgen) e pessoas escondidas fora do disco |
| Retrato `port_*.dds` no `GCRE`; janela de diálogo | Retrato do NPC e do jogador, boneco 3D da cabeça |

## Comparação de cobertura (o que cada um lê da demo)
| Formato | open-vanburen | F3VB v22.1 |
|---|---|---|
| `.grp`/`.rht` | sim | sim (7044 recursos, 0 falhas) |
| G3D/B3D | 3912/3916 | 3911/3916 |
| GR2 (animação) | sim | sim (448 clipes; porte do blendergranny) |
| `.map`/`.8tre`/`.col` | sim | sim (38 mapas) |
| AMX (scripts + diálogos) | 83 + 36 | 119/119 na VM, 40 diálogos inteiros |
| `.int` (telas) | sim | sim (25) |
| `.stf` | sim | sim (3281 textos) |
| `.wav` | sim (OpenAL) | sim (mixer próprio, 113/113) |
| `.bik`/`.mve` (vídeo) | não | sim (binkw32.dll da própria demo) |
| `.vfx`/`.veg` (efeitos) | decodificado, não usado | não |
| `.sndconf`/`.psf` | sim | não (toca o `.wav` de mesmo nome) |
| Combate | por turnos | tempo real com AP |

## Registrado para o próximo (ainda não implementado)
- **Luzes estáticas** `LGTD`/`LVLD` com grade de visibilidade de luz.
- **Névoa de guerra:** visibilidade = máx(1 − smoothstep(27, 34, distância ao jogador), piso). Na demo o mapa fica mais escuro fora do disco de luz, e as pessoas somem.
- **Telhados escondidos** pelos gatilhos EMTR tipo 6 (prédios).
- **Sons:** presets `.sndconf`, `.psf`; música MA1 tocando A1 → A2 → laço A3 (o F3VB já faz isso no menu).
- `OnDamage` é chamado **antes** de subtrair a vida.
- Velocidades de andar/correr 9/16 unidades por segundo (no F3VB: 5/12, pela escala medida do humano; a conferir).
- Destaque do mouse vem de `FX_Selection_Critter_Medium_01.vfx`.
- Os 109 natives (lista em `AMX_FORMAT_FINDINGS.md` deles) e o combate por turnos.
- **Map Browser e Object Browser** deles: o F3VB tem o `F3VBMapViewer` (mapas) e o `F3VBViewer`. Falta juntar os dois num navegador de
  objetos com as animações (os clipes por papel do `actor.cpp` já existem).
