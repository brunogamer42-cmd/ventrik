#include <chrono>
#include <cstdint>

#include "server/proteccion.h"
#include <doctest/doctest.h>

using namespace std::chrono_literals;
using ventrik::servidor::Decision;
using ventrik::servidor::OpcionesProteccion;
using ventrik::servidor::Proteccion;

namespace {

constexpr std::uint32_t kUna = 0x0A000001;
constexpr std::uint32_t kOtra = 0x0A000002;

ventrik::red::Direccion cuatro(std::uint32_t ip) {
  return ventrik::red::Direccion{ip, 0};
}

const ventrik::servidor::Instante kInicio = ventrik::servidor::Instante{} + 1000s;

OpcionesProteccion chicas() {
  OpcionesProteccion opciones;
  opciones.rafaga_por_ip = 3;
  opciones.conexiones_por_segundo_por_ip = 1;
  opciones.rafaga_total = 100;
  opciones.saludos_por_segundo_total = 100;
  opciones.fallas_para_bloquear = 3;
  opciones.ventana_de_fallas = 60s;
  opciones.tiempo_de_bloqueo = 300s;
  opciones.silencio_entre_avisos = 30s;
  return opciones;
}

}  // namespace

TEST_CASE("Cada IP tiene una ráfaga de conexiones y después un ritmo") {
  Proteccion proteccion(chicas());
  for (int i = 0; i < 3; ++i) {
    CHECK(proteccion.nueva_conexion(cuatro(kUna), kInicio).decision == Decision::aceptar);
  }
  CHECK(proteccion.nueva_conexion(cuatro(kUna), kInicio).decision == Decision::demasiado_rapido);
  CHECK(proteccion.nueva_conexion(cuatro(kOtra), kInicio).decision == Decision::aceptar);
  CHECK(proteccion.nueva_conexion(cuatro(kUna), kInicio + 1s).decision == Decision::aceptar);
  CHECK(proteccion.nueva_conexion(cuatro(kUna), kInicio + 1s).decision == Decision::demasiado_rapido);
}

TEST_CASE("Una IP que falla seguido queda bloqueada un rato") {
  Proteccion proteccion(chicas());
  CHECK_FALSE(proteccion.fallo(cuatro(kUna), kInicio));
  CHECK_FALSE(proteccion.fallo(cuatro(kUna), kInicio + 1s));
  CHECK(proteccion.fallo(cuatro(kUna), kInicio + 2s));
  CHECK(proteccion.nueva_conexion(cuatro(kUna), kInicio + 10s).decision == Decision::bloqueada);
  CHECK(proteccion.nueva_conexion(cuatro(kOtra), kInicio + 10s).decision == Decision::aceptar);
  CHECK(proteccion.nueva_conexion(cuatro(kUna), kInicio + 2s + 301s).decision == Decision::aceptar);
}

TEST_CASE("Las fallas espaciadas no bloquean") {
  Proteccion proteccion(chicas());
  CHECK_FALSE(proteccion.fallo(cuatro(kUna), kInicio));
  CHECK_FALSE(proteccion.fallo(cuatro(kUna), kInicio + 1s));
  CHECK_FALSE(proteccion.fallo(cuatro(kUna), kInicio + 120s));
  CHECK_FALSE(proteccion.fallo(cuatro(kUna), kInicio + 121s));
  CHECK(proteccion.nueva_conexion(cuatro(kUna), kInicio + 122s).decision == Decision::aceptar);
}

TEST_CASE("Un saludo bueno entre medio no borra las fallas") {
  Proteccion proteccion(chicas());
  CHECK_FALSE(proteccion.fallo(cuatro(kUna), kInicio));
  CHECK_FALSE(proteccion.fallo(cuatro(kUna), kInicio + 1s));
  proteccion.saludo_completo(cuatro(kUna), kInicio + 2s);
  CHECK(proteccion.fallo(cuatro(kUna), kInicio + 3s));
}

