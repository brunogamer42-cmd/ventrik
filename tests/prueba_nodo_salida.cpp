#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

#include "caminos_de_prueba.h"
#include "lista_de_nodo_de_prueba.h"
#include "common/protocol/directorio_mensajes.h"
#include "common/protocol/marcos.h"
#include "server/nodo_del_servidor.h"
#include <doctest/doctest.h>

using namespace ventrik;
using namespace ventrik::protocolo;
using namespace ventrik::servidor;
using lista_de_nodo_de_prueba::al_rato;
using lista_de_nodo_de_prueba::kFecha;

namespace {

cifrado::Huella::Bytes huella(std::uint8_t cual) {
  cifrado::Huella::Bytes bytes{};
  bytes.fill(cual);
  return bytes;
}

red::Direccion ip(const char* texto) {
  return directorio_de_prueba::ip(texto);
}

RelayConocido puerta(std::uint8_t cual, const char* donde) {
  RelayConocido puerta;
  puerta.camino = caminos_de_prueba::camino_ip(donde);
  puerta.huella = huella(cual);
  return puerta;
}

LibretaDeNodos libreta_propia() {
  LibretaDeNodos libreta;
  libreta.propia = huella(1);
  return libreta;
}

std::vector<std::uint8_t> hola_de(std::uint64_t fecha) {
  NodoHola hola;
  hola.ahora = fecha;
  Escritor escritor;
  escribir(escritor, hola);
  REQUIRE(escritor.ok());
  return std::move(escritor).soltar();
}

std::optional<std::uint16_t> primer_tipo(const std::vector<std::uint8_t>& salida) {
  Ensamblador ensamblador(kMaximoCuerpoNodo);
  gsl::span<const std::uint8_t> datos(salida);
  const auto marco = ensamblador.siguiente(datos);
  if (!marco) {
    return std::nullopt;
  }
  return marco->tipo;
}

HolaDeNodo saludar(NodoDelServidor& nodo, std::uint32_t id, std::uint64_t fecha, Instante ahora,
                   std::vector<std::uint8_t>& salida) {
  salida.clear();
  const auto cuerpo = hola_de(fecha);
  const auto resultado = nodo.atender_hola(id, ip("198.51.100.30:40000"), cuerpo, true, fecha, ahora, salida);
  nodo.soltar(id);
  return resultado;
}

}

TEST_CASE("NodoSalidaNodoSeAnotaConLaDireccionQueContesto") {
  auto libreta = libreta_propia();
  al_terminar_salida(libreta, SalidaElegida{huella(2), ip("198.51.100.20:7700")}, true, kFecha);
  REQUIRE(libreta.activos.size() == 1);
  CHECK(libreta.activos[0].id == huella(2));
  CHECK(libreta.activos[0].direccion == ip("198.51.100.20:7700"));
  CHECK(libreta.activos[0].fallos == 0);
  al_terminar_salida(libreta, SalidaElegida{huella(3), ip("127.0.0.1:7700")}, true, kFecha);
  al_terminar_salida(libreta, SalidaElegida{huella(4), ip("192.168.1.20:7700")}, true, kFecha);
  CHECK(libreta.activos.size() == 1);
  CHECK(libreta.espera.empty());
}

TEST_CASE("NodoSalidaFalloAnotaFallo") {
  auto libreta = libreta_propia();
  al_terminar_salida(libreta, SalidaElegida{huella(2), ip("198.51.100.20:7700")}, true, kFecha);
  al_terminar_salida(libreta, SalidaElegida{huella(2), ip("198.51.100.20:7700")}, false, kFecha);
  REQUIRE(libreta.activos.size() == 1);
  CHECK(libreta.activos[0].fallos == 1);
  al_terminar_salida(libreta, SalidaElegida{huella(5), ip("198.51.100.21:7700")}, false, kFecha);
  CHECK(libreta.activos.size() == 1);
  CHECK(libreta.espera.empty());
}

