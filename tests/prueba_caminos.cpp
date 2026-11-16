#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "caminos_de_prueba.h"
#include "common/protocol/caminos.h"
#include "common/red/red.h"
#include <doctest/doctest.h>

using namespace ventrik::protocolo;
using namespace caminos_de_prueba;

TEST_CASE("Los caminos, la configuración de red y los enlaces tienen sus topes y valores de fábrica") {
  static_assert(kBytesSecretoInvitacion == 16 && kLetrasCodigoCorto == 8 && kBytesNumeroDePrueba == 32, "");
  static_assert(kMaximoCaminosDirectos == 4 && kMaximoBytesNombreDeHost == 253 && kMaximoRelays == 8, "");
  static_assert(kMaximoBytesNombreRelay == 64 && kMaximoBytesPlaca == 64 && kMaximoLargoDeEnlace == 1024, "");
  static_assert(kVersionDeEnlace == 1, "");
  static_assert(std::tuple_size<SecretoInvitacion>::value == 16 && std::tuple_size<CodigoCorto>::value == 8 &&
                    std::tuple_size<NumeroDePrueba>::value == 32,
                "");
  static_assert(static_cast<int>(TipoDeCamino::nombre) == 1 && static_cast<int>(TipoDeCamino::ipv4) == 4 &&
                    static_cast<int>(TipoDeCamino::ipv6) == 6,
                "");

  const Camino camino{};
  CHECK(camino.tipo == TipoDeCamino::ipv4);
  CHECK(camino.direccion.puerto == ventrik::red::kPuertoPredeterminado);
  CHECK(camino.nombre.empty());

  const Caminos caminos{};
  CHECK(caminos.directos.empty());
  CHECK_FALSE(caminos.relay);

  const ConfigDeRed config{};
  CHECK(config.puerto == 7700);
  CHECK(config.placa.empty());
  CHECK_FALSE(config.upnp);
  CHECK_FALSE(config.usar_relay);
  CHECK_FALSE(config.ocultar_ip);
  CHECK(config.relays.empty());
  CHECK(config.aparecer_en_red_local);
  CHECK_FALSE(config.abrir_en_redes_publicas);
  CHECK_FALSE(config.solo_con_invitacion);

  const ReglasDeEnlace reglas{};
  CHECK(reglas.redes.empty());
  CHECK_FALSE(reglas.permitir_esta_pc);

  Enlace enlace = EnlaceCorto{};
  CHECK(std::holds_alternative<EnlaceCorto>(enlace));
  enlace = EnlaceDeRelay{};
  CHECK(std::holds_alternative<EnlaceDeRelay>(enlace));
  EnlaceDeInvitacion invitacion;
  invitacion.secreto.fill(7);
  enlace = invitacion;
  REQUIRE(std::holds_alternative<EnlaceDeInvitacion>(enlace));
  CHECK(std::get<EnlaceDeInvitacion>(enlace).secreto == invitacion.secreto);
}

namespace {

using ventrik::red::Direccion;
using ventrik::red::Familia;

template <typename T>
void ida_y_vuelta(void (*escribir)(Escritor&, const T&), void (*leer)(Lector&, T&), const T& valor) {
  const Bytes bytes = escrito(escribir, valor);
  const auto vuelta = leido(leer, bytes);
  REQUIRE(vuelta);
  CHECK(escrito(escribir, *vuelta) == bytes);
  for (std::size_t largo = 0; largo < bytes.size(); ++largo) {
    CAPTURE(largo);
    CHECK_FALSE(leido(leer, Bytes(bytes.begin(), bytes.begin() + static_cast<std::ptrdiff_t>(largo))));
  }
  Bytes con_sobra = bytes;
  con_sobra.push_back(0);
  CHECK_FALSE(leido(leer, con_sobra));
}

}  // namespace

TEST_CASE("Las direcciones viajan con su familia y la zona no viaja") {
  CHECK(escrito(escribir_direccion, ip("1.2.3.4:7700")) == Bytes{4, 0x04, 0x03, 0x02, 0x01, 0x14, 0x1E});
  CHECK(escrito(escribir_direccion, ip("[2001:db8::1]:8000")) ==
        Bytes{6, 0x20, 0x01, 0x0d, 0xb8, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0x01, 0x40, 0x1F});
  for (const char* texto : {"1.2.3.4:7700", "[2001:db8::1]:8000", "[::fffe:102:304]:9", "[::102:304]:9", "0.0.0.0:1"}) {
    CAPTURE(texto);
    const auto vuelta = leido(leer_direccion, escrito(escribir_direccion, ip(texto)));
    REQUIRE(vuelta);
    CHECK(*vuelta == ip(texto));
    ida_y_vuelta(escribir_direccion, leer_direccion, ip(texto));
  }
  Direccion con_sobras = ip("1.2.3.4:7700");
  con_sobras.ipv6[3] = 9;
  CHECK(escrito(escribir_direccion, con_sobras) == escrito(escribir_direccion, ip("1.2.3.4:7700")));

  CHECK(falla_al_escribir(escribir_direccion, ip("[fe80::1%3]:7700")));
  Direccion rara = ip("1.2.3.4:7700");
  rara.familia = static_cast<Familia>(5);
  CHECK(falla_al_escribir(escribir_direccion, rara));

  for (const std::uint8_t familia : std::initializer_list<std::uint8_t>{0, 1, 5, 7, 255}) {
    CAPTURE(familia);
    CHECK_FALSE(leido(leer_direccion, Bytes{familia, 1, 2, 3, 4, 0x14, 0x1E}));
  }
  const auto v6 = leido(leer_direccion, escrito(escribir_direccion, ip("[fe80::1]:7700")));
  REQUIRE(v6);
  CHECK(v6->zona == 0);
  CHECK(v6->familia == Familia::ipv6);
}

