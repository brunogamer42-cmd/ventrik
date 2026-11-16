#include <winsock2.h>
#include <windows.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <mutex>
#include <optional>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include <gsl/gsl>

#include "antivirus_falso.h"
#include "common/protocol/relay.h"
#include "common/red/red.h"
#include "common/utf.h"
#include "relay/codigos.h"
#include "relay/consulta.h"
#include "relay/cuentas.h"
#include "relay/enchufes.h"
#include "relay/filtros.h"
#include "relay/listos.h"
#include "relay/opciones.h"
#include "relay/puentes.h"
#include "relay/registro_relay.h"
#include "relay/servidores.h"
#include "relay/voz.h"
#include "relay/prueba.h"
#include "relay/consultas.h"
#include "relay/relay.h"
#include "relay/arranque.h"
#include <doctest/doctest.h>
namespace {

using ventrik::relay::LineaDeComandos;
using ventrik::relay::Pedido;

LineaDeComandos leer(std::vector<std::wstring> argumentos) {
  argumentos.insert(argumentos.begin(), L"ventrik_relay.exe");
  std::vector<wchar_t*> punteros;
  for (std::wstring& argumento : argumentos) punteros.push_back(argumento.data());
  return ventrik::relay::leer_linea_de_comandos(static_cast<int>(punteros.size()), punteros.data());
}

}



TEST_CASE("La cabecera de las opciones del relay") {
  static_assert(std::is_same_v<ventrik::relay::Instante, ventrik::servidor::Instante>);
  static_assert(std::is_same_v<ventrik::relay::Reloj, std::chrono::steady_clock>);
  static_assert(std::is_same_v<decltype(ventrik::relay::OpcionesRelay::personas), std::uint16_t>);
  static_assert(std::is_same_v<decltype(ventrik::relay::OpcionesRelay::plazo_puente), std::chrono::milliseconds>);
  static_assert(std::is_same_v<decltype(&ventrik::relay::leer_linea_de_comandos),
                               ventrik::relay::LineaDeComandos (*)(int, wchar_t**)>);
  CHECK(ventrik::relay::Pedido::correr != ventrik::relay::Pedido::uso);
}

TEST_CASE("Las opciones del relay: sin nada arranca con lo de fábrica") {
  const LineaDeComandos linea = leer({});
  REQUIRE(linea.pedido == Pedido::correr);
  const auto& o = linea.opciones;
  CHECK(o.escuchar.puerto == ventrik::red::kPuertoRelay);
  CHECK(o.carpeta.empty());
  CHECK(o.direccion_publica.empty());
  CHECK_FALSE(o.sin_consola);
  CHECK(o.servidores == 32);
  CHECK(o.casi_lleno == 24);
  CHECK(o.muy_lleno == 29);
  CHECK(o.personas == 16);
  CHECK(o.bytes_por_segundo_servidor == 500000);
  CHECK(o.bytes_por_segundo_otras == 125000);
  CHECK(o.bytes_por_segundo_total == 2500000);
  CHECK(o.cuota_diaria_servidor == (10ull << 30));
  CHECK(o.cuota_diaria_ip == (20ull << 30));
  CHECK_FALSE(o.probar_esta_pc);
  CHECK(o.proteccion.rafaga_por_bloque_24 == 32);
  CHECK(o.proteccion.conexiones_por_segundo_por_bloque_24 == 4);
  CHECK(ventrik::relay::proteccion_del_relay().rafaga_por_bloque_24 == 32);
}

TEST_CASE("Las opciones del relay: cada opción cambia lo suyo") {
  const LineaDeComandos linea =
      leer({L"--puerto", L"8000", L"--carpeta", L"C:\\relay", L"--direccion", L"relay.ejemplo.com",
            L"--servidores", L"8", L"--personas", L"4", L"--mbps-servidor", L"8", L"--mbps-total", L"80",
            L"--cuota-gb", L"3", L"--sin-consola", L"--sin-administrador"});
  REQUIRE(linea.pedido == Pedido::correr);
  const auto& o = linea.opciones;
  CHECK(o.escuchar.puerto == 8000);
  CHECK(o.carpeta == L"C:\\relay");
  CHECK(o.direccion_publica == "relay.ejemplo.com");
  CHECK(o.sin_consola);
  CHECK(o.servidores == 8);
  CHECK(o.casi_lleno == 6);
  CHECK(o.muy_lleno == 7);
  CHECK(o.personas == 4);
  CHECK(o.bytes_por_segundo_servidor == 1000000);
  CHECK(o.bytes_por_segundo_otras == 250000);
  CHECK(o.bytes_por_segundo_total == 10000000);
  CHECK(o.cuota_diaria_servidor == (3ull << 30));
  CHECK(o.cuota_diaria_ip == (6ull << 30));
  CHECK(leer({L"--servidores", L"256", L"--personas", L"64", L"--mbps-total", L"10000", L"--cuota-gb", L"100000"})
            .pedido == Pedido::correr);
  CHECK(leer({L"--direccion", L"203.0.113.9"}).opciones.direccion_publica == "203.0.113.9");
}

TEST_CASE("Las opciones del relay: lo raro da uso") {
  const std::vector<std::vector<std::wstring>> raros = {
      {L"--puerto"},
      {L"--puerto", L"80"},
      {L"--puerto", L"70000"},
      {L"--puerto", L"abc"},
      {L"--carpeta", L""},
      {L"--carpeta"},
      {L"--direccion", L""},
      {L"--direccion", L"con espacio"},
      {L"--direccion", std::wstring(254, L'a')},
      {L"--direccion", std::wstring(1, static_cast<wchar_t>(0xF1))},
      {L"--servidores", L"0"},
      {L"--servidores", L"257"},
      {L"--servidores", L"-1"},
      {L"--servidores", L"+5"},
      {L"--servidores", L"1234567890"},
      {L"--servidores", L""},
      {L"--personas", L"65"},
      {L"--mbps-servidor", L"0"},
      {L"--mbps-servidor", L"1001"},
      {L"--mbps-total", L"10001"},
      {L"--cuota-gb", L"100001"},
      {L"--cuota-gb", L"0"},
      {L"--desconocida"},
      {L"8000"},
      {L"--sin-consola", L"--sin-consola"},
      {L"--puerto", L"8000", L"--puerto", L"8001"},
      {L"--sin-consola", L"extra"},
  };
  for (const auto& argumentos : raros) {
    std::wstring todo;
    for (const auto& argumento : argumentos) todo += argumento + L" ";
    INFO(ventrik::a_utf8(todo));
    CHECK(leer(argumentos).pedido == Pedido::uso);
  }
}

TEST_CASE("Las cuentas del relay: la cubeta de bytes") {
  using namespace std::chrono_literals;
  const ventrik::relay::Instante t0{};
  ventrik::relay::CubetaDeBytes vacia;
  CHECK(vacia.disponible(t0 + 5s) == 0);
  CHECK(vacia.hasta_tener(1, t0) == 1000ms);

  ventrik::relay::CubetaDeBytes cubeta(1000, t0);
  CHECK(cubeta.disponible(t0) == 1000);
  CHECK(cubeta.disponible(t0 + 10s) == 1000);
  cubeta.gastar(600);
  CHECK(cubeta.disponible(t0 + 10s) == 400);
  CHECK_FALSE(cubeta.en_deuda(t0 + 10s));
  cubeta.gastar(900);
  CHECK(cubeta.en_deuda(t0 + 10s));
  CHECK(cubeta.disponible(t0 + 10s) == 0);
  CHECK(cubeta.hasta_tener(100, t0 + 10s) == 600ms);
  CHECK(cubeta.disponible(t0 + 10s + 600ms) == 100);
  cubeta.gastar(1000000);
  CHECK(cubeta.hasta_tener(1000, t0 + 10s + 600ms) == 2000ms);
  CHECK(cubeta.disponible(t0 + 11s + 600ms) == 0);
  CHECK(cubeta.disponible(t0 + 12s + 600ms) == 1000);

  ventrik::relay::CubetaDeBytes de_a_poco(10, t0);
  de_a_poco.gastar(10);
  auto t = t0;
  for (int i = 0; i < 100; ++i) {
    t += 10ms;
    (void)de_a_poco.disponible(t);
  }
  CHECK(de_a_poco.disponible(t) == 10);

  ventrik::relay::CubetaDeBytes cambia(1000, t0);
  cambia.cambiar(100, t0);
  CHECK(cambia.disponible(t0) == 100);
  cambia.cambiar(5000, t0);
  CHECK(cambia.disponible(t0 + 1s) == 5000);

  ventrik::relay::CubetaDeBytes grande(2000000000, t0);
  grande.gastar(4000000000ull);
  CHECK(grande.en_deuda(t0));
  CHECK(grande.disponible(t0 + 1s) == 0);
  CHECK(grande.disponible(t0 + 2s) == 2000000000);
}

TEST_CASE("Las cuentas del relay: la cuota diaria") {
  using namespace std::chrono_literals;
  const ventrik::relay::Instante t0{};
  ventrik::relay::CuotaDiaria sin_tope;
  CHECK(sin_tope.sumar(~0ull, t0));
  CHECK(sin_tope.sumar(~0ull, t0));
  CHECK_FALSE(sin_tope.agotada(t0));

  ventrik::relay::CuotaDiaria cuota(1000);
  CHECK(cuota.sumar(999, t0 + 1h));
  CHECK_FALSE(cuota.agotada(t0 + 1h));
  CHECK_FALSE(cuota.sumar(1, t0 + 2h));
  CHECK(cuota.agotada(t0 + 24h));
  CHECK_FALSE(cuota.agotada(t0 + 25h));
  CHECK(cuota.sumar(500, t0 + 26h));
  CHECK(cuota.agotada(t0 + 26h) == false);
  CHECK_FALSE(cuota.sumar(~0ull, t0 + 27h));
  CHECK(cuota.agotada(t0 + 49h));
  CHECK_FALSE(cuota.agotada(t0 + 50h));
}

TEST_CASE("La cabecera de los filtros del relay") {
  static_assert(ventrik::relay::kMaximoRegistroTls == 18432);
  static_assert(std::is_same_v<decltype(ventrik::relay::parece_dtls(gsl::span<const std::uint8_t>())), bool>);
  static_assert(std::is_same_v<decltype(ventrik::relay::redes_propias()), std::vector<ventrik::red::Subred>>);
  static_assert(std::is_same_v<decltype(ventrik::relay::segundos_de_bloqueo(0u)), std::chrono::seconds>);
  ventrik::relay::VigiaTls vigia;
  (void)vigia;
}


TEST_CASE("La cabecera de los enchufes del relay") {
  static_assert(std::is_same_v<decltype(ventrik::relay::recibir_tcp(std::declval<const ventrik::red::Socket&>(),
                                                                     gsl::span<std::uint8_t>())),
                               ventrik::relay::Leido>);
  static_assert(std::is_same_v<decltype(ventrik::relay::enviar_tcp(std::declval<const ventrik::red::Socket&>(),
                                                                    gsl::span<const std::uint8_t>())),
                               std::optional<std::size_t>>);
  CHECK(ventrik::relay::Leido{}.estado == ventrik::relay::Lectura::esperar);
}

TEST_CASE("La cabecera del registro del relay") {
  static_assert(static_cast<int>(ventrik::relay::EventoRelay::cantidad) == 19);
  static_assert(ventrik::relay::kSilencioPorIp == std::chrono::seconds{30});
  static_assert(ventrik::relay::kMaximoSilencios == 4096);
  static_assert(!std::is_copy_constructible_v<ventrik::relay::ArchivoDeRegistro>);
  static_assert(!std::is_copy_constructible_v<ventrik::relay::RegistroDelRelay>);
  static_assert(std::is_same_v<decltype(ventrik::relay::clave_de(ventrik::relay::EventoRelay::arranco)), ventrik::Clave>);
}

TEST_CASE("La cabecera de las consultas del relay") {
  static_assert(ventrik::relay::kMaximoCuerpoConsulta == 512);
  static_assert(ventrik::relay::kMaximoSalidaConsulta == 256 * 1024);
  static_assert(!std::is_copy_constructible_v<ventrik::relay::ConexionDeConsulta>);
}

TEST_CASE("La cabecera de la tabla de servidores del relay") {
  static_assert(ventrik::relay::kMaximoBloqueadas == 256);
  static_assert(ventrik::relay::kBloqueoMaximo == std::chrono::seconds{3600});
  static_assert(ventrik::relay::kMaximoCuotasPorIp == 256);
  static_assert(!std::is_copy_constructible_v<ventrik::relay::TablaDeServidores>);
  const ventrik::relay::ResultadoAnotar resultado;
  CHECK(resultado.anotacion == ventrik::relay::Anotacion::lleno);
  CHECK(resultado.servidor == nullptr);
  CHECK_FALSE(resultado.consulta_cedida);
  CHECK_FALSE(resultado.consulta_vieja);
}

TEST_CASE("La cabecera de los codigos cortos del relay") {
  static_assert(std::is_same_v<ventrik::relay::HuellaLenta, std::array<std::uint8_t, 32>>);
}

TEST_CASE("La cabecera de la voz del relay") {
  static_assert(ventrik::relay::kVenceCamino == std::chrono::seconds(90));
  static_assert(ventrik::relay::kVenceNumero == std::chrono::seconds(120));
  static_assert(ventrik::relay::kEsperaDeEco == std::chrono::seconds(10));
  static_assert(ventrik::relay::kEntreIdas == std::chrono::seconds(1));
  static_assert(!std::is_copy_constructible_v<ventrik::relay::VozDelRelay>);
  static_assert(!std::is_copy_assignable_v<ventrik::relay::VozDelRelay>);
  const ventrik::relay::Reenvio nada;
  CHECK_FALSE(nada.destino);
  CHECK(nada.datos.empty());
  CHECK(nada.servidor == 0);
  CHECK_FALSE(nada.es_voz);
}

TEST_CASE("La cabecera de los puentes del relay") {
  static_assert(ventrik::relay::kLecturaDePuente == 16384);
  static_assert(ventrik::relay::kSalidaMaximaDePuente == 65536);
  static_assert(!std::is_copy_constructible_v<ventrik::relay::Puentes>);
  static_assert(!std::is_copy_constructible_v<ventrik::relay::Puente>);
  const ventrik::relay::Permisos nada;
  CHECK_FALSE(nada.leer_programa);
  CHECK_FALSE(nada.leer_servidor);
  CHECK_FALSE(nada.escribir_programa);
  CHECK_FALSE(nada.escribir_servidor);
  const ventrik::relay::Punta punta;
  CHECK(punta.salida.empty());
  CHECK(punta.enviado == 0);
  CHECK_FALSE(punta.cerrada);
}
namespace {

std::vector<std::uint8_t> registro(std::uint8_t tipo, std::size_t largo, std::uint8_t version = 3) {
  std::vector<std::uint8_t> datos = {tipo, 3, version, static_cast<std::uint8_t>(largo >> 8),
                                     static_cast<std::uint8_t>(largo & 0xFF)};
  datos.resize(5 + largo, 0xAB);
  return datos;
}

ventrik::red::Direccion ipv4(std::uint32_t ip, std::uint16_t puerto = 40000) {
  ventrik::red::Direccion direccion{ip, puerto};
  return direccion;
}

ventrik::red::Direccion ipv6(std::array<std::uint8_t, 16> bytes) {
  ventrik::red::Direccion direccion{0, 40000};
  direccion.familia = ventrik::red::Familia::ipv6;
  direccion.ipv6 = bytes;
  return direccion;
}

}

TEST_CASE("Los filtros del relay: la vigía de TLS") {
  std::vector<std::uint8_t> flujo = registro(22, 300);
  const auto segundo = registro(23, ventrik::relay::kMaximoRegistroTls);
  flujo.insert(flujo.end(), segundo.begin(), segundo.end());
  const auto tercero = registro(21, 2);
  flujo.insert(flujo.end(), tercero.begin(), tercero.end());

  ventrik::relay::VigiaTls entero;
  CHECK(entero.pasar(flujo));
  ventrik::relay::VigiaTls de_a_uno;
  bool bien = true;
  for (const std::uint8_t byte : flujo) bien = bien && de_a_uno.pasar(gsl::span<const std::uint8_t>(&byte, 1));
  CHECK(bien);
  ventrik::relay::VigiaTls en_pedazos;
  CHECK(en_pedazos.pasar(gsl::span<const std::uint8_t>(flujo).subspan(0, 3)));
  CHECK(en_pedazos.pasar(gsl::span<const std::uint8_t>(flujo).subspan(3, 400)));
  CHECK(en_pedazos.pasar(gsl::span<const std::uint8_t>(flujo).subspan(403)));
  CHECK(en_pedazos.pasar({}));

  const std::vector<std::vector<std::uint8_t>> malos = {
      registro(23, 10),
      registro(22, 0),
      registro(22, ventrik::relay::kMaximoRegistroTls + 1),
      registro(22, 10, 0),
      registro(22, 10, 5),
      {22, 2, 1, 0, 10},
      {'G', 'E', 'T', ' ', '/'},
  };
  for (const auto& malo : malos) {
    ventrik::relay::VigiaTls vigia;
    CHECK_FALSE(vigia.pasar(malo));
    CHECK_FALSE(vigia.pasar(registro(22, 10)));
    CHECK_FALSE(vigia.pasar({}));
  }
  std::vector<std::uint8_t> luego_mal = registro(22, 10);
  const auto raro = registro(24, 10);
  luego_mal.insert(luego_mal.end(), raro.begin(), raro.end());
  ventrik::relay::VigiaTls vigia;
  CHECK_FALSE(vigia.pasar(luego_mal));
}

TEST_CASE("Los filtros del relay: DTLS, bloques y plazos") {
  std::vector<std::uint8_t> dtls(13 + 40, 0);
  dtls[0] = 22;
  dtls[1] = 0xFE;
  dtls[2] = 0xFD;
  dtls[12] = 40;
  CHECK(ventrik::relay::parece_dtls(dtls));
  dtls[2] = 0xFF;
  CHECK(ventrik::relay::parece_dtls(dtls));
  dtls[12] = 41;
  CHECK_FALSE(ventrik::relay::parece_dtls(dtls));
  dtls[12] = 40;
  dtls[0] = 26;
  CHECK_FALSE(ventrik::relay::parece_dtls(dtls));
  dtls[0] = 20;
  dtls[1] = 0x03;
  CHECK_FALSE(ventrik::relay::parece_dtls(dtls));
  CHECK_FALSE(ventrik::relay::parece_dtls(gsl::span<const std::uint8_t>(dtls).subspan(0, 12)));

  const auto bloque = ventrik::relay::bloque_de(ipv4(0xCB007109), 24);
  CHECK(bloque == ventrik::red::clave_de_ip(ipv4(0xCB007100)));
  CHECK(ventrik::relay::bloque_de(ipv4(0xCB007109), 20) == ventrik::red::clave_de_ip(ipv4(0xCB007000)));
  CHECK(ventrik::relay::bloque_de(ipv4(0xCB007109), 200) == ventrik::red::clave_de_ip(ipv4(0xCB007109)));
  std::array<std::uint8_t, 16> mapeada{};
  mapeada[10] = 0xFF;
  mapeada[11] = 0xFF;
  mapeada[12] = 0xCB;
  mapeada[14] = 0x71;
  mapeada[15] = 0x09;
  CHECK(ventrik::relay::bloque_de(ipv6(mapeada), 24) == bloque);
  std::array<std::uint8_t, 16> seis{};
  seis.fill(0xFF);
  seis[0] = 0x20;
  seis[1] = 0x01;
  const auto de_56 = ventrik::relay::bloque_de(ipv6(seis), 56);
  CHECK(de_56[6] == 0xFF);
  CHECK(de_56[7] == 0);
  CHECK(de_56[15] == 0);
  const auto de_52 = ventrik::relay::bloque_de(ipv6(seis), 52);
  CHECK(de_52[6] == 0xF0);
  CHECK(de_52[5] == 0xFF);

  CHECK(ventrik::relay::segundos_de_bloqueo(0) == std::chrono::seconds{0});
  CHECK(ventrik::relay::segundos_de_bloqueo(60) == std::chrono::seconds{60});
  CHECK(ventrik::relay::segundos_de_bloqueo(0xFFFFFFFFu) == std::chrono::seconds{3600});

  const std::uint64_t ahora = 1800000000000ull;
  const std::uint64_t mes = 2592000000ull;
  CHECK(ventrik::relay::vence_recortado(0, ahora) == ahora + mes);
  CHECK(ventrik::relay::vence_recortado(ahora + mes + 1, ahora) == ahora + mes);
  CHECK(ventrik::relay::vence_recortado(ahora + 5000, ahora) == ahora + 5000);
  CHECK(ventrik::relay::vence_recortado(ahora, ahora) == 0);
  CHECK(ventrik::relay::vence_recortado(1, ahora) == 0);

  const std::uint64_t pared = ventrik::relay::ahora_ms_de_pared();
  CHECK(pared > 1735689600000ull);
  CHECK(pared < 4102444800000ull);
}

TEST_CASE("Los filtros del relay: qué es de mi red") {
  const std::vector<ventrik::red::Subred> ninguna;
  CHECK(ventrik::relay::es_de_mi_red(ipv4(0x7F000001), ninguna, false));
  CHECK_FALSE(ventrik::relay::es_de_mi_red(ipv4(0x7F000001), ninguna, true));
  CHECK_FALSE(ventrik::relay::es_de_mi_red(ipv4(0x7F000001, 80), ninguna, true));
  CHECK(ventrik::relay::es_de_mi_red(ipv4(0xC0A80105), ninguna, true));
  CHECK(ventrik::relay::es_de_mi_red(ipv4(0x0A000001), ninguna, false));
  CHECK(ventrik::relay::es_de_mi_red(ipv4(0x64400001), ninguna, false));
  CHECK_FALSE(ventrik::relay::es_de_mi_red(ipv4(0xCB007109), ninguna, false));
  CHECK_FALSE(ventrik::relay::es_de_mi_red(ipv4(0xCB007109, 53), ninguna, false));
  const std::vector<ventrik::red::Subred> propias = {ventrik::red::Subred{ipv4(0xCB007100), 24}};
  CHECK(ventrik::relay::es_de_mi_red(ipv4(0xCB007109), propias, false));
  CHECK_FALSE(ventrik::relay::es_de_mi_red(ipv4(0xCB007209), propias, false));
  std::array<std::uint8_t, 16> uno{};
  uno[15] = 1;
  CHECK(ventrik::relay::es_de_mi_red(ipv6(uno), ninguna, false));
  for (const auto& red : ventrik::relay::redes_propias()) CHECK(red.prefijo <= 128);
}

namespace {

struct Par {
  ventrik::red::Socket cliente;
  ventrik::red::Socket servidor;
};

Par par_de_sockets() {
  using namespace std::chrono_literals;
  const auto escucha = ventrik::red::escuchar(ventrik::red::Direccion{0x7F000001, 0});
  REQUIRE(escucha.valido());
  const auto local = ventrik::red::direccion_local(escucha);
  REQUIRE(local);
  Par par;
  par.cliente = ventrik::red::conectar(*local, 2s);
  REQUIRE(par.cliente.valido());
  REQUIRE(ventrik::red::esperar(escucha, true, false, 2s) == ventrik::red::Espera::lista);
  bool fallo = false;
  auto aceptado = ventrik::red::aceptar(escucha, fallo);
  REQUIRE(aceptado);
  par.servidor = std::move(aceptado->first);
  return par;
}

}

namespace {

void esperar_datos(const ventrik::red::Socket& cual) {
  using namespace std::chrono_literals;
  REQUIRE(ventrik::red::esperar(cual, true, false, 2s) == ventrik::red::Espera::lista);
}

}

TEST_CASE("Los enchufes del relay: el saludo se junta sin comerse lo que viene detrás") {
  using namespace std::chrono_literals;
  const Par par = par_de_sockets();
  bool cerrado = true;
  CHECK_FALSE(ventrik::relay::mirar_primer_byte(par.servidor, cerrado));
  CHECK_FALSE(cerrado);
  std::array<std::uint8_t, 4> nada{};
  CHECK(ventrik::relay::recibir_tcp(par.servidor, nada).estado == ventrik::relay::Lectura::esperar);

  ventrik::protocolo::SaludoBinario saludo;
  saludo.clase = ventrik::protocolo::ClaseDeSaludo::puente;
  saludo.valor.fill(0x5A);
  const auto bytes = ventrik::protocolo::armar_saludo(saludo);
  const gsl::span<const std::uint8_t> todo(bytes);
  REQUIRE(ventrik::relay::enviar_tcp(par.cliente, todo.subspan(0, 10)) == std::size_t{10});
  esperar_datos(par.servidor);
  const auto primero = ventrik::relay::mirar_primer_byte(par.servidor, cerrado);
  REQUIRE(primero);
  CHECK(*primero == ventrik::protocolo::kSaludoPuente);
  ventrik::relay::JuntaDeSaludo junta;
  CHECK(junta.juntar(par.servidor) == ventrik::relay::JuntaDeSaludo::Estado::falta);
  CHECK_FALSE(junta.saludo());

  std::vector<std::uint8_t> resto(todo.begin() + 10, todo.end());
  resto.push_back(0x16);
  resto.push_back(0x03);
  REQUIRE(ventrik::relay::enviar_tcp(par.cliente, resto) == resto.size());
  esperar_datos(par.servidor);
  Sleep(50);
  CHECK(junta.juntar(par.servidor) == ventrik::relay::JuntaDeSaludo::Estado::listo);
  CHECK(junta.juntar(par.servidor) == ventrik::relay::JuntaDeSaludo::Estado::listo);
  REQUIRE(junta.saludo());
  CHECK(junta.saludo()->clase == ventrik::protocolo::ClaseDeSaludo::puente);
  CHECK(junta.saludo()->valor == saludo.valor);

  std::array<std::uint8_t, 16> detras{};
  const auto leido = ventrik::relay::recibir_tcp(par.servidor, detras);
  CHECK(leido.estado == ventrik::relay::Lectura::datos);
  REQUIRE(leido.largo == 2);
  CHECK(detras[0] == 0x16);
  CHECK(detras[1] == 0x03);
}

