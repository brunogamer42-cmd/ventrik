#include <winsock2.h>

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <string>

#include "client/lista_del_directorio.h"
#include "directorio_vuelta_de_prueba.h"
#include <doctest/doctest.h>

using namespace ventrik;
using namespace ventrik::directorio;
using vuelta_de_prueba::Bombeo;
using vuelta_de_prueba::Montaje;
using vuelta_de_prueba::anotar_en;
using vuelta_de_prueba::ficha_grande_por_relay;
using vuelta_de_prueba::ficha_por_relay;
using vuelta_de_prueba::nombre_numero;
using vuelta_de_prueba::opciones_con_relay_falso;
using vuelta_de_prueba::servidor_nuevo;
using std::chrono::seconds;

namespace {

protocolo::RelayConocido directorio_en(std::uint16_t puerto, const cifrado::Huella& huella) {
  protocolo::RelayConocido directorio;
  directorio.nombre = "Directorio de prueba";
  const std::string texto = "127.0.0.1:" + std::to_string(puerto);
  directorio.camino = caminos_de_prueba::camino_ip(texto.c_str());
  directorio.huella = huella.bytes();
  return directorio;
}

void anotar_varias(Montaje& montaje, relay_falso::RelayFalsoDeComprobacion& relay, std::size_t cuantas, bool grandes,
                   protocolo::FichaAnotada* primera = nullptr) {
  const auto puerto = montaje.directorio.puerto();
  const auto huella = montaje.directorio.huella();
  for (std::size_t i = 0; i < cuantas; ++i) {
    const auto servidor = servidor_nuevo();
    relay.conocer(servidor.huella.bytes(), servidor.clave);
    const auto ficha = grandes ? ficha_grande_por_relay(relay, nombre_numero(i)) : ficha_por_relay(relay, nombre_numero(i));
    if (i == 0 && primera != nullptr) {
      *primera = ficha;
    }
    const auto anotado = anotar_en(puerto, huella, servidor, ficha);
    REQUIRE(anotado.estado == protocolo::EstadoDeAnotacion::pendiente);
  }
  REQUIRE(prueba::esperar_que([&] { return montaje.registro.veces(EventoDirectorio::listado) == cuantas; }, seconds(40)));
}

}

TEST_CASE("BajaLaListaDelDirectorio") {
  relay_falso::RelayFalsoDeComprobacion relay;
  Montaje montaje(opciones_con_relay_falso(relay));
  Bombeo<true> bombeo(montaje.directorio);
  anotar_varias(montaje, relay, 3, false);
  const std::atomic<bool> cortar{false};
  const auto bajada = cliente::bajar_lista(directorio_en(montaje.directorio.puerto(), montaje.directorio.huella()), 0,
                                           nullptr, cortar);
  CHECK(bajada.resultado == cliente::ResultadoDeLista::nueva);
  CHECK(bajada.version > 0);
  CHECK(bajada.fichas.size() == 3);
  for (const auto& ficha : bajada.fichas) {
    CHECK(ficha.relay.has_value());
    CHECK_FALSE(ficha.directo.has_value());
  }
}

TEST_CASE("ConLaMismaVersionSinCambios") {
  relay_falso::RelayFalsoDeComprobacion relay;
  Montaje montaje(opciones_con_relay_falso(relay));
  Bombeo<true> bombeo(montaje.directorio);
  anotar_varias(montaje, relay, 1, false);
  const auto directorio = directorio_en(montaje.directorio.puerto(), montaje.directorio.huella());
  const std::atomic<bool> cortar{false};
  const auto primera = cliente::bajar_lista(directorio, 0, nullptr, cortar);
  REQUIRE(primera.resultado == cliente::ResultadoDeLista::nueva);
  const auto segunda = cliente::bajar_lista(directorio, primera.version, nullptr, cortar);
  CHECK(segunda.resultado == cliente::ResultadoDeLista::sin_cambios);
  CHECK(segunda.version == primera.version);
  CHECK(segunda.fichas.empty());
}