TEST_CASE("Hay un tope de saludos por segundo para todas las IP juntas") {
  OpcionesProteccion opciones = chicas();
  opciones.rafaga_total = 2;
  opciones.saludos_por_segundo_total = 1;
  Proteccion proteccion(opciones);
  CHECK(proteccion.empezar_saludo(cuatro(1), kInicio).decision == Decision::aceptar);
  CHECK(proteccion.empezar_saludo(cuatro(2), kInicio).decision == Decision::aceptar);
  CHECK(proteccion.empezar_saludo(cuatro(3), kInicio).decision == Decision::ocupado);
  CHECK(proteccion.empezar_saludo(cuatro(4), kInicio + 1s).decision == Decision::aceptar);
}

OpcionesProteccion casi_sin_turnos() {
  OpcionesProteccion opciones = chicas();
  opciones.rafaga_total = 1;
  opciones.saludos_por_segundo_total = 0.001;
  opciones.rafaga_reserva = 1;
  opciones.reserva_por_segundo = 0.001;
  return opciones;
}

TEST_CASE("Las IP que ya saludaron bien tienen una reserva, pero con techo") {
  Proteccion proteccion(casi_sin_turnos());
  proteccion.saludo_completo(cuatro(kUna), kInicio);
  CHECK(proteccion.empezar_saludo(cuatro(kOtra), kInicio).decision == Decision::aceptar);
  CHECK(proteccion.empezar_saludo(cuatro(kOtra), kInicio).decision == Decision::ocupado);
  CHECK(proteccion.empezar_saludo(cuatro(kUna), kInicio).decision == Decision::aceptar);
  CHECK(proteccion.empezar_saludo(cuatro(kUna), kInicio).decision == Decision::ocupado);
}

TEST_CASE("Ser conocida dura un día y se pierde con una falla") {
  Proteccion proteccion(casi_sin_turnos());
  proteccion.saludo_completo(cuatro(kUna), kInicio);
  proteccion.saludo_completo(cuatro(kOtra), kInicio);
  CHECK(proteccion.empezar_saludo(cuatro(3), kInicio).decision == Decision::aceptar);
  proteccion.fallo(cuatro(kOtra), kInicio);
  CHECK(proteccion.empezar_saludo(cuatro(kOtra), kInicio).decision == Decision::ocupado);
  CHECK(proteccion.empezar_saludo(cuatro(4), kInicio + 25h).decision == Decision::aceptar);
  CHECK(proteccion.empezar_saludo(cuatro(kUna), kInicio + 25h).decision == Decision::ocupado);
  CHECK(proteccion.conocida(cuatro(kUna), kInicio + 23h));
  CHECK_FALSE(proteccion.conocida(cuatro(kUna), kInicio + 25h));
  CHECK_FALSE(proteccion.conocida(cuatro(kOtra), kInicio));
  CHECK_FALSE(proteccion.conocida(cuatro(9), kInicio));
}

TEST_CASE("Con la memoria llena, se olvidan primero las IP desconocidas") {
  OpcionesProteccion opciones = casi_sin_turnos();
  opciones.ips_recordadas = 3;
  Proteccion proteccion(opciones);
  proteccion.saludo_completo(cuatro(kUna), kInicio);
  proteccion.nueva_conexion(cuatro(2), kInicio);
  proteccion.nueva_conexion(cuatro(3), kInicio);
  proteccion.nueva_conexion(cuatro(4), kInicio + 1s);
  CHECK(proteccion.empezar_saludo(cuatro(5), kInicio + 1s).decision == Decision::aceptar);
  CHECK(proteccion.empezar_saludo(cuatro(kUna), kInicio + 1s).decision == Decision::aceptar);
}

TEST_CASE("Durante un ataque, cada IP se avisa una vez cada tanto") {
  Proteccion proteccion(chicas());
  for (int i = 0; i < 3; ++i) {
    proteccion.nueva_conexion(cuatro(kUna), kInicio);
  }
  CHECK(proteccion.nueva_conexion(cuatro(kUna), kInicio).avisar);
  CHECK_FALSE(proteccion.nueva_conexion(cuatro(kUna), kInicio).avisar);
  CHECK_FALSE(proteccion.nueva_conexion(cuatro(kUna), kInicio + 500ms).avisar);
  for (int i = 0; i < 40; ++i) {
    proteccion.nueva_conexion(cuatro(kUna), kInicio + 31s);
  }
  CHECK_FALSE(proteccion.nueva_conexion(cuatro(kUna), kInicio + 31s).avisar);
}

