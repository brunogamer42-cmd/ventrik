#include <cstdint>
#include <optional>
#include <vector>

#include "client/explorar_publicos.h"
#include "explorar_publicos_de_prueba.h"
#include <doctest/doctest.h>

using namespace ventrik;
using namespace ventrik::cliente;
using explorar_de_prueba::fichas_directas;
using explorar_de_prueba::ficha_por_relay_ip;
using explorar_de_prueba::lista_con;
using explorar_de_prueba::lista_nueva;

namespace {

constexpr std::uint64_t kCincoMinutos = 300000;
constexpr std::uint64_t kAhora = 10000000;

ListaGuardada copia_de(std::uint64_t version, std::uint64_t fecha_ms, std::size_t cuantas) {
  ListaGuardada copia;
  copia.version = version;
  copia.fecha_ms = fecha_ms;
  copia.fichas = fichas_directas(cuantas);
  return copia;
}

cifrado::Huella::Bytes huella_numero(std::uint8_t n) {
  cifrado::Huella::Bytes huella{};
  huella.fill(n);
  return huella;
}

}

TEST_CASE("AperturaConCacheRecienteNoBajaYPublicaLasFichas") {
  MarcaDeBajada marca;
  marca.sin_pedir_hasta = 99;
  EstadoPublicos estado;
  empezar_apertura(copia_de(7, kAhora - 1000, 3), 0, kAhora, marca, estado);
  CHECK(marca.version == 7);
  CHECK(marca.fecha_ms == kAhora - 1000);
  CHECK(marca.proxima_bajada == kAhora - 1000 + kCincoMinutos);
  CHECK(marca.sin_pedir_hasta == 0);
  CHECK(estado.fichas.size() == 3);
  CHECK(estado.lista_nueva);
  CHECK(estado.version == 7);
  CHECK(estado.fecha_ms == kAhora - 1000);
  CHECK_FALSE(estado.bajando);
}

TEST_CASE("AperturaConCacheViejaBajaYa") {
  MarcaDeBajada marca;
  EstadoPublicos estado;
  empezar_apertura(copia_de(4, kAhora - kCincoMinutos, 2), 0, kAhora, marca, estado);
  CHECK(marca.proxima_bajada == kAhora);
  CHECK(estado.bajando);
  CHECK(estado.lista_nueva);
  CHECK(estado.fichas.size() == 2);
}

TEST_CASE("AperturaSinCacheBajaYaSinListaNueva") {
  MarcaDeBajada marca;
  marca.version = 5;
  marca.fecha_ms = 5;
  EstadoPublicos estado;
  empezar_apertura(std::nullopt, 0, kAhora, marca, estado);
  CHECK(marca.version == 0);
  CHECK(marca.fecha_ms == 0);
  CHECK(marca.proxima_bajada == kAhora);
  CHECK(estado.bajando);
  CHECK_FALSE(estado.lista_nueva);
  CHECK(estado.fichas.empty());
}

TEST_CASE("AperturaUsaLaRespuestaMasNuevaQueLaCache") {
  MarcaDeBajada marca;
  EstadoPublicos estado;
  empezar_apertura(copia_de(3, kAhora - 2 * kCincoMinutos, 1), kAhora - 1000, kAhora, marca, estado);
  CHECK(marca.fecha_ms == kAhora - 1000);
  CHECK(marca.version == 3);
  CHECK(marca.proxima_bajada == kAhora - 1000 + kCincoMinutos);
  CHECK_FALSE(estado.bajando);
  CHECK(estado.fecha_ms == kAhora - 1000);
}

TEST_CASE("AperturaConFechaFuturaBajaYa") {
  MarcaDeBajada marca;
  EstadoPublicos estado;
  empezar_apertura(copia_de(2, kAhora + 50000, 1), 0, kAhora, marca, estado);
  CHECK(marca.proxima_bajada == kAhora);
  CHECK(estado.bajando);
}

TEST_CASE("BajadaNuevaMueveLasFichasYCorreLaFecha") {
  MarcaDeBajada marca;
  marca.version = 1;
  EstadoPublicos estado;
  auto bajada = lista_nueva(9, fichas_directas(4));
  anotar_bajada(bajada, kAhora, marca, estado);
  CHECK(marca.version == 9);
  CHECK(marca.fecha_ms == kAhora);
  CHECK(marca.proxima_bajada == kAhora + kCincoMinutos);
  CHECK(estado.fichas.size() == 4);
  CHECK(bajada.fichas.empty());
  CHECK(estado.lista_nueva);
  CHECK(estado.version == 9);
  CHECK(estado.fecha_ms == kAhora);
  CHECK(estado.ultimo == ResultadoDeLista::nueva);
  CHECK_FALSE(estado.bajando);
}

