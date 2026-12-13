#include <ostream>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <thread>

#include "caminos_de_prueba.h"
#include "client/envio_de_reportes.h"
#include "common/protocol/directorio_reportes.h"
#include "common/red/red.h"
#include "servidor_de_prueba.h"
#include <doctest/doctest.h>

namespace {

namespace cliente = ventrik::cliente;
namespace protocolo = ventrik::protocolo;
namespace red = ventrik::red;
using cliente::BuzonEnCurso;
using cliente::PedidoAlBuzon;
using cliente::ResultadoDelBuzon;

protocolo::RelayConocido buzon_en(std::uint16_t puerto) {
  protocolo::RelayConocido buzon;
  buzon.nombre = "Oficial";
  buzon.camino = caminos_de_prueba::camino_ip("127.0.0.1");
  buzon.camino.direccion.puerto = puerto;
  buzon.huella = caminos_de_prueba::huella_de(1);
  return buzon;
}

PedidoAlBuzon un_reporte() {
  PedidoAlBuzon pedido;
  pedido.reporte = protocolo::DirectorioMandarReporte{};
  pedido.reporte->secreto.fill(1);
  pedido.reporte->texto = "hola";
  return pedido;
}

bool termino(const BuzonEnCurso& buzon_en_curso, std::chrono::milliseconds limite) {
  const auto hasta = std::chrono::steady_clock::now() + limite;
  while (buzon_en_curso.hablando() && std::chrono::steady_clock::now() < hasta) {
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  }
  return !buzon_en_curso.hablando();
}

}

TEST_CASE("UnoPorVez") {
  const red::Socket escucha = red::escuchar({prueba::kLocal, 0});
  REQUIRE(escucha.valido());
  const auto local = red::direccion_local(escucha);
  REQUIRE(local.has_value());
  const auto buzon = buzon_en(local->puerto);

  std::atomic<int> avisos{0};
  BuzonEnCurso buzon_en_curso([&avisos] { ++avisos; });
  REQUIRE(buzon_en_curso.empezar(buzon, un_reporte()));
  CHECK(buzon_en_curso.hablando());
  CHECK_FALSE(buzon_en_curso.empezar(buzon, un_reporte()));
  CHECK(buzon_en_curso.hablando());

  buzon_en_curso.parar();
  CHECK_FALSE(buzon_en_curso.hablando());
  CHECK(avisos == 1);
  const auto fin = buzon_en_curso.resultado();
  REQUIRE(fin.has_value());
  CHECK(fin->resultado == ResultadoDelBuzon::cortado);

  CHECK(buzon_en_curso.empezar(buzon, un_reporte()));
  buzon_en_curso.parar();
  CHECK(avisos == 2);
}

TEST_CASE("PararSinEmpezarNoRompe") {
  BuzonEnCurso buzon_en_curso;
  CHECK_FALSE(buzon_en_curso.hablando());
  buzon_en_curso.parar();
  buzon_en_curso.parar();
  CHECK_FALSE(buzon_en_curso.hablando());
  CHECK_FALSE(buzon_en_curso.resultado().has_value());
}

TEST_CASE("ResultadoSeSacaUnaVez") {
  std::uint16_t puerto = 0;
  {
    const red::Socket escucha = red::escuchar({prueba::kLocal, 0});
    REQUIRE(escucha.valido());
    const auto local = red::direccion_local(escucha);
    REQUIRE(local.has_value());
    puerto = local->puerto;
  }

  std::atomic<int> avisos{0};
  BuzonEnCurso buzon_en_curso([&avisos] { ++avisos; });
  REQUIRE(buzon_en_curso.empezar(buzon_en(puerto), un_reporte()));
  REQUIRE(termino(buzon_en_curso, std::chrono::seconds(20)));
  buzon_en_curso.parar();
  CHECK(avisos == 1);

  const auto primero = buzon_en_curso.resultado();
  REQUIRE(primero.has_value());
  CHECK(primero->resultado == ResultadoDelBuzon::sin_buzon);
  CHECK_FALSE(buzon_en_curso.resultado().has_value());
}
