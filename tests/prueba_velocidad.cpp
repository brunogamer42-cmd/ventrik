#include <cstdint>
#include <limits>

#include "common/velocidad.h"
#include <doctest/doctest.h>

using ventrik::velocidad::Cubo;
using ventrik::velocidad::cuanto_puedo;
using ventrik::velocidad::espera_para;
using ventrik::velocidad::Freno;
using ventrik::velocidad::gastar;
using ventrik::velocidad::medir;
using ventrik::velocidad::Microsegundos;
using ventrik::velocidad::OpcionesFreno;
using ventrik::velocidad::recargar;

TEST_CASE("Un cubo sin tope deja pasar todo") {
  Cubo cubo;
  CHECK(cuanto_puedo(cubo) == std::numeric_limits<std::uint64_t>::max());
  CHECK(espera_para(cubo, 1000000) == 0);
  const double antes = cubo.disponibles;
  gastar(cubo, 1000000);
  CHECK(cubo.disponibles == doctest::Approx(antes));
}

TEST_CASE("El cubo de fichas reparte los bytes en el tiempo") {
  Cubo cubo{1000, 2000, 2000, 0};
  recargar(cubo, 1);
  CHECK(cuanto_puedo(cubo) == 2000);
  gastar(cubo, 2000);
  CHECK(cuanto_puedo(cubo) == 0);
  CHECK(espera_para(cubo, 500) == 500000);
  recargar(cubo, 1 + 500000);
  CHECK(cuanto_puedo(cubo) == 500);
  recargar(cubo, 1 + 100000000);
  CHECK(cuanto_puedo(cubo) == 2000);
  gastar(cubo, 10000);
  CHECK(cubo.disponibles == doctest::Approx(-2000.0));
  CHECK(espera_para(cubo, 1) == 2001000);
  const double antes = cubo.disponibles;
  recargar(cubo, 0);
  CHECK(cubo.disponibles == doctest::Approx(antes));
}

TEST_CASE("Sin archivos el freno no frena") {
  OpcionesFreno opciones;
  opciones.maximo_por_segundo = 512 * 1024;
  Freno freno;
  medir(freno, opciones, 30, false, 1000000);
  CHECK_FALSE(freno.frenado);
  CHECK(freno.por_segundo == 512 * 1024);
  CHECK(freno.base_ms == 30);
}

TEST_CASE("La voz atrasada frena los archivos a la mitad y nunca por debajo del mínimo") {
  OpcionesFreno opciones;
  Freno freno;
  freno.por_segundo = 1000000;
  medir(freno, opciones, 20, true, 1000000);
  CHECK(freno.por_segundo == 1000000);
  CHECK_FALSE(freno.frenado);
  medir(freno, opciones, 100, true, 2000000);
  CHECK(freno.frenado);
  CHECK(freno.por_segundo == 500000);
  medir(freno, opciones, 100, true, 2500000);
  CHECK(freno.por_segundo == 500000);
  const std::uint64_t esperados[] = {250000, 125000, 62500, 32768, 32768};
  Microsegundos ahora = 2000000;
  for (const std::uint64_t esperado : esperados) {
    ahora += 1000000;
    medir(freno, opciones, 100, true, ahora);
    CHECK(freno.por_segundo == esperado);
  }
  CHECK(freno.frenado);
}

TEST_CASE("Cuando la voz se recupera sube de a poco") {
  OpcionesFreno opciones;
  Freno freno{32768, 20, 1, 0, true};
  medir(freno, opciones, 25, true, 1000000);
  CHECK(freno.por_segundo == 32768 + 65536);
  CHECK(freno.frenado);
  medir(freno, opciones, 25, true, 2000000);
  CHECK(freno.por_segundo == 32768 + 2 * 65536);
  CHECK(freno.frenado);
}

TEST_CASE("Con un tope fijo deja de frenar al llegar al tope") {
  OpcionesFreno opciones;
  opciones.maximo_por_segundo = 200000;
  Freno freno{150000, 20, 1, 0, true};
  medir(freno, opciones, 25, true, 1000000);
  CHECK(freno.por_segundo == 200000);
  CHECK_FALSE(freno.frenado);
}

TEST_CASE("La base se olvida pasado el tiempo") {
  OpcionesFreno opciones;
  Freno freno;
  medir(freno, opciones, 10, false, 1000000);
  CHECK(freno.base_ms == 10);
  medir(freno, opciones, 50, false, 2000000);
  CHECK(freno.base_ms == 10);
  medir(freno, opciones, 50, false, 1000000 + 60 * 1000000LL);
  CHECK(freno.base_ms == 50);
}
