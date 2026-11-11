#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>

#include "common/red/red.h"
#include <doctest/doctest.h>

using ventrik::red::Direccion;
using ventrik::red::leer_direccion;
using namespace std::chrono_literals;

namespace {

constexpr std::uint32_t kLocal = 0x7F000001;

}  // namespace

TEST_CASE("Se leen direcciones IPv4 con y sin puerto") {
  CHECK(leer_direccion("192.168.0.10") == Direccion{0xC0A8000A, 7700});
  CHECK(leer_direccion("10.0.0.1:8000") == Direccion{0x0A000001, 8000});
  CHECK(leer_direccion("0.0.0.0:1") == Direccion{0, 1});
  CHECK(leer_direccion("255.255.255.255:65535") == Direccion{0xFFFFFFFF, 65535});
}

TEST_CASE("Las direcciones mal escritas no se aceptan") {
  for (const char* mala :
       {"", "1.2.3", "1.2.3.4.5", "256.1.1.1", "01.2.3.4", "1.2.3.4:", "1.2.3.4:0",
        "1.2.3.4:65536", "1.2.3.4:080", " 1.2.3.4", "1.2.3.4 ", "a.b.c.d", "1..2.3",
        "1.2.3.4:123456", "-1.2.3.4", "1.2.3.4:+80", "1.2.3.4::80"}) {
    CAPTURE(mala);
    CHECK_FALSE(leer_direccion(mala));
  }
}

TEST_CASE("Una dirección se escribe y se vuelve a leer igual") {
  const Direccion direccion{0xC0A8000A, 7700};
  CHECK(ventrik::red::a_texto(direccion) == "192.168.0.10:7700");
  CHECK(leer_direccion(ventrik::red::a_texto(direccion)) == direccion);
}

TEST_CASE("Se escucha en un puerto libre y se acepta una conexión") {
  const auto escucha = ventrik::red::escuchar(Direccion{kLocal, 0});
  REQUIRE(escucha.valido());
  const auto local = ventrik::red::direccion_local(escucha);
  REQUIRE(local);
  CHECK(local->puerto != 0);

  const auto programa = ventrik::red::conectar(*local, 2s);
  REQUIRE(programa.valido());
  REQUIRE(ventrik::red::esperar(escucha, true, false, 2s) == ventrik::red::Espera::lista);
  bool fallo = false;
  const auto aceptada = ventrik::red::aceptar(escucha, fallo);
  REQUIRE(aceptada);
  CHECK_FALSE(fallo);
  CHECK(aceptada->second.ipv4 == kLocal);
}

TEST_CASE("Conectar a un puerto cerrado falla sin quedarse esperando") {
  Direccion cerrado{kLocal, 0};
  {
    const auto escucha = ventrik::red::escuchar(Direccion{kLocal, 0});
    REQUIRE(escucha.valido());
    cerrado = *ventrik::red::direccion_local(escucha);
  }
  const auto inicio = std::chrono::steady_clock::now();
  CHECK_FALSE(ventrik::red::conectar(cerrado, 5s).valido());
  CHECK(std::chrono::steady_clock::now() - inicio < 4s);
}

TEST_CASE("UDP: ida y vuelta, y un puerto cerrado no rompe el socket") {
  using namespace ventrik::red;
  const auto a = abrir_udp({kLocal, 0});
  const auto b = abrir_udp({kLocal, 0});
  REQUIRE(a.valido());
  REQUIRE(b.valido());
  const Direccion dir_a = *direccion_local(a);
  const Direccion dir_b = *direccion_local(b);
  Direccion cerrado;
  {
    const auto c = abrir_udp({kLocal, 0});
    cerrado = *direccion_local(c);
  }
  const std::array<std::uint8_t, 3> datos = {1, 2, 3};
  std::array<std::uint8_t, 16> recibido{};
  CHECK(enviar_a(a, cerrado, datos));
  REQUIRE(enviar_a(a, dir_b, datos));
  REQUIRE(esperar(b, true, false, 2s) == Espera::lista);
  const auto en_b = recibir_de(b, recibido);
  REQUIRE(en_b);
  CHECK(en_b->largo == 3);
  CHECK(en_b->origen == dir_a);
  REQUIRE(enviar_a(b, dir_a, datos));
  REQUIRE(esperar(a, true, false, 2s) == Espera::lista);
  const auto en_a = recibir_de(a, recibido);
  REQUIRE(en_a);
  CHECK(en_a->largo == 3);
  CHECK_FALSE(recibir_de(a, recibido));
  const auto conectado = conectar_udp(dir_b);
  REQUIRE(conectado.valido());
  REQUIRE(enviar_a(conectado, dir_b, datos));
  REQUIRE(esperar(b, true, false, 2s) == Espera::lista);
  CHECK(recibir_de(b, recibido)->largo == 3);
  std::array<std::uint8_t, 2> chico{};
  REQUIRE(enviar_a(a, dir_b, datos));
  REQUIRE(esperar(b, true, false, 2s) == Espera::lista);
  CHECK(recibir_de(b, chico)->largo == 0);
}