TEST_CASE("Los enchufes del relay: lo que no es saludo y lo cerrado") {
  using namespace std::chrono_literals;
  Par par = par_de_sockets();
  const std::array<std::uint8_t, 3> tls = {0x16, 0x03, 0x01};
  REQUIRE(ventrik::relay::enviar_tcp(par.cliente, tls) == std::size_t{3});
  esperar_datos(par.servidor);
  ventrik::relay::JuntaDeSaludo junta;
  CHECK(junta.juntar(par.servidor) == ventrik::relay::JuntaDeSaludo::Estado::malo);
  CHECK_FALSE(junta.saludo());

  ventrik::relay::JuntaDeSaludo sin_socket;
  CHECK(sin_socket.juntar(ventrik::red::Socket()) == ventrik::relay::JuntaDeSaludo::Estado::malo);
  bool cerrado = false;
  CHECK_FALSE(ventrik::relay::mirar_primer_byte(ventrik::red::Socket(), cerrado));
  CHECK(cerrado);
  CHECK_FALSE(ventrik::relay::enviar_tcp(ventrik::red::Socket(), tls));
  CHECK(ventrik::relay::enviar_tcp(par.cliente, gsl::span<const std::uint8_t>()) == std::size_t{0});

  par.cliente = ventrik::red::Socket();
  esperar_datos(par.servidor);
  cerrado = false;
  CHECK_FALSE(ventrik::relay::mirar_primer_byte(par.servidor, cerrado));
  CHECK(cerrado);
  std::array<std::uint8_t, 4> destino{};
  CHECK(ventrik::relay::recibir_tcp(par.servidor, destino).estado == ventrik::relay::Lectura::cerrado);
}

TEST_CASE("Los sockets listos del relay") {
  using namespace std::chrono_literals;
  ventrik::relay::Listos vacios;
  ventrik::relay::vaciar(vacios);
  CHECK_FALSE(ventrik::relay::esperar(vacios, 10ms));

  const Par par = par_de_sockets();
  ventrik::relay::Listos listos;
  ventrik::relay::vaciar(listos);
  ventrik::relay::poner(listos, par.servidor, true, false);
  ventrik::relay::poner(listos, ventrik::red::Socket(), true, true);
  CHECK_FALSE(ventrik::relay::esperar(listos, 50ms));
  CHECK_FALSE(ventrik::relay::para_leer(listos, par.servidor));

  const std::uint8_t uno = 7;
  REQUIRE(ventrik::relay::enviar_tcp(par.cliente, gsl::span<const std::uint8_t>(&uno, 1)) == std::size_t{1});
  ventrik::relay::vaciar(listos);
  ventrik::relay::poner(listos, par.servidor, true, false);
  ventrik::relay::poner(listos, par.cliente, true, true);
  REQUIRE(ventrik::relay::esperar(listos, 2000ms));
  CHECK(ventrik::relay::para_leer(listos, par.servidor));
  CHECK_FALSE(ventrik::relay::para_escribir(listos, par.servidor));
  CHECK_FALSE(ventrik::relay::para_leer(listos, par.cliente));
  CHECK(ventrik::relay::para_escribir(listos, par.cliente));
  CHECK_FALSE(ventrik::relay::para_leer(listos, ventrik::red::Socket()));
}

namespace {

std::string leer_archivo(const std::wstring& ruta) {
  std::ifstream archivo(ruta, std::ios::binary);
  return std::string(std::istreambuf_iterator<char>(archivo), std::istreambuf_iterator<char>());
}

struct Lineas {
  std::mutex candado;
  std::vector<std::string> todas;
  ventrik::servidor::Registro::Escribir escribir() {
    return [this](const std::string& linea) {
      const std::lock_guard<std::mutex> cerrado(candado);
      todas.push_back(linea);
    };
  }
};

}

TEST_CASE("El registro del relay: cada evento tiene su texto") {
  std::vector<ventrik::Clave> vistas;
  for (int i = 0; i < static_cast<int>(ventrik::relay::EventoRelay::cantidad); ++i) {
    const ventrik::Clave clave = ventrik::relay::clave_de(static_cast<ventrik::relay::EventoRelay>(i));
    INFO(i);
    CHECK(std::find(vistas.begin(), vistas.end(), clave) == vistas.end());
    vistas.push_back(clave);
    CHECK_FALSE(ventrik::texto(ventrik::elegir_idioma("es"), clave).empty());
    CHECK_FALSE(ventrik::texto(ventrik::elegir_idioma("en"), clave).empty());
  }
  CHECK(ventrik::relay::clave_de(ventrik::relay::EventoRelay::lleno) == ventrik::Clave::relay_evento_lleno);
}

TEST_CASE("El registro del relay: el archivo lleva fecha y rota por tamaño y por edad") {
  using namespace std::chrono_literals;
  ventrik::antivirus::falso::CarpetaTemporal carpeta(L"registro_relay");
  const std::wstring ruta = carpeta.ruta + L"\\registro.txt";
  {
    ventrik::relay::ArchivoDeRegistro registro(ruta, 200, 1h);
    REQUIRE(registro.abierto());
    registro.escribir("primera");
    const std::string una = leer_archivo(ruta);
    REQUIRE(una.size() == 29);
    CHECK(una[4] == '-');
    CHECK(una[7] == '-');
    CHECK(una[10] == ' ');
    CHECK(una[13] == ':');
    CHECK(una[16] == ':');
    CHECK(una.substr(19) == " primera\r\n");
    for (int i = 0; i < 8; ++i) {
      registro.escribir(std::string(20, 'x'));
    }
    CHECK(leer_archivo(ruta).size() <= 200);
    CHECK(leer_archivo(ruta + L".anterior").substr(19, 9) == " primera\r");
  }
  {
    ventrik::relay::ArchivoDeRegistro registro(ruta, 1u << 20, 1h);
    registro.escribir("sigue");
    const std::string junto = leer_archivo(ruta);
    CHECK(junto.find("sigue\r\n") != std::string::npos);
    CHECK(junto.find("xxxx") != std::string::npos);
  }
  {
    ventrik::relay::ArchivoDeRegistro registro(ruta, 1u << 20, 1ms);
    Sleep(50);
    registro.escribir("nueva");
    CHECK(leer_archivo(ruta).size() == 27);
    CHECK(leer_archivo(ruta + L".anterior").find("sigue\r\n") != std::string::npos);
  }
  ventrik::relay::ArchivoDeRegistro sin_carpeta(carpeta.ruta + L"\\no\\hay\\registro.txt");
  CHECK_FALSE(sin_carpeta.abierto());
  sin_carpeta.escribir("nada");
}

TEST_CASE("El registro del relay: una IP avisa una vez cada 30 segundos por evento") {
  using namespace std::chrono_literals;
  Lineas lineas;
  const ventrik::relay::Instante t0 = ventrik::relay::Reloj::now();
  ventrik::red::Direccion ip{0xC0000201, 50000};
  ventrik::red::Direccion misma_ip_otro_puerto{0xC0000201, 50001};
  {
    ventrik::relay::RegistroDelRelay registro(ventrik::elegir_idioma("es"), lineas.escribir());
    registro.avisar(ventrik::relay::EventoRelay::lleno, ip, t0);
    registro.avisar(ventrik::relay::EventoRelay::lleno, misma_ip_otro_puerto, t0 + 29s);
    registro.avisar(ventrik::relay::EventoRelay::bloqueada, ip, t0 + 1s);
    registro.avisar(ventrik::relay::EventoRelay::lleno, ip, t0 + 31s);
    registro.avisar(ventrik::relay::EventoRelay::arranco, "7703");
    registro.avisar(ventrik::relay::EventoRelay::cerrando);
    registro.avisar(ventrik::relay::EventoRelay::cantidad);
    CHECK(registro.veces(ventrik::relay::EventoRelay::lleno) == 3);
    CHECK(registro.veces(ventrik::relay::EventoRelay::bloqueada) == 1);
    CHECK(registro.veces(ventrik::relay::EventoRelay::arranco) == 1);
    CHECK(registro.veces(ventrik::relay::EventoRelay::se_fue) == 0);
    CHECK(registro.veces(ventrik::relay::EventoRelay::cantidad) == 0);
  }
  const ventrik::Idioma es = ventrik::elegir_idioma("es");
  const std::string lleno(ventrik::texto(es, ventrik::Clave::relay_evento_lleno));
  REQUIRE(lineas.todas.size() == 5);
  CHECK(lineas.todas[0] == lleno + " 192.0.2.1:50000");
  CHECK(lineas.todas[1] == std::string(ventrik::texto(es, ventrik::Clave::relay_evento_bloqueada)) + " 192.0.2.1:50000");
  CHECK(lineas.todas[2] == lleno + " 192.0.2.1:50000");
  CHECK(lineas.todas[3] == std::string(ventrik::texto(es, ventrik::Clave::relay_evento_arranco)) + " 7703");
  CHECK(lineas.todas[4] == std::string(ventrik::texto(es, ventrik::Clave::relay_evento_cerrando)));
}

TEST_CASE("Las consultas del relay: arranca vacía") {
  const ventrik::red::Direccion origen{0xC0000201, 50000};
  const ventrik::relay::ConexionDeConsulta consulta(origen);
  CHECK_FALSE(consulta.cifrada());
  CHECK_FALSE(consulta.cortada());
  CHECK_FALSE(consulta.quiere_escribir());
  CHECK(consulta.por_enviar().empty());
  CHECK(ventrik::red::misma_ip(consulta.origen(), origen));
  CHECK_FALSE(consulta.socket().valido());
}

TEST_CASE("Las consultas del relay: sin socket junta lo que manda y corta si se pasa") {
  using namespace std::chrono_literals;
  ventrik::relay::ConexionDeConsulta consulta(ventrik::red::Direccion{0xC0000201, 50000});
  ventrik::protocolo::RelayNegado negado;
  negado.pedido = ventrik::protocolo::RelayPedirIp::kTipo;
  consulta.mandar(negado);
  std::vector<std::uint8_t> esperado;
  REQUIRE(ventrik::protocolo::armar_mensaje(negado, esperado));
  CHECK(std::vector<std::uint8_t>(consulta.por_enviar().begin(), consulta.por_enviar().end()) == esperado);
  CHECK_FALSE(consulta.cortada());
  std::vector<ventrik::protocolo::Marco> marcos;
  CHECK(consulta.avanzar(ventrik::relay::Reloj::now(), marcos) == ventrik::relay::ConexionDeConsulta::Avance::cortar);
  CHECK(consulta.cortada());
  CHECK(marcos.empty());

  ventrik::relay::ConexionDeConsulta llena(ventrik::red::Direccion{0xC0000201, 50000});
  for (std::size_t i = 0; i < ventrik::relay::kMaximoSalidaConsulta / esperado.size() + 2; ++i) {
    llena.mandar(negado);
  }
  CHECK(llena.cortada());
  const std::size_t tamano = llena.por_enviar().size();
  CHECK(tamano <= ventrik::relay::kMaximoSalidaConsulta + esperado.size());
  llena.mandar(negado);
  CHECK(llena.por_enviar().size() == tamano);
}

namespace {

template <typename Hacer>
bool hasta_que(Hacer hacer) {
  for (int i = 0; i < 2000; ++i) {
    if (hacer()) {
      return true;
    }
    Sleep(1);
  }
  return false;
}

}

TEST_CASE("Las consultas del relay: cifra, recibe marcos y contesta") {
  using namespace std::chrono_literals;
  auto identidad = ventrik::cifrado::IdentidadServidor::crear_nueva();
  REQUIRE(identidad);
  auto config_relay = ventrik::cifrado::ConfigTls::para_servidor(*identidad);
  auto config_programa = ventrik::cifrado::ConfigTls::para_programa();
  REQUIRE(config_relay);
  REQUIRE(config_programa);
  Par par = par_de_sockets();
  const ventrik::red::Direccion origen{0x7F000001, 50000};
  ventrik::relay::ConexionDeConsulta consulta(std::move(par.servidor), origen, *config_relay,
                                              ventrik::relay::Reloj::now() + 10s);
  REQUIRE_FALSE(consulta.cortada());
  ventrik::cifrado::SesionTls programa(*config_programa, par.cliente.get());
  programa.exigir_huella(identidad->huella());

  std::vector<ventrik::protocolo::Marco> marcos;
  int recien = 0;
  bool programa_listo = false;
  REQUIRE(hasta_que([&] {
    const auto avance = consulta.avanzar(ventrik::relay::Reloj::now(), marcos);
    REQUIRE(avance != ventrik::relay::ConexionDeConsulta::Avance::cortar);
    recien += avance == ventrik::relay::ConexionDeConsulta::Avance::cifrada_recien ? 1 : 0;
    programa_listo = programa_listo || programa.apreton() == ventrik::cifrado::Paso::listo;
    return programa_listo && consulta.cifrada();
  }));
  CHECK(recien == 1);
  CHECK(marcos.empty());

  std::vector<std::uint8_t> pedido;
  REQUIRE(ventrik::protocolo::armar_mensaje(ventrik::protocolo::RelayPedirIp{}, pedido));
  REQUIRE(ventrik::protocolo::armar_mensaje(ventrik::protocolo::RelayPedirIp{}, pedido));
  std::size_t escritos = 0;
  REQUIRE(programa.escribir(pedido, escritos) == ventrik::cifrado::Paso::listo);
  REQUIRE(escritos == pedido.size());
  REQUIRE(hasta_que([&] {
    CHECK(consulta.avanzar(ventrik::relay::Reloj::now(), marcos) == ventrik::relay::ConexionDeConsulta::Avance::sigue);
    return marcos.size() >= 2;
  }));
  REQUIRE(marcos.size() == 2);
  CHECK(marcos[0].tipo == static_cast<std::uint16_t>(ventrik::protocolo::RelayPedirIp::kTipo));
  CHECK(marcos[1].cuerpo.empty());

  ventrik::protocolo::RelayNegado negado;
  negado.pedido = ventrik::protocolo::RelayPedirIp::kTipo;
  consulta.mandar(negado);
  marcos.clear();
  CHECK(consulta.avanzar(ventrik::relay::Reloj::now(), marcos) == ventrik::relay::ConexionDeConsulta::Avance::sigue);
  CHECK(consulta.por_enviar().empty());
  ventrik::protocolo::Ensamblador ensamblador;
  std::optional<ventrik::protocolo::Marco> respuesta;
  REQUIRE(hasta_que([&] {
    std::array<std::uint8_t, 256> recibido{};
    std::size_t leidos = 0;
    if (programa.leer(recibido, leidos) == ventrik::cifrado::Paso::listo) {
      auto datos = gsl::span<const std::uint8_t>(recibido).first(leidos);
      respuesta = ensamblador.siguiente(datos);
    }
    return respuesta.has_value();
  }));
  CHECK(respuesta->tipo == static_cast<std::uint16_t>(ventrik::protocolo::RelayNegado::kTipo));
  const auto leido = ventrik::protocolo::leer_mensaje<ventrik::protocolo::RelayNegado>(respuesta->cuerpo);
  REQUIRE(leido);
  CHECK(leido->pedido == ventrik::protocolo::RelayPedirIp::kTipo);

  std::vector<std::uint8_t> grande;
  REQUIRE(ventrik::protocolo::armar_marco(static_cast<std::uint16_t>(ventrik::protocolo::RelayPedirIp::kTipo),
                                          std::vector<std::uint8_t>(ventrik::relay::kMaximoCuerpoConsulta + 1, 7),
                                          grande));
  REQUIRE(programa.escribir(grande, escritos) == ventrik::cifrado::Paso::listo);
  REQUIRE(hasta_que([&] {
    return consulta.avanzar(ventrik::relay::Reloj::now(), marcos) == ventrik::relay::ConexionDeConsulta::Avance::cortar;
  }));
  CHECK(consulta.cortada());
}

TEST_CASE("Las consultas del relay: lo que no es TLS se corta") {
  auto identidad = ventrik::cifrado::IdentidadServidor::crear_nueva();
  REQUIRE(identidad);
  auto config_relay = ventrik::cifrado::ConfigTls::para_servidor(*identidad);
  REQUIRE(config_relay);
  Par par = par_de_sockets();
  ventrik::relay::ConexionDeConsulta consulta(std::move(par.servidor), ventrik::red::Direccion{0x7F000001, 50000},
                                              *config_relay, ventrik::relay::Reloj::now());
  const std::array<std::uint8_t, 8> basura = {0x16, 0x03, 0x01, 0x00, 0x02, 0xFF, 0xFF, 0x00};
  REQUIRE(ventrik::relay::enviar_tcp(par.cliente, basura) == basura.size());
  std::vector<ventrik::protocolo::Marco> marcos;
  CHECK(hasta_que([&] {
    return consulta.avanzar(ventrik::relay::Reloj::now(), marcos) == ventrik::relay::ConexionDeConsulta::Avance::cortar;
  }));
  CHECK(marcos.empty());
}

TEST_CASE("La tabla de servidores del relay: el desafio sube de dificultad cuando se llena") {
  using namespace std::chrono_literals;
  const ventrik::relay::OpcionesRelay opciones;
  const ventrik::relay::Instante t0 = ventrik::relay::Reloj::now();
  const auto vacio = ventrik::relay::nuevo_desafio(0, opciones, t0);
  REQUIRE(vacio);
  CHECK(vacio->dificultad == 0);
  CHECK(vacio->vence == t0 + 30s);
  CHECK(ventrik::relay::nuevo_desafio(23, opciones, t0)->dificultad == 0);
  CHECK(ventrik::relay::nuevo_desafio(24, opciones, t0)->dificultad == 18);
  CHECK(ventrik::relay::nuevo_desafio(28, opciones, t0)->dificultad == 18);
  CHECK(ventrik::relay::nuevo_desafio(29, opciones, t0)->dificultad == 20);
  CHECK(ventrik::relay::nuevo_desafio(32, opciones, t0)->dificultad == 20);
  const auto otro = ventrik::relay::nuevo_desafio(0, opciones, t0);
  REQUIRE(otro);
  CHECK(otro->bytes != vacio->bytes);
}

namespace {

ventrik::protocolo::RelayAnotar anotar_firmado(const ventrik::cifrado::IdentidadServidor& servidor,
                                               const ventrik::cifrado::Huella::Bytes& huella_relay,
                                               const ventrik::relay::Desafio& desafio) {
  ventrik::protocolo::RelayAnotar pedido;
  pedido.clave = servidor.firmante().publica();
  pedido.firma = *servidor.firmante().firmar(ventrik::protocolo::lo_que_firma_el_servidor(huella_relay, desafio.bytes));
  while (!ventrik::protocolo::prueba_de_trabajo_valida(desafio.bytes, servidor.huella().bytes(), pedido.prueba_de_trabajo,
                                                       desafio.dificultad)) {
    ++pedido.prueba_de_trabajo;
  }
  return pedido;
}

}

TEST_CASE("La tabla de servidores del relay: revisar la firma, el plazo y la prueba de trabajo") {
  using namespace std::chrono_literals;
  using ventrik::protocolo::MotivoRelay;
  auto servidor = ventrik::cifrado::IdentidadServidor::crear_nueva();
  auto ajeno = ventrik::cifrado::IdentidadServidor::crear_nueva();
  REQUIRE(servidor);
  REQUIRE(ajeno);
  ventrik::cifrado::Huella::Bytes huella_relay{};
  huella_relay.fill(0x5A);
  ventrik::relay::OpcionesRelay opciones;
  opciones.casi_lleno = 0;
  opciones.dificultad = 4;
  const ventrik::relay::Instante t0 = ventrik::relay::Reloj::now();
  const auto desafio = ventrik::relay::nuevo_desafio(0, opciones, t0);
  REQUIRE(desafio);
  REQUIRE(desafio->dificultad == 4);
  const auto pedido = anotar_firmado(*servidor, huella_relay, *desafio);

  ventrik::cifrado::Huella::Bytes marca{};
  marca.fill(0xAA);
  ventrik::cifrado::Huella::Bytes huella = marca;
  CHECK_FALSE(ventrik::relay::revisar_anotar(pedido, *desafio, huella_relay, t0 + 29s, huella));
  CHECK(huella == servidor->huella().bytes());

  huella = marca;
  CHECK(ventrik::relay::revisar_anotar(pedido, *desafio, huella_relay, t0 + 30s, huella) == MotivoRelay::firma_invalida);
  CHECK(huella == marca);

  auto con_clave_ajena = pedido;
  con_clave_ajena.clave = ajeno->firmante().publica();
  CHECK(ventrik::relay::revisar_anotar(con_clave_ajena, *desafio, huella_relay, t0, huella) == MotivoRelay::firma_invalida);

  auto tocada = pedido;
  tocada.firma[5] ^= 1;
  CHECK(ventrik::relay::revisar_anotar(tocada, *desafio, huella_relay, t0, huella) == MotivoRelay::firma_invalida);

  auto sin_clave = pedido;
  sin_clave.clave.fill(0);
  CHECK(ventrik::relay::revisar_anotar(sin_clave, *desafio, huella_relay, t0, huella) == MotivoRelay::firma_invalida);

  ventrik::cifrado::Huella::Bytes otro_relay{};
  otro_relay.fill(0x5B);
  CHECK(ventrik::relay::revisar_anotar(pedido, *desafio, otro_relay, t0, huella) == MotivoRelay::firma_invalida);

  const auto otro_desafio = ventrik::relay::nuevo_desafio(0, opciones, t0);
  REQUIRE(otro_desafio);
  CHECK(ventrik::relay::revisar_anotar(pedido, *otro_desafio, huella_relay, t0, huella) == MotivoRelay::firma_invalida);

  auto sin_trabajo = pedido;
  do {
    ++sin_trabajo.prueba_de_trabajo;
  } while (ventrik::protocolo::prueba_de_trabajo_valida(desafio->bytes, servidor->huella().bytes(),
                                                        sin_trabajo.prueba_de_trabajo, desafio->dificultad));
  CHECK(ventrik::relay::revisar_anotar(sin_trabajo, *desafio, huella_relay, t0, huella) == MotivoRelay::prueba_de_trabajo);
  CHECK(huella == marca);
}

namespace {

ventrik::cifrado::Huella::Bytes huella_n(std::uint8_t n) {
  ventrik::cifrado::Huella::Bytes huella{};
  huella.fill(n);
  return huella;
}

ventrik::red::Direccion ipv6_n(std::uint8_t byte6, std::uint8_t byte15) {
  ventrik::red::Direccion ip;
  ip.familia = ventrik::red::Familia::ipv6;
  ip.ipv6 = {0x20, 0x01, 0x0D, 0xB8, 0, 0, byte6, 0, 0, 0, 0, 0, 0, 0, 0, byte15};
  ip.puerto = 40000;
  return ip;
}

ventrik::relay::OpcionesRelay opciones_sin_apuro() {
  ventrik::relay::OpcionesRelay opciones;
  opciones.anotaciones_por_minuto = 100000;
  return opciones;
}

}

TEST_CASE("La tabla de servidores del relay: respeta topes por IP y por bloque") {
  using ventrik::relay::Anotacion;
  const auto opciones = opciones_sin_apuro();
  const ventrik::relay::Instante t0 = ventrik::relay::Reloj::now();
  ventrik::relay::TablaDeServidores tabla(opciones, t0);
  std::uint8_t n = 1;
  auto anotar = [&](const ventrik::red::Direccion& ip) {
    const std::uint8_t este = n++;
    return tabla.anotar(huella_n(este), ip, este, t0).anotacion;
  };
  const auto primero = tabla.anotar(huella_n(n++), {0xC0000201, 1000}, 77, t0);
  REQUIRE(primero.anotacion == Anotacion::anotado);
  REQUIRE(primero.servidor);
  CHECK(primero.servidor->consulta == 77);
  CHECK(primero.servidor->huella == huella_n(1));
  CHECK(primero.servidor->testigo != std::array<std::uint8_t, ventrik::protocolo::kBytesTestigo>{});
  CHECK_FALSE(primero.consulta_cedida);
  CHECK(anotar({0xC0000201, 2000}) == Anotacion::anotado);
  CHECK(anotar({0xC0000201, 3000}) == Anotacion::lleno);
  CHECK(anotar({0xC0000202, 1000}) == Anotacion::anotado);
  CHECK(anotar({0xC0000203, 1000}) == Anotacion::anotado);
  CHECK(anotar({0xC0000204, 1000}) == Anotacion::lleno);
  CHECK(anotar({0xC6336401, 1000}) == Anotacion::anotado);
  for (std::uint8_t i = 0; i < 4; ++i) {
    CHECK(anotar(ipv6_n(0, i)) == Anotacion::anotado);
  }
  CHECK(anotar(ipv6_n(0, 9)) == Anotacion::lleno);
  for (std::uint8_t i = 0; i < 4; ++i) {
    CHECK(anotar(ipv6_n(1, i)) == Anotacion::anotado);
  }
  CHECK(anotar(ipv6_n(2, 0)) == Anotacion::lleno);
  CHECK(tabla.cantidad() == 13);

  const std::uint32_t id = primero.servidor->id;
  CHECK(tabla.por_id(id) == primero.servidor);
  CHECK(tabla.por_huella(huella_n(1)) == primero.servidor);
  CHECK(tabla.por_consulta(77) == primero.servidor);
  CHECK(tabla.por_huella(huella_n(200)) == nullptr);
  CHECK(tabla.por_id(id + 1000) == nullptr);
  tabla.quitar(id);
  CHECK(tabla.por_id(id) == nullptr);
  CHECK(tabla.cantidad() == 12);
  CHECK(anotar({0xC0000204, 1000}) == Anotacion::anotado);
}