TEST_CASE("Una IP se escribe de una sola forma: la IPv4 metida en una IPv6 viaja como IPv4") {
  for (const char* texto : {"[::ffff:1.2.3.4]:9", "[::ffff:0.0.0.0]:7700", "[::ffff:255.255.255.255]:65535"}) {
    CAPTURE(texto);
    const Direccion como_ipv4 = ventrik::red::normalizada(ip(texto));
    REQUIRE(como_ipv4.familia == Familia::ipv4);
    const Bytes bytes = escrito(escribir_direccion, ip(texto));
    CHECK(bytes == escrito(escribir_direccion, como_ipv4));
    REQUIRE(bytes.size() == 7);
    CHECK(bytes[0] == 4);
    const auto vuelta = leido(leer_direccion, bytes);
    REQUIRE(vuelta);
    CHECK(*vuelta == como_ipv4);
    CHECK(escrito(escribir_camino, camino_ip(texto)) == bytes);
    const auto camino = leido(leer_camino, bytes);
    REQUIRE(camino);
    CHECK(camino->tipo == TipoDeCamino::ipv4);
  }
  Direccion mapeada_con_zona = ip("[::ffff:1.2.3.4]:7700");
  mapeada_con_zona.zona = 3;
  CHECK(falla_al_escribir(escribir_direccion, mapeada_con_zona));

  const Bytes mapeada = {6, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0xFF, 0xFF, 1, 2, 3, 4, 0x14, 0x1E};
  CHECK_FALSE(leido(leer_direccion, mapeada));
  CHECK_FALSE(leido(leer_camino, mapeada));
  const Bytes mapeada_cero = {6, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0xFF, 0xFF, 0, 0, 0, 0, 0x14, 0x1E};
  CHECK_FALSE(leido(leer_direccion, mapeada_cero));
  CHECK_FALSE(leido(leer_camino, mapeada_cero));
  RelayConocido relay = relay_de_prueba();
  relay.camino = camino_ip("[2001:db8::7]:7703");
  Bytes relay_mapeado = escrito(escribir_relay, relay);
  const std::size_t familia = relay_mapeado.size() - 32 - 19;
  REQUIRE(relay_mapeado[familia] == 6);
  std::copy(mapeada.begin(), mapeada.end(), relay_mapeado.begin() + static_cast<std::ptrdiff_t>(familia));
  CHECK_FALSE(leido(leer_relay, relay_mapeado));

  for (const Bytes& vecina : {Bytes{6, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0xFF, 0xFE, 1, 2, 3, 4, 0x14, 0x1E},
                              Bytes{6, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0xFF, 0xFF, 1, 2, 3, 4, 0x14, 0x1E},
                              Bytes{6, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 2, 3, 4, 0x14, 0x1E}}) {
    const auto leida = leido(leer_direccion, vecina);
    REQUIRE(leida);
    CHECK(leida->familia == Familia::ipv6);
    CHECK(escrito(escribir_direccion, *leida) == vecina);
    CHECK(leido(leer_camino, vecina));
  }
}

TEST_CASE("Qué nombres de host valen para un camino") {
  for (const std::string& bueno : std::vector<std::string>{"ventrik.example.com", "a.b", "x-1.y2.z", "1a.com", "123.example", "a.1b", "xn--bcher-kva.example",
        std::string(63, 'a') + ".com", std::string(63, 'a') + "." + std::string(63, 'b') + "." +
                                           std::string(63, 'c') + "." + std::string(61, 'd')}) {
    CAPTURE(bueno);
    CHECK(es_nombre_de_host_valido(bueno));
  }
  CHECK((std::string(63, 'a') + "." + std::string(63, 'b') + "." + std::string(63, 'c') + "." +
         std::string(61, 'd'))
            .size() == 253);
  for (const std::string& malo : std::vector<std::string>{"", "localhost", "foo.localhost", "sinpunto", "Ejemplo.com", "ejemplo.COM", "a..b", ".a.b", "a.b.",
        "-a.b", "a-.b", "a.b-", "a.-b", "a_b.c", "a b.c", " a.b", "a.b ", "1.2.3.4", "1.2", "12.34.56",
        "a.b:80", "a.b/c", "\xC3\xB1.com", "a.b%1", "[a.b]", std::string(64, 'a') + ".com",
        std::string(63, 'a') + "." + std::string(63, 'b') + "." + std::string(63, 'c') + "." +
            std::string(62, 'd'),
        std::string("a.b\0c", 5)}) {
    CAPTURE(malo);
    CHECK_FALSE(es_nombre_de_host_valido(malo));
  }
}

