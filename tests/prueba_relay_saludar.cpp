#include <cstdint>
#include <optional>
#include <vector>

#include <gsl/gsl>

#include "common/protocol/bytes.h"
#include "common/protocol/marcos.h"
#include "common/protocol/mensajes.h"
#include "common/protocol/negociacion.h"
#include "common/red/red.h"
#include "common/version.h"
#include "relay/consulta.h"
#include <doctest/doctest.h>

namespace {

using ventrik::protocolo::Hola;
using ventrik::protocolo::TipoMensaje;
using ventrik::relay::ConexionDeConsulta;

std::vector<std::uint8_t> cuerpo_de_hola(std::uint16_t minimo, std::uint16_t maximo) {
  Hola hola;
  hola.protocolo_minimo = minimo;
  hola.protocolo_maximo = maximo;
  hola.programa = ventrik::kVersionPrograma;
  ventrik::protocolo::Escritor escritor;
  ventrik::protocolo::escribir(escritor, hola);
  REQUIRE(escritor.ok());
  return escritor.datos();
}

std::optional<ventrik::protocolo::Marco> lo_enviado(const ConexionDeConsulta& conexion) {
  const auto salida = conexion.por_enviar();
  gsl::span<const std::uint8_t> datos = salida;
  ventrik::protocolo::Ensamblador ensamblador;
  auto marco = ensamblador.siguiente(datos);
  CHECK(datos.empty());
  return marco;
}

}

TEST_CASE("SaludarConProtocolo11RechazaAlDirectorio") {
  ConexionDeConsulta conexion(ventrik::red::Direccion{0xC0000201, 50000});
  const auto cuerpo = cuerpo_de_hola(11, 11);
  const ventrik::protocolo::ConfigServidor config;
  CHECK_FALSE(ventrik::relay::saludar(conexion, cuerpo, config).has_value());
  const auto marco = lo_enviado(conexion);
  REQUIRE(marco);
  CHECK(marco->tipo == static_cast<std::uint16_t>(TipoMensaje::rechazo));
  const auto rechazo = ventrik::protocolo::leer_rechazo(marco->cuerpo);
  REQUIRE(rechazo);
  CHECK(rechazo->motivo == ventrik::protocolo::MotivoRechazo::programa_viejo);
  CHECK_FALSE(conexion.cortada());

  ConexionDeConsulta basura(ventrik::red::Direccion{0xC0000201, 50001});
  const std::vector<std::uint8_t> sin_forma = {1, 2, 3};
  CHECK_FALSE(ventrik::relay::saludar(basura, sin_forma, config).has_value());
  const auto respuesta = lo_enviado(basura);
  REQUIRE(respuesta);
  CHECK(respuesta->tipo == static_cast<std::uint16_t>(TipoMensaje::rechazo));
}

TEST_CASE("SaludarDevuelveLaVersion") {
  const ventrik::protocolo::ConfigServidor config;
  ConexionDeConsulta conexion(ventrik::red::Direccion{0xC0000201, 50000});
  const auto version = ventrik::relay::saludar(conexion, cuerpo_de_hola(11, 12), config);
  REQUIRE(version);
  CHECK(*version == ventrik::kProtocoloMaximo);
  const auto marco = lo_enviado(conexion);
  REQUIRE(marco);
  CHECK(marco->tipo == static_cast<std::uint16_t>(TipoMensaje::bienvenida));
  const auto bienvenida = ventrik::protocolo::leer_bienvenida(marco->cuerpo);
  REQUIRE(bienvenida);
  CHECK(bienvenida->protocolo == *version);

  ventrik::protocolo::ConfigServidor del_directorio;
  del_directorio.protocolo_minimo = 12;
  del_directorio.protocolo_maximo = 12;
  ConexionDeConsulta otra(ventrik::red::Direccion{0xC0000201, 50002});
  const auto doce = ventrik::relay::saludar(otra, cuerpo_de_hola(12, 12), del_directorio);
  REQUIRE(doce);
  CHECK(*doce == 12);
}
