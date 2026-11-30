#include <winsock2.h>
#include <windows.h>

#include <chrono>
#include <string>
#include <vector>

#include "libro_de_prueba.h"
#include "server/proteccion.h"

using namespace ventrik;
using namespace ventrik::directorio;
using namespace libro_de_prueba;

namespace {

using Estado = TrasComprobar::Estado;

const char* kOrigenA = "203.0.113.20:40000";
const char* kPublicaA = "203.0.113.20:7700";
const char* kOrigenB = "203.0.113.21:41000";

std::string publica_de(const std::string& origen, int n) {
  return origen.substr(0, origen.find(':')) + ":" + std::to_string(10000 + n);
}

Respuesta anotar_n(Libro& libro, int n, Instante ahora, const std::string& nombre = "Servidor",
                   const std::string& origen = kOrigenA) {
  const std::string publica = publica_de(origen, n);
  return anotar_directa(libro, n, origen.c_str(), publica.c_str(), ahora, nombre);
}

void listar(Libro& libro, int n, Instante ahora, const std::string& nombre = "Servidor",
            const std::string& origen = kOrigenA) {
  REQUIRE(anotado(anotar_n(libro, n, ahora, nombre, origen)) != nullptr);
  const auto tras = libro.comprobada(huella(n), true, ahora);
  REQUIRE(tras.estado == Estado::listada);
}

Respuesta anotar_de_la_casa(Libro& libro, int n, const char* origen, Instante ahora) {
  Eleccion eleccion = eleccion_directa("203.0.113.50:7700");
  eleccion.propia = true;
  eleccion.para_comprobar = caminos_de_prueba::camino_ip("192.168.1.10:7700");
  return libro.anotar(pedido_directo("Casa", 7700), huella(n), caminos_de_prueba::ip(origen), 12, eleccion, ahora);
}

OpcionesDirectorio con_cuarenta_fichas() {
  OpcionesDirectorio opciones = opciones_amplias();
  opciones.fichas = 40;
  return opciones;
}

bool tiene_nombre(const std::vector<NombreConocido>& nombres, const std::string& nombre) {
  for (const auto& conocido : nombres) {
    if (conocido.nombre == nombre) {
      return true;
    }
  }
  return false;
}

}

TEST_CASE("ComprobadaBienQuedaListada") {
  Banco banco;
  Libro& libro = banco.libro;
  REQUIRE(anotado(anotar_directa(libro, 1, kOrigenA, kPublicaA, en(0))) != nullptr);
  const auto lote = libro.por_comprobar(en(0), 10);
  REQUIRE(lote.size() == 1);
  CHECK(lote[0].huella == huella(1));
  CHECK(lote[0].camino.direccion == caminos_de_prueba::ip(kPublicaA));
  CHECK(lote[0].quien == servidor::clave_de_tope(caminos_de_prueba::ip(kOrigenA)));
  CHECK_FALSE(lote[0].por_relay);
  CHECK_FALSE(lote[0].ya_paso);
  REQUIRE(libro.buscar(huella(1)) != nullptr);
  CHECK(libro.buscar(huella(1))->comprobando);
  CHECK(libro.por_comprobar(en(0), 10).empty());

  const auto tras = libro.comprobada(huella(1), true, en(3));
  CHECK(tras.estado == Estado::listada);
  CHECK_FALSE(tras.ya_paso);
  CHECK_FALSE(tras.propia);
  CHECK_FALSE(tras.por_relay);
  CHECK(tras.origen == caminos_de_prueba::ip(kOrigenA));
  CHECK(libro.cuantas() == 1);
  CHECK(libro.listadas() == 1);
  CHECK(libro.llenado().fichas == 1);
  CHECK(libro.llenado().bytes > 0);
  CHECK(libro.llenado().pendientes == 0);
  CHECK(libro.llenado().bytes_pendientes == 0);
  const Anotada& anotada = *libro.buscar(huella(1));
  CHECK(anotada.listada);
  CHECK(anotada.ya_paso);
  CHECK_FALSE(anotada.comprobando);
  CHECK(anotada.fallas == 0);
  CHECK(anotada.ultima_comprobacion == en(3));
  CHECK(anotada.proxima_comprobacion == en(603));

  const auto otra = libro.comprobada(huella(1), true, en(603));
  CHECK(otra.estado == Estado::nada);
  CHECK(otra.ya_paso);
  CHECK(libro.listadas() == 1);
  CHECK(libro.llenado().fichas == 1);
  CHECK(libro.buscar(huella(1))->proxima_comprobacion == en(1203));

  const auto nombres = libro.soltar_nombres();
  REQUIRE(nombres.size() == 1);
  CHECK(nombres[0].nombre == "Servidor");
  CHECK(nombres[0].huella == huella(1));
  CHECK(libro.soltar_nombres().empty());
}

