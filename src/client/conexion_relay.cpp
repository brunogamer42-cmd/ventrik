#include <winsock2.h>

#include <chrono>
#include <optional>
#include <vector>

#include "client/conexion.h"
#include "client/direcciones_aceptables.h"
#include "common/protocol/relay.h"

namespace ventrik::cliente {

std::optional<red::Conectado> abrir_por_relay(const protocolo::Camino& relay, const cifrado::Huella& huella,
                                              const OpcionesConexion& opciones) {
  std::vector<red::Direccion> destinos;
  if (relay.tipo == protocolo::TipoDeCamino::nombre) {
    destinos = solo_aceptables(red::resolver(relay.nombre, relay.direccion.puerto));
  } else {
    destinos.push_back(relay.direccion);
  }
  if (destinos.empty()) {
    return std::nullopt;
  }
  auto conectado = red::conectar_a_alguna(destinos, opciones.tiempo_para_conectar, opciones.cancelar,
                                           opciones.origen ? &*opciones.origen : nullptr);
  if (!conectado) {
    return std::nullopt;
  }
  const auto saludo = protocolo::armar_saludo(
      protocolo::SaludoBinario{protocolo::ClaseDeSaludo::puente, huella.bytes()});
  const auto limite = std::chrono::steady_clock::now() + opciones.tiempo_para_saludar;
  std::size_t mandados = 0;
  while (mandados < saludo.size()) {
    const auto ahora = std::chrono::steady_clock::now();
    if (ahora >= limite) {
      return std::nullopt;
    }
    const int enviados = send(static_cast<SOCKET>(conectado->socket.get()),
                              reinterpret_cast<const char*>(saludo.data() + mandados),
                              static_cast<int>(saludo.size() - mandados), 0);
    if (enviados > 0) {
      mandados += static_cast<std::size_t>(enviados);
    } else if (enviados == SOCKET_ERROR && WSAGetLastError() == WSAEWOULDBLOCK) {
      const auto falta = std::chrono::duration_cast<std::chrono::milliseconds>(limite - ahora);
      if (red::esperar(conectado->socket, false, true, falta, opciones.cancelar) != red::Espera::lista) {
        return std::nullopt;
      }
    } else {
      return std::nullopt;
    }
  }
  return conectado;
}

}
