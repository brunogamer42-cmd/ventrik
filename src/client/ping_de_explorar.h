#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "common/cifrado/huella.h"
#include "common/protocol/directorio_fichas.h"
#include "common/red/red.h"

namespace ventrik::cliente {

using InstanteDeExplorar = std::chrono::steady_clock::time_point;
using ClaveDeRelay = std::pair<cifrado::Huella::Bytes, std::string>;

constexpr std::chrono::milliseconds kEntrePings{200};
constexpr std::chrono::milliseconds kEsperaDePing{2000};
constexpr std::chrono::milliseconds kPlazoPingRelay{3000};
constexpr std::chrono::minutes kVentanaDeRelays{5};
constexpr std::size_t kMaximoRelaysPorVentana = 16;
constexpr std::size_t kMaximoPingsGuardados = 256;
constexpr int kPingsDirectos = 3;

struct PingsDeExplorar {
  std::map<cifrado::Huella::Bytes, std::uint16_t> directos;
  std::map<ClaveDeRelay, std::uint16_t> relays;
};

ClaveDeRelay clave_de_relay(const protocolo::RelayDeFicha& relay);

class TopeDeRelays {
 public:
  std::optional<protocolo::RelayDeFicha> siguiente(const std::vector<protocolo::RelayDeFicha>& visibles,
                                                   InstanteDeExplorar ahora);
  std::optional<InstanteDeExplorar> proximo(const std::vector<protocolo::RelayDeFicha>& visibles,
                                           InstanteDeExplorar ahora) const;

 private:
  std::map<ClaveDeRelay, InstanteDeExplorar> medidos_;
  std::deque<InstanteDeExplorar> ultimos_;
  std::optional<InstanteDeExplorar> ultimo_;
};

std::uint16_t ping_de(const protocolo::FichaPublica& ficha, const PingsDeExplorar& pings);
std::optional<std::uint16_t> medir_directo(const red::Direccion& servidor, const red::Socket* cancelar);
std::optional<std::uint16_t> medir_relay(const protocolo::RelayDeFicha& relay, const red::Socket* cancelar);

}