TEST_CASE("Un nombre de host cuya última parte es un número no vale: Windows lo leería como una IP") {
  for (const char* numero : {"0x7f.1", "0x7f.0.0.1", "0x7f", "0x7f000001", "a.0x7f", "ventrik.0xff", "a.b.0x",
                             "a.0x0", "a.0xabcdef", "a.0x00000000000000000000001", "ventrik.example.123", "a.0",
                             "a.0777", "x-1.y2.4294967295", "0x7f.0x1", "ventrik.017700000001"}) {
    CAPTURE(numero);
    CHECK_FALSE(es_nombre_de_host_valido(numero));
  }
  for (const char* nombre : {"ventrik.example.com", "a1.b2.com", "0x7f.com", "a.0xg", "a.0x7g", "a.x0", "a.1b",
                             "1.2.3.4a", "a.b1", "0x.ventrik", "a.0-1", "a.0xa-b", "7f.ventrik.example"}) {
    CAPTURE(nombre);
    CHECK(es_nombre_de_host_valido(nombre));
  }
}

TEST_CASE("Un camino por nombre lleva el nombre y el puerto") {
  const Camino camino = camino_nombre("ventrik.example.com", 7700);
  const Bytes bytes = escrito(escribir_camino, camino);
  Bytes esperado = {1, 19, 0};
  const std::string nombre = "ventrik.example.com";
  esperado.insert(esperado.end(), nombre.begin(), nombre.end());
  esperado.push_back(0x14);
  esperado.push_back(0x1E);
  CHECK(bytes == esperado);
  const auto vuelta = leido(leer_camino, bytes);
  REQUIRE(vuelta);
  CHECK(vuelta->tipo == TipoDeCamino::nombre);
  CHECK(vuelta->nombre == nombre);
  CHECK(vuelta->direccion.puerto == 7700);
  ida_y_vuelta(escribir_camino, leer_camino, camino);

  CHECK(falla_al_escribir(escribir_camino, camino_nombre("Ventrik.example.com", 7700)));
  CHECK(falla_al_escribir(escribir_camino, camino_nombre("localhost", 7700)));
  CHECK(falla_al_escribir(escribir_camino, camino_nombre("", 7700)));

  Bytes mayuscula = esperado;
  mayuscula[3] = 'V';
  CHECK_FALSE(leido(leer_camino, mayuscula));
  Bytes con_ip = {1, 7, 0, '1', '.', '2', '.', '3', '.', '4', 0x14, 0x1E};
  CHECK_FALSE(leido(leer_camino, con_ip));
  Bytes largo = {1, 254, 0};
  for (int i = 0; i < 254; ++i) {
    largo.push_back(static_cast<std::uint8_t>(i % 10 == 9 ? '.' : 'a'));
  }
  largo.push_back(0x14);
  largo.push_back(0x1E);
  CHECK_FALSE(leido(leer_camino, largo));
}

TEST_CASE("Un camino IP es una dirección: el byte de familia hace de tipo") {
  CHECK(escrito(escribir_camino, camino_ip("1.2.3.4:7700")) == escrito(escribir_direccion, ip("1.2.3.4:7700")));
  CHECK(escrito(escribir_camino, camino_ip("[2001:db8::1]:7700")) ==
        escrito(escribir_direccion, ip("[2001:db8::1]:7700")));
  for (const char* texto : {"1.2.3.4:7700", "[2001:db8::1]:7700"}) {
    CAPTURE(texto);
    const auto vuelta = leido(leer_camino, escrito(escribir_camino, camino_ip(texto)));
    REQUIRE(vuelta);
    CHECK(vuelta->tipo == (ip(texto).familia == Familia::ipv6 ? TipoDeCamino::ipv6 : TipoDeCamino::ipv4));
    CHECK(vuelta->direccion == ip(texto));
    CHECK(vuelta->nombre.empty());
    ida_y_vuelta(escribir_camino, leer_camino, camino_ip(texto));
  }

  Camino cruzado = camino_ip("1.2.3.4:7700");
  cruzado.tipo = TipoDeCamino::ipv6;
  CHECK(falla_al_escribir(escribir_camino, cruzado));
  cruzado = camino_ip("[2001:db8::1]:7700");
  cruzado.tipo = TipoDeCamino::ipv4;
  CHECK(falla_al_escribir(escribir_camino, cruzado));
  Camino otro_tipo = camino_ip("1.2.3.4:7700");
  otro_tipo.tipo = static_cast<TipoDeCamino>(2);
  CHECK(falla_al_escribir(escribir_camino, otro_tipo));
  CHECK(falla_al_escribir(escribir_camino, camino_ip("[fe80::1%2]:7700")));

  for (const std::uint8_t tipo : std::initializer_list<std::uint8_t>{0, 2, 3, 5, 255}) {
    CAPTURE(tipo);
    CHECK_FALSE(leido(leer_camino, Bytes{tipo, 1, 2, 3, 4, 0x14, 0x1E}));
  }
}

