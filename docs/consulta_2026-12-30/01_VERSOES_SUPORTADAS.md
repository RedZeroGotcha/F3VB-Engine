# Versões suportadas (30/12/2026, F3VB v24.2)

## 1. Van Buren
| Versão | Funciona? | Observação |
|---|---|---|
| **Demo técnica, em inglês** | **Sim** | A única conhecida por este projeto. `F3.exe` de 3.194.880 bytes, compilado em 09/12/2003 |
| Jogo completo | Não existe | O Fallout 3 da Black Isle foi cancelado. Os arquivos da demo não trazem o resto do jogo |

**O que a pasta precisa ter:**
- `resource.rht` e `data\*.grp`: obrigatórios (7.044 recursos em 18 pacotes com conteúdo, 559,3 MB).
- `English.stf` (textos), `Fonts\` (3 fontes) e `Movies\` (2 vídeos).
- O F3VB **não executa** o `F3.exe` nem usa a `granny2.dll`. No Windows, a `binkw32.dll` da demo pode tocar os vídeos; o decodificador próprio
  também toca (`VideoNative=1`) e é o usado no Linux e no Android.

**Como conferir se a cópia é a mesma:** os 16 primeiros dígitos do SHA-256.

| Arquivo | SHA-256 começa com |
|---|---|
| `F3.exe` | `4652a3d03e7e09fa` |
| `resource.rht` | `9aaa38d069b26541` |

**Mods:** pastas com arquivos soltos substituem ou acrescentam recursos, pelo nome.

## 2. Fallout Tactics
| Versão | Funciona? | Observação |
|---|---|---|
| **Inglês, patch 1.27, cópia da Epic** | **Sim** | A única testada. `BOS.exe` de 5.345.342 bytes, SHA-256 `c5b91fe56ef8de11...` |
| Inglês, GOG ou Steam | Deve abrir | As pastas são procuradas sozinhas, mas **nunca foram testadas** |
| Inglês, CD antigo | Não testado | Patch diferente pode mudar textos e missões |
| Francês e alemão | Ainda não | Existem na instalação do autor. Ficam para o v25: faltam testar acentos, falas e textos |
| Outros idiomas e mods (Redux etc.) | Não | Nunca analisados |

O Tactics **não precisa** da demo do Van Buren, e o Van Buren não precisa do Tactics.

## 3. Fallout: Brotherhood of Steel (PS2)
Nada no F3VB ainda. O motor vem pronto de outro projeto do autor.

## 4. Sistemas
| Sistema | Gráfico | Estado |
|---|---|---|
| Windows 10/11, 64 bits | Vulkan (padrão) ou Direct3D 12 | Testado no Wine; FPS real só no PC do autor |
| Linux, 64 bits (AppImage) | Vulkan | Testado na sandbox, desenhando pela CPU |
| Android 7.0 ou mais novo (API 24), `arm64-v8a` e `x86_64` | Vulkan, texturas ASTC | O código passa na conferência de sintaxe; o APK é montado no PC do autor |
| macOS e iOS | Nenhum | Precisaria de Metal ou MoltenVK |

Não há mais OpenGL em nenhum sistema desde o v23.6. RTX ainda não existe: é o v25, sem Android.