TEST_CASE("La memoria de IPs tiene techo, aunque ataquen miles") {
  OpcionesProteccion opciones = chicas();
  opciones.ips_recordadas = 100;
  Proteccion proteccion(opciones);
  for (std::uint32_t ip = 1; ip <= 10000; ++ip) {
    proteccion.nueva_conexion(cuatro(ip), kInicio);
    CHECK(proteccion.ips_recordadas() <= 100);
  }
}

TEST_CASE("Al olvidar IPs, primero se olvidan las quietas y no las bloqueadas") {
  OpcionesProteccion opciones = chicas();
  opciones.ips_recordadas = 3;
  Proteccion proteccion(opciones);
  for (int i = 0; i < 3; ++i) {
    proteccion.fallo(cuatro(kUna), kInicio);
  }
  proteccion.nueva_conexion(cuatro(2), kInicio);
  proteccion.nueva_conexion(cuatro(3), kInicio);
  proteccion.nueva_conexion(cuatro(4), kInicio + 120s);
  CHECK(proteccion.nueva_conexion(cuatro(kUna), kInicio + 121s).decision == Decision::bloqueada);
}

TEST_CASE("El chat tiene un tope por IP, sumando todas sus conexiones") {
  OpcionesProteccion opciones = chicas();
  opciones.rafaga_chat_por_ip = 4;
  opciones.chat_por_segundo_por_ip = 1;
  Proteccion proteccion(opciones);
  for (int i = 0; i < 4; ++i) {
    CHECK(proteccion.puede_chatear(cuatro(kUna), kInicio));
  }
  CHECK_FALSE(proteccion.puede_chatear(cuatro(kUna), kInicio));
  CHECK(proteccion.puede_chatear(cuatro(kOtra), kInicio));
  CHECK(proteccion.puede_chatear(cuatro(kUna), kInicio + 1s));
  CHECK_FALSE(proteccion.puede_chatear(cuatro(kUna), kInicio + 1s));
}

TEST_CASE("En una PC de un solo núcleo el servidor acepta la mitad de saludos por segundo") {
  const OpcionesProteccion normal = ventrik::servidor::proteccion_para(4);
  const OpcionesProteccion un_nucleo = ventrik::servidor::proteccion_para(1);
  CHECK(normal.saludos_por_segundo_total == OpcionesProteccion{}.saludos_por_segundo_total);
  CHECK(normal.reserva_por_segundo == OpcionesProteccion{}.reserva_por_segundo);
  CHECK(un_nucleo.saludos_por_segundo_total == 10);
  CHECK(un_nucleo.rafaga_total == 20);
  CHECK(un_nucleo.reserva_por_segundo == 5);
  CHECK(un_nucleo.rafaga_reserva == 10);
  CHECK(un_nucleo.fallas_para_bloquear == normal.fallas_para_bloquear);
}


namespace {

ventrik::red::Direccion seis(std::uint8_t b48, std::uint8_t b56, std::uint8_t b64, std::uint8_t host) {
  ventrik::red::Direccion direccion;
  direccion.familia = ventrik::red::Familia::ipv6;
  direccion.ipv6[0] = 0x20;
  direccion.ipv6[1] = 0x01;
  direccion.ipv6[2] = 0x0D;
  direccion.ipv6[3] = 0xB8;
  direccion.ipv6[5] = b48;
  direccion.ipv6[6] = b56;
  direccion.ipv6[7] = b64;
  direccion.ipv6[15] = host;
  return direccion;
}

ventrik::red::Direccion cuatro_en_seis(std::uint32_t ip) {
  ventrik::red::Direccion direccion;
  direccion.familia = ventrik::red::Familia::ipv6;
  direccion.ipv6[10] = 0xFF;
  direccion.ipv6[11] = 0xFF;
  direccion.ipv6[12] = static_cast<std::uint8_t>(ip >> 24);
  direccion.ipv6[13] = static_cast<std::uint8_t>(ip >> 16);
  direccion.ipv6[14] = static_cast<std::uint8_t>(ip >> 8);
  direccion.ipv6[15] = static_cast<std::uint8_t>(ip);
  return direccion;
}

}

