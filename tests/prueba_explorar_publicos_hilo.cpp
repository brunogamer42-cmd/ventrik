#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "client/explorar_publicos.h"
#include "client/horas.h"
#include "client/lista_guardada.h"
#include "explorar_publicos_de_prueba.h"
#include <doctest/doctest.h>

using namespace ventrik;
using namespace ventrik::cliente;
using explorar_de_prueba::CarpetaDeLista;
using explorar_de_prueba::MedidoresFalsos;
using explorar_de_prueba::Observador;
using explorar_de_prueba::SoltarAlSalir;
using explorar_de_prueba::directorio_numero;
using explorar_de_prueba::esperar;
using explorar_de_prueba::fichas_directas;
using explorar_de_prueba::ficha_por_relay_ip;
using explorar_de_prueba::lista_con;
using explorar_de_prueba::lista_nueva;
using explorar_de_prueba::quieto;
using std::chrono::milliseconds;
using std::chrono::seconds;

namespace {

constexpr std::uint64_t kDiezMinutos = 600000;

void guardar_cache(const CarpetaDeLista& carpeta, const protocolo::RelayConocido& directorio, std::uint64_t version,
                   std::uint64_t fecha_ms, std::size_t fichas) {
  ListaGuardada lista;
  lista.directorio = directorio.huella;
  lista.version = version;
  lista.fecha_ms = fecha_ms;
  lista.fichas = fichas_directas(fichas);
  REQUIRE(guardar_lista_guardada(carpeta.ruta, lista));
}

protocolo::RelayDeFicha relay_numero(std::uint8_t n) {
  protocolo::RelayDeFicha relay;
  relay.camino = directorio_de_prueba::camino_ip(("198.51.100." + std::to_string(n) + ":7703").c_str());
  relay.huella = directorio_de_prueba::huella_de(n);
  return relay;
}

}

TEST_CASE("DestruirConElHiloVivoNoRompe") {
  CarpetaDeLista carpeta;
  MedidoresFalsos falsos;
  falsos.retener_lista = true;
  const auto antes = std::chrono::steady_clock::now();
  {
    ExplorarPublicos explorar({}, falsos.medidores());
    explorar.abrir(carpeta.ruta, directorio_numero(1));
    REQUIRE(esperar([&] { return falsos.listas.load() == 1; }));
  }
  CHECK(std::chrono::steady_clock::now() - antes < seconds(3));
}

TEST_CASE("CerrarNoEsperaAlResolver") {
  CarpetaDeLista carpeta;
  MedidoresFalsos falsos;
  falsos.retener_directo = true;
  ExplorarPublicos explorar({}, falsos.medidores());
  SoltarAlSalir soltar(falsos);
  explorar.abrir(carpeta.ruta, directorio_numero(1));
  Observador observador(explorar);
  REQUIRE(observador.hasta([](const Observador& o) { return o.novedades > 0; }));
  explorar.medir(directorio_de_prueba::publica_directa());
  REQUIRE(esperar([&] { return falsos.directos.load() == 1; }));
  const auto antes = std::chrono::steady_clock::now();
  explorar.cerrar();
  CHECK(std::chrono::steady_clock::now() - antes < milliseconds(500));
  falsos.retener_directo = false;
}

TEST_CASE("NovedadesSinListaNuevaNoTraenFichas") {
  CarpetaDeLista carpeta;
  MedidoresFalsos falsos;
  falsos.lista = [](std::uint64_t) { return lista_nueva(1, fichas_directas(3)); };
  falsos.directo = [](const red::Direccion&) { return std::optional<std::uint16_t>(12); };
  ExplorarPublicos explorar({}, falsos.medidores());
  explorar.abrir(carpeta.ruta, directorio_numero(1));
  Observador observador(explorar);
  REQUIRE(observador.hasta([](const Observador& o) { return o.listas_recibidas == 1; }));
  CHECK(observador.fichas.size() == 3);
  explorar.medir(observador.fichas[1]);
  REQUIRE(observador.hasta([](const Observador& o) { return o.respondio.has_value(); }));
  CHECK(observador.listas_recibidas == 1);
  CHECK(observador.sin_fichas_en_novedad);
}