TEST_CASE("La voz se marca como voz para la red y el socket sigue andando") {
  using namespace ventrik::red;
  const auto escucha = abrir_udp({kLocal, 0});
  REQUIRE(escucha.valido());
  const Direccion destino = *direccion_local(escucha);
  const auto voz = conectar_udp(destino);
  REQUIRE(voz.valido());
  const std::array<std::uint8_t, 3> datos = {1, 2, 3};
  std::array<std::uint8_t, 16> recibido{};
  const Direccion afuera{0xC0000201, 7700};
  const auto hacia_afuera = conectar_udp(afuera);
  REQUIRE(hacia_afuera.valido());
  for (int vuelta = 0; vuelta < 2; ++vuelta) {
    PrioridadDeVoz prioridad;
    PrioridadDeVoz otra;
    CHECK_FALSE(prioridad.marcar(voz, destino));
    MESSAGE("qWAVE hacia afuera: " << otra.marcar(hacia_afuera, afuera));
    REQUIRE(enviar_a(voz, destino, datos));
    REQUIRE(esperar(escucha, true, false, 2s) == Espera::lista);
    CHECK(recibir_de(escucha, recibido)->largo == 3);
    prioridad.soltar();
    REQUIRE(enviar_a(voz, destino, datos));
    REQUIRE(esperar(escucha, true, false, 2s) == Espera::lista);
    CHECK(recibir_de(escucha, recibido)->largo == 3);
  }
}

TEST_CASE("Una espera se corta enseguida cuando suena el despertador de cancelar") {
  const ventrik::red::Despertador cancelar;
  const auto escucha = ventrik::red::escuchar({kLocal, 0});
  REQUIRE(cancelar.ok());
  REQUIRE(escucha.valido());
  CHECK(ventrik::red::esperar(escucha, true, false, 10ms, &cancelar.socket()) ==
        ventrik::red::Espera::tiempo_vencido);
  cancelar.despertar();
  const auto antes = std::chrono::steady_clock::now();
  CHECK(ventrik::red::esperar(escucha, true, false, 5s, &cancelar.socket()) == ventrik::red::Espera::error);
  CHECK(std::chrono::steady_clock::now() - antes < 1s);
}

TEST_CASE("Ningún socket se hereda a los procesos hijos: el de escuchar, el aceptado, el conectado, el UDP y el del despertador") {
  const auto heredable = [](const ventrik::red::Socket& s) {
    DWORD banderas = 0;
    REQUIRE(GetHandleInformation(reinterpret_cast<HANDLE>(s.get()), &banderas) != 0);
    return (banderas & HANDLE_FLAG_INHERIT) != 0;
  };
  const auto escucha = ventrik::red::escuchar(Direccion{kLocal, 0});
  REQUIRE(escucha.valido());
  CHECK_FALSE(heredable(escucha));
  const auto local = ventrik::red::direccion_local(escucha);
  REQUIRE(local);
  const auto programa = ventrik::red::conectar(*local, 2s);
  REQUIRE(programa.valido());
  CHECK_FALSE(heredable(programa));
  REQUIRE(ventrik::red::esperar(escucha, true, false, 2s) == ventrik::red::Espera::lista);
  bool fallo = false;
  const auto aceptada = ventrik::red::aceptar(escucha, fallo);
  REQUIRE(aceptada);
  CHECK_FALSE(heredable(aceptada->first));
  const auto udp = ventrik::red::abrir_udp(Direccion{kLocal, 0});
  REQUIRE(udp.valido());
  CHECK_FALSE(heredable(udp));
  const ventrik::red::Despertador despertador;
  REQUIRE(despertador.socket().valido());
  CHECK_FALSE(heredable(despertador.socket()));
}

namespace {

using Bytes16 = std::array<std::uint8_t, 16>;

Bytes16 bytes16(std::initializer_list<int> valores) {
  Bytes16 bytes{};
  std::size_t i = 0;
  for (const int valor : valores) {
    bytes[i++] = static_cast<std::uint8_t>(valor);
  }
  return bytes;
}

Direccion v6(const char* texto) {
  const auto leida = leer_direccion(texto);
  REQUIRE(leida);
  REQUIRE(leida->familia == ventrik::red::Familia::ipv6);
  return *leida;
}

}  // namespace

