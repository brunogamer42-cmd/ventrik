#include <chrono>
#include <cstdint>
#include <thread>
#include <utility>
#include <vector>

#include "common/cifrado/tls.h"
#include "common/protocol/caminos.h"
#include "common/protocol/directorio.h"
#include "common/red/red.h"
#include "directorio_vuelta_de_prueba.h"
#include "server/anotaciones.h"
#include "servidor_de_prueba.h"
#include <doctest/doctest.h>

using namespace ventrik;
using namespace ventrik::servidor;
using std::chrono::milliseconds;
using std::chrono::seconds;
using vuelta_de_prueba::Bombeo;
using vuelta_de_prueba::Montaje;

namespace {
protocolo::RelayConocido directorio_con(const cifrado::Huella& huella) {
  protocolo::RelayConocido directorio;
  directorio.huella = huella.bytes();
  return directorio;
}

PedidoAlDirectorio pedido_de(TareaDeDirectorio tarea) {
  PedidoAlDirectorio pedido;
  pedido.tarea = tarea;
  pedido.ficha = directorio_de_prueba::anotada_por_relay();
  pedido.ficha.relay = directorio_de_prueba::relay_de_ficha_por_ip("203.0.113.9:7703");
  return pedido;
}

red::Direccion local_en(std::uint16_t puerto) { return red::Direccion{prueba::kLocal, puerto}; }

bool terminar_sola(ConsultaAlDirectorio& consulta, milliseconds limite) {
  const auto hasta = std::chrono::steady_clock::now() + limite;
  while (consulta.fase() != FaseDeDirectorio::terminada && std::chrono::steady_clock::now() < hasta) {
    consulta.atender(std::chrono::steady_clock::now());
    std::this_thread::sleep_for(milliseconds(2));
  }
  return consulta.fase() == FaseDeDirectorio::terminada;
}
}

TEST_CASE("ConsultaAnotaConElDirectorioDePrueba") {
  Montaje montaje;
  const auto config = cifrado::ConfigTls::para_programa();
  REQUIRE(config);
  const auto identidad = prueba::identidad_nueva();
  Bombeo<false> bombeo(montaje.directorio);
  ConsultaAlDirectorio consulta(directorio_con(montaje.directorio.huella()), {local_en(montaje.directorio.puerto())},
                                *config, identidad, pedido_de(TareaDeDirectorio::anotar), std::chrono::steady_clock::now());
  CHECK(consulta.fase() == FaseDeDirectorio::conectando);
  REQUIRE(terminar_sola(consulta, seconds(10)));
  bombeo.parar();
  CHECK(consulta.resultado().estado == protocolo::EstadoDeLista::pendiente);
  CHECK(montaje.registro.veces(ventrik::directorio::EventoDirectorio::anotado) == 1);
  CHECK(montaje.directorio.libro().cuantas() == 1);
}

TEST_CASE("ConsultaDaDeBaja") {
  Montaje montaje;
  const auto config = cifrado::ConfigTls::para_programa();
  REQUIRE(config);
  const auto identidad = prueba::identidad_nueva();
  Bombeo<false> bombeo(montaje.directorio);
  {
    ConsultaAlDirectorio anota(directorio_con(montaje.directorio.huella()), {local_en(montaje.directorio.puerto())}, *config,
                               identidad, pedido_de(TareaDeDirectorio::anotar), std::chrono::steady_clock::now());
    REQUIRE(terminar_sola(anota, seconds(10)));
    REQUIRE(anota.resultado().estado == protocolo::EstadoDeLista::pendiente);
  }
  ConsultaAlDirectorio baja(directorio_con(montaje.directorio.huella()), {local_en(montaje.directorio.puerto())}, *config,
                            identidad, pedido_de(TareaDeDirectorio::baja), std::chrono::steady_clock::now());
  REQUIRE(terminar_sola(baja, seconds(10)));
  bombeo.parar();
  CHECK(baja.resultado().estado == protocolo::EstadoDeLista::esperando);
  CHECK(montaje.directorio.libro().cuantas() == 0);
}