TEST_CASE("La tabla de servidores del relay: demasiadas anotaciones nuevas y reemplazos") {
  using namespace std::chrono_literals;
  using ventrik::relay::Anotacion;
  ventrik::relay::OpcionesRelay opciones;
  opciones.anotaciones_por_minuto = 3;
  opciones.casi_lleno = 0;
  const ventrik::relay::Instante t0 = ventrik::relay::Reloj::now();
  ventrik::relay::TablaDeServidores tabla(opciones, t0);
  const auto a = tabla.anotar(huella_n(1), {0x0A000001, 1}, 10, t0);
  REQUIRE(a.anotacion == Anotacion::anotado);
  const auto testigo = a.servidor->testigo;
  const std::uint32_t id = a.servidor->id;
  CHECK(tabla.anotar(huella_n(2), {0x0A000001, 1}, 11, t0).anotacion == Anotacion::anotado);
  CHECK(tabla.anotar(huella_n(3), {0x0A000001, 1}, 12, t0).anotacion == Anotacion::lleno);
  CHECK(tabla.anotar(huella_n(4), {0x0B000001, 1}, 13, t0).anotacion == Anotacion::anotado);
  CHECK(tabla.anotar(huella_n(5), {0x0C000001, 1}, 14, t0).anotacion == Anotacion::demasiado_rapido);

  const auto otra_vez = tabla.anotar(huella_n(1), {0x0A000001, 2}, 20, t0);
  CHECK(otra_vez.anotacion == Anotacion::reemplazo);
  CHECK(otra_vez.servidor == a.servidor);
  REQUIRE(otra_vez.consulta_vieja);
  CHECK(*otra_vez.consulta_vieja == 10);
  CHECK(a.servidor->id == id);
  CHECK(a.servidor->consulta == 20);
  CHECK(a.servidor->testigo != testigo);
  CHECK(tabla.por_consulta(10) == nullptr);
  CHECK(tabla.cantidad() == 3);
  CHECK(tabla.anotar(huella_n(4), {0x0A000001, 3}, 21, t0).anotacion == Anotacion::lleno);
  const auto mudado = tabla.anotar(huella_n(1), {0x0D000001, 1}, 22, t0);
  CHECK(mudado.anotacion == Anotacion::reemplazo);
  CHECK(ventrik::red::misma_ip(a.servidor->ip, {0x0D000001, 1}));
  CHECK(tabla.anotar(huella_n(5), {0x0C000001, 1}, 23, t0 + 21s).anotacion == Anotacion::anotado);
}

TEST_CASE("La tabla de servidores del relay: ceder el lugar de uno sin gente y nunca el de uno con gente") {
  using namespace std::chrono_literals;
  using ventrik::relay::Anotacion;
  auto opciones = opciones_sin_apuro();
  opciones.servidores = 3;
  const ventrik::relay::Instante t0 = ventrik::relay::Reloj::now();
  ventrik::relay::TablaDeServidores tabla(opciones, t0);
  const std::uint32_t a = tabla.anotar(huella_n(1), {0x0A000001, 1}, 1, t0).servidor->id;
  tabla.anotar(huella_n(2), {0x0B000001, 1}, 2, t0 + 1s);
  tabla.anotar(huella_n(3), {0x0C000001, 1}, 3, t0 + 2s);
  CHECK(tabla.anotar(huella_n(4), {0x0D000001, 1}, 4, t0 + 10s).anotacion == Anotacion::lleno);
  CHECK_FALSE(tabla.lugar_para_ceder(t0 + 10s));
  tabla.contar_admitidas(a, 1, t0 + 5s);
  CHECK(tabla.lugar_para_ceder(t0 + 700s) == std::optional<std::size_t>{1});
  const auto d = tabla.anotar(huella_n(4), {0x0D000001, 1}, 4, t0 + 700s);
  CHECK(d.anotacion == Anotacion::anotado);
  CHECK(d.consulta_cedida == std::optional<std::uint32_t>{2});
  CHECK(tabla.por_huella(huella_n(2)) == nullptr);
  CHECK(tabla.cantidad() == 3);
  tabla.contar_admitidas(a, 0, t0 + 800s);
  CHECK(tabla.anotar(huella_n(5), {0x0E000001, 1}, 5, t0 + 1300s).consulta_cedida == std::optional<std::uint32_t>{3});
  CHECK(tabla.anotar(huella_n(6), {0x0F000001, 1}, 6, t0 + 1401s).consulta_cedida == std::optional<std::uint32_t>{4});
  CHECK(tabla.por_id(a) != nullptr);
  for (auto& servidor : tabla.todos()) {
    tabla.contar_admitidas(servidor->id, 2, t0 + 1500s);
  }
  CHECK_FALSE(tabla.lugar_para_ceder(t0 + 100000s));
  CHECK(tabla.anotar(huella_n(7), {0x10000001, 1}, 7, t0 + 100000s).anotacion == Anotacion::lleno);
}

TEST_CASE("La tabla de servidores del relay: bloqueos por servidor con tope") {
  using namespace std::chrono_literals;
  const auto opciones = opciones_sin_apuro();
  const ventrik::relay::Instante t0 = ventrik::relay::Reloj::now();
  ventrik::relay::TablaDeServidores tabla(opciones, t0);
  const std::uint32_t a = tabla.anotar(huella_n(1), {0x0A000001, 1}, 1, t0).servidor->id;
  const std::uint32_t b = tabla.anotar(huella_n(2), {0x0B000001, 1}, 2, t0).servidor->id;
  const ventrik::red::Direccion malo{0xC0000209, 5000};
  tabla.bloquear(a, malo, 10s, t0);
  CHECK(tabla.bloqueada(a, malo, t0 + 9s));
  CHECK(tabla.bloqueada(a, {0xC0000209, 6000}, t0 + 9s));
  CHECK_FALSE(tabla.bloqueada(a, malo, t0 + 10s));
  CHECK_FALSE(tabla.bloqueada(b, malo, t0 + 1s));
  CHECK_FALSE(tabla.bloqueada(a + b + 100, malo, t0));
  tabla.bloquear(a, malo, 100000s, t0);
  CHECK(tabla.bloqueada(a, malo, t0 + 3599s));
  CHECK_FALSE(tabla.bloqueada(a, malo, t0 + 3600s));
  tabla.bloquear(a, {0xC000020A, 1}, 0s, t0);
  CHECK_FALSE(tabla.bloqueada(a, {0xC000020A, 1}, t0));
  tabla.bloquear(a + b + 100, malo, 10s, t0);
  for (std::uint32_t i = 0; i < 300; ++i) {
    tabla.bloquear(a, {0x14000000 + i, 1}, std::chrono::seconds{100 + i}, t0);
  }
  CHECK(tabla.por_id(a)->bloqueadas.size() == ventrik::relay::kMaximoBloqueadas);
  CHECK(tabla.bloqueada(a, {0x14000000 + 299, 1}, t0 + 300s));
}

TEST_CASE("La tabla de servidores del relay: cuota diaria por servidor y por IP") {
  using namespace std::chrono_literals;
  using ventrik::relay::Anotacion;
  auto opciones = opciones_sin_apuro();
  opciones.cuota_diaria_servidor = 1000;
  opciones.cuota_diaria_ip = 1500;
  opciones.servidores = 300;
  const ventrik::relay::Instante t0 = ventrik::relay::Reloj::now();
  ventrik::relay::TablaDeServidores tabla(opciones, t0);
  auto* a = tabla.anotar(huella_n(1), {0x0A000001, 1}, 1, t0).servidor;
  auto* b = tabla.anotar(huella_n(2), {0x0A000001, 2}, 2, t0).servidor;
  REQUIRE(a);
  REQUIRE(b);
  CHECK(tabla.sumar_cuota(*a, 900, t0));
  CHECK_FALSE(tabla.sumar_cuota(*a, 200, t0));
  CHECK(tabla.sumar_cuota(*b, 300, t0));
  CHECK_FALSE(tabla.sumar_cuota(*b, 200, t0));
  tabla.quitar(a->id);
  CHECK(tabla.anotar(huella_n(3), {0x0A000001, 3}, 3, t0 + 1h).anotacion == Anotacion::cuota);
  CHECK(tabla.anotar(huella_n(2), {0x0A000001, 4}, 4, t0 + 1h).anotacion == Anotacion::cuota);
  CHECK(tabla.anotar(huella_n(3), {0x0A000001, 3}, 5, t0 + 25h).anotacion == Anotacion::anotado);
}

TEST_CASE("La tabla de servidores del relay: no guarda cuotas de mas de 256 IPs") {
  using ventrik::relay::Anotacion;
  auto opciones = opciones_sin_apuro();
  opciones.servidores = 300;
  const ventrik::relay::Instante t0 = ventrik::relay::Reloj::now();
  ventrik::relay::TablaDeServidores tabla(opciones, t0);
  std::uint32_t primero = 0;
  for (std::uint32_t i = 0; i < ventrik::relay::kMaximoCuotasPorIp; ++i) {
    ventrik::cifrado::Huella::Bytes huella{};
    huella[0] = static_cast<std::uint8_t>(i);
    huella[1] = 1;
    const auto resultado = tabla.anotar(huella, {0x0A000001 + (i << 8), 1}, i, t0);
    REQUIRE(resultado.anotacion == Anotacion::anotado);
    primero = i == 0 ? resultado.servidor->id : primero;
  }
  CHECK(tabla.anotar(huella_n(9), {0x0B000001, 1}, 900, t0).anotacion == Anotacion::cuota);
  tabla.quitar(primero);
  CHECK(tabla.anotar(huella_n(9), {0x0B000001, 1}, 900, t0).anotacion == Anotacion::anotado);
}

namespace {

ventrik::protocolo::RelayAnotarCodigo codigo_n(std::uint8_t n, std::uint64_t vence_ms) {
  ventrik::protocolo::RelayAnotarCodigo pedido;
  pedido.huella_lenta.fill(n);
  pedido.vence_ms = vence_ms;
  return pedido;
}

ventrik::relay::HuellaLenta lenta_n(std::uint8_t n) {
  ventrik::relay::HuellaLenta huella{};
  huella.fill(n);
  return huella;
}

}

TEST_CASE("Los codigos cortos del relay no se pisan entre servidores y vencen") {
  const std::uint64_t ahora = 1000000;
  const std::uint64_t dia = 24ull * 3600 * 1000;
  ventrik::relay::Codigos codigos(3, 5);
  CHECK(codigos.anotar(1, codigo_n(1, ahora + 5000), ahora));
  CHECK_FALSE(codigos.anotar(2, codigo_n(1, ahora + 5000), ahora));
  CHECK(codigos.buscar(lenta_n(1), ahora) == std::optional<std::uint32_t>{1});
  CHECK(codigos.anotar(1, codigo_n(1, ahora + 9000), ahora));
  CHECK(codigos.buscar(lenta_n(1), ahora + 8999) == std::optional<std::uint32_t>{1});
  CHECK_FALSE(codigos.buscar(lenta_n(1), ahora + 9000));
  CHECK(codigos.cantidad() == 0);
  CHECK_FALSE(codigos.anotar(1, codigo_n(2, ahora - 1), ahora));
  CHECK(codigos.anotar(1, codigo_n(2, 0), ahora));
  CHECK(codigos.buscar(lenta_n(2), ahora + 30 * dia - 1));
  CHECK_FALSE(codigos.buscar(lenta_n(2), ahora + 30 * dia));
  CHECK(codigos.anotar(1, codigo_n(3, ahora + 365 * dia), ahora));
  CHECK_FALSE(codigos.buscar(lenta_n(3), ahora + 30 * dia));
  CHECK_FALSE(codigos.buscar(lenta_n(9), ahora));
}

TEST_CASE("Los codigos cortos del relay tienen tope por servidor y en total, y se quitan") {
  const std::uint64_t ahora = 1000000;
  ventrik::relay::Codigos codigos(3, 5);
  for (std::uint8_t i = 1; i <= 3; ++i) {
    CHECK(codigos.anotar(1, codigo_n(i, ahora + 60000), ahora));
  }
  CHECK_FALSE(codigos.anotar(1, codigo_n(4, ahora + 60000), ahora));
  CHECK(codigos.anotar(1, codigo_n(2, ahora + 70000), ahora));
  CHECK(codigos.anotar(2, codigo_n(10, ahora + 60000), ahora));
  CHECK(codigos.anotar(2, codigo_n(11, ahora + 60000), ahora));
  CHECK_FALSE(codigos.anotar(3, codigo_n(20, ahora + 60000), ahora));
  CHECK(codigos.cantidad() == 5);
  codigos.quitar(2, lenta_n(1));
  CHECK(codigos.buscar(lenta_n(1), ahora) == std::optional<std::uint32_t>{1});
  codigos.quitar(1, lenta_n(1));
  CHECK_FALSE(codigos.buscar(lenta_n(1), ahora));
  CHECK(codigos.anotar(3, codigo_n(20, ahora + 60000), ahora));
  codigos.quitar_de(1);
  CHECK(codigos.cantidad() == 3);
  CHECK_FALSE(codigos.buscar(lenta_n(2), ahora));
  CHECK(codigos.buscar(lenta_n(10), ahora) == std::optional<std::uint32_t>{2});
  CHECK(codigos.buscar(lenta_n(20), ahora) == std::optional<std::uint32_t>{3});
  codigos.quitar_de(99);
  CHECK(codigos.cantidad() == 3);
}

TEST_CASE("La voz del relay: altas, arranca sin numeros") {
  const ventrik::relay::VozDelRelay voz;
  CHECK(voz.numeros() == 0);
}

TEST_CASE("La voz del relay: altas, bajas y tope de numeros por servidor") {
  using Alta = ventrik::relay::VozDelRelay::Alta;
  const ventrik::relay::Instante t0 = ventrik::relay::Reloj::now();
  const auto persona = ipv4(0xC0A80105u, 0);
  ventrik::relay::VozDelRelay voz(2);
  CHECK(voz.alta(1, ventrik::protocolo::kSinNumero, 7, persona, t0) == Alta::ocupado);
  CHECK(voz.alta(1, 10, 7, persona, t0) == Alta::hecha);
  CHECK(voz.alta(2, 10, 8, persona, t0) == Alta::ocupado);
  CHECK(voz.alta(1, 10, 7, persona, t0) == Alta::hecha);
  CHECK(voz.alta(1, 11, 7, persona, t0) == Alta::hecha);
  CHECK(voz.alta(1, 12, 9, persona, t0) == Alta::demasiados);
  CHECK(voz.alta(1, 11, 7, persona, t0) == Alta::hecha);
  CHECK(voz.alta(2, 12, 8, persona, t0) == Alta::hecha);
  CHECK(voz.numeros() == 3);
  voz.baja(2, 10);
  CHECK(voz.numeros() == 3);
  voz.baja(1, 10);
  CHECK(voz.numeros() == 2);
  CHECK(voz.alta(1, 13, 9, persona, t0) == Alta::hecha);
  voz.baja_del_puente(99);
  CHECK(voz.numeros() == 3);
  voz.baja_del_puente(7);
  CHECK(voz.numeros() == 2);
  CHECK(voz.alta(2, 13, 8, persona, t0) == Alta::ocupado);
  voz.baja(1, 99);
  CHECK(voz.numeros() == 2);
}

namespace {

std::array<std::uint8_t, 32> lleno_de(std::uint8_t n) {
  std::array<std::uint8_t, 32> valor{};
  valor.fill(n);
  return valor;
}

std::vector<std::uint8_t> control_de(ventrik::protocolo::TipoDeControlUdp tipo, const std::array<std::uint8_t, 32>& valor) {
  ventrik::protocolo::ControlUdp control;
  control.tipo = tipo;
  control.valor = valor;
  return ventrik::protocolo::armar_control_udp(control);
}

std::vector<std::uint8_t> voz_de(std::uint64_t numero, std::size_t largo) {
  std::vector<std::uint8_t> dtls(13 + largo, 0x5A);
  dtls[0] = 23;
  dtls[1] = 0xFE;
  dtls[2] = 0xFD;
  dtls[11] = static_cast<std::uint8_t>(largo >> 8);
  dtls[12] = static_cast<std::uint8_t>(largo & 0xFF);
  std::vector<std::uint8_t> salida;
  REQUIRE(ventrik::protocolo::poner_numero(numero, dtls, salida));
  return salida;
}

std::array<std::uint8_t, 32> confirmar(ventrik::relay::VozDelRelay& voz, const ventrik::red::Direccion& desde,
                                       const std::array<std::uint8_t, 32>& testigo, ventrik::relay::Instante ahora) {
  const auto pedido = control_de(ventrik::protocolo::TipoDeControlUdp::testigo, testigo);
  const auto ida = voz.recibir(desde, pedido, ahora);
  std::array<std::uint8_t, 32> valor{};
  REQUIRE(ida.destino);
  CHECK(*ida.destino == desde);
  CHECK_FALSE(ida.es_voz);
  REQUIRE(ida.datos.size() == 41);
  CHECK(ida.datos.size() <= pedido.size());
  CHECK(ida.datos[8] == static_cast<std::uint8_t>(ventrik::protocolo::TipoDeControlUdp::ida_y_vuelta));
  std::copy(ida.datos.begin() + 9, ida.datos.end(), valor.begin());
  CHECK(voz.recibir(desde, control_de(ventrik::protocolo::TipoDeControlUdp::eco, valor), ahora).destino == std::nullopt);
  return valor;
}

}

TEST_CASE("La voz del relay: el camino del servidor se confirma con ida y vuelta") {
  using ventrik::protocolo::TipoDeControlUdp;
  const ventrik::relay::Instante t0 = ventrik::relay::Reloj::now();
  const auto servidor = ipv4(0x0A000001u, 5000);
  const auto otro = ipv4(0x0A000002u, 5000);
  ventrik::relay::VozDelRelay voz;
  voz.servidor_nuevo(1, lleno_de(1));
  CHECK_FALSE(voz.camino_de(1));
  CHECK_FALSE(voz.recibir(servidor, control_de(TipoDeControlUdp::testigo, lleno_de(2)), t0).destino);
  const auto pedido = control_de(TipoDeControlUdp::testigo, lleno_de(1));
  const auto ida = voz.recibir(servidor, pedido, t0);
  REQUIRE(ida.destino);
  CHECK(*ida.destino == servidor);
  CHECK(ida.servidor == 1);
  CHECK_FALSE(ida.es_voz);
  REQUIRE(ida.datos.size() == 41);
  std::array<std::uint8_t, 32> valor{};
  std::copy(ida.datos.begin() + 9, ida.datos.end(), valor.begin());
  CHECK_FALSE(voz.recibir(servidor, pedido, t0 + std::chrono::milliseconds(500)).destino);
  CHECK_FALSE(voz.recibir(servidor, control_de(TipoDeControlUdp::eco, lleno_de(3)), t0).destino);
  CHECK_FALSE(voz.camino_de(1));
  CHECK_FALSE(voz.recibir(servidor, control_de(TipoDeControlUdp::ida_y_vuelta, valor), t0).destino);
  CHECK_FALSE(voz.recibir(servidor, control_de(TipoDeControlUdp::prueba, valor), t0).destino);
  CHECK_FALSE(voz.camino_de(1));
  CHECK_FALSE(voz.recibir(servidor, control_de(TipoDeControlUdp::eco, valor), t0 + std::chrono::seconds(1)).destino);
  REQUIRE(voz.camino_de(1));
  CHECK(*voz.camino_de(1) == servidor);
  CHECK_FALSE(voz.recibir(otro, control_de(TipoDeControlUdp::eco, valor), t0 + std::chrono::seconds(1)).destino);
  CHECK(*voz.camino_de(1) == servidor);

  voz.servidor_nuevo(2, lleno_de(9));
  const auto ida2 = voz.recibir(otro, control_de(TipoDeControlUdp::testigo, lleno_de(9)), t0);
  REQUIRE(ida2.destino);
  std::array<std::uint8_t, 32> valor2{};
  std::copy(ida2.datos.begin() + 9, ida2.datos.end(), valor2.begin());
  voz.recibir(otro, control_de(TipoDeControlUdp::eco, valor2), t0 + ventrik::relay::kEsperaDeEco);
  CHECK_FALSE(voz.camino_de(2));
  const auto ida3 = voz.recibir(otro, control_de(TipoDeControlUdp::testigo, lleno_de(9)), t0 + std::chrono::seconds(11));
  REQUIRE(ida3.destino);
  std::copy(ida3.datos.begin() + 9, ida3.datos.end(), valor2.begin());
  voz.recibir(otro, control_de(TipoDeControlUdp::eco, valor2), t0 + std::chrono::seconds(12));
  REQUIRE(voz.camino_de(2));
  CHECK(*voz.camino_de(2) == otro);
  voz.recibir(otro, control_de(TipoDeControlUdp::eco, valor2), t0 + std::chrono::seconds(12));
  voz.servidor_nuevo(2, lleno_de(8));
  REQUIRE(voz.camino_de(2));
  CHECK_FALSE(voz.recibir(otro, control_de(TipoDeControlUdp::testigo, lleno_de(9)), t0 + std::chrono::seconds(20)).destino);

  std::vector<std::uint8_t> malo(41, 0);
  malo[8] = 9;
  CHECK_FALSE(voz.recibir(servidor, malo, t0).destino);
  CHECK_FALSE(voz.recibir(servidor, std::vector<std::uint8_t>(8, 0), t0).destino);
  CHECK_FALSE(voz.recibir(servidor, std::vector<std::uint8_t>(), t0).destino);
}

TEST_CASE("La voz del relay: descarta UDP sin numero valido y no manda a direcciones sin comprobar mas de lo recibido") {
  using Alta = ventrik::relay::VozDelRelay::Alta;
  const ventrik::relay::Instante t0 = ventrik::relay::Reloj::now();
  const auto servidor = ipv4(0x0A000001u, 5000);
  const auto persona_ip = ipv4(0xC0A80105u, 0);
  const auto persona = ipv4(0xC0A80105u, 41000);
  const auto ajena = ipv4(0xC0A80199u, 42000);
  const auto ajena2 = ipv4(0xC0A80199u, 42001);
  ventrik::relay::VozDelRelay voz;
  voz.servidor_nuevo(1, lleno_de(1));
  REQUIRE(voz.alta(1, 42, 5, persona_ip, t0) == Alta::hecha);
  CHECK_FALSE(voz.recibir(persona, voz_de(42, 40), t0).destino);
  confirmar(voz, servidor, lleno_de(1), t0);
  REQUIRE(voz.camino_de(1));

  const auto de_persona = voz_de(42, 40);
  const auto ida = voz.recibir(persona, de_persona, t0);
  REQUIRE(ida.destino);
  CHECK(*ida.destino == servidor);
  CHECK(ida.es_voz);
  CHECK(ida.servidor == 1);
  CHECK(ida.datos.data() == de_persona.data());
  CHECK(ida.datos.size() == de_persona.size());

  CHECK_FALSE(voz.recibir(persona, voz_de(43, 40), t0).destino);
  auto sin_dtls = voz_de(42, 40);
  sin_dtls[8] = 99;
  CHECK_FALSE(voz.recibir(persona, sin_dtls, t0).destino);
  CHECK_FALSE(voz.recibir(persona, std::vector<std::uint8_t>(5, 1), t0).destino);
  std::vector<std::uint8_t> numero_cero = voz_de(42, 40);
  std::fill(numero_cero.begin(), numero_cero.begin() + 8, std::uint8_t{0});
  CHECK_FALSE(voz.recibir(persona, numero_cero, t0).destino);

  const auto grande = voz_de(42, 900);
  const auto vuelta = voz.recibir(servidor, grande, t0);
  REQUIRE(vuelta.destino);
  CHECK(*vuelta.destino == persona);
  CHECK(vuelta.es_voz);
  CHECK(vuelta.datos.data() == grande.data());

  REQUIRE(voz.alta(1, 50, 5, persona_ip, t0) == Alta::hecha);
  CHECK_FALSE(voz.recibir(servidor, voz_de(50, 20), t0).destino);
  const auto de_ajena = voz_de(50, 40);
  REQUIRE(voz.recibir(ajena, de_ajena, t0).destino);
  const std::size_t chico = de_ajena.size() / 2;
  const auto a_ajena = voz.recibir(servidor, voz_de(50, chico - 21), t0);
  REQUIRE(a_ajena.destino);
  CHECK(*a_ajena.destino == ajena);
  CHECK_FALSE(voz.recibir(servidor, voz_de(50, chico - 21 + 4), t0).destino);
  CHECK(voz.recibir(servidor, voz_de(50, chico - 21), t0).destino);
  CHECK_FALSE(voz.recibir(servidor, voz_de(50, 13), t0).destino);
  REQUIRE(voz.recibir(ajena2, voz_de(50, 40), t0).destino);
  const auto mudada = voz.recibir(servidor, voz_de(50, chico - 21), t0);
  REQUIRE(mudada.destino);
  CHECK(*mudada.destino == ajena2);
  CHECK_FALSE(voz.recibir(servidor, voz_de(50, 400), t0).destino);
}

