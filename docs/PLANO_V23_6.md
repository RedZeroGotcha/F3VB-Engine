# Plano do v23.6: só correções (sem OpenGL, faca gigante, criação de personagem, auditoria)

Pedido do autor (27/11 15:42), com 5 prints do v23.5 rodando em Vulkan no Windows (RTX 3050). O v23.6 é **só para corrigir erros**.
Tactics de verdade e RTX ficam para o v24.

Como no v23.5, cada item é conferido na demo original rodando no Wine e nos arquivos e scripts originais antes de mexer, e
testado de verdade. A conferência fica no `CONFERENCIA_V23_6.txt`, item por item e print por print.

---

## 1. Remover o OpenGL das 3 plataformas

O OpenGL continuou fechando o jogo na NVIDIA do autor. Decisão do autor: tirar o OpenGL de todas as plataformas.

| plataforma | renderers que ficam | texturas |
|---|---|---|
| Windows | **Vulkan** (padrão) e **Direct3D 12** | BC1/BC3 |
| Linux | **Vulkan** | BC1/BC3 |
| Android | **Vulkan** | **ASTC 4x4 sempre**, em qualquer GPU |

### O que sai do código
- `gfx/backend_gl.cpp`, que é o backend OpenGL 4.6 / GL ES 3.2.
- A criação de contexto OpenGL de cada plataforma:
  - WGL no `win_platform.cpp`;
  - GLX/EGL no `platform_x11.cpp`;
  - EGL no `platform_android.cpp`.
  As janelas continuam: o Vulkan e o D3D12 só precisam da janela, sem contexto.
- O `GLDebug` do `.ini`, os comentários e as opções "OpenGL 4.6" / "OpenGL ES 3.2" da tela Setup e do `Renderer=`.
  Um `.ini` antigo com `gl46`/`gles32` vira Vulkan, e o log avisa.
- O caminho GLES/EGL do Android: `minSdk` sobe para o nível que garante Vulkan (API 24) e o manifesto exige Vulkan.
- Os autotestes `gl46` e `gles32` (Linux e Wine) e as referências a OpenGL na documentação, no README e no `F3VB.ini` padrão.

### O que fica
- `gl1_front.cpp`, a "frente" no estilo GL1 que o jogo usa para desenhar. Não é OpenGL: só traduz para Vulkan/D3D12. Ela perde
  apenas o backend GL.
- `shaders_glsl.h`, que continua sendo a fonte do SPIR-V do Vulkan (`vk_spirv.h`).

### Ferramentas que ainda abrem janela OpenGL
São o `F3VBMapViewer`, o `F3VBViewer` e o `F3VBMobileLinux`. Cada uma passa para a mesma frente/backend Vulkan do jogo ou sai do
pacote. A ferramenta de linha de comando (`F3VBCheck`) não muda.

### ASTC no Android
- O Android sempre envia as texturas do mundo em ASTC 4x4. O `TextureCompression` do Android só aceita `auto`/ASTC.
- Se o aparelho não tiver ASTC no Vulkan (`textureCompressionASTC_LDR`), o que é raríssimo, o jogo usa RGBA8 e o log diz isso.
  Não há troca para BC nem outra mudança automática.

### Testes
- **Linux Vulkan:** lavapipe.
- **Windows:** Wine Vulkan e Wine D3D12.
- **Android (caminho):** Linux Vulkan com `F3VB_TEST_ASTC=1` (Vulkan + ASTC), além de `andchk.sh` compilando e linkando o
  `libf3vb.so` sem nenhum símbolo GL/EGL.
- **Conferência de dependências:** `nm`/`objdump` nos três binários para garantir que nenhum importa `opengl32.dll`, `libGL`,
  `libEGL` nem `libGLESv3`.

---

## 2. Faca gigante na mão do insurgente (prints 15:34:57 e 15:33:26)

Nos dois prints, o insurgente morto aparece com uma lâmina do tamanho de uma pessoa.

**Causa provável (regressão do v23.5).** A correção das portas do Vault mudou o `guess_mesh_scale`: com esqueleto "parado" (juntas
na origem) e malha pequena, ela passou a usar a escala 1,0 em vez de 100/1024. A faca presa na mão deve cair nessa regra e ficar
cerca de 10 vezes maior.

**Como corrigir:**
1. Ferramenta: listar **todos** os modelos da demo (personagens, armas presas na mão, props, portas, criaturas) com a escala da
   regra do v23.4 e a do v23.5, e marcar os que mudaram.
2. Restringir a regra nova ao que foi provado: portas (DOR) e props que o original mostra no tamanho cru. Armas presas no osso da
   mão e partes de personagem voltam à regra antiga.
3. Foto de cada modelo que mudou de regra, comparada com o original no Wine (faca do insurgente, porta do Vault, porta do abrigo
   do Chief).
