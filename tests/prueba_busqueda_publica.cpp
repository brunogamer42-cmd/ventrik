#include <chrono>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "client/busqueda_publica.h"
#include "common/plegado.h"
#include "common/textos.h"
#include "directorio_fichas_de_prueba.h"
#include <doctest/doctest.h>

using namespace ventrik;
using namespace ventrik::cliente;
using directorio_de_prueba::huella_de;
using directorio_de_prueba::ip;
using directorio_de_prueba::publica_directa;
using directorio_de_prueba::publica_por_relay;

namespace {

protocolo::FichaPublica ficha_con(std::uint8_t semilla, const std::string& nombre) {
  auto ficha = publica_directa();
  ficha.huella = huella_de(semilla);
  ficha.ficha.nombre = nombre;
  ficha.directo = ip(("203.0.113." + std::to_string(semilla) + ":7700").c_str());
  return ficha;
}

std::vector<std::size_t> cuales(const std::vector<FilaPublica>& filas) {
  std::vector<std::size_t> cuales;
  for (const auto& fila : filas) {
    cuales.push_back(fila.cual);
  }
  return cuales;
}

std::vector<FilaPublica> buscar(const std::vector<protocolo::FichaPublica>& fichas, const Filtro& filtro,
                                const std::vector<Pais>& paises = {}, const PingsDeExplorar& pings = {}) {
  return filtrar(fichas, preparar(fichas, paises), filtro, pings);
}

ServidorGuardado guardado_con(std::uint8_t semilla, const std::string& nombre, const char* direccion) {
  ServidorGuardado guardado;
  guardado.direccion = ip(direccion);
  guardado.huella = huella_de(semilla);
  guardado.nombre_servidor = nombre;
  return guardado;
}

std::string pais_numero(std::size_t n) {
  const std::string codigo = {static_cast<char>('A' + n / 26), static_cast<char>('A' + n % 26)};
  return codigo + " Pais" + std::to_string(n);
}

}

TEST_CASE("EscuadronEncuentraEscuadronConTilde") {
  const std::vector<protocolo::FichaPublica> fichas = {ficha_con(1, "Escuadr\xC3\xB3n Alfa"), ficha_con(2, "Otro sitio")};
  Filtro filtro;
  filtro.texto = "escuadron";
  CHECK(cuales(buscar(fichas, filtro)) == std::vector<std::size_t>{0});
  filtro.texto = "ESCUADR\xC3\x93N";
  CHECK(cuales(buscar(fichas, filtro)) == std::vector<std::size_t>{0});
  filtro.texto.clear();
  CHECK(buscar(fichas, filtro).size() == 2);
}

TEST_CASE("NombreVaArribaYDiceConQueCoincidio") {
  auto por_ciudad = ficha_con(1, "Otro sitio");
  por_ciudad.ficha.ciudad = "Escuadron";
  const std::vector<protocolo::FichaPublica> fichas = {por_ciudad, ficha_con(2, "Escuadron Beta")};
  Filtro filtro;
  filtro.texto = "escuadron";
  const auto filas = buscar(fichas, filtro);
  REQUIRE(filas.size() == 2);
  CHECK(filas[0].cual == 1);
  CHECK(filas[0].por_nombre);
  CHECK(filas[1].cual == 0);
  CHECK_FALSE(filas[1].por_nombre);
}

TEST_CASE("BuscaPorIpPaisYCiudad") {
  const std::vector<Pais> paises = leer_paises("AR Argentina|CL Chile");
  auto uno = ficha_con(10, "Uno");
  uno.ficha.pais = "AR";
  uno.ficha.ciudad = "Rosario";
  auto dos = ficha_con(11, "Dos");
  dos.ficha.pais = "CL";
  dos.ficha.ciudad = "Temuco";
  const std::vector<protocolo::FichaPublica> fichas = {uno, dos};
  Filtro filtro;
  filtro.texto = "203.0.113.11";
  auto filas = buscar(fichas, filtro, paises);
  REQUIRE(filas.size() == 1);
  CHECK(filas[0].cual == 1);
  CHECK_FALSE(filas[0].por_nombre);
  filtro.texto = "rosario";
  CHECK(cuales(buscar(fichas, filtro, paises)) == std::vector<std::size_t>{0});
  filtro.texto = "chile";
  CHECK(cuales(buscar(fichas, filtro, paises)) == std::vector<std::size_t>{1});
  filtro.texto = "argentina";
  CHECK(cuales(buscar(fichas, filtro, paises)) == std::vector<std::size_t>{0});
}