TEST_CASE("La voz del relay: un servidor falso no recibe la voz de otro") {
  using Alta = ventrik::relay::VozDelRelay::Alta;
  using ventrik::protocolo::TipoDeControlUdp;
  const ventrik::relay::Instante t0 = ventrik::relay::Reloj::now();
  const auto bueno = ipv4(0x0A000001u, 5000);
  const auto falso = ipv4(0x0A000009u, 5000);
  const auto persona_ip = ipv4(0xC0A80105u, 0);
  const auto persona = ipv4(0xC0A80105u, 41000);
  ventrik::relay::VozDelRelay voz;
  voz.servidor_nuevo(1, lleno_de(1));
  voz.servidor_nuevo(2, lleno_de(2));
  confirmar(voz, bueno, lleno_de(1), t0);
  confirmar(voz, falso, lleno_de(2), t0);
  REQUIRE(voz.alta(1, 42, 5, persona_ip, t0) == Alta::hecha);
  CHECK(voz.alta(2, 42, 6, persona_ip, t0) == Alta::ocupado);
  CHECK_FALSE(voz.recibir(falso, control_de(TipoDeControlUdp::testigo, lleno_de(7)), t0).destino);

  const auto de_persona = voz_de(42, 40);
  const auto ida = voz.recibir(persona, de_persona, t0);
  REQUIRE(ida.destino);
  CHECK(*ida.destino == bueno);
  CHECK_FALSE(voz.recibir(falso, voz_de(42, 20), t0).destino);
  CHECK(voz.recibir(bueno, voz_de(42, 20), t0).destino);

  voz.recibir(falso, control_de(TipoDeControlUdp::aviso, lleno_de(0)), t0 + std::chrono::seconds(80));
  voz.recibir(persona, de_persona, t0 + std::chrono::seconds(100));
  voz.vencer(t0 + std::chrono::seconds(100));
  CHECK_FALSE(voz.camino_de(1));
  REQUIRE(voz.camino_de(2));
  CHECK(*voz.camino_de(2) == falso);
  CHECK(voz.numeros() == 1);
  CHECK_FALSE(voz.recibir(persona, de_persona, t0 + std::chrono::seconds(100)).destino);
  voz.vencer(t0 + std::chrono::seconds(220));
  CHECK(voz.numeros() == 0);
  CHECK_FALSE(voz.camino_de(2));

  voz.servidor_nuevo(1, lleno_de(1));
  confirmar(voz, bueno, lleno_de(1), t0 + std::chrono::seconds(300));
  REQUIRE(voz.alta(1, 42, 5, persona_ip, t0 + std::chrono::seconds(300)) == Alta::hecha);
  voz.servidor_fuera(1);
  CHECK(voz.numeros() == 0);
  CHECK_FALSE(voz.camino_de(1));
  CHECK_FALSE(voz.recibir(persona, de_persona, t0 + std::chrono::seconds(300)).destino);
  CHECK(voz.alta(2, 42, 6, persona_ip, t0 + std::chrono::seconds(300)) == Alta::hecha);
}

namespace {

ventrik::protocolo::SaludoBinario saludo_de(ventrik::protocolo::ClaseDeSaludo clase,
                                            const std::array<std::uint8_t, 32>& valor) {
  ventrik::protocolo::SaludoBinario saludo;
  saludo.clase = clase;
  saludo.valor = valor;
  return saludo;
}

}

TEST_CASE("Los puentes del relay: el saludo da un pase que se usa una sola vez") {
  using namespace std::chrono_literals;
  using ventrik::protocolo::ClaseDeSaludo;
  using ventrik::relay::Admision;
  using ventrik::relay::EtapaPuente;
  using ventrik::relay::Llamado;
  auto opciones = opciones_sin_apuro();
  opciones.medias_por_ip = 1;
  const ventrik::relay::Instante t0 = ventrik::relay::Reloj::now();
  ventrik::relay::TablaDeServidores tabla(opciones, t0);
  const auto ip_servidor = ipv4(0x0A000001u, 5000);
  const auto anotado = tabla.anotar(huella_n(1), ip_servidor, 7, t0);
  REQUIRE(anotado.servidor);
  const std::uint32_t id = anotado.servidor->id;
  ventrik::relay::Puentes puentes(opciones);
  CHECK(puentes.proximo_plazo() == ventrik::relay::Instante::max());
  const auto persona = ipv4(0xC0A80105u, 41000);

  auto* puente = puentes.nuevo(ventrik::red::Socket(), persona, t0);
  REQUIRE(puente);
  CHECK(puente->etapa == EtapaPuente::saludando);
  CHECK(puente->id != 0);
  CHECK(puentes.proximo_plazo() == t0 + opciones.plazo_puente);
  CHECK_FALSE(puentes.nuevo(ventrik::red::Socket(), ipv4(0xC0A80105u, 41001), t0));
  CHECK(puentes.revisar_saludo(*puente, saludo_de(ClaseDeSaludo::datos, huella_n(1)), tabla, t0) == Llamado::cortar);
  CHECK(puentes.revisar_saludo(*puente, saludo_de(ClaseDeSaludo::puente, huella_n(2)), tabla, t0) == Llamado::cortar);
  CHECK(puentes.revisar_saludo(*puente, saludo_de(ClaseDeSaludo::puente, huella_n(1)), tabla, t0) ==
        Llamado::avisar_al_servidor);
  CHECK(puente->etapa == EtapaPuente::esperando_datos);
  CHECK(puente->servidor == id);
  CHECK(puentes.proximo_plazo() == t0 + opciones.vence_pase);
  const auto pase = puente->pase;
  CHECK(pase != ventrik::protocolo::Pase32{});
  auto otro_pase = pase;
  otro_pase[0] = static_cast<std::uint8_t>(otro_pase[0] ^ 1);

  ventrik::red::Socket uno;
  CHECK_FALSE(puentes.unir(uno, ip_servidor, saludo_de(ClaseDeSaludo::puente, pase), tabla, t0));
  CHECK_FALSE(puentes.unir(uno, ip_servidor, saludo_de(ClaseDeSaludo::datos, otro_pase), tabla, t0));
  CHECK_FALSE(puentes.unir(uno, ipv4(0x0A000002u, 5000), saludo_de(ClaseDeSaludo::datos, pase), tabla, t0));
  CHECK(puente->etapa == EtapaPuente::esperando_datos);
  CHECK(puentes.unir(uno, ipv4(0x0A000001u, 6000), saludo_de(ClaseDeSaludo::datos, pase), tabla, t0 + 1s));
  CHECK(puente->etapa == EtapaPuente::unido);
  ventrik::red::Socket dos;
  CHECK_FALSE(puentes.unir(dos, ip_servidor, saludo_de(ClaseDeSaludo::datos, pase), tabla, t0 + 1s));
  CHECK(puentes.por_pase(id, pase) == puente);
  CHECK_FALSE(puentes.por_pase(id + 1, pase));
  CHECK_FALSE(puentes.por_pase(id, otro_pase));
  CHECK(puentes.admitidas(id) == 0);
  CHECK(puentes.admitir(id, otro_pase, 16) == Admision::no_esta);
  CHECK(puentes.admitir(id + 1, pase, 16) == Admision::no_esta);
  CHECK(puentes.admitir(id, pase, 16) == Admision::admitida);
  CHECK(puente->etapa == EtapaPuente::admitido);
  CHECK(puentes.admitidas(id) == 1);
  CHECK(puentes.admitir(id, pase, 16) == Admision::admitida);
  CHECK(puentes.admitidas(id) == 1);

  auto* tarde = puentes.nuevo(ventrik::red::Socket(), persona, t0 + 2s);
  REQUIRE(tarde);
  const std::uint32_t id_tarde = tarde->id;
  CHECK(id_tarde != puente->id);
  REQUIRE(puentes.revisar_saludo(*tarde, saludo_de(ClaseDeSaludo::puente, huella_n(1)), tabla, t0 + 2s) ==
          Llamado::avisar_al_servidor);
  CHECK(tarde->pase != pase);
  ventrik::red::Socket tres;
  CHECK_FALSE(puentes.unir(tres, ip_servidor, saludo_de(ClaseDeSaludo::datos, tarde->pase), tabla, t0 + 12s));
  puentes.vencer(t0 + 11s);
  CHECK_FALSE(tarde->cortar);
  puentes.vencer(t0 + 12s);
  CHECK(tarde->cortar);
  CHECK_FALSE(puente->cortar);
  CHECK(puentes.quitar_cortados() == std::vector<std::uint32_t>{id_tarde});
  CHECK(puentes.todos().size() == 1);
  CHECK(puentes.proximo_plazo() == t0 + 1s + opciones.inactividad_puente);
  puentes.vencer(t0 + 1s + opciones.inactividad_puente - 1s);
  CHECK_FALSE(puente->cortar);
  puentes.vencer(t0 + 1s + opciones.inactividad_puente);
  CHECK(puente->cortar);
  CHECK(puentes.quitar_cortados().size() == 1);
  CHECK(puentes.todos().empty());

  auto* sin_admitir = puentes.nuevo(ventrik::red::Socket(), persona, t0 + 200s);
  REQUIRE(sin_admitir);
  REQUIRE(puentes.revisar_saludo(*sin_admitir, saludo_de(ClaseDeSaludo::puente, huella_n(1)), tabla, t0 + 200s) ==
          Llamado::avisar_al_servidor);
  ventrik::red::Socket cuatro;
  REQUIRE(puentes.unir(cuatro, ip_servidor, saludo_de(ClaseDeSaludo::datos, sin_admitir->pase), tabla, t0 + 200s));
  puentes.vencer(t0 + 200s + opciones.tiempo_para_saludar - 1s);
  CHECK_FALSE(sin_admitir->cortar);
  puentes.vencer(t0 + 200s + opciones.tiempo_para_saludar);
  CHECK(sin_admitir->cortar);
}

TEST_CASE("Los puentes del relay: topes a medio saludar, sin admitir, admitidas y en total") {
  using namespace std::chrono_literals;
  using ventrik::protocolo::ClaseDeSaludo;
  using ventrik::relay::Admision;
  using ventrik::relay::Llamado;
  auto opciones = opciones_sin_apuro();
  opciones.medias_por_servidor = 2;
  opciones.otras_por_servidor = 3;
  opciones.otras_por_ip = 1;
  opciones.puentes_en_total = 6;
  opciones.cuota_diaria_servidor = 100000;
  const ventrik::relay::Instante t0 = ventrik::relay::Reloj::now();
  ventrik::relay::TablaDeServidores tabla(opciones, t0);
  const auto ip_servidor = ipv4(0x0A000001u, 5000);
  const auto anotado = tabla.anotar(huella_n(1), ip_servidor, 7, t0);
  REQUIRE(anotado.servidor);
  const std::uint32_t id = anotado.servidor->id;
  ventrik::relay::Puentes puentes(opciones);
  const auto pedir = [&](std::uint32_t byte) {
    auto* puente = puentes.nuevo(ventrik::red::Socket(), ipv4(0xC0A80100u + byte, 40000), t0);
    REQUIRE(puente);
    const Llamado llamado = puentes.revisar_saludo(*puente, saludo_de(ClaseDeSaludo::puente, huella_n(1)), tabla, t0);
    return std::make_pair(puente, llamado);
  };
  const auto unir = [&](ventrik::relay::Puente* puente) {
    ventrik::red::Socket datos;
    return puentes.unir(datos, ip_servidor, saludo_de(ClaseDeSaludo::datos, puente->pase), tabla, t0);
  };

  const auto a = pedir(1);
  CHECK(a.second == Llamado::avisar_al_servidor);
  const auto b = pedir(2);
  CHECK(b.second == Llamado::avisar_al_servidor);
  const auto c = pedir(3);
  CHECK(c.second == Llamado::lleno);
  c.first->cortar = true;
  CHECK(puentes.quitar_cortados().size() == 1);
  CHECK(unir(a.first));
  const auto d = pedir(1);
  CHECK(d.second == Llamado::lleno);
  d.first->cortar = true;
  puentes.quitar_cortados();
  CHECK(unir(b.first));
  const auto e = pedir(4);
  REQUIRE(e.second == Llamado::avisar_al_servidor);
  CHECK(unir(e.first));
  const auto f = pedir(5);
  CHECK(f.second == Llamado::lleno);
  f.first->cortar = true;
  puentes.quitar_cortados();

  CHECK(puentes.admitir(id, a.first->pase, 2) == Admision::admitida);
  CHECK(puentes.admitir(id, b.first->pase, 2) == Admision::admitida);
  CHECK(puentes.admitir(id, e.first->pase, 2) == Admision::lleno);
  CHECK(e.first->cortar);
  CHECK(puentes.admitidas(id) == 2);
  puentes.quitar_cortados();

  tabla.bloquear(id, ipv4(0xC0A80109u, 0), 60s, t0);
  const auto g = pedir(9);
  CHECK(g.second == Llamado::cortar);
  g.first->cortar = true;
  puentes.quitar_cortados();

  for (std::uint32_t i = 10; i < 14; ++i) {
    CHECK(puentes.nuevo(ventrik::red::Socket(), ipv4(0xC0A80100u + i, 40000), t0));
  }
  CHECK(puentes.todos().size() == 6);
  CHECK_FALSE(puentes.nuevo(ventrik::red::Socket(), ipv4(0xC0A80120u, 40000), t0));

  puentes.cortar_ip(id + 1, ipv4(0xC0A80101u, 0));
  CHECK_FALSE(a.first->cortar);
  puentes.cortar_ip(id, ipv4(0xC0A80101u, 0));
  CHECK(a.first->cortar);
  CHECK_FALSE(b.first->cortar);
  puentes.cortar_servidor(id);
  CHECK(b.first->cortar);
  CHECK(puentes.quitar_cortados().size() == 2);
  CHECK(puentes.todos().size() == 4);
  CHECK(puentes.admitidas(id) == 0);

  CHECK_FALSE(tabla.sumar_cuota(*anotado.servidor, 200000, t0));
  const auto h = pedir(20);
  CHECK(h.second == Llamado::lleno);
}

namespace {

struct PuenteDePrueba {
  Par programa = par_de_sockets();
  Par servidor = par_de_sockets();
  ventrik::relay::Puente puente;
  PuenteDePrueba() {
    puente.etapa = ventrik::relay::EtapaPuente::admitido;
    puente.programa.socket = std::move(programa.servidor);
    puente.punta_servidor.socket = std::move(servidor.cliente);
  }
};

std::vector<std::uint8_t> registro_tls(std::uint8_t tipo, std::size_t largo) {
  std::vector<std::uint8_t> datos = {tipo, 3, 3, static_cast<std::uint8_t>(largo >> 8),
                                     static_cast<std::uint8_t>(largo & 0xFF)};
  datos.resize(5 + largo, 0x42);
  return datos;
}

}

TEST_CASE("El bombeo de los puentes del relay pasa TLS de punta a punta") {
  using namespace std::chrono_literals;
  const auto opciones = opciones_sin_apuro();
  const ventrik::relay::Instante t0 = ventrik::relay::Reloj::now();
  ventrik::relay::TablaDeServidores tabla(opciones, t0);
  const auto anotado = tabla.anotar(huella_n(1), ipv4(0x7F000001u, 5000), 7, t0);
  REQUIRE(anotado.servidor);
  ventrik::relay::CubetaDeBytes total(1000000, t0);
  PuenteDePrueba prueba;
  auto& puente = prueba.puente;

  const auto hola = registro_tls(22, 40);
  REQUIRE(ventrik::relay::enviar_tcp(prueba.programa.cliente, hola) == std::optional<std::size_t>{hola.size()});
  esperar_datos(puente.programa.socket);
  ventrik::relay::Permisos leer_programa;
  leer_programa.leer_programa = true;
  CHECK(ventrik::relay::bombear(puente, *anotado.servidor, tabla, total, leer_programa, t0 + 1s) == hola.size());
  CHECK(puente.punta_servidor.salida == hola);
  CHECK(puente.ultimo_dato == t0 + 1s);
  CHECK_FALSE(puente.cortar);
  ventrik::relay::Permisos escribir_servidor;
  escribir_servidor.escribir_servidor = true;
  CHECK(ventrik::relay::bombear(puente, *anotado.servidor, tabla, total, escribir_servidor, t0 + 1s) == 0);
  CHECK(puente.punta_servidor.salida.empty());
  esperar_datos(prueba.servidor.servidor);
  std::array<std::uint8_t, 256> llegada{};
  const auto leido = ventrik::relay::recibir_tcp(prueba.servidor.servidor, llegada);
  REQUIRE(leido.estado == ventrik::relay::Lectura::datos);
  CHECK(std::vector<std::uint8_t>(llegada.begin(), llegada.begin() + static_cast<std::ptrdiff_t>(leido.largo)) == hola);

  const auto respuesta = registro_tls(22, 30);
  REQUIRE(ventrik::relay::enviar_tcp(prueba.servidor.servidor, respuesta));
  esperar_datos(puente.punta_servidor.socket);
  ventrik::relay::Permisos todo{true, true, true, true};
  CHECK(ventrik::relay::bombear(puente, *anotado.servidor, tabla, total, todo, t0 + 2s) == respuesta.size());
  CHECK(puente.programa.salida == respuesta);
  CHECK(ventrik::relay::bombear(puente, *anotado.servidor, tabla, total, todo, t0 + 2s) == 0);
  CHECK(puente.programa.salida.empty());
  CHECK_FALSE(puente.cortar);

  prueba.programa.cliente = ventrik::red::Socket();
  esperar_datos(puente.programa.socket);
  ventrik::relay::bombear(puente, *anotado.servidor, tabla, total, leer_programa, t0 + 3s);
  CHECK(puente.programa.cerrada);
  CHECK(puente.cortar);
}

TEST_CASE("El bombeo de los puentes del relay frena sin lugar y corta lo que no es TLS") {
  using namespace std::chrono_literals;
  auto opciones = opciones_sin_apuro();
  opciones.cuota_diaria_servidor = 1000;
  const ventrik::relay::Instante t0 = ventrik::relay::Reloj::now();
  ventrik::relay::TablaDeServidores tabla(opciones, t0);
  const auto anotado = tabla.anotar(huella_n(1), ipv4(0x7F000001u, 5000), 7, t0);
  REQUIRE(anotado.servidor);
  ventrik::relay::Permisos leer_servidor;
  leer_servidor.leer_servidor = true;

  {
    PuenteDePrueba prueba;
    ventrik::relay::CubetaDeBytes vacia(0, t0);
    CHECK_FALSE(ventrik::relay::quiere_leer(prueba.puente.punta_servidor, prueba.puente.programa, *anotado.servidor,
                                            vacia, true, t0));
    ventrik::relay::CubetaDeBytes total(1000000, t0);
    CHECK(ventrik::relay::quiere_leer(prueba.puente.punta_servidor, prueba.puente.programa, *anotado.servidor, total,
                                      true, t0));
    prueba.puente.programa.salida.resize(ventrik::relay::kSalidaMaximaDePuente);
    CHECK_FALSE(ventrik::relay::quiere_leer(prueba.puente.punta_servidor, prueba.puente.programa, *anotado.servidor,
                                            total, true, t0));
    prueba.puente.programa.salida.clear();
    const auto datos = registro_tls(22, 20);
    REQUIRE(ventrik::relay::enviar_tcp(prueba.servidor.servidor, datos));
    esperar_datos(prueba.puente.punta_servidor.socket);
    CHECK(ventrik::relay::bombear(prueba.puente, *anotado.servidor, tabla, vacia, leer_servidor, t0) == 0);
    CHECK(prueba.puente.programa.salida.empty());
    prueba.puente.etapa = ventrik::relay::EtapaPuente::esperando_datos;
    CHECK(ventrik::relay::bombear(prueba.puente, *anotado.servidor, tabla, total, leer_servidor, t0) == 0);
    prueba.puente.etapa = ventrik::relay::EtapaPuente::unido;
    CHECK(ventrik::relay::bombear(prueba.puente, *anotado.servidor, tabla, total, leer_servidor, t0) == datos.size());
    CHECK_FALSE(prueba.puente.cortar);
  }

  {
    PuenteDePrueba prueba;
    ventrik::relay::CubetaDeBytes total(1000000, t0);
    const std::string texto = "GET / HTTP/1.1\r\n\r\n";
    REQUIRE(ventrik::relay::enviar_tcp(prueba.servidor.servidor,
                                       gsl::span<const std::uint8_t>(reinterpret_cast<const std::uint8_t*>(texto.data()),
                                                                     texto.size())));
    esperar_datos(prueba.puente.punta_servidor.socket);
    ventrik::relay::bombear(prueba.puente, *anotado.servidor, tabla, total, leer_servidor, t0);
    CHECK(prueba.puente.cortar);
    CHECK(prueba.puente.programa.salida.empty());
  }

  {
    PuenteDePrueba prueba;
    ventrik::relay::CubetaDeBytes total(1000000, t0);
    const auto grande = registro_tls(22, 4000);
    REQUIRE(ventrik::relay::enviar_tcp(prueba.servidor.servidor, grande));
    esperar_datos(prueba.puente.punta_servidor.socket);
    ventrik::relay::bombear(prueba.puente, *anotado.servidor, tabla, total, leer_servidor, t0);
    CHECK(prueba.puente.cortar);
  }
}

TEST_CASE("La cabecera de la prueba de puerto del relay") {
  static_assert(ventrik::relay::kMaximoIpsDePrueba == 4096);
  static_assert(!std::is_copy_constructible_v<ventrik::relay::PruebasDePuerto>);
  const ventrik::relay::PruebaTerminada vacia;
  CHECK(vacia.consulta == 0);
  CHECK(vacia.resultado.tcp == ventrik::protocolo::ResultadoDePrueba::no_probado);
  CHECK(ventrik::relay::InicioDePrueba::numero != ventrik::relay::InicioDePrueba::ocupado);
}

namespace {

ventrik::protocolo::RelayPedirPrueba pedido_de(std::uint16_t puerto, bool tcp, bool udp) {
  ventrik::protocolo::RelayPedirPrueba pedido;
  pedido.puerto = puerto;
  pedido.tcp = tcp;
  pedido.udp = udp;
  return pedido;
}

struct PuertoAProbar {
  ventrik::red::Socket escucha = ventrik::red::escuchar(ventrik::red::Direccion{0x7F000001, 0});
  std::uint16_t puerto = 0;
  ventrik::red::Socket udp;
  ventrik::red::Socket relay_udp = ventrik::red::abrir_udp(ventrik::red::Direccion{0x7F000001, 0});
  ventrik::red::Socket aceptado;
  std::vector<std::uint8_t> juntado;
  PuertoAProbar() {
    for (int intento = 0; intento < 20 && !udp.valido(); ++intento) {
      if (intento > 0) {
        escucha = ventrik::red::escuchar(ventrik::red::Direccion{0x7F000001, 0});
      }
      REQUIRE(escucha.valido());
      const auto local = ventrik::red::direccion_local(escucha);
      REQUIRE(local);
      puerto = local->puerto;
      udp = ventrik::red::abrir_udp(ventrik::red::Direccion{0x7F000001, puerto});
    }
    REQUIRE(udp.valido());
    REQUIRE(relay_udp.valido());
  }
};

std::vector<ventrik::relay::PruebaTerminada> correr_prueba(ventrik::relay::PruebasDePuerto& pruebas, PuertoAProbar& puerto,
                                                           bool contestar_udp, std::uint8_t cambio) {
  using namespace std::chrono_literals;
  const auto hasta = ventrik::relay::Reloj::now() + 8s;
  std::array<std::uint8_t, 256> lectura{};
  while (ventrik::relay::Reloj::now() < hasta) {
    auto listas = pruebas.avanzar(puerto.relay_udp, ventrik::red::Socket(), ventrik::relay::Reloj::now());
    if (!listas.empty()) {
      return listas;
    }
    bool fallo = false;
    if (!puerto.aceptado.valido() && puerto.escucha.valido()) {
      if (auto nuevo = ventrik::red::aceptar(puerto.escucha, fallo)) {
        puerto.aceptado = std::move(nuevo->first);
      }
    }
    if (puerto.aceptado.valido()) {
      const auto leido = ventrik::relay::recibir_tcp(puerto.aceptado, lectura);
      if (leido.estado == ventrik::relay::Lectura::datos) {
        puerto.juntado.insert(puerto.juntado.end(), lectura.begin(),
                              lectura.begin() + static_cast<std::ptrdiff_t>(leido.largo));
        if (puerto.juntado.size() == ventrik::protocolo::kBytesSaludoBinario) {
          std::vector<std::uint8_t> respuesta = puerto.juntado;
          respuesta.back() = static_cast<std::uint8_t>(respuesta.back() ^ cambio);
          REQUIRE(ventrik::relay::enviar_tcp(puerto.aceptado, respuesta));
        }
      }
    }
    if (const auto recibido = ventrik::red::recibir_de(puerto.udp, lectura)) {
      if (contestar_udp && recibido->largo > 0) {
        lectura[recibido->largo - 1] = static_cast<std::uint8_t>(lectura[recibido->largo - 1] ^ cambio);
        ventrik::red::enviar_a(puerto.udp, recibido->origen,
                               gsl::span<const std::uint8_t>(lectura.data(), recibido->largo));
      }
    }
    if (const auto eco = ventrik::red::recibir_de(puerto.relay_udp, lectura)) {
      pruebas.eco_udp(eco->origen, gsl::span<const std::uint8_t>(lectura.data(), eco->largo));
    }
    Sleep(5);
  }
  return {};
}

}

