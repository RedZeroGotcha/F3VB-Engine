# Análise do v23.4

Material de partida: o zip `v23_3-f3vb-test.zip` enviado pelo autor em 26/11, com 22 prints e 12 logs do v23.3. Os prints são de
três tipos: o walkthrough do YouTube (demo original), a demo original rodando e o F3VB v23.3 no PC dele (RTX 3050, Windows,
driver NVIDIA 610.88).

## 1. OpenGL fechando o jogo no PC do autor

### O que os logs mostram
| log | renderer | resultado |
|---|---|---|
| 14-51-33, 15-07-02, 15-07-35 | gl46 (OpenGL 4.6, NVIDIA) | o menu funciona (60 fps, "OpenGL sem erro"); a última linha é `carregando o mapa 00_03_Tutorial_Junktown...` |
| 14-53-51 | vulkan | joga 521 s e fecha normalmente |
| 15-04-19 | d3d12 | joga 121 s e fecha normalmente |

Nenhuma sessão em OpenGL deixou `crash_*.txt` ou `.dmp`, embora o filtro de travamento exista desde o v22.1.

### O que foi conferido na sandbox
- **Wine + Mesa (llvmpipe), mesmo .exe do Windows, OpenGL 4.6:** o autoteste inteiro passa: 8 mapas, combate, morte e diálogo.
- **Wine com `GLDebug=1`:** o driver não manda nenhuma mensagem de erro do começo ao fim.
- **Linux:**
  - valgrind (Mesa): nenhuma leitura inválida;
  - ASan (gl46): autoteste completo sem erro.
- **Pilha do Windows (1 MB):** nenhum quadro de função passa de 64 KB (`-Wframe-larger-than`), então não é estouro de pilha.
- **v23.2 → v23.3:** a única mudança no caminho do OpenGL durante o carregamento é a compressão BC1/BC3 (`glCompressedTexImage2D`).

### O que foi corrigido e acrescentado
1. **Conferência de cada desenho antes do backend, em todas as APIs.** Um desenho que lê índices ou vértices fora do buffer é
   descartado e o log diz qual foi. O OpenGL da NVIDIA fecha o processo nesses casos; a Mesa e o Vulkan toleram.
2. **Envios de textura pendentes.** Quando uma textura é recriada (outro tamanho ou formato), os envios ainda na fila são
   descartados. Antes um nível RGBA8 e outro BC1 podiam cair no mesmo objeto do OpenGL.
3. **Saídas fatais que o filtro não via** agora geram o mesmo `crash_*.txt` + `.dmp`:
   - `abort()`;
   - `std::terminate`;
   - chamada de função virtual pura;
   - parâmetro inválido do CRT.
4. **Filtro de travamento recolocado** depois de abrir o renderer e no começo de cada carregamento. Alguns drivers trocam o
   filtro do processo; o log avisa se isso aconteceu.
5. **Marcos do carregamento no log** (`carregando: ...`): tela de carga, leitura do mapa, envio para a placa, modelos e scripts.
   Como o log grava cada linha no disco, a última linha passa a dizer a fase exata.
6. **`GLDebug=1` no `F3VB.ini`.** As mensagens do driver OpenGL (KHR_debug, modo síncrono) vão para o log na hora.

> **Sem placa NVIDIA na sandbox, o caso do autor não pode ser reproduzido aqui.** Para fechar o assunto no v23.5, a sessão
> OpenGL do autor com `GLDebug=1` (e, se ainda fechar, também com `TextureCompression=off`) vai mostrar a fase e a mensagem do
> driver.

### GL ES só no Android
- No PC (Windows e Linux) a lista de renderers é OpenGL 4.6 / Vulkan (+ Direct3D 12 no Windows).
- `Renderer=gles32` no PC vira gl46, e o log diz isso.
- No Linux o caminho GLES fica só para o autoteste (`F3VB_RENDERER=gles32`), que é como o Android é testado na sandbox.

