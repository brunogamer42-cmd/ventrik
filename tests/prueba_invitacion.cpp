#include <set>
#include <string>
#include <variant>
#include <vector>

#include "client/invitacion.h"
#include "common/protocol/caminos.h"
#include "common/red/red.h"
#include <doctest/doctest.h>

using ventrik::cliente::enlace_para_compartir;
using ventrik::cliente::leer_invitacion;
using ventrik::cliente::LecturaDeInvitacion;
using ventrik::cliente::primera_invitacion;
using namespace ventrik::protocolo;

namespace {

ventrik::red::Direccion dir(const char* texto) {
  const auto direccion = ventrik::red::leer_direccion(texto);
  REQUIRE(direccion);
  return *direccion;
}

ventrik::cifrado::Huella::Bytes huella_de_prueba() {
  ventrik::cifrado::Huella::Bytes huella{};
  huella.fill(0x5A);
  return huella;
}

SecretoInvitacion secreto_de_prueba() {
  SecretoInvitacion secreto{};
  secreto.fill(0x33);
  return secreto;
}

std::string enlace_a(const char* direccion) {
  EnlaceDeInvitacion enlace;
  enlace.secreto = secreto_de_prueba();
  enlace.huella = huella_de_prueba();
  const auto donde = dir(direccion);
  enlace.caminos.directos.push_back(
      Camino{donde.familia == ventrik::red::Familia::ipv4 ? TipoDeCamino::ipv4 : TipoDeCamino::ipv6, donde, {}});
  const auto texto = armar_enlace(enlace);
  REQUIRE_FALSE(texto.empty());
  return texto;
}

ReglasDeEnlace reglas_con(const char* red, std::uint8_t prefijo) { return ReglasDeEnlace{{{dir(red), prefijo}}, false}; }

}

TEST_CASE("Leer invitación: un enlace completo da dirección, huella y el secreto para mandar") {
  const auto leida = leer_invitacion("  " + enlace_a("200.1.2.3:7700") + "\r\n", ReglasDeEnlace{});
  REQUIRE(leida.lectura == LecturaDeInvitacion::enlace);
  REQUIRE(leida.direcciones.size() == 1);
  CHECK(leida.direcciones[0] == dir("200.1.2.3:7700"));
  CHECK(leida.huella == huella_de_prueba());
  REQUIRE(static_cast<bool>(leida.uso));
  CHECK(leida.uso->clase == ClaseDeInvitacion::enlace);
  CHECK(leida.uso->secreto == secreto_de_prueba());
}

TEST_CASE("Leer invitación: enlaces a esta PC, a 0.0.0.0, al puerto 25 o a una IP privada de otra red no sirven") {
  CHECK(leer_invitacion(enlace_a("127.0.0.1:7700"), ReglasDeEnlace{}).lectura == LecturaDeInvitacion::ilegible);
  CHECK(leer_invitacion(enlace_a("127.0.0.1:7700"), ReglasDeEnlace{{}, true}).lectura == LecturaDeInvitacion::enlace);
  CHECK(leer_invitacion(enlace_a("0.0.0.0:7700"), ReglasDeEnlace{{}, true}).lectura == LecturaDeInvitacion::ilegible);
  CHECK(leer_invitacion(enlace_a("200.1.2.3:25"), ReglasDeEnlace{}).lectura == LecturaDeInvitacion::ilegible);
  CHECK(leer_invitacion(enlace_a("192.168.50.10:7700"), reglas_con("10.0.0.0:1", 8)).lectura ==
        LecturaDeInvitacion::ilegible);
  const auto misma_red = leer_invitacion(enlace_a("192.168.50.10:7700"), reglas_con("192.168.50.0:1", 24));
  CHECK(misma_red.lectura == LecturaDeInvitacion::enlace);
  const auto leida = leer_invitacion(enlace_a("127.0.0.1:7700"), ReglasDeEnlace{});
  CHECK(leida.direcciones.empty());
  CHECK_FALSE(leida.huella);
  CHECK(!leida.uso);
}

TEST_CASE("Leer invitación: un enlace roto, uno de relay o basura no se leen, y vacío es vacío") {
  const auto bueno = enlace_a("200.1.2.3:7700");
  CHECK(leer_invitacion(bueno.substr(0, bueno.size() - 5), ReglasDeEnlace{}).lectura == LecturaDeInvitacion::ilegible);
  CHECK(leer_invitacion("ventrik://invitar/!!!!", ReglasDeEnlace{}).lectura == LecturaDeInvitacion::ilegible);
  CHECK(leer_invitacion("ventrik://invitar/", ReglasDeEnlace{}).lectura == LecturaDeInvitacion::ilegible);
  CHECK(leer_invitacion("hola", ReglasDeEnlace{}).lectura == LecturaDeInvitacion::ilegible);
  EnlaceDeRelay relay;
  relay.camino = Camino{TipoDeCamino::ipv4, dir("200.1.2.3:7700"), {}};
  relay.huella = huella_de_prueba();
  CHECK(leer_invitacion(armar_enlace(relay), ReglasDeEnlace{}).lectura == LecturaDeInvitacion::ilegible);
  CHECK(leer_invitacion("", ReglasDeEnlace{}).lectura == LecturaDeInvitacion::vacia);
  CHECK(leer_invitacion(" \t\r\n", ReglasDeEnlace{}).lectura == LecturaDeInvitacion::vacia);
  CHECK(leer_invitacion(std::string(5000, 'A'), ReglasDeEnlace{}).lectura == LecturaDeInvitacion::ilegible);
}