TEST_CASE("La prueba de puerto del relay: pedir, misma red, topes y plazos") {
  using namespace std::chrono_literals;
  using ventrik::relay::InicioDePrueba;
  ventrik::relay::OpcionesRelay opciones;
  opciones.pruebas_a_la_vez = 2;
  opciones.pruebas_por_hora_total = 3;
  const ventrik::relay::Instante t0 = ventrik::relay::Reloj::now();
  ventrik::relay::PruebasDePuerto pruebas(opciones, t0);
  CHECK(pruebas.proximo_plazo() == ventrik::relay::Instante::max());
  const auto pedido = pedido_de(40000, true, true);
  const std::vector<ventrik::red::Subred> redes = {ventrik::red::Subred{ventrik::red::Direccion{0xC0A80100u, 0}, 24}};
  ventrik::protocolo::NumeroDePrueba numero{};
  CHECK(pruebas.pedir(1, ventrik::red::Direccion{0x7F000001u, 5000}, pedido, redes, numero, t0) ==
        InicioDePrueba::misma_red);
  CHECK(pruebas.pedir(1, ventrik::red::Direccion{0xC0A80105u, 5000}, pedido, redes, numero, t0) ==
        InicioDePrueba::misma_red);
  ventrik::red::Direccion bucle6;
  bucle6.familia = ventrik::red::Familia::ipv6;
  bucle6.ipv6[15] = 1;
  CHECK(pruebas.pedir(1, bucle6, pedido, redes, numero, t0) == InicioDePrueba::misma_red);
  CHECK(numero == ventrik::protocolo::NumeroDePrueba{});
  CHECK(pruebas.cuantas() == 0);

  CHECK(pruebas.pedir(10, ventrik::red::Direccion{0xCB007105u, 5000}, pedido, redes, numero, t0) ==
        InicioDePrueba::numero);
  CHECK(numero != ventrik::protocolo::NumeroDePrueba{});
  CHECK(pruebas.proximo_plazo() == t0 + 60s);
  CHECK(pruebas.pedir(11, ventrik::red::Direccion{0xCB007106u, 5000}, pedido, redes, numero, t0) ==
        InicioDePrueba::numero);
  CHECK(pruebas.pedir(12, ventrik::red::Direccion{0xCB007107u, 5000}, pedido, redes, numero, t0) ==
        InicioDePrueba::ocupado);
  pruebas.olvidar(10);
  CHECK(pruebas.cuantas() == 1);
  CHECK(pruebas.pedir(12, ventrik::red::Direccion{0xCB007107u, 5000}, pedido, redes, numero, t0) ==
        InicioDePrueba::numero);
  pruebas.olvidar(11);
  CHECK(pruebas.pedir(13, ventrik::red::Direccion{0xCB007108u, 5000}, pedido, redes, numero, t0) ==
        InicioDePrueba::demasiadas);

  CHECK_FALSE(pruebas.probar(99, t0));
  CHECK_FALSE(pruebas.probar(12, t0 + 60s));
  CHECK(pruebas.avanzar(ventrik::red::Socket(), ventrik::red::Socket(), t0 + 59s).empty());
  CHECK(pruebas.cuantas() == 1);
  CHECK(pruebas.avanzar(ventrik::red::Socket(), ventrik::red::Socket(), t0 + 60s).empty());
  CHECK(pruebas.cuantas() == 0);

  const ventrik::relay::OpcionesRelay por_ip;
  ventrik::relay::PruebasDePuerto otra(por_ip, t0);
  for (int i = 0; i < 6; ++i) {
    CHECK(otra.pedir(1, ventrik::red::Direccion{0xCB007105u, 5000}, pedido, redes, numero, t0) ==
          InicioDePrueba::numero);
  }
  CHECK(otra.pedir(1, ventrik::red::Direccion{0xCB007105u, 6000}, pedido, redes, numero, t0) ==
        InicioDePrueba::demasiadas);
  CHECK(otra.pedir(2, ventrik::red::Direccion{0xCB007106u, 5000}, pedido, redes, numero, t0) ==
        InicioDePrueba::numero);
  CHECK(otra.cuantas() == 1);
  CHECK(otra.probar(2, t0));
  CHECK_FALSE(otra.probar(2, t0));
  CHECK(otra.proximo_plazo() <= t0 + 5s);
}

TEST_CASE("La prueba de puerto del relay: TCP y UDP de punta a punta") {
  using ventrik::protocolo::ResultadoDePrueba;
  ventrik::relay::OpcionesRelay opciones;
  opciones.probar_esta_pc = true;
  ventrik::relay::PruebasDePuerto pruebas(opciones, ventrik::relay::Reloj::now());
  ventrik::protocolo::NumeroDePrueba numero{};
  const std::vector<ventrik::red::Subred> redes;
  const ventrik::red::Direccion origen{0x7F000001u, 50000};
  {
    PuertoAProbar puerto;
    REQUIRE(pruebas.pedir(7, origen, pedido_de(puerto.puerto, true, true), redes, numero, ventrik::relay::Reloj::now()) ==
            ventrik::relay::InicioDePrueba::numero);
    REQUIRE(pruebas.probar(7, ventrik::relay::Reloj::now()));
    const auto listas = correr_prueba(pruebas, puerto, true, 0);
    REQUIRE(listas.size() == 1);
    CHECK(listas[0].consulta == 7);
    CHECK(listas[0].resultado.tcp == ResultadoDePrueba::anda);
    CHECK(listas[0].resultado.udp == ResultadoDePrueba::anda);
    CHECK(pruebas.cuantas() == 0);
    REQUIRE(puerto.juntado.size() == ventrik::protocolo::kBytesSaludoBinario);
    CHECK(puerto.juntado[0] == ventrik::protocolo::kSaludoPrueba);
    CHECK(std::equal(numero.begin(), numero.end(), puerto.juntado.begin() + 2));
  }
  {
    PuertoAProbar puerto;
    REQUIRE(pruebas.pedir(8, origen, pedido_de(puerto.puerto, true, true), redes, numero, ventrik::relay::Reloj::now()) ==
            ventrik::relay::InicioDePrueba::numero);
    REQUIRE(pruebas.probar(8, ventrik::relay::Reloj::now()));
    const auto listas = correr_prueba(pruebas, puerto, true, 0x5A);
    REQUIRE(listas.size() == 1);
    CHECK(listas[0].resultado.tcp == ResultadoDePrueba::numero_malo);
    CHECK(listas[0].resultado.udp == ResultadoDePrueba::numero_malo);
  }
  {
    PuertoAProbar puerto;
    puerto.escucha = ventrik::red::Socket();
    REQUIRE(pruebas.pedir(9, origen, pedido_de(puerto.puerto, true, false), redes, numero, ventrik::relay::Reloj::now()) ==
            ventrik::relay::InicioDePrueba::numero);
    REQUIRE(pruebas.probar(9, ventrik::relay::Reloj::now()));
    const auto listas = correr_prueba(pruebas, puerto, false, 0);
    REQUIRE(listas.size() == 1);
    CHECK(listas[0].resultado.tcp == ResultadoDePrueba::no_responde);
    CHECK(listas[0].resultado.udp == ResultadoDePrueba::no_probado);
  }
  {
    PuertoAProbar puerto;
    REQUIRE(pruebas.pedir(10, origen, pedido_de(puerto.puerto, false, true), redes, numero, ventrik::relay::Reloj::now()) ==
            ventrik::relay::InicioDePrueba::numero);
    REQUIRE(pruebas.probar(10, ventrik::relay::Reloj::now()));
    const auto listas = correr_prueba(pruebas, puerto, false, 0);
    REQUIRE(listas.size() == 1);
    CHECK(listas[0].resultado.tcp == ResultadoDePrueba::no_probado);
    CHECK(listas[0].resultado.udp == ResultadoDePrueba::no_responde);
  }
}
TEST_CASE("La cabecera de las consultas del relay: consultas.h") {
  using ventrik::relay::Consulta;
  using ventrik::relay::Contexto;
  using ventrik::relay::Instante;
  using Atender = void (*)(Consulta&, const ventrik::protocolo::Marco&, Contexto&, Instante);
  static_assert(ventrik::relay::kMaximoIpsDeBusqueda == 4096);
  static_assert(!std::is_copy_constructible_v<Consulta>);
  static_assert(std::is_constructible_v<Consulta, std::uint32_t, const ventrik::red::Direccion&>);
  static_assert(std::is_same_v<decltype(&ventrik::relay::al_cifrar), void (*)(Consulta&, Contexto&, Instante)>);
  static_assert(std::is_same_v<decltype(&ventrik::relay::atender), Atender>);
  static_assert(std::is_same_v<decltype(&ventrik::relay::atender_programa), Atender>);
  static_assert(std::is_same_v<decltype(&ventrik::relay::atender_servidor), Atender>);
  static_assert(std::is_same_v<decltype(&ventrik::relay::anotar), Atender>);
  static_assert(std::is_same_v<decltype(&ventrik::relay::avisar_persona),
                               void (*)(Contexto&, const ventrik::relay::Puente&)>);
}
namespace {

ventrik::cifrado::Huella::Bytes huella_de_consultas(std::uint8_t n) {
  ventrik::cifrado::Huella::Bytes huella{};
  huella.fill(n);
  return huella;
}

ventrik::red::Direccion ip_de_consultas(std::uint32_t ip, std::uint16_t puerto) {
  ventrik::red::Direccion direccion;
  direccion.ipv4 = ip;
  direccion.puerto = puerto;
  return direccion;
}

struct LineasDeConsultas {
  std::mutex candado;
  std::vector<std::string> todas;
  ventrik::servidor::Registro::Escribir escribir() {
    return [this](const std::string& linea) {
      const std::lock_guard<std::mutex> cerrado(candado);
      todas.push_back(linea);
    };
  }
};

struct BancoDeConsultas {
  explicit BancoDeConsultas(ventrik::relay::OpcionesRelay elegidas = {})
      : opciones(std::move(elegidas)),
        t0(ventrik::relay::Reloj::now()),
        huella_relay(huella_de_consultas(0x5A)),
        tabla(opciones, t0),
        puentes(opciones),
        pruebas(opciones, t0),
        proteccion(opciones.proteccion),
        registro(ventrik::elegir_idioma("es"), lineas.escribir()) {}
  BancoDeConsultas(const BancoDeConsultas&) = delete;
  BancoDeConsultas& operator=(const BancoDeConsultas&) = delete;

  ventrik::relay::Contexto contexto() {
    return ventrik::relay::Contexto{opciones, huella_relay, tabla,    puentes, voz,       codigos,
                                    pruebas,  proteccion,   registro, redes,   consultas, busquedas};
  }

  ventrik::relay::Consulta& nueva(std::uint32_t id, const ventrik::red::Direccion& origen) {
    consultas.push_back(std::make_unique<ventrik::relay::Consulta>(id, origen));
    return *consultas.back();
  }

  ventrik::relay::OpcionesRelay opciones;
  ventrik::relay::Instante t0;
  LineasDeConsultas lineas;
  ventrik::cifrado::Huella huella_relay;
  ventrik::relay::TablaDeServidores tabla;
  ventrik::relay::Puentes puentes;
  ventrik::relay::VozDelRelay voz;
  ventrik::relay::Codigos codigos;
  ventrik::relay::PruebasDePuerto pruebas;
  ventrik::servidor::Proteccion proteccion;
  ventrik::relay::RegistroDelRelay registro;
  std::vector<ventrik::red::Subred> redes;
  std::vector<std::unique_ptr<ventrik::relay::Consulta>> consultas;
  std::map<ventrik::red::ClaveDeIp, ventrik::servidor::Cubeta> busquedas;
};

std::vector<ventrik::protocolo::Marco> salida_de(const ventrik::relay::Consulta& consulta) {
  ventrik::protocolo::Ensamblador ensamblador(ventrik::protocolo::kMaximoCuerpo);
  gsl::span<const std::uint8_t> datos = consulta.conexion.por_enviar();
  std::vector<ventrik::protocolo::Marco> marcos;
  while (auto marco = ensamblador.siguiente(datos)) {
    marcos.push_back(std::move(*marco));
  }
  return marcos;
}

ventrik::protocolo::Marco marco_de_bytes(ventrik::protocolo::TipoMensaje tipo, std::vector<std::uint8_t> cuerpo) {
  ventrik::protocolo::Marco marco;
  marco.tipo = static_cast<std::uint16_t>(tipo);
  marco.cuerpo = std::move(cuerpo);
  return marco;
}

template <typename Mensaje>
ventrik::protocolo::Marco marco_para(const Mensaje& mensaje) {
  std::vector<std::uint8_t> bytes;
  REQUIRE(ventrik::protocolo::armar_mensaje(mensaje, bytes));
  ventrik::protocolo::Ensamblador ensamblador(ventrik::protocolo::kMaximoCuerpo);
  gsl::span<const std::uint8_t> datos(bytes);
  auto marco = ensamblador.siguiente(datos);
  REQUIRE(marco);
  return std::move(*marco);
}

template <typename Mensaje>
std::optional<Mensaje> ultimo_de(const ventrik::relay::Consulta& consulta) {
  const auto marcos = salida_de(consulta);
  if (marcos.empty() || marcos.back().tipo != static_cast<std::uint16_t>(Mensaje::kTipo)) {
    return std::nullopt;
  }
  return ventrik::protocolo::leer_mensaje<Mensaje>(marcos.back().cuerpo);
}

}

namespace {

ventrik::relay::Consulta& servidor_a_mano(BancoDeConsultas& banco, std::uint32_t id, std::uint8_t n,
                                          const ventrik::red::Direccion& ip) {
  auto& consulta = banco.nueva(id, ip);
  const auto resultado = banco.tabla.anotar(huella_de_consultas(n), ip, id, banco.t0);
  REQUIRE(resultado.servidor);
  consulta.servidor = resultado.servidor->id;
  consulta.lado = ventrik::protocolo::LadoDeConsulta::servidor;
  consulta.anotado = true;
  return consulta;
}

ventrik::protocolo::RelayPedirPrueba prueba_udp_de_consultas() {
  ventrik::protocolo::RelayPedirPrueba pedido;
  pedido.puerto = 7702;
  pedido.tcp = false;
  pedido.udp = true;
  return pedido;
}

}

TEST_CASE("Las consultas del relay: programa pide una prueba de puerto y la arranca una sola vez") {
  using ventrik::protocolo::TipoMensaje;
  BancoDeConsultas banco;
  auto contexto = banco.contexto();
  auto& consulta = banco.nueva(5, ip_de_consultas(0xCB007107u, 40000));
  ventrik::relay::atender_programa(consulta, marco_para(prueba_udp_de_consultas()), contexto, banco.t0);
  const auto numero = ultimo_de<ventrik::protocolo::RelayNumeroDePrueba>(consulta);
  REQUIRE(numero);
  CHECK(numero->numero != ventrik::protocolo::NumeroDePrueba{});
  CHECK(banco.pruebas.cuantas() == 1);
  CHECK(banco.registro.veces(ventrik::relay::EventoRelay::prueba_de_puerto) == 1);
  const std::size_t antes = salida_de(consulta).size();

  ventrik::relay::atender_programa(consulta, marco_para(ventrik::protocolo::RelayProbar{}), contexto, banco.t0);
  CHECK(salida_de(consulta).size() == antes);
  CHECK_FALSE(consulta.conexion.cortada());

  ventrik::relay::atender_programa(consulta, marco_para(ventrik::protocolo::RelayProbar{}), contexto, banco.t0);
  const auto negado = ultimo_de<ventrik::protocolo::RelayNegado>(consulta);
  REQUIRE(negado);
  CHECK(negado->pedido == TipoMensaje::relay_probar);
  CHECK(negado->motivo == ventrik::protocolo::MotivoRelay::no_esta);
  CHECK_FALSE(consulta.conexion.cortada());

  auto& sin_pedir = banco.nueva(6, ip_de_consultas(0xC6336402u, 40000));
  ventrik::relay::atender_programa(sin_pedir, marco_para(ventrik::protocolo::RelayProbar{}), contexto, banco.t0);
  const auto sin_prueba = ultimo_de<ventrik::protocolo::RelayNegado>(sin_pedir);
  REQUIRE(sin_prueba);
  CHECK(sin_prueba->motivo == ventrik::protocolo::MotivoRelay::no_esta);
}

TEST_CASE("Las consultas del relay: programa en la misma red o con demasiadas pruebas") {
  using ventrik::protocolo::ResultadoDePrueba;
  BancoDeConsultas banco;
  banco.redes.push_back(ventrik::red::Subred{ip_de_consultas(0xC0A80100u, 0), 24});
  auto contexto = banco.contexto();
  auto resultado_de = [&](ventrik::relay::Consulta& consulta) {
    ventrik::relay::atender_programa(consulta, marco_para(prueba_udp_de_consultas()), contexto, banco.t0);
    return ultimo_de<ventrik::protocolo::RelayResultadoDePrueba>(consulta);
  };

  const auto esta_pc = resultado_de(banco.nueva(1, ip_de_consultas(0x7F000001u, 40000)));
  REQUIRE(esta_pc);
  CHECK(esta_pc->tcp == ResultadoDePrueba::misma_red);
  CHECK(esta_pc->udp == ResultadoDePrueba::misma_red);
  const auto vecina = resultado_de(banco.nueva(2, ip_de_consultas(0xC0A80107u, 40000)));
  REQUIRE(vecina);
  CHECK(vecina->udp == ResultadoDePrueba::misma_red);
  CHECK(banco.pruebas.cuantas() == 0);
  CHECK(banco.registro.veces(ventrik::relay::EventoRelay::prueba_de_puerto) == 0);

  auto& lejana = banco.nueva(3, ip_de_consultas(0xCB007107u, 40000));
  for (int i = 0; i < 6; ++i) {
    ventrik::relay::atender_programa(lejana, marco_para(prueba_udp_de_consultas()), contexto, banco.t0);
    REQUIRE(ultimo_de<ventrik::protocolo::RelayNumeroDePrueba>(lejana));
  }
  CHECK(banco.pruebas.cuantas() == 1);
  const auto septima = resultado_de(lejana);
  REQUIRE(septima);
  CHECK(septima->tcp == ResultadoDePrueba::demasiadas);
  CHECK(septima->udp == ResultadoDePrueba::demasiadas);
  CHECK_FALSE(lejana.conexion.cortada());
}

TEST_CASE("Las consultas del relay: programa con todas las pruebas ocupadas o un pedido roto") {
  using ventrik::protocolo::ResultadoDePrueba;
  ventrik::relay::OpcionesRelay opciones;
  opciones.pruebas_a_la_vez = 1;
  BancoDeConsultas banco(opciones);
  auto contexto = banco.contexto();
  auto& una = banco.nueva(1, ip_de_consultas(0xCB007107u, 40000));
  ventrik::relay::atender_programa(una, marco_para(prueba_udp_de_consultas()), contexto, banco.t0);
  REQUIRE(ultimo_de<ventrik::protocolo::RelayNumeroDePrueba>(una));
  auto& otra = banco.nueva(2, ip_de_consultas(0xC6336402u, 40000));
  ventrik::relay::atender_programa(otra, marco_para(prueba_udp_de_consultas()), contexto, banco.t0);
  const auto ocupada = ultimo_de<ventrik::protocolo::RelayResultadoDePrueba>(otra);
  REQUIRE(ocupada);
  CHECK(ocupada->tcp == ResultadoDePrueba::demasiadas);
  CHECK(ocupada->udp == ResultadoDePrueba::demasiadas);
  CHECK(banco.pruebas.cuantas() == 1);

  auto& rota = banco.nueva(3, ip_de_consultas(0xC6336403u, 40000));
  ventrik::relay::atender_programa(
      rota, marco_de_bytes(ventrik::protocolo::TipoMensaje::relay_pedir_prueba, {0x50, 0x00, 0x01, 0x01}), contexto,
      banco.t0);
  CHECK(rota.conexion.cortada());
  CHECK(salida_de(rota).empty());

  auto& ajena = banco.nueva(4, ip_de_consultas(0xC6336404u, 40000));
  ventrik::protocolo::Ping ping;
  ping.marca = 1;
  ventrik::relay::atender_programa(ajena, marco_para(ping), contexto, banco.t0);
  CHECK(ajena.conexion.cortada());
  CHECK(salida_de(ajena).empty());
}

TEST_CASE("Las consultas del relay: programa busca un codigo con tope por IP") {
  using ventrik::protocolo::MotivoRelay;
  ventrik::relay::OpcionesRelay opciones;
  opciones.busquedas_por_minuto_por_ip = 2;
  BancoDeConsultas banco(opciones);
  auto contexto = banco.contexto();
  const auto& dueno = servidor_a_mano(banco, 1, 0x21, ip_de_consultas(0x0A000001u, 5000));
  ventrik::protocolo::RelayAnotarCodigo codigo;
  codigo.huella_lenta.fill(9);
  REQUIRE(banco.codigos.anotar(dueno.servidor, codigo, ventrik::relay::ahora_ms_de_pared()));

  ventrik::protocolo::RelayBuscarCodigo buscar;
  buscar.huella_lenta = codigo.huella_lenta;
  ventrik::protocolo::RelayBuscarCodigo desconocido;
  desconocido.huella_lenta.fill(8);
  auto& buscadora = banco.nueva(2, ip_de_consultas(0xCB007107u, 40000));
  ventrik::relay::atender_programa(buscadora, marco_para(buscar), contexto, banco.t0);
  const auto encontrado = ultimo_de<ventrik::protocolo::RelayCodigo>(buscadora);
  REQUIRE(encontrado);
  CHECK(encontrado->huella_servidor == huella_de_consultas(0x21));

  ventrik::relay::atender_programa(buscadora, marco_para(desconocido), contexto, banco.t0);
  const auto no_esta = ultimo_de<ventrik::protocolo::RelayNegado>(buscadora);
  REQUIRE(no_esta);
  CHECK(no_esta->pedido == ventrik::protocolo::TipoMensaje::relay_buscar_codigo);
  CHECK(no_esta->motivo == MotivoRelay::no_esta);

  ventrik::relay::atender_programa(buscadora, marco_para(buscar), contexto, banco.t0);
  const auto apurada = ultimo_de<ventrik::protocolo::RelayNegado>(buscadora);
  REQUIRE(apurada);
  CHECK(apurada->motivo == MotivoRelay::demasiado_rapido);
  CHECK_FALSE(buscadora.conexion.cortada());

  auto& otra = banco.nueva(3, ip_de_consultas(0xC6336402u, 40000));
  ventrik::relay::atender_programa(otra, marco_para(buscar), contexto, banco.t0);
  CHECK(ultimo_de<ventrik::protocolo::RelayCodigo>(otra));
  CHECK(banco.busquedas.size() == 2);

  auto& rota = banco.nueva(4, ip_de_consultas(0xC6336403u, 40000));
  ventrik::relay::atender_programa(rota, marco_de_bytes(ventrik::protocolo::TipoMensaje::relay_buscar_codigo, {1}),
                                   contexto, banco.t0);
  CHECK(rota.conexion.cortada());
}

TEST_CASE("Las consultas del relay: programa vacia la tabla de busquedas cuando se llena") {
  BancoDeConsultas banco;
  auto contexto = banco.contexto();
  for (std::uint32_t i = 0; i < ventrik::relay::kMaximoIpsDeBusqueda; ++i) {
    banco.busquedas.try_emplace(ventrik::servidor::clave_de_tope(ip_de_consultas(0x0B000000u + i, 1)), 1.0, 1.0,
                                banco.t0);
  }
  REQUIRE(banco.busquedas.size() == ventrik::relay::kMaximoIpsDeBusqueda);
  ventrik::protocolo::RelayBuscarCodigo buscar;
  buscar.huella_lenta.fill(8);
  auto& consulta = banco.nueva(1, ip_de_consultas(0xCB007107u, 40000));
  ventrik::relay::atender_programa(consulta, marco_para(buscar), contexto, banco.t0);
  const auto negado = ultimo_de<ventrik::protocolo::RelayNegado>(consulta);
  REQUIRE(negado);
  CHECK(negado->motivo == ventrik::protocolo::MotivoRelay::no_esta);
  CHECK(banco.busquedas.size() == 1);

  ventrik::relay::atender_programa(consulta, marco_para(buscar), contexto, banco.t0);
  CHECK(banco.busquedas.size() == 1);
}

