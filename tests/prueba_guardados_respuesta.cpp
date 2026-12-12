#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "client/guardados.h"
#include "caminos_de_prueba.h"
#include <doctest/doctest.h>

using ventrik::cifrado::Huella;
using ventrik::cliente::Guardados;
using ventrik::cliente::LecturaGuardados;
using ventrik::cliente::ServidorGuardado;
using ventrik::cliente::anotar_respuesta;
using ventrik::cliente::armar_guardados;
using ventrik::cliente::kGuardarRespuestaCada;
using ventrik::cliente::kMaximoArchivoGuardados;
using ventrik::cliente::kMaximoServidoresGuardados;
using ventrik::cliente::leer_guardados;
using ventrik::cliente::recordar;
using ventrik::cliente::ultima_respuesta;
using caminos_de_prueba::huella_de;

namespace {

ServidorGuardado servidor_numero(std::uint8_t n, std::uint64_t ultima_vez, std::uint64_t respondio) {
  ServidorGuardado servidor;
  servidor.direccion = {0xC0A80000u + n, 7700};
  servidor.huella = huella_de(n);
  servidor.nombre = "Servidor " + std::to_string(n);
  servidor.texto = 3;
  servidor.nombre_canal = "General";
  servidor.ultima_vez_ms = ultima_vez;
  servidor.respondio_ms = respondio;
  return servidor;
}

Guardados con_treinta_y_dos(std::uint64_t ultima_vez, std::uint64_t respondio) {
  Guardados guardados;
  guardados.nombre = "Tano";
  for (std::uint8_t n = 1; n <= kMaximoServidoresGuardados; ++n) {
    guardados.servidores.push_back(servidor_numero(n, ultima_vez, respondio));
  }
  return guardados;
}

bool esta(const Guardados& guardados, std::uint8_t n) {
  return std::any_of(guardados.servidores.begin(), guardados.servidores.end(),
                     [n](const ServidorGuardado& servidor) { return servidor.huella == huella_de(n); });
}

std::vector<std::uint8_t> sin_el_respondio(std::vector<std::uint8_t> bytes, std::uint64_t valor) {
  std::vector<std::uint8_t> patron;
  for (int i = 0; i < 8; ++i) {
    patron.push_back(static_cast<std::uint8_t>(valor >> (8 * i)));
  }
  const auto donde = std::search(bytes.begin(), bytes.end(), patron.begin(), patron.end());
  REQUIRE(donde != bytes.end());
  bytes.erase(donde, donde + 8);
  return bytes;
}

}

TEST_CASE("RespondioSeGuardaYSeLee") {
  Guardados guardados;
  guardados.nombre = "Tano";
  guardados.servidores = {servidor_numero(1, 1760000000000ull, 0x1122334455667788ull),
                          servidor_numero(2, 1760000000500ull, 0x0102030405060708ull)};
  const auto bytes = armar_guardados(guardados);
  REQUIRE(!bytes.empty());
  CHECK(bytes[4] == 15);
  CHECK(bytes[5] == 0);
  Guardados leidos;
  REQUIRE(leer_guardados(bytes, leidos) == LecturaGuardados::leidos);
  REQUIRE(leidos.servidores.size() == 2);
  CHECK(leidos.servidores[0].respondio_ms == 0x1122334455667788ull);
  CHECK(leidos.servidores[1].respondio_ms == 0x0102030405060708ull);
  CHECK(leidos.servidores[0].ultima_vez_ms == 1760000000000ull);
  CHECK(leidos.servidores[1].ultima_vez_ms == 1760000000500ull);
  CHECK(armar_guardados(leidos) == bytes);
}

TEST_CASE("ArchivoVersionCatorceSeLeeConRespondioCero") {
  Guardados guardados;
  guardados.nombre = "Tano";
  guardados.servidores = {servidor_numero(1, 1760000000000ull, 0x1122334455667788ull),
                          servidor_numero(2, 1760000000500ull, 0x0102030405060708ull)};
  const auto actual = armar_guardados(guardados);
  REQUIRE(!actual.empty());
  auto de_la_14 = sin_el_respondio(sin_el_respondio(actual, 0x1122334455667788ull), 0x0102030405060708ull);
  CHECK(de_la_14.size() == actual.size() - 16);
  de_la_14[4] = 14;
  Guardados leidos;
  REQUIRE(leer_guardados(de_la_14, leidos) == LecturaGuardados::leidos);
  REQUIRE(leidos.servidores.size() == 2);
  CHECK(leidos.servidores[0].respondio_ms == 0);
  CHECK(leidos.servidores[1].respondio_ms == 0);
  CHECK(leidos.servidores[0].ultima_vez_ms == 1760000000000ull);
  CHECK(leidos.servidores[1].nombre == "Servidor 2");
  const auto vuelta = armar_guardados(leidos);
  REQUIRE(vuelta.size() == actual.size());
  CHECK(vuelta[4] == 15);
  auto con_cola = de_la_14;
  con_cola.push_back(0);
  Guardados sin_tocar;
  CHECK(leer_guardados(con_cola, sin_tocar) == LecturaGuardados::danados);
  auto del_futuro = actual;
  del_futuro[4] = 16;
  CHECK(leer_guardados(del_futuro, sin_tocar) == LecturaGuardados::version_nueva);
}