TEST_CASE("ExplorarSinElegirNoMandaPings") {
  CarpetaDeLista carpeta;
  MedidoresFalsos falsos;
  auto fichas = fichas_directas(1999);
  fichas.push_back(ficha_por_relay_ip());
  falsos.lista = [fichas](std::uint64_t) { return lista_nueva(1, fichas); };
  ExplorarPublicos explorar({}, falsos.medidores());
  explorar.abrir(carpeta.ruta, directorio_numero(1));
  Observador observador(explorar);
  REQUIRE(observador.hasta([](const Observador& o) { return o.listas_recibidas == 1; }));
  CHECK(observador.fichas.size() == 2000);
  explorar.visibles({});
  quieto();
  CHECK(falsos.directos.load() == 0);
  CHECK(falsos.relays.load() == 0);
}

TEST_CASE("ElegirMandaUnSoloPingDirecto") {
  CarpetaDeLista carpeta;
  MedidoresFalsos falsos;
  falsos.lista = [](std::uint64_t) { return lista_nueva(1, fichas_directas(3)); };
  falsos.directo = [](const red::Direccion&) { return std::optional<std::uint16_t>(25); };
  ExplorarPublicos explorar({}, falsos.medidores());
  explorar.abrir(carpeta.ruta, directorio_numero(1));
  Observador observador(explorar);
  REQUIRE(observador.hasta([](const Observador& o) { return o.listas_recibidas == 1; }));
  const auto elegida = observador.fichas[1];
  explorar.medir(elegida);
  REQUIRE(observador.hasta([](const Observador& o) { return o.respondio.has_value(); }));
  CHECK(falsos.directos.load() == 1);
  const auto destinos = falsos.destinos_directos();
  REQUIRE(destinos.size() == 1);
  CHECK(destinos[0] == *elegida.directo);
  CHECK(observador.ultimo.pings.directos.at(elegida.huella) == 25);
  quieto();
  CHECK(falsos.directos.load() == 1);
  CHECK(falsos.relays.load() == 0);
}

TEST_CASE("ElegirPorRelayNoVaAlServidor") {
  CarpetaDeLista carpeta;
  MedidoresFalsos falsos;
  const auto por_relay = ficha_por_relay_ip();
  falsos.lista = [por_relay](std::uint64_t) { return lista_nueva(1, {por_relay}); };
  falsos.relay = [](const protocolo::RelayDeFicha&) { return std::optional<std::uint16_t>(40); };
  ExplorarPublicos explorar({}, falsos.medidores());
  explorar.abrir(carpeta.ruta, directorio_numero(1));
  Observador observador(explorar);
  REQUIRE(observador.hasta([](const Observador& o) { return o.listas_recibidas == 1; }));
  explorar.medir(observador.fichas[0]);
  REQUIRE(observador.hasta([](const Observador& o) { return !o.ultimo.pings.relays.empty(); }));
  CHECK(falsos.directos.load() == 0);
  CHECK(falsos.relays.load() == 1);
  CHECK(observador.ultimo.pings.relays.begin()->second == 40);
  CHECK(observador.ultimo.numero_de_pings >= 1);
}

TEST_CASE("ElegidoQueRespondeAvisaRespondio") {
  CarpetaDeLista carpeta;
  MedidoresFalsos falsos;
  falsos.lista = [](std::uint64_t) { return lista_nueva(1, fichas_directas(3)); };
  falsos.directo = [](const red::Direccion& destino) {
    return destino.ipv4 == 0x08080000u ? std::optional<std::uint16_t>(18) : std::optional<std::uint16_t>();
  };
  ExplorarPublicos explorar({}, falsos.medidores());
  explorar.abrir(carpeta.ruta, directorio_numero(1));
  Observador observador(explorar);
  REQUIRE(observador.hasta([](const Observador& o) { return o.listas_recibidas == 1; }));
  explorar.medir(observador.fichas[0]);
  REQUIRE(observador.hasta([](const Observador& o) { return o.respondio.has_value(); }));
  CHECK(*observador.respondio == observador.fichas[0].huella);
  CHECK(observador.ultimo.numero_de_pings >= 1);
  const auto antes = observador.ultimo.numero_de_pings;
  observador.respondio.reset();
  explorar.medir(observador.fichas[1]);
  REQUIRE(esperar([&] { return falsos.directos.load() == 2; }));
  REQUIRE(observador.hasta([](const Observador& o) { return !o.ultimo.midiendo; }));
  quieto(milliseconds(200));
  observador.tomar();
  CHECK_FALSE(observador.respondio.has_value());
  CHECK(observador.ultimo.numero_de_pings == antes);
  CHECK(observador.ultimo.pings.directos.count(observador.fichas[1].huella) == 0);
}