TEST_CASE("Las consultas del relay: programa usa la cabecera para el contexto, negar y leer o cortar") {
  using ventrik::relay::Consulta;
  BancoDeConsultas banco;
  auto contexto = banco.contexto();
  CHECK(&contexto.consultas == &banco.consultas);
  CHECK(&contexto.busquedas == &banco.busquedas);
  CHECK(contexto.redes.empty());
  auto& consulta = banco.nueva(7, ip_de_consultas(0xC0000201u, 50000));
  CHECK(consulta.id == 7);
  CHECK(consulta.lado == ventrik::protocolo::LadoDeConsulta::programa);
  CHECK_FALSE(consulta.desafio);
  CHECK(consulta.servidor == 0);
  CHECK_FALSE(consulta.anotado);
  CHECK_FALSE(consulta.conexion.cortada());
  CHECK(ventrik::red::misma_ip(consulta.conexion.origen(), ip_de_consultas(0xC0000201u, 50000)));

  ventrik::relay::negar(consulta, ventrik::protocolo::TipoMensaje::relay_probar,
                        ventrik::protocolo::MotivoRelay::no_esta);
  const auto negado = ultimo_de<ventrik::protocolo::RelayNegado>(consulta);
  REQUIRE(negado);
  CHECK(negado->pedido == ventrik::protocolo::TipoMensaje::relay_probar);
  CHECK(negado->motivo == ventrik::protocolo::MotivoRelay::no_esta);
  CHECK_FALSE(consulta.conexion.cortada());

  ventrik::protocolo::Ping ping;
  ping.marca = 9;
  const auto leido = ventrik::relay::leer_o_cortar<ventrik::protocolo::Ping>(consulta, marco_para(ping));
  REQUIRE(leido);
  CHECK(leido->marca == 9);
  CHECK_FALSE(consulta.conexion.cortada());
  CHECK_FALSE(ventrik::relay::leer_o_cortar<ventrik::protocolo::Ping>(
      consulta, marco_de_bytes(ventrik::protocolo::TipoMensaje::ping, {1, 2})));
  CHECK(consulta.conexion.cortada());
}
namespace {

ventrik::relay::Puente* puente_esperando(BancoDeConsultas& banco, const ventrik::cifrado::Huella::Bytes& huella,
                                         const ventrik::red::Direccion& persona) {
  auto* puente = banco.puentes.nuevo(ventrik::red::Socket(), persona, banco.t0);
  REQUIRE(puente);
  ventrik::protocolo::SaludoBinario saludo;
  saludo.clase = ventrik::protocolo::ClaseDeSaludo::puente;
  saludo.valor = huella;
  REQUIRE(banco.puentes.revisar_saludo(*puente, saludo, banco.tabla, banco.t0) ==
          ventrik::relay::Llamado::avisar_al_servidor);
  return puente;
}

ventrik::relay::Puente* puente_unido(BancoDeConsultas& banco, std::uint8_t n, const ventrik::red::Direccion& persona,
                                     const ventrik::red::Direccion& ip_servidor) {
  auto* puente = puente_esperando(banco, huella_de_consultas(n), persona);
  ventrik::protocolo::SaludoBinario saludo;
  saludo.clase = ventrik::protocolo::ClaseDeSaludo::datos;
  saludo.valor = puente->pase;
  ventrik::red::Socket datos;
  REQUIRE(banco.puentes.unir(datos, ip_servidor, saludo, banco.tabla, banco.t0));
  REQUIRE(puente->etapa == ventrik::relay::EtapaPuente::unido);
  return puente;
}

}

TEST_CASE("Las consultas del relay: servidor admite personas hasta el tope") {
  using ventrik::protocolo::MotivoRelay;
  using ventrik::protocolo::TipoMensaje;
  ventrik::relay::OpcionesRelay opciones;
  opciones.personas = 1;
  BancoDeConsultas banco(opciones);
  auto contexto = banco.contexto();
  const auto ip_servidor = ip_de_consultas(0x0A000001u, 5000);
  auto& consulta = servidor_a_mano(banco, 1, 0x31, ip_servidor);
  auto* primero = puente_unido(banco, 0x31, ip_de_consultas(0xC0A80105u, 41000), ip_servidor);
  auto* segundo = puente_unido(banco, 0x31, ip_de_consultas(0xC0A80106u, 41000), ip_servidor);

  ventrik::protocolo::RelayAdmitida admitida;
  admitida.pase = primero->pase;
  ventrik::relay::atender_servidor(consulta, marco_para(admitida), contexto, banco.t0);
  CHECK(primero->etapa == ventrik::relay::EtapaPuente::admitido);
  CHECK(salida_de(consulta).empty());
  CHECK(banco.tabla.por_id(consulta.servidor)->admitidas == 1);

  admitida.pase = segundo->pase;
  ventrik::relay::atender_servidor(consulta, marco_para(admitida), contexto, banco.t0);
  const auto lleno = ultimo_de<ventrik::protocolo::RelayNegado>(consulta);
  REQUIRE(lleno);
  CHECK(lleno->pedido == TipoMensaje::relay_admitida);
  CHECK(lleno->motivo == MotivoRelay::lleno);
  CHECK(segundo->cortar);
  CHECK(banco.registro.veces(ventrik::relay::EventoRelay::sobre_el_tope) == 1);
  CHECK(banco.tabla.por_id(consulta.servidor)->admitidas == 1);

  auto otro_pase = primero->pase;
  otro_pase[0] = static_cast<std::uint8_t>(otro_pase[0] ^ 1);
  admitida.pase = otro_pase;
  ventrik::relay::atender_servidor(consulta, marco_para(admitida), contexto, banco.t0);
  const auto no_esta = ultimo_de<ventrik::protocolo::RelayNegado>(consulta);
  REQUIRE(no_esta);
  CHECK(no_esta->motivo == MotivoRelay::no_esta);
  CHECK(salida_de(consulta).size() == 2);
  CHECK_FALSE(consulta.conexion.cortada());
}

TEST_CASE("Las consultas del relay: servidor da de alta y de baja numeros de voz") {
  using ventrik::protocolo::MotivoRelay;
  BancoDeConsultas banco;
  auto contexto = banco.contexto();
  const auto ip_servidor = ip_de_consultas(0x0A000001u, 5000);
  const auto ip_ajena = ip_de_consultas(0x0A000101u, 5000);
  auto& consulta = servidor_a_mano(banco, 1, 0x41, ip_servidor);
  auto& ajena = servidor_a_mano(banco, 2, 0x42, ip_ajena);
  auto* puente = puente_unido(banco, 0x41, ip_de_consultas(0xC0A80105u, 41000), ip_servidor);
  auto* puente_ajeno = puente_unido(banco, 0x42, ip_de_consultas(0xC0A80106u, 41000), ip_ajena);

  ventrik::protocolo::RelayAltaDeVoz alta;
  alta.pase = puente->pase;
  alta.numero = 77;
  ventrik::relay::atender_servidor(consulta, marco_para(alta), contexto, banco.t0);
  CHECK(salida_de(consulta).empty());
  CHECK(banco.voz.numeros() == 1);

  ventrik::protocolo::RelayAltaDeVoz robo;
  robo.pase = puente_ajeno->pase;
  robo.numero = 77;
  ventrik::relay::atender_servidor(ajena, marco_para(robo), contexto, banco.t0);
  const auto ocupado = ultimo_de<ventrik::protocolo::RelayNegado>(ajena);
  REQUIRE(ocupado);
  CHECK(ocupado->pedido == ventrik::protocolo::TipoMensaje::relay_alta_de_voz);
  CHECK(ocupado->motivo == MotivoRelay::no_permitido);

  robo.pase = puente->pase;
  robo.numero = 78;
  ventrik::relay::atender_servidor(ajena, marco_para(robo), contexto, banco.t0);
  const auto sin_pase = ultimo_de<ventrik::protocolo::RelayNegado>(ajena);
  REQUIRE(sin_pase);
  CHECK(sin_pase->motivo == MotivoRelay::no_esta);
  CHECK(banco.voz.numeros() == 1);

  ventrik::protocolo::RelayBajaDeVoz baja;
  baja.numero = 77;
  ventrik::relay::atender_servidor(ajena, marco_para(baja), contexto, banco.t0);
  CHECK(banco.voz.numeros() == 1);
  ventrik::relay::atender_servidor(consulta, marco_para(baja), contexto, banco.t0);
  CHECK(banco.voz.numeros() == 0);
  CHECK(salida_de(consulta).empty());
  CHECK_FALSE(consulta.conexion.cortada());
  CHECK_FALSE(ajena.conexion.cortada());
}

TEST_CASE("Las consultas del relay: servidor corta y bloquea una IP") {
  using namespace std::chrono_literals;
  BancoDeConsultas banco;
  auto contexto = banco.contexto();
  const auto ip_servidor = ip_de_consultas(0x0A000001u, 5000);
  auto& consulta = servidor_a_mano(banco, 1, 0x51, ip_servidor);
  const auto persona = ip_de_consultas(0xC0A80105u, 41000);
  const auto otra_persona = ip_de_consultas(0xC0A80106u, 41000);
  auto* puente = puente_unido(banco, 0x51, persona, ip_servidor);
  auto* otro = puente_unido(banco, 0x51, otra_persona, ip_servidor);

  ventrik::protocolo::RelayCortar cortar;
  cortar.ip = persona;
  cortar.segundos = 60;
  ventrik::relay::atender_servidor(consulta, marco_para(cortar), contexto, banco.t0);
  CHECK(puente->cortar);
  CHECK_FALSE(otro->cortar);
  CHECK(banco.tabla.bloqueada(consulta.servidor, persona, banco.t0 + 59s));
  CHECK_FALSE(banco.tabla.bloqueada(consulta.servidor, persona, banco.t0 + 60s));
  CHECK(banco.registro.veces(ventrik::relay::EventoRelay::cortada_por_el_servidor) == 1);
  CHECK(salida_de(consulta).empty());

  ventrik::protocolo::RelayCortar sin_tiempo;
  sin_tiempo.ip = otra_persona;
  sin_tiempo.segundos = 0;
  ventrik::relay::atender_servidor(consulta, marco_para(sin_tiempo), contexto, banco.t0);
  CHECK(otro->cortar);
  CHECK_FALSE(banco.tabla.bloqueada(consulta.servidor, otra_persona, banco.t0));
  CHECK(banco.registro.veces(ventrik::relay::EventoRelay::cortada_por_el_servidor) == 2);
  CHECK_FALSE(consulta.conexion.cortada());
}

TEST_CASE("Las consultas del relay: servidor anota y quita codigos") {
  using ventrik::protocolo::MotivoRelay;
  BancoDeConsultas banco;
  auto contexto = banco.contexto();
  auto& consulta = servidor_a_mano(banco, 1, 0x61, ip_de_consultas(0x0A000001u, 5000));
  auto& ajena = servidor_a_mano(banco, 2, 0x62, ip_de_consultas(0x0A000101u, 5000));

  ventrik::protocolo::RelayAnotarCodigo codigo;
  codigo.huella_lenta.fill(3);
  codigo.vence_ms = 0;
  ventrik::relay::atender_servidor(consulta, marco_para(codigo), contexto, banco.t0);
  CHECK(salida_de(consulta).empty());
  CHECK(banco.codigos.cantidad() == 1);

  ventrik::relay::atender_servidor(ajena, marco_para(codigo), contexto, banco.t0);
  const auto tomado = ultimo_de<ventrik::protocolo::RelayNegado>(ajena);
  REQUIRE(tomado);
  CHECK(tomado->pedido == ventrik::protocolo::TipoMensaje::relay_anotar_codigo);
  CHECK(tomado->motivo == MotivoRelay::no_permitido);

  ventrik::protocolo::RelayAnotarCodigo vencido;
  vencido.huella_lenta.fill(4);
  vencido.vence_ms = 1;
  ventrik::relay::atender_servidor(consulta, marco_para(vencido), contexto, banco.t0);
  const auto viejo = ultimo_de<ventrik::protocolo::RelayNegado>(consulta);
  REQUIRE(viejo);
  CHECK(viejo->motivo == MotivoRelay::no_permitido);
  CHECK(banco.codigos.cantidad() == 1);

  ventrik::protocolo::RelayQuitarCodigo quitar;
  quitar.huella_lenta = codigo.huella_lenta;
  ventrik::relay::atender_servidor(ajena, marco_para(quitar), contexto, banco.t0);
  CHECK(banco.codigos.cantidad() == 1);
  ventrik::relay::atender_servidor(consulta, marco_para(quitar), contexto, banco.t0);
  CHECK(banco.codigos.cantidad() == 0);
  CHECK_FALSE(consulta.conexion.cortada());
  CHECK_FALSE(ajena.conexion.cortada());
}

TEST_CASE("Las consultas del relay: servidor suelto, reemplazado o con un pedido ajeno se corta") {
  BancoDeConsultas banco;
  auto contexto = banco.contexto();
  ventrik::protocolo::RelayBajaDeVoz baja;
  baja.numero = 5;

  auto& suelta = banco.nueva(1, ip_de_consultas(0x0A000001u, 5000));
  suelta.lado = ventrik::protocolo::LadoDeConsulta::servidor;
  suelta.anotado = true;
  suelta.servidor = 99;
  ventrik::relay::atender_servidor(suelta, marco_para(baja), contexto, banco.t0);
  CHECK(suelta.conexion.cortada());

  auto& vieja = servidor_a_mano(banco, 2, 0x71, ip_de_consultas(0x0A000101u, 5000));
  banco.tabla.por_id(vieja.servidor)->consulta = 3;
  ventrik::relay::atender_servidor(vieja, marco_para(baja), contexto, banco.t0);
  CHECK(vieja.conexion.cortada());

  auto& sin_anotar = servidor_a_mano(banco, 4, 0x72, ip_de_consultas(0x0A000201u, 5000));
  sin_anotar.anotado = false;
  ventrik::relay::atender_servidor(sin_anotar, marco_para(baja), contexto, banco.t0);
  CHECK(sin_anotar.conexion.cortada());

  auto& rara = servidor_a_mano(banco, 5, 0x73, ip_de_consultas(0x0A000301u, 5000));
  ventrik::protocolo::Ping ping;
  ping.marca = 1;
  ventrik::relay::atender_servidor(rara, marco_para(ping), contexto, banco.t0);
  CHECK(rara.conexion.cortada());

  auto& rota = servidor_a_mano(banco, 6, 0x74, ip_de_consultas(0x0A000401u, 5000));
  ventrik::relay::atender_servidor(rota, marco_de_bytes(ventrik::protocolo::TipoMensaje::relay_cortar, {1, 2}),
                                   contexto, banco.t0);
  CHECK(rota.conexion.cortada());
  CHECK(salida_de(suelta).empty());
  CHECK(salida_de(rota).empty());
}
namespace {

ventrik::protocolo::RelayAnotar firmado_para(const ventrik::cifrado::IdentidadServidor& identidad,
                                             const ventrik::cifrado::Huella::Bytes& huella_relay,
                                             const ventrik::relay::Desafio& desafio) {
  ventrik::protocolo::RelayAnotar pedido;
  pedido.clave = identidad.firmante().publica();
  pedido.firma =
      *identidad.firmante().firmar(ventrik::protocolo::lo_que_firma_el_servidor(huella_relay, desafio.bytes));
  while (!ventrik::protocolo::prueba_de_trabajo_valida(desafio.bytes, identidad.huella().bytes(),
                                                       pedido.prueba_de_trabajo, desafio.dificultad)) {
    ++pedido.prueba_de_trabajo;
  }
  return pedido;
}

ventrik::relay::Consulta& anotarse_en(BancoDeConsultas& banco, ventrik::relay::Contexto& contexto, std::uint32_t id,
                                      const ventrik::cifrado::IdentidadServidor& identidad,
                                      const ventrik::red::Direccion& ip, ventrik::relay::Instante ahora) {
  auto& consulta = banco.nueva(id, ip);
  ventrik::relay::al_cifrar(consulta, contexto, ahora);
  REQUIRE(consulta.desafio);
  const auto pedido = firmado_para(identidad, banco.huella_relay.bytes(), *consulta.desafio);
  ventrik::relay::anotar(consulta, marco_para(pedido), contexto, ahora);
  return consulta;
}

ventrik::cifrado::IdentidadServidor identidad_de_consultas() {
  auto identidad = ventrik::cifrado::IdentidadServidor::crear_nueva();
  REQUIRE(identidad);
  return std::move(*identidad);
}

}

TEST_CASE("Las consultas del relay: anotar manda desafio, anotado y testigo") {
  using ventrik::protocolo::TipoMensaje;
  BancoDeConsultas banco;
  auto contexto = banco.contexto();
  const auto identidad = identidad_de_consultas();
  const auto ip = ip_de_consultas(0xCB007107u, 40000);
  auto& consulta = banco.nueva(1, ip);
  ventrik::relay::al_cifrar(consulta, contexto, banco.t0);
  REQUIRE(consulta.desafio);
  const auto desafio = ultimo_de<ventrik::protocolo::RelayDesafio>(consulta);
  REQUIRE(desafio);
  CHECK(desafio->desafio == consulta.desafio->bytes);
  CHECK(desafio->dificultad == 0);
  CHECK_FALSE(consulta.conexion.cortada());

  const auto pedido = firmado_para(identidad, banco.huella_relay.bytes(), *consulta.desafio);
  ventrik::relay::anotar(consulta, marco_para(pedido), contexto, banco.t0);
  const auto marcos = salida_de(consulta);
  REQUIRE(marcos.size() == 3);
  CHECK(marcos[1].tipo == static_cast<std::uint16_t>(TipoMensaje::relay_anotado));
  const auto anotado = ventrik::protocolo::leer_mensaje<ventrik::protocolo::RelayAnotado>(marcos[1].cuerpo);
  REQUIRE(anotado);
  CHECK(anotado->tope_personas == banco.opciones.personas);
  CHECK(anotado->tope_bytes_por_segundo == banco.opciones.bytes_por_segundo_servidor);
  CHECK(anotado->cuota_diaria == banco.opciones.cuota_diaria_servidor);
  CHECK(ventrik::red::misma_ip(anotado->ip_publica, ip));
  CHECK(anotado->ip_publica.puerto == 40000);
  const auto testigo = ultimo_de<ventrik::protocolo::RelayTestigo>(consulta);
  REQUIRE(testigo);

  CHECK_FALSE(consulta.desafio);
  CHECK(consulta.anotado);
  CHECK(consulta.lado == ventrik::protocolo::LadoDeConsulta::servidor);
  const auto* fila = banco.tabla.por_id(consulta.servidor);
  REQUIRE(fila);
  CHECK(fila->huella == identidad.huella().bytes());
  CHECK(fila->consulta == 1);
  CHECK(fila->testigo == testigo->testigo);
  CHECK(banco.proteccion.conocida(ip, banco.t0));
  CHECK(banco.registro.veces(ventrik::relay::EventoRelay::anotado) == 1);
  CHECK_FALSE(consulta.conexion.cortada());
}

TEST_CASE("Las consultas del relay: anotar sin desafio, roto, con otra huella o tarde se corta") {
  using ventrik::protocolo::MotivoRelay;
  using namespace std::chrono_literals;
  BancoDeConsultas banco;
  auto contexto = banco.contexto();
  const auto identidad = identidad_de_consultas();

  auto& sin_desafio = banco.nueva(1, ip_de_consultas(0xCB007107u, 40000));
  ventrik::relay::anotar(sin_desafio,
                         marco_para(firmado_para(identidad, banco.huella_relay.bytes(), ventrik::relay::Desafio{})),
                         contexto, banco.t0);
  CHECK(sin_desafio.conexion.cortada());
  CHECK(salida_de(sin_desafio).empty());

  auto& rota = banco.nueva(2, ip_de_consultas(0xCB007108u, 40000));
  ventrik::relay::al_cifrar(rota, contexto, banco.t0);
  ventrik::relay::anotar(rota, marco_de_bytes(ventrik::protocolo::TipoMensaje::relay_anotar, {1}), contexto,
                         banco.t0);
  CHECK(rota.conexion.cortada());
  CHECK(salida_de(rota).size() == 1);

  auto& ajena = banco.nueva(3, ip_de_consultas(0xCB007109u, 40000));
  ventrik::relay::al_cifrar(ajena, contexto, banco.t0);
  REQUIRE(ajena.desafio);
  ventrik::relay::anotar(ajena, marco_para(firmado_para(identidad, huella_de_consultas(0x11), *ajena.desafio)),
                         contexto, banco.t0);
  const auto mala = ultimo_de<ventrik::protocolo::RelayNegado>(ajena);
  REQUIRE(mala);
  CHECK(mala->pedido == ventrik::protocolo::TipoMensaje::relay_anotar);
  CHECK(mala->motivo == MotivoRelay::firma_invalida);
  CHECK(ajena.conexion.despedida());
  CHECK_FALSE(ajena.conexion.cortada());
  CHECK_FALSE(ajena.desafio);

  auto& tarde = banco.nueva(4, ip_de_consultas(0xCB00710Au, 40000));
  ventrik::relay::al_cifrar(tarde, contexto, banco.t0);
  REQUIRE(tarde.desafio);
  ventrik::relay::anotar(tarde, marco_para(firmado_para(identidad, banco.huella_relay.bytes(), *tarde.desafio)),
                         contexto, banco.t0 + 30s);
  const auto vencida = ultimo_de<ventrik::protocolo::RelayNegado>(tarde);
  REQUIRE(vencida);
  CHECK(vencida->motivo == MotivoRelay::firma_invalida);
  CHECK(tarde.conexion.despedida());
  CHECK_FALSE(tarde.conexion.cortada());
  CHECK(banco.registro.veces(ventrik::relay::EventoRelay::firma_invalida) == 2);
  CHECK(banco.tabla.cantidad() == 0);
}

TEST_CASE("Las consultas del relay: anotar con prueba de trabajo mala o buena") {
  ventrik::relay::OpcionesRelay opciones;
  opciones.casi_lleno = 0;
  opciones.dificultad = 8;
  BancoDeConsultas banco(opciones);
  auto contexto = banco.contexto();
  const auto identidad = identidad_de_consultas();

  auto& mala = banco.nueva(1, ip_de_consultas(0xCB007107u, 40000));
  ventrik::relay::al_cifrar(mala, contexto, banco.t0);
  REQUIRE(mala.desafio);
  CHECK(mala.desafio->dificultad == 8);
  auto pedido = firmado_para(identidad, banco.huella_relay.bytes(), *mala.desafio);
  while (ventrik::protocolo::prueba_de_trabajo_valida(mala.desafio->bytes, identidad.huella().bytes(),
                                                      pedido.prueba_de_trabajo, mala.desafio->dificultad)) {
    ++pedido.prueba_de_trabajo;
  }
  ventrik::relay::anotar(mala, marco_para(pedido), contexto, banco.t0);
  const auto negado = ultimo_de<ventrik::protocolo::RelayNegado>(mala);
  REQUIRE(negado);
  CHECK(negado->motivo == ventrik::protocolo::MotivoRelay::prueba_de_trabajo);
  CHECK(mala.conexion.despedida());
  CHECK_FALSE(mala.conexion.cortada());
  CHECK(banco.registro.veces(ventrik::relay::EventoRelay::prueba_de_trabajo_mala) == 1);

  auto& buena = anotarse_en(banco, contexto, 2, identidad, ip_de_consultas(0xCB007207u, 40000), banco.t0);
  CHECK(buena.anotado);
  CHECK(ultimo_de<ventrik::protocolo::RelayTestigo>(buena));
  CHECK(banco.registro.veces(ventrik::relay::EventoRelay::anotado) == 1);
}

TEST_CASE("Las consultas del relay: anotar con la tabla llena cede el lugar y despues reemplaza") {
  using namespace std::chrono_literals;
  ventrik::relay::OpcionesRelay opciones;
  opciones.servidores = 1;
  BancoDeConsultas banco(opciones);
  auto contexto = banco.contexto();
  const auto primera = identidad_de_consultas();
  const auto segunda = identidad_de_consultas();
  const auto ip_primera = ip_de_consultas(0x0A000001u, 5000);
  const auto ip_segunda = ip_de_consultas(0x0A000101u, 5000);

  auto& vieja = anotarse_en(banco, contexto, 1, primera, ip_primera, banco.t0);
  REQUIRE(vieja.anotado);
  const std::uint32_t id_viejo = vieja.servidor;
  auto* puente = puente_esperando(banco, primera.huella().bytes(), ip_de_consultas(0xC0A80105u, 41000));
  ventrik::protocolo::RelayAnotarCodigo codigo;
  codigo.huella_lenta.fill(5);
  REQUIRE(banco.codigos.anotar(id_viejo, codigo, ventrik::relay::ahora_ms_de_pared()));

  auto& apurada = anotarse_en(banco, contexto, 2, segunda, ip_segunda, banco.t0 + 1s);
  const auto lleno = ultimo_de<ventrik::protocolo::RelayNegado>(apurada);
  REQUIRE(lleno);
  CHECK(lleno->motivo == ventrik::protocolo::MotivoRelay::lleno);
  CHECK(apurada.conexion.despedida());
  CHECK_FALSE(apurada.conexion.cortada());
  CHECK(banco.registro.veces(ventrik::relay::EventoRelay::lleno) == 1);
  CHECK_FALSE(vieja.conexion.cortada());

  auto& nueva = anotarse_en(banco, contexto, 3, segunda, ip_segunda, banco.t0 + 601s);
  REQUIRE(nueva.anotado);
  CHECK(vieja.conexion.cortada());
  CHECK_FALSE(vieja.anotado);
  CHECK(vieja.servidor == 0);
  CHECK(puente->cortar);
  CHECK(banco.codigos.cantidad() == 0);
  CHECK(banco.tabla.cantidad() == 1);
  CHECK(banco.tabla.por_id(id_viejo) == nullptr);
  CHECK(banco.registro.veces(ventrik::relay::EventoRelay::cedido) == 1);

  const std::uint32_t id_nuevo = nueva.servidor;
  auto& reemplazo = anotarse_en(banco, contexto, 4, segunda, ip_segunda, banco.t0 + 602s);
  REQUIRE(reemplazo.anotado);
  CHECK(reemplazo.servidor == id_nuevo);
  CHECK(nueva.conexion.cortada());
  CHECK_FALSE(nueva.anotado);
  CHECK_FALSE(reemplazo.conexion.cortada());
  REQUIRE(banco.tabla.por_id(id_nuevo));
  CHECK(banco.tabla.por_id(id_nuevo)->consulta == 4);
  CHECK(banco.registro.veces(ventrik::relay::EventoRelay::anotado) == 3);
}