TEST_CASE("ArchivoConRespondioEnElTopeSeLee") {
  Guardados guardados = con_treinta_y_dos(UINT64_MAX, UINT64_MAX);
  const auto bytes = armar_guardados(guardados);
  REQUIRE(!bytes.empty());
  CHECK(bytes.size() <= kMaximoArchivoGuardados);
  Guardados leidos;
  REQUIRE(leer_guardados(bytes, leidos) == LecturaGuardados::leidos);
  REQUIRE(leidos.servidores.size() == 32);
  for (const auto& servidor : leidos.servidores) {
    CHECK(servidor.respondio_ms == UINT64_MAX);
    CHECK(servidor.ultima_vez_ms == UINT64_MAX);
  }
  CHECK(armar_guardados(leidos) == bytes);
}

TEST_CASE("AlPasarDeTreintaYDosSaleElQueMasTiempoLlevaSinResponder") {
  Guardados guardados = con_treinta_y_dos(100000, 0);
  guardados.servidores[4].ultima_vez_ms = 10;
  guardados.servidores[2].ultima_vez_ms = 20;
  guardados.servidores[2].respondio_ms = 900000;
  guardados.servidores[7].ultima_vez_ms = 5000;
  guardados.servidores[7].respondio_ms = 6000;
  REQUIRE(guardados.servidores[4].huella == huella_de(5));
  REQUIRE(recordar(guardados, servidor_numero(50, 800000, 800000), false));
  REQUIRE(guardados.servidores.size() == kMaximoServidoresGuardados);
  CHECK(guardados.servidores[0].huella == huella_de(50));
  CHECK_FALSE(esta(guardados, 5));
  CHECK(esta(guardados, 3));
  CHECK(esta(guardados, 8));
  CHECK(ultima_respuesta(guardados.servidores[3]) == 900000);
  CHECK(ultima_respuesta(servidor_numero(1, 40, 90)) == 90);
  CHECK(ultima_respuesta(servidor_numero(1, 90, 40)) == 90);
  REQUIRE(recordar(guardados, servidor_numero(51, 810000, 810000), false));
  REQUIRE(guardados.servidores.size() == kMaximoServidoresGuardados);
  CHECK_FALSE(esta(guardados, 8));
  CHECK(esta(guardados, 50));
  CHECK(esta(guardados, 51));
}

TEST_CASE("ElRecienGuardadoNoSale") {
  Guardados guardados = con_treinta_y_dos(100000, 200000);
  guardados.servidores[31].ultima_vez_ms = 3;
  guardados.servidores[31].respondio_ms = 4;
  REQUIRE(recordar(guardados, servidor_numero(60, 0, 0), false));
  REQUIRE(guardados.servidores.size() == kMaximoServidoresGuardados);
  CHECK(guardados.servidores[0].huella == huella_de(60));
  CHECK_FALSE(esta(guardados, 32));
  CHECK(esta(guardados, 31));
}

TEST_CASE("EmpateSaleElDeMasAbajo") {
  Guardados guardados = con_treinta_y_dos(500, 500);
  REQUIRE(recordar(guardados, servidor_numero(70, 500, 500), false));
  REQUIRE(guardados.servidores.size() == kMaximoServidoresGuardados);
  CHECK(guardados.servidores[0].huella == huella_de(70));
  CHECK_FALSE(esta(guardados, 32));
  CHECK(guardados.servidores[1].huella == huella_de(1));
  CHECK(guardados.servidores[31].huella == huella_de(31));
}

TEST_CASE("AnotarRespuestaSoloPideGrabarCadaHora") {
  Guardados guardados;
  guardados.servidores = {servidor_numero(1, 5, 0)};
  CHECK(anotar_respuesta(guardados, huella_de(1), kGuardarRespuestaCada));
  CHECK(guardados.servidores[0].respondio_ms == kGuardarRespuestaCada);
  CHECK_FALSE(anotar_respuesta(guardados, huella_de(1), kGuardarRespuestaCada + 1000));
  CHECK(guardados.servidores[0].respondio_ms == kGuardarRespuestaCada);
  CHECK_FALSE(anotar_respuesta(guardados, huella_de(1), 2 * kGuardarRespuestaCada - 1));
  CHECK(anotar_respuesta(guardados, huella_de(1), 2 * kGuardarRespuestaCada));
  CHECK(guardados.servidores[0].respondio_ms == 2 * kGuardarRespuestaCada);
  CHECK_FALSE(anotar_respuesta(guardados, huella_de(9), 10 * kGuardarRespuestaCada));
  CHECK(guardados.servidores[0].respondio_ms == 2 * kGuardarRespuestaCada);
}

TEST_CASE("AnotarRespuestaReconoceHuellaVieja") {
  Guardados guardados;
  auto servidor = servidor_numero(1, 5, 0);
  servidor.atras.push_back(huella_de(9));
  guardados.servidores = {servidor, servidor_numero(2, 5, 0)};
  CHECK(anotar_respuesta(guardados, huella_de(9), 4 * kGuardarRespuestaCada));
  CHECK(guardados.servidores[0].respondio_ms == 4 * kGuardarRespuestaCada);
  CHECK(guardados.servidores[1].respondio_ms == 0);
  CHECK_FALSE(anotar_respuesta(guardados, huella_de(77), 5 * kGuardarRespuestaCada));
}

TEST_CASE("RespuestaEnElFuturoSeCorrige") {
  Guardados guardados;
  guardados.servidores = {servidor_numero(1, 5, 10000000)};
  CHECK(anotar_respuesta(guardados, huella_de(1), 5000));
  CHECK(guardados.servidores[0].respondio_ms == 5000);
  CHECK(ultima_respuesta(guardados.servidores[0]) == 5000);
}
