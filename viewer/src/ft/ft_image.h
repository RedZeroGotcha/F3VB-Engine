// v24.2: imagens da interface do Tactics que nao sao .zar: PNG (fontes) e JPEG (menu, carregamento, vitoria e derrota; de base e progressivo).
// Codigo NOSSO, escrito pelas especificacoes (PNG: RFC 2083; JPEG: ITU T.81). Arquivo estragado devolve false, nunca derruba.
#pragma once
#include <cstdint>
#include <string>
#include <vector>
namespace ft {
bool read_png(const std::uint8_t* d, std::size_t n, std::vector<std::uint8_t>& rgba, int& w, int& h, std::string& err);
bool read_jpeg(const std::uint8_t* d, std::size_t n, std::vector<std::uint8_t>& rgba, int& w, int& h, std::string& err);
}
