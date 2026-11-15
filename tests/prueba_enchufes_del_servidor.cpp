#include <array>
#include <cstdint>
#include <optional>
#include <type_traits>
#include <vector>

#include "server/prueba_de_puerto.h"
#include "server/puente_relay.h"
#include "server/red_local.h"
#include "server/servidor.h"
#include <doctest/doctest.h>

using namespace ventrik::servidor;

TEST_CASE("El anuncio en la red local apagado no abre nada ni tiene socket") {
  AnuncioEnRedLocal anuncio;
  CHECK(anuncio.socket() == nullptr);
  ventrik::protocolo::ConfigDeRed apagado;
  CHECK(apagado.aparecer_en_red_local);
  apagado.aparecer_en_red_local = false;
  CHECK_FALSE(anuncio.abrir(apagado));
  CHECK(anuncio.socket() == nullptr);
  DatosParaRedLocal datos;
  CHECK(datos.huella == ventrik::cifrado::Huella::Bytes{});
  CHECK((datos.puerto == 0 && datos.personas == 0 && datos.tope == 0));
  CHECK_FALSE((datos.con_contrasena || datos.solo_con_invitacion));
  CHECK(datos.nombre.empty());
  datos.nombre = "Casa";
  anuncio.atender(datos, Instante{});
  anuncio.cerrar();
  CHECK(anuncio.socket() == nullptr);
}

TEST_CASE("La prueba de puerto de fábrica no contesta nada por TCP ni por UDP") {
  PruebaDePuerto prueba_de_puerto;
  ventrik::protocolo::NumeroDePrueba numero{};
  numero.fill(3);
  prueba_de_puerto.esperar(numero, {ventrik::red::Direccion{}}, Instante{});
  ventrik::protocolo::SaludoBinario saludo;
  saludo.clase = ventrik::protocolo::ClaseDeSaludo::prueba;
  static_assert(std::is_same_v<decltype(prueba_de_puerto.atender_tcp(saludo, ventrik::red::Direccion{}, Instante{})),
                               std::optional<std::array<std::uint8_t, ventrik::protocolo::kBytesSaludoBinario>>>);
  CHECK_FALSE(prueba_de_puerto.atender_tcp(saludo, ventrik::red::Direccion{}, Instante{}));
  ventrik::protocolo::ControlUdp control;
  control.tipo = ventrik::protocolo::TipoDeControlUdp::prueba;
  CHECK_FALSE(prueba_de_puerto.atender_udp(control, ventrik::red::Direccion{}, Instante{}));
  prueba_de_puerto.revisar(Instante{});
}

TEST_CASE("El puente con el relay de fábrica no inicia, no tiene sockets y queda apagado") {
  PuenteRelay puente;
  auto identidad = ventrik::cifrado::IdentidadServidor::crear_nueva();
  REQUIRE(identidad);
  CHECK_FALSE(puente.iniciar(ventrik::protocolo::ConfigDeRed{}, *identidad, {}, Instante{}));
  CHECK(puente.para_leer().empty());
  CHECK(puente.para_escribir().empty());
  puente.atender(Instante{}, {});
  CHECK(puente.tomar_nuevas().empty());
  ventrik::protocolo::ControlUdp control;
  control.tipo = ventrik::protocolo::TipoDeControlUdp::ida_y_vuelta;
  puente.atender_control(control, ventrik::red::Direccion{}, Instante{});
  CHECK_FALSE(puente.anotado_en());
  CHECK(puente.estado() == ventrik::protocolo::EstadoRelay::apagado);
  puente.cerrar();
  CHECK(puente.para_leer().empty());
}

static_assert(std::is_same_v<decltype(&Servidor::clave_de_invitaciones), void (Servidor::*)(ventrik::cifrado::Secreto)>);
static_assert(std::is_same_v<decltype(&Servidor::clave_de_archivos), void (Servidor::*)(ventrik::cifrado::Secreto)>);

TEST_CASE("El servidor recibe la clave de las invitaciones igual que la de los archivos") {
  CHECK(std::is_member_function_pointer_v<decltype(&Servidor::clave_de_invitaciones)>);
}