TEST_CASE("RelaysVisiblesConTope") {
  CarpetaDeLista carpeta;
  MedidoresFalsos falsos;
  falsos.relay = [](const protocolo::RelayDeFicha&) { return std::optional<std::uint16_t>(20); };
  ExplorarPublicos explorar({}, falsos.medidores());
  explorar.abrir(carpeta.ruta, directorio_numero(1));
  Observador observador(explorar);
  REQUIRE(observador.hasta([](const Observador& o) { return o.novedades > 0; }));
  std::vector<protocolo::RelayDeFicha> relays;
  for (std::uint8_t n = 1; n <= 20; ++n) {
    relays.push_back(relay_numero(n));
  }
  explorar.visibles(relays);
  quieto(milliseconds(700));
  CHECK(falsos.relays.load() >= 1);
  CHECK(falsos.relays.load() <= 5);
  CHECK(falsos.directos.load() == 0);
  observador.tomar();
  CHECK(observador.ultimo.pings.relays.size() <= 5);
}

TEST_CASE("CacheSeCargaAlAbrir") {
  CarpetaDeLista carpeta;
  MedidoresFalsos falsos;
  const auto directorio = directorio_numero(1);
  const std::uint64_t fecha = ahora_ms() - kDiezMinutos;
  guardar_cache(carpeta, directorio, 5, fecha, 3);
  falsos.lista = [](std::uint64_t) { return lista_con(ResultadoDeLista::sin_directorio); };
  ExplorarPublicos explorar({}, falsos.medidores());
  explorar.abrir(carpeta.ruta, directorio);
  Observador observador(explorar);
  REQUIRE(observador.hasta([](const Observador& o) { return o.listas_recibidas >= 1; }));
  CHECK(observador.fichas.size() == 3);
  CHECK(observador.fichas[0].ficha.nombre == "Servidor 0");
  REQUIRE(esperar([&] { return falsos.listas.load() == 1; }));
  CHECK(falsos.versiones() == std::vector<std::uint64_t>{5});
}

TEST_CASE("CacheRecienteNoPide") {
  CarpetaDeLista carpeta;
  MedidoresFalsos falsos;
  const auto directorio = directorio_numero(1);
  const std::uint64_t fecha = ahora_ms() - 10000;
  guardar_cache(carpeta, directorio, 5, fecha, 3);
  ExplorarPublicos explorar({}, falsos.medidores());
  explorar.abrir(carpeta.ruta, directorio);
  Observador observador(explorar);
  REQUIRE(observador.hasta([](const Observador& o) { return o.listas_recibidas == 1; }));
  CHECK(observador.fichas.size() == 3);
  CHECK(observador.ultimo.fecha_ms == fecha);
  CHECK_FALSE(observador.ultimo.bajando);
  quieto();
  CHECK(falsos.listas.load() == 0);
}

TEST_CASE("ListaNuevaSeGuarda") {
  CarpetaDeLista carpeta;
  MedidoresFalsos falsos;
  const auto directorio = directorio_numero(1);
  falsos.lista = [](std::uint64_t) { return lista_nueva(7, fichas_directas(3)); };
  ExplorarPublicos explorar({}, falsos.medidores());
  explorar.abrir(carpeta.ruta, directorio);
  Observador observador(explorar);
  REQUIRE(observador.hasta([](const Observador& o) { return o.listas_recibidas == 1; }));
  CHECK(observador.fichas.size() == 3);
  CHECK(observador.ultimo.version == 7);
  CHECK(falsos.versiones() == std::vector<std::uint64_t>{0});
  std::optional<ListaGuardada> guardada;
  REQUIRE(esperar([&] {
    guardada = cargar_lista_guardada(carpeta.ruta, directorio.huella, protocolo::ReglasDeEnlace{});
    return guardada.has_value();
  }));
  CHECK(guardada->version == 7);
  CHECK(guardada->fichas.size() == 3);
  CHECK(guardada->directorio == directorio.huella);
  CHECK(guardada->fecha_ms >= ahora_ms() - 60000);
}