TEST_CASE("TresFallasSinListarSaleDelLibro") {
  Banco banco;
  Libro& libro = banco.libro;
  REQUIRE(anotado(anotar_directa(libro, 1, kOrigenA, kPublicaA, en(0))) != nullptr);
  REQUIRE(libro.por_comprobar(en(0), 10).size() == 1);

  const auto primera = libro.comprobada(huella(1), false, en(1));
  CHECK(primera.estado == Estado::fallo);
  CHECK_FALSE(primera.ya_paso);
  CHECK_FALSE(primera.propia);
  CHECK(primera.origen == caminos_de_prueba::ip(kOrigenA));
  CHECK(libro.buscar(huella(1))->fallas == 1);
  CHECK(libro.buscar(huella(1))->proxima_comprobacion == en(61));
  CHECK(libro.por_comprobar(en(60), 10).empty());
  REQUIRE(libro.por_comprobar(en(61), 10).size() == 1);

  const auto segunda = libro.comprobada(huella(1), false, en(62));
  CHECK(segunda.estado == Estado::fallo);
  CHECK(libro.buscar(huella(1))->fallas == 2);
  CHECK(libro.buscar(huella(1))->proxima_comprobacion == en(182));
  REQUIRE(libro.por_comprobar(en(182), 10).size() == 1);

  const auto tercera = libro.comprobada(huella(1), false, en(183));
  CHECK(tercera.estado == Estado::sacada);
  CHECK_FALSE(tercera.ya_paso);
  CHECK(libro.cuantas() == 0);
  CHECK(libro.buscar(huella(1)) == nullptr);
  CHECK(libro.llenado().pendientes == 0);
  CHECK(libro.llenado().bytes_pendientes == 0);
  CHECK(libro.por_comprobar(en(100000), 10).empty());
}

TEST_CASE("PendientePorRelayQueFallaSaleALaPrimera") {
  Banco banco;
  Libro& libro = banco.libro;
  const RelayDeFicha relay = relay_por_ip("203.0.113.5:7703");
  REQUIRE(anotado(anotar_por_relay(libro, 1, kOrigenA, relay, en(0))) != nullptr);
  const auto lote = libro.por_comprobar(en(0), 10);
  REQUIRE(lote.size() == 1);
  CHECK(lote[0].por_relay);
  CHECK_FALSE(lote[0].relay_propio);
  CHECK(lote[0].camino.direccion == relay.camino.direccion);
  const auto tras = libro.comprobada(huella(1), false, en(1));
  CHECK(tras.estado == Estado::sacada);
  CHECK(tras.por_relay);
  CHECK_FALSE(tras.ya_paso);
  CHECK(libro.cuantas() == 0);
  CHECK(libro.llenado().pendientes == 0);
}

TEST_CASE("IpConPendienteSacadaEsperaDiezMinutos") {
  Banco banco;
  Libro& libro = banco.libro;
  const RelayDeFicha relay = relay_por_ip("203.0.113.5:7703");
  REQUIRE(anotado(anotar_por_relay(libro, 1, kOrigenA, relay, en(0))) != nullptr);
  REQUIRE(libro.comprobada(huella(1), false, en(1)).estado == Estado::sacada);

  const auto pronto = anotar_por_relay(libro, 2, kOrigenA, relay, en(10));
  const auto* no = negado(pronto);
  REQUIRE(no != nullptr);
  CHECK(no->motivo == MotivoDirectorio::demasiado_rapido);
  CHECK(no->segundos_de_espera >= 580);
  CHECK(no->segundos_de_espera <= 600);
  CHECK(libro.cuantas() == 0);

  const auto despues = anotar_por_relay(libro, 2, kOrigenA, relay, en(602));
  CHECK(anotado(despues) != nullptr);
  CHECK(libro.cuantas() == 1);
}

TEST_CASE("FallasDeLaCasaNoCastigan") {
  Banco banco;
  Libro& libro = banco.libro;
  REQUIRE(anotado(anotar_de_la_casa(libro, 1, "192.168.1.10:40000", en(0))) != nullptr);
  CHECK(libro.comprobada(huella(1), false, en(1)).estado == Estado::fallo);
  CHECK(libro.comprobada(huella(1), false, en(62)).estado == Estado::fallo);
  const auto tercera = libro.comprobada(huella(1), false, en(183));
  CHECK(tercera.estado == Estado::sacada);
  CHECK(tercera.propia);
  CHECK(libro.cuantas() == 0);
  CHECK(anotado(anotar_de_la_casa(libro, 2, "192.168.1.10:40000", en(184))) != nullptr);
  CHECK(libro.cuantas() == 1);
}