TEST_CASE("ConsultaSinDirectorioTerminaSinRespuesta") {
  const auto config = cifrado::ConfigTls::para_programa();
  REQUIRE(config);
  const auto identidad = prueba::identidad_nueva();
  Montaje montaje;
  const auto huella = montaje.directorio.huella();

  ConsultaAlDirectorio sin_destinos(directorio_con(huella), {}, *config, identidad, pedido_de(TareaDeDirectorio::anotar),
                                    std::chrono::steady_clock::now());
  CHECK(sin_destinos.fase() == FaseDeDirectorio::terminada);
  CHECK(sin_destinos.resultado().estado == protocolo::EstadoDeLista::sin_respuesta);
  CHECK(sin_destinos.socket() == nullptr);
  CHECK_FALSE(sin_destinos.quiere_escribir());

  std::uint16_t cerrado = 0;
  {
    const auto escucha = red::escuchar(local_en(0));
    REQUIRE(escucha.valido());
    const auto donde = red::direccion_local(escucha);
    REQUIRE(donde.has_value());
    cerrado = donde->puerto;
  }
  ConsultaAlDirectorio sin_puerto(directorio_con(huella), {local_en(cerrado)}, *config, identidad,
                                  pedido_de(TareaDeDirectorio::anotar), std::chrono::steady_clock::now());
  REQUIRE(terminar_sola(sin_puerto, seconds(12)));
  CHECK(sin_puerto.resultado().estado == protocolo::EstadoDeLista::sin_respuesta);
}

TEST_CASE("ConsultaConHuellaDistintaNoMandaNada") {
  Montaje montaje;
  const auto config = cifrado::ConfigTls::para_programa();
  REQUIRE(config);
  const auto identidad = prueba::identidad_nueva();
  auto otra = montaje.directorio.huella().bytes();
  otra[0] = static_cast<std::uint8_t>(otra[0] ^ 0xFF);
  protocolo::RelayConocido directorio;
  directorio.huella = otra;
  Bombeo<false> bombeo(montaje.directorio);
  ConsultaAlDirectorio consulta(directorio, {local_en(montaje.directorio.puerto())}, *config, identidad,
                                pedido_de(TareaDeDirectorio::anotar), std::chrono::steady_clock::now());
  REQUIRE(terminar_sola(consulta, seconds(10)));
  bombeo.parar();
  CHECK(consulta.resultado().estado == protocolo::EstadoDeLista::huella_distinta);
  CHECK(montaje.registro.veces(ventrik::directorio::EventoDirectorio::anotado) == 0);
  CHECK(montaje.directorio.libro().cuantas() == 0);
}

TEST_CASE("ConsultaVenceALosSetentaSegundos") {
  const auto config = cifrado::ConfigTls::para_programa();
  REQUIRE(config);
  const auto identidad = prueba::identidad_nueva();
  const auto escucha = red::escuchar(local_en(0));
  REQUIRE(escucha.valido());
  const auto donde = red::direccion_local(escucha);
  REQUIRE(donde.has_value());
  protocolo::RelayConocido directorio;
  const auto inicio = std::chrono::steady_clock::now();
  ConsultaAlDirectorio consulta(directorio, {local_en(donde->puerto)}, *config, identidad,
                                pedido_de(TareaDeDirectorio::anotar), inicio);
  const auto hasta = std::chrono::steady_clock::now() + seconds(5);
  while (consulta.fase() == FaseDeDirectorio::conectando && std::chrono::steady_clock::now() < hasta) {
    consulta.atender(inicio);
    std::this_thread::sleep_for(milliseconds(2));
  }
  REQUIRE(consulta.fase() != FaseDeDirectorio::terminada);
  consulta.atender(inicio + seconds(69));
  CHECK(consulta.fase() != FaseDeDirectorio::terminada);
  consulta.atender(inicio + seconds(70));
  CHECK(consulta.fase() == FaseDeDirectorio::terminada);
  CHECK(consulta.resultado().estado == protocolo::EstadoDeLista::sin_respuesta);
  consulta.atender(inicio + seconds(71));
  CHECK(consulta.resultado().estado == protocolo::EstadoDeLista::sin_respuesta);
}
