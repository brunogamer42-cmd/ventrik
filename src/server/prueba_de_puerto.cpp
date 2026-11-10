#include "server/prueba_de_puerto.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>
#include <winsock2.h>
#include <windows.h>
#include "common/cifrado/secreto.h"
#include "common/protocol/hostear.h"
#include "common/protocol/pedidos.h"
#include "common/protocol/relay.h"
#include "common/red/red.h"
#include "server/upnp.h"

namespace ventrik::servidor {
namespace {
constexpr std::chrono::milliseconds kPlazoDeSaludoPrueba{2000};
constexpr std::chrono::milliseconds kVueltaDePrueba{1000};

bool de_un_relay(const std::vector<red::Direccion>& relays, const red::Direccion& origen) {
  return std::any_of(relays.begin(), relays.end(),
                     [&origen](const red::Direccion& relay) { return red::misma_ip(relay, origen); });
}

std::optional<protocolo::SaludoBinario> leer_saludo_de(const red::Socket& conexion) {
  std::vector<std::uint8_t> juntado;
  std::array<char, protocolo::kBytesSaludoBinario> buffer{};
  const auto hasta = std::chrono::steady_clock::now() + kPlazoDeSaludoPrueba;
  while (juntado.size() < protocolo::kBytesSaludoBinario) {
    const auto ahora = std::chrono::steady_clock::now();
    if (ahora >= hasta) { cifrado::borrar(juntado); return std::nullopt; }
    const auto falta = std::chrono::duration_cast<std::chrono::milliseconds>(hasta - ahora);
    if (red::esperar(conexion, true, false, falta) != red::Espera::lista) { cifrado::borrar(juntado); return std::nullopt; }
    const int a_leer = static_cast<int>(protocolo::kBytesSaludoBinario - juntado.size());
    const int leidos = recv(static_cast<SOCKET>(conexion.get()), buffer.data(), a_leer, 0);
    if (leidos < 0) {
      if (WSAGetLastError() == WSAEWOULDBLOCK) continue;
      cifrado::borrar(juntado); return std::nullopt;
    }
    if (leidos <= 0) { cifrado::borrar(juntado); return std::nullopt; }
    for (int i = 0; i < leidos; ++i) {
      juntado.push_back(static_cast<std::uint8_t>(static_cast<unsigned char>(buffer[static_cast<std::size_t>(i)])));
    }
  }
  auto saludo = protocolo::leer_saludo(juntado);
  cifrado::borrar(juntado);
  return saludo;
}

void escribir_listo(protocolo::EstadoUpnp estado) {
  const HANDLE manija = GetStdHandle(STD_OUTPUT_HANDLE);
  if (manija == nullptr || manija == INVALID_HANDLE_VALUE) return;
  const std::uint8_t byte = static_cast<std::uint8_t>(estado);
  DWORD escritos = 0;
  WriteFile(manija, &byte, static_cast<DWORD>(1), &escritos, nullptr);
}

void atender_conexion(PruebaDePuerto& prueba, const protocolo::PedidoProbarPuerto& pedido,
                      const red::Socket& escucha, bool& tcp) {
  bool fallo = false;
  auto aceptado = red::aceptar(escucha, fallo);
  if (!aceptado) return;
  if (!de_un_relay(pedido.relays, aceptado->second)) return;
  const auto saludo = leer_saludo_de(aceptado->first);
  if (!saludo) return;
  const auto respuesta = prueba.atender_tcp(*saludo, aceptado->second, std::chrono::steady_clock::now());
  if (!respuesta) return;
  const int enviados = send(static_cast<SOCKET>(aceptado->first.get()),
                            reinterpret_cast<const char*>(respuesta->data()),
                            static_cast<int>(respuesta->size()), 0);
  if (enviados == static_cast<int>(protocolo::kBytesSaludoBinario)) tcp = true;
}

void atender_datagrama(PruebaDePuerto& prueba, const red::Socket& udp, bool& llego_udp) {
  std::array<std::uint8_t, 64> buffer{};
  const auto recibido = red::recibir_de(udp, buffer);
  if (!recibido || recibido->largo == 0) return;
  const auto control = protocolo::leer_control_udp(gsl::span<const std::uint8_t>(buffer.data(), recibido->largo));
  if (!control) return;
  const auto respuesta = prueba.atender_udp(*control, recibido->origen, std::chrono::steady_clock::now());
  if (respuesta && red::enviar_a(udp, recibido->origen, *respuesta)) llego_udp = true;
}
}

int probar_puerto(const protocolo::PedidoProbarPuerto& pedido, const std::wstring& programa,
                  const std::wstring& carpeta) {
  const red::Inicio inicio_red;
  if (!inicio_red.ok() || pedido.puerto == 0 || pedido.puerto == red::kPuertoRedLocal || pedido.relays.empty()) {
    return static_cast<int>(protocolo::SalidaServidor::uso);
  }
  red::Direccion donde; donde.puerto = pedido.puerto;
  const red::Socket escucha = red::escuchar(donde);
  const red::Socket udp = red::abrir_udp(donde);
  if (!escucha.valido() || !udp.valido()) return static_cast<int>(protocolo::SalidaServidor::arranque);
  protocolo::PedidoUpnp upnp;
  upnp.puerto = pedido.puerto; upnp.segundos = protocolo::kSegundosProbarPuerto;
  upnp.descripcion_url = pedido.descripcion_url;
  protocolo::EstadoUpnp estado = protocolo::EstadoUpnp::apagado;
  if (pedido.upnp) {
    const auto puesto = upnp_en_la_caja(upnp, programa, carpeta, kTiempoUpnp, nullptr);
    estado = puesto ? puesto->estado : protocolo::EstadoUpnp::fallo;
  }
  PruebaDePuerto prueba;
  prueba.esperar(pedido.numero, pedido.relays, std::chrono::steady_clock::now());
  escribir_listo(estado);
  bool tcp = false; bool llego_udp = false;
  while (prueba.esperando() && !(tcp && llego_udp)) {
    fd_set lectura;
    FD_ZERO(&lectura);
    FD_SET(static_cast<SOCKET>(udp.get()), &lectura);
    FD_SET(static_cast<SOCKET>(escucha.get()), &lectura);
    const auto microsegundos = std::chrono::duration_cast<std::chrono::microseconds>(kVueltaDePrueba).count();
    timeval vuelta{};
    vuelta.tv_sec = static_cast<long>(microsegundos / 1000000);
    vuelta.tv_usec = static_cast<long>(microsegundos % 1000000);
    const int listos = select(0, &lectura, nullptr, nullptr, &vuelta);
    if (listos < 0) break;
    if (FD_ISSET(static_cast<SOCKET>(udp.get()), &lectura)) atender_datagrama(prueba, udp, llego_udp);
    if (FD_ISSET(static_cast<SOCKET>(escucha.get()), &lectura)) atender_conexion(prueba, pedido, escucha, tcp);
    prueba.revisar(std::chrono::steady_clock::now());
  }
  if (pedido.upnp) {
    upnp.accion = protocolo::AccionUpnp::quitar;
    upnp_en_la_caja(upnp, programa, carpeta, kTiempoQuitarUpnp, nullptr);
  }
  if (tcp && llego_udp) return static_cast<int>(protocolo::SalidaServidor::bien);
  return static_cast<int>(protocolo::SalidaServidor::error);
}
}