4. Autoteste novo: a arma na mão de cada NPC armado tem um tamanho plausível perto da mão (a caixa da arma menor que a altura do
   personagem).

---

## 3. Criação de personagem: nome, idade e sexo como na demo (print 15:32:24)

O `.int` original tem `btnName`, `btnAge` e `btnSex` com `lblName`/`lblAge`/`lblSex` na faixa de cima ("None", "AGE 22",
"MALE"). Hoje o F3VB troca os valores direto no clique: idade +1, sexo alternando, nome editado no lugar. Pelo autor, falta a
aba/janela de idade e sexo "igual à da demo".

1. **Ver no Wine o que o original faz** ao clicar em cada um dos três: que janela abre (`EditToken.int` para o nome? uma lista ou
   setas para a idade? escolha de sexo?), as teclas, os sons, os limites (idade mínima e máxima) e o efeito no boneco 3D (corpo
   feminino).
2. Reproduzir igual: as mesmas janelas do `.int` original, as mesmas teclas, sons e limites.
3. A troca de sexo muda o modelo e as listas de Appearance (corpo, cabelo, barba indisponível...), como no original.
4. Conferir também o resto da tela contra o original: o painel da dica com a imagem do Vault Boy (o original mostra a figura na
   dica), o "None" do nome e os sons de cada botão.

---

## 4. Registro de combate (prints 15:34:57 e 15:33:26)

"Targeted attack on entity." **é o texto do próprio F3.exe**, não um erro de tradução. O que falta conferir é **quando** o original
o escreve. No F3VB ele sai a cada clique de ataque e enche o registro (8 linhas iguais no print).

1. Medir no Wine: o original escreve só no modo de ataque mirado, só no primeiro clique ou a cada ataque?
2. Fazer igual. Se o original não repete, juntar as linhas iguais seguidas.
3. A linha vermelha de dano "You were hit that did 24 damage" continua (pedida pelo autor; `DamageLog=0` desliga).

---

## 5. Auditoria "o que faltou no jogo"

O autor pediu para conferir o que faltou. Antes de fechar o v23.6:

1. **`docs/FALTA_NO_JOGO.md` atualizado**, sistema por sistema, contra o original no Wine:
   - menu, criação, HUD, inventário, Pip-Boy;
   - diálogos, combate, mirado/rajada, recarga, morte;
   - portas, containers, perícias e kits;
   - efeitos, sons, mapas de viagem.
   Cada linha vira "igual", "diferente (corrigido no v23.6)" ou "fica para o v24 (motivo)".
2. **Repetir no Junktown o caminho que o autor jogou nos prints:** GMC Soldier, os insurgentes, as facas e o Cattle Prod. Fotos
   do F3VB e do original lado a lado.
3. Tudo o que der para corrigir sem mexer no escopo do v24 entra no v23.6.

---

## 6. Tela Setup (print 15:29:53)

- **Graphics API:** Windows Vulkan / Direct3D 12; Linux e Android só Vulkan (a linha mostra o valor fixo).
- **Texture compression:** "On (BC1/BC3)" no PC; "ASTC 4x4" no Android.
- Conferir os textos de todas as abas, já que algumas opções descrevem coisas do OpenGL.

## 7. Os outros prints

| print | o que mostra | ação |
|---|---|---|
| 15:31:33 | menu principal em Vulkan, 60 fps | nada de errado visível. O painel de GPU/CPU no canto é do programa de monitoramento do autor, não do jogo |
| 15:34:57 | fala do GMC Soldier, alvo ciano com a mira, linha vermelha de dano | conferir no original o círculo vermelho da mira sob o alvo selecionado |

---

## 8. Entrega do v23.6

- **Versão:** 23.6 (`kVersion`, rc, gradle `versionCode 31` / `0.23.6`).
- **Builds:**
  - Windows `.exe` (Vulkan + D3D12), Linux, AppImage;
  - Android `libf3vb.so` (Vulkan), conferido pelo `andchk.sh`.
- **Autotestes:** Linux Vulkan, Linux Vulkan + ASTC (o caminho do Android), Wine Vulkan, Wine D3D12, o teste do Vault em Vulkan
  e os testes de unidade e de Python.
- **Documentos:** `ANALISE_V23_6.md`, `CHANGELOG`, `CONFERENCIA_V23_6.txt` (cada pedido e cada print) e
  `FALTA_NO_JOGO.md` atualizado.
- **Pacotes** numa pasta nova: `F:\F3VB Engine\M1\f3vb_23_6_zip\`.

## Fora do v23.6 (v24)
- Fallout Tactics de verdade: leitores `.zar`, `.ent`, `.mis` e `.spr`, e o mapa do Tactics no motor (base `.bos` pronta no v23.4).
- RTX (ray tracing no Vulkan/D3D12).
