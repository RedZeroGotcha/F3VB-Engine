# Cores do menu: medição para comparar placas de vídeo (v22)

No seu PC (NVIDIA) os personagens e a placa "FALLOUT 3" do menu saíram mais escuros que no original. Medido no print do v21:
- tinta vermelha do vagão: original (142, 83, 77); F3VB no wine (149, 89, 82), bate; F3VB na sua NVIDIA (127, 54, 45);
- isso é uma curva de contraste (≈ 1,22 × wine − 54), não um "filtro" de cor.

O F3VB não tem gama nem pós-processamento, e a névoa está desligada no menu (`env_f` = 0,0). A causa ainda não foi achada.

## Medição automática
O `F3VB.exe --autoteste` agora grava no relatório (`logs\autoteste_*.txt`, linha `[INFO] cores do menu`), com o vagão já parado:
- a cor média da tela inteira;
- a placa do vagão (região 70-90% × 42-46% da tela);
- o céu e o chão;
- o fabricante e o nome da placa de vídeo (`GL_VENDOR` / `GL_RENDERER`).

Referência na sandbox (wine + Mesa llvmpipe, janela 1600×840):
```
cores do menu: tela (95,76,68) | placa do vagao (111,85,83) | ceu (72,64,57) | chao (106,82,58) | GL: Mesa / llvmpipe
```
**Mande o relatório do autoteste do seu PC.** Comparando as duas linhas dá para saber o que muda:
- se é tudo (tela inteira mais escura): suspeita de configuração do driver (cor/contraste do painel NVIDIA, "vibrância digital") ou do
  formato do framebuffer;
- se é só a placa e os personagens: suspeita da textura com "x2" (`RGB_SCALE` do `GL_COMBINE`, que alguns drivers limitam diferente).