TEST_CASE("FiltroCategoria") {
  auto tiros = ficha_con(1, "Tiros");
  tiros.ficha.categoria = protocolo::Categoria::shooters;
  auto musica = ficha_con(2, "Musica");
  musica.ficha.categoria = protocolo::Categoria::musica;
  const std::vector<protocolo::FichaPublica> fichas = {tiros, musica};
  Filtro filtro;
  CHECK(buscar(fichas, filtro).size() == 2);
  filtro.categoria = static_cast<std::uint8_t>(protocolo::Categoria::musica);
  CHECK(cuales(buscar(fichas, filtro)) == std::vector<std::size_t>{1});
  filtro.categoria = static_cast<std::uint8_t>(protocolo::Categoria::mmo);
  CHECK(buscar(fichas, filtro).empty());
}

TEST_CASE("FiltroRegionYSinPais") {
  auto argentino = ficha_con(1, "Argentino");
  argentino.ficha.pais = "AR";
  auto chileno = ficha_con(2, "Chileno");
  chileno.ficha.pais = "CL";
  auto sin_pais = ficha_con(3, "Sin pais");
  sin_pais.ficha.pais.clear();
  const std::vector<protocolo::FichaPublica> fichas = {argentino, chileno, sin_pais};
  Filtro filtro;
  CHECK(buscar(fichas, filtro).size() == 3);
  filtro.pais = "AR";
  CHECK(cuales(buscar(fichas, filtro)) == std::vector<std::size_t>{0});
  filtro.pais = kSinPais;
  CHECK(cuales(buscar(fichas, filtro)) == std::vector<std::size_t>{2});
  filtro.pais = "CL";
  CHECK(cuales(buscar(fichas, filtro)) == std::vector<std::size_t>{1});
}

TEST_CASE("ConLugarLibreYSinContrasena") {
  auto lleno = ficha_con(1, "Lleno");
  lleno.ficha.personas = lleno.ficha.tope;
  lleno.ficha.con_contrasena = false;
  auto con_clave = ficha_con(2, "Con clave");
  con_clave.ficha.personas = 1;
  con_clave.ficha.con_contrasena = true;
  auto libre = ficha_con(3, "Libre");
  libre.ficha.personas = 1;
  libre.ficha.con_contrasena = false;
  const std::vector<protocolo::FichaPublica> fichas = {lleno, con_clave, libre};
  Filtro filtro;
  filtro.con_lugar = true;
  CHECK(cuales(buscar(fichas, filtro)) == (std::vector<std::size_t>{1, 2}));
  filtro.con_lugar = false;
  filtro.sin_contrasena = true;
  CHECK(cuales(buscar(fichas, filtro)) == (std::vector<std::size_t>{0, 2}));
  filtro.con_lugar = true;
  CHECK(cuales(buscar(fichas, filtro)) == std::vector<std::size_t>{2});
}

TEST_CASE("OrdenPorPingSinMedirAlFinal") {
  auto lejos = publica_por_relay();
  lejos.huella = huella_de(1);
  lejos.ms_al_relay = 50;
  auto sin_medir = ficha_con(2, "Directo sin medir");
  auto cerca = publica_por_relay();
  cerca.huella = huella_de(3);
  cerca.ms_al_relay = 20;
  const std::vector<protocolo::FichaPublica> fichas = {lejos, sin_medir, cerca};
  PingsDeExplorar pings;
  pings.relays[clave_de_relay(*lejos.relay)] = 10;
  Filtro filtro;
  filtro.orden = OrdenPublico::ping;
  CHECK(cuales(buscar(fichas, filtro, {}, pings)) == (std::vector<std::size_t>{2, 0, 1}));
}

