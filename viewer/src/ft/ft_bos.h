// v23.4: base de reconhecimento do Fallout Tactics (plano v24, opcao A da licenca: codigo NOSSO; o FreeFT so serviu de documentacao do
// formato). Os .bos do Tactics (core.bos e os de cada idioma) sao arquivos ZIP comuns (PKZIP 2.0: "PK\3\4", diretorio central no fim).
// Aqui: ler o diretorio central, listar as entradas e extrair uma entrada (guardada ou "deflate", RFC 1951 - inflate proprio, sem zlib).
// So leitura: nada e gravado na pasta do jogo.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace ft {

struct BosEntry {
    std::string name;              // caminho dentro do .bos, com '/' (ex.: "gui/mainmenu/background.zar")
    std::uint32_t method = 0;      // 0 guardado, 8 deflate
    std::uint32_t crc = 0, csize = 0, usize = 0, local_offset = 0;
};

class BosArchive {
public:
    bool open(const std::string& path, std::string& err);
    const std::vector<BosEntry>& entries() const { return entries_; }
    const BosEntry* find(const std::string& name) const;               // sem diferenca de maiusculas, '\\' ou '/'
    bool read(const BosEntry& e, std::vector<std::uint8_t>& out, std::string& err) const;
    const std::string& path() const { return path_; }
private:
    std::string path_;
    std::vector<BosEntry> entries_;
};

// RFC 1951 (deflate cru, sem cabecalho zlib). Devolve false se o fluxo estiver quebrado.
bool inflate_raw(const std::uint8_t* in, std::size_t n, std::vector<std::uint8_t>& out, std::size_t expected, std::string& err);
std::uint32_t crc32(const std::uint8_t* d, std::size_t n);

}  // namespace ft