TEST_CASE("Las IPv6 se leen y se escriben como dice RFC 5952") {
  const std::pair<const char*, const char*> casos[] = {
      {"::", "::"},
      {"0:0:0:0:0:0:0:0", "::"},
      {"::1", "::1"},
      {"0:0:0:0:0:0:0:1", "::1"},
      {"1::", "1::"},
      {"1:0:0:0:0:0:0:0", "1::"},
      {"2001:db8::1", "2001:db8::1"},
      {"2001:DB8:0:0:0:0:0:1", "2001:db8::1"},
      {"2001:0db8:0000:0000:0000:0000:0000:0001", "2001:db8::1"},
      {"2001:db8:0:1:1:1:1:1", "2001:db8:0:1:1:1:1:1"},
      {"2001:db8:0:0:1:0:0:1", "2001:db8::1:0:0:1"},
      {"2001:0:0:1:0:0:0:1", "2001:0:0:1::1"},
      {"1:2:3:4:5:6:7:8", "1:2:3:4:5:6:7:8"},
      {"1:2:3:4:5:6:7::", "1:2:3:4:5:6:7:0"},
      {"::2:3:4:5:6:7:8", "0:2:3:4:5:6:7:8"},
      {"fe80::", "fe80::"},
      {"FE80::ABCD:ef01", "fe80::abcd:ef01"},
      {"ffff:ffff:ffff:ffff:ffff:ffff:ffff:ffff", "ffff:ffff:ffff:ffff:ffff:ffff:ffff:ffff"},
      {"::ffff:1.2.3.4", "::ffff:1.2.3.4"},
      {"::FFFF:192.168.0.10", "::ffff:192.168.0.10"},
      {"0:0:0:0:0:ffff:102:304", "::ffff:1.2.3.4"},
      {"::ffff:0:1", "::ffff:0.0.0.1"},
      {"::fffe:102:304", "::fffe:102:304"},
  };
  for (const auto& caso : casos) {
    CAPTURE(caso.first);
    const auto bytes = ventrik::red::leer_ipv6(caso.first);
    REQUIRE(bytes);
    CHECK(ventrik::red::ipv6_a_texto(*bytes) == caso.second);
    CHECK(ventrik::red::leer_ipv6(ventrik::red::ipv6_a_texto(*bytes)) == bytes);
  }
  CHECK(ventrik::red::leer_ipv6("::1") == bytes16({0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1}));
  CHECK(ventrik::red::leer_ipv6("2001:db8::ff00:42") ==
        bytes16({0x20, 0x01, 0x0d, 0xb8, 0, 0, 0, 0, 0, 0, 0, 0, 0xff, 0x00, 0x00, 0x42}));
  CHECK(ventrik::red::leer_ipv6("::ffff:1.2.3.4") ==
        bytes16({0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0xff, 0xff, 1, 2, 3, 4}));
}

TEST_CASE("Las IPv6 mal escritas no se aceptan") {
  for (const char* mala :
       {"", ":", ":::", "1:::2", "1::2::3", ":1::", "::1:", "1::2:", ":1:2:3:4:5:6:7:8", "1:2:3:4:5:6:7",
        "1:2:3:4:5:6:7:8:9", "1:2:3:4:5:6:7:8::", "::1:2:3:4:5:6:7:8", "1:2:3:4::5:6:7:8", "12345::", "g::",
        "::g", "0x1::", "::-1", "::+1", " ::1", "::1 ", "[::1]", "::1%1", "1.2.3.4", "::1.2.3.4",
        "1:2:3:4:5:6:1.2.3.4", "::ffff:1.2.3", "::ffff:1.2.3.4.5", "::ffff:256.1.1.1", "::ffff:01.2.3.4",
        "::ffff:1.2.3.4:5", "::ffff:1.2.3.4::", "1.2.3.4::", "::ffff::1.2.3.4", "::fffff:1.2.3.4",
        "fe80:::1", "1:2:3:4:5:6:7:8:"}) {
    CAPTURE(mala);
    CHECK_FALSE(ventrik::red::leer_ipv6(mala));
  }
  CHECK_FALSE(ventrik::red::leer_ipv6(std::string_view("::1\0", 4)));
  CHECK_FALSE(ventrik::red::leer_ipv6(std::string(200, ':')));
  CHECK_FALSE(ventrik::red::leer_ipv6(std::string(5000, '1')));
}