TEST_CASE("OrdenPorPersonasYNombre") {
  auto b = ficha_con(1, "Bravo");
  b.ficha.personas = 3;
  auto a = ficha_con(2, "alfa");
  a.ficha.personas = 9;
  auto c = ficha_con(3, "Charlie");
  c.ficha.personas = 3;
  const std::vector<protocolo::FichaPublica> fichas = {b, a, c};
  Filtro filtro;
  filtro.orden = OrdenPublico::personas;
  CHECK(cuales(buscar(fichas, filtro)) == (std::vector<std::size_t>{1, 0, 2}));
  filtro.orden = OrdenPublico::nombre;
  CHECK(cuales(buscar(fichas, filtro)) == (std::vector<std::size_t>{1, 0, 2}));
  auto z = ficha_con(4, "zeta");
  z.ficha.personas = 20;
  const std::vector<protocolo::FichaPublica> otras = {z, b, a};
  filtro.orden = OrdenPublico::nombre;
  CHECK(cuales(buscar(otras, filtro)) == (std::vector<std::size_t>{2, 1, 0}));
  filtro.orden = OrdenPublico::personas;
  CHECK(cuales(buscar(otras, filtro)) == (std::vector<std::size_t>{0, 2, 1}));
}

TEST_CASE("LeerLosTreintaYUnPaises") {
  std::string lista;
  for (std::size_t i = 0; i < 31; ++i) {
    lista += (i == 0 ? "" : "|") + pais_numero(i);
  }
  auto paises = leer_paises(lista);
  REQUIRE(paises.size() == 31);
  CHECK(paises[0].codigo == "AA");
  CHECK(paises[0].nombre == "Pais0");
  CHECK(paises[30].codigo == "BE");
  std::string larga;
  for (std::size_t i = 0; i < 200; ++i) {
    larga += (i == 0 ? "" : "|") + pais_numero(i);
  }
  CHECK(leer_paises(larga).size() == 64);
  CHECK(leer_paises("").empty());
}

TEST_CASE("PaisesConBasuraNoRompen") {
  const std::string nombre_64(64, 'x');
  const std::string nombre_65(65, 'x');
  const auto paises = leer_paises("ar Argentina|A Chile|ARG Peru|AR |BR Brasil|||ZZ" + std::string(1, '\0') + "|CL " +
                                  nombre_64 + "|UY " + nombre_65 + "|PY Paraguay");
  std::vector<std::string> codigos;
  for (const auto& pais : paises) {
    codigos.push_back(pais.codigo);
  }
  CHECK(codigos == (std::vector<std::string>{"BR", "CL", "PY"}));
  CHECK(leer_paises("|||").empty());
  CHECK(leer_paises(std::string(100000, '|')).empty());
  CHECK(leer_paises(std::string(100000, 'A')).empty());
}

TEST_CASE("BuscablesDeOtroLargoDaVacio") {
  const std::vector<protocolo::FichaPublica> fichas = {ficha_con(1, "Uno"), ficha_con(2, "Dos")};
  auto buscables = preparar(fichas, {});
  REQUIRE(buscables.size() == 2);
  buscables.pop_back();
  Filtro filtro;
  CHECK(filtrar(fichas, buscables, filtro, PingsDeExplorar{}).empty());
  std::vector<ServidorGuardado> guardados = {guardado_con(50, "Uno", "198.51.100.7:7700")};
  marcar_publicas(buscables, fichas, guardados);
  CHECK_FALSE(buscables[0].parece_falso);
  CHECK_FALSE(buscables[0].guardado);
}

TEST_CASE("MismoNombreOtraHuellaPareceFalsa") {
  const std::vector<protocolo::FichaPublica> fichas = {ficha_con(1, "Escuadron Alfa")};
  auto buscables = preparar(fichas, {});
  CHECK_FALSE(buscables[0].parece_falso);
  CHECK_FALSE(buscables[0].guardado);
  marcar_publicas(buscables, fichas, {guardado_con(50, "ESCUADR\xC3\x93N alfa", "198.51.100.7:7700")});
  CHECK(buscables[0].parece_falso);
  CHECK_FALSE(buscables[0].guardado);
}

