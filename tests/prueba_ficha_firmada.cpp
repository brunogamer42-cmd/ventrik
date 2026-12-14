#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

#include "directorio_fichas_de_prueba.h"
#include "common/cifrado/clave.h"
#include "common/protocol/bytes.h"
#include "common/protocol/ficha_firmada.h"
#include <doctest/doctest.h>

using namespace ventrik::protocolo;
using namespace directorio_de_prueba;

namespace {
constexpr std::uint64_t kFecha = 1800000000;

const ventrik::cifrado::Clave& clave_de_prueba() {
  static const auto clave = ventrik::cifrado::Clave::crear_nueva();
  REQUIRE(clave.has_value());
  return *clave;
}

FichaFirmada firmada(const FichaPublica& publica = publica_directa()) {
  const auto ficha = firmar_ficha(publica, clave_de_prueba(), kFecha);
  REQUIRE(ficha.has_value());
  return *ficha;
}

std::vector<std::uint8_t> bytes_de(const FichaFirmada& ficha) {
  Escritor escritor;
  escribir_ficha_firmada(escritor, ficha);
  REQUIRE(escritor.ok());
  return std::move(escritor).soltar();
}

std::optional<FichaFirmada> leida(const std::vector<std::uint8_t>& bytes) {
  Lector lector(bytes);
  FichaFirmada ficha;
  leer_ficha_firmada(lector, ficha);
  if (!lector.terminado()) {
    return std::nullopt;
  }
  return ficha;
}
}

TEST_CASE("FichaFirmadaSeComprueba") {
  const auto ficha = firmada();
  CHECK(ficha.publica.huella == clave_de_prueba().huella().bytes());
  CHECK(ficha.clave == clave_de_prueba().publica());
  CHECK(ficha.fecha == kFecha);
  CHECK(es_ficha_firmada_valida(ficha, kFecha));
  CHECK(es_ficha_firmada_valida(ficha, kFecha + 60));
  const auto vuelta = leida(bytes_de(ficha));
  REQUIRE(vuelta.has_value());
  CHECK(vuelta->clave == ficha.clave);
  CHECK(vuelta->fecha == ficha.fecha);
  CHECK(vuelta->firma == ficha.firma);
  CHECK(vuelta->publica.ficha.nombre == ficha.publica.ficha.nombre);
  CHECK(es_ficha_firmada_valida(*vuelta, kFecha));
  CHECK(lo_que_firma_la_ficha(*vuelta) == lo_que_firma_la_ficha(ficha));
}

TEST_CASE("FichaFirmadaCambiadaNoPasa") {
  auto nombre = firmada();
  nombre.publica.ficha.nombre += "x";
  CHECK_FALSE(es_ficha_firmada_valida(nombre, kFecha));

  auto personas = firmada();
  personas.publica.ficha.personas = static_cast<std::uint16_t>(personas.publica.ficha.personas + 1);
  CHECK_FALSE(es_ficha_firmada_valida(personas, kFecha));

  auto fecha = firmada();
  fecha.fecha += 1;
  CHECK_FALSE(es_ficha_firmada_valida(fecha, kFecha));

  auto firma = firmada();
  firma.firma[firma.firma.size() / 2] ^= 0x01;
  CHECK_FALSE(es_ficha_firmada_valida(firma, kFecha));

  auto direccion = firmada();
  direccion.publica.directo = ip("203.0.113.11:7700");
  CHECK_FALSE(es_ficha_firmada_valida(direccion, kFecha));

  auto bytes = bytes_de(firmada());
  bytes.back() ^= 0x01;
  const auto tocada = leida(bytes);
  if (tocada.has_value()) {
    CHECK_FALSE(es_ficha_firmada_valida(*tocada, kFecha));
  }
}

TEST_CASE("FichaFirmadaConOtraClaveNoPasa") {
  const auto otra = ventrik::cifrado::Clave::crear_nueva();
  REQUIRE(otra.has_value());
  auto ajena = firmada();
  ajena.clave = otra->publica();
  CHECK_FALSE(es_ficha_firmada_valida(ajena, kFecha));

  auto huella = firmada();
  huella.publica.huella = otra->huella().bytes();
  CHECK_FALSE(es_ficha_firmada_valida(huella, kFecha));

  const auto de_la_otra = firmar_ficha(publica_directa(), *otra, kFecha);
  REQUIRE(de_la_otra.has_value());
  CHECK(es_ficha_firmada_valida(*de_la_otra, kFecha));
  auto mezclada = firmada();
  mezclada.firma = de_la_otra->firma;
  CHECK_FALSE(es_ficha_firmada_valida(mezclada, kFecha));
}

