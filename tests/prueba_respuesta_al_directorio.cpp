#include <array>
#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "caminos_de_prueba.h"
#include "common/protocol/directorio.h"
#include "common/protocol/directorio_mensajes.h"
#include "common/protocol/ping_publico.h"
#include "server/lista_publica.h"
#include <doctest/doctest.h>

using namespace ventrik;
using namespace ventrik::servidor;
using caminos_de_prueba::huella_de;
using caminos_de_prueba::ip;

namespace {
const std::vector<std::uint8_t> kFirmaFalsa(64, 0xAB);

struct Banco {
  RespuestaAlDirectorio respuesta;
  int firmas = 0;
  std::vector<std::uint8_t> firmado;
  bool falla = false;
  Instante ahora = std::chrono::steady_clock::now();
  Firmar firmar = [this](gsl::span<const std::uint8_t> datos) -> std::optional<std::vector<std::uint8_t>> {
    ++firmas;
    firmado.assign(datos.begin(), datos.end());
    if (falla) {
      return std::nullopt;
    }
    return kFirmaFalsa;
  };
};

std::array<std::uint8_t, protocolo::kBytesPedidoDeComprobacion> pedido_de(std::uint8_t semilla_huella,
                                                                          std::uint8_t relleno = 7) {
  protocolo::PedidoDeComprobacion pedido;
  pedido.desafio.fill(relleno);
  pedido.huella = huella_de(semilla_huella);
  return protocolo::armar_pedido_de_comprobacion(pedido);
}

red::Direccion de_afuera(int resto, int puerto = 40000) {
  return ip(("203.0.113." + std::to_string(resto) + ":" + std::to_string(puerto)).c_str());
}

std::optional<std::vector<std::uint8_t>> atender(Banco& banco, const std::array<std::uint8_t, 66>& pedido,
                                                 const red::Direccion& origen,
                                                 const std::vector<DirectorioActivo>& activos) {
  return banco.respuesta.atender(gsl::span<const std::uint8_t>(pedido.data(), pedido.size()), origen, banco.ahora,
                                 activos, banco.firmar);
}

std::vector<DirectorioActivo> activos_de_prueba() {
  DirectorioActivo directorio;
  directorio.huella = huella_de(1);
  directorio.ip = ip("203.0.113.50:7702");
  return {directorio};
}

int gastar_el_tope_comun(Banco& banco, const std::vector<DirectorioActivo>& activos) {
  int firmadas = 0;
  for (int i = 0; i < 10; ++i) {
    for (int j = 0; j < 6; ++j) {
      if (atender(banco, pedido_de(1), de_afuera(100 + i), activos)) {
        ++firmadas;
      }
    }
  }
  return firmadas;
}
}

TEST_CASE("ComprobacionConHuellaActivaSeFirma") {
  Banco banco;
  const auto activos = activos_de_prueba();
  const auto respuesta = atender(banco, pedido_de(1, 9), de_afuera(50), activos);
  REQUIRE(respuesta.has_value());
  CHECK(banco.firmas == 1);
  const auto firma = protocolo::leer_respuesta_de_comprobacion(*respuesta);
  REQUIRE(firma.has_value());
  CHECK(*firma == kFirmaFalsa);
  std::array<std::uint8_t, 32> desafio{};
  desafio.fill(9);
  CHECK(banco.firmado == protocolo::lo_que_se_firma(protocolo::kEtiquetaComprobacion, huella_de(1),
                                                    gsl::span<const std::uint8_t>(desafio.data(), desafio.size())));
}

TEST_CASE("ComprobacionConHuellaAjenaNoSeFirma") {
  Banco banco;
  const auto activos = activos_de_prueba();
  CHECK_FALSE(atender(banco, pedido_de(2), de_afuera(50), activos).has_value());
  CHECK_FALSE(atender(banco, pedido_de(2), de_afuera(9), activos).has_value());
  CHECK(banco.firmas == 0);
}

