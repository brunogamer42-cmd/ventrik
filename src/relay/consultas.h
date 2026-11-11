#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include <gsl/gsl>

#include "common/cifrado/huella.h"
#include "common/cifrado/tls.h"
#include "common/protocol/marcos.h"
#include "common/protocol/relay.h"
#include "common/red/red.h"
#include "relay/codigos.h"
#include "relay/consulta.h"
#include "relay/opciones.h"
#include "relay/prueba.h"
#include "relay/puentes.h"
#include "relay/registro_relay.h"
#include "relay/servidores.h"
#include "relay/voz.h"
#include "server/proteccion.h"

namespace ventrik::relay {

constexpr std::size_t kMaximoIpsDeBusqueda = 4096;

struct Consulta {
  Consulta(std::uint32_t numero, red::Socket socket, const red::Direccion& origen, const cifrado::ConfigTls& config,
           Instante limite)
      : id(numero), conexion(std::move(socket), origen, config, limite) {}
  Consulta(std::uint32_t numero, const red::Direccion& origen) : id(numero), conexion(origen) {}

  std::uint32_t id = 0;
  ConexionDeConsulta conexion;
  protocolo::LadoDeConsulta lado = protocolo::LadoDeConsulta::programa;
  std::optional<Desafio> desafio;
  std::uint32_t servidor = 0;
  bool anotado = false;
};

struct Contexto {
  const OpcionesRelay& opciones;
  const cifrado::Huella& huella_relay;
  TablaDeServidores& servidores;
  Puentes& puentes;
  VozDelRelay& voz;
  Codigos& codigos;
  PruebasDePuerto& pruebas;
  servidor::Proteccion& proteccion;
  RegistroDelRelay& registro;
  gsl::span<const red::Subred> redes;
  std::vector<std::unique_ptr<Consulta>>& consultas;
  std::map<red::ClaveDeIp, servidor::Cubeta>& busquedas;
};

template <typename Mensaje>
std::optional<Mensaje> leer_o_cortar(Consulta& consulta, const protocolo::Marco& marco) {
  auto mensaje = protocolo::leer_mensaje<Mensaje>(marco.cuerpo);
  if (!mensaje) {
    consulta.conexion.cortar();
  }
  return mensaje;
}

inline void negar(Consulta& consulta, protocolo::TipoMensaje pedido, protocolo::MotivoRelay motivo) {
  protocolo::RelayNegado negado;
  negado.pedido = pedido;
  negado.motivo = motivo;
  consulta.conexion.mandar(negado);
}

inline Consulta* consulta_por_id(Contexto& contexto, std::uint32_t id) {
  for (const auto& consulta : contexto.consultas) {
    if (consulta && consulta->id == id) {
      return consulta.get();
    }
  }
  return nullptr;
}

void al_cifrar(Consulta& consulta, Contexto& contexto, Instante ahora);
void atender(Consulta& consulta, const protocolo::Marco& marco, Contexto& contexto, Instante ahora);
void atender_programa(Consulta& consulta, const protocolo::Marco& marco, Contexto& contexto, Instante ahora);
void atender_servidor(Consulta& consulta, const protocolo::Marco& marco, Contexto& contexto, Instante ahora);
void anotar(Consulta& consulta, const protocolo::Marco& marco, Contexto& contexto, Instante ahora);
void avisar_persona(Contexto& contexto, const Puente& puente);

}
