# Análise do v24 (29/12/2026): Tactics experimental e otimização

Pedido: suporte inicial ao Fallout Tactics em código próprio, jogável em cenas de teste, com opção no menu; e otimização da engine.
RTX e o resto do Tactics ficam no v25. Conferência item por item: `CONFERENCIA_V24.txt`.

## 1. Fallout Tactics
Detalhes em `TACTICS.md` (uso, o que é medido e o que é hipótese) e `specs/fallout_tactics.md` (formatos).

- **Ordem do desenho:** cada ladrilho sabe quais ficam atrás dele (calculado ao abrir o mapa). A cada quadro uma busca ordena só o que
  aparece, já com personagens e objetos no lugar certo. Custo medido: 0,2 a 0,8 ms.
- **Uma folha de imagens** com os ladrilhos em cima e os quadros dos personagens (feitos na hora) embaixo: o mundo sai em 1 a 5 desenhos.
- **Telhados e forros:** com o jogador coberto, some só o pedaço ligado ao teto dele. Paredes na frente dele ficam translúcidas.
- **Achado:** os `.spr` têm duas ordens de imagem. Com uma só, itens e portas apareciam como ruído. Detalhe na especificação.

## 2. Por que o celular ficava em ~16 FPS
| Problema achado no código | Correção |
|---|---|
| Toda passada **recarregava e regravava** a cor MSAA e a profundidade inteiras. Em GPU de ladrilhos (Adreno, PowerVR, Mali) isso é tráfego de memória puro | A primeira passada limpa em vez de carregar; a última não guarda o que ninguém lê |
| Tudo desenhado na resolução cheia (2640×1280) | `RenderScale` 40–100%: só o 3D diminui, a interface continua nítida |
| O mapa inteiro ia para a placa, mais uma vez na sombra e outra na névoa | Lotes divididos numa grade e testados contra a câmera e contra a luz da sombra |
| Personagens fora da tela eram deformados e enviados | Teste pela caixa dos ossos antes de deformar |
| Um shader só, com PBR e sombra, até para letras | Três: completo, função fixa e interface. Sem teste de alfa, sem `discard` |
| Cada retângulo e texto era um desenho | Desenhos seguidos com o mesmo estado viram um |

A imagem com e sem o corte (`Culling=0`) é igual no cenário: a comparação de duas fotos só difere nos personagens, que se mexem.

## 3. Galaxy A12 (PowerVR GE8320, Vulkan 1.1): o que mudou
**Não sei ainda se abre no aparelho.** As causas prováveis do fechamento no primeiro quadro foram tratadas:
- cópia para a tela só se o formato aceitar; no Android a imagem vai por um triângulo;
- conjuntos de descritores de 256 em 256, no lugar de 16.384 de uma vez;
- shaders pequenos; perfil fraco com profundidade de 16 bits, sem MSAA e sem sombra.

Se fechar de novo:
- o log diz o ponto exato (marcos dos 3 primeiros quadros) e `logs/crash_*.txt` traz a pilha;
- a abertura seguinte entra sozinha em modo seguro.

## 4. Como foi testado
- Vulkan por software (lavapipe) com a **camada de validação** ligada, inclusive simulando um aparelho Vulkan 1.0 no perfil fraco.
- Windows pelo Wine em Vulkan e Direct3D 12.
- **Não testado:** RTX 3050, celular de verdade e a compilação do Android com o NDK. O código do Android passou só por uma conferência de
  sintaxe com cabeçalhos mínimos escritos à mão, que não substitui o `build_so.bat`.