TEST_CASE("MismaDireccionOtraHuellaPareceFalsa") {
  const std::vector<protocolo::FichaPublica> fichas = {ficha_con(1, "Escuadron Alfa")};
  auto buscables = preparar(fichas, {});
  marcar_publicas(buscables, fichas, {guardado_con(50, "Otro nombre", "203.0.113.1:7700")});
  CHECK(buscables[0].parece_falso);
  CHECK_FALSE(buscables[0].guardado);
  auto otra_direccion = preparar(fichas, {});
  marcar_publicas(otra_direccion, fichas, {guardado_con(50, "Otro nombre", "203.0.113.99:7700")});
  CHECK_FALSE(otra_direccion[0].parece_falso);
}

TEST_CASE("NombreDeFabricaNoMarca") {
  const std::string de_fabrica(texto(Idioma{0}, Clave::servidor_nombre_de_fabrica));
  REQUIRE(es_nombre_de_fabrica(de_fabrica));
  const std::vector<protocolo::FichaPublica> fichas = {ficha_con(1, de_fabrica)};
  auto buscables = preparar(fichas, {});
  marcar_publicas(buscables, fichas, {guardado_con(50, de_fabrica, "198.51.100.7:7700")});
  CHECK_FALSE(buscables[0].parece_falso);
  CHECK_FALSE(buscables[0].guardado);
}

TEST_CASE("HuellaViejaDeAtrasCuentaComoGuardado") {
  const std::vector<protocolo::FichaPublica> fichas = {ficha_con(1, "Escuadron Alfa"), ficha_con(2, "Otro")};
  auto buscables = preparar(fichas, {});
  auto guardado = guardado_con(50, "Escuadron Alfa", "198.51.100.7:7700");
  guardado.atras.push_back(huella_de(1));
  marcar_publicas(buscables, fichas, {guardado});
  CHECK(buscables[0].guardado);
  CHECK_FALSE(buscables[0].parece_falso);
  CHECK_FALSE(buscables[1].guardado);
  auto mismo = ficha_con(3, "Escuadron Alfa");
  mismo.huella = huella_de(50);
  const std::vector<protocolo::FichaPublica> con_la_actual = {mismo};
  auto marcados = preparar(con_la_actual, {});
  marcar_publicas(marcados, con_la_actual, {guardado});
  CHECK(marcados[0].guardado);
  CHECK_FALSE(marcados[0].parece_falso);
}

TEST_CASE("FiltrarNoMiraGuardados") {
  const std::vector<protocolo::FichaPublica> fichas = {ficha_con(1, "Uno"), ficha_con(2, "Dos")};
  auto buscables = preparar(fichas, {});
  buscables[0].parece_falso = true;
  buscables[1].guardado = true;
  Filtro filtro;
  CHECK(cuales(filtrar(fichas, buscables, filtro, PingsDeExplorar{})) == (std::vector<std::size_t>{0, 1}));
}

TEST_CASE("FiltrarDosMilConTreintaYDosGuardadosRapido" * doctest::skip()) {
  std::vector<protocolo::FichaPublica> fichas;
  for (std::size_t i = 0; i < 2000; ++i) {
    auto ficha = ficha_con(static_cast<std::uint8_t>(i % 200), "Servidor numero " + std::to_string(i));
    ficha.huella = huella_de(static_cast<std::uint8_t>(i % 250));
    fichas.push_back(ficha);
  }
  std::vector<ServidorGuardado> guardados;
  for (std::size_t i = 0; i < 32; ++i) {
    guardados.push_back(guardado_con(static_cast<std::uint8_t>(i), "Guardado " + std::to_string(i), "198.51.100.7:7700"));
  }
  const auto empieza = std::chrono::steady_clock::now();
  auto buscables = preparar(fichas, {});
  marcar_publicas(buscables, fichas, guardados);
  Filtro filtro;
  filtro.texto = "numero 19";
  const auto filas = filtrar(fichas, buscables, filtro, PingsDeExplorar{});
  CHECK_FALSE(filas.empty());
  CHECK(std::chrono::steady_clock::now() - empieza < std::chrono::seconds(2));
}
