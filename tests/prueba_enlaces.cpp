#include <array>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include <gsl/gsl>

#include "common/cifrado/base32.h"
#include "caminos_de_prueba.h"
#include "common/protocol/caminos.h"
#include "common/red/red.h"
#include <doctest/doctest.h>

using namespace ventrik::protocolo;
using namespace caminos_de_prueba;

namespace {

Bytes concatenar(std::initializer_list<Bytes> partes) {
  Bytes todo;
  for (const Bytes& parte : partes) {
    todo.insert(todo.end(), parte.begin(), parte.end());
  }
  return todo;
}

Bytes de_array(gsl::span<const std::uint8_t> bytes) {
  return Bytes(bytes.begin(), bytes.end());
}

std::string en_minusculas(std::string texto) {
  for (char& letra : texto) {
    if (letra >= 'A' && letra <= 'Z') {
      letra = static_cast<char>(letra - 'A' + 'a');
    }
  }
  return texto;
}

std::string en_mayusculas(std::string texto) {
  for (char& letra : texto) {
    if (letra >= 'a' && letra <= 'z') {
      letra = static_cast<char>(letra - 'a' + 'A');
    }
  }
  return texto;
}

EnlaceDeInvitacion invitacion_de_prueba() {
  EnlaceDeInvitacion invitacion;
  for (std::size_t i = 0; i < invitacion.secreto.size(); ++i) {
    invitacion.secreto[i] = static_cast<std::uint8_t>(0xA0 + i);
  }
  invitacion.huella = huella_de(1);
  invitacion.caminos.directos = {camino_ip("190.2.3.4:7700"), camino_ip("[2001:db8::1]:7700"),
                                 camino_nombre("ventrik.example.com", 7700)};
  invitacion.caminos.relay = relay_de_prueba();
  return invitacion;
}

EnlaceDeRelay relay_v6_de_prueba() {
  EnlaceDeRelay relay;
  relay.camino = camino_ip("[2001:db8::7]:7703");
  relay.huella = huella_de(50);
  return relay;
}

const CodigoCorto kCodigo = {'A', 'B', 'C', 'D', '2', '3', '4', '7'};

const char kAlfabeto[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ234567";

}  // namespace

TEST_CASE("El código corto se escribe XXXX-XXXX y se lee con minúsculas, guion y espacios") {
  CHECK(codigo_a_texto(kCodigo) == "ABCD-2347");
  for (const char* bueno : {"ABCD-2347", "abcd-2347", "ABCD2347", "abcd2347", "AbCd2347", "  ABCD-2347  ",
                            "\tabcd2347\r\n", " abcd-2347"}) {
    CAPTURE(bueno);
    const auto codigo = leer_codigo_corto(bueno);
    REQUIRE(codigo);
    CHECK(*codigo == kCodigo);
  }
  const auto todas = leer_codigo_corto("QRST-UVWX");
  REQUIRE(todas);
  CHECK(codigo_a_texto(*todas) == "QRST-UVWX");
  CHECK(leer_codigo_corto("yz56-7aaa") == CodigoCorto{'Y', 'Z', '5', '6', '7', 'A', 'A', 'A'});
  for (const std::string malo :
       {std::string(""), std::string("   "), std::string("ABCD-234"), std::string("ABCD-23477"),
        std::string("ABC-D2347"), std::string("ABCDE-347"), std::string("ABCD--2347"), std::string("ABCD 2347"),
        std::string("AB CD2347"), std::string("ABCD-2347-"), std::string("-ABCD2347"), std::string("ABCD-2340"),
        std::string("ABCD-2341"), std::string("ABCD-2348"), std::string("ABCD-2349"), std::string("ABCD_2347"),
        std::string("ABCD.2347"), std::string("\xC3\x81" "BCD2347"), std::string("ABCD2347", 7) + '\0',
        std::string("ABCD-2347\0", 10), std::string("ventrik://ABCD-2347"), std::string(10000, 'A')}) {
    CAPTURE(malo);
    CHECK_FALSE(leer_codigo_corto(malo));
  }
  CodigoCorto con_cero = kCodigo;
  con_cero[7] = '0';
  CHECK(codigo_a_texto(con_cero).empty());
  CodigoCorto minuscula = kCodigo;
  minuscula[0] = 'a';
  CHECK(codigo_a_texto(minuscula).empty());
  CHECK(codigo_a_texto(CodigoCorto{}).empty());
}

TEST_CASE("Los tres enlaces: su formato y la ida y vuelta") {
  const EnlaceDeInvitacion invitacion = invitacion_de_prueba();
  const std::string texto = armar_enlace(invitacion);
  const Bytes datos = concatenar({Bytes{kVersionDeEnlace}, de_array(invitacion.secreto),
                                  de_array(invitacion.huella), escrito(escribir_caminos, invitacion.caminos)});
  CHECK(texto == "ventrik://invitar/" + ventrik::cifrado::a_base32(datos, false));
  CHECK(texto.size() <= kMaximoLargoDeEnlace);
  const ReglasDeEnlace nada{};
  for (const std::string& forma :
       {texto, en_minusculas(texto), en_mayusculas(texto), texto + "/", "  " + texto + " \r\n",
        "VeNtRiK://InViTaR/" + texto.substr(18)}) {
    CAPTURE(forma);
    const auto leido_bien = leer_enlace(forma, nada);
    REQUIRE(leido_bien);
    const auto* vuelta = std::get_if<EnlaceDeInvitacion>(&*leido_bien);
    REQUIRE(vuelta);
    CHECK(vuelta->secreto == invitacion.secreto);
    CHECK(vuelta->huella == invitacion.huella);
    CHECK(escrito(escribir_caminos, vuelta->caminos) == escrito(escribir_caminos, invitacion.caminos));
    CHECK(armar_enlace(*vuelta) == texto);
  }

  const EnlaceDeRelay relay = relay_v6_de_prueba();
  const std::string texto_relay = armar_enlace(relay);
  const Bytes datos_relay =
      concatenar({Bytes{kVersionDeEnlace}, escrito(escribir_camino, relay.camino), de_array(relay.huella)});
  CHECK(texto_relay == "ventrik://relay/" + ventrik::cifrado::a_base32(datos_relay, false));
  for (const std::string& forma : {texto_relay, en_minusculas(texto_relay), texto_relay + "/", " " + texto_relay}) {
    CAPTURE(forma);
    const auto leido_bien = leer_enlace(forma, nada);
    REQUIRE(leido_bien);
    const auto* vuelta = std::get_if<EnlaceDeRelay>(&*leido_bien);
    REQUIRE(vuelta);
    CHECK(vuelta->huella == relay.huella);
    CHECK(vuelta->camino.direccion == relay.camino.direccion);
    CHECK(armar_enlace(*vuelta) == texto_relay);
  }
  EnlaceDeRelay relay_por_nombre;
  relay_por_nombre.camino = camino_nombre("relay.ventrik.example", 7703);
  relay_por_nombre.huella = huella_de(9);
  const auto por_nombre = leer_enlace(armar_enlace(relay_por_nombre), nada);
  REQUIRE(por_nombre);
  REQUIRE(std::holds_alternative<EnlaceDeRelay>(*por_nombre));
  CHECK(std::get<EnlaceDeRelay>(*por_nombre).camino.nombre == "relay.ventrik.example");

  EnlaceCorto corto;
  corto.codigo = kCodigo;
  CHECK(armar_enlace(corto) == "ventrik://ABCD-2347");
  for (const char* forma : {"ventrik://ABCD-2347", "ventrik://abcd2347", "VENTRIK://ABCD-2347/", " ventrik://abcd-2347 "}) {
    CAPTURE(forma);
    const auto leido_bien = leer_enlace(forma, nada);
    REQUIRE(leido_bien);
    REQUIRE(std::holds_alternative<EnlaceCorto>(*leido_bien));
    CHECK(std::get<EnlaceCorto>(*leido_bien).codigo == kCodigo);
  }
  CodigoCorto malo = kCodigo;
  malo[2] = '1';
  CHECK(armar_enlace(EnlaceCorto{malo}).empty());
}

TEST_CASE("Un enlace de invitación de más de 256 letras se arma y se lee igual") {
  EnlaceDeInvitacion invitacion = invitacion_de_prueba();
  invitacion.caminos.directos = {camino_ip("[2001:db8::1]:7700"), camino_ip("[2001:db8::2]:7700"),
                                 camino_ip("[2001:db8::3]:7700"), camino_nombre(std::string(60, 'v') + ".example.com", 7700)};
  const std::string texto = armar_enlace(invitacion);
  REQUIRE(texto.size() > 18 + 256);
  REQUIRE(texto.size() <= kMaximoLargoDeEnlace);
  const auto leido_bien = leer_enlace(texto, ReglasDeEnlace{});
  REQUIRE(leido_bien);
  const auto* vuelta = std::get_if<EnlaceDeInvitacion>(&*leido_bien);
  REQUIRE(vuelta);
  CHECK(armar_enlace(*vuelta) == texto);
  CHECK(vuelta->caminos.directos.size() == 4);
}

TEST_CASE("Un enlace con caminos de más deja los primeros directos que entran y el relay, y uno demasiado largo no se lee") {
  const std::string largo = std::string(63, 'a') + "." + std::string(63, 'b') + "." + std::string(63, 'c') + "." +
                            std::string(61, 'd');
  for (const bool con_relay : {true, false}) {
    CAPTURE(con_relay);
    EnlaceDeInvitacion invitacion = invitacion_de_prueba();
    invitacion.caminos.directos = {camino_nombre(largo, 7700), camino_nombre(largo, 7701), camino_nombre(largo, 7702),
                                   camino_nombre(largo, 7703)};
    if (!con_relay) {
      invitacion.caminos.relay.reset();
    }
    const std::string texto = armar_enlace(invitacion);
    REQUIRE_FALSE(texto.empty());
    CHECK(texto.size() <= kMaximoLargoDeEnlace);
    const auto leido_bien = leer_enlace(texto, ReglasDeEnlace{});
    REQUIRE(leido_bien);
    const auto* vuelta = std::get_if<EnlaceDeInvitacion>(&*leido_bien);
    REQUIRE(vuelta);
    CHECK(vuelta->secreto == invitacion.secreto);
    CHECK(vuelta->huella == invitacion.huella);
    CHECK(vuelta->caminos.relay.has_value() == con_relay);
    if (con_relay) {
      CHECK(escrito(escribir_relay, *vuelta->caminos.relay) == escrito(escribir_relay, *invitacion.caminos.relay));
    }
    const std::size_t quedan = vuelta->caminos.directos.size();
    REQUIRE(quedan >= 1);
    REQUIRE(quedan < 4);
    for (std::size_t i = 0; i < quedan; ++i) {
      CHECK(vuelta->caminos.directos[i].nombre == largo);
      CHECK(static_cast<std::size_t>(vuelta->caminos.directos[i].direccion.puerto) == 7700 + i);
    }
    EnlaceDeInvitacion justa = invitacion;
    justa.caminos.directos.resize(quedan);
    CHECK(armar_enlace(justa) == texto);
    Caminos uno_mas = justa.caminos;
    uno_mas.directos.push_back(invitacion.caminos.directos[quedan]);
    const Bytes datos = concatenar({Bytes{kVersionDeEnlace}, de_array(invitacion.secreto), de_array(invitacion.huella),
                                    escrito(escribir_caminos, uno_mas)});
    CHECK(18 + ventrik::cifrado::a_base32(datos, false).size() > kMaximoLargoDeEnlace);
  }
  EnlaceDeInvitacion sin_caminos = invitacion_de_prueba();
  sin_caminos.caminos.directos.clear();
  sin_caminos.caminos.relay.reset();
  CHECK(armar_enlace(sin_caminos).empty());

  const EnlaceDeRelay relay = relay_v6_de_prueba();
  const std::string texto = armar_enlace(relay);
  REQUIRE(texto.size() < kMaximoLargoDeEnlace);
  const std::string justo = texto + std::string(kMaximoLargoDeEnlace - texto.size(), ' ');
  CHECK(leer_enlace(justo, ReglasDeEnlace{}));
  CHECK_FALSE(leer_enlace(justo + " ", ReglasDeEnlace{}));
  CHECK_FALSE(leer_enlace(std::string(100000, 'A'), ReglasDeEnlace{}));
  CHECK_FALSE(leer_enlace("ventrik://invitar/" + std::string(5000, 'A'), ReglasDeEnlace{}));
}

TEST_CASE("Los enlaces con formas raras, bytes de sobra u otra versión no se aceptan") {
  const ReglasDeEnlace nada{};
  const EnlaceDeRelay relay = relay_v6_de_prueba();
  const std::string texto = armar_enlace(relay);
  const std::string letras = texto.substr(16);
  REQUIRE(letras.size() == 84);
  const char ultima = letras.back();
  const std::size_t valor = std::string_view(kAlfabeto).find(ultima);
  REQUIRE(valor % 2 == 0);
  const std::string bits_de_sobra = "ventrik://relay/" + letras.substr(0, 83) + kAlfabeto[valor + 1];
  const Bytes datos =
      concatenar({Bytes{kVersionDeEnlace}, escrito(escribir_camino, relay.camino), de_array(relay.huella)});
  Bytes otra_version = datos;
  otra_version[0] = 2;
  Bytes version_cero = datos;
  version_cero[0] = 0;
  Bytes con_sobra = datos;
  con_sobra.push_back(0);
  const std::string base = "ventrik://relay/";
  for (const std::string& malo : std::vector<std::string>{bits_de_sobra, texto + "=", texto + "====", base + letras.substr(0, 40) + "-" + letras.substr(40),
        base + letras.substr(0, 40) + " " + letras.substr(40), texto + "A", texto + "AAAAAAAA",
        base + letras.substr(0, 83), base + letras.substr(0, 80), base + letras.substr(0, 40) + "0" + letras.substr(41),
        base + letras.substr(0, 40) + "1" + letras.substr(41), base + letras.substr(0, 40) + "8" + letras.substr(41),
        base + ventrik::cifrado::a_base32(otra_version, false), base + ventrik::cifrado::a_base32(version_cero, false),
        base + ventrik::cifrado::a_base32(con_sobra, false), base + ventrik::cifrado::a_base32(datos, true),
        texto + "//", "ventrik://relay//" + letras, "ventrik:// relay/" + letras, "ventrik://relay /" + letras,
        "ventrik:/relay/" + letras, "ventrik:relay/" + letras, "ventrikk://relay/" + letras, "http://relay/" + letras,
        "ventrik://otro/" + letras, "ventrik://invitar/" + letras, "ventrik://relay/", "ventrik://invitar/",
        "ventrik://", "ventrik:///", "ventrik://relay", "ventrik://invitar", "", "   ", "ventrik://ABCD-234",
        "ventrik:// ABCD-2347", "ventrik://ABCD-2347//", "ventrik://ABCD 2347", "ventrik://ABCD-2347?x",
        "x ventrik://ABCD-2347", std::string("ventrik://ABCD-2347\0", 20), texto + std::string(1, '\0')}) {
    CAPTURE(malo);
    CHECK_FALSE(leer_enlace(malo, nada));
  }
}

TEST_CASE("Un enlace cortado en cualquier punto no se acepta") {
  const ReglasDeEnlace nada{};
  for (const std::string& texto : {armar_enlace(invitacion_de_prueba()), armar_enlace(relay_v6_de_prueba())}) {
    for (std::size_t largo = 0; largo < texto.size(); ++largo) {
      CAPTURE(largo);
      CHECK_FALSE(leer_enlace(texto.substr(0, largo), nada));
    }
  }
}

TEST_CASE("Un enlace sin camino, o con una dirección que no se acepta, no se lee") {
  const ReglasDeEnlace nada{};
  EnlaceDeInvitacion sin_caminos = invitacion_de_prueba();
  sin_caminos.caminos = Caminos{};
  CHECK(armar_enlace(sin_caminos).empty());
  const Bytes datos = concatenar({Bytes{kVersionDeEnlace}, de_array(sin_caminos.secreto), de_array(sin_caminos.huella),
                                  escrito(escribir_caminos, Caminos{})});
  CHECK_FALSE(leer_enlace("ventrik://invitar/" + ventrik::cifrado::a_base32(datos, false), nada));

  EnlaceDeInvitacion solo_relay = invitacion_de_prueba();
  solo_relay.caminos.directos.clear();
  CHECK(leer_enlace(armar_enlace(solo_relay), nada));
  EnlaceDeInvitacion solo_directo = invitacion_de_prueba();
  solo_directo.caminos.relay.reset();
  CHECK(leer_enlace(armar_enlace(solo_directo), nada));

  ReglasDeEnlace casa;
  casa.redes = {ventrik::red::Subred{ip("192.168.1.0:1"), 24}};
  ReglasDeEnlace esta_pc;
  esta_pc.permitir_esta_pc = true;

  EnlaceDeInvitacion privada = invitacion_de_prueba();
  privada.caminos.directos.push_back(camino_ip("192.168.1.10:7700"));
  const std::string texto_privada = armar_enlace(privada);
  REQUIRE_FALSE(texto_privada.empty());
  CHECK_FALSE(leer_enlace(texto_privada, nada));
  CHECK_FALSE(leer_enlace(texto_privada, esta_pc));
  CHECK(leer_enlace(texto_privada, casa));

  EnlaceDeInvitacion local = invitacion_de_prueba();
  local.caminos.directos = {camino_ip("127.0.0.1:7700")};
  local.caminos.relay.reset();
  const std::string texto_local = armar_enlace(local);
  REQUIRE_FALSE(texto_local.empty());
  CHECK_FALSE(leer_enlace(texto_local, nada));
  CHECK(leer_enlace(texto_local, esta_pc));

  EnlaceDeInvitacion relay_privado = invitacion_de_prueba();
  relay_privado.caminos.relay->camino = camino_ip("10.0.0.1:7703");
  CHECK_FALSE(leer_enlace(armar_enlace(relay_privado), nada));

  EnlaceDeInvitacion puerto_bajo = invitacion_de_prueba();
  puerto_bajo.caminos.directos.push_back(camino_ip("8.8.8.8:80"));
  CHECK_FALSE(leer_enlace(armar_enlace(puerto_bajo), nada));
  EnlaceDeInvitacion nombre_puerto_bajo = invitacion_de_prueba();
  nombre_puerto_bajo.caminos.directos.push_back(camino_nombre("web.example.com", 443));
  CHECK_FALSE(leer_enlace(armar_enlace(nombre_puerto_bajo), nada));

  EnlaceDeRelay relay_local;
  relay_local.camino = camino_ip("127.0.0.1:7703");
  relay_local.huella = huella_de(3);
  CHECK_FALSE(leer_enlace(armar_enlace(relay_local), nada));
  CHECK(leer_enlace(armar_enlace(relay_local), esta_pc));
  EnlaceDeRelay relay_multicast = relay_local;
  relay_multicast.camino = camino_ip("224.0.0.1:7703");
  CHECK_FALSE(leer_enlace(armar_enlace(relay_multicast), esta_pc));
}
