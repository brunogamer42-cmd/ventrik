#include <winsock2.h>

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <thread>

#include "directorio_vuelta_de_prueba.h"
#include <doctest/doctest.h>

using namespace ventrik;
using namespace ventrik::directorio;
using vuelta_de_prueba::Bombeo;
using vuelta_de_prueba::Montaje;
using vuelta_de_prueba::anotar_en;
using vuelta_de_prueba::ficha_por_relay;
using vuelta_de_prueba::nombre_numero;
using vuelta_de_prueba::opciones_con_relay_falso;
using vuelta_de_prueba::opciones_de_prueba;
using vuelta_de_prueba::saludar;
using vuelta_de_prueba::servidor_nuevo;
using vuelta_de_prueba::una_ronda;
using std::chrono::milliseconds;

namespace {
OpcionesDirectorio chicas(OpcionesDirectorio opciones, std::size_t total, std::size_t reservadas, std::size_t por_ip) {
  opciones.consultas_en_total = total;
  opciones.consultas_reservadas = reservadas;
  opciones.consultas_por_ip = por_ip;
  opciones.consultas_por_bloque = por_ip;
  opciones.cede_sin_saludo = milliseconds(100);
  return opciones;
}

void rondas(Directorio& directorio, int cuantas) {
  const auto listos = std::make_unique<relay::Listos>();
  for (int i = 0; i < cuantas; ++i) {
    una_ronda<false>(directorio, *listos);
  }
}

void esperar_a_que_envejezcan() { std::this_thread::sleep_for(milliseconds(250)); }

red::Socket conectar_desde(std::uint32_t ip, std::uint16_t puerto) {
  const red::Direccion origen{ip, 0};
  auto socket = red::conectar(red::Direccion{prueba::kLocal, puerto}, milliseconds(2000), nullptr, &origen);
  REQUIRE(socket.valido());
  return socket;
}

red::Socket conectar_a(std::uint16_t puerto) {
  auto socket = red::conectar(red::Direccion{prueba::kLocal, puerto}, milliseconds(2000));
  REQUIRE(socket.valido());
  return socket;
}

bool la_cerraron(const red::Socket& socket) {
  std::array<std::uint8_t, 16> destino{};
  const auto hasta = std::chrono::steady_clock::now() + std::chrono::seconds(3);
  while (std::chrono::steady_clock::now() < hasta) {
    const auto leido = relay::recibir_tcp(socket, destino);
    if (leido.estado == relay::Lectura::cerrado) {
      return true;
    }
    red::esperar(socket, true, false, milliseconds(50));
  }
  return false;
}

bool sigue_abierta(const red::Socket& socket) {
  std::array<std::uint8_t, 16> destino{};
  return relay::recibir_tcp(socket, destino).estado == relay::Lectura::esperar;
}

void mandar_basura_de_tls(const red::Socket& socket) {
  const char cabecera[] = {0x16, 0x03, 0x01, 0x02, 0x00};
  REQUIRE(::send(static_cast<SOCKET>(socket.get()), cabecera, sizeof(cabecera), 0) == sizeof(cabecera));
}
}

TEST_CASE("LlenoSinSaludoCedeElLugar") {
  Montaje montaje(chicas(opciones_de_prueba(), 2, 1, 10));
  const auto vieja = conectar_a(montaje.directorio.puerto());
  rondas(montaje.directorio, 3);
  REQUIRE(montaje.directorio.consultas() == 1);
  esperar_a_que_envejezcan();
  const auto nueva = conectar_a(montaje.directorio.puerto());
  rondas(montaje.directorio, 1);
  CHECK(montaje.directorio.consultas() == 1);
  CHECK(la_cerraron(vieja));
  CHECK(sigue_abierta(nueva));
}

TEST_CASE("LlenoConSaludoNoCede") {
  Montaje montaje(chicas(opciones_de_prueba(), 2, 1, 10));
  const auto puerto = montaje.directorio.puerto();
  const auto huella = montaje.directorio.huella();
  {
    Bombeo<false> bombeo(montaje.directorio);
    prueba::ConsultaDePrueba saludada(puerto, huella);
    saludar(saludada);
    bombeo.parar();
    esperar_a_que_envejezcan();
    const auto nueva = conectar_a(puerto);
    rondas(montaje.directorio, 3);
    CHECK(montaje.directorio.consultas() == 1);
    CHECK(la_cerraron(nueva));
  }
}

