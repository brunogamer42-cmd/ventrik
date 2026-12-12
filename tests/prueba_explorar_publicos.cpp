#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "client/explorar_publicos.h"
#include "client/guardados.h"
#include "explorar_publicos_de_prueba.h"
#include <doctest/doctest.h>

using namespace ventrik;
using namespace ventrik::cliente;
using explorar_de_prueba::MedidoresFalsos;
using explorar_de_prueba::directorio_numero;
using explorar_de_prueba::quieto;

namespace {

std::vector<protocolo::RelayConocido> mirar(const Guardados& guardados, const std::optional<protocolo::RelayConocido>& oficial) {
  return directorios_para_mirar(guardados, oficial);
}

}

TEST_CASE("CerrarSinAbrirNoFalla") {
  MedidoresFalsos falsos;
  ExplorarPublicos explorar({}, falsos.medidores());
  explorar.cerrar();
  explorar.cerrar();
  CHECK_FALSE(explorar.novedades().has_value());
}

TEST_CASE("MedirVisiblesYBajarSinAbrirNoHacenNada") {
  MedidoresFalsos falsos;
  {
    ExplorarPublicos explorar({}, falsos.medidores());
    explorar.medir(directorio_de_prueba::publica_directa());
    explorar.visibles({explorar_de_prueba::ficha_por_relay_ip().relay.value()});
    explorar.bajar_de_nuevo();
    quieto(std::chrono::milliseconds(200));
    CHECK_FALSE(explorar.novedades().has_value());
  }
  CHECK(falsos.listas.load() == 0);
  CHECK(falsos.directos.load() == 0);
  CHECK(falsos.relays.load() == 0);
}

TEST_CASE("OficialPrimeroYLocal") {
  const auto oficial = directorio_numero(1);
  Guardados guardados;
  auto lista = mirar(guardados, oficial);
  REQUIRE(lista.size() == 1);
  CHECK(lista[0].huella == oficial.huella);
  CHECK(lista[0].camino.direccion == oficial.camino.direccion);
  poner_ajuste(guardados, Ajuste::directorio_oficial_local, 1);
  lista = mirar(guardados, oficial);
  REQUIRE(lista.size() == 1);
  CHECK(lista[0].huella == oficial.huella);
  CHECK(lista[0].camino.tipo == protocolo::TipoDeCamino::ipv4);
  CHECK(lista[0].camino.direccion == red::Direccion{0x7F000001u, red::kPuertoDirectorio});
  guardados.directorios = {directorio_numero(2)};
  lista = mirar(guardados, oficial);
  REQUIRE(lista.size() == 2);
  CHECK(lista[0].huella == oficial.huella);
  CHECK(lista[1].huella == directorio_numero(2).huella);
}

TEST_CASE("SinOficialSoloAgregados") {
  Guardados guardados;
  CHECK(mirar(guardados, std::nullopt).empty());
  guardados.directorios = {directorio_numero(2), directorio_numero(3)};
  const auto lista = mirar(guardados, std::nullopt);
  REQUIRE(lista.size() == 2);
  CHECK(lista[0].huella == directorio_numero(2).huella);
  CHECK(lista[1].huella == directorio_numero(3).huella);
}

TEST_CASE("OficialApagadoNoVa") {
  Guardados guardados;
  poner_ajuste(guardados, Ajuste::directorio_oficial, 0);
  guardados.directorios = {directorio_numero(2)};
  const auto lista = mirar(guardados, directorio_numero(1));
  REQUIRE(lista.size() == 1);
  CHECK(lista[0].huella == directorio_numero(2).huella);
  Guardados sin_nada;
  poner_ajuste(sin_nada, Ajuste::directorio_oficial, 0);
  CHECK(mirar(sin_nada, directorio_numero(1)).empty());
}

TEST_CASE("DirectoriosSinRepetir") {
  Guardados guardados;
  guardados.directorios = {directorio_numero(2), directorio_numero(2), directorio_numero(3)};
  auto lista = mirar(guardados, std::nullopt);
  REQUIRE(lista.size() == 2);
  CHECK(lista[0].huella == directorio_numero(2).huella);
  CHECK(lista[1].huella == directorio_numero(3).huella);
  lista = mirar(guardados, directorio_numero(2));
  REQUIRE(lista.size() == 2);
  CHECK(lista[0].huella == directorio_numero(2).huella);
  CHECK(lista[1].huella == directorio_numero(3).huella);
}

TEST_CASE("DirectorioSinNombreMuestraLaDireccion") {
  auto directorio = directorio_numero(1);
  CHECK(nombre_para_mostrar(directorio) == "Directorio 1");
  directorio.nombre.clear();
  CHECK(nombre_para_mostrar(directorio) == red::a_texto(directorio.camino.direccion));
  CHECK_FALSE(nombre_para_mostrar(directorio).empty());
}

TEST_CASE("CacheConFechaFuturaNoDesborda") {
  constexpr std::uint64_t kAhora = 1760000000000ull;
  constexpr std::uint64_t kCincoMinutos = 300000;
  CHECK(hay_que_bajar(0, kAhora));
  CHECK(hay_que_bajar(kAhora + 1, kAhora));
  CHECK(hay_que_bajar(kAhora + kCincoMinutos, kAhora));
  CHECK(hay_que_bajar(UINT64_MAX, kAhora));
  CHECK(hay_que_bajar(1, 0));
  CHECK(hay_que_bajar(kAhora - kCincoMinutos, kAhora));
  CHECK(hay_que_bajar(kAhora - kCincoMinutos - 1, kAhora));
  CHECK_FALSE(hay_que_bajar(kAhora - kCincoMinutos + 1, kAhora));
  CHECK_FALSE(hay_que_bajar(kAhora, kAhora));
}
