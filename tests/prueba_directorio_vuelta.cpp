#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <thread>

#include "directorio_vuelta_de_prueba.h"
#include <doctest/doctest.h>

using namespace ventrik;
using namespace ventrik::directorio;
using vuelta_de_prueba::Bombeo;
using vuelta_de_prueba::Montaje;
using vuelta_de_prueba::anotar_en;
using vuelta_de_prueba::bombear_hasta;
using vuelta_de_prueba::opciones_de_prueba;
using vuelta_de_prueba::saludar;
using vuelta_de_prueba::servidor_nuevo;
using std::chrono::milliseconds;
using std::chrono::seconds;

namespace {
red::Socket conectar_a(std::uint16_t puerto) {
  auto socket = red::conectar(red::Direccion{prueba::kLocal, puerto}, milliseconds(2000));
  REQUIRE(socket.valido());
  return socket;
}

protocolo::FichaAnotada ficha_de_relay_ajeno() {
  auto ficha = directorio_de_prueba::anotada_por_relay();
  ficha.relay = directorio_de_prueba::relay_de_ficha_por_ip("203.0.113.9:7703");
  return ficha;
}
}

TEST_CASE("DirectorioEscuchaYContestaLista") {
  Montaje montaje;
  const auto puerto = montaje.directorio.puerto();
  const auto huella = montaje.directorio.huella();
  Bombeo<false> bombeo(montaje.directorio);
  prueba::ConsultaDePrueba consulta(puerto, huella);
  const auto desafio = saludar(consulta);
  CHECK(desafio.dificultad == 0);
  protocolo::DirectorioPedirLista pedido;
  pedido.version = 0;
  pedido.prueba_de_trabajo = 0;
  consulta.mandar(pedido);
  const auto parte = consulta.esperar<protocolo::DirectorioParteDeLista>();
  REQUIRE(parte.has_value());
  CHECK(parte->parte == 0);
  CHECK(parte->total == 1);
  CHECK(parte->fichas.empty());
}

TEST_CASE("RenovacionEntraConLasConsultasLlenas") {
  auto opciones = opciones_de_prueba();
  opciones.consultas_en_total = 3;
  opciones.consultas_reservadas = 1;
  opciones.consultas_por_ip = 10;
  opciones.consultas_por_bloque = 10;
  Montaje montaje(opciones);
  const auto puerto = montaje.directorio.puerto();
  const auto huella = montaje.directorio.huella();
  const auto servidor = servidor_nuevo();
  const auto ficha = ficha_de_relay_ajeno();
  {
    Bombeo<false> bombeo(montaje.directorio);
    const auto primera = anotar_en(puerto, huella, servidor, ficha);
    CHECK(primera.estado == protocolo::EstadoDeAnotacion::pendiente);
    CHECK(prueba::esperar_que([&] { return montaje.registro.veces(EventoDirectorio::anotado) == 1; }));
  }
  CHECK(bombear_hasta<false>(montaje.directorio, [&] { return montaje.directorio.consultas() == 0; }));
  CHECK(montaje.directorio.libro().cuantas() == 1);

  const auto quieta_1 = conectar_a(puerto);
  const auto quieta_2 = conectar_a(puerto);
  CHECK(bombear_hasta<false>(montaje.directorio, [&] { return montaje.directorio.consultas() == 2; }));

  Bombeo<false> bombeo(montaje.directorio);
  const auto renovada = anotar_en(puerto, huella, servidor, ficha);
  CHECK(renovada.estado == protocolo::EstadoDeAnotacion::pendiente);
  CHECK(renovada.segundos_para_renovar == opciones.renovar_pendiente);
}

TEST_CASE("ConsultaQueNoSaludaSeCorta") {
  auto opciones = opciones_de_prueba();
  opciones.tiempo_para_saludar = milliseconds(300);
  Montaje montaje(opciones);
  const auto puerto = montaje.directorio.puerto();
  Bombeo<false> bombeo(montaje.directorio);
  const auto muda = conectar_a(puerto);
  CHECK(prueba::esperar_que([&] { return montaje.registro.veces(EventoDirectorio::no_es_tls) == 1; }, seconds(5)));
  std::array<std::uint8_t, 16> destino{};
  bool cerrada = false;
  const auto hasta = std::chrono::steady_clock::now() + seconds(3);
  while (!cerrada && std::chrono::steady_clock::now() < hasta) {
    cerrada = relay::recibir_tcp(muda, destino).estado == relay::Lectura::cerrado;
    red::esperar(muda, true, false, milliseconds(50));
  }
  CHECK(cerrada);
}
