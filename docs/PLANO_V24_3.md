# Plano do v24.3: fechar o suporte ao Fallout Tactics

Pedido do autor (30/12/2026, 21:56): portar todo o resto que falta do Tactics e corrigir por **análise** do código e dos dados, sem depender
do robô que joga a campanha (é lento). Depois: v25 = RTX no Windows e no Linux. O Brotherhood of Steel (PS2) vem pronto de outro projeto do autor.

## 1. O que a análise do v24.2 achou
**Medido** = contado nos arquivos do jogo e no código. **Estimado** = avaliação, sem conta exata.

| Área | Pronto | Base | O que falta |
|---|---|---|---|
| Fontes de texto | 98% | estimado | Acentos nos idiomas francês e alemão |
| Leitura dos arquivos | 97% | medido | `.chr` (rede) e o `.sav` do original |
| Roteiros (VM) | 96% | medido: 14 de 15 condições e todas as ações da campanha têm código | `Main Actor Alive` |
| Vídeos | 95% | medido: os 20 abrem | Conferir a sequência dos finais na tela |
| Interface | 93% | estimado, 41 telas | Janela de roubo, quantidade ao mover item, aviso de turno |
| Mapa e sprites (o Tactics é 2D) | 92% | estimado | Luz da noite medida |
| Salvar e carregar | 92% | medido: 27 de 27 mapas | Turnos e encontros |
| Menus | 90% | estimado | Multiplayer |
| Animações | 85% | medido: 162 sequências | Subir e descer escada, transições |
| Áudio | 85% | estimado | Ouvir no PC do autor; música por lugar |
| Campanha | 85% | medido por atalho: 61 mapas, 58 finais bons | Combate real a partir da missão 2 |
| Valores e fórmulas | 80% | medido: 29 pontos marcados como HIPÓTESE | Trocar por medida |
| Combate | 78% | estimado | Crítico, feridas, supressão, overwatch |
| Física, caminho e veículos | 70% | estimado | Direção do carro, arma do veículo, empurrão da explosão |
| Modos de jogo | 65% | estimado | Rede; conferir os 12 mapas avulsos |
| Itens | 60% | medido, ver abaixo | Consumíveis, armadilhas, livros |
| IA | 60% | estimado | Pesos das tabelas, grupo, fuga, uso de itens |
| Efeitos visuais | 46% | medido: 12 de 26 sprites de efeito usados | Sangue, poeira, faíscas, gauss, plasma, elétrico |
| Partida em rede | 0% | medido | Tudo |

**Geral da campanha para um jogador: cerca de 82%. Com a rede: cerca de 75%.** (estimado)

### Itens: carregam todos, mas nem todos funcionam
- Armas 189 de 189, munições 31 de 31 e armaduras 19 de 19: funcionam.
- **Consumíveis: só 5 de 45 têm efeito.** Buffout, Mentats, Psycho, RadAway, Rad-X, comida e bebida aparecem na mochila e não fazem nada.
- **Armadilhas e minas da mochila: 0 de 22** podem ser colocadas. As do mapa funcionam.
- **Livros: 0 de 8.** Lockpick e kits de perícia não dão bônus.
- Veneno, radiação e vício não existem no F3VB.
- Os `.ent` trazem o efeito, a duração, a segunda fase, a chance de vício e a abstinência: dá para portar sem inventar número.

### Os finais
`end_movie.bik` (97 s) e depois um de quatro finais em **livro ilustrado**: `End_a` (205 s), `End_b` (223 s), `End_c` (262 s), `End_d` (232 s).
A missão 26 tem 5 vitórias; duas usam o `End_d`. Os 5 arquivos abrem inteiros no nosso decodificador.

## 2. Ordem do trabalho
1. **Itens:** consumíveis com efeito e duração, veneno, radiação, vício, armadilhas, livros, kits.
2. **Combate e valores:** as 29 HIPÓTESES, uma por uma, medidas no `BOS.exe` ou lidas nas tabelas.
3. **IA:** pesos de `aitable.txt`, reação do grupo (o ancião da vila), cobertura, itens, overwatch.
4. **Efeitos e animações:** os 14 efeitos que faltam, escadas, transições.
5. **Veículos:** direção, arma, atropelamento, conserto.
6. **Missões, uma a uma, por análise:** cada gatilho lido contra o código, e a sequência dos 5 finais até os créditos.
7. **Modos:** tutoriais e 12 mapas avulsos (Assault, CTF, Scavenger, Skirmish).
8. **Rede:** por **IP, entre dois F3VB** (decisão do autor, 30/12 22:10). Sem o jogo original e sem o protocolo dele.

**Só a versão em inglês** do jogo no v24.3. Consulta completa: `docs/consulta_2026-12-30/`.

## 3. Como será testado
- Teste curto por sistema, com número esperado tirado do arquivo do jogo.
- O robô de atalho continua (é rápido) para pegar gatilho quebrado.
- O `BOS.exe` no Wine só para medir um valor de cada vez.
- O robô que joga lutando sai do caminho.

## 4. Depois
- **v25: RTX.** Windows com Vulkan e D3D12, Linux com Vulkan (D3D12 nativo só existe no Windows). NVRHI, licença MIT, só na parte de RTX. Os
  renderizadores atuais continuam sem ele. Android fica fora.
- **v25 também:** as outras versões do jogo (francês, alemão, GOG, Steam).
- **Brotherhood of Steel (PS2):** o autor está fazendo o motor em outro projeto. Aqui só chega pronto, para encaixar no F3VB.
