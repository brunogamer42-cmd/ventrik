#include <winsock2.h>
#include <windows.h>

#include <chrono>

#include "libro_de_prueba.h"

using namespace ventrik;
using namespace ventrik::directorio;
using namespace libro_de_prueba;

namespace {

const char* kOrigenA = "203.0.113.20:40000";
const char* kPublicaA = "203.0.113.20:7700";
const char* kOrigenB = "203.0.113.21:41000";
const char* kPublicaB = "203.0.113.21:7700";

const Anotada& ficha_de(const Libro& libro, int n) {
  const Anotada* anotada = libro.buscar(huella(n));
  REQUIRE(anotada != nullptr);
  return *anotada;
}

Respuesta anotar_de_la_casa(Libro& libro, int n, const char* origen, Instante ahora) {
  Eleccion eleccion = eleccion_directa("203.0.113.50:7700");
  eleccion.propia = true;
  eleccion.para_comprobar = caminos_de_prueba::camino_ip("192.168.1.10:7700");
  return libro.anotar(pedido_directo("Casa", 7700), huella(n), caminos_de_prueba::ip(origen), 12, eleccion, ahora);
}

}

TEST_CASE("PrimeraAnotacionQuedaPendiente") {
  Banco banco;
  const auto respuesta = anotar_directa(banco.libro, 1, kOrigenA, kPublicaA, en(10));
  const auto* ok = anotado(respuesta);
  REQUIRE(ok != nullptr);
  CHECK(ok->estado == EstadoDeAnotacion::pendiente);
  CHECK(ok->segundos_para_renovar == banco.opciones.renovar_pendiente);
  REQUIRE(ok->ip_publica.has_value());
  CHECK(*ok->ip_publica == caminos_de_prueba::ip(kPublicaA));
  CHECK(banco.libro.cuantas() == 1);
  CHECK(banco.libro.listadas() == 0);
  CHECK(banco.libro.llenado().pendientes == 1);
  CHECK(banco.libro.llenado().fichas == 0);
  CHECK(banco.libro.tiene_ip(caminos_de_prueba::ip(kOrigenA)));
  const Anotada& anotada = ficha_de(banco.libro, 1);
  CHECK_FALSE(anotada.ya_paso);
  CHECK_FALSE(anotada.listada);
  CHECK_FALSE(anotada.comprobando);
  CHECK(anotada.bytes > 0);
  CHECK(anotada.publica.huella == huella(1));
  CHECK(anotada.publica.version_de_protocolo == 12);
  CHECK(anotada.proxima_comprobacion == en(10));
  CHECK(anotada.vence == en(130));
  CHECK(anotada.origen == caminos_de_prueba::ip(kOrigenA));
}

TEST_CASE("DirectaDesdeOtraIpVuelveAPendiente") {
  Banco banco;
  anotar_directa(banco.libro, 1, kOrigenA, kPublicaA, en(0));
  const auto pedido = pedido_directo();
  CHECK_FALSE(banco.libro.es_renovacion(huella(1), caminos_de_prueba::ip(kOrigenB), pedido.ficha));
  const auto respuesta = anotar_directa(banco.libro, 1, kOrigenB, kPublicaB, en(30));
  const auto* ok = anotado(respuesta);
  REQUIRE(ok != nullptr);
  CHECK(ok->estado == EstadoDeAnotacion::pendiente);
  CHECK(banco.libro.cuantas() == 1);
  CHECK(banco.libro.llenado().pendientes == 1);
  CHECK_FALSE(banco.libro.tiene_ip(caminos_de_prueba::ip(kOrigenA)));
  CHECK(banco.libro.tiene_ip(caminos_de_prueba::ip(kOrigenB)));
  const Anotada& anotada = ficha_de(banco.libro, 1);
  CHECK(anotada.origen == caminos_de_prueba::ip(kOrigenB));
  CHECK(anotada.proxima_comprobacion == en(30));
  CHECK_FALSE(anotada.ya_paso);
}

