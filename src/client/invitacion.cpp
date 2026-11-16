#include "client/invitacion.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <variant>

#include "common/cifrado/base32.h"
#include "common/cifrado/inicio.h"
#include "common/cifrado/secreto.h"

namespace ventrik::cliente {
namespace {
void sumar_directas(protocolo::Caminos& caminos, const std::vector<red::Direccion>& directas) {
  for (const auto& direccion : directas) {
    if (caminos.directos.size() >= protocolo::kMaximoCaminosDirectos) {
      break;
    }
    auto tipo = direccion.familia == red::Familia::ipv4 ? protocolo::TipoDeCamino::ipv4 : protocolo::TipoDeCamino::ipv6;
    bool repetida = false;
    for (const auto& existente : caminos.directos) {
      if (red::normalizada(existente.direccion) == red::normalizada(direccion)) {
        repetida = true;
        break;
      }
    }
    if (!repetida) {
      caminos.directos.push_back(protocolo::Camino{tipo, direccion, {}});
    }
  }
}
}
protocolo::ReglasDeEnlace reglas_de_esta_pc() {
  protocolo::ReglasDeEnlace reglas;
  for (const auto& placa : red::placas()) {
    for (const auto& ip : placa.ips) {
      reglas.redes.push_back(ip.red);
    }
  }
  reglas.permitir_esta_pc = false;
  return reglas;
}
InvitacionLeida leer_invitacion(std::string_view texto, const protocolo::ReglasDeEnlace& reglas) {
  if (std::all_of(texto.begin(), texto.end(), [](char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; })) {
    return InvitacionLeida{};
  }
  std::optional<protocolo::Enlace> enlace = protocolo::leer_enlace(texto, reglas);
  if (!enlace) {
    std::optional<protocolo::CodigoCorto> codigo = protocolo::leer_codigo_corto(texto);
    if (codigo) {
      enlace = protocolo::EnlaceCorto{*codigo};
    }
  }

  InvitacionLeida resultado;
  resultado.lectura = LecturaDeInvitacion::ilegible;
  if (!enlace) {
    return resultado;
  }
  if (auto* invitacion = std::get_if<protocolo::EnlaceDeInvitacion>(&*enlace)) {
    resultado.lectura = LecturaDeInvitacion::enlace;
    resultado.huella = invitacion->huella;
    resultado.relay = invitacion->caminos.relay;
    for (const auto& camino : invitacion->caminos.directos) {
      if (camino.tipo != protocolo::TipoDeCamino::nombre) {
        resultado.direcciones.push_back(camino.direccion);
      }
    }
    auto uso = std::make_shared<protocolo::UsarInvitacion>();
    uso->clase = protocolo::ClaseDeInvitacion::enlace;
    uso->secreto = invitacion->secreto;
    resultado.uso = std::move(uso);
  } else if (auto* corto = std::get_if<protocolo::EnlaceCorto>(&*enlace)) {
    resultado.lectura = LecturaDeInvitacion::codigo;
    auto uso = std::make_shared<protocolo::UsarInvitacion>();
    uso->clase = protocolo::ClaseDeInvitacion::codigo_corto;
    uso->codigo = corto->codigo;
    resultado.uso = std::move(uso);
  }
  return resultado;
}
std::optional<protocolo::PrimeraInvitacion> primera_invitacion(const protocolo::OpcionesDeInvitacion& opciones) {
  if (!protocolo::es_opciones_de_invitacion_validas(opciones)) {
    return std::nullopt;
  }

  std::optional<protocolo::PrimeraInvitacion> invitacion;
  invitacion.emplace();
  invitacion->opciones = opciones;

  if (cifrado::aleatorio(nullptr, invitacion->secreto.data(), invitacion->secreto.size()) != 0) {
    return std::nullopt;
  }

  std::array<std::uint8_t, 5> azar{};
  if (cifrado::aleatorio(nullptr, azar.data(), azar.size()) != 0) {
    cifrado::borrar(invitacion->secreto);
    return std::nullopt;
  }

  std::string base32 = cifrado::a_base32(azar, false);
  auto codigo = protocolo::leer_codigo_corto(base32);
  cifrado::borrar(azar);

  if (!codigo) {
    cifrado::borrar(invitacion->secreto);
    return std::nullopt;
  }

  invitacion->codigo = *codigo;
  return invitacion;
}
std::string enlace_para_compartir(const protocolo::SecretoInvitacion& secreto, const cifrado::Huella::Bytes& huella,
                                  const protocolo::Caminos& caminos, const std::vector<red::Direccion>& extra) {
  protocolo::EnlaceDeInvitacion enlace;
  enlace.secreto = secreto;
  enlace.huella = huella;
  enlace.caminos = caminos;

  if (enlace.caminos.directos.empty() && !enlace.caminos.relay) {
    sumar_directas(enlace.caminos, extra);
  }

  return protocolo::armar_enlace(enlace);
}
std::vector<red::Direccion> direcciones_para_invitar(const std::vector<red::Placa>& placas, std::uint16_t puerto) {
  return protocolo::direcciones_para_invitar(placas, puerto);
}
protocolo::Caminos caminos_de_primera(const protocolo::ConfigDeRed& config, const std::vector<red::Direccion>& directas) {
  protocolo::Caminos caminos;
  if (!config.ocultar_ip) {
    sumar_directas(caminos, directas);
  }
  if (config.usar_relay && !config.relays.empty()) {
    caminos.relay = config.relays.front();
  }
  return caminos;
}

}