TEST_CASE("Un relay conocido y los caminos, ida y vuelta") {
  const RelayConocido relay = relay_de_prueba();
  const Bytes bytes = escrito(escribir_relay, relay);
  Bytes esperado = {14, 0};
  esperado.insert(esperado.end(), relay.nombre.begin(), relay.nombre.end());
  const Bytes camino = escrito(escribir_camino, relay.camino);
  esperado.insert(esperado.end(), camino.begin(), camino.end());
  esperado.insert(esperado.end(), relay.huella.begin(), relay.huella.end());
  CHECK(bytes == esperado);
  const auto vuelta = leido(leer_relay, bytes);
  REQUIRE(vuelta);
  CHECK(vuelta->nombre == relay.nombre);
  CHECK(vuelta->huella == relay.huella);
  CHECK(vuelta->camino.nombre == relay.camino.nombre);
  ida_y_vuelta(escribir_relay, leer_relay, relay);

  RelayConocido sin_nombre = relay;
  sin_nombre.nombre.clear();
  ida_y_vuelta(escribir_relay, leer_relay, sin_nombre);
  RelayConocido por_ip = relay;
  por_ip.camino = camino_ip("[2001:db8::7]:7703");
  ida_y_vuelta(escribir_relay, leer_relay, por_ip);

  for (const std::string malo : {std::string(" Relay"), std::string("Relay "), std::string("Re  lay"),
                                 std::string(65, 'r'), std::string("Re\x01lay"), std::string("\xFF\xFE")}) {
    CAPTURE(malo);
    RelayConocido mal_nombre = relay;
    mal_nombre.nombre = malo;
    CHECK(falla_al_escribir(escribir_relay, mal_nombre));
  }
  Bytes con_espacio = esperado;
  con_espacio[2] = ' ';
  CHECK_FALSE(leido(leer_relay, con_espacio));
  RelayConocido mal_camino = relay;
  mal_camino.camino = camino_nombre("sin_punto", 7703);
  CHECK(falla_al_escribir(escribir_relay, mal_camino));

  Caminos caminos;
  caminos.directos = {camino_ip("190.2.3.4:7700"), camino_ip("[2001:db8::1]:7700"),
                      camino_nombre("ventrik.example.com", 7700), camino_ip("8.8.8.8:9000")};
  caminos.relay = relay;
  ida_y_vuelta(escribir_caminos, leer_caminos, caminos);
  const auto leidos = leido(leer_caminos, escrito(escribir_caminos, caminos));
  REQUIRE(leidos);
  CHECK(leidos->directos.size() == 4);
  REQUIRE(leidos->relay);
  CHECK(leidos->relay->nombre == relay.nombre);

  Caminos vacios;
  CHECK(escrito(escribir_caminos, vacios) == Bytes{0, 0});
  ida_y_vuelta(escribir_caminos, leer_caminos, vacios);
  Caminos solo_relay;
  solo_relay.relay = relay;
  ida_y_vuelta(escribir_caminos, leer_caminos, solo_relay);

  Caminos demasiados = caminos;
  demasiados.directos.push_back(camino_ip("8.8.4.4:9000"));
  CHECK(falla_al_escribir(escribir_caminos, demasiados));
  Bytes cinco = escrito(escribir_caminos, caminos);
  cinco[0] = 5;
  CHECK_FALSE(leido(leer_caminos, cinco));
  Bytes booleano_raro = escrito(escribir_caminos, vacios);
  booleano_raro[1] = 2;
  CHECK_FALSE(leido(leer_caminos, booleano_raro));

  Caminos reusado = caminos;
  const Bytes bytes_vacios = escrito(escribir_caminos, vacios);
  Lector lector(bytes_vacios);
  leer_caminos(lector, reusado);
  CHECK(lector.terminado());
  CHECK(reusado.directos.empty());
  CHECK_FALSE(reusado.relay);
}