TEST_CASE("ListadaQueFallaSaleDeLaLista") {
  Banco banco;
  Libro& libro = banco.libro;
  REQUIRE(anotado(anotar_directa(libro, 1, kOrigenA, kPublicaA, en(0))) != nullptr);
  REQUIRE(libro.por_comprobar(en(0), 10).size() == 1);
  REQUIRE(libro.comprobada(huella(1), true, en(1)).estado == Estado::listada);
  CHECK(libro.listadas() == 1);

  CHECK(libro.por_comprobar(en(600), 10).empty());
  const auto lote = libro.por_comprobar(en(601), 10);
  REQUIRE(lote.size() == 1);
  CHECK(lote[0].ya_paso);
  const auto tras = libro.comprobada(huella(1), false, en(602));
  CHECK(tras.estado == Estado::fallo);
  CHECK(tras.ya_paso);
  CHECK(libro.listadas() == 0);
  CHECK(libro.cuantas() == 1);
  CHECK(libro.llenado().fichas == 1);
  const Anotada& anotada = *libro.buscar(huella(1));
  CHECK_FALSE(anotada.listada);
  CHECK(anotada.ya_paso);
  CHECK(anotada.fallas == 1);
  CHECK(anotada.proxima_comprobacion == en(662));

  const auto vuelve = libro.comprobada(huella(1), true, en(700));
  CHECK(vuelve.estado == Estado::listada);
  CHECK(libro.listadas() == 1);
  CHECK(libro.buscar(huella(1))->fallas == 0);
}

TEST_CASE("EsperaCreceConLasFallas") {
  Banco banco;
  Libro& libro = banco.libro;
  listar(libro, 1, en(0));
  const long long esperas[] = {60, 120, 240, 480, 600, 600};
  long long ahora = 1000;
  for (const long long espera : esperas) {
    const auto tras = libro.comprobada(huella(1), false, en(ahora));
    CHECK(tras.estado == Estado::fallo);
    CHECK(libro.buscar(huella(1))->proxima_comprobacion == en(ahora + espera));
    ahora += espera;
  }
  CHECK(libro.cuantas() == 1);
  CHECK(libro.buscar(huella(1))->fallas == 6);
  const auto bien = libro.comprobada(huella(1), true, en(ahora));
  CHECK(bien.estado == Estado::listada);
  CHECK(libro.buscar(huella(1))->fallas == 0);
  libro.comprobada(huella(1), false, en(ahora + 1));
  CHECK(libro.buscar(huella(1))->proxima_comprobacion == en(ahora + 61));
}

TEST_CASE("NombreQueNoSaleEnTreintaSegundosFalla") {
  Banco banco;
  Libro& libro = banco.libro;
  REQUIRE(anotado(anotar_directa(libro, 1, kOrigenA, kPublicaA, en(0))) != nullptr);
  CHECK_FALSE(libro.esperar_nombre(huella(99), en(0)));
  REQUIRE(libro.por_comprobar(en(0), 10).size() == 1);
  CHECK(libro.esperar_nombre(huella(1), en(0)));
  CHECK(libro.buscar(huella(1))->buscando_nombre_desde == en(0));
  CHECK_FALSE(libro.buscar(huella(1))->comprobando);
  CHECK(libro.buscar(huella(1))->proxima_comprobacion == en(10));
  CHECK(libro.por_comprobar(en(9), 10).empty());
  REQUIRE(libro.por_comprobar(en(10), 10).size() == 1);
  CHECK(libro.esperar_nombre(huella(1), en(10)));
  CHECK(libro.buscar(huella(1))->proxima_comprobacion == en(20));
  REQUIRE(libro.por_comprobar(en(20), 10).size() == 1);
  CHECK(libro.esperar_nombre(huella(1), en(20)));
  REQUIRE(libro.por_comprobar(en(30), 10).size() == 1);
  CHECK_FALSE(libro.esperar_nombre(huella(1), en(30)));
  const auto tras = libro.comprobada(huella(1), false, en(30));
  CHECK(tras.estado == Estado::fallo);
  CHECK(libro.buscar(huella(1))->fallas == 1);
  CHECK(libro.buscar(huella(1))->buscando_nombre_desde == Instante{});
}