TEST_CASE("DirectorioApagadoSinDirectorio") {
  protocolo::RelayConocido directorio;
  {
    Montaje montaje;
    directorio = directorio_en(montaje.directorio.puerto(), montaje.directorio.huella());
  }
  const std::atomic<bool> cortar{false};
  const auto bajada = cliente::bajar_lista(directorio, 0, nullptr, cortar);
  CHECK(bajada.resultado == cliente::ResultadoDeLista::sin_directorio);
  CHECK(bajada.fichas.empty());
}

TEST_CASE("RecienArrancadoNegadoConEspera") {
  auto opciones = vuelta_de_prueba::opciones_de_prueba();
  opciones.sin_lista_al_arrancar = seconds(600);
  Montaje montaje(opciones);
  Bombeo<false> bombeo(montaje.directorio);
  const std::atomic<bool> cortar{false};
  const auto bajada = cliente::bajar_lista(directorio_en(montaje.directorio.puerto(), montaje.directorio.huella()), 0,
                                           nullptr, cortar);
  CHECK(bajada.resultado == cliente::ResultadoDeLista::negado);
  CHECK(bajada.motivo == protocolo::MotivoDirectorio::demasiado_rapido);
  CHECK(bajada.segundos_de_espera >= 500);
  CHECK(bajada.segundos_de_espera <= 600);
  CHECK(bajada.fichas.empty());
}

TEST_CASE("HuellaDistintaNoBaja") {
  Montaje montaje;
  Bombeo<false> bombeo(montaje.directorio);
  auto directorio = directorio_en(montaje.directorio.puerto(), montaje.directorio.huella());
  directorio.huella[0] = static_cast<std::uint8_t>(directorio.huella[0] ^ 0xFF);
  const std::atomic<bool> cortar{false};
  const auto bajada = cliente::bajar_lista(directorio, 0, nullptr, cortar);
  CHECK(bajada.resultado == cliente::ResultadoDeLista::sin_directorio);
  CHECK(bajada.fichas.empty());
}

TEST_CASE("CancelarCortaEnseguida") {
  Montaje montaje;
  Bombeo<false> bombeo(montaje.directorio);
  const std::atomic<bool> cortar{true};
  const auto antes = std::chrono::steady_clock::now();
  const auto bajada = cliente::bajar_lista(directorio_en(montaje.directorio.puerto(), montaje.directorio.huella()), 0,
                                           nullptr, cortar);
  CHECK(std::chrono::steady_clock::now() - antes < seconds(2));
  CHECK(bajada.resultado == cliente::ResultadoDeLista::cortada);
  CHECK(bajada.fichas.empty());
}

TEST_CASE("ConDificultadCalculaYBaja") {
  relay_falso::RelayFalsoDeComprobacion relay;
  auto opciones = opciones_con_relay_falso(relay);
  opciones.fichas = 10;
  opciones.casi_lleno_por_mil = 50;
  opciones.dificultad = 6;
  Montaje montaje(opciones);
  Bombeo<true> bombeo(montaje.directorio);
  anotar_varias(montaje, relay, 1, false);
  const std::atomic<bool> cortar{false};
  const auto bajada = cliente::bajar_lista(directorio_en(montaje.directorio.puerto(), montaje.directorio.huella()), 0,
                                           nullptr, cortar);
  CHECK(bajada.resultado == cliente::ResultadoDeLista::nueva);
  CHECK(bajada.fichas.size() == 1);
}

TEST_CASE("ParteDeListaDelTamanoMaximoPasa") {
  constexpr std::size_t kFichas = 24;
  relay_falso::RelayFalsoDeComprobacion relay;
  Montaje montaje(opciones_con_relay_falso(relay));
  Bombeo<true> bombeo(montaje.directorio);
  anotar_varias(montaje, relay, kFichas, true);
  const std::atomic<bool> cortar{false};
  const auto bajada = cliente::bajar_lista(directorio_en(montaje.directorio.puerto(), montaje.directorio.huella()), 0,
                                           nullptr, cortar);
  CHECK(bajada.resultado == cliente::ResultadoDeLista::nueva);
  CHECK(bajada.fichas.size() == kFichas);
}
