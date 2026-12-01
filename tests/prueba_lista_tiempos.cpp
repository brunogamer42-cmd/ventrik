#include <chrono>
#include <cstdint>

#include "caminos_de_prueba.h"
#include "server/lista_publica.h"
#include <doctest/doctest.h>

using namespace ventrik;
using namespace ventrik::servidor;
using caminos_de_prueba::ip;
using std::chrono::seconds;

namespace {
red::Direccion de_la_red(std::uint32_t ipv4, std::uint16_t puerto = 40000) {
  red::Direccion direccion;
  direccion.ipv4 = ipv4;
  direccion.puerto = puerto;
  return direccion;
}
}

TEST_CASE("EsperaSinRespuestaDuplicaHastaTreintaMinutos") {
  CHECK(espera_sin_respuesta(0) == seconds(60));
  CHECK(espera_sin_respuesta(1) == seconds(60));
  CHECK(espera_sin_respuesta(2) == seconds(120));
  CHECK(espera_sin_respuesta(3) == seconds(240));
  CHECK(espera_sin_respuesta(4) == seconds(480));
  CHECK(espera_sin_respuesta(5) == seconds(960));
  CHECK(espera_sin_respuesta(6) == seconds(1800));
  CHECK(espera_sin_respuesta(7) == seconds(1800));
  CHECK(espera_sin_respuesta(40) == seconds(1800));
  CHECK(espera_sin_respuesta(0xFFFFFFFFu) == seconds(1800));
}

TEST_CASE("RenovarEntreUnoYCincoMinutos") {
  CHECK(espera_para_renovar(0) == seconds(60));
  CHECK(espera_para_renovar(59) == seconds(60));
  CHECK(espera_para_renovar(60) == seconds(60));
  CHECK(espera_para_renovar(100) == seconds(100));
  CHECK(espera_para_renovar(300) == seconds(300));
  CHECK(espera_para_renovar(301) == seconds(300));
  CHECK(espera_para_renovar(0xFFFF) == seconds(300));
}

TEST_CASE("NegadoEntreUnMinutoYUnDia") {
  CHECK(espera_tras_negado(0) == seconds(60));
  CHECK(espera_tras_negado(59) == seconds(60));
  CHECK(espera_tras_negado(3600) == seconds(3600));
  CHECK(espera_tras_negado(86400) == seconds(86400));
  CHECK(espera_tras_negado(86401) == seconds(86400));
  CHECK(espera_tras_negado(0xFFFFFFFFu) == seconds(86400));
}

TEST_CASE("TopePorIpCuatroPorIp") {
  TopePorIp tope(4, 0, 100, 0, 16, 0);
  const Instante ahora = std::chrono::steady_clock::now();
  const auto una = ip("203.0.113.5:40000");
  for (int i = 0; i < 4; ++i) {
    CHECK(tope.tomar(una, ahora));
  }
  CHECK_FALSE(tope.tomar(una, ahora));
  CHECK(tope.tomar(ip("203.0.113.6:40000"), ahora));
  CHECK(tope.ips() == 2);
}

TEST_CASE("TopePorIpTopeTotal") {
  TopePorIp tope(100, 0, 3, 0, 16, 0);
  const Instante ahora = std::chrono::steady_clock::now();
  CHECK(tope.tomar(ip("203.0.113.1:40000"), ahora));
  CHECK(tope.tomar(ip("203.0.113.2:40000"), ahora));
  CHECK(tope.tomar(ip("203.0.113.3:40000"), ahora));
  CHECK_FALSE(tope.tomar(ip("203.0.113.4:40000"), ahora));
  CHECK_FALSE(tope.tomar(ip("203.0.113.1:40000"), ahora));
}

TEST_CASE("TopePorIpNoPasaDeCuatroMilNoventaYSeis") {
  TopePorIp tope(2, 10, 1000000, 1000000, 4096, 0);
  const Instante ahora = std::chrono::steady_clock::now();
  std::size_t aceptadas = 0;
  for (std::uint32_t i = 0; i < 5000; ++i) {
    if (tope.tomar(de_la_red(0xC0A80000u + i), ahora)) {
      ++aceptadas;
    }
  }
  CHECK(aceptadas == 4096);
  CHECK(tope.ips() == 4096);
  CHECK_FALSE(tope.tomar(de_la_red(0xC0A90000u), ahora));
  CHECK(tope.tomar(de_la_red(0xC0A90000u), ahora + seconds(2)));
  CHECK(tope.ips() <= 4096);
}

TEST_CASE("PuertoMenorQueMilVeinticuatroNoContesta") {
  auto tope = tope_de_ping_publico();
  const Instante ahora = std::chrono::steady_clock::now();
  CHECK_FALSE(tope.tomar(ip("203.0.113.8:1023"), ahora));
  CHECK_FALSE(tope.tomar(ip("203.0.113.8:80"), ahora));
  CHECK(tope.tomar(ip("203.0.113.8:1024"), ahora));
  CHECK(tope.ips() == 1);
}

TEST_CASE("IpsV6DeLaMismaRedCuentanJuntas") {
  TopePorIp tope(2, 0, 100, 0, 16, 0);
  const Instante ahora = std::chrono::steady_clock::now();
  CHECK(tope.tomar(ip("[2001:db8::1]:40000"), ahora));
  CHECK(tope.tomar(ip("[2001:db8::2]:40000"), ahora));
  CHECK_FALSE(tope.tomar(ip("[2001:db8::3]:40000"), ahora));
  CHECK(tope.tomar(ip("[2001:db8:0:1::1]:40000"), ahora));
  CHECK(tope.ips() == 2);
}

TEST_CASE("FabricasDeTopesUsanLasConstantes") {
  const Instante ahora = std::chrono::steady_clock::now();
  auto ping = tope_de_ping_publico();
  const auto una = ip("203.0.113.9:40000");
  for (int i = 0; i < 4; ++i) {
    CHECK(ping.tomar(una, ahora));
  }
  CHECK_FALSE(ping.tomar(una, ahora));
  CHECK(ping.tomar(una, ahora + seconds(2)));
  auto comprobaciones = tope_de_comprobaciones();
  for (int i = 0; i < 6; ++i) {
    CHECK(comprobaciones.tomar(una, ahora));
  }
  CHECK_FALSE(comprobaciones.tomar(una, ahora));
  CHECK(comprobaciones.tomar(una, ahora + seconds(11)));
  auto otro = tope_de_comprobaciones();
  std::size_t firmas = 0;
  for (std::uint32_t i = 0; i < 10; ++i) {
    for (int j = 0; j < 6; ++j) {
      if (otro.tomar(de_la_red(0xCB007100u + i), ahora)) {
        ++firmas;
      }
    }
  }
  CHECK(firmas == 20);
}
