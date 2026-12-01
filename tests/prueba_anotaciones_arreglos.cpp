#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

#include "anotaciones_de_prueba.h"
#include <doctest/doctest.h>

using namespace ventrik;
using namespace ventrik::servidor;
using namespace anotaciones_de_prueba;
using protocolo::EstadoDeLista;
using protocolo::MotivoDirectorio;
using vuelta_de_prueba::Bombeo;
using vuelta_de_prueba::Montaje;
using std::chrono::milliseconds;
using std::chrono::seconds;

TEST_CASE("RelayPrendidoCortaLaAnotacionDirecta") {
  Montaje montaje;
  const auto identidad = prueba::identidad_nueva();
  AnotacionesEnDirectorios anotaciones;
  FichaArmada directa;
  directa.ficha = directorio_de_prueba::anotada_directa();
  FichaArmada esperando;
  esperando.si_no_hay = EstadoDeLista::esperando_relay;
  anotaciones.poner({directorio_de(montaje)}, identidad, std::chrono::steady_clock::now());
  anotaciones.poner_ficha(directa);
  girar(anotaciones, seconds(0), seconds(3), [&] { return !anotaciones.para_leer().empty(); });
  REQUIRE_FALSE(anotaciones.para_leer().empty());
  anotaciones.poner_ficha(esperando);
  anotaciones.poner_ficha(ficha_por_relay());
  Bombeo<false> bombeo(montaje.directorio);
  girar(anotaciones, seconds(0), seconds(10), [&] {
    const auto estado = estado_de(anotaciones, 0);
    return estado == EstadoDeLista::pendiente || estado == EstadoDeLista::negado;
  });
  bombeo.parar();
  CHECK(estado_de(anotaciones, 0) == EstadoDeLista::pendiente);
  const auto anotada = montaje.directorio.libro().buscar(identidad.huella().bytes());
  REQUIRE(anotada != nullptr);
  CHECK(anotada->relay_anotado.has_value());
  CHECK(montaje.registro.veces(ventrik::directorio::EventoDirectorio::anotado) == 1);
}

TEST_CASE("DirectorioQuitadoMientrasSeBuscaSuNombreNoRecibeLaAnotacion") {
  const auto identidad = prueba::identidad_nueva();
  AnotacionesEnDirectorios anotaciones;
  protocolo::RelayConocido directorio;
  directorio.nombre = "Por nombre";
  directorio.camino = caminos_de_prueba::camino_nombre("203.0.113.5", 7702);
  directorio.huella = caminos_de_prueba::huella_de(5);
  const auto ahora = std::chrono::steady_clock::now();
  anotaciones.poner({directorio}, identidad, ahora);
  anotaciones.poner_ficha(ficha_por_relay());
  anotaciones.atender(ahora);
  anotaciones.poner({}, identidad, ahora);
  girar(anotaciones, seconds(0), milliseconds(700), [&] { return !anotaciones.para_escribir().empty(); });
  CHECK(anotaciones.para_escribir().empty());
  CHECK(anotaciones.para_leer().empty());
  anotaciones.cerrar();
}

TEST_CASE("EsperaTrasPruebaNegadaEnRenovacionTieneTope") {
  const auto ahora = std::chrono::steady_clock::now();
  const auto ficha = directorio_de_prueba::anotada_directa();
  EstadoDeDirectorio estado;
  ResultadoDeDirectorio listado;
  listado.estado = EstadoDeLista::listado;
  listado.segundos = 300;
  aplicar(estado, TareaDeDirectorio::anotar, listado, ficha, false, ahora);
  REQUIRE(estado.renovacion);
  REQUIRE(estado.mandada.has_value());
  ResultadoDeDirectorio negado;
  negado.estado = EstadoDeLista::negado;
  negado.motivo = MotivoDirectorio::prueba_de_trabajo;
  negado.segundos = 0xFFFFFFFFu;
  const auto despues = ahora + seconds(300);
  aplicar(estado, TareaDeDirectorio::anotar, negado, ficha, false, despues);
  CHECK(std::chrono::duration_cast<seconds>(estado.proxima - despues) <= kMaximaEsperaTrasNegado);
  CHECK(std::chrono::duration_cast<seconds>(estado.proxima - despues) >= seconds(1));
}

TEST_CASE("QuitadosSinRespuestaTienenTope") {
  const std::size_t tope = protocolo::kMaximoEstadosDeLista;
  std::vector<EstadoDeDirectorio> estados;
  for (std::size_t i = 0; i < tope + 3 * tope; ++i) {
    EstadoDeDirectorio estado;
    estado.directorio.huella = caminos_de_prueba::huella_de(static_cast<std::uint8_t>(i + 1));
    estado.mandada = directorio_de_prueba::anotada_directa();
    estado.quitado = i >= tope;
    estados.push_back(std::move(estado));
  }
  acotar_quitados(estados);
  REQUIRE(estados.size() == 2 * tope);
  std::size_t quitados = 0;
  for (std::size_t i = 0; i < estados.size(); ++i) {
    CHECK(estados[i].directorio.huella == caminos_de_prueba::huella_de(static_cast<std::uint8_t>(i + 1)));
    if (estados[i].quitado) {
      ++quitados;
    }
  }
  CHECK(quitados == tope);
}
