#include <array>
#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "anotaciones_de_prueba.h"
#include "common/protocol/directorio_mensajes.h"
#include "common/protocol/ping_publico.h"
#include "server/lista_publica.h"
#include <doctest/doctest.h>

using namespace ventrik;
using namespace ventrik::servidor;
using caminos_de_prueba::huella_de;
using caminos_de_prueba::ip;
using std::chrono::seconds;

namespace {
const std::vector<std::uint8_t> kFirmaDePrueba(64, 0xAB);

std::array<std::uint8_t, protocolo::kBytesPedidoDeComprobacion> pedido_del_directorio() {
  protocolo::PedidoDeComprobacion pedido;
  pedido.desafio.fill(7);
  pedido.huella = huella_de(1);
  return protocolo::armar_pedido_de_comprobacion(pedido);
}

red::Direccion desde(int resto, int puerto = 40000) {
  return ip(("203.0.113." + std::to_string(resto) + ":" + std::to_string(puerto)).c_str());
}

red::Direccion ipv6_del_directorio() {
  red::Direccion direccion;
  direccion.familia = red::Familia::ipv6;
  direccion.ipv6[0] = 0x20;
  direccion.ipv6[1] = 0x01;
  direccion.ipv6[2] = 0x0d;
  direccion.ipv6[3] = 0xb8;
  direccion.ipv6[15] = 0x50;
  direccion.puerto = 7702;
  return direccion;
}

bool firma(RespuestaAlDirectorio& respuesta, const red::Direccion& origen, Instante ahora,
           const std::vector<DirectorioActivo>& activos) {
  const auto pedido = pedido_del_directorio();
  const Firmar firmar = [](gsl::span<const std::uint8_t>) -> std::optional<std::vector<std::uint8_t>> {
    return kFirmaDePrueba;
  };
  return respuesta.atender(gsl::span<const std::uint8_t>(pedido.data(), pedido.size()), origen, ahora, activos, firmar)
      .has_value();
}
}

TEST_CASE("ConsultaGuardaTodasLasDireccionesResueltas") {
  const auto config = cifrado::ConfigTls::para_programa();
  REQUIRE(config);
  const auto identidad = prueba::identidad_nueva();
  protocolo::RelayConocido directorio;
  directorio.huella = huella_de(1);
  const std::vector<red::Direccion> destinos{red::Direccion{prueba::kLocal, 40001}, red::Direccion{prueba::kLocal, 40002}};
  ConsultaAlDirectorio consulta(directorio, destinos, *config, identidad, PedidoAlDirectorio{},
                                std::chrono::steady_clock::now());
  CHECK(consulta.destinos() == destinos);
}

TEST_CASE("ComprobacionDelDirectorioPorOtraDireccionPasaConElTopeAgotado") {
  RespuestaAlDirectorio respuesta;
  const Instante ahora = std::chrono::steady_clock::now();
  DirectorioActivo por_ipv6;
  por_ipv6.huella = huella_de(1);
  por_ipv6.ip = ipv6_del_directorio();
  DirectorioActivo por_ipv4;
  por_ipv4.huella = huella_de(1);
  por_ipv4.ip = desde(50, 7702);
  const std::vector<DirectorioActivo> activos{por_ipv6, por_ipv4};
  int firmadas = 0;
  for (int resto = 100; resto < 104; ++resto) {
    for (int veces = 0; veces < 6; ++veces) {
      if (firma(respuesta, desde(resto), ahora, activos)) {
        ++firmadas;
      }
    }
  }
  CHECK(firmadas == 20);
  CHECK(firma(respuesta, desde(50, 7702), ahora, activos));
}

TEST_CASE("TopePorIpNoGastaLaFichaSiElTotalDiceQueNo") {
  auto tope = tope_de_comprobaciones();
  const Instante ahora = std::chrono::steady_clock::now();
  int aceptadas = 0;
  for (int resto = 1; resto <= 4; ++resto) {
    for (int veces = 0; veces < 6; ++veces) {
      if (tope.tomar(desde(resto), ahora)) {
        ++aceptadas;
      }
    }
  }
  REQUIRE(aceptadas == 20);
  for (int veces = 0; veces < 6; ++veces) {
    CHECK_FALSE(tope.tomar(desde(9), ahora));
  }
  CHECK(tope.tomar(desde(9), ahora + seconds(4)));
}