TEST_CASE("Las direcciones IPv6 van entre corchetes, con puerto y zona") {
  const Direccion uno = v6("[::1]");
  CHECK(uno.ipv6 == bytes16({0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1}));
  CHECK(uno.puerto == ventrik::red::kPuertoPredeterminado);
  CHECK(uno.zona == 0);
  CHECK(uno.ipv4 == 0);
  CHECK(ventrik::red::a_texto(uno) == "[::1]:7700");

  const Direccion con_puerto = v6("[2001:DB8::1]:8000");
  CHECK(con_puerto.puerto == 8000);
  CHECK(ventrik::red::a_texto(con_puerto) == "[2001:db8::1]:8000");

  const Direccion con_zona = v6("[fe80::1%3]:7700");
  CHECK(con_zona.zona == 3);
  CHECK(ventrik::red::a_texto(con_zona) == "[fe80::1%3]:7700");
  CHECK(v6("[fe80::1%12]").zona == 12);
  CHECK(v6("[fe80::1%999999999]:1").zona == 999999999);

  const Direccion mapeada = v6("[::ffff:1.2.3.4]:9000");
  CHECK(ventrik::red::a_texto(mapeada) == "[::ffff:1.2.3.4]:9000");

  for (const Direccion& direccion : {uno, con_puerto, con_zona, mapeada}) {
    CAPTURE(ventrik::red::a_texto(direccion));
    CHECK(leer_direccion(ventrik::red::a_texto(direccion)) == direccion);
  }
  CHECK(ventrik::red::a_texto(Direccion{0xC0A8000A, 7700}) == "192.168.0.10:7700");
}

TEST_CASE("Las direcciones IPv6 mal escritas no se aceptan") {
  for (const char* mala :
       {"[]", "[::1", "::1]", "::1", "[::1]:", "[::1]:0", "[::1]:65536", "[::1]:080", "[::1]:+80", "[::1]8000",
        "[::1]:8000:1", "[::1] ", " [::1]", "[ ::1]", "[::1 ]", "[::1%]", "[::1%0]", "[::1%01]", "[::1%a]",
        "[::1%-1]", "[::1%1000000000]", "[::1%1%2]", "[%1]", "[1.2.3.4]", "[1.2.3.4]:80", "[[::1]]", "[::1]]",
        "[:::1]", "[::1]:123456", "[::1]%1", "fe80::1%3"}) {
    CAPTURE(mala);
    CHECK_FALSE(leer_direccion(mala));
  }
}

TEST_CASE("Igualdad, misma IP, clave de IP y la IPv4 dentro de una IPv6") {
  const Direccion v4{0x01020304, 7700};
  const Direccion mapeada = v6("[::ffff:1.2.3.4]:7700");
  CHECK(v4 != mapeada);
  CHECK_FALSE(v4 == mapeada);
  CHECK(ventrik::red::misma_ip(v4, mapeada));
  CHECK(ventrik::red::misma_ip(mapeada, v4));
  CHECK(ventrik::red::normalizada(mapeada) == v4);
  CHECK(ventrik::red::normalizada(mapeada).familia == ventrik::red::Familia::ipv4);
  CHECK(ventrik::red::normalizada(v4) == v4);
  CHECK(ventrik::red::normalizada(v6("[2001:db8::1]:5")) == v6("[2001:db8::1]:5"));
  CHECK(ventrik::red::normalizada(v6("[fe80::1%3]")) == v6("[fe80::1%3]"));

  const auto clave = bytes16({0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0xff, 0xff, 1, 2, 3, 4});
  CHECK(ventrik::red::clave_de_ip(v4) == clave);
  CHECK(ventrik::red::clave_de_ip(mapeada) == clave);
  CHECK(ventrik::red::clave_de_ip(Direccion{0x01020304, 9}) == clave);
  CHECK(ventrik::red::clave_de_ip(v6("[2001:db8::1%4]:80")) == *ventrik::red::leer_ipv6("2001:db8::1"));

  const Direccion otro_puerto{0x01020304, 8000};
  CHECK(v4 != otro_puerto);
  CHECK(ventrik::red::misma_ip(v4, otro_puerto));
  CHECK_FALSE(ventrik::red::misma_ip(v4, Direccion{0x01020305, 7700}));

  Direccion con_sobras = v4;
  con_sobras.ipv6[0] = 9;
  con_sobras.zona = 5;
  CHECK(con_sobras == v4);
  CHECK(ventrik::red::misma_ip(con_sobras, v4));

  CHECK(v6("[fe80::1%3]") != v6("[fe80::1%4]"));
  CHECK_FALSE(ventrik::red::misma_ip(v6("[fe80::1%3]"), v6("[fe80::1%4]")));
  CHECK(v6("[fe80::1%3]:1") != v6("[fe80::1%3]:2"));
  CHECK(ventrik::red::misma_ip(v6("[fe80::1%3]:1"), v6("[fe80::1%3]:2")));
  CHECK(v6("[2001:db8::1]") == v6("[2001:0db8:0:0:0:0:0:1]"));
  CHECK_FALSE(ventrik::red::misma_ip(v6("[2001:db8::1]"), v6("[2001:db8::2]")));

  const Direccion cero_v4{0, 7700};
  const Direccion cero_v6 = v6("[::]");
  CHECK(cero_v4 != cero_v6);
  CHECK_FALSE(ventrik::red::misma_ip(cero_v4, cero_v6));
}