TEST_CASE("La configuración de red, ida y vuelta, y sus reglas") {
  const ConfigDeRed de_fabrica{};
  CHECK(es_config_de_red_valida(de_fabrica));
  CHECK(escrito(escribir_config_de_red, de_fabrica) == Bytes{0x14, 0x1E, 0, 0, 0, 0, 0, 0, 1, 0, 0});
  ida_y_vuelta(escribir_config_de_red, leer_config_de_red, de_fabrica);

  ConfigDeRed completa;
  completa.puerto = 9000;
  completa.placa = "Ethernet 2";
  completa.upnp = true;
  completa.usar_relay = true;
  completa.ocultar_ip = true;
  completa.relays.push_back(relay_de_prueba());
  RelayConocido otro = relay_de_prueba();
  otro.nombre = "Otro";
  otro.camino = camino_ip("8.8.8.8:7703");
  otro.huella = huella_de(200);
  completa.relays.push_back(otro);
  completa.aparecer_en_red_local = false;
  completa.abrir_en_redes_publicas = true;
  completa.solo_con_invitacion = true;
  CHECK(es_config_de_red_valida(completa));
  ida_y_vuelta(escribir_config_de_red, leer_config_de_red, completa);
  const auto vuelta = leido(leer_config_de_red, escrito(escribir_config_de_red, completa));
  REQUIRE(vuelta);
  CHECK(vuelta->puerto == 9000);
  CHECK(vuelta->placa == "Ethernet 2");
  CHECK(vuelta->upnp);
  CHECK(vuelta->usar_relay);
  CHECK(vuelta->ocultar_ip);
  REQUIRE(vuelta->relays.size() == 2);
  CHECK(vuelta->relays[1].huella == otro.huella);
  CHECK_FALSE(vuelta->aparecer_en_red_local);
  CHECK(vuelta->abrir_en_redes_publicas);
  CHECK(vuelta->solo_con_invitacion);

  ConfigDeRed puerto_bajo = de_fabrica;
  puerto_bajo.puerto = 1023;
  CHECK_FALSE(es_config_de_red_valida(puerto_bajo));
  CHECK(falla_al_escribir(escribir_config_de_red, puerto_bajo));
  puerto_bajo.puerto = 1024;
  CHECK(es_config_de_red_valida(puerto_bajo));

  ConfigDeRed sin_relay = completa;
  sin_relay.usar_relay = false;
  CHECK_FALSE(es_config_de_red_valida(sin_relay));
  CHECK(falla_al_escribir(escribir_config_de_red, sin_relay));
  ConfigDeRed sin_relays = completa;
  sin_relays.relays.clear();
  CHECK_FALSE(es_config_de_red_valida(sin_relays));
  sin_relays.ocultar_ip = false;
  CHECK(es_config_de_red_valida(sin_relays));

  ConfigDeRed misma_huella = completa;
  misma_huella.relays[1].huella = misma_huella.relays[0].huella;
  CHECK_FALSE(es_config_de_red_valida(misma_huella));
  CHECK(falla_al_escribir(escribir_config_de_red, misma_huella));

  ConfigDeRed nueve = completa;
  nueve.relays.clear();
  for (std::uint8_t i = 0; i < 9; ++i) {
    RelayConocido relay = relay_de_prueba();
    relay.huella = huella_de(i);
    nueve.relays.push_back(relay);
  }
  CHECK_FALSE(es_config_de_red_valida(nueve));
  CHECK(falla_al_escribir(escribir_config_de_red, nueve));
  nueve.relays.pop_back();
  CHECK(es_config_de_red_valida(nueve));
  ida_y_vuelta(escribir_config_de_red, leer_config_de_red, nueve);

  ConfigDeRed placa_larga = de_fabrica;
  placa_larga.placa = std::string(65, 'p');
  CHECK_FALSE(es_config_de_red_valida(placa_larga));
  CHECK(falla_al_escribir(escribir_config_de_red, placa_larga));
  placa_larga.placa = std::string(64, 'p');
  CHECK(es_config_de_red_valida(placa_larga));

  ConfigDeRed relay_malo = completa;
  relay_malo.relays[0].nombre = " malo";
  CHECK_FALSE(es_config_de_red_valida(relay_malo));
  CHECK(falla_al_escribir(escribir_config_de_red, relay_malo));

  Bytes puerto_80 = escrito(escribir_config_de_red, de_fabrica);
  puerto_80[0] = 80;
  puerto_80[1] = 0;
  CHECK_FALSE(leido(leer_config_de_red, puerto_80));
  Bytes oculta_sin_relay = escrito(escribir_config_de_red, de_fabrica);
  oculta_sin_relay[6] = 1;
  CHECK_FALSE(leido(leer_config_de_red, oculta_sin_relay));
  Bytes booleano_raro = escrito(escribir_config_de_red, de_fabrica);
  booleano_raro[8] = 2;
  CHECK_FALSE(leido(leer_config_de_red, booleano_raro));
  Bytes nueve_relays = escrito(escribir_config_de_red, de_fabrica);
  nueve_relays[7] = 9;
  CHECK_FALSE(leido(leer_config_de_red, nueve_relays));
}