TEST_CASE("DificultadSubeConLlenado") {
  Banco banco(con_cuarenta_fichas());
  Libro& libro = banco.libro;
  for (int n = 1; n <= 35; ++n) {
    listar(libro, n, en(n));
  }
  CHECK(static_cast<int>(libro.dificultad(en(100))) == 0);
  listar(libro, 36, en(36));
  CHECK(static_cast<int>(libro.dificultad(en(100))) == 18);
  for (int n = 37; n <= 38; ++n) {
    listar(libro, n, en(n));
  }
  CHECK(static_cast<int>(libro.dificultad(en(100))) == 18);
  listar(libro, 39, en(39));
  CHECK(static_cast<int>(libro.dificultad(en(100))) == 20);
  CHECK(libro.llenado().fichas == 39);
  CHECK(libro.listadas() == 39);
}

TEST_CASE("DificultadNuncaPasaDeVeinte") {
  OpcionesDirectorio opciones = con_cuarenta_fichas();
  opciones.dificultad = 100;
  opciones.dificultad_alta = 200;
  opciones.sin_lista_al_arrancar = std::chrono::seconds(360);
  Banco banco(opciones);
  Libro& libro = banco.libro;
  for (int n = 1; n <= 36; ++n) {
    listar(libro, n, en(n));
  }
  CHECK(static_cast<int>(libro.dificultad(en(100))) == 0);
  CHECK(static_cast<int>(libro.dificultad(en(359))) == 0);
  CHECK(static_cast<int>(libro.dificultad(en(360))) == 20);
  for (int n = 37; n <= 39; ++n) {
    listar(libro, n, en(n));
  }
  CHECK(static_cast<int>(libro.dificultad(en(400))) == 20);
}

TEST_CASE("PendientesNoSubenLaDificultad") {
  Banco banco(con_cuarenta_fichas());
  Libro& libro = banco.libro;
  for (int n = 1; n <= 39; ++n) {
    REQUIRE(anotado(anotar_n(libro, n, en(n))) != nullptr);
  }
  CHECK(static_cast<int>(libro.dificultad(en(100))) == 0);
  CHECK(libro.llenado().pendientes == 39);
  CHECK(libro.llenado().fichas == 0);
  CHECK(libro.llenado().bytes == 0);
  CHECK(libro.cuantas() == 39);
  CHECK(libro.listadas() == 0);
}

TEST_CASE("AlPasarSinLugarSale") {
  OpcionesDirectorio opciones = opciones_amplias();
  opciones.fichas = 2;
  Banco banco(opciones);
  Libro& libro = banco.libro;
  for (int n = 1; n <= 3; ++n) {
    REQUIRE(anotado(anotar_n(libro, n, en(n))) != nullptr);
  }
  CHECK(libro.llenado().pendientes == 3);
  CHECK(libro.comprobada(huella(1), true, en(10)).estado == Estado::listada);
  CHECK(libro.comprobada(huella(2), true, en(11)).estado == Estado::listada);
  const auto tercera = libro.comprobada(huella(3), true, en(12));
  CHECK(tercera.estado == Estado::sacada);
  CHECK(libro.cuantas() == 2);
  CHECK(libro.buscar(huella(3)) == nullptr);
  CHECK(libro.listadas() == 2);
  CHECK(libro.llenado().fichas == 2);
  CHECK(libro.llenado().pendientes == 0);
  const auto llena = anotar_n(libro, 4, en(13));
  const auto* no = negado(llena);
  REQUIRE(no != nullptr);
  CHECK(no->motivo == MotivoDirectorio::lleno);
  CHECK(no->segundos_de_espera == 600);
}

TEST_CASE("NombreNuevoUnaVezPorDia") {
  Banco banco;
  Libro& libro = banco.libro;
  listar(libro, 1, en(0), "Uno");
  libro.comprobada(huella(1), true, en(1));
  auto nombres = libro.soltar_nombres();
  REQUIRE(nombres.size() == 1);
  CHECK(nombres[0].nombre == "Uno");

  libro.comprobada(huella(1), true, en(601));
  CHECK(libro.soltar_nombres().empty());

  libro.comprobada(huella(1), true, en(1 + 86400));
  nombres = libro.soltar_nombres();
  REQUIRE(nombres.size() == 1);
  CHECK(nombres[0].nombre == "Uno");

  const auto renovada = anotar_directa(libro, 1, kOrigenA, "203.0.113.20:10001", en(100000), "Dos");
  REQUIRE(anotado(renovada) != nullptr);
  libro.comprobada(huella(1), true, en(100001));
  CHECK(libro.soltar_nombres().empty());

  libro.comprobada(huella(1), true, en(1 + 86400 + 86400));
  nombres = libro.soltar_nombres();
  REQUIRE(nombres.size() == 1);
  CHECK(nombres[0].nombre == "Dos");
  CHECK(nombres[0].huella == huella(1));
}