TEST_CASE("RelayDesdeOtraIpEsRenovacion") {
  Banco banco;
  const RelayDeFicha relay = relay_por_ip("203.0.113.5:7703");
  const char* otra_ip = "203.0.113.99:41000";
  const auto primera = anotar_por_relay(banco.libro, 1, kOrigenA, relay, en(0));
  REQUIRE(anotado(primera) != nullptr);
  CHECK(banco.libro.tiene_ip(caminos_de_prueba::ip(kOrigenA)));
  CHECK(banco.libro.es_renovacion(huella(1), caminos_de_prueba::ip(otra_ip), pedido_por_relay(relay).ficha));
  const auto segunda = anotar_por_relay(banco.libro, 1, otra_ip, relay, en(30));
  const auto* ok = anotado(segunda);
  REQUIRE(ok != nullptr);
  CHECK(ok->estado == EstadoDeAnotacion::pendiente);
  CHECK_FALSE(ok->ip_publica.has_value());
  CHECK(banco.libro.cuantas() == 1);
  CHECK(banco.libro.llenado().pendientes == 1);
  CHECK_FALSE(banco.libro.tiene_ip(caminos_de_prueba::ip(kOrigenA)));
  CHECK(banco.libro.tiene_ip(caminos_de_prueba::ip(otra_ip)));
  const Anotada& anotada = ficha_de(banco.libro, 1);
  CHECK(anotada.origen == caminos_de_prueba::ip(otra_ip));
  CHECK(anotada.publica.relay.has_value());
  CHECK_FALSE(anotada.publica.directo.has_value());
  CHECK(anotada.proxima_comprobacion == en(0));
  CHECK(anotada.vence == en(150));
}

TEST_CASE("RenovacionPendienteSinPrueba") {
  Banco banco;
  anotar_directa(banco.libro, 1, kOrigenA, kPublicaA, en(0));
  CHECK(banco.libro.es_renovacion(huella(1), caminos_de_prueba::ip(kOrigenA), pedido_directo().ficha));
  const auto respuesta = anotar_directa(banco.libro, 1, kOrigenA, kPublicaA, en(40));
  const auto* ok = anotado(respuesta);
  REQUIRE(ok != nullptr);
  CHECK(ok->estado == EstadoDeAnotacion::pendiente);
  CHECK(ok->segundos_para_renovar == banco.opciones.renovar_pendiente);
  CHECK(banco.libro.cuantas() == 1);
  CHECK(banco.libro.llenado().pendientes == 1);
  const Anotada& anotada = ficha_de(banco.libro, 1);
  CHECK(anotada.vence == en(160));
  CHECK(anotada.proxima_comprobacion == en(0));
  CHECK_FALSE(anotada.ya_paso);
  CHECK(anotada.fallas == 0);
}

TEST_CASE("CambioDeCaminoVuelveAPendiente") {
  Banco banco;
  anotar_directa(banco.libro, 1, kOrigenA, kPublicaA, en(0));
  const auto otro_puerto = anotar_directa(banco.libro, 1, kOrigenA, "203.0.113.20:7701", en(40));
  REQUIRE(anotado(otro_puerto) != nullptr);
  CHECK(banco.libro.cuantas() == 1);
  CHECK(banco.libro.llenado().pendientes == 1);
  const Anotada& nueva = ficha_de(banco.libro, 1);
  REQUIRE(nueva.publica.directo.has_value());
  CHECK(nueva.publica.directo->puerto == 7701);
  CHECK(nueva.proxima_comprobacion == en(40));
  CHECK(nueva.vence == en(160));
  CHECK_FALSE(nueva.ya_paso);

  const RelayDeFicha relay_a = relay_por_ip("203.0.113.5:7703", 100);
  const RelayDeFicha relay_b = relay_por_ip("203.0.113.6:7703", 101);
  anotar_por_relay(banco.libro, 2, kOrigenB, relay_a, en(50));
  CHECK_FALSE(banco.libro.es_renovacion(huella(2), caminos_de_prueba::ip(kOrigenB), pedido_por_relay(relay_b).ficha));
  const auto cambiada = anotar_por_relay(banco.libro, 2, kOrigenB, relay_b, en(80));
  REQUIRE(anotado(cambiada) != nullptr);
  CHECK(banco.libro.cuantas() == 2);
  CHECK(ficha_de(banco.libro, 2).proxima_comprobacion == en(80));

  const auto de_directa_a_relay = anotar_por_relay(banco.libro, 1, kOrigenA, relay_a, en(90));
  REQUIRE(anotado(de_directa_a_relay) != nullptr);
  CHECK(banco.libro.cuantas() == 2);
  CHECK_FALSE(ficha_de(banco.libro, 1).publica.directo.has_value());
  CHECK(ficha_de(banco.libro, 1).proxima_comprobacion == en(90));
}

TEST_CASE("BajaSacaLaFicha") {
  Banco banco;
  anotar_directa(banco.libro, 1, kOrigenA, kPublicaA, en(0));
  REQUIRE(banco.libro.cuantas() == 1);
  CHECK(banco.libro.dar_de_baja(huella(1)));
  CHECK(banco.libro.cuantas() == 0);
  CHECK(banco.libro.llenado().pendientes == 0);
  CHECK(banco.libro.llenado().bytes_pendientes == 0);
  CHECK(banco.libro.buscar(huella(1)) == nullptr);
  CHECK_FALSE(banco.libro.tiene_ip(caminos_de_prueba::ip(kOrigenA)));
  CHECK_FALSE(banco.libro.dar_de_baja(huella(1)));
  const auto otra_vez = anotar_directa(banco.libro, 1, kOrigenA, kPublicaA, en(5));
  CHECK(anotado(otra_vez) != nullptr);
  CHECK(banco.libro.cuantas() == 1);
}

