# Plano do v23 (o que ficou do v22, em ordem)

1. **Menu escuro na NVIDIA.** Com a linha `[INFO] cores do menu` do autoteste do seu PC (`docs/CORES_MENU.md`), achar a causa e corrigir.
2. **Inventário de verdade.** Itens dos protótipos (`.USE`, `.WEA`, `.AMO`, `.ARM`, `.CON`), pegar e largar (`InventoryPickUp/PutDown`),
   equipar a arma e o Pip-Boy com dados reais.
3. **Pontos de ação** e o **combate por turnos** (o original alterna). O tempo real do v21/v22 continua como opção.
4. **Natives de comportamento**, na ordem do número de chamadas:
   - `SetValue`, `A_PlayAnim`, `A_MoveToPosition`, `A_Wait`, `A_FloatingSpeechText`, `FindEntity`, `GetPosition`, `Distance`...;
   - hooks `OnUpdate`/`OnCreate`/`OnOpen`/`OnClose`/`OnDamage` (antes de subtrair a vida, como mostra o open-vanburen);
   - `LockDoor`/`IsLocked`, para portas trancadas por script;
   - portas fechadas bloqueando a passagem.
5. **Do open-vanburen** (`docs/OPEN_VANBUREN.md`): luzes LGTD/LVLD, névoa de guerra, telhados escondidos (EMTR tipo 6), `.sndconf`/`.psf`,
   destaque `.vfx` sob o mouse.
6. **Navegador de objetos e mapas com animação.** Juntar `F3VBMapViewer` e `F3VBViewer`: lista de protótipos e mapas, modelo 3D com
   cada papel de animação (parado, andar, correr, ataque, dano, morte, abrir).
7. **Console da Mesa** (variante de superfície de 64 bytes do `.b3d`) e **vaca**.
8. **Traduzir os diálogos** (ids do `English.stf` no `lang/pt-BR.txt`) e os botões do menu, que são imagens: desenhar texto por cima de
   uma pele sem letras.
9. **Android:**
   - compilar o APK no seu PC (Android Studio + NDK) e corrigir o que aparecer;
   - depois, personagens e interface no `f3vb_mobile`.
10. **Linux:** o jogo completo (janela X11 + EGL e som ALSA próprios, sem SDL), reaproveitando o `mobile/`.

## Atualização depois do v22.2 (o que sobrou, em ordem)
Feito no v22.2: itens 2 (inventário; falta peso/resistências e arrastar), 4 (todas as natives da demo, `docs/MUNDO_DOS_SCRIPTS.md`),
6 (navegadores como o open-vanburen), 7 (console da Mesa e vaca já no v22.1). Item 1: as cores do menu da NVIDIA batem com a referência.
1. **Plataforma única (Linux e Android iguais ao Windows):** tirar do `game_main.cpp` tudo que é Win32 (janela, mensagens, teclado,
   mouse, arquivos `_wfopen`, `waveOut`) para uma camada `platform_*` (Win32 / X11+EGL / Android NativeActivity); trocar o desenho
   em modo imediato (`glBegin`, listas) por buffers que valem no GL 4.6 e no GLES 3.2. Só então o AppImage e o APK rodam o jogo inteiro.
2. **Do open-vanburen:** telhados que somem (`EMTR` tipo 6 + `EBTR`), efeitos `.vfx`, janela de Container com arrastar.
3. **Testar no Vault:** gerador, suporte de vida, eye bot (os scripts já rodam; falta jogar a sequência e conferir).
4. **Joelhos das mulheres:** o modelo HumFNor parado está certo no navegador; falta achar o clipe/arma em que dobra (print do jogo).
5. **Estado dos scripts no jogo salvo** (memória de dados de cada `.amx`).
6. **Combate por turnos opcional** (o original alterna), mantendo o tempo real como padrão.

## Atualização depois do v22.3
Feito no v22.3: plataforma única (Windows/Linux/Android com o mesmo `game_main.cpp`, `docs/PLATAFORMAS.md`), telhados, efeitos `.veg`
(partículas e sprites), janela de Container com arrastar, resistências, sequência do Vault testada, estado dos scripts no save.
O que sobra, em ordem:
1. **APK de verdade no seu aparelho** (aqui não há NDK): compilar com `android/build_so.sh`/`.bat` e mandar o log de `Download/F3VB/logs`.
2. **Efeitos:** raios, rastros, modelos e luzes dos `.veg`; som dos efeitos (`.psf`); esmaecer o telhado.
3. **Escuridão que some às vezes ao abrir de novo:** a foto `logs\menu_<data>.bmp` e a linha da luz do menu agora saem no log a cada
   abertura; com dois logs (um escuro e um claro) dá para achar a diferença.
4. **Joelhos das mulheres:** o esqueleto está igual ao dos homens (joelho de 158° parado, medido); falta um print do momento em que dobra errado.
5. **Combate por turnos opcional** (o tempo real continua o padrão).


## Atualização depois do v22.4
Feito no v22.4:
- build do Android e do Windows com log, NDK achado sozinho e gradlew;
- combate W A S D + clique na câmera isométrica;
- botões de toque e listas com o dedo;
- inventário como o original (peso, faixas, munição, boneco girando);
- dano das armas pela munição.

O plano detalhado, comparado com a demo original, está em **`docs/FALTA_NO_JOGO.md`** (seção 7). Em resumo:
1. Menu de contexto (Talk/Look/Inv/Skill/Open/Close/Cancel), anel de seleção e brilho das portas.
2. Blend de animações e os ~86 clipes que faltam por humano (transições, fidgets, equipar, reações).
3. Efeitos de arma, raios/rastros do VEG, tamanho do fogo, luzes do mapa.
4. Áudio com os presets `.psf`/`.gsf` e a música interativa (`.sco`/`.pce`).
5. Mapa da área, `Feedback.int`, munição gasta/recarga, containers com perícia, NPC com inventário.
6. APK no seu PC (com a sua permissão) e correções do que aparecer no aparelho.

## Atualização depois do v23
Feito no v23 (ver `docs/CHANGELOG.md` e `docs/CONFERENCIA_V23.txt`):
- itens 1 a 4 da lista do v22.4 (menu de contexto e seleção; blend e 16 papéis de animação; efeitos de arma, raios, impactos; som
  completo com `.psf`/`.gsf`/`.gls`/`.pce`);
- vídeos no Linux e no Android (Bink do FFmpeg → `.f3v` na primeira vez);
- tela de pré-configuração antes do menu nos três sistemas, com mods;
- letras quebradas do MAP/OBJECT BROWSER no Android.

O que sobra vai para o **v24** (detalhes em `docs/FALTA_NO_JOGO.md`, seção 7):
1. Mapa da área e `Feedback.int`.
2. Munição gasta e recarga; containers com perícia; troca com NPC vivo.
3. Tamanho do fogo/tocha (print), rastros do VEG, luzes dinâmicas do mapa.
4. Animações de equipar, derrubado e variações de ataque; tinta da seleção na cabeça.
5. Testar o v23 no seu PC e no POCO F7 (vídeos, som, pré-configuração, letras do menu) e corrigir o que aparecer.