TEST_CASE("Las consultas del relay: anotar demasiado rapido") {
  ventrik::relay::OpcionesRelay opciones;
  opciones.anotaciones_por_minuto = 1;
  opciones.casi_lleno = 0;
  opciones.dificultad = 0;
  BancoDeConsultas banco(opciones);
  auto contexto = banco.contexto();
  const auto primera = identidad_de_consultas();
  const auto segunda = identidad_de_consultas();
  CHECK(anotarse_en(banco, contexto, 1, primera, ip_de_consultas(0x0A000001u, 5000), banco.t0).anotado);
  auto& apurada = anotarse_en(banco, contexto, 2, segunda, ip_de_consultas(0x0A000101u, 5000), banco.t0);
  const auto negado = ultimo_de<ventrik::protocolo::RelayNegado>(apurada);
  REQUIRE(negado);
  CHECK(negado->motivo == ventrik::protocolo::MotivoRelay::demasiado_rapido);
  CHECK(apurada.conexion.despedida());
  CHECK_FALSE(apurada.conexion.cortada());
  CHECK_FALSE(apurada.anotado);
  CHECK(banco.registro.veces(ventrik::relay::EventoRelay::demasiado_rapido) == 1);
}

TEST_CASE("Las consultas del relay: avisar a un servidor que llego una persona") {
  BancoDeConsultas banco;
  auto contexto = banco.contexto();
  auto& consulta = servidor_a_mano(banco, 1, 0x81, ip_de_consultas(0x0A000001u, 5000));
  const auto persona = ip_de_consultas(0xC0A80105u, 41000);
  auto* puente = puente_esperando(banco, huella_de_consultas(0x81), persona);
  REQUIRE(puente->servidor == consulta.servidor);

  ventrik::relay::avisar_persona(contexto, *puente);
  const auto aviso = ultimo_de<ventrik::protocolo::RelayPersonaNueva>(consulta);
  REQUIRE(aviso);
  CHECK(aviso->pase == puente->pase);
  CHECK(ventrik::red::misma_ip(aviso->ip, persona));
  CHECK(aviso->ip.puerto == 41000);
  CHECK(salida_de(consulta).size() == 1);

  puente->servidor = 999;
  ventrik::relay::avisar_persona(contexto, *puente);
  CHECK(salida_de(consulta).size() == 1);

  puente->servidor = consulta.servidor;
  consulta.anotado = false;
  ventrik::relay::avisar_persona(contexto, *puente);
  CHECK(salida_de(consulta).size() == 1);
  CHECK_FALSE(consulta.conexion.cortada());
}
namespace {

ventrik::protocolo::Marco marco_de_hola(std::uint16_t minimo, std::uint16_t maximo) {
  ventrik::protocolo::Hola hola;
  hola.protocolo_minimo = minimo;
  hola.protocolo_maximo = maximo;
  hola.programa = ventrik::kVersionPrograma;
  ventrik::protocolo::Escritor escritor;
  ventrik::protocolo::escribir(escritor, hola);
  return marco_de_bytes(ventrik::protocolo::TipoMensaje::hola, escritor.datos());
}

}

TEST_CASE("Las consultas del relay: atender contesta ping, pong y la IP vista") {
  BancoDeConsultas banco;
  auto contexto = banco.contexto();
  ventrik::red::Direccion mapeada;
  mapeada.familia = ventrik::red::Familia::ipv6;
  mapeada.ipv6 = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0xFF, 0xFF, 203, 0, 113, 7};
  mapeada.puerto = 40000;
  auto& consulta = banco.nueva(1, mapeada);

  ventrik::protocolo::Ping ping;
  ping.marca = 0x01020304u;
  ventrik::relay::atender(consulta, marco_para(ping), contexto, banco.t0);
  const auto pong = ultimo_de<ventrik::protocolo::Pong>(consulta);
  REQUIRE(pong);
  CHECK(pong->marca == 0x01020304u);

  ventrik::protocolo::Pong suelto;
  suelto.marca = 3;
  ventrik::relay::atender(consulta, marco_para(suelto), contexto, banco.t0);
  CHECK(salida_de(consulta).size() == 1);

  ventrik::relay::atender(consulta, marco_para(ventrik::protocolo::RelayPedirIp{}), contexto, banco.t0);
  const auto ip = ultimo_de<ventrik::protocolo::RelayIp>(consulta);
  REQUIRE(ip);
  CHECK(ip->ip.familia == ventrik::red::Familia::ipv4);
  CHECK(ip->ip.ipv4 == 0xCB007107u);
  CHECK(ip->ip.puerto == 40000);
  CHECK_FALSE(consulta.conexion.cortada());

  ventrik::relay::atender(consulta, marco_de_bytes(ventrik::protocolo::TipoMensaje::ping, {1, 2}), contexto,
                          banco.t0);
  CHECK(consulta.conexion.cortada());
  CHECK(salida_de(consulta).size() == 2);
}

TEST_CASE("Las consultas del relay: atender negocia el saludo sin cortar") {
  using ventrik::protocolo::MotivoRechazo;
  using ventrik::protocolo::TipoMensaje;
  BancoDeConsultas banco;
  auto contexto = banco.contexto();
  auto saludo = [&](std::uint32_t id, const ventrik::protocolo::Marco& marco) -> ventrik::relay::Consulta& {
    auto& consulta = banco.nueva(id, ip_de_consultas(0xCB007107u, 40000));
    ventrik::relay::atender(consulta, marco, contexto, banco.t0);
    CHECK_FALSE(consulta.conexion.cortada());
    REQUIRE(salida_de(consulta).size() == 1);
    return consulta;
  };
  auto motivo_de = [](const ventrik::relay::Consulta& consulta) {
    const auto marcos = salida_de(consulta);
    REQUIRE(marcos.back().tipo == static_cast<std::uint16_t>(TipoMensaje::rechazo));
    const auto rechazo = ventrik::protocolo::leer_rechazo(marcos.back().cuerpo);
    REQUIRE(rechazo);
    return rechazo->motivo;
  };

  const auto& bien = saludo(1, marco_de_hola(11, 11));
  const auto marcos = salida_de(bien);
  REQUIRE(marcos.back().tipo == static_cast<std::uint16_t>(TipoMensaje::bienvenida));
  const auto bienvenida = ventrik::protocolo::leer_bienvenida(marcos.back().cuerpo);
  REQUIRE(bienvenida);
  CHECK(bienvenida->protocolo == 11);
  CHECK(bienvenida->funciones == 0);

  CHECK(motivo_de(saludo(2, marco_de_hola(12, 12))) == MotivoRechazo::servidor_viejo);
  CHECK(motivo_de(saludo(3, marco_de_hola(1, 10))) == MotivoRechazo::programa_viejo);
  CHECK(motivo_de(saludo(4, marco_de_bytes(TipoMensaje::hola, {1, 2}))) == MotivoRechazo::saludo_invalido);
}

TEST_CASE("Las consultas del relay: atender corta lo que no se permite") {
  BancoDeConsultas banco;
  auto contexto = banco.contexto();
  auto& rara = banco.nueva(1, ip_de_consultas(0xCB007107u, 40000));
  ventrik::protocolo::Marco desconocido;
  desconocido.tipo = 60000;
  ventrik::relay::atender(rara, desconocido, contexto, banco.t0);
  CHECK(rara.conexion.cortada());
  CHECK(salida_de(rara).empty());

  auto& programa = banco.nueva(2, ip_de_consultas(0xCB007108u, 40000));
  ventrik::protocolo::RelayIp ip;
  ip.ip = ip_de_consultas(0xCB007108u, 1);
  ventrik::relay::atender(programa, marco_para(ip), contexto, banco.t0);
  CHECK(programa.conexion.cortada());
  CHECK(salida_de(programa).empty());
}

TEST_CASE("Las consultas del relay: atender reparte entre programa y servidor") {
  BancoDeConsultas banco;
  auto contexto = banco.contexto();
  const auto identidad = identidad_de_consultas();
  auto& consulta = banco.nueva(1, ip_de_consultas(0x0A000001u, 5000));
  ventrik::relay::al_cifrar(consulta, contexto, banco.t0);
  REQUIRE(consulta.desafio);
  ventrik::relay::atender(consulta, marco_para(firmado_para(identidad, banco.huella_relay.bytes(), *consulta.desafio)),
                          contexto, banco.t0);
  REQUIRE(consulta.anotado);
  REQUIRE(consulta.lado == ventrik::protocolo::LadoDeConsulta::servidor);

  ventrik::protocolo::RelayAnotarCodigo codigo;
  codigo.huella_lenta.fill(6);
  ventrik::relay::atender(consulta, marco_para(codigo), contexto, banco.t0);
  CHECK(banco.codigos.cantidad() == 1);
  ventrik::relay::atender(consulta, marco_para(ventrik::protocolo::RelayPedirIp{}), contexto, banco.t0);
  CHECK(ultimo_de<ventrik::protocolo::RelayIp>(consulta));
  CHECK_FALSE(consulta.conexion.cortada());

  ventrik::protocolo::RelayBuscarCodigo buscar;
  buscar.huella_lenta = codigo.huella_lenta;
  auto& programa = banco.nueva(2, ip_de_consultas(0xCB007107u, 40000));
  ventrik::relay::atender(programa, marco_para(buscar), contexto, banco.t0);
  const auto encontrado = ultimo_de<ventrik::protocolo::RelayCodigo>(programa);
  REQUIRE(encontrado);
  CHECK(encontrado->huella_servidor == identidad.huella().bytes());

  auto& curiosa = servidor_a_mano(banco, 3, 0x91, ip_de_consultas(0x0A000101u, 5000));
  ventrik::relay::atender(curiosa, marco_para(buscar), contexto, banco.t0);
  CHECK(curiosa.conexion.cortada());

  auto& saludadora = servidor_a_mano(banco, 4, 0x92, ip_de_consultas(0x0A000201u, 5000));
  ventrik::relay::atender(saludadora, marco_de_hola(11, 11), contexto, banco.t0);
  CHECK(saludadora.conexion.cortada());
  CHECK(salida_de(saludadora).empty());

  auto& repetida = servidor_a_mano(banco, 5, 0x93, ip_de_consultas(0x0A000301u, 5000));
  const auto otra_vez = firmado_para(identidad, banco.huella_relay.bytes(), ventrik::relay::Desafio{});
  ventrik::relay::atender(repetida, marco_para(otra_vez), contexto, banco.t0);
  CHECK(repetida.conexion.cortada());
  CHECK(salida_de(repetida).empty());
  CHECK(banco.tabla.cantidad() == 4);
}
TEST_CASE("La cabecera del relay se incluye sola y fija sus topes") {
  static_assert(!std::is_copy_constructible<ventrik::relay::Relay>::value, "");
  static_assert(!std::is_copy_assignable<ventrik::relay::Relay>::value, "");
  static_assert(ventrik::relay::kEntrantesPorIp <= ventrik::relay::kMaximoEntrantes, "");
  static_assert(ventrik::relay::kMaximoEntrantes < 2048, "");
  static_assert(ventrik::relay::kEsperaMaxima <= std::chrono::milliseconds(500), "");
  static_assert(ventrik::relay::kPausaSiFallaAceptar > ventrik::relay::kEsperaMaxima, "");
  CHECK(ventrik::relay::kAceptadasPorVuelta > 0);
  CHECK(ventrik::relay::kDatagramasPorVuelta > 0);
  CHECK(ventrik::relay::kPuentesEntreUdp > 0);
}
TEST_CASE("La cabecera del arranque del relay") {
  static_assert(std::is_same_v<decltype(&ventrik::relay::arrancar),
                               int (*)(ventrik::relay::Relay&, const ventrik::relay::OpcionesRelay&, const std::wstring&,
                                       HANDLE, ventrik::Idioma, const ventrik::servidor::Registro::Escribir&)>);
}

TEST_CASE("Los arreglos del relay: la cubeta sabe cuando esta llena") {
  using namespace std::chrono_literals;
  const ventrik::servidor::Instante t0{};
  ventrik::servidor::Cubeta cubeta(2, 1, t0);
  CHECK(cubeta.llena(t0));
  REQUIRE(cubeta.tomar(t0));
  CHECK_FALSE(cubeta.llena(t0));
  CHECK_FALSE(cubeta.llena(t0 + 500ms));
  CHECK(cubeta.llena(t0 + 1s));
  CHECK(cubeta.llena(t0 + 10s));
  REQUIRE(cubeta.tomar(t0 + 10s));
  REQUIRE(cubeta.tomar(t0 + 10s));
  CHECK_FALSE(cubeta.llena(t0 + 10s));
  CHECK_FALSE(cubeta.llena(t0 + 11s));
  CHECK(cubeta.llena(t0 + 12s));
  CHECK_FALSE(cubeta.llena(t0 - 1s));
}

namespace {

ventrik::red::Direccion ipv6_en(std::uint8_t byte6, std::uint8_t byte7, std::uint8_t byte15) {
  return ipv6({0x20, 0x01, 0x0D, 0xB8, 0, 0, byte6, byte7, 0, 0, 0, 0, 0, 0, 0, byte15});
}

}

TEST_CASE("Los arreglos del relay: topes por /64, /56 y /48") {
  std::vector<ventrik::red::Direccion> usadas;
  CHECK(ventrik::relay::cabe_por_bloques(usadas, ipv6_en(0, 0, 1), 2));
  usadas.push_back(ipv6_en(0, 0, 1));
  CHECK(ventrik::relay::cabe_por_bloques(usadas, ipv6_en(0, 0, 2), 2));
  usadas.push_back(ipv6_en(0, 0, 2));
  CHECK_FALSE(ventrik::relay::cabe_por_bloques(usadas, ipv6_en(0, 0, 3), 2));
  CHECK(ventrik::relay::cabe_por_bloques(usadas, ipv6_en(0, 1, 3), 2));
  usadas.push_back(ipv6_en(0, 1, 1));
  CHECK(ventrik::relay::cabe_por_bloques(usadas, ipv6_en(0, 2, 1), 2));
  usadas.push_back(ipv6_en(0, 2, 1));
  CHECK_FALSE(ventrik::relay::cabe_por_bloques(usadas, ipv6_en(0, 3, 1), 2));
  CHECK(ventrik::relay::cabe_por_bloques(usadas, ipv6_en(1, 0, 1), 2));
  for (std::uint8_t i = 1; i <= 3; ++i) {
    usadas.push_back(ipv6_en(i, 0, 1));
  }
  CHECK(ventrik::relay::cabe_por_bloques(usadas, ipv6_en(4, 0, 1), 2));
  usadas.push_back(ipv6_en(4, 0, 1));
  CHECK_FALSE(ventrik::relay::cabe_por_bloques(usadas, ipv6_en(5, 0, 1), 2));
  CHECK(ventrik::relay::cabe_por_bloques(usadas, ipv6({0x20, 0x01, 0x0D, 0xB9, 0, 0, 5, 0, 0, 0, 0, 0, 0, 0, 0, 1}), 2));
  std::vector<ventrik::red::Direccion> de_ipv4{ipv4(0x0A000001, 1)};
  CHECK(ventrik::relay::cabe_por_bloques(de_ipv4, ipv4(0x0A000001, 2), 2));
  de_ipv4.push_back(ipv4(0x0A000001, 3));
  CHECK_FALSE(ventrik::relay::cabe_por_bloques(de_ipv4, ipv4(0x0A000001, 4), 2));
  CHECK(ventrik::relay::cabe_por_bloques(de_ipv4, ipv4(0x0A000002, 4), 2));
  CHECK_FALSE(ventrik::relay::cabe_por_bloques(de_ipv4, ipv4(0x0A000002, 4), 0));
}

TEST_CASE("Los arreglos del relay: los puentes sin admitir cuentan por /64 y por bloque") {
  using ventrik::protocolo::ClaseDeSaludo;
  using ventrik::relay::Llamado;
  auto opciones = opciones_sin_apuro();
  opciones.medias_por_servidor = 100;
  opciones.otras_por_servidor = 100;
  opciones.otras_por_ip = 1;
  opciones.medias_por_ip = 100;
  opciones.cuota_diaria_servidor = 100000;
  const ventrik::relay::Instante t0 = ventrik::relay::Reloj::now();
  ventrik::relay::TablaDeServidores tabla(opciones, t0);
  const auto ip_servidor = ipv4(0x0A000001u, 5000);
  const auto anotado = tabla.anotar(huella_n(1), ip_servidor, 7, t0);
  REQUIRE(anotado.servidor);
  const std::uint32_t id = anotado.servidor->id;
  ventrik::relay::Puentes puentes(opciones);
  const auto pedir = [&](const ventrik::red::Direccion& ip) -> ventrik::relay::Puente* {
    auto* puente = puentes.nuevo(ventrik::red::Socket(), ip, t0);
    REQUIRE(puente);
    if (puentes.revisar_saludo(*puente, saludo_de(ClaseDeSaludo::puente, huella_n(1)), tabla, t0) ==
        Llamado::avisar_al_servidor) {
      ventrik::red::Socket datos;
      REQUIRE(puentes.unir(datos, ip_servidor, saludo_de(ClaseDeSaludo::datos, puente->pase), tabla, t0));
      return puente;
    }
    puente->cortar = true;
    puentes.quitar_cortados();
    return nullptr;
  };
  auto* a = pedir(ipv6_en(0, 0, 1));
  REQUIRE(a);
  CHECK_FALSE(pedir(ipv6_en(0, 0, 2)));
  auto* c = pedir(ipv6_en(0, 1, 1));
  REQUIRE(c);
  CHECK_FALSE(pedir(ipv6_en(0, 2, 1)));
  CHECK(pedir(ipv6_en(1, 0, 1)));
  CHECK(pedir(ipv6_en(2, 0, 1)));
  CHECK_FALSE(pedir(ipv6_en(3, 0, 1)));
  CHECK(pedir(ipv4(0xC0A80101u, 1)));
  CHECK_FALSE(pedir(ipv4(0xC0A80101u, 2)));
  puentes.cortar_ip(id, ipv6_en(0, 0, 0x99));
  CHECK(a->cortar);
  CHECK_FALSE(c->cortar);
}

TEST_CASE("Los arreglos del relay: los puentes a medio saludar cuentan por /64 y por bloque") {
  auto opciones = opciones_sin_apuro();
  opciones.medias_por_ip = 1;
  const ventrik::relay::Instante t0 = ventrik::relay::Reloj::now();
  ventrik::relay::Puentes puentes(opciones);
  const auto nuevo = [&](const ventrik::red::Direccion& ip) {
    return puentes.nuevo(ventrik::red::Socket(), ip, t0) != nullptr;
  };
  CHECK(nuevo(ipv6_en(0, 0, 1)));
  CHECK_FALSE(nuevo(ipv6_en(0, 0, 2)));
  CHECK(nuevo(ipv6_en(0, 1, 1)));
  CHECK_FALSE(nuevo(ipv6_en(0, 2, 1)));
  CHECK(nuevo(ipv6_en(1, 0, 1)));
  CHECK(nuevo(ipv6_en(2, 0, 1)));
  CHECK_FALSE(nuevo(ipv6_en(3, 0, 1)));
  CHECK(nuevo(ipv4(0xC0A80101u, 1)));
  CHECK_FALSE(nuevo(ipv4(0xC0A80101u, 2)));
  CHECK(nuevo(ipv4(0xC0A80102u, 1)));
  for (auto& puente : puentes.todos()) puente->etapa = ventrik::relay::EtapaPuente::unido;
  CHECK(nuevo(ipv6_en(0, 0, 2)));
}

TEST_CASE("Los arreglos del relay: el bloqueo de un servidor vale para todo el /64") {
  using namespace std::chrono_literals;
  const auto opciones = opciones_sin_apuro();
  const ventrik::relay::Instante t0 = ventrik::relay::Reloj::now();
  ventrik::relay::TablaDeServidores tabla(opciones, t0);
  const auto anotado = tabla.anotar(huella_n(1), ipv4(0x0A000001u, 5000), 7, t0);
  REQUIRE(anotado.servidor);
  const std::uint32_t id = anotado.servidor->id;
  tabla.bloquear(id, ipv6_en(0, 0, 1), 60s, t0);
  CHECK(tabla.bloqueada(id, ipv6_en(0, 0, 1), t0));
  CHECK(tabla.bloqueada(id, ipv6_en(0, 0, 0x77), t0));
  CHECK_FALSE(tabla.bloqueada(id, ipv6_en(0, 1, 1), t0));
  CHECK_FALSE(tabla.bloqueada(id, ipv6_en(0, 0, 1), t0 + 61s));
  tabla.bloquear(id, ipv4(0xC0A80101u, 1), 60s, t0);
  CHECK(tabla.bloqueada(id, ipv4(0xC0A80101u, 2), t0));
  CHECK_FALSE(tabla.bloqueada(id, ipv4(0xC0A80102u, 1), t0));
}

TEST_CASE("Los arreglos del relay: anotarse tiene cubeta por IP y por bloque") {
  using namespace std::chrono_literals;
  using ventrik::relay::Anotacion;
  ventrik::relay::OpcionesRelay opciones;
  opciones.anotaciones_por_minuto = 600;
  opciones.servidores = 1000;
  const ventrik::relay::Instante t0 = ventrik::relay::Reloj::now();
  ventrik::relay::TablaDeServidores tabla(opciones, t0);
  const auto anotar = [&](const ventrik::red::Direccion& ip, ventrik::relay::Instante ahora) {
    const auto resultado = tabla.anotar(huella_n(1), ip, 7, ahora);
    if (resultado.servidor) tabla.quitar(resultado.servidor->id);
    return resultado.anotacion;
  };
  for (std::uint8_t i = 1; i <= 4; ++i) CHECK(anotar(ipv6_en(0, 0, i), t0) == Anotacion::anotado);
  CHECK(anotar(ipv6_en(0, 0, 5), t0) == Anotacion::demasiado_rapido);
  for (std::uint8_t i = 1; i <= 4; ++i) CHECK(anotar(ipv6_en(0, i, 1), t0) == Anotacion::anotado);
  CHECK(anotar(ipv6_en(0, 5, 1), t0) == Anotacion::demasiado_rapido);
  for (std::uint8_t i = 1; i <= 8; ++i) CHECK(anotar(ipv6_en(i, 0, 1), t0) == Anotacion::anotado);
  CHECK(anotar(ipv6_en(9, 0, 1), t0) == Anotacion::demasiado_rapido);
  CHECK(anotar(ipv6({0x20, 0x01, 0x0D, 0xB9, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1}), t0) == Anotacion::anotado);
  for (std::uint16_t i = 1; i <= 4; ++i) CHECK(anotar(ipv4(0x0A000001u, i), t0) == Anotacion::anotado);
  CHECK(anotar(ipv4(0x0A000001u, 5), t0) == Anotacion::demasiado_rapido);
  for (std::uint32_t i = 2; i <= 5; ++i) CHECK(anotar(ipv4(0x0A000000u + i, 1), t0) == Anotacion::anotado);
  CHECK(anotar(ipv4(0x0A000006u, 1), t0) == Anotacion::demasiado_rapido);
  CHECK(anotar(ipv6_en(0, 0, 5), t0 + 30s) == Anotacion::anotado);
  const auto t1 = t0 + 100s;
  const auto lejana = [](std::uint32_t i) {
    return ipv6({0x20, 0x01, 0x0E, 0, static_cast<std::uint8_t>(i >> 8), static_cast<std::uint8_t>(i & 0xFF), 0, 0, 0, 0, 0, 0, 0, 0, 0, 1});
  };
  for (std::uint32_t i = 0; i < 341; ++i) REQUIRE(anotar(lejana(i), t1) == Anotacion::anotado);
  CHECK(anotar(lejana(341), t1) == Anotacion::demasiado_rapido);
  CHECK(anotar(lejana(341), t1 + 1s) == Anotacion::anotado);
}

TEST_CASE("Los arreglos del relay: anotarse vuelve a pedir la dificultad del momento") {
  ventrik::relay::OpcionesRelay opciones;
  opciones.casi_lleno = 1;
  opciones.dificultad = 8;
  BancoDeConsultas banco(opciones);
  auto contexto = banco.contexto();
  const auto primera = identidad_de_consultas();
  const auto segunda = identidad_de_consultas();

  auto& tarde = banco.nueva(1, ip_de_consultas(0xCB007107u, 40000));
  ventrik::relay::al_cifrar(tarde, contexto, banco.t0);
  REQUIRE(tarde.desafio);
  CHECK(tarde.desafio->dificultad == 0);
  const auto viejo = tarde.desafio->bytes;
  auto pedido = firmado_para(primera, banco.huella_relay.bytes(), *tarde.desafio);
  while (ventrik::protocolo::prueba_de_trabajo_valida(tarde.desafio->bytes, primera.huella().bytes(),
                                                      pedido.prueba_de_trabajo, 8)) {
    ++pedido.prueba_de_trabajo;
  }

  auto& otra = anotarse_en(banco, contexto, 2, segunda, ip_de_consultas(0xCB007207u, 40000), banco.t0);
  CHECK(otra.anotado);
  REQUIRE(banco.tabla.cantidad() == 1);
  const auto recordadas = banco.proteccion.ips_recordadas();

  ventrik::relay::anotar(tarde, marco_para(pedido), contexto, banco.t0);
  const auto marcos = salida_de(tarde);
  REQUIRE(marcos.size() >= 2);
  const auto& penultimo = marcos[marcos.size() - 2];
  REQUIRE(penultimo.tipo == static_cast<std::uint16_t>(ventrik::protocolo::RelayNegado::kTipo));
  const auto negado = ventrik::protocolo::leer_mensaje<ventrik::protocolo::RelayNegado>(penultimo.cuerpo);
  REQUIRE(negado);
  CHECK(negado->motivo == ventrik::protocolo::MotivoRelay::prueba_de_trabajo);
  CHECK_FALSE(tarde.anotado);
  CHECK_FALSE(tarde.conexion.cortada());
  CHECK_FALSE(tarde.conexion.despedida());
  CHECK(banco.proteccion.ips_recordadas() == recordadas);
  CHECK(banco.tabla.cantidad() == 1);
  const auto nuevo = ultimo_de<ventrik::protocolo::RelayDesafio>(tarde);
  REQUIRE(nuevo);
  REQUIRE(tarde.desafio);
  CHECK(nuevo->dificultad == 8);
  CHECK(tarde.desafio->dificultad == 8);
  CHECK(nuevo->desafio == tarde.desafio->bytes);
  CHECK(tarde.desafio->bytes != viejo);

  ventrik::relay::anotar(tarde, marco_para(firmado_para(primera, banco.huella_relay.bytes(), *tarde.desafio)), contexto,
                         banco.t0);
  CHECK(tarde.anotado);
  CHECK(banco.tabla.cantidad() == 2);
}