## 2. Tela Setup (pré-configuração)
- **Windows:** a seta do mouse aparece (`WM_SETCURSOR` no procedimento da tela Setup). Antes o jogo escondia a seta do sistema
  para desenhar o cursor da demo.
- **Linux:** o mesmo efeito com `XUndefineCursor`.
- **Teclado:**
  - Cima/Baixo andam entre abas, linhas e rodapé;
  - Esquerda/Direita trocam a aba, o botão ou o valor;
  - Enter ou espaço escolhe; Tab passa para a próxima aba;
  - Esc vai para QUIT, e um segundo Esc sai.
- **Controle:** a mesma navegação.
- Antes, qualquer tecla abria a pasta do jogo ou fechava a tela. Agora a pasta só abre com Enter no botão.

## 3. Choque do Cattle Prod
- **No original** (`FX_HitElectrical_01.veg`): um raio com `Target SELF` e `TargetBodyPart`, de 0,2 a 1,2 s, entre juntas do corpo.
  O alvo treme (Stunned) e depois cai.
- **No v23.3** o efeito saía solto no ponto do golpe, e a queda vinha separada.
- **No v23.4:**
  - os raios nascem em juntas aleatórias do próprio corpo (`#random` no `fx_bone`) a cada 0,2 s, enquanto dura o choque;
  - o alvo toca `Com_*_Stunned_01`; se morrer, cai (`Knock_ProneB` → `ProneB_Una_Death`) depois do tremor;
  - o brilho azul de fora (`InnerGlow`) aparece.
- Conferido quadro a quadro com `F3VB_SHOCKTEST=1`.
- Como no original, o jogador começa desarmado (`PUNCH`), com o Cattle Prod na mochila. `StartArmed=1` no `.ini` volta ao jeito antigo.

## 4. Vault e interface do mundo (prints do walkthrough)

### Mouse em cima de um objeto usável
Vale para computador, gerador, porta e prateleira:
- o objeto fica com a tinta ciano, como já ficava;
- agora o **nome do protótipo** aparece ao lado do cursor, na tarja escura (o print mostra "Multi-Monitor Computer").

Antes, só personagens tinham o nome.

### Look
- A descrição aparece **numa tarja em cima do objeto**, como no print: "These multi-monitor computer stations are useful for
  running diagnostics and surveillance camera feed while the user is working on something else."
- Antes ia para o registro. Sem modelo 3D, continua indo para o registro.

### Janela de saque solta
O original mostra uma caixa preta flutuante sobre o corpo ou a prateleira:
- título com o nome ("Communist Insurgent");
- ícones dos itens;
- botões Done / Take All.

O F3VB agora faz igual:
- a janela `Container.int` abre sobre o alvo, sem abrir o inventário, e segue a câmera;
- fecha com Done, Esc, Take All ou quando o jogador se afasta;
- com o inventário aberto, a janela vai para a área da descrição, como antes, para arrastar itens.

### Cores do registro
O print mostra uma linha vermelha "The door is locked.", seguida de "You unlocked the door." em branco e de "You successfully
repair the damaged eyebot" em verde:

| cor | textos |
|---|---|
| vermelho | 670/1299 "The door is locked."; 845/846/847 "You must have a Tool/Security/First Aid Kit equipped."; 671; dano no jogador |
| branco | 848 "You unlocked the door."; 672; "Welcome to Fallout" |
| verde | ações do jogador e as mensagens de sucesso dos scripts |

**Dano no jogador.** O print do fogo mostra uma linha vermelha que termina em "that did 16 damage"; as primeiras palavras estão
borradas no vídeo. Esse texto não está no `English.stf` nem no `F3.exe`. O F3VB escreve "You were hit/burned/shocked that did N
damage", conforme o tipo de dano. **O começo da frase é a nossa leitura do print, não um texto confirmado.**

