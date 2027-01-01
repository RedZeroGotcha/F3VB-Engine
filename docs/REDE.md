# Partida em rede por IP (v24.3)

## O que é
- **Van Buren joga com Van Buren. Tactics joga com Tactics.** Um jogo nunca entra na partida do outro: o aperto de mão recusa.
- Só entre dois F3VB **da mesma versão**. Não conversa com o jogo original nem com servidor nenhum.
- Um jogador hospeda e os outros entram pelo IP dele. Porta **28197** (TCP; UDP só para achar partidas na rede local).

## Como jogar
**Van Buren:** menu principal → **Multiplayer**.
1. Escolha uma ficha salva ou crie um personagem.
2. Quem hospeda: **Host Game**. Dá para escolher nome, senha, 2 a 8 jogadores, dano entre jogadores (PvP) e se começa do zero ou do quicksave.
3. Quem entra: digita o IP e clica em **Join Game**, ou usa **Search LAN** na mesma rede.

No jogo, **Enter** abre a conversa. Quem morre levanta depois de alguns segundos perto de outro jogador, com metade da vida (regra nossa).

**Tactics:** menu principal → **Multiplayer**. Modos Skirmish, Assault, Capture the Flag e Scavenger, com as telas do original.

**Pela internet:** quem hospeda precisa liberar a porta TCP 28197 no roteador, ou todos usam uma VPN como o Tailscale.

## Como funciona por dentro
- `viewer/src/net.*`: a camada comum (conexão, senha, versão, busca na rede local).
- `viewer/src/vb_net.inl`: Van Buren. Quem hospeda roda scripts, IA, portas e diálogos; cada jogador manda no próprio personagem.
- `viewer/src/ft/ft_net.*`, `ft_sync.cpp`, `ft_match.*`: Tactics. Quem hospeda roda a partida inteira.
- O código e o protocolo são nossos. O `F3.exe` tem cliente e servidor, mas a demo desligou o menu, e o protocolo dele não foi decifrado.

## Limites conhecidos
- **Só foi testado com dois programas na mesma máquina.** Não foi testado entre dois computadores nem pela internet.
- Confia em quem joga: não há proteção contra trapaça e a conversa não é cifrada. Jogue com conhecidos.
- Van Buren: turnos e descanso ficam desligados na rede; só quem hospeda salva; dois jogadores pegando o mesmo item no mesmo instante podem duplicá-lo.
- A campanha do Tactics é para um jogador, como no original.

## Testes
`F3VB --vb-rede host` + `F3VB --vb-rede 127.0.0.1` · `F3VB --tactics-rede host` + `F3VB --tactics-rede 127.0.0.1` · `test_net` · `test_ft_net`
