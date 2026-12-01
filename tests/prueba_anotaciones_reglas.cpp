#include <chrono>
#include <cstdint>
#include <optional>

#include "common/protocol/directorio.h"
#include "directorio_fichas_de_prueba.h"
#include "server/anotaciones.h"
#include "server/lista_publica.h"
#include <doctest/doctest.h>

using namespace ventrik;
using namespace ventrik::servidor;
using protocolo::EstadoDeLista;
using protocolo::MotivoDirectorio;
using std::chrono::minutes;
using std::chrono::seconds;

namespace {
Instante inicio() { return Instante{} + std::chrono::hours(10); }

ResultadoDeDirectorio resultado_de(EstadoDeLista estado, std::uint32_t segundos = 0,
                                   std::optional<MotivoDirectorio> motivo = std::nullopt) {
  ResultadoDeDirectorio resultado;
  resultado.estado = estado;
  resultado.segundos = segundos;
  resultado.motivo = motivo;
  return resultado;
}

protocolo::FichaAnotada directa(std::uint16_t puerto = 7700) {
  auto ficha = directorio_de_prueba::anotada_directa();
  ficha.puerto = puerto;
  return ficha;
}

protocolo::FichaAnotada por_relay(const char* direccion) {
  auto ficha = directorio_de_prueba::anotada_por_relay();
  ficha.relay = directorio_de_prueba::relay_de_ficha_por_ip(direccion);
  return ficha;
}

FichaArmada armada(const std::optional<protocolo::FichaAnotada>& ficha) {
  FichaArmada armada;
  armada.ficha = ficha;
  return armada;
}

seconds hasta_proxima(const EstadoDeDirectorio& estado, Instante ahora) {
  return std::chrono::duration_cast<seconds>(estado.proxima - ahora);
}
}

TEST_CASE("RenovacionSinPruebaYUnaPorHora") {
  const auto ahora = inicio();
  const auto ficha = directa();
  EstadoDeDirectorio estado;
  CHECK_FALSE(es_renovacion(estado, ficha));
  CHECK(puede_calcular(estado, ahora));
  CHECK(aplicar(estado, TareaDeDirectorio::anotar, resultado_de(EstadoDeLista::listado, 300), ficha, true, ahora));
  CHECK(estado.renovacion);
  CHECK(es_renovacion(estado, ficha));
  REQUIRE(estado.ultima_prueba.has_value());
  CHECK(*estado.ultima_prueba == ahora);
  CHECK(hasta_proxima(estado, ahora) == seconds(300));
  CHECK_FALSE(puede_calcular(estado, ahora + minutes(59)));
  CHECK(puede_calcular(estado, ahora + minutes(60)));
  aplicar(estado, TareaDeDirectorio::anotar, resultado_de(EstadoDeLista::listado, 300), ficha, false, ahora + seconds(300));
  CHECK(*estado.ultima_prueba == ahora);
  CHECK(estado.sin_respuesta == 0);
  CHECK(estado.ultimo_final == EstadoDeLista::listado);
}

TEST_CASE("SinRespuestaEsperaCadaVezMas") {
  const auto ahora = inicio();
  EstadoDeDirectorio estado;
  seconds anterior{0};
  for (std::uint32_t vez = 1; vez <= 5; ++vez) {
    aplicar(estado, TareaDeDirectorio::anotar, resultado_de(EstadoDeLista::sin_respuesta), std::nullopt, false, ahora);
    CHECK(estado.sin_respuesta == vez);
    CHECK(hasta_proxima(estado, ahora) == espera_sin_respuesta(vez));
    CHECK(hasta_proxima(estado, ahora) > anterior);
    anterior = hasta_proxima(estado, ahora);
  }
  EstadoDeDirectorio otro;
  aplicar(otro, TareaDeDirectorio::anotar, resultado_de(EstadoDeLista::sin_respuesta), std::nullopt, false, ahora);
  CHECK(hasta_proxima(otro, ahora) == seconds(60));
  aplicar(otro, TareaDeDirectorio::anotar, resultado_de(EstadoDeLista::sin_respuesta), std::nullopt, false, ahora);
  CHECK(hasta_proxima(otro, ahora) == seconds(120));
  for (int i = 0; i < 20; ++i) {
    aplicar(otro, TareaDeDirectorio::anotar, resultado_de(EstadoDeLista::sin_respuesta), std::nullopt, false, ahora);
  }
  CHECK(hasta_proxima(otro, ahora) == seconds(1800));
  aplicar(otro, TareaDeDirectorio::anotar, resultado_de(EstadoDeLista::listado, 300), directa(), false, ahora);
  CHECK(otro.sin_respuesta == 0);
}