TEST_CASE("Cada relay de la configuración de red tiene un puerto de 1024 para arriba y una dirección a la que se puede llamar") {
  ConfigDeRed config;
  config.usar_relay = true;
  config.relays.push_back(relay_de_prueba());
  RelayConocido segundo = relay_de_prueba();
  segundo.huella = huella_de(200);
  config.relays.push_back(segundo);
  REQUIRE(es_config_de_red_valida(config));

  for (const char* malo : {"8.8.8.8:1023", "8.8.8.8:80", "127.0.0.1:1", "[2001:db8::7]:1023", "[::1]:443",
                           "0.0.0.0:7703", "[::]:7703", "[::ffff:0.0.0.0]:7703", "224.0.0.1:7703",
                           "239.255.255.255:7703", "230.1.2.3:7703", "[::ffff:224.0.0.1]:7703", "[ff02::1]:7703",
                           "[ff00::]:7703", "[ffff::1]:7703", "255.255.255.255:7703",
                           "[::ffff:255.255.255.255]:7703"}) {
    CAPTURE(malo);
    ConfigDeRed mala = config;
    mala.relays[1].camino = camino_ip(malo);
    CHECK_FALSE(es_config_de_red_valida(mala));
    CHECK(falla_al_escribir(escribir_config_de_red, mala));
  }
  for (const char* bueno : {"127.0.0.1:7703", "127.0.0.1:1024", "[::1]:7703", "192.168.1.5:7703", "10.0.0.1:7703",
                            "172.16.0.1:7703", "169.254.1.1:7703", "100.64.0.1:7703", "[fe80::1]:7703",
                            "[fd00::1]:7703", "8.8.8.8:65535", "[2001:db8::7]:7703", "223.255.255.255:7703",
                            "[::ffff:192.168.1.5]:7703"}) {
    CAPTURE(bueno);
    ConfigDeRed buena = config;
    buena.relays[1].camino = camino_ip(bueno);
    CHECK(es_config_de_red_valida(buena));
    ida_y_vuelta(escribir_config_de_red, leer_config_de_red, buena);
  }

  ConfigDeRed nombre_puerto_bajo = config;
  nombre_puerto_bajo.relays[0].camino = camino_nombre("relay.ventrik.example", 1023);
  CHECK_FALSE(es_config_de_red_valida(nombre_puerto_bajo));
  CHECK(falla_al_escribir(escribir_config_de_red, nombre_puerto_bajo));
  nombre_puerto_bajo.relays[0].camino.direccion.puerto = 1024;
  CHECK(es_config_de_red_valida(nombre_puerto_bajo));

  ConfigDeRed un_relay;
  un_relay.relays.push_back(relay_de_prueba());
  Bytes puerto_80 = escrito(escribir_config_de_red, un_relay);
  REQUIRE(leido(leer_config_de_red, puerto_80));
  const std::size_t puerto = puerto_80.size() - 3 - 32 - 2;
  REQUIRE(puerto_80[puerto] == 0x17);
  REQUIRE(puerto_80[puerto + 1] == 0x1E);
  puerto_80[puerto] = 80;
  puerto_80[puerto + 1] = 0;
  CHECK_FALSE(leido(leer_config_de_red, puerto_80));
  ConfigDeRed por_ip = un_relay;
  por_ip.relays[0].camino = camino_ip("8.8.8.8:7703");
  Bytes multicast = escrito(escribir_config_de_red, por_ip);
  REQUIRE(leido(leer_config_de_red, multicast));
  const std::size_t primer_byte = multicast.size() - 3 - 32 - 2 - 4;
  REQUIRE(multicast[primer_byte + 3] == 8);
  multicast[primer_byte + 3] = 224;
  CHECK_FALSE(leido(leer_config_de_red, multicast));
}

TEST_CASE("Una dirección de un enlace: lo que se rechaza siempre y lo que vale") {
  const ReglasDeEnlace nada{};
  ReglasDeEnlace esta_pc;
  esta_pc.permitir_esta_pc = true;
  for (const char* mala :
       {"1.2.3.4:1023", "1.2.3.4:80", "0.0.0.0:7700", "0.1.2.3", "0.255.255.255", "224.0.0.1",
        "239.255.255.255", "255.255.255.255", "[::]", "[ff02::1]", "[ff00::]:9000", "[ffff::1]",
        "[::ffff:0.0.0.0]", "[::ffff:224.0.0.1]", "[::ffff:255.255.255.255]", "[2001:db8::1]:1023"}) {
    CAPTURE(mala);
    CHECK_FALSE(es_direccion_aceptable(ip(mala), nada));
    CHECK_FALSE(es_direccion_aceptable(ip(mala), esta_pc));
  }
  for (const char* propia : {"127.0.0.1", "127.255.0.1:9000", "[::1]", "[::ffff:127.0.0.1]"}) {
    CAPTURE(propia);
    CHECK_FALSE(es_direccion_aceptable(ip(propia), nada));
    CHECK(es_direccion_aceptable(ip(propia), esta_pc));
  }
  CHECK_FALSE(es_direccion_aceptable(ip("127.0.0.1:1000"), esta_pc));
  CHECK_FALSE(es_direccion_aceptable(ip("[::1]:1000"), esta_pc));
  for (const char* buena :
       {"1.2.3.4:7700", "8.8.8.8:1024", "1.2.3.4:65535", "223.255.255.255", "1.0.0.0", "126.255.255.255",
        "128.0.0.1", "11.0.0.1", "9.255.255.255", "172.15.255.255", "172.32.0.1", "192.167.255.255",
        "192.169.0.1", "169.253.0.1", "169.255.0.1", "100.63.255.255", "100.128.0.0", "[2001:db8::1]:7700",
        "[::ffff:8.8.8.8]", "[fe00::1]", "[fb00::1]"}) {
    CAPTURE(buena);
    CHECK(es_direccion_aceptable(ip(buena), nada));
    CHECK(es_direccion_aceptable(ip(buena), esta_pc));
  }
}