TEST_CASE("Una dirección está o no en una subred, por familia y por prefijo") {
  using ventrik::red::en_la_subred;
  using ventrik::red::Subred;
  const Subred casa{Direccion{0xC0A80000, 0}, 16};
  CHECK(en_la_subred(Direccion{0xC0A80506, 7700}, casa));
  CHECK(en_la_subred(Direccion{0xC0A8FFFF, 1}, casa));
  CHECK_FALSE(en_la_subred(Direccion{0xC0A90001, 7700}, casa));
  CHECK(en_la_subred(v6("[::ffff:192.168.1.1]"), casa));
  CHECK_FALSE(en_la_subred(v6("[::ffff:192.169.1.1]"), casa));
  CHECK_FALSE(en_la_subred(v6("[2001:db8::1]"), casa));

  CHECK(en_la_subred(Direccion{0x0A000001, 1}, Subred{Direccion{0xAC100000, 0}, 0}));
  CHECK_FALSE(en_la_subred(v6("[::1]"), Subred{Direccion{0, 0}, 0}));
  CHECK(en_la_subred(Direccion{0x0A000001, 1}, Subred{Direccion{0x0A000001, 9}, 32}));
  CHECK_FALSE(en_la_subred(Direccion{0x0A000002, 1}, Subred{Direccion{0x0A000001, 9}, 32}));
  CHECK_FALSE(en_la_subred(Direccion{0x0A000001, 1}, Subred{Direccion{0x0A000001, 9}, 33}));
  CHECK(en_la_subred(Direccion{0x64400001, 1}, Subred{Direccion{0x64400000, 0}, 10}));
  CHECK(en_la_subred(Direccion{0x647FFFFF, 1}, Subred{Direccion{0x64400000, 0}, 10}));
  CHECK_FALSE(en_la_subred(Direccion{0x64800000, 1}, Subred{Direccion{0x64400000, 0}, 10}));

  const Subred enlace{v6("[fe80::]"), 10};
  CHECK(en_la_subred(v6("[fe80::1%3]"), enlace));
  CHECK(en_la_subred(v6("[febf:ffff::1]"), enlace));
  CHECK_FALSE(en_la_subred(v6("[fec0::1]"), enlace));
  CHECK_FALSE(en_la_subred(Direccion{0xFE800000, 1}, enlace));
  const Subred unica{v6("[fc00::]"), 7};
  CHECK(en_la_subred(v6("[fd12:3456::1]"), unica));
  CHECK_FALSE(en_la_subred(v6("[fe00::1]"), unica));
  const Subred documentacion{v6("[2001:db8::]"), 32};
  CHECK(en_la_subred(v6("[2001:db8:ffff:ffff::1]:9"), documentacion));
  CHECK_FALSE(en_la_subred(v6("[2001:db9::]"), documentacion));
  CHECK(en_la_subred(v6("[2001:db8::7]"), Subred{v6("[2001:db8::7]"), 128}));
  CHECK_FALSE(en_la_subred(v6("[2001:db8::8]"), Subred{v6("[2001:db8::7]"), 128}));
  CHECK_FALSE(en_la_subred(v6("[2001:db8::7]"), Subred{v6("[2001:db8::7]"), 129}));
  CHECK_FALSE(en_la_subred(v6("[2001:db8::7]"), Subred{v6("[2001:db8::7]"), 255}));
  CHECK(en_la_subred(v6("[2001:db8::7]"), Subred{v6("[::]"), 0}));
}

namespace {
Direccion ipv6_local(std::uint16_t puerto) {
  Direccion direccion;
  direccion.familia = ventrik::red::Familia::ipv6;
  direccion.ipv6[15] = 1;
  direccion.puerto = puerto;
  return direccion;
}
}