### Inventário
- Descrição do item como no print: nome, linha em branco, texto.
- Também aparece para o item sob o mouse (mochila e mãos), não só para o item escolhido.

### Menu de contexto
- O clique direito em qualquer alvo do mundo abre a caixa Talk/Look/Inv/Skill/Use/Cancel: personagem, corpo, porta, container
  ou objeto. Isso inclui o computador do Vault.
- Não depende do menu do jogador. O teste de interface abre e usa esse menu no computador.

## 5. Criação de personagem (print 215742_902)
Comparado lado a lado:
- os 16 traços conferem;
- os 7 grupos de Appearance e as listas conferem;
- Hit Points 100/100 e os botões OPTIONS/DONE/CANCEL conferem.

**O "Name" grande no pergaminho** é o título da dica (`lblToolTipTitle`) com o mouse em cima do nome. O F3VB faz o mesmo com o
mouse em cima.

**Resistências "0%" no vídeo e "-0%" no Wine.** O valor foi medido na demo do autor rodando no Wine no v23.3. O vídeo pode ser de
outra build. **Ficou "-0%", o valor medido.**

**Som.** O log do autor tinha `som : nao existe na demo` ao clicar DONE: o final da música pedia o som "". Corrigido.

## 6. Fogo dos carros
- O efeito do carro do print é o `FX_FireExtraLarge_01.veg` em Junktown (51,2 / 91,9).
- Ele tem 5 partes: `burn_mark` (subtrativo), `heat_mark` (aditivo), `fire1` (partículas aditivas), `smoke1` (fumaça translúcida
  escura) e `light`.
- O F3VB monta as 5. A fumaça existe: 148 partículas, alfa médio 0,49, cor cinza → preto.
- **Comparação:** no vídeo a fumaça escura cobre o alto das chamas; no F3VB as chamas saem mais saturadas.
- A ordem de desenho segue a do enum do `F3.exe` (opaco, translúcido, ..., aditivo).

> **Pendente para o v23.5:** medir no Wine o brilho das chamas e o tom da fumaça, como foi feito com o tamanho no v23.3.

## 7. Android
- Os 53 fontes do `libf3vb.so` compilam como Android e linkam com `--no-undefined` (`andchk.sh`).
- O caminho GLES 3.2 + ASTC é o mesmo do autoteste `gles32` no Linux.
- A tela Setup tem toque, e o cursor da tela é desenhado pela engine (no Android, `show_system_cursor` não faz nada).
- Versão `0.23.4` / `versionCode 29`.

## 8. Base do Fallout Tactics (começo do plano v24)
- Os `.bos` do Tactics são ZIP (PKZIP 2.0).
- Código nosso, escrito do zero (o FreeFT só serviu de documentação do formato):
  - `viewer/src/ft/ft_bos.{h,cpp}`: diretório central, entradas guardadas e "deflate";
  - inflate próprio da RFC 1951 (blocos guardados, Huffman fixo e dinâmico);
  - CRC32 conferido.
- Comando: `F3VBCheck --ft "<pasta do Tactics>"`.
- **Teste com os arquivos do autor:** cinco `.bos` do `core` em inglês foram copiados só para leitura, e nada foi gravado na pasta
  do jogo. Resultado: **4.007 arquivos, 0 erros de CRC**.

| arquivo | arquivos dentro | resultado |
|---|---|---|
| `entities_0.bos` | 1.559 (.ent 1.498, .chr 39) | todos lidos |
| `gui_0.bos` | 1.083 (.zar 839, .txt 214, .jpg 18, .png 9) | todos lidos |
| `locale_0.bos` | 29 | todos lidos |
| `loc-mis_ABCDE.bos` | 32 (.mp3 6) | todos lidos |
| `mis-core_A.bos` | 4 (.mis) | todos lidos |

**Próximos passos (v24):** leitores de `.zar` (sprites), `.ent`, `.mis` e `.spr` pelo `docs/PLANO_V24.md`.
