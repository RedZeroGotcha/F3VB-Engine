# Como funciona a engine do F3VB (30/12/2026, v24.2)

Substitui o `docs/COMO_TUDO_FUNCIONA.md`, que é do v18. São cerca de 40 mil linhas de C++20 próprias, sem contar terceiros.

## 1. A ideia
Um programa só, com dois jogos. Ele **não traz nada dos jogos**: lê os arquivos da cópia da pessoa, direto dos pacotes originais.

```
              launcher (escolhe o jogo e as opções)
                 |                          |
        VAN BUREN (3D)              FALLOUT TACTICS (2D)
        .rht + .grp                 .bos (ZIP)
        máquina virtual AMX         gatilhos do .mis
        mapa .8tre, modelos .b3d    ladrilhos .til, sprites .spr
                 |                          |
                 +------- parte comum ------+
           desenho, som, vídeo, texto, controle, toque
                             |
                   Vulkan  ou  Direct3D 12
                             |
                 Windows    Linux    Android
```

## 2. As pastas do código
| Pasta | O que tem |
|---|---|
| `viewer/src/game_main.cpp` | O Van Buren, o launcher e o laço principal (9.646 linhas) |
| `viewer/src/ft/` | O Fallout Tactics inteiro |
| `viewer/src/gfx/` | Desenho: a frente comum, Vulkan e Direct3D 12 |
| `viewer/src/bink/` | Decodificador de Bink 1 (do FFmpeg, LGPL) |
| `src/amx/`, `src/host/` | Máquina virtual dos scripts e as funções que eles chamam |
| `tools/py/f3vb/` | Ferramentas de estudo em Python. O jogo não usa |
| `viewer/tests/` | Testes automáticos |
| `android/` | Projeto do APK |

## 3. Um quadro, do começo ao fim
1. O sistema entrega teclado, mouse, controle e toque.
2. O jogo atualiza: caminhos, scripts, IA, combate, animação.
3. Os sons do quadro vão para o mixer.
4. O jogo manda desenhar: chão, objetos, personagens, efeitos, interface.
5. A frente (`gl1_front.cpp`) só **grava** esses pedidos.
6. O Vulkan ou o Direct3D 12 executa a gravação e mostra na tela.

## 4. Desenho
- O jogo usa chamadas no estilo do OpenGL 1, mas **não há OpenGL**: elas são desviadas para a frente, que monta o quadro. Isso permitiu trocar o
  gráfico sem reescrever o jogo.
- **Vulkan:** `backend_vk.cpp`, com SPIR-V já compilado. Aceita Vulkan 1.0.
- **Direct3D 12:** `backend_d3d12.cpp`, só no Windows, com HLSL compilado ao abrir.
- **Texturas:** BC1/BC3 no PC; ASTC 4×4 no Android. Ficam em cache depois da primeira vez.
- **Para aparelho fraco:** não desenha o que está fora da tela, reduz a resolução do 3D, usa modelos mais simples de longe e tem os perfis
  Weak, Phone e PC.
- **v25:** a NVRHI entra ao lado, só para RTX. Os dois desenhos atuais continuam iguais.

## 5. Van Buren por dentro
| Peça | Arquivos | O que faz |
|---|---|---|
| Arquivos | `vfs` | Acha cada recurso pelo nome. Pastas de mod ganham da demo |
| Mapa | `map_build`, `tre`, `map_render` | Junta geometria, ladrilhos e luz pronta |
| Chão e caminho | `ground` | Altura do chão, colisão e caminho A* |
| Modelos | `b3d`, `gr2`, `model_build` | Malha, esqueleto e animação |
| Personagens | `actor`, `proto` | Corpo, pele, cabelo, armadura e arma na mão |
| Ragdoll | `ragdoll`, `actor_ragdoll` | Corpo mole ao morrer, opcional |
| Interface | `gui_int`, `gui_gl` | Lê as telas `.int` originais, em 1024 × 768, e estica |
| Efeitos | `vfx`, `vfx_gl` | Partículas, raio, luz e som dos `.veg` |
| Som | `sound_data`, `sound_scape`, `audio_mix` | Regras de som originais e mixer próprio |

