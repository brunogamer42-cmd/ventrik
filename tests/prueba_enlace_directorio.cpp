#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "common/cifrado/base32.h"
#include "caminos_de_prueba.h"
#include "common/protocol/caminos.h"
#include "common/red/red.h"
#include <doctest/doctest.h>

using namespace ventrik::protocolo;
using namespace caminos_de_prueba;

namespace {

EnlaceDeDirectorio directorio_de_prueba_ip() {
  EnlaceDeDirectorio enlace;
  enlace.camino = camino_ip("203.0.113.10:7702");
  enlace.huella = huella_de(21);
  return enlace;
}

Bytes cuerpo_del_enlace(std::uint8_t version, const Camino& camino, const ventrik::cifrado::Huella::Bytes& huella) {
  Bytes bytes{version};
  const Bytes camino_escrito = escrito(escribir_camino, camino);
  bytes.insert(bytes.end(), camino_escrito.begin(), camino_escrito.end());
  bytes.insert(bytes.end(), huella.begin(), huella.end());
  return bytes;
}

std::string texto_del_enlace(const std::string& clase, const Bytes& bytes) {
  return "ventrik://" + clase + "/" + ventrik::cifrado::a_base32(bytes, false);
}

std::string en_minusculas(std::string texto) {
  for (char& letra : texto) {
    if (letra >= 'A' && letra <= 'Z') {
      letra = static_cast<char>(letra - 'A' + 'a');
    }
  }
  return texto;
}

}

TEST_CASE("EnlaceDeDirectorioIdaYVuelta") {
  const EnlaceDeDirectorio enlace = directorio_de_prueba_ip();
  const std::string texto = armar_enlace(enlace);
  const Bytes cuerpo = cuerpo_del_enlace(kVersionDeEnlace, enlace.camino, enlace.huella);
  CHECK(texto == texto_del_enlace("directorio", cuerpo));
  CHECK(texto.rfind("ventrik://directorio/", 0) == 0);
  CHECK(texto.size() <= kMaximoLargoDeEnlace);
  for (const std::string& forma : {texto, en_minusculas(texto), texto + "/", " " + texto + " "}) {
    CAPTURE(forma);
    const auto leido = leer_enlace(forma, ReglasDeEnlace{});
    REQUIRE(leido);
    const auto* vuelta = std::get_if<EnlaceDeDirectorio>(&*leido);
    REQUIRE(vuelta);
    CHECK(vuelta->huella == enlace.huella);
    CHECK(vuelta->camino.direccion == enlace.camino.direccion);
    CHECK(armar_enlace(*vuelta) == texto);
  }
}

TEST_CASE("EnlaceDeDirectorioConNombreIdaYVuelta") {
  EnlaceDeDirectorio enlace;
  enlace.camino = camino_nombre("directorio.example.org", 7702);
  enlace.huella = huella_de(33);
  const std::string texto = armar_enlace(enlace);
  REQUIRE_FALSE(texto.empty());
  CHECK(texto.size() <= kMaximoLargoDeEnlace);
  const auto leido = leer_enlace(texto, ReglasDeEnlace{});
  REQUIRE(leido);
  REQUIRE(std::holds_alternative<EnlaceDeDirectorio>(*leido));
  const auto& vuelta = std::get<EnlaceDeDirectorio>(*leido);
  CHECK(vuelta.camino.nombre == "directorio.example.org");
  CHECK(vuelta.camino.direccion.puerto == 7702);
  CHECK(vuelta.huella == enlace.huella);
  CHECK(armar_enlace(vuelta) == texto);
  EnlaceDeDirectorio enorme;
  enorme.camino = camino_nombre(std::string(300, 'a') + ".example.org", 7702);
  CHECK(armar_enlace(enorme).empty());
}

TEST_CASE("EnlaceDeDirectorioConBasuraNoPasa") {
  const EnlaceDeDirectorio enlace = directorio_de_prueba_ip();
  const Bytes cuerpo = cuerpo_del_enlace(kVersionDeEnlace, enlace.camino, enlace.huella);
  REQUIRE(leer_enlace(texto_del_enlace("directorio", cuerpo), ReglasDeEnlace{}));
  Bytes de_mas = cuerpo;
  de_mas.push_back(0);
  CHECK_FALSE(leer_enlace(texto_del_enlace("directorio", de_mas), ReglasDeEnlace{}));
  for (std::size_t corte = 0; corte < cuerpo.size(); ++corte) {
    CAPTURE(corte);
    CHECK_FALSE(leer_enlace(texto_del_enlace("directorio", Bytes(cuerpo.begin(), cuerpo.begin() + corte)),
                            ReglasDeEnlace{}));
  }
  const std::string texto = armar_enlace(enlace);
  CHECK_FALSE(leer_enlace("ventrik://directorio/", ReglasDeEnlace{}));
  CHECK_FALSE(leer_enlace(texto + "!", ReglasDeEnlace{}));
  CHECK_FALSE(leer_enlace(texto + "A", ReglasDeEnlace{}));
  CHECK_FALSE(leer_enlace(texto.substr(0, texto.size() - 1), ReglasDeEnlace{}));
  std::string con_otra_letra = texto;
  con_otra_letra[con_otra_letra.size() - 3] = '1';
  CHECK_FALSE(leer_enlace(con_otra_letra, ReglasDeEnlace{}));
  CHECK_FALSE(leer_enlace("ventrik://directorio", ReglasDeEnlace{}));
  CHECK_FALSE(leer_enlace("ventrik://directorioX/" + texto.substr(21), ReglasDeEnlace{}));
  EnlaceDeDirectorio puerto_bajo = enlace;
  puerto_bajo.camino = camino_ip("203.0.113.10:80");
  CHECK_FALSE(leer_enlace(armar_enlace(puerto_bajo), ReglasDeEnlace{}));
}

