# Fallout Tactics: formatos lidos pelo F3VB (v24.1)

**Atualização do v24.2:** ficha, `bos.cam`, falas, marcas do mapa, fontes e a lista de todos os tipos estão em `docs/FORMATOS_TACTICS.md`.

**Como foi feito:** medido nos arquivos da cópia do autor (Epic, inglês, patch 1.27) e em notas de fatos. O FreeFT (GPL-3.0) **não foi
copiado** nem aberto durante a escrita. Leitores: `viewer/src/ft/ft_bos.*`, `ft_data.*`. Teste: `test_ft <pasta> --tudo`.
Tudo é little-endian. "Texto" = `u32` tamanho + bytes; bit alto do tamanho ligado = UTF-16.

## Pasta e pacotes
- `core/*.bos` = ZIP comum (deflate). Arquivos soltos em `core/` (o patch) valem **por cima** dos `.bos`.
- Medido: 28 `.bos`, 35.647 arquivos.

## Imagem `.zar` (dentro de `.til`/`.spr` e em `gui/`)
- Cabeçalho `<zar>\0`, tipo `0x33`/`0x34`, largura, altura, paleta opcional (B, G, R, sobra), cor padrão, tamanho, RLE.
- RLE: byte = `contagem << 2 | tipo`. 0 pula; 1 cor (1 byte por pixel); 2 cor + alfa; 3 só alfa (usa a cor padrão: sombras).

## Ladrilho `.til`
- `<tile>\0` + versão (6 a 10), caixa `u8` x, y, z; `i32` ox, oy, w, h; tipo; material; bits (v9+); quadros.
- **Tipo:** 0 parede, 1 piso, 2 objeto, 3 escada, 4 telhado. **Material:** 0 pedra, 1 cascalho, 2 metal, 3 madeira, 4 água, 5 neve.
- **Bits:** 1 sem colisão, 4 cobertura, 8 janela/grade (tiro passa), 16 escada de mão, 128 invisível.
- (ox, oy) = o ponto da imagem que cai na quina **da frente, embaixo** da caixa (x menor, y menor, z menor).

## Projeção
`x da tela = (x − z) × 6` e `y da tela = −(x + z) × 3 − altura × 7,348` (pixels da arte original). Conferido com o BOS.exe; o v24.0 tinha os
sinais trocados.

## Sprite `.spr`
- Sequências: quadros `i16` (negativo = evento) + deslocamento por quadro + nome + animação.
- **Eventos:** −4 repete, −40/−41 passo, −42 solta (arremesso), −43 dispara, −44 som, −45 pega.
- Animações: retângulos `[quadro × direções + direção]`; imagens tipo `1` (cruas) ou `2` (zlib); 4 paletas e 4 camadas (base, pele, cabelo, time).
- **Duas ordens de imagem:** `[camada][direção][quadro]` (personagens, bichos, robôs, veículos) e `[quadro][direção][camada]` (itens, portas,
  efeitos). O arquivo não diz qual; a certa é a que preenche os retângulos (conferido em ~4.400 quadros de 144 `.spr`: 100%).
- 15 quadros por segundo. Direções: 0 cima-esquerda, depois no sentido horário.

## Missão `.mis`
- `<world>` + `u32` + tamanho + zlib. Dentro: `<mapManager>` (9 `float` de luz: sombra, sol, direção; limites; nomes dos `.til`),
  `<region>` (56 bytes por ladrilho) e `<entity_file>` (vagas com número, série, tipo e `<esh>`).
- `<esh>` = lista de propriedades: chave, tipo, tamanho, valor (1 bool, 2 float, 3 int, 4 texto, 5/6 cor, 8 sprite, 9 enum, 11 binário,
  12 referência a outra entidade, 13 matriz + posição, 14 retângulo). Posição × 4 = unidades do mapa.
- Medido: 107 missões, 28.270 entidades, 7.373 de 7.373 referências válidas.

## Gatilhos da missão (v24.1)
- `<Trigger>`: nome, `float`, 6 bytes (o último = repete), ações, condições. Cada passo = tipo (texto) + `<esh>`.
- Comparação (tipo 18): 0 menor, 1 maior, 2 igual; sem o campo = igual a 0. `hitPoints` é em %. Tipo 17 = o jogador N.
- Campo booleano omitido = padrão: verdadeiro em Object State, ScriptState, LockState e inLocation; falso em Toggle Exit Grids e Campaign.
- Lados: matriz n×n de bytes com sinal, logo antes de `<speechList>`. `PInfoH` byte 13 = o time.
- Área de saída: bit 1 do segundo byte do ladrilho da `<region>`. `<world_zone>` = 4 `float`. `<mnob>` = marcas do minimapa.
- 115 missões com as do patch, 0 erros de leitura, 0 tipos desconhecidos. Os tipos `MP - ...` só valem na partida em rede.
- Arquivos soltos em `core/` (o patch) têm prioridade sobre os de mesmo nome nos `.bos`.

## Ficha
Bloco de atributos: 0–6 S.P.E.C.I.A.L.; inteiro 7 = experiência; a partir do 44, pontos extras por perícia; a partir do byte do 62, perícias
marcadas. São **18** perícias: Small Guns ... Repair, Pilot, Barter, Gambling, Outdoorsman (sem Speech).

## Campanha
`campaigns/bos.cam`: 65×34 pedaços do mapa, em ordem de **coluna**, e os lugares. `tables/campaign.txt`: recrutas, intendente e heróis.
`tables/aitable.txt`: IA. Vozes: `locale/missions/<missão>/<chave>.mp3`. Música: `music/{gui,mission,battle}`. Retratos: `gui/char`.

## Armadura
Dois formatos: atributos em bloco (`raiderArmor`) ou por nome em `Effect/DerivedStats` (`bosLeather`). `Item Type` + sexo = o corpo.
