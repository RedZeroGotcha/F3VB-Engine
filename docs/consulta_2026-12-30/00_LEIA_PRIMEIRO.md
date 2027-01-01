# F3VB Engine: estado de tudo em 30/12/2026 (v24.2)

Documentos de consulta pedidos pelo autor antes do v24.3. Cobrem o Van Buren, o Fallout Tactics e a engine.

| Arquivo | O que responde |
|---|---|
| `01_VERSOES_SUPORTADAS.md` | Qual versão de cada jogo funciona, em quais sistemas |
| `02_ARQUIVOS_E_FORMATOS.md` | Cada tipo de arquivo, o que é e se o F3VB lê |
| `03_JOGABILIDADE_E_CAMPANHAS.md` | O que dá para jogar e zerar, campanhas e modos |
| `04_O_QUE_FALTA_E_PORCENTAGENS.md` | Tudo que falta e as porcentagens |
| `05_COMO_FUNCIONA_A_ENGINE.md` | A engine inteira, peça por peça |

## Como ler as porcentagens
- **Medido:** contado nos arquivos do jogo, no código ou num teste. Dá para repetir.
- **Estimado:** avaliação minha, sem conta exata. Pode errar uns 5 a 10 pontos.
- **HIPÓTESE:** regra que o original não mostra; o F3VB usa um palpite marcado no código.

## Resumo
| Jogo | Geral | O que esse número quer dizer |
|---|---|---|
| **Van Buren (demo)** | **~88%** (estimado) | A demo técnica inteira, para um jogador. O jogo completo foi cancelado e não existe em arquivo |
| **Fallout Tactics** | **~82%** (estimado) | A campanha para um jogador. Com a rede: ~75% |

## Decisões do autor que valem daqui para a frente
- **Vídeo:** Windows com Direct3D 12 e Vulkan. Todo o resto só Vulkan. Android com Vulkan e sem RTX.
- **v24.3:** tudo que falta no Tactics que der para fazer, mais a partida em rede **por IP entre dois F3VB**. Só a versão em inglês do jogo.
  Correção por análise, sem o robô lento de combate.
- **v25:** NVRHI só para RTX (Windows e Linux com NVIDIA) e as outras versões do Tactics.
- **Brotherhood of Steel (PS2):** o motor está sendo feito em outro projeto. Chega pronto para encaixar no F3VB.
- **Teclas do Tactics:** remapear ficou para depois.