TEST_CASE("Los arreglos del relay: la tabla de busquedas llena niega en vez de vaciarse") {
  using namespace std::chrono_literals;
  BancoDeConsultas banco;
  auto contexto = banco.contexto();
  for (std::uint32_t i = 0; i < ventrik::relay::kMaximoIpsDeBusqueda; ++i) {
    auto& cubeta = banco.busquedas
                       .try_emplace(ventrik::servidor::clave_de_tope(ip_de_consultas(0x0B000000u + i, 1)), 1.0, 1.0,
                                    banco.t0)
                       .first->second;
    REQUIRE(cubeta.tomar(banco.t0));
  }
  ventrik::protocolo::RelayBuscarCodigo buscar;
  buscar.huella_lenta.fill(8);
  auto& consulta = banco.nueva(1, ip_de_consultas(0xCB007107u, 40000));
  ventrik::relay::atender_programa(consulta, marco_para(buscar), contexto, banco.t0);
  const auto negado = ultimo_de<ventrik::protocolo::RelayNegado>(consulta);
  REQUIRE(negado);
  CHECK(negado->motivo == ventrik::protocolo::MotivoRelay::demasiado_rapido);
  CHECK(banco.busquedas.size() == ventrik::relay::kMaximoIpsDeBusqueda);

  auto& otra = banco.nueva(2, ip_de_consultas(0xCB007108u, 40000));
  ventrik::relay::atender_programa(otra, marco_para(buscar), contexto, banco.t0 + 2s);
  const auto despues = ultimo_de<ventrik::protocolo::RelayNegado>(otra);
  REQUIRE(despues);
  CHECK(despues->motivo == ventrik::protocolo::MotivoRelay::no_esta);
  CHECK(banco.busquedas.size() == 1);
}

TEST_CASE("Los arreglos del relay: la tabla de pruebas de puerto llena niega en vez de vaciarse") {
  using namespace std::chrono_literals;
  using ventrik::relay::InicioDePrueba;
  ventrik::relay::OpcionesRelay opciones;
  opciones.pruebas_a_la_vez = 1;
  opciones.pruebas_por_hora_total = 100000;
  const ventrik::relay::Instante t0 = ventrik::relay::Reloj::now();
  ventrik::relay::PruebasDePuerto pruebas(opciones, t0);
  const auto pedido = pedido_de(40000, true, true);
  const std::vector<ventrik::red::Subred> redes;
  ventrik::protocolo::NumeroDePrueba numero{};
  for (std::uint32_t i = 0; i < ventrik::relay::kMaximoIpsDePrueba; ++i) {
    REQUIRE(pruebas.pedir(1, ventrik::red::Direccion{0x0B000000u + i, 5000}, pedido, redes, numero, t0) ==
            InicioDePrueba::numero);
  }
  CHECK(pruebas.pedir(1, ventrik::red::Direccion{0xCB007105u, 5000}, pedido, redes, numero, t0) ==
        InicioDePrueba::demasiadas);
  CHECK(pruebas.pedir(1, ventrik::red::Direccion{0x0B000000u, 5000}, pedido, redes, numero, t0) ==
        InicioDePrueba::numero);
  CHECK(pruebas.pedir(1, ventrik::red::Direccion{0xCB007105u, 5000}, pedido, redes, numero, t0 + 1h) ==
        InicioDePrueba::numero);
}

TEST_CASE("Los arreglos del relay: un /48 que cambia de /64 no llena las cubetas de anotar") {
  using ventrik::relay::Anotacion;
  ventrik::relay::OpcionesRelay opciones;
  opciones.anotaciones_por_minuto = 600;
  opciones.servidores = 2000;
  const ventrik::relay::Instante t0 = ventrik::relay::Reloj::now();
  ventrik::relay::TablaDeServidores tabla(opciones, t0);
  const auto anotar = [&](const ventrik::red::Direccion& ip) {
    const auto resultado = tabla.anotar(huella_n(1), ip, 7, t0);
    if (resultado.servidor) tabla.quitar(resultado.servidor->id);
    return resultado.anotacion;
  };
  for (std::uint32_t i = 0; i < ventrik::relay::kMaximoCubetasDeAnotar; ++i) {
    anotar(ipv6_en(static_cast<std::uint8_t>(i >> 8), static_cast<std::uint8_t>(i & 0xFF), 1));
  }
  CHECK(anotar(ipv6_en(0xFF, 0xFF, 1)) == Anotacion::demasiado_rapido);
  CHECK(anotar(ipv6({0x20, 0x01, 0x0D, 0xB9, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1})) == Anotacion::anotado);
  CHECK(anotar(ipv4(0xCB007107u, 1)) == Anotacion::anotado);
}

TEST_CASE("Los arreglos del relay: la cuota diaria por IP vale para todo el /64") {
  using ventrik::relay::Anotacion;
  ventrik::relay::OpcionesRelay opciones;
  opciones.cuota_diaria_ip = 1000;
  const ventrik::relay::Instante t0 = ventrik::relay::Reloj::now();
  ventrik::relay::TablaDeServidores tabla(opciones, t0);
  const auto primero = tabla.anotar(huella_n(1), ipv6_en(0, 0, 1), 7, t0);
  REQUIRE(primero.servidor);
  CHECK_FALSE(tabla.sumar_cuota(*primero.servidor, 2000, t0));
  tabla.quitar(primero.servidor->id);
  CHECK(tabla.anotar(huella_n(2), ipv6_en(0, 0, 2), 8, t0).anotacion == Anotacion::cuota);
  CHECK(tabla.anotar(huella_n(3), ipv6_en(0, 1, 1), 9, t0).anotacion == Anotacion::anotado);
}

TEST_CASE("Los arreglos del relay: un /48 no llena la tabla de pruebas de puerto") {
  using namespace std::chrono_literals;
  using ventrik::relay::InicioDePrueba;
  ventrik::relay::OpcionesRelay opciones;
  opciones.pruebas_a_la_vez = 100000;
  const ventrik::relay::Instante t0 = ventrik::relay::Reloj::now();
  ventrik::relay::PruebasDePuerto pruebas(opciones, t0);
  const auto pedido = pedido_de(40000, true, true);
  const std::vector<ventrik::red::Subred> redes;
  ventrik::protocolo::NumeroDePrueba numero{};
  for (std::uint32_t i = 0; i < ventrik::relay::kMaximoIpsDePrueba; ++i) {
    pruebas.pedir(i + 1, ipv6_en(static_cast<std::uint8_t>(i >> 8), static_cast<std::uint8_t>(i & 0xFF), 1), pedido,
                  redes, numero, t0);
  }
  CHECK(pruebas.pedir(1, ventrik::red::Direccion{0xCB007105u, 5000}, pedido, redes, numero, t0 + 60s) ==
        InicioDePrueba::numero);
}

TEST_CASE("Control de voz ida y eco: se arma, se lee y lo raro no pasa") {
  using namespace ventrik::protocolo;
  CHECK(kBytesControlDeVoz == 42);
  ControlUdp ida;
  ida.tipo = TipoDeControlUdp::ida_y_vuelta;
  for (std::size_t i = 0; i < ida.valor.size(); ++i) {
    ida.valor[i] = static_cast<std::uint8_t>(i + 7);
  }
  const auto armado = armar_control_de_voz(0x0102030405060708ULL, ida);
  REQUIRE(armado.size() == kBytesControlDeVoz);
  CHECK(armado[0] == 0x08);
  CHECK(armado[7] == 0x01);
  CHECK(armado[8] == 0);
  CHECK(armado[9] == 2);
  const auto separado = separar_numero(armado);
  REQUIRE(separado);
  CHECK(separado->numero == 0x0102030405060708ULL);
  const auto leido = leer_control_de_voz(separado->resto);
  REQUIRE(leido);
  CHECK(leido->tipo == TipoDeControlUdp::ida_y_vuelta);
  CHECK(leido->valor == ida.valor);

  ControlUdp eco = ida;
  eco.tipo = TipoDeControlUdp::eco;
  const auto armado_eco = armar_control_de_voz(5, eco);
  REQUIRE(armado_eco.size() == kBytesControlDeVoz);
  const auto leido_eco = leer_control_de_voz(gsl::span<const std::uint8_t>(armado_eco).subspan(8));
  REQUIRE(leido_eco);
  CHECK(leido_eco->tipo == TipoDeControlUdp::eco);
  CHECK(leido_eco->valor == ida.valor);

  CHECK(armar_control_de_voz(0, ida).empty());
  for (const auto tipo : {TipoDeControlUdp::testigo, TipoDeControlUdp::aviso, TipoDeControlUdp::prueba}) {
    ControlUdp otro = ida;
    otro.tipo = tipo;
    CHECK(armar_control_de_voz(5, otro).empty());
    auto cambiado = armado_eco;
    cambiado[9] = static_cast<std::uint8_t>(tipo);
    CHECK_FALSE(leer_control_de_voz(gsl::span<const std::uint8_t>(cambiado).subspan(8)));
  }
  const gsl::span<const std::uint8_t> resto = gsl::span<const std::uint8_t>(armado).subspan(8);
  CHECK_FALSE(leer_control_de_voz(resto.first(33)));
  auto largo = armado;
  largo.push_back(0);
  CHECK_FALSE(leer_control_de_voz(gsl::span<const std::uint8_t>(largo).subspan(8)));
  auto sin_cero = armado;
  sin_cero[8] = 23;
  CHECK_FALSE(leer_control_de_voz(gsl::span<const std::uint8_t>(sin_cero).subspan(8)));
  auto tipo_raro = armado;
  tipo_raro[9] = 0;
  CHECK_FALSE(leer_control_de_voz(gsl::span<const std::uint8_t>(tipo_raro).subspan(8)));
  CHECK_FALSE(leer_control_de_voz({}));
}

TEST_CASE("Consulta con huella exigida: se confirma solo con la huella buena") {
  using namespace std::chrono_literals;
  using ventrik::relay::ConexionDeConsulta;
  auto identidad = ventrik::cifrado::IdentidadServidor::crear_nueva();
  auto otra = ventrik::cifrado::IdentidadServidor::crear_nueva();
  REQUIRE(identidad);
  REQUIRE(otra);
  auto config_relay = ventrik::cifrado::ConfigTls::para_servidor(*identidad);
  auto config_programa = ventrik::cifrado::ConfigTls::para_programa();
  REQUIRE(config_relay);
  REQUIRE(config_programa);
  const ventrik::red::Direccion origen{0x7F000001, 50000};
  for (const bool buena : {true, false}) {
    CAPTURE(buena);
    Par par = par_de_sockets();
    ConexionDeConsulta relay(std::move(par.servidor), origen, *config_relay, ventrik::relay::Reloj::now() + 10s);
    ConexionDeConsulta programa(std::move(par.cliente), origen, *config_programa, ventrik::relay::Reloj::now() + 10s);
    REQUIRE(programa.exigir_huella(buena ? identidad->huella() : otra->huella()));
    std::vector<ventrik::protocolo::Marco> marcos;
    CHECK_FALSE(programa.huella_confirmada());
    REQUIRE(hasta_que([&] {
      relay.avanzar(ventrik::relay::Reloj::now(), marcos);
      programa.avanzar(ventrik::relay::Reloj::now(), marcos);
      return programa.cifrada();
    }));
    CHECK(marcos.empty());
    CHECK(programa.huella_confirmada() == buena);
  }
  ConexionDeConsulta sin_socket(origen);
  CHECK_FALSE(sin_socket.exigir_huella(identidad->huella()));
  CHECK_FALSE(sin_socket.huella_confirmada());
}

TEST_CASE("Relay voz control por cambio de direccion: una ida por direccion nueva y solo el eco bueno la comprueba") {
  using Alta = ventrik::relay::VozDelRelay::Alta;
  using ventrik::protocolo::ControlUdp;
  using ventrik::protocolo::TipoDeControlUdp;
  using namespace std::chrono_literals;
  const ventrik::relay::Instante t0 = ventrik::relay::Reloj::now();
  const auto servidor = ipv4(0x0A000001u, 5000);
  const auto persona_ip = ipv4(0xC0A80105u, 0);
  const auto nueva = ipv4(0xC0A80177u, 43000);
  const auto intrusa = ipv4(0xC0A80188u, 43000);
  const auto valor_de = [](const ventrik::relay::Reenvio& reenvio, std::uint64_t numero) {
    REQUIRE(reenvio.destino);
    CHECK_FALSE(reenvio.es_voz);
    REQUIRE(reenvio.datos.size() == ventrik::protocolo::kBytesControlDeVoz);
    const auto separado = ventrik::protocolo::separar_numero(reenvio.datos);
    REQUIRE(separado);
    CHECK(separado->numero == numero);
    const auto control = ventrik::protocolo::leer_control_de_voz(separado->resto);
    REQUIRE(control);
    CHECK(control->tipo == TipoDeControlUdp::ida_y_vuelta);
    return control->valor;
  };
  const auto eco = [](std::uint64_t numero, const std::array<std::uint8_t, 32>& valor) {
    return ventrik::protocolo::armar_control_de_voz(numero, ControlUdp{TipoDeControlUdp::eco, valor});
  };
  ventrik::relay::VozDelRelay voz;
  voz.servidor_nuevo(1, lleno_de(1));
  confirmar(voz, servidor, lleno_de(1), t0);
  REQUIRE(voz.alta(1, 42, 5, persona_ip, t0) == Alta::hecha);
  REQUIRE(voz.alta(1, 43, 5, persona_ip, t0) == Alta::hecha);

  const auto chico = voz.recibir(nueva, voz_de(42, 9), t0);
  REQUIRE(chico.destino);
  CHECK(*chico.destino == servidor);
  CHECK(chico.es_voz);
  const auto de_nueva = voz_de(42, 40);
  const auto ida = voz.recibir(nueva, de_nueva, t0);
  CHECK(*ida.destino == nueva);
  CHECK(ida.datos.size() <= de_nueva.size());
  const auto valor = valor_de(ida, 42);
  const auto segunda = voz.recibir(nueva, de_nueva, t0 + 1s);
  REQUIRE(segunda.destino);
  CHECK(*segunda.destino == servidor);
  CHECK(segunda.es_voz);
  CHECK_FALSE(voz.recibir(servidor, voz_de(42, 400), t0 + 1s).destino);

  auto otro_valor = valor;
  otro_valor[0] ^= 1;
  CHECK_FALSE(voz.recibir(nueva, eco(42, otro_valor), t0 + 2s).destino);
  CHECK_FALSE(voz.recibir(intrusa, eco(42, valor), t0 + 2s).destino);
  CHECK_FALSE(voz.recibir(servidor, voz_de(42, 400), t0 + 2s).destino);
  CHECK_FALSE(voz.recibir(nueva, eco(42, valor), t0 + 3s).destino);
  for (int vez = 0; vez < 5; ++vez) {
    const auto vuelta = voz.recibir(servidor, voz_de(42, 900), t0 + 3s);
    REQUIRE(vuelta.destino);
    CHECK(*vuelta.destino == nueva);
    CHECK(vuelta.es_voz);
  }
  CHECK(valor_de(voz.recibir(intrusa, voz_de(42, 40), t0 + 4s), 42) != valor);
  CHECK_FALSE(voz.recibir(servidor, voz_de(42, 400), t0 + 4s).destino);

  const auto valor43 = valor_de(voz.recibir(nueva, voz_de(43, 40), t0), 43);
  CHECK_FALSE(voz.recibir(nueva, eco(43, valor43), t0 + ventrik::relay::kEsperaDeEco).destino);
  CHECK_FALSE(voz.recibir(servidor, voz_de(43, 400), t0 + ventrik::relay::kEsperaDeEco).destino);
  valor_de(voz.recibir(nueva, voz_de(43, 40), t0 + ventrik::relay::kEsperaDeEco), 43);
  const auto desde_puente = voz.recibir(ipv4(0xC0A80105u, 41000), voz_de(43, 40), t0 + 20s);
  REQUIRE(desde_puente.destino);
  CHECK(*desde_puente.destino == servidor);
  CHECK(desde_puente.es_voz);
  CHECK(voz.recibir(servidor, voz_de(43, 900), t0 + 20s).destino);
}

TEST_CASE("Filtro6662 el relay sabe devolver la prueba de un código") {
  static_assert(std::is_same<decltype(std::declval<const ventrik::relay::Codigos&>().prueba_de(lenta_n(1))),
                             ventrik::relay::PruebaLenta>::value,
                "prueba_de devuelve la prueba");
  static_assert(std::tuple_size<ventrik::relay::PruebaLenta>::value == ventrik::protocolo::kBytesPruebaLenta,
                "prueba de 32 bytes");
  CHECK(ventrik::relay::Codigos(3, 5).cantidad() == 0);
}

TEST_CASE("Filtro6663 el relay guarda la prueba de cada código y no deja que otro servidor la cambie") {
  const std::uint64_t ahora = 1000000;
  ventrik::relay::Codigos codigos(3, 5);
  auto pedido = codigo_n(1, ahora + 5000);
  pedido.prueba.fill(0xA1);
  CHECK(codigos.anotar(1, pedido, ahora));
  CHECK(codigos.prueba_de(lenta_n(1)) == pedido.prueba);
  CHECK(codigos.prueba_de(lenta_n(2)) == ventrik::relay::PruebaLenta{});
  auto ajeno = pedido;
  ajeno.prueba.fill(0xB2);
  CHECK_FALSE(codigos.anotar(2, ajeno, ahora));
  CHECK(codigos.prueba_de(lenta_n(1)) == pedido.prueba);
  auto renovado = pedido;
  renovado.prueba.fill(0xC3);
  CHECK(codigos.anotar(1, renovado, ahora));
  CHECK(codigos.prueba_de(lenta_n(1)) == renovado.prueba);
  codigos.quitar(1, lenta_n(1));
  CHECK(codigos.prueba_de(lenta_n(1)) == ventrik::relay::PruebaLenta{});
}

TEST_CASE("Arreglos 69 del relay: el tope global de anotar corre cerca de llenarse y no gasta fichas ajenas") {
  using namespace std::chrono_literals;
  using ventrik::relay::Anotacion;
  ventrik::relay::OpcionesRelay opciones;
  opciones.anotaciones_por_minuto = 3;
  const ventrik::relay::Instante t0 = ventrik::relay::Reloj::now();
  {
    ventrik::relay::TablaDeServidores tabla(opciones, t0);
    for (std::uint8_t i = 1; i <= 6; ++i) {
      CHECK(tabla.anotar(huella_n(i), {0x0A000001u + (static_cast<std::uint32_t>(i) << 8), 1}, i, t0).anotacion ==
            Anotacion::anotado);
    }
  }
  opciones.casi_lleno = 0;
  ventrik::relay::TablaDeServidores tabla(opciones, t0);
  for (std::uint8_t i = 1; i <= 3; ++i) {
    REQUIRE(tabla.anotar(huella_n(i), {0x0A000001u + (static_cast<std::uint32_t>(i) << 8), 1}, i, t0).anotacion ==
            Anotacion::anotado);
  }
  for (int i = 0; i < 6; ++i) {
    CHECK(tabla.anotar(huella_n(9), {0x0C000001u, 1}, 9, t0).anotacion == Anotacion::demasiado_rapido);
  }
  CHECK(tabla.anotar(huella_n(9), {0x0C000001u, 1}, 9, t0 + 25s).anotacion == Anotacion::anotado);
}

TEST_CASE("Arreglos 69 del relay: los intentos rechazados no borran la cuota gastada de una IP") {
  using ventrik::relay::Anotacion;
  ventrik::relay::OpcionesRelay opciones;
  opciones.servidores = 1;
  opciones.cuota_diaria_servidor = 0;
  opciones.cuota_diaria_ip = 1500;
  const ventrik::relay::Instante t0 = ventrik::relay::Reloj::now();
  ventrik::relay::TablaDeServidores tabla(opciones, t0);
  auto* a = tabla.anotar(huella_n(1), {0x0A000001u, 1}, 1, t0).servidor;
  REQUIRE(a);
  CHECK(tabla.sumar_cuota(*a, 1400, t0));
  tabla.quitar(a->id);
  auto* x = tabla.anotar(huella_n(2), {0x0B000001u, 1}, 2, t0).servidor;
  REQUIRE(x);
  const std::uint32_t id_x = x->id;
  tabla.contar_admitidas(id_x, 1, t0);
  for (std::uint32_t i = 0; i < 300; ++i) {
    ventrik::cifrado::Huella::Bytes huella{};
    huella[0] = static_cast<std::uint8_t>(i);
    huella[1] = static_cast<std::uint8_t>(i >> 8);
    huella[2] = 0x69;
    CHECK(tabla.anotar(huella, {0x0C000001u + (i << 8), 1}, 10 + i, t0).anotacion == Anotacion::lleno);
  }
  tabla.quitar(id_x);
  auto* otra_vez = tabla.anotar(huella_n(1), {0x0A000001u, 2}, 3, t0).servidor;
  REQUIRE(otra_vez);
  CHECK_FALSE(tabla.sumar_cuota(*otra_vez, 200, t0));
}

TEST_CASE("Arreglos 69 del relay: con la tabla de cuotas llena se borra la menos usada") {
  using ventrik::relay::Anotacion;
  auto opciones = opciones_sin_apuro();
  opciones.servidores = 300;
  opciones.cuota_diaria_servidor = 0;
  opciones.cuota_diaria_ip = 1500;
  const ventrik::relay::Instante t0 = ventrik::relay::Reloj::now();
  ventrik::relay::TablaDeServidores tabla(opciones, t0);
  auto* a = tabla.anotar(huella_n(1), {0x0A000001u, 1}, 1, t0).servidor;
  REQUIRE(a);
  CHECK(tabla.sumar_cuota(*a, 1400, t0));
  tabla.quitar(a->id);
  for (std::uint32_t i = 0; i + 1 < ventrik::relay::kMaximoCuotasPorIp; ++i) {
    ventrik::cifrado::Huella::Bytes huella{};
    huella[0] = static_cast<std::uint8_t>(i);
    huella[1] = 0x69;
    const auto resultado = tabla.anotar(huella, {0x0B000001u + (i << 8), 1}, 10 + i, t0);
    REQUIRE(resultado.anotacion == Anotacion::anotado);
    tabla.quitar(resultado.servidor->id);
  }
  CHECK(tabla.anotar(huella_n(2), {0x0C000001u, 1}, 2, t0).anotacion == Anotacion::anotado);
  auto* otra_vez = tabla.anotar(huella_n(1), {0x0A000001u, 2}, 3, t0).servidor;
  REQUIRE(otra_vez);
  CHECK_FALSE(tabla.sumar_cuota(*otra_vez, 200, t0));
}

TEST_CASE("Arreglos 69 del relay: con CGNAT varias personas de una IPv4 empiezan puentes a la vez") {
  using ventrik::protocolo::ClaseDeSaludo;
  using ventrik::relay::Llamado;
  const ventrik::relay::OpcionesRelay opciones;
  const ventrik::relay::Instante t0 = ventrik::relay::Reloj::now();
  ventrik::relay::TablaDeServidores tabla(opciones, t0);
  REQUIRE(tabla.anotar(huella_n(1), ipv4(0x0A000001u, 5000), 7, t0).servidor);
  REQUIRE(tabla.anotar(huella_n(2), ipv4(0x0B000001u, 5000), 8, t0).servidor);
  ventrik::relay::Puentes puentes(opciones);
  std::vector<ventrik::relay::Puente*> abiertos;
  for (std::uint16_t puerto = 1; puerto <= 4; ++puerto) {
    auto* puente = puentes.nuevo(ventrik::red::Socket(), ipv4(0xC0A80101u, puerto), t0);
    REQUIRE(puente);
    abiertos.push_back(puente);
  }
  CHECK_FALSE(puentes.nuevo(ventrik::red::Socket(), ipv4(0xC0A80101u, 5), t0));
  CHECK(puentes.revisar_saludo(*abiertos[0], saludo_de(ClaseDeSaludo::puente, huella_n(1)), tabla, t0) ==
        Llamado::avisar_al_servidor);
  CHECK(puentes.revisar_saludo(*abiertos[1], saludo_de(ClaseDeSaludo::puente, huella_n(2)), tabla, t0) ==
        Llamado::avisar_al_servidor);
}