TEST_CASE("NodoSalidaRuedaPrimeroPuertasFijas") {
  auto libreta = libreta_propia();
  al_terminar_salida(libreta, SalidaElegida{huella(9), ip("198.51.100.20:7700")}, true, kFecha);
  REQUIRE(libreta.activos.size() == 1);
  const std::vector<RelayConocido> puertas{puerta(2, "127.0.0.1:7001"), puerta(3, "127.0.0.1:7002")};
  std::size_t rueda = 0;
  std::vector<cifrado::Huella::Bytes> vistas;
  for (int i = 0; i < 4; ++i) {
    const auto salida = siguiente_de_la_rueda(puertas, libreta, rueda);
    REQUIRE(salida);
    vistas.push_back(salida->huella);
  }
  CHECK(vistas[0] == huella(2));
  CHECK(vistas[1] == huella(3));
  CHECK(vistas[2] == huella(9));
  CHECK(vistas[3] == huella(2));
  rueda = 0;
  const auto primera = siguiente_de_la_rueda(puertas, libreta, rueda);
  REQUIRE(primera);
  CHECK(primera->direccion == ip("127.0.0.1:7001"));
  std::size_t vacia = 0;
  CHECK_FALSE(siguiente_de_la_rueda({}, libreta_propia(), vacia));
}

TEST_CASE("NodoSalidaNuncaConsigoMismo") {
  const auto libreta = libreta_propia();
  std::size_t rueda = 0;
  CHECK_FALSE(siguiente_de_la_rueda({puerta(1, "127.0.0.1:7001")}, libreta, rueda));
  const std::vector<RelayConocido> puertas{puerta(1, "127.0.0.1:7001"), puerta(2, "127.0.0.1:7002")};
  for (int i = 0; i < 3; ++i) {
    const auto salida = siguiente_de_la_rueda(puertas, libreta, rueda);
    REQUIRE(salida);
    CHECK(salida->huella == huella(2));
  }
}

TEST_CASE("NodoSalidaPuertaConNombreSeSalta") {
  const auto libreta = libreta_propia();
  RelayConocido con_nombre = puerta(2, "127.0.0.1:7001");
  con_nombre.camino = caminos_de_prueba::camino_nombre("nodo.ventrik.example", 7700);
  std::size_t rueda = 0;
  CHECK_FALSE(siguiente_de_la_rueda({con_nombre}, libreta, rueda));
  const std::vector<RelayConocido> puertas{con_nombre, puerta(3, "127.0.0.1:7002")};
  for (int i = 0; i < 3; ++i) {
    const auto salida = siguiente_de_la_rueda(puertas, libreta, rueda);
    REQUIRE(salida);
    CHECK(salida->huella == huella(3));
  }
}

TEST_CASE("NodoSalidaTopesDeNodoNoMiranLaFecha") {
  NodoDelServidor nodo(huella(1), OpcionesDeNodo{});
  CHECK(nodo.entrantes() == 0);
  CHECK(nodo.libreta().propia == huella(1));
  const auto ahora = al_rato();
  std::vector<std::uint8_t> salida;
  CHECK(saludar(nodo, 1, kFecha, ahora, salida) != HolaDeNodo::negar);
  CHECK(saludar(nodo, 2, kFecha + 86400, ahora, salida) != HolaDeNodo::negar);
  CHECK(saludar(nodo, 3, kFecha + 30 * 86400, ahora, salida) == HolaDeNodo::negar);
  CHECK(primer_tipo(salida) == static_cast<std::uint16_t>(TipoMensaje::directorio_negado));
  CHECK(saludar(nodo, 4, kFecha - 30 * 86400, ahora + std::chrono::seconds(1), salida) == HolaDeNodo::negar);
  CHECK(saludar(nodo, 5, kFecha, ahora + std::chrono::seconds(600), salida) != HolaDeNodo::negar);
  CHECK(nodo.entrantes() == 0);
  salida.clear();
  const auto cuerpo = hola_de(kFecha);
  CHECK(nodo.atender_hola(6, ip("192.0.2.30:40000"), cuerpo, false, kFecha, ahora + std::chrono::seconds(900), salida) ==
        HolaDeNodo::negar);
  CHECK(primer_tipo(salida) == static_cast<std::uint16_t>(TipoMensaje::directorio_negado));
  salida.clear();
  const std::vector<std::uint8_t> corto(10, 0);
  CHECK(nodo.atender_hola(7, ip("192.0.2.31:40000"), corto, true, kFecha, ahora + std::chrono::seconds(900), salida) ==
        HolaDeNodo::falla);
}
