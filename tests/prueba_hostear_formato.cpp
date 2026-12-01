#include <array>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <optional>
#include <string>
#include <vector>

#include <gsl/gsl>

#include "common/cifrado/secreto.h"
#include "common/niveles.h"
#include "common/protocol/caminos.h"
#include "common/protocol/hostear.h"
#include "caminos_de_prueba.h"
#include <doctest/doctest.h>

using namespace ventrik::protocolo;

TEST_CASE("El servidor nuevo trae la configuración de red de fábrica y ninguna invitación") {
  CHECK(kMaximoEntradaPorCano == 16384);
  const ServidorNuevo nuevo;
  CHECK_FALSE(nuevo.invitacion);
  CHECK(nuevo.red.puerto == ventrik::red::kPuertoPredeterminado);
  CHECK(nuevo.red.aparecer_en_red_local);
  CHECK_FALSE(nuevo.red.solo_con_invitacion);
  const PrimeraInvitacion primera;
  CHECK(primera.secreto == SecretoInvitacion{});
  CHECK(primera.codigo == CodigoCorto{});
  CHECK(primera.opciones.vence == 5);
}

namespace {
using Bytes = std::vector<std::uint8_t>;

ServidorNuevo nuevo_de_prueba() {
  ServidorNuevo nuevo;
  nuevo.nombre = "Casa";
  ventrik::elegir_nivel(nuevo.seguridad, ventrik::Nivel::basico);
  nuevo.dueno.fill(7);
  nuevo.dueno[0] = 0x04;
  nuevo.nombre_dueno = "Ana";
  return nuevo;
}

Bytes en_bytes(const ventrik::cifrado::Secreto& secreto) { return Bytes(secreto.bytes().begin(), secreto.bytes().end()); }

Bytes final_de(const Bytes& bytes, std::size_t largo) {
  REQUIRE(bytes.size() >= largo);
  return Bytes(bytes.end() - static_cast<std::ptrdiff_t>(largo), bytes.end());
}

PrimeraInvitacion primera_de_prueba() {
  PrimeraInvitacion primera;
  for (std::size_t i = 0; i < primera.secreto.size(); ++i) {
    primera.secreto[i] = static_cast<std::uint8_t>(i + 1);
  }
  primera.codigo = {'A', 'B', 'C', 'D', '2', '3', '4', '5'};
  primera.opciones = {4, 2, true, false, false};
  return primera;
}
}

TEST_CASE("El servidor nuevo de la versión 4 lleva la configuración de red y la primera invitación") {
  auto nuevo = nuevo_de_prueba();
  const Bytes sin_invitacion = en_bytes(armar_servidor_nuevo(nuevo));
  REQUIRE_FALSE(sin_invitacion.empty());
  CHECK(sin_invitacion[0] == 4);
  Bytes cola = caminos_de_prueba::escrito(escribir_config_de_red, ConfigDeRed{});
  cola.push_back(0);
  CHECK(final_de(sin_invitacion, cola.size()) == cola);
  const auto leido = leer_servidor_nuevo(sin_invitacion);
  REQUIRE(leido);
  CHECK_FALSE(leido->invitacion);
  CHECK(leido->red.puerto == ventrik::red::kPuertoPredeterminado);
  CHECK(leido->nombre == "Casa");
  CHECK(leido->nombre_dueno == "Ana");

  nuevo.red.puerto = 7800;
  nuevo.red.upnp = true;
  nuevo.red.solo_con_invitacion = true;
  nuevo.red.relays = {caminos_de_prueba::relay_de_prueba()};
  nuevo.invitacion = primera_de_prueba();
  nuevo.carpeta_archivos = "D:\\Archivos";
  const Bytes todo = en_bytes(armar_servidor_nuevo(nuevo));
  REQUIRE_FALSE(todo.empty());
  Bytes cola_todo = caminos_de_prueba::escrito(escribir_config_de_red, nuevo.red);
  cola_todo.push_back(1);
  for (std::uint8_t i = 1; i <= 16; ++i) {
    cola_todo.push_back(i);
  }
  cola_todo.insert(cola_todo.end(), {'A', 'B', 'C', 'D', '2', '3', '4', '5', 4, 2, 1, 0, 0});
  CHECK(final_de(todo, cola_todo.size()) == cola_todo);
  const auto leido_todo = leer_servidor_nuevo(todo);
  REQUIRE(leido_todo);
  CHECK(leido_todo->carpeta_archivos == "D:\\Archivos");
  CHECK(leido_todo->red.puerto == 7800);
  CHECK(leido_todo->red.upnp);
  CHECK(leido_todo->red.solo_con_invitacion);
  REQUIRE(leido_todo->red.relays.size() == 1);
  CHECK(leido_todo->red.relays[0].huella == caminos_de_prueba::relay_de_prueba().huella);
  REQUIRE(leido_todo->invitacion);
  CHECK(leido_todo->invitacion->secreto == primera_de_prueba().secreto);
  CHECK(leido_todo->invitacion->codigo == primera_de_prueba().codigo);
  CHECK(leido_todo->invitacion->opciones.vence == 4);
  CHECK(leido_todo->invitacion->opciones.usos == 2);
  CHECK(leido_todo->invitacion->opciones.sin_contrasena);
  CHECK_FALSE(leido_todo->invitacion->opciones.un_solo_uso);

  for (std::size_t largo = 0; largo < todo.size(); ++largo) {
    CHECK_FALSE(leer_servidor_nuevo(gsl::span<const std::uint8_t>(todo).first(largo)));
  }
  Bytes de_mas = todo;
  de_mas.push_back(0);
  CHECK_FALSE(leer_servidor_nuevo(de_mas));
  for (const std::uint8_t version : std::initializer_list<std::uint8_t>{0, 1, 2, 3, 5, 255}) {
    Bytes otra = todo;
    otra[0] = version;
    CHECK_FALSE(leer_servidor_nuevo(otra));
  }
  const std::size_t letras = todo.size() - 5 - 8;
  for (const auto& [lugar, valor] :
       {std::make_pair(letras, 0x31), std::make_pair(letras + 7, 0x61), std::make_pair(todo.size() - 5, 7),
        std::make_pair(todo.size() - 4, 7), std::make_pair(todo.size() - 3, 2), std::make_pair(todo.size() - 1, 2),
        std::make_pair(letras - 16 - 1, 2), std::make_pair(todo.size() - cola_todo.size() + 1, 0x00),
        std::make_pair(todo.size() - cola_todo.size() + 2, 0x41)}) {
    Bytes rota = todo;
    rota[lugar] = static_cast<std::uint8_t>(valor);
    CHECK_FALSE(leer_servidor_nuevo(rota));
  }
  Bytes sin_bandera = sin_invitacion;
  sin_bandera.back() = 1;
  CHECK_FALSE(leer_servidor_nuevo(sin_bandera));

  const auto no_arma = [](auto rompe) {
    auto roto = nuevo_de_prueba();
    roto.invitacion = primera_de_prueba();
    rompe(roto);
    return armar_servidor_nuevo(roto).size() == 0;
  };
  CHECK(no_arma([](ServidorNuevo& roto) { roto.invitacion->codigo[0] = 'a'; }));
  CHECK(no_arma([](ServidorNuevo& roto) { roto.invitacion->codigo[7] = '9'; }));
  CHECK(no_arma([](ServidorNuevo& roto) { roto.invitacion->opciones.vence = 7; }));
  CHECK(no_arma([](ServidorNuevo& roto) { roto.invitacion->opciones.usos = 7; }));
  CHECK(no_arma([](ServidorNuevo& roto) { roto.red.puerto = 80; }));
  CHECK(no_arma([](ServidorNuevo& roto) { roto.red.relays.assign(kMaximoRelays + 1, caminos_de_prueba::relay_de_prueba()); }));
}