TEST_CASE("EnlaceDeRelayNoSeLeeComoDirectorio") {
  EnlaceDeRelay relay;
  relay.camino = camino_ip("203.0.113.10:7703");
  relay.huella = huella_de(21);
  const std::string texto_relay = armar_enlace(relay);
  CHECK(texto_relay.rfind("ventrik://relay/", 0) == 0);
  const auto leido = leer_enlace(texto_relay, ReglasDeEnlace{});
  REQUIRE(leido);
  CHECK(std::holds_alternative<EnlaceDeRelay>(*leido));
  CHECK_FALSE(std::holds_alternative<EnlaceDeDirectorio>(*leido));
  const EnlaceDeDirectorio directorio = directorio_de_prueba_ip();
  const std::string texto_directorio = armar_enlace(directorio);
  CHECK(texto_directorio != armar_enlace(EnlaceDeRelay{directorio.camino, directorio.huella}));
  const auto otro = leer_enlace(texto_directorio, ReglasDeEnlace{});
  REQUIRE(otro);
  CHECK(std::holds_alternative<EnlaceDeDirectorio>(*otro));
  CHECK_FALSE(std::holds_alternative<EnlaceDeRelay>(*otro));
}

TEST_CASE("EnlaceDeDirectorioEnLoopbackNoPasa") {
  for (const char* direccion : {"127.0.0.1:7702", "127.5.5.5:7702", "[::1]:7702"}) {
    CAPTURE(direccion);
    EnlaceDeDirectorio enlace;
    enlace.camino = camino_ip(direccion);
    enlace.huella = huella_de(21);
    const std::string texto = texto_del_enlace("directorio", cuerpo_del_enlace(kVersionDeEnlace, enlace.camino, enlace.huella));
    CHECK_FALSE(leer_enlace(texto, ReglasDeEnlace{}));
  }
}

TEST_CASE("EnlaceDeDirectorioDeRedNoPermitidaNoPasa") {
  for (const char* direccion : {"192.168.1.5:7702", "10.0.0.5:7702", "172.16.0.9:7702", "100.64.0.1:7702",
                                "169.254.1.1:7702", "[fe80::1]:7702"}) {
    CAPTURE(direccion);
    EnlaceDeDirectorio enlace;
    enlace.camino = camino_ip(direccion);
    enlace.huella = huella_de(21);
    const std::string texto = texto_del_enlace("directorio", cuerpo_del_enlace(kVersionDeEnlace, enlace.camino, enlace.huella));
    CHECK_FALSE(leer_enlace(texto, ReglasDeEnlace{}));
  }
  EnlaceDeDirectorio casera;
  casera.camino = camino_ip("192.168.1.5:7702");
  casera.huella = huella_de(21);
  const std::string texto = texto_del_enlace("directorio", cuerpo_del_enlace(kVersionDeEnlace, casera.camino, casera.huella));
  ReglasDeEnlace casa;
  casa.redes = {ventrik::red::Subred{ip("192.168.1.0:1"), 24}};
  const auto leido = leer_enlace(texto, casa);
  REQUIRE(leido);
  CHECK(std::holds_alternative<EnlaceDeDirectorio>(*leido));
}

TEST_CASE("EnlaceDeDirectorioConVersion2NoPasa") {
  const EnlaceDeDirectorio enlace = directorio_de_prueba_ip();
  for (const std::uint8_t version : {std::uint8_t{0}, std::uint8_t{2}, std::uint8_t{255}}) {
    CAPTURE(static_cast<int>(version));
    const std::string texto = texto_del_enlace("directorio", cuerpo_del_enlace(version, enlace.camino, enlace.huella));
    CHECK_FALSE(leer_enlace(texto, ReglasDeEnlace{}));
  }
  const std::string bueno = texto_del_enlace("directorio", cuerpo_del_enlace(kVersionDeEnlace, enlace.camino, enlace.huella));
  CHECK(leer_enlace(bueno, ReglasDeEnlace{}));
}