TEST_CASE("OchoNombresNuevosPorIpPorDia") {
  Banco banco;
  Libro& libro = banco.libro;
  for (int n = 1; n <= 10; ++n) {
    listar(libro, n, en(n), "N" + std::to_string(n));
  }
  auto nombres = libro.soltar_nombres();
  CHECK(nombres.size() == 8);
  for (int n = 1; n <= 8; ++n) {
    CHECK(tiene_nombre(nombres, "N" + std::to_string(n)));
  }
  CHECK_FALSE(tiene_nombre(nombres, "N9"));
  CHECK_FALSE(tiene_nombre(nombres, "N10"));

  listar(libro, 11, en(20), "Otra", kOrigenB);
  nombres = libro.soltar_nombres();
  REQUIRE(nombres.size() == 1);
  CHECK(nombres[0].nombre == "Otra");

  libro.comprobada(huella(9), true, en(90000));
  nombres = libro.soltar_nombres();
  REQUIRE(nombres.size() == 1);
  CHECK(nombres[0].nombre == "N9");
  libro.comprobada(huella(10), true, en(90001));
  nombres = libro.soltar_nombres();
  REQUIRE(nombres.size() == 1);
  CHECK(nombres[0].nombre == "N10");
}

TEST_CASE("RelayListadaDesdeOtraIpSigueListada") {
  Banco banco;
  Libro& libro = banco.libro;
  const RelayDeFicha relay = relay_por_ip("203.0.113.5:7703");
  const char* otra_ip = "203.0.113.99:41000";
  REQUIRE(anotado(anotar_por_relay(libro, 1, kOrigenA, relay, en(0))) != nullptr);
  REQUIRE(libro.comprobada(huella(1), true, en(1)).estado == Estado::listada);

  const auto respuesta = anotar_por_relay(libro, 1, otra_ip, relay, en(30));
  const auto* ok = anotado(respuesta);
  REQUIRE(ok != nullptr);
  CHECK(ok->estado == EstadoDeAnotacion::listado);
  CHECK(ok->segundos_para_renovar == banco.opciones.renovar_listado);
  CHECK_FALSE(ok->ip_publica.has_value());
  CHECK(libro.cuantas() == 1);
  CHECK(libro.listadas() == 1);
  CHECK(libro.llenado().fichas == 1);
  CHECK(libro.llenado().pendientes == 0);
  CHECK_FALSE(libro.tiene_ip(caminos_de_prueba::ip(kOrigenA)));
  CHECK(libro.tiene_ip(caminos_de_prueba::ip(otra_ip)));
  const Anotada& anotada = *libro.buscar(huella(1));
  CHECK(anotada.listada);
  CHECK(anotada.ya_paso);
  CHECK(anotada.vence == en(390));
  CHECK(anotada.origen == caminos_de_prueba::ip(otra_ip));
}

TEST_CASE("PorComprobarRespetaElTope") {
  Banco banco;
  Libro& libro = banco.libro;
  for (int n = 1; n <= 3; ++n) {
    REQUIRE(anotado(anotar_n(libro, n, en(n))) != nullptr);
  }
  CHECK(libro.por_comprobar(en(0), 10).empty());
  CHECK(libro.por_comprobar(en(3), 2).size() == 2);
  CHECK(libro.por_comprobar(en(3), 2).size() == 1);
  CHECK(libro.por_comprobar(en(3), 2).empty());
}

TEST_CASE("EsperarMueveElPlazo") {
  Banco banco;
  Libro& libro = banco.libro;
  REQUIRE(anotado(anotar_directa(libro, 1, kOrigenA, kPublicaA, en(0))) != nullptr);
  REQUIRE(libro.por_comprobar(en(0), 10).size() == 1);
  libro.esperar(huella(1), en(50));
  CHECK_FALSE(libro.buscar(huella(1))->comprobando);
  CHECK(libro.buscar(huella(1))->proxima_comprobacion == en(50));
  CHECK(libro.por_comprobar(en(49), 10).empty());
  CHECK(libro.por_comprobar(en(50), 10).size() == 1);
  libro.esperar(huella(77), en(5));
  CHECK(libro.cuantas() == 1);
}