TEST_CASE("ComunesLlenasSinSaludoCedenAUnaSinFicha") {
  Montaje montaje(chicas(opciones_de_prueba(), 3, 1, 10));
  const auto primera = conectar_a(montaje.directorio.puerto());
  rondas(montaje.directorio, 3);
  std::this_thread::sleep_for(milliseconds(60));
  const auto segunda = conectar_a(montaje.directorio.puerto());
  rondas(montaje.directorio, 3);
  REQUIRE(montaje.directorio.consultas() == 2);
  esperar_a_que_envejezcan();
  const auto tercera = conectar_a(montaje.directorio.puerto());
  rondas(montaje.directorio, 3);
  CHECK(montaje.directorio.consultas() == 2);
  CHECK(la_cerraron(primera));
  CHECK(sigue_abierta(segunda));
  CHECK(sigue_abierta(tercera));
}

TEST_CASE("SinFichaNoEchaAUnaReservada") {
  relay_falso::RelayFalsoDeComprobacion relay;
  Montaje montaje(chicas(opciones_con_relay_falso(relay), 3, 2, 10));
  const auto puerto = montaje.directorio.puerto();
  const auto huella = montaje.directorio.huella();
  const auto servidor = servidor_nuevo();
  relay.conocer(servidor.huella.bytes(), servidor.clave);
  Bombeo<false> bombeo(montaje.directorio);
  const auto anotado = anotar_en(puerto, huella, servidor, ficha_por_relay(relay, nombre_numero(0)));
  REQUIRE(anotado.estado == protocolo::EstadoDeAnotacion::pendiente);
  prueba::ConsultaDePrueba saludada(puerto, huella);
  saludar(saludada);
  const auto reservada_uno = conectar_a(puerto);
  const auto reservada_dos = conectar_a(puerto);
  bombeo.parar();
  rondas(montaje.directorio, 3);
  REQUIRE(montaje.directorio.consultas() == 3);
  esperar_a_que_envejezcan();
  const auto sin_ficha = conectar_desde(prueba::kLocal + 2, puerto);
  rondas(montaje.directorio, 3);
  CHECK(montaje.directorio.consultas() == 3);
  CHECK(la_cerraron(sin_ficha));
  CHECK(sigue_abierta(reservada_uno));
  CHECK(sigue_abierta(reservada_dos));
}

TEST_CASE("TopePorIpLlenoNoEchaANadie") {
  Montaje montaje(chicas(opciones_de_prueba(), 10, 2, 1));
  const auto vieja = conectar_a(montaje.directorio.puerto());
  rondas(montaje.directorio, 3);
  REQUIRE(montaje.directorio.consultas() == 1);
  esperar_a_que_envejezcan();
  const auto nueva = conectar_a(montaje.directorio.puerto());
  rondas(montaje.directorio, 3);
  CHECK(montaje.directorio.consultas() == 1);
  CHECK(la_cerraron(nueva));
  CHECK(sigue_abierta(vieja));
}

TEST_CASE("CederNoCuentaFalla") {
  auto opciones = chicas(opciones_de_prueba(), 2, 1, 10);
  opciones.proteccion.fallas_para_bloquear = 2;
  Montaje montaje(opciones);
  auto actual = conectar_a(montaje.directorio.puerto());
  rondas(montaje.directorio, 3);
  REQUIRE(montaje.directorio.consultas() == 1);
  for (int i = 0; i < 6; ++i) {
    esperar_a_que_envejezcan();
    auto siguiente = conectar_a(montaje.directorio.puerto());
    rondas(montaje.directorio, 2);
    CHECK(montaje.directorio.consultas() == 1);
    CHECK(la_cerraron(actual));
    actual = std::move(siguiente);
  }
  CHECK(sigue_abierta(actual));
  CHECK(montaje.registro.veces(EventoDirectorio::bloqueada) == 0);
  CHECK(montaje.registro.veces(EventoDirectorio::demasiado_rapido) == 0);
}

TEST_CASE("PrimeroCedeLaQueNoMandoNada") {
  Montaje montaje(chicas(opciones_de_prueba(), 3, 1, 10));
  const auto con_bytes = conectar_a(montaje.directorio.puerto());
  mandar_basura_de_tls(con_bytes);
  rondas(montaje.directorio, 3);
  std::this_thread::sleep_for(milliseconds(60));
  const auto sin_bytes = conectar_a(montaje.directorio.puerto());
  rondas(montaje.directorio, 3);
  REQUIRE(montaje.directorio.consultas() == 2);
  esperar_a_que_envejezcan();
  const auto nueva = conectar_a(montaje.directorio.puerto());
  rondas(montaje.directorio, 3);
  CHECK(montaje.directorio.consultas() == 2);
  CHECK(la_cerraron(sin_bytes));
  CHECK(sigue_abierta(con_bytes));
  CHECK(sigue_abierta(nueva));
}
