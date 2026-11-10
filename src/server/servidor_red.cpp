#include "server/servidor.h"

#include <algorithm>
#include <array>
#include <chrono>

#include <winsock2.h>

#include "common/protocol/relay.h"

namespace ventrik::servidor {
namespace {
using protocolo::MotivoNegado;
using protocolo::TipoMensaje;
}

Servidor::PrimerByte Servidor::mirar_primer_byte(const red::Socket& socket, const red::Direccion& origen,
                                                 std::vector<std::uint8_t>& juntado) {
  auto s = static_cast<SOCKET>(socket.get());
  if (juntado.empty()) {
    std::array<char, 1> mira{};
    auto leido = recv(s, mira.data(), 1, MSG_PEEK);
    if (leido < 0 && WSAGetLastError() == WSAEWOULDBLOCK) {
      return PrimerByte::esperar;
    }
    if (leido != 1) {
      avisar(Evento::rechazo_cifrado, origen);
      falla(origen);
      return PrimerByte::cerrar;
    }
    auto clase = protocolo::clase_de_saludo(static_cast<std::uint8_t>(static_cast<unsigned char>(mira[0])));
    if (clase == protocolo::ClaseDeSaludo::tls) {
      return PrimerByte::tls;
    }
    if (clase != protocolo::ClaseDeSaludo::prueba) {
      avisar(Evento::rechazo_cifrado, origen);
      falla(origen);
      return PrimerByte::cerrar;
    }
  }
  auto faltan = static_cast<int>(protocolo::kBytesSaludoBinario - juntado.size());
  std::array<char, protocolo::kBytesSaludoBinario> buffer{};
  auto leido = recv(s, buffer.data(), faltan, 0);
  if (leido < 0 && WSAGetLastError() == WSAEWOULDBLOCK) {
    return PrimerByte::esperar;
  }
  if (leido <= 0) {
    avisar(Evento::rechazo_saludo, origen);
    falla(origen);
    cifrado::borrar(juntado);
    juntado.clear();
    return PrimerByte::cerrar;
  }
  for (int i = 0; i < leido; ++i) {
    juntado.push_back(static_cast<std::uint8_t>(static_cast<unsigned char>(buffer[i])));
  }
  std::fill(buffer.begin(), buffer.end(), 0);
  if (juntado.size() < protocolo::kBytesSaludoBinario) {
    return PrimerByte::esperar;
  }
  auto saludo = protocolo::leer_saludo(juntado);
  if (saludo && saludo->clase == protocolo::ClaseDeSaludo::prueba) {
    auto respuesta = prueba_.atender_tcp(*saludo, origen, std::chrono::steady_clock::now());
    if (respuesta) {
      send(s, reinterpret_cast<const char*>(respuesta->data()), static_cast<int>(respuesta->size()), 0);
    }
  } else {
    avisar(Evento::rechazo_saludo, origen);
    falla(origen);
  }
  cifrado::borrar(juntado);
  juntado.clear();
  return PrimerByte::cerrar;
}

bool Servidor::atender_control_udp(gsl::span<const std::uint8_t> datagrama, const red::Direccion& origen) {
  if (datagrama.size() < protocolo::kBytesNumeroDeVoz) {
    return false;
  }
  for (std::size_t i = 0; i < protocolo::kBytesNumeroDeVoz; ++i) {
    if (datagrama[i] != 0) {
      return false;
    }
  }
  auto control = protocolo::leer_control_udp(datagrama);
  if (!control) {
    return true;
  }
  auto ahora = std::chrono::steady_clock::now();
  if (control->tipo == protocolo::TipoDeControlUdp::prueba) {
    auto respuesta = prueba_.atender_udp(*control, origen, ahora);
    if (respuesta) {
      red::enviar_a(udp_, origen, *respuesta);
    }
  } else {
    puente_.atender_udp(*control, origen, ahora);
  }
  return true;
}

void Servidor::atender_red(Instante ahora) {
  if (red_local_.socket() != nullptr) {
    red_local_.atender(datos_para_red_local(), ahora);
  }
  puente_.atender(ahora);
  prueba_.revisar(ahora);
}

std::vector<red::Direccion> Servidor::direcciones_de_relays() const {
  std::vector<red::Direccion> direcciones;
  for (const auto& relay : config_red_.relays) {
    if (relay.camino.tipo != protocolo::TipoDeCamino::nombre) {
      direcciones.push_back(relay.camino.direccion);
    }
  }
  return direcciones;
}

void Servidor::crear_invitacion(Conexion& conexion, const protocolo::Marco& marco) {
  if (!protocolo::leer_mensaje<protocolo::CrearInvitacion>(marco.cuerpo)) {
    error_de_protocolo(conexion);
    return;
  }
  negar(conexion, TipoMensaje::crear_invitacion, MotivoNegado::sin_permiso);
}

void Servidor::pedir_invitaciones(Conexion& conexion, const protocolo::Marco& marco) {
  if (!protocolo::leer_mensaje<protocolo::PedirInvitaciones>(marco.cuerpo)) {
    error_de_protocolo(conexion);
    return;
  }
  negar(conexion, TipoMensaje::pedir_invitaciones, MotivoNegado::sin_permiso);
}

void Servidor::anular_invitacion(Conexion& conexion, const protocolo::Marco& marco) {
  if (!protocolo::leer_mensaje<protocolo::AnularInvitacion>(marco.cuerpo)) {
    error_de_protocolo(conexion);
    return;
  }
  negar(conexion, TipoMensaje::anular_invitacion, MotivoNegado::sin_permiso);
}

void Servidor::cambiar_config_de_red(Conexion& conexion, const protocolo::Marco& marco) {
  if (!protocolo::leer_mensaje<protocolo::CambiarConfigDeRed>(marco.cuerpo)) {
    error_de_protocolo(conexion);
    return;
  }
  negar(conexion, TipoMensaje::cambiar_config_de_red, MotivoNegado::sin_permiso);
}
}