TEST_CASE("Leer invitación: el código corto se lee con o sin ventrik://, con guion o sin él") {
  const CodigoCorto esperado{'K', '7', 'Q', '2', 'X', 'P', 'L', 'M'};
  for (const char* texto : {"K7Q2-XPLM", "k7q2xplm", "ventrik://K7Q2-XPLM", " K7Q2-XPLM "}) {
    const auto leida = leer_invitacion(texto, ReglasDeEnlace{});
    REQUIRE(leida.lectura == LecturaDeInvitacion::codigo);
    REQUIRE(static_cast<bool>(leida.uso));
    CHECK(leida.uso->clase == ClaseDeInvitacion::codigo_corto);
    CHECK(leida.uso->codigo == esperado);
    CHECK(leida.direcciones.empty());
    CHECK_FALSE(leida.huella);
  }
  CHECK(leer_invitacion("K7Q2-9XPL", ReglasDeEnlace{}).lectura == LecturaDeInvitacion::ilegible);
}

TEST_CASE("Primera invitación: secreto y código al azar, distintos cada vez, y opciones inválidas no dan nada") {
  OpcionesDeInvitacion opciones;
  opciones.un_solo_uso = true;
  opciones.usos = 1;
  std::set<std::string> codigos;
  std::set<SecretoInvitacion> secretos;
  for (int vez = 0; vez < 20; ++vez) {
    const auto primera = primera_invitacion(opciones);
    REQUIRE(primera);
    CHECK(primera->opciones.un_solo_uso);
    CHECK(primera->opciones.usos == 1);
    const auto texto = codigo_a_texto(primera->codigo);
    REQUIRE(texto.size() == 9);
    CHECK(leer_codigo_corto(texto) == std::optional<CodigoCorto>(primera->codigo));
    codigos.insert(texto);
    secretos.insert(primera->secreto);
  }
  CHECK(codigos.size() == 20);
  CHECK(secretos.size() == 20);
  OpcionesDeInvitacion mala;
  mala.vence = 200;
  CHECK_FALSE(primera_invitacion(mala));
}

TEST_CASE("Enlace para compartir: usa los caminos del servidor y, si no hay, los de la PC, sin repetir") {
  Caminos del_servidor;
  del_servidor.directos.push_back(Camino{TipoDeCamino::ipv4, dir("200.1.2.3:7700"), {}});
  const auto con_caminos =
      enlace_para_compartir(secreto_de_prueba(), huella_de_prueba(), del_servidor, {dir("192.168.1.5:7700")});
  const auto leida = leer_invitacion(con_caminos, ReglasDeEnlace{});
  REQUIRE(leida.lectura == LecturaDeInvitacion::enlace);
  CHECK(leida.direcciones == std::vector<ventrik::red::Direccion>{dir("200.1.2.3:7700")});
  const auto sin_caminos = enlace_para_compartir(secreto_de_prueba(), huella_de_prueba(), Caminos{},
                                                 {dir("192.168.1.5:7700"), dir("192.168.1.5:7700"),
                                                  dir("192.168.1.6:7700"), dir("192.168.1.7:7700"),
                                                  dir("192.168.1.8:7700"), dir("192.168.1.9:7700")});
  const auto local = leer_invitacion(sin_caminos, reglas_con("192.168.1.0:1", 24));
  REQUIRE(local.lectura == LecturaDeInvitacion::enlace);
  CHECK(local.direcciones.size() == kMaximoCaminosDirectos);
  CHECK(local.direcciones[0] == dir("192.168.1.5:7700"));
  CHECK(local.direcciones[1] == dir("192.168.1.6:7700"));
  CHECK(local.huella == huella_de_prueba());
  REQUIRE(static_cast<bool>(local.uso));
  CHECK(local.uso->secreto == secreto_de_prueba());
  CHECK(enlace_para_compartir(secreto_de_prueba(), huella_de_prueba(), Caminos{}, {}).empty());
}