TEST_CASE("CambioDeFichaComoMuchoUnaVezPorMinuto") {
  const auto ahora = inicio();
  const auto ficha = armada(directa());
  EstadoDeDirectorio estado;
  estado.ultimo_final = EstadoDeLista::listado;
  estado.intento_en = ahora;
  estado.proxima = ahora + seconds(300);
  CHECK(que_toca(estado, ficha).cuando == ahora + seconds(300));
  estado.cambiada = true;
  const auto toca = que_toca(estado, ficha);
  CHECK(toca.cuando == ahora + seconds(60));
  CHECK(toca.tarea == TareaDeDirectorio::anotar);
  estado.proxima = ahora + seconds(30);
  CHECK(que_toca(estado, ficha).cuando == ahora + seconds(30));
  estado.proxima = ahora + seconds(300);
  estado.ultimo_final = EstadoDeLista::pendiente;
  CHECK(que_toca(estado, ficha).cuando == ahora + seconds(60));
  estado.ultimo_final = EstadoDeLista::negado;
  CHECK(que_toca(estado, ficha).cuando == ahora + seconds(300));
  estado.ultimo_final = EstadoDeLista::sin_respuesta;
  CHECK(que_toca(estado, ficha).cuando == ahora + seconds(300));
}

TEST_CASE("SinFichaYConMandadaTocaBaja") {
  const auto ahora = inicio();
  EstadoDeDirectorio estado;
  estado.proxima = ahora + seconds(10);
  CHECK(que_toca(estado, armada(std::nullopt)).cuando == Instante::max());
  estado.mandada = directa();
  const auto baja = que_toca(estado, armada(std::nullopt));
  CHECK(baja.tarea == TareaDeDirectorio::baja);
  CHECK(baja.cuando == ahora + seconds(10));
  const auto anota = que_toca(estado, armada(directa()));
  CHECK(anota.tarea == TareaDeDirectorio::anotar);
  CHECK(anota.cuando == ahora + seconds(10));
  estado.quitado = true;
  CHECK(que_toca(estado, armada(directa())).tarea == TareaDeDirectorio::baja);
  estado.mandada.reset();
  CHECK(que_toca(estado, armada(directa())).cuando == Instante::max());
  aplicar(estado, TareaDeDirectorio::baja, resultado_de(EstadoDeLista::esperando), std::nullopt, false, ahora);
  CHECK_FALSE(estado.mandada.has_value());
  CHECK_FALSE(estado.renovacion);
}

TEST_CASE("NegadoPorPruebaDejaDeSerRenovacion") {
  const auto ahora = inicio();
  const auto ficha = directa();
  EstadoDeDirectorio estado;
  aplicar(estado, TareaDeDirectorio::anotar, resultado_de(EstadoDeLista::listado, 300), ficha, false, ahora);
  REQUIRE(es_renovacion(estado, ficha));
  aplicar(estado, TareaDeDirectorio::anotar,
          resultado_de(EstadoDeLista::negado, 600, MotivoDirectorio::no_responde_directo), ficha, false, ahora);
  CHECK(estado.renovacion);
  CHECK(estado.mandada.has_value());
  aplicar(estado, TareaDeDirectorio::anotar, resultado_de(EstadoDeLista::negado, 600, MotivoDirectorio::prueba_de_trabajo),
          ficha, false, ahora);
  CHECK_FALSE(estado.renovacion);
  CHECK_FALSE(es_renovacion(estado, ficha));
}

