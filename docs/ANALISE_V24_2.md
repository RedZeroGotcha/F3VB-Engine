# Análise do v24.2

## 1. Como foi testado
Tudo na sandbox, com a cópia do jogo do autor. Quatro testes diferentes, cada um prova uma coisa:

| Robô | O que faz | O que prova | O que **não** prova |
|---|---|---|---|
| `test_ft_plan` | Resolve cada condição dos gatilhos por atalho: teleporta, não morre, inimigos parados | Roteiro, objetivos e finais funcionam | Que dá para vencer lutando |
| `test_ft_plan --luta` | Joga a campanha com as ordens do jogador: anda, atira, se cura, abre portas, salva e carrega | Combate, caminho, portas, salvar | Só as missões que ele vence |
| `robo.py` | Lê a tela e usa mouse e teclado no `BOS.exe` e no F3VB | As duas interfaces se comportam igual | A campanha inteira |
| `test_ft_save` | Salva no meio da briga, carrega em um mundo novo, compara e continua | O jogo salvo | |

## 2. Resultados
- **Atalho:** 61 de 61 mapas terminados, 58 de 58 finais bons, 33 de 35 objetivos. Os 2 que faltam (missões 11 e 25) o robô não tentou.
- **De verdade:** ver a seção 3.
- **Salvar no meio:** 27 de 27 mapas.
- **Gatilhos:** 115 mapas, 150 verificações, 0 falhas.
- **Memória** (AddressSanitizer e UBSan): 115 mapas, 41 telas com vídeo e 27 salvamentos, 0 erros.

## 3. A campanha jogada de verdade
O robô joga pior que uma pessoa: não usa cobertura, granada nem furtividade, e não compra com cuidado.
- **Missão 1:** vencida, com os 3 vivos.
- **Missão 2:** cumpre os 2 objetivos, mas não sai vivo ou estoura o tempo. Num teste separado, sem inimigos, conversei com o ancião, ele fugiu
  sozinho pela rota, a saída abriu e a missão terminou.
- **Missão 3:** não venceu.
- **Missão 4:** cumpriu os 2 objetivos em uma tentativa, mas o tempo acabou antes da saída. Parei o robô aí.
- **Missões 5 a 26:** não jogadas em combate real. Os roteiros delas passam no teste por atalho.

## 4. Bugs que os robôs acharam (todos corrigidos)
1. **Tiros no muro.** Com o alvo atrás de um muro baixo, a mira ia sempre no meio do corpo. A chance aparecia, mas nada acertava.
2. **Falas perdidas** depois da primeira que tivesse evento: bunkers com 1 ou 2 janelas em vez de 9 a 12.
3. **`Goto Mission`** não terminava a missão, e variável nunca escrita não valia `False`.
4. **Mapas sem saída:** os que não têm gatilho de saída nasciam fechados.
5. **Sem cursor:** quem abria o Tactics sem a demo do Van Buren ficava sem cursor.
6. **3 recrutas a mais** na lista.
7. **Windows sem a demo:** o programa pedia a pasta do Van Buren e fechava se a pessoa cancelasse, mesmo para jogar só o Tactics.

## 5. Conferido no original nesta versão
- **Câmera:** fica parada até o líder chegar na borda.
- **Tiro mirado:** cabeça −20, olhos −30, braços e virilha −15, pernas −10; custa +1 AP.
- **Recrutas:** chegam com armadura de couro e as mãos vazias. A lista abre pelo botão RECRUIT da conversa.
- **Morte:** caixa "Failure", DONE, imagem por 4 segundos e menu. `death.bik` não toca.
- **Mensagens:** `Mick hit Tribal for 10 points of damage.`

## 6. HIPÓTESES que continuam
Efeito das feridas, dano crítico, números da dificuldade e da violência, chance de encontro por quadrado, desconto do Barter, cura ao
voltar da missão e a margem exata da câmera.

## 7. Só confirma no aparelho do autor
- FPS em placa de verdade (a sandbox desenha pela CPU).
- Android: o código passou na conferência de sintaxe; o APK é montado no PC do autor.
- MSAA no Direct3D 12: o Wine não oferece.
- Som: os vídeos e efeitos são decodificados e enviados, mas a sandbox não tem alto-falante.