TEST_CASE("BajadaSinCambiosCorreLaFechaSinFichas") {
  MarcaDeBajada marca;
  marca.version = 6;
  marca.fecha_ms = 1;
  EstadoPublicos estado;
  estado.bajando = true;
  auto bajada = lista_con(ResultadoDeLista::sin_cambios);
  anotar_bajada(bajada, kAhora, marca, estado);
  CHECK(marca.version == 6);
  CHECK(marca.fecha_ms == kAhora);
  CHECK(marca.proxima_bajada == kAhora + kCincoMinutos);
  CHECK(estado.fichas.empty());
  CHECK_FALSE(estado.lista_nueva);
  CHECK(estado.fecha_ms == kAhora);
  CHECK(estado.ultimo == ResultadoDeLista::sin_cambios);
  CHECK_FALSE(estado.bajando);
}

TEST_CASE("BajadaNegadaEsperaLoQuePideYNuncaMenosDeUnMinuto") {
  MarcaDeBajada marca;
  marca.fecha_ms = 42;
  EstadoPublicos estado;
  auto bajada = lista_con(ResultadoDeLista::negado, 120);
  anotar_bajada(bajada, kAhora, marca, estado);
  CHECK(marca.sin_pedir_hasta == kAhora + 120000);
  CHECK(marca.proxima_bajada == kAhora + 120000);
  CHECK(marca.fecha_ms == 42);
  CHECK(estado.fecha_ms == 42);
  CHECK(estado.segundos_de_espera == 120);
  CHECK(estado.ultimo == ResultadoDeLista::negado);
  CHECK_FALSE(estado.bajando);

  auto corta = lista_con(ResultadoDeLista::negado, 5);
  anotar_bajada(corta, kAhora, marca, estado);
  CHECK(marca.sin_pedir_hasta == kAhora + 60000);
  CHECK(marca.proxima_bajada == kAhora + 60000);
  CHECK(estado.segundos_de_espera == 5);
}

TEST_CASE("BajadaFallidaReintentaALosCincoMinutos") {
  for (const auto resultado : {ResultadoDeLista::dificil, ResultadoDeLista::otra_version,
                               ResultadoDeLista::sin_directorio, ResultadoDeLista::cortada}) {
    MarcaDeBajada marca;
    marca.version = 3;
    marca.fecha_ms = 77;
    EstadoPublicos estado;
    estado.bajando = true;
    auto bajada = lista_con(resultado);
    anotar_bajada(bajada, kAhora, marca, estado);
    CHECK(marca.version == 3);
    CHECK(marca.fecha_ms == 77);
    CHECK(marca.sin_pedir_hasta == 0);
    CHECK(marca.proxima_bajada == kAhora + kCincoMinutos);
    CHECK(estado.ultimo == resultado);
    CHECK(estado.fecha_ms == 77);
    CHECK_FALSE(estado.lista_nueva);
    CHECK_FALSE(estado.bajando);
  }
}

TEST_CASE("PingDeRelayAnotaYBorraSinRespuesta") {
  EstadoPublicos estado;
  const auto clave = clave_de_relay(*ficha_por_relay_ip().relay);
  anotar_ping_relay(clave, std::uint16_t{35}, estado);
  CHECK(estado.pings.relays.at(clave) == 35);
  CHECK(estado.numero_de_pings == 1);
  anotar_ping_relay(clave, std::nullopt, estado);
  CHECK(estado.pings.relays.count(clave) == 0);
  CHECK(estado.numero_de_pings == 2);
}

TEST_CASE("PingDirectoAnotaYAvisaQueRespondio") {
  EstadoPublicos estado;
  estado.midiendo = true;
  anotar_ping_directo(huella_numero(8), std::uint16_t{12}, estado);
  CHECK(estado.pings.directos.at(huella_numero(8)) == 12);
  CHECK(estado.respondio == huella_numero(8));
  CHECK(estado.numero_de_pings == 1);
  CHECK_FALSE(estado.midiendo);

  EstadoPublicos sin_respuesta;
  sin_respuesta.midiendo = true;
  anotar_ping_directo(huella_numero(9), std::nullopt, sin_respuesta);
  CHECK(sin_respuesta.pings.directos.empty());
  CHECK_FALSE(sin_respuesta.respondio.has_value());
  CHECK(sin_respuesta.numero_de_pings == 0);
  CHECK_FALSE(sin_respuesta.midiendo);
}

TEST_CASE("MapasDePingsSeVacianAlPasarElTope") {
  EstadoPublicos estado;
  for (std::size_t i = 0; i <= kMaximoPingsGuardados; ++i) {
    cifrado::Huella::Bytes huella{};
    huella[0] = static_cast<std::uint8_t>(i & 0xFF);
    huella[1] = static_cast<std::uint8_t>(i >> 8);
    anotar_ping_directo(huella, std::uint16_t{20}, estado);
    anotar_ping_relay(ClaveDeRelay{huella, "1.2.3.4:7703"}, std::uint16_t{20}, estado);
  }
  CHECK(estado.pings.directos.size() <= kMaximoPingsGuardados);
  CHECK(estado.pings.relays.size() <= kMaximoPingsGuardados);
  CHECK(estado.pings.directos.size() < 5);
  CHECK(estado.pings.relays.size() < 5);
}
