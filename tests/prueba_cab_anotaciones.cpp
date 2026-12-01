#include <chrono>
#include <cstdint>
#include <optional>
#include <type_traits>

#include "server/anotaciones.h"
#include <doctest/doctest.h>

using namespace ventrik;
using namespace ventrik::servidor;

static_assert(kPlazoParaConectarAlDirectorio == std::chrono::seconds{10}, "10 s para conectar");
static_assert(kPlazoDeConsultaAlDirectorio == std::chrono::seconds{70}, "70 s en total");
static_assert(kPlazoParaConectarAlDirectorio < kPlazoDeConsultaAlDirectorio, "conectar entra en el total");
static_assert(kVentanaDeComprobacion == std::chrono::seconds{600}, "10 min de ventana");
static_assert(kIntentosPorTandaEnSegundoPlano == 4096, "tanda de 4096 intentos");
static_assert(kMaximoPingsDelDirectorio == 2, "dos pings como mucho");
static_assert(static_cast<int>(TareaDeDirectorio::anotar) == 0, "anotar es la primera");
static_assert(static_cast<int>(TareaDeDirectorio::baja) == 1, "baja es la segunda");
static_assert(static_cast<int>(FaseDeDirectorio::conectando) == 0, "conectando es la primera");
static_assert(static_cast<int>(FaseDeDirectorio::terminada) == 6, "terminada es la ultima");
static_assert(static_cast<int>(LeidoDelDirectorio::Que::nada) == 0, "nada es el primero");
static_assert(static_cast<int>(LeidoDelDirectorio::Que::cortar) == 5, "cortar es el ultimo");
static_assert(!std::is_copy_constructible<PruebaEnSegundoPlano>::value, "el hilo no se copia");
static_assert(!std::is_copy_assignable<PruebaEnSegundoPlano>::value, "el hilo no se asigna");
static_assert(!std::is_copy_constructible<ConsultaAlDirectorio>::value, "la consulta lleva una conexion");
static_assert(!std::is_copy_assignable<ConsultaAlDirectorio>::value, "la consulta no se asigna");
static_assert(!std::is_copy_constructible<AnotacionesEnDirectorios>::value, "las anotaciones no se copian");
static_assert(!std::is_copy_assignable<AnotacionesEnDirectorios>::value, "las anotaciones no se asignan");
static_assert(std::is_default_constructible<PruebaEnSegundoPlano>::value, "la prueba nace vacia");
static_assert(std::is_default_constructible<AnotacionesEnDirectorios>::value, "las anotaciones nacen vacias");
static_assert(!std::is_default_constructible<ConsultaAlDirectorio>::value, "la consulta pide sus datos");
static_assert(std::is_same<decltype(PedidoAlDirectorio::tarea), TareaDeDirectorio>::value, "tarea");
static_assert(std::is_same<decltype(EstadoDeDirectorio::contactado), std::optional<red::Direccion>>::value, "contactado");
static_assert(std::is_same<decltype(EstadoDeDirectorio::proxima), Instante>::value, "proxima");

TEST_CASE("AnotacionesCabConstantes") {
  CHECK(kPlazoParaConectarAlDirectorio.count() == 10);
  CHECK(kPlazoDeConsultaAlDirectorio.count() == 70);
  CHECK(kVentanaDeComprobacion.count() == 10);
  CHECK(kIntentosPorTandaEnSegundoPlano == 4096);
  CHECK(kMaximoPingsDelDirectorio == 2);
}

TEST_CASE("AnotacionesCabValoresDeFabrica") {
  const ResultadoDeDirectorio resultado{};
  CHECK(resultado.estado == protocolo::EstadoDeLista::sin_respuesta);
  CHECK_FALSE(resultado.motivo.has_value());
  CHECK(resultado.segundos == 0);

  const LeidoDelDirectorio leido{};
  CHECK(leido.que == LeidoDelDirectorio::Que::cortar);
  CHECK(leido.marca == 0);
  CHECK(leido.resultado.estado == protocolo::EstadoDeLista::sin_respuesta);

  const PedidoAlDirectorio pedido{};
  CHECK(pedido.tarea == TareaDeDirectorio::anotar);
  CHECK_FALSE(pedido.sin_prueba);
  CHECK_FALSE(pedido.puede_calcular);

  const EstadoDeDirectorio estado{};
  CHECK(estado.ultimo_final == protocolo::EstadoDeLista::esperando);
  CHECK(estado.visible.estado == protocolo::EstadoDeLista::esperando);
  CHECK_FALSE(estado.renovacion);
  CHECK(estado.sin_respuesta == 0);
  CHECK_FALSE(estado.ultima_prueba.has_value());
  CHECK_FALSE(estado.mandada.has_value());
  CHECK_FALSE(estado.contactado.has_value());
  CHECK_FALSE(estado.cambiada);
  CHECK_FALSE(estado.quitado);

  const Toca toca{};
  CHECK(toca.cuando == Instante::max());
  CHECK(toca.tarea == TareaDeDirectorio::anotar);
}