TEST_CASE("Los sockets andan por IPv6 en ::1: escuchar, aceptar, conectar y UDP") {
  using namespace ventrik::red;
  const auto escucha = escuchar(ipv6_local(0));
  REQUIRE(escucha.valido());
  const auto local = direccion_local(escucha);
  REQUIRE(local);
  CHECK(local->familia == Familia::ipv6);
  CHECK(local->ipv6 == ipv6_local(0).ipv6);
  CHECK(local->puerto != 0);
  const auto programa = conectar(*local, 2s);
  REQUIRE(programa.valido());
  REQUIRE(esperar(escucha, true, false, 2s) == Espera::lista);
  bool fallo = false;
  const auto aceptada = aceptar(escucha, fallo);
  REQUIRE(aceptada);
  CHECK_FALSE(fallo);
  CHECK(aceptada->second.familia == Familia::ipv6);
  CHECK(aceptada->second.ipv6 == ipv6_local(0).ipv6);
  CHECK(aceptada->second.puerto == direccion_local(programa)->puerto);

  const auto a = abrir_udp(ipv6_local(0));
  const auto b = abrir_udp(ipv6_local(0));
  REQUIRE(a.valido());
  REQUIRE(b.valido());
  const Direccion dir_a = *direccion_local(a);
  const Direccion dir_b = *direccion_local(b);
  CHECK(dir_b.familia == Familia::ipv6);
  const std::array<std::uint8_t, 3> datos = {1, 2, 3};
  std::array<std::uint8_t, 16> recibido{};
  REQUIRE(enviar_a(a, dir_b, datos));
  REQUIRE(esperar(b, true, false, 2s) == Espera::lista);
  const auto en_b = recibir_de(b, recibido);
  REQUIRE(en_b);
  CHECK(en_b->largo == 3);
  CHECK(en_b->origen == dir_a);
  const auto conectado = conectar_udp(dir_b);
  REQUIRE(conectado.valido());
  REQUIRE(enviar_a(conectado, dir_b, datos));
  REQUIRE(esperar(b, true, false, 2s) == Espera::lista);
  CHECK(recibir_de(b, recibido)->largo == 3);
  PrioridadDeVoz prioridad;
  MESSAGE("qWAVE por IPv6: " << prioridad.marcar(conectado, dir_b));
  REQUIRE(enviar_a(conectado, dir_b, datos));
  REQUIRE(esperar(b, true, false, 2s) == Espera::lista);
  CHECK(recibir_de(b, recibido)->largo == 3);
}

TEST_CASE("Un socket IPv6 es solo IPv6 (IPV6_V6ONLY prendido), el de escuchar y el UDP") {
  using namespace ventrik::red;
  const auto escucha = escuchar(ipv6_local(0));
  const auto udp = abrir_udp(ipv6_local(0));
  REQUIRE(escucha.valido());
  REQUIRE(udp.valido());
  for (const Socket* cual : {&escucha, &udp}) {
    DWORD solo = 0;
    int largo = sizeof(solo);
    REQUIRE(getsockopt(static_cast<SOCKET>(cual->get()), IPPROTO_IPV6, IPV6_V6ONLY,
                       reinterpret_cast<char*>(&solo), &largo) == 0);
    CHECK(solo == 1);
  }
}

TEST_CASE("Mezclar familias falla sin romper nada") {
  using namespace ventrik::red;
  const auto udp = abrir_udp(Direccion{kLocal, 0});
  REQUIRE(udp.valido());
  const auto propia = direccion_local(udp);
  REQUIRE(propia);
  const std::array<std::uint8_t, 3> datos = {1, 2, 3};
  CHECK_FALSE(enviar_a(udp, ipv6_local(9), datos));
  const Direccion origen4{kLocal, 0};
  CHECK_FALSE(conectar(ipv6_local(9), 200ms, nullptr, &origen4).valido());
  CHECK_FALSE(conectar_udp(ipv6_local(9), &origen4).valido());
  const Direccion origen6 = ipv6_local(0);
  CHECK_FALSE(conectar(*propia, 200ms, nullptr, &origen6).valido());
  CHECK(enviar_a(udp, *propia, datos));
  REQUIRE(esperar(udp, true, false, 2s) == Espera::lista);
  std::array<std::uint8_t, 16> recibido{};
  const auto llegada = recibir_de(udp, recibido);
  REQUIRE(llegada);
  CHECK(llegada->largo == 3);
  CHECK(llegada->origen == *propia);
}