TEST_CASE("La clave de tope junta toda una /64 de IPv6 y deja cada IPv4 aparte") {
  using ventrik::servidor::clave_de_tope;
  CHECK(clave_de_tope(seis(1, 1, 1, 1)) == clave_de_tope(seis(1, 1, 1, 200)));
  CHECK(clave_de_tope(seis(1, 1, 1, 1)) != clave_de_tope(seis(1, 1, 2, 1)));
  CHECK(clave_de_tope(seis(1, 1, 1, 1)) != clave_de_tope(seis(1, 2, 1, 1)));
  CHECK(clave_de_tope(seis(1, 1, 1, 1)) != clave_de_tope(seis(2, 1, 1, 1)));
  CHECK(clave_de_tope(cuatro(kUna)) != clave_de_tope(cuatro(kOtra)));
  CHECK(clave_de_tope(cuatro(kUna)) == ventrik::red::clave_de_ip(cuatro(kUna)));
  CHECK(clave_de_tope(cuatro_en_seis(kUna)) == clave_de_tope(cuatro(kUna)));
  auto rara = seis(1, 1, 1, 1);
  rara.ipv6[10] = 0xFF;
  rara.ipv6[11] = 0xFF;
  CHECK(clave_de_tope(rara) == clave_de_tope(seis(1, 1, 1, 1)));
}


TEST_CASE("Con IPv6, toda la /64 comparte el tope de conexiones de una IP") {
  Proteccion proteccion(chicas());
  for (std::uint8_t host = 1; host <= 3; ++host) {
    CHECK(proteccion.nueva_conexion(seis(1, 1, 1, host), kInicio).decision == Decision::aceptar);
  }
  CHECK(proteccion.nueva_conexion(seis(1, 1, 1, 99), kInicio).decision == Decision::demasiado_rapido);
  CHECK(proteccion.nueva_conexion(seis(1, 1, 2, 1), kInicio).decision == Decision::aceptar);
  for (int i = 0; i < 20; ++i) {
    CHECK(proteccion.puede_chatear(seis(1, 1, 1, static_cast<std::uint8_t>(i)), kInicio));
  }
  CHECK_FALSE(proteccion.puede_chatear(seis(1, 1, 1, 50), kInicio));
}

namespace {

OpcionesProteccion con_bloques() {
  OpcionesProteccion opciones = chicas();
  opciones.rafaga_por_bloque_56 = 4;
  opciones.conexiones_por_segundo_por_bloque_56 = 0.001;
  opciones.rafaga_por_bloque_48 = 6;
  opciones.conexiones_por_segundo_por_bloque_48 = 0.001;
  return opciones;
}

}

TEST_CASE("Con IPv6, cada /56 y cada /48 tienen su propio tope, y lo rechazado no ocupa memoria") {
  Proteccion proteccion(con_bloques());
  for (std::uint8_t red64 = 1; red64 <= 4; ++red64) {
    CHECK(proteccion.nueva_conexion(seis(1, 1, red64, 1), kInicio).decision == Decision::aceptar);
  }
  const auto quinta = proteccion.nueva_conexion(seis(1, 1, 5, 1), kInicio);
  CHECK(quinta.decision == Decision::demasiado_rapido);
  CHECK(quinta.avisar);
  CHECK_FALSE(proteccion.nueva_conexion(seis(1, 1, 6, 1), kInicio).avisar);
  CHECK(proteccion.nueva_conexion(seis(1, 2, 1, 1), kInicio).decision == Decision::aceptar);
  CHECK(proteccion.nueva_conexion(seis(1, 2, 2, 1), kInicio).decision == Decision::aceptar);
  CHECK(proteccion.nueva_conexion(seis(1, 2, 3, 1), kInicio).decision == Decision::demasiado_rapido);
  CHECK(proteccion.nueva_conexion(seis(2, 1, 1, 1), kInicio).decision == Decision::aceptar);
  CHECK(proteccion.ips_recordadas() == 7);
}