TEST_CASE("Enlace para compartir: con el relay y sin caminos directos (Ocultar mi IP) no lleva ninguna IP directa") {
  Caminos solo_relay;
  RelayConocido relay;
  relay.nombre = "relay.ejemplo.org";
  relay.camino = Camino{TipoDeCamino::ipv4, dir("200.9.9.9:7710"), {}};
  relay.huella.fill(0x22);
  solo_relay.relay = relay;
  const auto texto = enlace_para_compartir(secreto_de_prueba(), huella_de_prueba(), solo_relay,
                                           {dir("192.168.1.5:7700"), dir("200.1.2.3:7700")});
  REQUIRE_FALSE(texto.empty());
  const auto enlace = leer_enlace(texto, reglas_con("192.168.1.0:1", 24));
  REQUIRE(enlace.has_value());
  const auto* invitacion = std::get_if<EnlaceDeInvitacion>(&*enlace);
  REQUIRE(invitacion != nullptr);
  CHECK(invitacion->caminos.directos.empty());
  REQUIRE(invitacion->caminos.relay.has_value());
  CHECK(invitacion->caminos.relay->camino.direccion == dir("200.9.9.9:7710"));
  const auto leida = leer_invitacion(texto, reglas_con("192.168.1.0:1", 24));
  CHECK(leida.lectura == LecturaDeInvitacion::enlace);
  CHECK(leida.direcciones.empty());
  CHECK(leida.huella == huella_de_prueba());
}

TEST_CASE("Direcciones para invitar: solo las IP marcadas para invitar, con el puerto del servidor y sin repetir") {
  using ventrik::red::IpDePlaca;
  using ventrik::red::Placa;
  Placa comun;
  comun.ips = {IpDePlaca{{dir("192.168.1.5:1"), 24}, true}, IpDePlaca{{dir("169.254.3.4:1"), 16}, false}};
  Placa zerotier;
  zerotier.tipo = ventrik::red::TipoDePlaca::zerotier;
  zerotier.ips = {IpDePlaca{{dir("10.147.17.9:1"), 24}, true}, IpDePlaca{{dir("192.168.1.5:9"), 24}, true}};
  const auto direcciones = ventrik::cliente::direcciones_para_invitar({comun, zerotier}, 7712);
  CHECK(direcciones == std::vector<ventrik::red::Direccion>{dir("192.168.1.5:7712"), dir("10.147.17.9:7712")});
  CHECK(ventrik::cliente::direcciones_para_invitar({}, 7712).empty());
  CHECK(ventrik::cliente::direcciones_para_invitar({Placa{}}, 7712).empty());
}

TEST_CASE("Caminos de la primera invitacion: Ocultar mi IP deja solo el relay y sin relay van las IP de la PC") {
  RelayConocido relay;
  relay.nombre = "relay.ejemplo.org";
  relay.camino = Camino{TipoDeCamino::ipv4, dir("200.9.9.9:7710"), {}};
  relay.huella.fill(0x22);
  ConfigDeRed config;
  config.usar_relay = true;
  config.ocultar_ip = true;
  config.relays = {relay};
  const std::vector<ventrik::red::Direccion> directas{dir("192.168.1.5:7700"), dir("192.168.1.5:7700"),
                                                      dir("192.168.1.6:7700"), dir("192.168.1.7:7700"),
                                                      dir("192.168.1.8:7700"), dir("192.168.1.9:7700")};
  const auto oculto = ventrik::cliente::caminos_de_primera(config, directas);
  CHECK(oculto.directos.empty());
  REQUIRE(oculto.relay.has_value());
  CHECK(oculto.relay->nombre == relay.nombre);
  CHECK(oculto.relay->camino.direccion == dir("200.9.9.9:7710"));
  const auto texto = enlace_para_compartir(secreto_de_prueba(), huella_de_prueba(), oculto, directas);
  REQUIRE_FALSE(texto.empty());
  CHECK(leer_invitacion(texto, reglas_con("192.168.1.0:1", 24)).direcciones.empty());

  config.ocultar_ip = false;
  const auto a_la_vista = ventrik::cliente::caminos_de_primera(config, directas);
  REQUIRE(a_la_vista.directos.size() == kMaximoCaminosDirectos);
  CHECK(a_la_vista.directos[0].tipo == TipoDeCamino::ipv4);
  CHECK(a_la_vista.directos[0].direccion == dir("192.168.1.5:7700"));
  CHECK(a_la_vista.directos[1].direccion == dir("192.168.1.6:7700"));
  CHECK(a_la_vista.relay.has_value());

  config.usar_relay = false;
  CHECK_FALSE(ventrik::cliente::caminos_de_primera(config, directas).relay.has_value());
  config.usar_relay = true;
  config.relays.clear();
  CHECK_FALSE(ventrik::cliente::caminos_de_primera(config, directas).relay.has_value());
  CHECK(ventrik::cliente::caminos_de_primera(config, {}).directos.empty());
}
