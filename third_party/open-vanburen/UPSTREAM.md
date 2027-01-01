# open-vanburen (referência usada no F3VB Engine v22)

- Projeto: **open-vanburen** 0.1.0, https://github.com/sulkytroll/open-vanburen
- Licença: **MIT**, "Copyright (c) 2026 Open Van Buren contributors" (texto completo em `LICENSE`, nesta pasta).
- Recebido do autor do F3VB como `open-vanburen-0.1.0.zip` (2026-11-07).

## O que o F3VB usou
Nenhum arquivo de código do open-vanburen foi copiado. Ele usa SDL2, GLEW, FreeType e OpenAL, e o F3VB não usa nenhuma
biblioteca de fora. Usamos os **fatos dos documentos** (`docs/*_FINDINGS.md`), reescritos e implementados em código próprio:

| Fato do open-vanburen | Onde entrou no F3VB |
|---|---|
| `.col`/RT 1700: `u32 largura, u32 altura`, e por linha pares `(u32 repetições, u8 valor)`; 2 células por unidade; linha 0 = Z mínimo | `viewer/src/map_build.cpp` (`parse_rle`, corrigido: o v15-v21 perdia a linha 0) |
| Valores da grade: 44 = pegada de objetos/veículos, 47 = bloqueado | `viewer/src/ground.cpp` (`Ground::blocked`, `walkable`, `path`) |
| Numeração dos opcodes AMX com `PUSH_R` depois de `PUSH_ALT` (conferida: a nossa VM já batia) | `docs/VM_E_DIALOGOS.md` |
| Lista das 109 natives e dos hooks (`OnOpen`, `OnClose`, `OnDamage` antes de subtrair a vida...) | `docs/PLANO_V23.md` (próximos passos) |
| Luzes LGTD/LVLD, névoa de guerra, telhados por gatilho EMTR tipo 6, `.sndconf`/`.psf`, música MA1 A1→A2→A3 | `docs/OPEN_VANBUREN.md` (registrado para o v23) |

Quem distribuir o F3VB Engine deve manter esta pasta (o aviso MIT) junto do código.