TEST_CASE("Conectar a alguna: si la primera no contesta, a los 300 ms prueba la siguiente y gana esa") {
  using namespace ventrik::red;
  Direccion cerrada6 = ipv6_local(0);
  {
    const auto escucha = escuchar(ipv6_local(0));
    REQUIRE(escucha.valido());
    cerrada6 = *direccion_local(escucha);
  }
  const auto escucha4 = escuchar(Direccion{kLocal, 0});
  REQUIRE(escucha4.valido());
  const Direccion abierta4 = *direccion_local(escucha4);
  const std::array<Direccion, 2> destinos = {cerrada6, abierta4};
  const auto inicio = std::chrono::steady_clock::now();
  const auto ganador = conectar_a_alguna(destinos, 5s);
  REQUIRE(ganador);
  CHECK(std::chrono::steady_clock::now() - inicio < 900ms);
  CHECK(ganador->destino == abierta4);
  CHECK(ganador->socket.valido());
  REQUIRE(esperar(escucha4, true, false, 2s) == Espera::lista);
  bool fallo = false;
  CHECK(aceptar(escucha4, fallo));
}

TEST_CASE("Conectar a alguna: la primera que anda gana sin esperar y la otra ni arranca") {
  using namespace ventrik::red;
  const auto escucha6 = escuchar(ipv6_local(0));
  const auto escucha4 = escuchar(Direccion{kLocal, 0});
  REQUIRE(escucha6.valido());
  REQUIRE(escucha4.valido());
  const std::array<Direccion, 2> destinos = {*direccion_local(escucha6), *direccion_local(escucha4)};
  const auto ganador = conectar_a_alguna(destinos, 5s);
  REQUIRE(ganador);
  CHECK(ganador->destino == destinos[0]);
  CHECK(esperar(escucha6, true, false, 2s) == Espera::lista);
  CHECK(esperar(escucha4, true, false, 500ms) == Espera::tiempo_vencido);
}

TEST_CASE("Conectar a alguna: con origen se saltean las de otra familia") {
  using namespace ventrik::red;
  const auto escucha6 = escuchar(ipv6_local(0));
  const auto escucha4 = escuchar(Direccion{kLocal, 0});
  REQUIRE(escucha6.valido());
  REQUIRE(escucha4.valido());
  const std::array<Direccion, 2> destinos = {*direccion_local(escucha6), *direccion_local(escucha4)};
  const Direccion origen{kLocal, 0};
  const auto inicio = std::chrono::steady_clock::now();
  const auto ganador = conectar_a_alguna(destinos, 5s, nullptr, &origen);
  REQUIRE(ganador);
  CHECK(std::chrono::steady_clock::now() - inicio < 250ms);
  CHECK(ganador->destino == destinos[1]);
  CHECK(esperar(escucha6, true, false, 300ms) == Espera::tiempo_vencido);
  CHECK_FALSE(conectar_a_alguna(gsl::span<const Direccion>(destinos.data(), 1), 1s, nullptr, &origen));
}

TEST_CASE("Conectar a alguna: todas cerradas, ninguna o cancelada da nada, sin quedarse esperando") {
  using namespace ventrik::red;
  Direccion cerrada6 = ipv6_local(0);
  Direccion cerrada4{kLocal, 0};
  {
    const auto escucha6 = escuchar(ipv6_local(0));
    const auto escucha4 = escuchar(Direccion{kLocal, 0});
    REQUIRE(escucha6.valido());
    REQUIRE(escucha4.valido());
    cerrada6 = *direccion_local(escucha6);
    cerrada4 = *direccion_local(escucha4);
  }
  const std::array<Direccion, 2> cerradas = {cerrada6, cerrada4};
  const auto inicio = std::chrono::steady_clock::now();
  CHECK_FALSE(conectar_a_alguna(cerradas, 10s));
  CHECK(std::chrono::steady_clock::now() - inicio < 5s);
  CHECK_FALSE(conectar_a_alguna({}, 1s));

  const auto escucha4 = escuchar(Direccion{kLocal, 0});
  REQUIRE(escucha4.valido());
  const std::array<Direccion, 1> abierta = {*direccion_local(escucha4)};
  const auto cancelar = abrir_udp(Direccion{kLocal, 0});
  REQUIRE(cancelar.valido());
  const std::array<std::uint8_t, 1> dato = {1};
  REQUIRE(enviar_a(cancelar, *direccion_local(cancelar), dato));
  REQUIRE(esperar(cancelar, true, false, 2s) == Espera::lista);
  CHECK_FALSE(conectar_a_alguna(abierta, 5s, &cancelar));
}

