#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>

#include "common/protocol/relay.h"

namespace ventrik::relay {

using HuellaLenta = std::array<std::uint8_t, protocolo::kBytesHuellaLenta>;

class Codigos {
 public:
  explicit Codigos(std::size_t por_servidor = 64, std::size_t en_total = 2048);

  bool anotar(std::uint32_t servidor, const protocolo::RelayAnotarCodigo& pedido, std::uint64_t ahora_ms);
  void quitar(std::uint32_t servidor, const HuellaLenta& huella_lenta);
  void quitar_de(std::uint32_t servidor);
  std::optional<std::uint32_t> buscar(const HuellaLenta& huella_lenta, std::uint64_t ahora_ms);
  std::size_t cantidad() const { return codigos_.size(); }
  void vencer(std::uint64_t ahora_ms);

 private:
  struct Codigo {
    std::uint32_t servidor = 0;
    std::uint64_t vence_ms = 0;
  };

  std::size_t por_servidor_;
  std::size_t en_total_;
  std::map<HuellaLenta, Codigo> codigos_;
};

}
