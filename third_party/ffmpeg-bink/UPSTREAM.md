# Decodificador Bink 1 do F3VB: porte do FFmpeg (LGPL 2.1 ou posterior)

## O que é
Os vídeos de abertura da demo (`Movies/IPlogo.mve` e `Movies/BISlogo.mve`) são **Bink 1** (assinatura `BIKi`, 640x320, ~15 qps,
áudio Bink DCT 22050 Hz estéreo). No Windows quem toca é a `binkw32.dll` da própria demo. No Linux e no Android essa DLL não existe,
então o F3VB traz um decodificador próprio, portado do FFmpeg, e converte os vídeos uma vez para o formato `.f3v`.

## De onde veio (FFmpeg n6.1.1, https://github.com/FFmpeg/FFmpeg/tree/n6.1.1)
| Arquivo do FFmpeg | Autores (cabeçalho do arquivo) | Virou |
|---|---|---|
| `libavformat/bink.c` (leitura do arquivo: cabeçalho, faixas de áudio, índice dos quadros, pacotes) | Peter Ross, Daniel Verkamp | `viewer/src/bink/bink_decoder.cpp` (`File`) |
| `libavcodec/bink.c` (vídeo: árvores de Huffman, pacotes de dados, blocos 8x8/16x16, DCT, resíduo) | Konstantin Shishkov, Peter Ross | `bink_decoder.cpp` (`Video`) |
| `libavcodec/binkdsp.c` (IDCT inteira, escala 2x, soma de pixels) | Konstantin Shishkov | `bink_decoder.cpp` (funções `idct_*`, `scale_block`, `add_pixels8`) |
| `libavcodec/binkdata.h` (tabelas) | Konstantin Shishkov | `viewer/src/bink/bink_data.h` (tabelas sem mudança; as da versão 'b' ficaram de fora) |
| `libavcodec/binkaudio.c` (áudio Bink DCT) | Peter Ross, Daniel Verkamp | `bink_decoder.cpp` (`Audio`) |
| `libavcodec/wma_freqs.c` (frequências críticas) | (FFmpeg) | 25 números em `bink_decoder.cpp` |

## O que mudou no porte
- C++ sem as estruturas do FFmpeg (`AVFrame`, `VLC`, `GetBitContext`, `av_tx`): leitor de bits little-endian, tabela de Huffman de
  4 bits e a DCT-III do áudio foram escritos aqui.
- Só as versões de Bink depois da 'b' (a demo é 'i'); sem canal alfa; áudio só DCT (RDFT recusado com mensagem).
- A lógica de cada bloco segue o original linha a linha (mesmos nomes: `read_tree`, `read_bundle`, `read_colors`, `read_dcs`,
  `read_dct_coeffs`, `read_residue`, `bink_decode_plane`, `decode_block`).

## Conferido
`viewer/tests/test_bink.cpp` + o próprio FFmpeg 6.1.1, nos dois vídeos da demo:
- vídeo YUV **idêntico byte a byte** ao `ffmpeg -f rawvideo -pix_fmt yuv420p` (230 e 185 quadros);
- áudio com diferença máxima de 4,5e-7 (≈135 dB de relação sinal/erro) contra `ffmpeg -f f32le`;
- depois da conversão `.f3v` (int16 + RGB): no máximo 1 de diferença no áudio e 0,08/255 de média na imagem (o FFmpeg com
  `-sws_flags neighbor+accurate_rnd+full_chroma_int`, o mesmo croma sem filtro do F3VB).

## Licença
GNU Lesser General Public License 2.1 ou posterior: texto completo em `COPYING.LGPLv2.1` (desta pasta). O código-fonte do porte vai junto
do pacote do F3VB (`viewer/src/bink/`), e o resto do F3VB não fica sujeito à LGPL por usar esse módulo (ele pode ser trocado ou
recompilado à parte: é um arquivo `.cpp` com uma interface pequena em `bink_decoder.h`).