TEST_CASE("Una IP que ya saludo bien no gasta el tope de su bloque") {
  OpcionesProteccion opciones = con_bloques();
  opciones.rafaga_por_bloque_56 = 1;
  Proteccion proteccion(opciones);
  proteccion.saludo_completo(seis(1, 1, 1, 1), kInicio);
  CHECK(proteccion.nueva_conexion(seis(1, 1, 2, 1), kInicio).decision == Decision::aceptar);
  CHECK(proteccion.nueva_conexion(seis(1, 1, 1, 1), kInicio).decision == Decision::aceptar);
  CHECK(proteccion.nueva_conexion(seis(1, 1, 3, 1), kInicio).decision == Decision::demasiado_rapido);
  CHECK(proteccion.conocida(seis(1, 1, 1, 7), kInicio));
  CHECK_FALSE(proteccion.conocida(seis(1, 1, 2, 1), kInicio));
}

TEST_CASE("Las IPv4 no tienen tope por bloque, salvo que se prenda el de /24") {
  Proteccion sin_tope(chicas());
  for (std::uint32_t ip = 0x01020301; ip < 0x01020301 + 50; ++ip) {
    CHECK(sin_tope.nueva_conexion(cuatro(ip), kInicio).decision == Decision::aceptar);
  }
  OpcionesProteccion opciones = chicas();
  opciones.rafaga_por_bloque_24 = 2;
  opciones.conexiones_por_segundo_por_bloque_24 = 0.001;
  Proteccion con_tope(opciones);
  CHECK(con_tope.nueva_conexion(cuatro(0x01020301), kInicio).decision == Decision::aceptar);
  CHECK(con_tope.nueva_conexion(cuatro(0x01020302), kInicio).decision == Decision::aceptar);
  CHECK(con_tope.nueva_conexion(cuatro(0x01020303), kInicio).decision == Decision::demasiado_rapido);
  CHECK(con_tope.nueva_conexion(cuatro(0x01020401), kInicio).decision == Decision::aceptar);
}

TEST_CASE("Una IPv6 que trae una IPv4 adentro cuenta como esa IPv4") {
  Proteccion proteccion(chicas());
  for (int i = 0; i < 3; ++i) {
    proteccion.fallo(cuatro(kUna), kInicio);
  }
  CHECK(proteccion.nueva_conexion(cuatro_en_seis(kUna), kInicio + 1s).decision == Decision::bloqueada);
  proteccion.saludo_completo(cuatro_en_seis(kOtra), kInicio);
  CHECK(proteccion.conocida(cuatro(kOtra), kInicio));
}

TEST_CASE("Con miles de IP nuevas, las conocidas no se olvidan y nada se traba") {
  OpcionesProteccion opciones = chicas();
  opciones.ips_recordadas = 100;
  Proteccion proteccion(opciones);
  proteccion.saludo_completo(cuatro(kUna), kInicio);
  const auto empezo = std::chrono::steady_clock::now();
  for (std::uint32_t i = 0; i < 100000; ++i) {
    const auto ahora = kInicio + std::chrono::milliseconds(i);
    proteccion.nueva_conexion(seis(static_cast<std::uint8_t>(i >> 16), static_cast<std::uint8_t>(i >> 8),
                                   static_cast<std::uint8_t>(i), 1),
                              ahora);
    proteccion.nueva_conexion(cuatro(0x0B000000 + i), ahora);
    proteccion.fallo(cuatro(0x0C000000 + i), ahora);
  }
  CHECK(std::chrono::steady_clock::now() - empezo < 3s);
  CHECK(proteccion.ips_recordadas() <= 101);
  CHECK(proteccion.conocida(cuatro(kUna), kInicio + 100s));
  CHECK(proteccion.empezar_saludo(cuatro(kUna), kInicio + 100s).decision == Decision::aceptar);
}

