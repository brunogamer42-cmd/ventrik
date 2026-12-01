#include <chrono>
#include <cstdint>
#include <type_traits>

#include "server/anotaciones_consulta.h"
#include <doctest/doctest.h>

using namespace ventrik;
using namespace ventrik::servidor;

static_assert(kPlazoParaConectarAlDirectorio == std::chrono::seconds{10}, "10 s para conectar");
static_assert(kPlazoDeConsultaAlDirectorio == std::chrono::seconds{70}, "70 s en total");
static_assert(kVentanaDeComprobacion == std::chrono::seconds{600}, "10 min de ventana");
static_assert(kIntentosPorTandaEnSegundoPlano == 4096, "tanda de 4096 intentos");
static_assert(kMaximoPingsDelDirectorio == 2, "dos pings como mucho");
static_assert(static_cast<int>(TareaDeDirectorio::baja) == 1, "baja es la segunda");
static_assert(static_cast<int>(FaseDeDirectorio::terminada) == 6, "terminada es la ultima");
static_assert(static_cast<int>(LeidoDelDirectorio::Que::cortar) == 5, "cortar es el ultimo");
static_assert(std::is_default_constructible<PruebaEnSegundoPlano>::value, "la prueba nace vacia");
static_assert(!std::is_default_constructible<ConsultaAlDirectorio>::value, "la consulta pide sus datos");
static_assert(std::is_same<decltype(PedidoAlDirectorio::tarea), TareaDeDirectorio>::value, "tarea");

TEST_CASE("AnotacionesConsultaCabDeclara") {
  const ResultadoDeDirectorio resultado{};
  CHECK(resultado.estado == protocolo::EstadoDeLista::sin_respuesta);
  CHECK(resultado.segundos == 0);
}