TEST_CASE("SinCambiosNoReescribe") {
  CarpetaDeLista carpeta;
  MedidoresFalsos falsos;
  const auto directorio = directorio_numero(1);
  const std::uint64_t vieja = ahora_ms() - kDiezMinutos;
  guardar_cache(carpeta, directorio, 4, vieja, 2);
  falsos.lista = [](std::uint64_t) { return lista_con(ResultadoDeLista::sin_cambios); };
  ExplorarPublicos explorar({}, falsos.medidores());
  explorar.abrir(carpeta.ruta, directorio);
  Observador observador(explorar);
  REQUIRE(observador.hasta([](const Observador& o) {
    return o.ultimo.ultimo == ResultadoDeLista::sin_cambios && !o.ultimo.bajando;
  }));
  CHECK(falsos.versiones() == std::vector<std::uint64_t>{4});
  CHECK(observador.ultimo.fecha_ms >= ahora_ms() - 60000);
  quieto(milliseconds(200));
  const auto en_disco = cargar_lista_guardada(carpeta.ruta, directorio.huella, protocolo::ReglasDeEnlace{});
  REQUIRE(en_disco.has_value());
  CHECK(en_disco->fecha_ms == vieja);
  CHECK(en_disco->version == 4);
}

TEST_CASE("SinCambiosRecienteNoPideAlReabrir") {
  CarpetaDeLista carpeta;
  MedidoresFalsos falsos;
  const auto directorio = directorio_numero(1);
  guardar_cache(carpeta, directorio, 4, ahora_ms() - kDiezMinutos, 2);
  falsos.lista = [](std::uint64_t) { return lista_con(ResultadoDeLista::sin_cambios); };
  ExplorarPublicos explorar({}, falsos.medidores());
  explorar.abrir(carpeta.ruta, directorio);
  Observador observador(explorar);
  REQUIRE(observador.hasta([](const Observador& o) {
    return o.ultimo.ultimo == ResultadoDeLista::sin_cambios && !o.ultimo.bajando;
  }));
  REQUIRE(falsos.listas.load() == 1);
  explorar.cerrar();
  explorar.abrir(carpeta.ruta, directorio);
  REQUIRE(observador.hasta([](const Observador& o) { return o.listas_recibidas >= 2; }));
  quieto();
  CHECK(falsos.listas.load() == 1);
}

TEST_CASE("NegadoRespetaLaEspera") {
  CarpetaDeLista carpeta;
  MedidoresFalsos falsos;
  falsos.lista = [](std::uint64_t) { return lista_con(ResultadoDeLista::negado, 1); };
  ExplorarPublicos explorar({}, falsos.medidores());
  explorar.abrir(carpeta.ruta, directorio_numero(1));
  Observador observador(explorar);
  REQUIRE(observador.hasta([](const Observador& o) {
    return o.ultimo.ultimo == ResultadoDeLista::negado && !o.ultimo.bajando;
  }));
  CHECK(observador.ultimo.segundos_de_espera == 1);
  explorar.bajar_de_nuevo();
  quieto(milliseconds(600));
  CHECK(falsos.listas.load() == 1);
}

TEST_CASE("NegadoSinCacheMuestraEspera") {
  CarpetaDeLista carpeta;
  MedidoresFalsos falsos;
  falsos.lista = [](std::uint64_t) { return lista_con(ResultadoDeLista::negado, 45); };
  ExplorarPublicos explorar({}, falsos.medidores());
  explorar.abrir(carpeta.ruta, directorio_numero(1));
  Observador observador(explorar);
  REQUIRE(observador.hasta([](const Observador& o) {
    return o.ultimo.ultimo == ResultadoDeLista::negado && !o.ultimo.bajando;
  }));
  CHECK(observador.ultimo.segundos_de_espera == 45);
  CHECK(observador.fichas.empty());
}

TEST_CASE("CortadaPorPlazoNoReintentaEnseguida") {
  CarpetaDeLista carpeta;
  MedidoresFalsos falsos;
  falsos.lista = [](std::uint64_t) { return lista_con(ResultadoDeLista::cortada); };
  ExplorarPublicos explorar({}, falsos.medidores());
  explorar.abrir(carpeta.ruta, directorio_numero(1));
  REQUIRE(esperar([&] { return falsos.listas.load() == 1; }));
  quieto(milliseconds(700));
  CHECK(falsos.listas.load() == 1);
}

TEST_CASE("AbrirCerrarAbrirBaja") {
  CarpetaDeLista carpeta;
  MedidoresFalsos falsos;
  ExplorarPublicos explorar({}, falsos.medidores());
  explorar.abrir(carpeta.ruta, directorio_numero(1));
  REQUIRE(esperar([&] { return falsos.listas.load() == 1; }));
  explorar.cerrar();
  explorar.abrir(carpeta.ruta, directorio_numero(1));
  REQUIRE(esperar([&] { return falsos.listas.load() == 2; }));
  explorar.abrir(carpeta.ruta, directorio_numero(2));
  REQUIRE(esperar([&] { return falsos.listas.load() == 3; }));
}