TEST_CASE("DosDeLaCasaConElMismoPuertoNoPasan") {
  Banco banco;
  const auto primera = anotar_de_la_casa(banco.libro, 1, "192.168.1.10:40000", en(0));
  const auto* ok = anotado(primera);
  REQUIRE(ok != nullptr);
  REQUIRE(ok->ip_publica.has_value());
  CHECK(*ok->ip_publica == caminos_de_prueba::ip("203.0.113.50:7700"));
  const auto segunda = anotar_de_la_casa(banco.libro, 2, "192.168.1.11:40000", en(5));
  const auto* no = negado(segunda);
  REQUIRE(no != nullptr);
  CHECK(no->motivo == MotivoDirectorio::no_permitido);
  CHECK(no->segundos_de_espera == 600);
  CHECK(banco.libro.cuantas() == 1);
  CHECK(banco.libro.buscar(huella(1)) != nullptr);
  CHECK(banco.libro.buscar(huella(2)) == nullptr);
}

TEST_CASE("MismaPcMismoPuertoReemplaza") {
  Banco banco;
  REQUIRE(anotado(anotar_de_la_casa(banco.libro, 1, "192.168.1.10:40000", en(0))) != nullptr);
  const auto segunda = anotar_de_la_casa(banco.libro, 2, "192.168.1.10:41000", en(5));
  const auto* ok = anotado(segunda);
  REQUIRE(ok != nullptr);
  CHECK(ok->estado == EstadoDeAnotacion::pendiente);
  CHECK(banco.libro.cuantas() == 2);
  CHECK(banco.libro.llenado().pendientes == 2);
  CHECK(banco.libro.buscar(huella(1)) != nullptr);
  CHECK(banco.libro.buscar(huella(2)) != nullptr);
  banco.libro.comprobada(huella(2), true, en(6));
  CHECK(banco.libro.buscar(huella(1)) == nullptr);
  CHECK(banco.libro.cuantas() == 1);
}

TEST_CASE("NegativaDeLaEleccionSeContesta") {
  Banco banco;
  Eleccion eleccion = eleccion_directa(kPublicaA);
  eleccion.negativa = Negativa{MotivoDirectorio::no_permitido, 600};
  const auto respuesta =
      banco.libro.anotar(pedido_directo(), huella(1), caminos_de_prueba::ip(kOrigenA), 12, eleccion, en(0));
  const auto* no = negado(respuesta);
  REQUIRE(no != nullptr);
  CHECK(no->pedido == protocolo::TipoMensaje::directorio_anotar);
  CHECK(no->motivo == MotivoDirectorio::no_permitido);
  CHECK(no->segundos_de_espera == 600);
  CHECK(banco.libro.cuantas() == 0);
}

TEST_CASE("EleccionConIpNoPublicaEsFichaInvalida") {
  Banco banco;
  Eleccion eleccion = eleccion_directa("127.0.0.1:7700");
  const auto respuesta =
      banco.libro.anotar(pedido_directo(), huella(1), caminos_de_prueba::ip(kOrigenA), 12, eleccion, en(0));
  const auto* no = negado(respuesta);
  REQUIRE(no != nullptr);
  CHECK(no->motivo == MotivoDirectorio::ficha_invalida);
  CHECK(banco.libro.cuantas() == 0);
  CHECK(banco.libro.llenado().pendientes == 0);
}

TEST_CASE("QuintaFichaDeUnaIpNoPasa") {
  Banco banco{OpcionesDirectorio{}};
  for (int n = 1; n <= 4; ++n) {
    const std::string publica = "203.0.113.20:" + std::to_string(7700 + n);
    CHECK(anotado(anotar_directa(banco.libro, n, kOrigenA, publica.c_str(), en(n))) != nullptr);
  }
  const auto quinta = anotar_directa(banco.libro, 5, kOrigenA, "203.0.113.20:7705", en(5));
  const auto* no = negado(quinta);
  REQUIRE(no != nullptr);
  CHECK(no->motivo == MotivoDirectorio::demasiados_desde_tu_red);
  CHECK(banco.libro.cuantas() == 4);
  CHECK(banco.libro.buscar(huella(5)) == nullptr);
}
