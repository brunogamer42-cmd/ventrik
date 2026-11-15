#include "relay/codigos.h"
#include "relay/filtros.h"
#include <algorithm>
#include <iterator>

namespace ventrik::relay {

Codigos::Codigos(std::size_t por_servidor, std::size_t en_total)
    : por_servidor_(por_servidor), en_total_(en_total) {}

void Codigos::vencer(std::uint64_t ahora_ms) {
  for (auto it = codigos_.begin(); it != codigos_.end();) {
    if (it->second.vence_ms <= ahora_ms) {
      it = codigos_.erase(it);
    } else {
      ++it;
    }
  }
}

bool Codigos::anotar(std::uint32_t servidor, const protocolo::RelayAnotarCodigo& pedido, std::uint64_t ahora_ms) {
  vencer(ahora_ms);
  const std::uint64_t vence = vence_recortado(pedido.vence_ms, ahora_ms);
  if (vence == 0) {
    return false;
  }
  auto it = codigos_.find(pedido.huella_lenta);
  if (it != codigos_.end()) {
    if (it->second.servidor != servidor) {
      return false;
    }
    it->second.vence_ms = vence;
    it->second.prueba = pedido.prueba;
    return true;
  }
  const auto en_servidor = std::count_if(
    codigos_.begin(),
    codigos_.end(),
    [servidor](const auto& entrada) { return entrada.second.servidor == servidor; });
  if (static_cast<std::size_t>(en_servidor) >= por_servidor_ || codigos_.size() >= en_total_) {
    return false;
  }
  codigos_.emplace(pedido.huella_lenta, Codigo{servidor, vence, pedido.prueba});
  return true;
}

void Codigos::quitar(std::uint32_t servidor, const HuellaLenta& huella_lenta) {
  auto it = codigos_.find(huella_lenta);
  if (it != codigos_.end() && it->second.servidor == servidor) {
    codigos_.erase(it);
  }
}

void Codigos::quitar_de(std::uint32_t servidor) {
  for (auto it = codigos_.begin(); it != codigos_.end();) {
    if (it->second.servidor == servidor) {
      it = codigos_.erase(it);
    } else {
      ++it;
    }
  }
}

std::optional<std::uint32_t> Codigos::buscar(const HuellaLenta& huella_lenta, std::uint64_t ahora_ms) {
  vencer(ahora_ms);
  auto it = codigos_.find(huella_lenta);
  if (it == codigos_.end()) {
    return std::nullopt;
  }
  return it->second.servidor;
}

PruebaLenta Codigos::prueba_de(const HuellaLenta& huella_lenta) const {
  const auto it = codigos_.find(huella_lenta);
  return it == codigos_.end() ? PruebaLenta{} : it->second.prueba;
}

}