TEST_CASE("OtroCaminoNoEsRenovacion") {
  EstadoDeDirectorio directo;
  directo.renovacion = true;
  directo.mandada = directa(7700);
  CHECK(es_renovacion(directo, directa(7700)));
  CHECK_FALSE(es_renovacion(directo, directa(7701)));
  CHECK_FALSE(es_renovacion(directo, por_relay("203.0.113.9:7703")));

  EstadoDeDirectorio relay;
  relay.renovacion = true;
  relay.mandada = por_relay("203.0.113.9:7703");
  CHECK(es_renovacion(relay, por_relay("203.0.113.9:7703")));
  CHECK_FALSE(es_renovacion(relay, por_relay("203.0.113.10:7703")));
  CHECK_FALSE(es_renovacion(relay, por_relay("203.0.113.9:7704")));
  CHECK_FALSE(es_renovacion(relay, directa(7700)));
  auto otra_huella = por_relay("203.0.113.9:7703");
  otra_huella.relay->huella[0] = static_cast<std::uint8_t>(otra_huella.relay->huella[0] ^ 0xFF);
  CHECK_FALSE(es_renovacion(relay, otra_huella));

  EstadoDeDirectorio sin_marca;
  sin_marca.renovacion = true;
  CHECK_FALSE(es_renovacion(sin_marca, directa()));
  EstadoDeDirectorio sin_renovacion;
  sin_renovacion.mandada = directa();
  CHECK_FALSE(es_renovacion(sin_renovacion, directa()));
}

TEST_CASE("NoComprobadoSigueSiendoRenovacion") {
  const auto ahora = inicio();
  const auto ficha = por_relay("203.0.113.9:7703");
  EstadoDeDirectorio estado;
  aplicar(estado, TareaDeDirectorio::anotar, resultado_de(EstadoDeLista::pendiente, 120), ficha, true, ahora);
  CHECK(estado.ultimo_final == EstadoDeLista::pendiente);
  CHECK(estado.renovacion);
  CHECK(es_renovacion(estado, ficha));
  CHECK(hasta_proxima(estado, ahora) == seconds(120));
  CHECK(estado.visible.segundos == 0);
  CHECK(estado.visible.estado == EstadoDeLista::pendiente);
  CHECK_FALSE(aplicar(estado, TareaDeDirectorio::anotar, resultado_de(EstadoDeLista::pendiente, 120), ficha, false, ahora));
  CHECK(aplicar(estado, TareaDeDirectorio::anotar, resultado_de(EstadoDeLista::listado, 120), ficha, false, ahora));
  CHECK(es_renovacion(estado, ficha));
}

TEST_CASE("NegadoPruebaDeTrabajoReintentaConPrueba") {
  const auto ahora = inicio();
  const auto ficha = directa();
  EstadoDeDirectorio estado;
  aplicar(estado, TareaDeDirectorio::anotar, resultado_de(EstadoDeLista::listado, 300), ficha, false, ahora);
  REQUIRE(estado.renovacion);
  const auto negado = resultado_de(EstadoDeLista::negado, 0, MotivoDirectorio::prueba_de_trabajo);
  aplicar(estado, TareaDeDirectorio::anotar, negado, ficha, false, ahora);
  CHECK(hasta_proxima(estado, ahora) == seconds(1));
  CHECK_FALSE(estado.renovacion);
  CHECK_FALSE(es_renovacion(estado, ficha));
  aplicar(estado, TareaDeDirectorio::anotar, negado, ficha, true, ahora + seconds(1));
  CHECK(hasta_proxima(estado, ahora + seconds(1)) == espera_tras_negado(0));
  CHECK(hasta_proxima(estado, ahora + seconds(1)) >= seconds(60));
  CHECK_FALSE(estado.renovacion);
  REQUIRE(estado.ultima_prueba.has_value());
  CHECK(*estado.ultima_prueba == ahora + seconds(1));

  EstadoDeDirectorio alta;
  aplicar(alta, TareaDeDirectorio::anotar, resultado_de(EstadoDeLista::dificultad_alta), ficha, false, ahora);
  CHECK(hasta_proxima(alta, ahora) == kEntrePruebasDeTrabajo);
  aplicar(alta, TareaDeDirectorio::anotar, resultado_de(EstadoDeLista::version_vieja), ficha, false, ahora);
  CHECK(hasta_proxima(alta, ahora) == kEsperaDeVersionVieja);
  aplicar(alta, TareaDeDirectorio::anotar, resultado_de(EstadoDeLista::negado, 5, MotivoDirectorio::ficha_invalida), ficha,
          false, ahora);
  CHECK(hasta_proxima(alta, ahora) == kEsperaDeFichaInvalida);
}