TEST_CASE("Sin lugar en la memoria, las IP nuevas comparten un tope y nunca quedan bloqueadas") {
  OpcionesProteccion opciones = chicas();
  opciones.ips_recordadas = 2;
  Proteccion proteccion(opciones);
  CHECK(proteccion.nueva_conexion(cuatro(1), kInicio).decision == Decision::aceptar);
  CHECK(proteccion.nueva_conexion(cuatro(2), kInicio).decision == Decision::aceptar);
  for (std::uint32_t ip = 3; ip <= 5; ++ip) {
    CHECK(proteccion.nueva_conexion(cuatro(ip), kInicio).decision == Decision::aceptar);
  }
  CHECK(proteccion.nueva_conexion(cuatro(6), kInicio).decision == Decision::demasiado_rapido);
  for (int i = 0; i < 5; ++i) {
    CHECK_FALSE(proteccion.fallo(cuatro(7), kInicio));
  }
  CHECK(proteccion.nueva_conexion(cuatro(7), kInicio + 1s).decision == Decision::aceptar);
  CHECK(proteccion.ips_recordadas() == 2);
}

TEST_CASE("El tope por IP de la voz, los archivos y las esperas separa cada /64 de IPv6") {
  using ventrik::servidor::ip_de_tope;
  CHECK(ip_de_tope(seis(1, 0, 0, 1)) != ip_de_tope(seis(2, 0, 0, 1)));
  CHECK(ip_de_tope(seis(1, 0, 3, 1)) != ip_de_tope(seis(1, 0, 4, 1)));
  CHECK(ip_de_tope(seis(1, 0, 0, 1)) == ip_de_tope(seis(1, 0, 0, 2)));
  CHECK(ip_de_tope(cuatro(kUna)) != ip_de_tope(cuatro(kOtra)));
  CHECK(ip_de_tope(cuatro_en_seis(kUna)) == ip_de_tope(cuatro(kUna)));
}

TEST_CASE("Con la memoria de bloques llena, los bloques nuevos comparten un tope") {
  OpcionesProteccion opciones = chicas();
  opciones.bloques_recordados = 2;
  opciones.rafaga_por_bloque_48 = 2;
  opciones.conexiones_por_segundo_por_bloque_48 = 0.001;
  Proteccion proteccion(opciones);
  CHECK(proteccion.nueva_conexion(seis(1, 1, 1, 1), kInicio).decision == Decision::aceptar);
  CHECK(proteccion.nueva_conexion(seis(2, 1, 1, 1), kInicio).decision == Decision::aceptar);
  CHECK(proteccion.nueva_conexion(seis(3, 1, 1, 1), kInicio).decision == Decision::aceptar);
  CHECK(proteccion.nueva_conexion(seis(4, 1, 1, 1), kInicio).decision == Decision::demasiado_rapido);
  CHECK(proteccion.nueva_conexion(seis(1, 1, 2, 1), kInicio).decision == Decision::aceptar);
  CHECK(proteccion.ips_recordadas() == 4);
}

TEST_CASE("Pasadas las /56 que se recuerdan por /48, manda solo el tope del /48") {
  OpcionesProteccion opciones = chicas();
  opciones.rafaga_por_bloque_56 = 1;
  opciones.conexiones_por_segundo_por_bloque_56 = 0.001;
  opciones.bloques_56_por_bloque_48 = 2;
  Proteccion proteccion(opciones);
  CHECK(proteccion.nueva_conexion(seis(1, 1, 1, 1), kInicio).decision == Decision::aceptar);
  CHECK(proteccion.nueva_conexion(seis(1, 1, 2, 1), kInicio).decision == Decision::demasiado_rapido);
  CHECK(proteccion.nueva_conexion(seis(1, 2, 1, 1), kInicio).decision == Decision::aceptar);
  CHECK(proteccion.nueva_conexion(seis(1, 3, 1, 1), kInicio).decision == Decision::aceptar);
  CHECK(proteccion.nueva_conexion(seis(1, 3, 2, 1), kInicio).decision == Decision::aceptar);
  CHECK(proteccion.nueva_conexion(seis(2, 1, 1, 1), kInicio).decision == Decision::aceptar);
  CHECK(proteccion.nueva_conexion(seis(2, 1, 2, 1), kInicio).decision == Decision::demasiado_rapido);
}