TEST_CASE("Una dirección privada de un enlace vale solo si es de una red propia") {
  const ReglasDeEnlace nada{};
  ReglasDeEnlace esta_pc;
  esta_pc.permitir_esta_pc = true;
  for (const char* privada :
       {"10.0.0.1", "10.255.255.255", "172.16.0.1", "172.31.255.255", "192.168.1.10", "192.168.255.255",
        "169.254.1.1", "100.64.0.1", "100.127.255.255", "[fc00::1]", "[fdff:ffff::1]", "[fe80::1]",
        "[febf:ffff::1]", "[::ffff:192.168.1.10]", "[::ffff:10.0.0.1]"}) {
    CAPTURE(privada);
    CHECK_FALSE(es_direccion_aceptable(ip(privada), nada));
    CHECK_FALSE(es_direccion_aceptable(ip(privada), esta_pc));
  }
  ReglasDeEnlace casa;
  casa.redes = {ventrik::red::Subred{ip("192.168.1.0:1"), 24}, ventrik::red::Subred{ip("[fe80::]:1"), 64}};
  for (const char* adentro : {"192.168.1.10", "192.168.1.255:9000", "[::ffff:192.168.1.10]", "[fe80::1]",
                              "[fe80::abcd:1234]"}) {
    CAPTURE(adentro);
    CHECK(es_direccion_aceptable(ip(adentro), casa));
  }
  for (const char* afuera : {"192.168.2.10", "10.0.0.1", "172.16.0.1", "[fe80:0:0:1::1]", "[fd00::1]",
                             "192.168.1.10:1023", "127.0.0.1"}) {
    CAPTURE(afuera);
    CHECK_FALSE(es_direccion_aceptable(ip(afuera), casa));
  }
  ReglasDeEnlace empresa;
  empresa.redes = {ventrik::red::Subred{ip("10.0.0.0:1"), 8}};
  CHECK(es_direccion_aceptable(ip("10.1.2.3"), empresa));
  CHECK_FALSE(es_direccion_aceptable(ip("11.1.2.3:80"), empresa));
}

TEST_CASE("Una IPv6 que lleva una IPv4 adentro se juzga por esa IPv4, y fec0::/10 no vale") {
  const ReglasDeEnlace nada{};
  ReglasDeEnlace esta_pc;
  esta_pc.permitir_esta_pc = true;
  ReglasDeEnlace casa;
  casa.redes = {ventrik::red::Subred{ip("192.168.1.0:1"), 24}};
  for (const char* mala :
       {"[::2]", "[::ff:ffff]", "[::e000:1]", "[::efff:ffff]", "[::ffff:ffff]", "[64:ff9b::]", "[64:ff9b::1]",
        "[64:ff9b::e000:1]", "[64:ff9b::ffff:ffff]", "[2002::1]", "[2002:1:203::1]", "[2002:e000:1::]",
        "[2002:ef00:1:ffff:ffff:ffff:ffff:ffff]", "[2002:ffff:ffff::1]", "[fec0::1]", "[fec0::]", "[feff::1]",
        "[fef0:1:2:3::4]", "[feff:ffff:ffff:ffff:ffff:ffff:ffff:ffff]", "[::808:808]:1023",
        "[2002:808:808::1]:1000"}) {
    CAPTURE(mala);
    CHECK_FALSE(es_direccion_aceptable(ip(mala), nada));
    CHECK_FALSE(es_direccion_aceptable(ip(mala), esta_pc));
    CHECK_FALSE(es_direccion_aceptable(ip(mala), casa));
  }
  for (const char* propia : {"[::7f00:1]", "[::7fff:ffff]", "[64:ff9b::7f00:1]", "[2002:7f00:1::1]",
                             "[2002:7f12:3456:ffff::]"}) {
    CAPTURE(propia);
    CHECK_FALSE(es_direccion_aceptable(ip(propia), nada));
    CHECK(es_direccion_aceptable(ip(propia), esta_pc));
    CHECK_FALSE(es_direccion_aceptable(ip(propia), casa));
  }
  for (const char* privada : {"[::a00:1]", "[::ac10:1]", "[::c0a8:10a]", "[::a9fe:101]", "[::6440:1]",
                              "[64:ff9b::a00:1]", "[64:ff9b::c0a8:10a]", "[2002:a00:1::1]", "[2002:c0a8:10a::]",
                              "[2002:6440:1:2:3:4:5:6]", "[2002:c0a8:20a::1]"}) {
    CAPTURE(privada);
    CHECK_FALSE(es_direccion_aceptable(ip(privada), nada));
    CHECK_FALSE(es_direccion_aceptable(ip(privada), esta_pc));
  }
  for (const char* adentro : {"[::c0a8:10a]", "[::c0a8:1ff]:9000", "[64:ff9b::c0a8:10a]", "[2002:c0a8:10a::1]",
                              "[2002:c0a8:1ff:ffff::]"}) {
    CAPTURE(adentro);
    CHECK(es_direccion_aceptable(ip(adentro), casa));
  }
  for (const char* afuera : {"[::c0a8:20a]", "[64:ff9b::c0a8:20a]", "[2002:c0a8:20a::1]", "[::a00:1]"}) {
    CAPTURE(afuera);
    CHECK_FALSE(es_direccion_aceptable(ip(afuera), casa));
  }
  for (const char* buena : {"[::808:808]", "[::100:0]", "[::dfff:ffff]", "[64:ff9b::808:808]",
                            "[64:ff9b:0:0:1::a00:1]", "[2002:808:808::1]",
                            "[2002:808:808:ffff:ffff:ffff:ffff:ffff]", "[2003:7f00:1::1]", "[2001:db8::7f00:1]",
                            "[fe00::1]", "[fe7f:ffff::1]", "[ff::1]", "[1::7f00:1]"}) {
    CAPTURE(buena);
    CHECK(es_direccion_aceptable(ip(buena), nada));
    CHECK(es_direccion_aceptable(ip(buena), esta_pc));
  }
  CHECK_FALSE(es_direccion_aceptable(ip("[::]"), esta_pc));
  CHECK_FALSE(es_direccion_aceptable(ip("[::1]"), nada));
  CHECK(es_direccion_aceptable(ip("[::1]"), esta_pc));
}

