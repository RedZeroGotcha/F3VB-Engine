# Controle (gamepad) no F3VB — v23.1

Funciona nas 3 plataformas, sem biblioteca externa:
- **Windows:** XInput (`xinput1_4.dll`, `xinput1_3.dll` ou `xinput9_1_0.dll`, carregada na hora). Controles de Xbox e os que imitam um.
- **Linux:** evdev (`/dev/input/event*`). Reconhece o layout do Xbox (xpad) e o do PlayStation. `F3VB_PAD_DEVICE=<arquivo>` usa um
  arquivo/FIFO no lugar (é assim que o autoteste injeta botões).
- **Android:** eventos de controle do próprio sistema (`AINPUT_SOURCE_GAMEPAD` / `JOYSTICK`).

O controle **imita o teclado e o mouse do jogo**: tudo o que ele faz passa pelos mesmos caminhos (clique, tecla), então funciona em todas
as telas do original (menu, criação de personagem, inventário, diálogo, Pip-Boy).

| Controle | Faz | Igual a |
|---|---|---|
| Stick direito | move o cursor | mouse |
| LT + stick direito (ou 1ª pessoa) | gira/inclina a câmera | botão do meio arrastando |
| Stick esquerdo | anda o personagem, relativo à tela (empurrado até o fim, > 92%, corre) | W A S D do modo de ataque |
| L3 | liga/desliga correr sempre | Shift |
| A | clique (segurar = arrastar) | botão esquerdo |
| X | menu de contexto (Talk / Look / Inv / Skill...) | botão direito |
| B, Start | volta / menu Esc | Esc |
| Y | inventário | I |
| Back / Select | personagem | C |
| D-pad ↑ / ↓ / ← / → | Pip-Boy / 1ª pessoa / salvar rápido / carregar rápido | P / F / F5 / F9 |
| RT | liga/desliga o modo de ataque | Espaço |
| LB / RB | zoom | roda do mouse |
| R3 | volta a câmera para a vista isométrica | Home |

Opções (launcher e `F3VB.ini`): `Gamepad=1/0` (liga/desliga), `GamepadCursorSpeed` (velocidade do cursor). Zona morta: 24% no stick esquerdo, 20% no direito.

Testes: `test_v23_1` (leitura e zona morta do evdev nos dois layouts) e o passo 11 do autoteste (cursor, Y/B, LB, stick esquerdo andando
e parando, RT ligando e desligando o modo de ataque).