### Os scripts
Quase todo o comportamento da demo mora nos scripts, e o F3VB **roda os scripts originais**:
1. A máquina virtual (`src/amx/`) executa o código compilado.
2. O script pede algo, como `OpenTask`, `A_MoveToPosition` ou `UnlockDoor`.
3. O mundo (`world_rt.cpp`) atende: guarda variáveis, tarefas, times, trancas e a fila de ações.
4. O jogo faz a parte visível: anda, anima, abre a porta, toca o som.

Cada entidade recebe `OnCreate` ao nascer, `OnUpdate` a cada 0,1 s e avisos como `OnAttacked` e `OnOpen`. Ao salvar, a memória de cada script vai junto.

## 6. Fallout Tactics por dentro
| Arquivo em `viewer/src/ft/` | O que faz |
|---|---|
| `ft_bos`, `ft_data`, `ft_image` | Pacotes, fichas `.ent`, imagens |
| `ft_world` | Mapa isométrico, colisão, caminho, linha de tiro |
| `ft_script` | Gatilhos: condição, ação, objetivo, fala |
| `ft_rules`, `ft_perks` | Atributos, perícias, dano, habilidades |
| `ft_combat`, `ft_ai` | Tiro, turnos, decisões dos inimigos |
| `ft_squad`, `ft_vehicle` | Esquadrão e carros |
| `ft_campaign`, `ft_save` | Mapa-múndi, bunkers, encontros, jogo salvo |
| `ft_orig`, `ft_screens` | A interface original e as telas |

No Tactics não há scripts compilados: a missão é uma lista de gatilhos do tipo "se isto, faça aquilo".

## 7. Som, vídeo e texto
- **Som:** mixer próprio. Sai por `waveOut` no Windows, ALSA ou PulseAudio no Linux e AAudio no Android. MP3 pela minimp3.
- **Vídeo:** Bink 1 decodificado aqui. No Van Buren vira `.f3v` na primeira vez.
- **Texto:** leitor TrueType próprio para o Van Buren; fontes em tira originais para o Tactics.

## 8. Sistemas
O jogo é o mesmo nos três. Só muda a camada de baixo: `win_platform.cpp`, `platform_x11.cpp` com `posix_platform.cpp`, e
`platform_android.cpp`.

## 9. Testes
| Teste | O que prova |
|---|---|
| `F3VB --autoteste` | Joga o Van Buren sozinho: menu, combate, portas, Vault, morte |
| `F3VB --tactics-teste` | 8 cenas e um trecho da campanha |
| `F3VB --tactics-telas` | Uma foto de cada tela original |
| `F3VBCheck --demo <pasta> --tudo` | Todos os arquivos, scripts e diálogos |
| `test_world <pasta>` | Os scripts sem janela, com as 3 tarefas do Frank |
| `test_ft_plan`, `test_ft_story`, `test_ft_save` | Missões, gatilhos e jogo salvo do Tactics |

Última rodada (v24.2): 0 falhas no Linux com Vulkan e no Wine com Vulkan e Direct3D 12. Tudo na sandbox, sem mexer no PC do autor.

## 10. Entrega
Um ZIP com o código (`empacotar.py`), um `.exe` e um AppImage por versão, cada um com nome próprio. Uma trava
(`verificar_sem_assets.py`) impede que arquivo de jogo entre no pacote. Licenças em `docs/LICENCAS_E_DIREITOS.md`.

## 11. Como outro jogo entra na engine
O Tactics é o modelo: pasta própria, leitor próprio, botão no launcher e só a parte comum compartilhada. O motor do Brotherhood of Steel deve
entrar assim. O que ele vai precisar encaixar:
- desenhar pela frente comum ou direto em Vulkan e Direct3D 12;
- entregar o som ao mixer;
- receber teclado, controle e toque da camada do sistema;
- pedir a pasta do jogo pelo launcher.