TEST_CASE("Los rangos reservados no valen nunca en un enlace: 240/4, 198.18/15, 192.0.0/24, Teredo y 64:ff9b:1::/48") {
  const ReglasDeEnlace nada{};
  ReglasDeEnlace todo;
  todo.permitir_esta_pc = true;
  todo.redes = {ventrik::red::Subred{ip("0.0.0.0:1"), 0}, ventrik::red::Subred{ip("[::]:1"), 0}};
  for (const char* mala :
       {"240.0.0.1", "250.1.2.3", "255.255.255.254", "198.18.0.1", "198.19.255.255", "192.0.0.1",
        "192.0.0.255:9000", "[::ffff:198.18.0.1]", "[::ffff:240.0.0.1]", "[::ffff:192.0.0.9]", "[::c612:1]",
        "[64:ff9b::c612:1]", "[2002:c612:1::1]", "[2002:f000:1::1]", "[2002:c000:1::1]", "[2001::1]",
        "[2001:0:4136:e378:8000:63bf:3fff:fdd2]", "[2001:0:ffff:ffff:ffff:ffff:ffff:ffff]", "[64:ff9b:1::1]",
        "[64:ff9b:1::808:808]", "[64:ff9b:1:ffff:ffff:ffff:ffff:ffff]"}) {
    CAPTURE(mala);
    CHECK_FALSE(es_direccion_aceptable(ip(mala), nada));
    CHECK_FALSE(es_direccion_aceptable(ip(mala), todo));
  }
  for (const char* buena :
       {"198.17.255.255", "198.20.0.0", "192.0.1.1", "191.255.255.255", "192.0.2.1", "203.0.113.7",
        "198.51.100.4", "223.255.255.255", "[::ffff:198.20.0.1]", "[2001:1::1]", "[2001:100::1]",
        "[2001:db8::1]", "[64:ff9b:2::1]", "[64:ff9b:0:0:1::a00:1]", "[64:ff9a:1::1]"}) {
    CAPTURE(buena);
    CHECK(es_direccion_aceptable(ip(buena), nada));
  }
}

TEST_CASE("Direcciones para invitar en comun: solo las marcadas, con el puerto pedido y sin repetir") {
  using ventrik::red::IpDePlaca;
  using ventrik::red::Placa;
  const auto dir = [](const char* texto) {
    const auto direccion = ventrik::red::leer_direccion(texto);
    REQUIRE(direccion);
    return *direccion;
  };
  Placa comun;
  comun.ips = {IpDePlaca{{dir("192.168.1.5:1"), 24}, true}, IpDePlaca{{dir("169.254.3.4:1"), 16}, false}};
  Placa zerotier;
  zerotier.tipo = ventrik::red::TipoDePlaca::zerotier;
  zerotier.ips = {IpDePlaca{{dir("10.147.17.9:1"), 24}, true}, IpDePlaca{{dir("192.168.1.5:9"), 24}, true}};
  const auto direcciones = ventrik::protocolo::direcciones_para_invitar({comun, zerotier}, 7712);
  CHECK(direcciones == std::vector<ventrik::red::Direccion>{dir("192.168.1.5:7712"), dir("10.147.17.9:7712")});
  CHECK(ventrik::protocolo::direcciones_para_invitar({}, 7712).empty());
  CHECK(ventrik::protocolo::direcciones_para_invitar({Placa{}}, 7712).empty());
}