TEST_CASE("FichaFirmadaVencidaNoPasa") {
  const auto ficha = firmada();
  const std::uint64_t borde = kFecha + kSegundosDeVidaDeFicha + kMargenDeRelojDeFicha;
  CHECK(es_ficha_firmada_valida(ficha, borde));
  CHECK_FALSE(es_ficha_firmada_valida(ficha, borde + 1));
  CHECK_FALSE(es_ficha_firmada_valida(ficha, kFecha + 86400));
  CHECK_FALSE(es_ficha_firmada_valida(ficha, UINT64_MAX));
}

TEST_CASE("FichaFirmadaDelFuturoNoPasa") {
  const auto ficha = firmada();
  CHECK(es_ficha_firmada_valida(ficha, kFecha - kMargenDeRelojDeFicha));
  CHECK_FALSE(es_ficha_firmada_valida(ficha, kFecha - kMargenDeRelojDeFicha - 1));
  CHECK_FALSE(es_ficha_firmada_valida(ficha, 0));
  const auto lejana = firmar_ficha(publica_directa(), clave_de_prueba(), UINT64_MAX);
  REQUIRE(lejana.has_value());
  CHECK_FALSE(es_ficha_firmada_valida(*lejana, kFecha));
  CHECK(es_ficha_firmada_valida(*lejana, UINT64_MAX));
}

TEST_CASE("FichaFirmadaPorRelayConIpNoPasa") {
  auto con_ip = publica_por_relay();
  con_ip.directo = ip("203.0.113.10:7700");
  CHECK_FALSE(firmar_ficha(con_ip, clave_de_prueba(), kFecha).has_value());

  auto relay = firmada(publica_directa());
  relay.publica.relay = publica_por_relay().relay;
  CHECK_FALSE(es_ficha_firmada_valida(relay, kFecha));
  Escritor escritor;
  escribir_ficha_firmada(escritor, relay);
  CHECK_FALSE(escritor.ok());
}

TEST_CASE("FichaFirmadaConIpPrivadaNoPasa") {
  for (const char* privada : {"192.168.1.20:7700", "127.0.0.1:7700", "10.0.0.5:7700", "100.64.0.1:7700",
                              "169.254.1.1:7700"}) {
    auto publica = publica_directa();
    publica.directo = ip(privada);
    const auto ficha = firmar_ficha(publica, clave_de_prueba(), kFecha);
    REQUIRE(ficha.has_value());
    CHECK_FALSE(es_ficha_firmada_valida(*ficha, kFecha));
  }
  auto puerto_bajo = publica_directa();
  puerto_bajo.directo = ip("203.0.113.10:80");
  CHECK_FALSE(firmar_ficha(puerto_bajo, clave_de_prueba(), kFecha).has_value());
}

TEST_CASE("LeerFichaFirmadaCortadaNoPasa") {
  const auto bytes = bytes_de(firmada());
  for (std::size_t largo = 0; largo < bytes.size(); ++largo) {
    const std::vector<std::uint8_t> corta(bytes.begin(), bytes.begin() + static_cast<std::ptrdiff_t>(largo));
    Lector lector(corta);
    FichaFirmada ficha;
    leer_ficha_firmada(lector, ficha);
    CHECK_FALSE(lector.ok());
  }
  auto sobra = bytes;
  sobra.push_back(0);
  CHECK_FALSE(leida(sobra).has_value());
}

TEST_CASE("FirmaDeLargoMaloNoSeLee") {
  const auto bytes = bytes_de(firmada());
  const std::size_t lugar_del_largo = ventrik::cifrado::kBytesClavePublica + 8;
  for (const std::uint8_t largo : {std::uint8_t{0}, std::uint8_t{kMinimoFirmaDeFicha - 1},
                                   static_cast<std::uint8_t>(ventrik::cifrado::kMaximoFirma + 1), std::uint8_t{255}}) {
    auto malos = bytes;
    malos[lugar_del_largo] = largo;
    Lector lector(malos);
    FichaFirmada ficha;
    leer_ficha_firmada(lector, ficha);
    CHECK_FALSE(lector.ok());
  }
  auto corta = firmada();
  corta.firma.resize(kMinimoFirmaDeFicha - 1);
  CHECK_FALSE(es_ficha_firmada_valida(corta, kFecha));
  Escritor escritor;
  escribir_ficha_firmada(escritor, corta);
  CHECK_FALSE(escritor.ok());
  auto larga = firmada();
  larga.firma.resize(ventrik::cifrado::kMaximoFirma + 1);
  CHECK_FALSE(es_ficha_firmada_valida(larga, kFecha));
}

TEST_CASE("ClaveMalaNoSeEscribeNiSeLee") {
  auto mala = firmada();
  mala.clave[0] = 0x02;
  CHECK_FALSE(es_ficha_firmada_valida(mala, kFecha));
  Escritor escritor;
  escribir_ficha_firmada(escritor, mala);
  CHECK_FALSE(escritor.ok());

  auto bytes = bytes_de(firmada());
  bytes[0] = 0x02;
  Lector lector(bytes);
  FichaFirmada ficha;
  leer_ficha_firmada(lector, ficha);
  CHECK_FALSE(lector.ok());
}
