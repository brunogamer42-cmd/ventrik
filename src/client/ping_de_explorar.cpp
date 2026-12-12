#include "client/ping_de_explorar.h"
#include "common/cifrado/inicio.h"
#include "common/protocol/directorio.h"
#include "common/protocol/ping_publico.h"
#include <algorithm>
#include <array>
namespace ventrik::cliente {
namespace {
std::uint64_t numero_al_azar_distinto_de_cero() { std::uint64_t n = 0;
  if (cifrado::aleatorio(nullptr, reinterpret_cast<unsigned char*>(&n), sizeof(n)) != 0) return 1;
  return n == 0 ? 1 : n;
}
}
ClaveDeRelay clave_de_relay(const protocolo::RelayDeFicha& relay) {
  return {relay.huella, red::a_texto(red::normalizada(relay.camino.direccion))};
}
std::optional<protocolo::RelayDeFicha> TopeDeRelays::siguiente(const std::vector<protocolo::RelayDeFicha>& visibles,
                                                               InstanteDeExplorar ahora) {
  while (!ultimos_.empty() && ahora - ultimos_.front() > kVentanaDeRelays) ultimos_.pop_front();
  for (auto it = medidos_.begin(); it != medidos_.end();) {
    if (ahora - it->second > kVentanaDeRelays) it = medidos_.erase(it);
    else ++it;
  }
  if ((ultimo_ && ahora - *ultimo_ < kEntrePings) || ultimos_.size() >= kMaximoRelaysPorVentana) return std::nullopt;
  for (const auto& relay : visibles) {
    const auto clave = clave_de_relay(relay);
    if (medidos_.find(clave) != medidos_.end()) continue;
    medidos_[clave] = ahora; ultimos_.push_back(ahora);
    ultimo_ = ahora;
    return relay;
  }
  return std::nullopt;
}
std::optional<InstanteDeExplorar> TopeDeRelays::proximo(const std::vector<protocolo::RelayDeFicha>& visibles,
                                                        InstanteDeExplorar ahora) const {
  bool hay = false;
  for (const auto& relay : visibles) {
    const auto it = medidos_.find(clave_de_relay(relay));
    if (it == medidos_.end() || ahora - it->second > kVentanaDeRelays) { hay = true; break; }
  }
  if (!hay) return std::nullopt;
  auto cuando = ultimo_ ? *ultimo_ + kEntrePings : ahora;
  std::optional<InstanteDeExplorar> mas_viejo; std::size_t en_ventana = 0;
  for (const auto& instante : ultimos_) {
    if (ahora - instante > kVentanaDeRelays) continue;
    if (!mas_viejo || instante < *mas_viejo) mas_viejo = instante;
    ++en_ventana;
  }
  if (en_ventana >= kMaximoRelaysPorVentana && mas_viejo) cuando = std::max(cuando, *mas_viejo + kVentanaDeRelays);
  return std::max(cuando, ahora);
}
std::uint16_t ping_de(const protocolo::FichaPublica& ficha, const PingsDeExplorar& pings) {
  if (ficha.relay) {
    if (ficha.ms_al_relay == protocolo::kSinMedir) return protocolo::kSinMedir;
    const auto it = pings.relays.find(clave_de_relay(*ficha.relay));
    if (it == pings.relays.end()) return protocolo::kSinMedir;
    const auto suma = static_cast<std::uint32_t>(it->second) + static_cast<std::uint32_t>(ficha.ms_al_relay);
    return static_cast<std::uint16_t>(std::min<std::uint32_t>(suma, 0xFFFE));
  }
  if (ficha.directo) {
    const auto it = pings.directos.find(ficha.huella);
    if (it != pings.directos.end()) return it->second;
  }
  return protocolo::kSinMedir;
}

std::optional<std::uint16_t> medir_directo(const red::Direccion& servidor, const red::Socket* cancelar) {
  auto socket = red::conectar_udp(servidor);
  if (!socket.valido()) {
    return std::nullopt;
  }
  std::array<std::uint64_t, static_cast<std::size_t>(kPingsDirectos)> numeros{};
  for (auto& numero : numeros) {
    numero = numero_al_azar_distinto_de_cero();
  }
  std::array<InstanteDeExplorar, static_cast<std::size_t>(kPingsDirectos)> envios{};
  std::array<bool, static_cast<std::size_t>(kPingsDirectos)> enviado{};
  std::optional<std::uint16_t> mejor;
  const auto inicio = std::chrono::steady_clock::now();
  const auto limite = inicio + kEsperaDePing;
  int siguiente = 0;
  std::array<std::uint8_t, 128> datos{};
  while (true) {
    const auto ahora = std::chrono::steady_clock::now();
    if (ahora >= limite) {
      break;
    }
    while (siguiente < kPingsDirectos) {
      const auto cuando = inicio + kEntrePings * siguiente;
      if (ahora < cuando) {
        break;
      }
      const auto ping = protocolo::armar_ping_publico(numeros[siguiente]);
      if (!red::enviar_a(socket, servidor, ping)) {
        return mejor;
      }
      envios[siguiente] = ahora;
      enviado[siguiente] = true;
      ++siguiente;
    }
    auto despertar = limite;
    if (siguiente < kPingsDirectos) {
      despertar = std::min(despertar, inicio + kEntrePings * siguiente);
    }
    auto falta = std::chrono::duration_cast<std::chrono::milliseconds>(despertar - ahora);
    if (falta.count() <= 0) {
      continue;
    }
    const auto estado = red::esperar(socket, true, false, falta, cancelar);
    if (estado == red::Espera::error) {
      break;
    }
    if (estado != red::Espera::lista) {
      continue;
    }
    const auto recibido = red::recibir_de(socket, datos);
    if (!recibido) {
      break;
    }
    if (red::normalizada(recibido->origen) != red::normalizada(servidor)) {
      continue;
    }
    const auto numero = protocolo::leer_pong_publico(gsl::span<const std::uint8_t>(datos.data(), recibido->largo));
    if (!numero) {
      continue;
    }
    for (std::size_t i = 0; i < numeros.size(); ++i) {
      if (!enviado[i] || numeros[i] != *numero) {
        continue;
      }
      const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - envios[i]).count();
      auto valor = static_cast<std::int64_t>(ms);
      if (valor < 1) {
        valor = 1;
      } else if (valor > 0xFFFE) {
        valor = 0xFFFE;
      }
      const auto medido = static_cast<std::uint16_t>(valor);
      if (!mejor || medido < *mejor) {
        mejor = medido;
      }
    }
  }
  return mejor;
}

}