TEST_CASE("SeisPorMinutoPorIp") {
  Banco banco;
  const auto activos = activos_de_prueba();
  for (int i = 0; i < 6; ++i) {
    CHECK(atender(banco, pedido_de(1), de_afuera(9), activos).has_value());
  }
  CHECK_FALSE(atender(banco, pedido_de(1), de_afuera(9), activos).has_value());
  CHECK(banco.firmas == 6);
  CHECK(atender(banco, pedido_de(1), de_afuera(10), activos).has_value());
  banco.ahora += std::chrono::seconds(61);
  CHECK(atender(banco, pedido_de(1), de_afuera(9), activos).has_value());
}

TEST_CASE("TopeTotalDeVeinteFirmas") {
  Banco banco;
  const auto activos = activos_de_prueba();
  CHECK(gastar_el_tope_comun(banco, activos) == 20);
  CHECK(banco.firmas == 20);
  CHECK_FALSE(atender(banco, pedido_de(1), de_afuera(200), activos).has_value());
  CHECK(banco.firmas == 20);
}

TEST_CASE("PedidoCortoNoSeFirma") {
  Banco banco;
  const auto activos = activos_de_prueba();
  const auto entero = pedido_de(1);
  const auto origen = de_afuera(50);
  CHECK_FALSE(banco.respuesta
                  .atender(gsl::span<const std::uint8_t>(entero.data(), entero.size() - 1), origen, banco.ahora,
                           activos, banco.firmar)
                  .has_value());
  CHECK_FALSE(banco.respuesta.atender(gsl::span<const std::uint8_t>(), origen, banco.ahora, activos, banco.firmar)
                  .has_value());
  CHECK(banco.firmas == 0);
}

TEST_CASE("FirmaQueFallaNoContesta") {
  Banco banco;
  banco.falla = true;
  const auto activos = activos_de_prueba();
  CHECK_FALSE(atender(banco, pedido_de(1), de_afuera(50), activos).has_value());
  CHECK(banco.firmas == 1);
}

TEST_CASE("ComprobacionDelDirectorioPasaConElTopeGlobalAgotado") {
  Banco banco;
  const auto activos = activos_de_prueba();
  CHECK(gastar_el_tope_comun(banco, activos) == 20);
  CHECK_FALSE(atender(banco, pedido_de(1), de_afuera(201), activos).has_value());
  CHECK(atender(banco, pedido_de(1), de_afuera(50), activos).has_value());
}

TEST_CASE("SinActivosNoSeFirma") {
  Banco banco;
  CHECK_FALSE(atender(banco, pedido_de(1), de_afuera(50), {}).has_value());
  CHECK_FALSE(atender(banco, pedido_de(1), ip("127.0.0.1:40000"), {}).has_value());
  CHECK(banco.firmas == 0);
}

TEST_CASE("ElDirectorioTambienTieneTope") {
  Banco banco;
  const auto activos = activos_de_prueba();
  for (int i = 0; i < 6; ++i) {
    CHECK(atender(banco, pedido_de(1), de_afuera(50, 40000 + i), activos).has_value());
  }
  CHECK_FALSE(atender(banco, pedido_de(1), de_afuera(50), activos).has_value());
  CHECK(banco.firmas == 6);
}

TEST_CASE("DesdeEstaPcVaPorElReservado") {
  Banco banco;
  auto activos = activos_de_prueba();
  activos[0].ip = std::nullopt;
  CHECK(gastar_el_tope_comun(banco, activos) == 20);
  CHECK(atender(banco, pedido_de(1), ip("127.0.0.1:40000"), activos).has_value());
  CHECK(atender(banco, pedido_de(1), ip("127.0.0.1:40001"), activos).has_value());
  CHECK_FALSE(atender(banco, pedido_de(2), ip("127.0.0.1:40000"), activos).has_value());
}

TEST_CASE("OtraIpConLaHuellaDelDirectorioVaPorElTopeComun") {
  Banco banco;
  const auto activos = activos_de_prueba();
  CHECK(gastar_el_tope_comun(banco, activos) == 20);
  CHECK_FALSE(atender(banco, pedido_de(1), de_afuera(51), activos).has_value());
  for (int i = 0; i < 6; ++i) {
    CHECK(atender(banco, pedido_de(1), de_afuera(50), activos).has_value());
  }
  CHECK(banco.firmas == 26);
}