TEST_CASE("CerrarParaTodo") {
  CarpetaDeLista carpeta;
  MedidoresFalsos falsos;
  ExplorarPublicos explorar({}, falsos.medidores());
  explorar.abrir(carpeta.ruta, directorio_numero(1));
  REQUIRE(esperar([&] { return falsos.listas.load() == 1; }));
  explorar.cerrar();
  quieto(milliseconds(200));
  explorar.medir(directorio_de_prueba::publica_directa());
  explorar.visibles({relay_numero(1)});
  explorar.bajar_de_nuevo();
  quieto();
  CHECK(falsos.listas.load() == 1);
  CHECK(falsos.directos.load() == 0);
  CHECK(falsos.relays.load() == 0);
}

TEST_CASE("DespuesDeCerrarNoHayLlamadas") {
  CarpetaDeLista carpeta;
  MedidoresFalsos falsos;
  falsos.retener_lista = true;
  falsos.lista = [](std::uint64_t) { return lista_nueva(1, fichas_directas(3)); };
  ExplorarPublicos explorar({}, falsos.medidores());
  explorar.abrir(carpeta.ruta, directorio_numero(1));
  REQUIRE(esperar([&] { return falsos.listas.load() == 1; }));
  Observador observador(explorar);
  observador.tomar();
  explorar.cerrar();
  quieto();
  CHECK_FALSE(explorar.novedades().has_value());
  CHECK(falsos.listas.load() == 1);
  CHECK_FALSE(cargar_lista_guardada(carpeta.ruta, directorio_numero(1).huella, protocolo::ReglasDeEnlace{}).has_value());
}

TEST_CASE("LeerEstadoMientrasMideNoEspera") {
  CarpetaDeLista carpeta;
  MedidoresFalsos falsos;
  falsos.retener_directo = true;
  falsos.lista = [](std::uint64_t) { return lista_nueva(1, fichas_directas(3)); };
  ExplorarPublicos explorar({}, falsos.medidores());
  SoltarAlSalir soltar(falsos);
  explorar.abrir(carpeta.ruta, directorio_numero(1));
  Observador observador(explorar);
  REQUIRE(observador.hasta([](const Observador& o) { return o.listas_recibidas == 1; }));
  explorar.medir(observador.fichas[0]);
  REQUIRE(esperar([&] { return falsos.directos.load() == 1; }));
  const auto antes = std::chrono::steady_clock::now();
  observador.tomar();
  explorar.visibles({relay_numero(1)});
  explorar.medir(observador.fichas[1]);
  explorar.bajar_de_nuevo();
  CHECK(std::chrono::steady_clock::now() - antes < milliseconds(300));
  REQUIRE(observador.hasta([](const Observador& o) { return o.ultimo.midiendo; }));
  falsos.retener_directo = false;
  REQUIRE(observador.hasta([](const Observador& o) { return !o.ultimo.midiendo; }));
}

TEST_CASE("ResultadoDeAperturaViejaNoSePublica") {
  CarpetaDeLista carpeta;
  MedidoresFalsos falsos;
  std::atomic<int> llamada{0};
  falsos.retener_lista = true;
  falsos.lista = [&llamada](std::uint64_t) {
    return ++llamada == 1 ? lista_nueva(1, fichas_directas(3)) : lista_nueva(2, fichas_directas(5));
  };
  ExplorarPublicos explorar({}, falsos.medidores());
  explorar.abrir(carpeta.ruta, directorio_numero(1));
  REQUIRE(esperar([&] { return falsos.listas.load() == 1; }));
  explorar.abrir(carpeta.ruta, directorio_numero(2));
  falsos.retener_lista = false;
  Observador observador(explorar);
  REQUIRE(observador.hasta([](const Observador& o) { return o.listas_recibidas >= 1; }));
  CHECK(observador.fichas.size() == 5);
  quieto();
  observador.tomar();
  CHECK(observador.listas_recibidas == 1);
  CHECK(observador.fichas.size() == 5);
  CHECK_FALSE(cargar_lista_guardada(carpeta.ruta, directorio_numero(1).huella, protocolo::ReglasDeEnlace{}).has_value());
}