TEST_CASE("Muchas /64 que fallan dentro de un bloque lo bloquean entero, salvo a las conocidas") {
  OpcionesProteccion opciones = chicas();
  opciones.fallas_para_bloquear_56 = 4;
  opciones.fallas_para_bloquear_48 = 6;
  Proteccion proteccion(opciones);
  proteccion.saludo_completo(seis(1, 5, 1, 1), kInicio);
  for (std::uint8_t red64 = 1; red64 <= 3; ++red64) {
    CHECK(proteccion.nueva_conexion(seis(1, 1, red64, 1), kInicio).decision == Decision::aceptar);
    CHECK_FALSE(proteccion.fallo(seis(1, 1, red64, 1), kInicio));
  }
  CHECK(proteccion.nueva_conexion(seis(1, 1, 4, 1), kInicio).decision == Decision::aceptar);
  CHECK(proteccion.fallo(seis(1, 1, 4, 1), kInicio));
  const auto bloqueada = proteccion.nueva_conexion(seis(1, 1, 9, 1), kInicio + 1s);
  CHECK(bloqueada.decision == Decision::bloqueada);
  CHECK(bloqueada.avisar);
  CHECK(proteccion.nueva_conexion(seis(1, 2, 1, 1), kInicio + 1s).decision == Decision::aceptar);
  CHECK_FALSE(proteccion.fallo(seis(1, 2, 1, 1), kInicio + 1s));
  CHECK(proteccion.nueva_conexion(seis(1, 3, 1, 1), kInicio + 1s).decision == Decision::aceptar);
  CHECK(proteccion.fallo(seis(1, 3, 1, 1), kInicio + 1s));
  CHECK(proteccion.nueva_conexion(seis(1, 4, 1, 1), kInicio + 2s).decision == Decision::bloqueada);
  CHECK(proteccion.nueva_conexion(seis(1, 5, 1, 1), kInicio + 2s).decision == Decision::aceptar);
  CHECK(proteccion.nueva_conexion(seis(2, 1, 1, 1), kInicio + 2s).decision == Decision::aceptar);
  CHECK(proteccion.nueva_conexion(cuatro(kUna), kInicio + 2s).decision == Decision::aceptar);
  CHECK(proteccion.nueva_conexion(seis(1, 4, 1, 1), kInicio + 302s).decision == Decision::aceptar);
}

TEST_CASE("Un mismo /48 no ocupa más que su parte de la memoria de IP") {
  OpcionesProteccion opciones = chicas();
  opciones.ips_por_bloque_48 = 4;
  Proteccion proteccion(opciones);
  for (std::uint8_t red64 = 1; red64 <= 6; ++red64) {
    CHECK(proteccion.nueva_conexion(seis(1, 1, red64, 1), kInicio).decision == Decision::aceptar);
  }
  CHECK(proteccion.ips_recordadas() == 4);
  CHECK(proteccion.nueva_conexion(seis(2, 1, 1, 1), kInicio).decision == Decision::aceptar);
  CHECK(proteccion.nueva_conexion(cuatro(kUna), kInicio).decision == Decision::aceptar);
  CHECK(proteccion.ips_recordadas() == 6);
}

TEST_CASE("Un intento rechazado no estira el tiempo que se recuerda una IP") {
  OpcionesProteccion opciones = chicas();
  opciones.rafaga_por_ip = 1;
  opciones.conexiones_por_segundo_por_ip = 0.001;
  opciones.ips_recordadas = 1;
  Proteccion proteccion(opciones);
  CHECK(proteccion.nueva_conexion(cuatro(kUna), kInicio).decision == Decision::aceptar);
  CHECK(proteccion.nueva_conexion(cuatro(kUna), kInicio + 30s).decision == Decision::demasiado_rapido);
  CHECK(proteccion.nueva_conexion(cuatro(kOtra), kInicio + 61s).decision == Decision::aceptar);
  CHECK(proteccion.nueva_conexion(cuatro(kUna), kInicio + 61s).decision == Decision::aceptar);
}
