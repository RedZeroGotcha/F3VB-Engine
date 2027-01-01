# Efeitos visuais `.veg` (v22.3, completado no v23)

O carro queimando do Junktown, as fogueiras, a poeira ao vento, a névoa dos dutos e a fumaça do gerador do Vault são **efeitos `.veg`**
(119 arquivos na demo, tipo 1500 no `resource.rht`). O jogo agora lê e desenha esses efeitos.

## Formato (conferido nos 119 arquivos da demo: `test_vfx`)
- Cabeçalho `"VEG V1.1"`, `u32` número de efeitos no deslocamento 8; os efeitos começam em `0x18`.
- Cada efeito: `"VFX V1.0"`, `u32 n` em +16, depois `n` propriedades `{u16 tam + nome, u16 tam + tipo, i32 -1, u32 tam, valor}`.
  O tipo vem de `EffectType = "VFXEFFECTTYPE_<TIPO>"`: particlesystem, sprite, light, sound, model, lightning, trail, collision, rain...
- No fim: `u32 m` + `m` propriedades do grupo (`Loop`, `MinStartTime`, `MaxStartTime`).
- Significados (emissor, taxa, vida, tamanho, cores, "Adjust*" ao longo da vida, fase de desenho): `docs/VFX_FORMAT_FINDINGS.md` do
  open-vanburen (MIT). O leitor `parse_veg` foi **adaptado** do `src/assets/vfx.cpp` dele e as regras de simulação do
  `tools/common/vfxrt.h` (créditos em `docs/LICENCAS_E_DIREITOS.md`).

## Onde os efeitos aparecem
- **Mapa:** blocos `EMEF` (nome, posição, giro, arquivo). Junktown: 25 (fogo extra grande do carro em (51, 0, 92), fogo médio em (82, 2, 150),
  poeira ao vento ×N...). Os scripts ligam/desligam pelo nome: `MapEffectSetActive(MapID, "Ground_Blowing_DustEffects_000", 0/1)`.
- **Entidades:** os `.veg` da lista EEOV da instância (o gerador do Vault começa com `FX_ElectricalTechGeneratorSmoking_01`; o eyebot
  com `FX_State_FloatingEyeBot_Broken_01`). Scripts: `AttachVEG(entidade, "arquivo.veg")`, `GetVEGID(entidade, "arquivo.veg")`,
  `RemoveVEG(entidade, id)` — o `00_TutorialGenerator01` tira a fumaça e põe `FX_ElectricalTechGeneratorActive_01` quando é consertado.

## Tempo de execução (`viewer/src/vfx.*`, desenho em `vfx_gl.cpp`)
- Sistemas de partículas (emissor caixa/esfera, taxa, partículas por vez, vida, tamanho, velocidade inicial, explosão, aceleração,
  colisão com o chão, rotação/giro, rampa de cores, alfa/escala da partícula e do sistema ao longo da vida, ondas LINEAR/SINE/SAW/SQUARE).
- Sprites: billboard virado para a câmera ou decalque deitado no chão (`Rotatable`: a marca de queimado).
- Unidades: comprimentos e velocidades ×10 (como os ossos); `Size` = largura inteira do quad.
- Ordem: opaco → decalque subtrativo → translúcido (fumaça) → aditivo (chamas), então a fumaça nunca esconde o fogo (igual ao original).
- Grupos do mapa longe da câmera (> 260 unidades) não simulam. `Effects=0` no `F3VB.ini` desliga tudo.
- v22.3: ainda não tocados: luz, som, raio, rastro, modelo, clima, campo de força.

## v23: os outros tipos de efeito
| Tipo | O que o F3VB faz | Onde aparece |
|---|---|---|
| `LIGHTNING` (raio) | Pontos de `Offset`/`SnapBone` a `EndPointOffset`/`EndPointSnapBone`; vida `MinLifetime..MaxLifetime`, refeito depois de `MinRepeatDelay..MaxRepeatDelay` (`RepeatCount -1` = sempre); segmentos com desvio lateral (`Jaggedness` em graus) e galhos (`BranchProbability`, até 3 galhos e 2 níveis). Desenho: duas faixas viradas para a câmera (larga e fina), somando luz, com a textura macia `__glow__` gerada pelo jogo. Limite de 2–32 segmentos por raio. | choque do Cattle Prod (osso `Weapon_1` da arma), faísca do eyebot quebrado |
| `MODEL` | Modelo `.b3d` do efeito na posição/escala/cor do efeito, somando luz. | discos `Disc_select_01/02` da seleção (desenhados como um quadrado no chão com `select_01/02.tga`: o anel está no alfa) |
| `MODELEFFECT` | Tinta no modelo dono do efeito (`Color`→`FinalColor` pela onda), `IgnoreLighting`. | o `highlight` ciano da seleção |
| `LIGHT` | Luz pontual (cor pela onda, alcance `Range` × 10) que ilumina os personagens próximos. | fogo, tocha, console |
| `SOUND` | `PresetFile` (`.psf`) ou `WAVFile` (`.wav`). `Looping`: começa quando o efeito entra no tempo dele e para quando sai; sem laço: toca uma vez por volta do grupo (a poeira soprando toca a cada rajada). O som segue o grupo (efeito preso a um personagem). | fogo do barril, gerador, poeira, passos, todas as armas, explosões, laser |
| `TRAIL` (rastro) | ainda não | — |

Regra achada no v23: com `Duration = -1` (efeito sem fim), uma onda **LINEAR** (ou sem onda) recomeça a cada ciclo, como um dente de
serra. Sem isso a cor dos discos da seleção ia ao preto em 1 s e ficava preta. Ver `docs/ANALISE_V23.md`.
