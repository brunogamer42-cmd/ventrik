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
    if (leido < 0) {
      auto error = WSAGetLastError();
      if (error == WSAEWOULDBLOCK) {
        return PrimerByte::esperar;
      }
      if (error == WSAECONNRESET) {
        return PrimerByte::cerrar;
      }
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

const red::Socket& Servidor::udp_para(const red::Direccion& destino) const {
  if (udp_otra_.valido() && red::normalizada(destino).familia != familia_principal_) {
    return udp_otra_;
  }
  return udp_;
}

bool Servidor::abrir_sockets() {
  const red::Direccion pedida = red::normalizada(opciones_.escuchar);
  const bool en_todas = (pedida.familia == red::Familia::ipv4 && pedida.ipv4 == 0u) ||
                        (pedida.familia == red::Familia::ipv6 &&
                         std::all_of(pedida.ipv6.begin(), pedida.ipv6.end(), [](std::uint8_t b) { return b == 0; }));
  const bool local = (pedida.familia == red::Familia::ipv4 && pedida.ipv4 == 0x7F000001u) ||
                     (pedida.familia == red::Familia::ipv6 && pedida.ipv6.back() == 1 &&
                      std::all_of(pedida.ipv6.begin(), pedida.ipv6.end() - 1, [](std::uint8_t b) { return b == 0; }));
  std::vector<red::Direccion> donde;
  if (en_todas && !config_red_.placa.empty()) {
    for (const auto& placa : red::placas()) {
      if (placa.id != config_red_.placa) {
        continue;
      }
      tipo_de_placa_ = placa.tipo;
      bool hay4 = false;
      bool hay6 = false;
      for (const auto& ip : placa.ips) {
        if (ip.red.direccion.familia == red::Familia::ipv4 && !hay4) {
          red::Direccion dir = red::normalizada(ip.red.direccion);
          dir.puerto = pedida.puerto;
          donde.push_back(dir);
          hay4 = true;
        } else if (ip.red.direccion.familia == red::Familia::ipv6 && ip.para_invitar && !hay6) {
          red::Direccion dir = red::normalizada(ip.red.direccion);
          dir.puerto = pedida.puerto;
          donde.push_back(dir);
          hay6 = true;
        }
      }
      break;
    }
    falta_la_placa_ = donde.empty();
  } else if (en_todas) {
    donde.push_back(pedida);
    red::Direccion otra{};
    otra.familia = pedida.familia == red::Familia::ipv4 ? red::Familia::ipv6 : red::Familia::ipv4;
    otra.puerto = pedida.puerto;
    donde.push_back(otra);
  } else if (local) {
    donde.push_back(pedida);
    red::Direccion otra{};
    if (pedida.familia == red::Familia::ipv4) {
      otra.familia = red::Familia::ipv6;
      otra.ipv6.back() = 1;
    } else {
      otra.familia = red::Familia::ipv4;
      otra.ipv4 = 0x7F000001u;
    }
    otra.puerto = pedida.puerto;
    donde.push_back(otra);
  } else {
    donde.push_back(pedida);
  }
  if (donde.empty()) {
    return false;
  }
  for (int i = 0; i < 8 && !udp_.valido(); ++i) {
    escucha_ = red::escuchar(donde[0]);
    auto local_abierta = red::direccion_local(escucha_);
    if (!escucha_.valido() || !local_abierta) {
      break;
    }
    puerto_ = local_abierta->puerto;
    red::Direccion para_udp = donde[0];
    para_udp.puerto = puerto_;
    udp_ = red::abrir_udp(para_udp);
    if (donde[0].puerto != 0) {
      break;
    }
  }
  if (!udp_.valido()) {
    escucha_ = red::Socket();
    return false;
  }
  familia_principal_ = donde[0].familia;
  if (donde.size() > 1u) {
    red::Direccion otra = donde[1];
    otra.puerto = puerto_;
    escucha_otra_ = red::escuchar(otra);
    if (escucha_otra_.valido()) {
      udp_otra_ = red::abrir_udp(otra);
      if (!udp_otra_.valido()) {
        escucha_otra_ = red::Socket();
      }
    }
  }
  return true;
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
      red::enviar_a(udp_para(origen), origen, *respuesta);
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