TEST_CASE("Resolver un nombre da sus IP con el puerto, y los nombres raros dan nada") {
  using namespace ventrik::red;
  const auto locales = resolver("localhost", 7790);
  REQUIRE_FALSE(locales.empty());
  CHECK(locales.size() <= 8);
  for (const auto& direccion : locales) {
    CHECK(direccion.puerto == 7790);
    CHECK((direccion == Direccion{kLocal, 7790} || direccion == ipv6_local(7790)));
  }
  for (std::size_t i = 0; i < locales.size(); ++i) {
    for (std::size_t j = i + 1; j < locales.size(); ++j) {
      CHECK(locales[i] != locales[j]);
    }
  }
  const auto numerica = resolver("127.0.0.1", 80);
  REQUIRE(numerica.size() == 1);
  CHECK(numerica[0] == Direccion{kLocal, 80});
  for (const std::string& raro : {std::string(), std::string("a b"), std::string("x:80"), std::string("::1"),
                                  std::string("a\x00" "b", 3), std::string("\xC3\xB1" "and\xC3\xBA.com"),
                                  std::string(254, 'a'), std::string("[::1]")}) {
    CAPTURE(raro);
    CHECK(resolver(raro, 80).empty());
  }
}


TEST_CASE("La lista de placas no se rompe y da datos sanos") {
  using namespace ventrik::red;
  const auto lista = placas();
  MESSAGE("placas: " << lista.size());
  CHECK(lista.size() <= 32);
  for (const auto& placa : lista) {
    CAPTURE(placa.nombre);
    CHECK_FALSE(placa.id.empty());
    CHECK(placa.id.size() <= 64);
    CHECK(placa.nombre.size() <= 64);
    CHECK_FALSE(placa.ips.empty());
    CHECK(placa.ips.size() <= 16);
    for (const auto& ip : placa.ips) {
      const Direccion& direccion = ip.red.direccion;
      CHECK(direccion.puerto == 0);
      if (direccion.familia == Familia::ipv4) {
        CHECK(ip.red.prefijo <= 32);
        CHECK((direccion.ipv4 >> 24) != 127);
        if ((direccion.ipv4 >> 16) == 0xA9FE) {
          CHECK_FALSE(ip.para_invitar);
        }
      } else {
        CHECK(ip.red.prefijo <= 128);
        CHECK(direccion != ipv6_local(0));
        if (direccion.ipv6[0] == 0xFE && (direccion.ipv6[1] & 0xC0) == 0x80) {
          CHECK_FALSE(ip.para_invitar);
        }
      }
    }
  }
}

TEST_CASE("La cabecera de conectar sin esperar") {
  using ventrik::red::Conectando;
  static_assert(std::is_same_v<decltype(ventrik::red::empezar_a_conectar(std::declval<const Direccion&>())),
                               ventrik::red::Socket>);
  static_assert(std::is_same_v<decltype(ventrik::red::revisar_conexion(std::declval<const ventrik::red::Socket&>())),
                               Conectando>);
  CHECK(Conectando::esperar != Conectando::listo);
  CHECK(Conectando::listo != Conectando::fallo);
}

TEST_CASE("Conectar sin esperar llega a un puerto abierto y falla en uno cerrado") {
  using ventrik::red::Conectando;
  const auto escucha = ventrik::red::escuchar(Direccion{kLocal, 0});
  REQUIRE(escucha.valido());
  const auto local = ventrik::red::direccion_local(escucha);
  REQUIRE(local);

  const auto antes = std::chrono::steady_clock::now();
  const auto socket = ventrik::red::empezar_a_conectar(*local);
  REQUIRE(socket.valido());
  CHECK(std::chrono::steady_clock::now() - antes < 500ms);
  Conectando estado = Conectando::esperar;
  for (int i = 0; i < 200 && estado == Conectando::esperar; ++i) {
    estado = ventrik::red::revisar_conexion(socket);
    if (estado == Conectando::esperar) Sleep(10);
  }
  CHECK(estado == Conectando::listo);
  REQUIRE(ventrik::red::esperar(escucha, true, false, 2s) == ventrik::red::Espera::lista);
  bool fallo = false;
  CHECK(ventrik::red::aceptar(escucha, fallo));

  Direccion cerrada = *local;
  {
    const auto otra = ventrik::red::escuchar(Direccion{kLocal, 0});
    REQUIRE(otra.valido());
    cerrada = *ventrik::red::direccion_local(otra);
  }
  const auto rechazado = ventrik::red::empezar_a_conectar(cerrada);
  Conectando final = rechazado.valido() ? Conectando::esperar : Conectando::fallo;
  for (int i = 0; i < 400 && final == Conectando::esperar; ++i) {
    final = ventrik::red::revisar_conexion(rechazado);
    if (final == Conectando::esperar) Sleep(10);
  }
  CHECK(final == Conectando::fallo);

  CHECK_FALSE(ventrik::red::empezar_a_conectar(Direccion{kLocal, 0}).valido());
  CHECK(ventrik::red::revisar_conexion(ventrik::red::Socket()) == Conectando::fallo);
}