TEST_CASE("El servidor nuevo más grande que se puede armar entra en el tope del caño") {
  auto nuevo = nuevo_de_prueba();
  std::string nombre_largo;
  for (int i = 0; i < 32; ++i) {
    nombre_largo += "\xC3\xB1";
  }
  nuevo.nombre = nombre_largo;
  nuevo.nombre_dueno = nombre_largo;
  nuevo.contrasena = ventrik::cifrado::secreto_de(std::string(kMaximoBytesContrasena, 'c'));
  nuevo.arranque = ventrik::cifrado::secreto_de(std::string(kMaximoContrasenaDeArranque, 'a'));
  nuevo.carpeta_archivos = "D:\\" + std::string(kMaximoLetrasCarpetaDeArchivos - 3, 'x');
  nuevo.red.placa = std::string(kMaximoBytesPlaca, 'p');
  const std::string host = std::string(63, 'a') + "." + std::string(63, 'b') + "." + std::string(63, 'c') + "." +
                           std::string(61, 'd');
  REQUIRE(host.size() == kMaximoBytesNombreDeHost);
  RelayConocido relay;
  relay.nombre = nombre_largo;
  relay.camino = caminos_de_prueba::camino_nombre(host, 7703);
  relay.huella = caminos_de_prueba::huella_de(1);
  for (std::size_t i = 0; i < kMaximoRelays; ++i) {
    relay.huella = caminos_de_prueba::huella_de(static_cast<std::uint8_t>(i * 10));
    nuevo.red.relays.push_back(relay);
  }
  std::string euros;
  for (int i = 0; i < 140; ++i) {
    euros += "\xE2\x82\xAC";
  }
  nuevo.lista.aparecer = true;
  nuevo.lista.descripcion = euros;
  for (int i = 0; i < 300; ++i) {
    nuevo.lista.reglas += "\xE2\x82\xAC";
  }
  for (int i = 0; i < 3; ++i) {
    nuevo.lista.etiquetas.push_back(euros.substr(0, 16 * 3));
  }
  nuevo.lista.pais = "AR";
  nuevo.lista.ciudad = nombre_largo;
  for (std::size_t i = 0; i < kMaximoDirectoriosAgregados; ++i) {
    relay.huella = caminos_de_prueba::huella_de(static_cast<std::uint8_t>(i * 10 + 5));
    nuevo.lista.directorios.push_back(relay);
  }
  REQUIRE(es_config_de_lista_valida(nuevo.lista));
  nuevo.invitacion = primera_de_prueba();
  const auto armado = armar_servidor_nuevo(nuevo);
  REQUIRE(armado.size() > 0);
  CHECK(armado.size() <= kMaximoEntradaPorCano);
  const auto leido = leer_servidor_nuevo(armado.bytes());
  REQUIRE(leido);
  CHECK(leido->red.relays.size() == kMaximoRelays);
  CHECK(leido->lista.directorios.size() == kMaximoDirectoriosAgregados);
  CHECK(leido->carpeta_archivos == nuevo.carpeta_archivos);
  REQUIRE(leido->invitacion);
}
