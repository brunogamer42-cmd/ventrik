#include <chrono>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "lista_de_nodo_de_prueba.h"
#include "common/protocol/intercambio_nodo.h"
#include <doctest/doctest.h>

using namespace ventrik;
using namespace ventrik::protocolo;
using namespace lista_de_nodo_de_prueba;

namespace {
using Marcos = std::vector<MarcoDeNodo>;

red::Direccion quien() {
  return directorio_de_prueba::ip("198.51.100.7:7700");
}

ListaDeNodo lista_abierta() {
  ListaDeNodo lista;
  lista.topes.por_ip = 1000;
  lista.topes.por_red = 1000;
  lista.topes.pendientes_por_red = 1000;
  lista.topes.comprobaciones_por_red = 1000;
  lista.topes.comprobaciones_por_minuto = 1000;
  return lista;
}

void sembrar(ListaDeNodo& lista, std::size_t desde, std::size_t hasta) {
  for (std::size_t i = desde; i < hasta; ++i) {
    CHECK(admitir(lista, directa(i, en("203.0.113.", 1 + static_cast<int>(i)))) == Admision::nueva);
  }
  CHECK(comprobar_fichas(lista, [](const FichaFirmada&) { return true; }, al_rato()) == hasta - desde);
}

template <typename T>
T leido(const MarcoDeNodo& marco) {
  Lector lector(gsl::span<const std::uint8_t>(marco.cuerpo.data(), marco.cuerpo.size()));
  T mensaje;
  leer(lector, mensaje);
  REQUIRE(lector.ok());
  return mensaje;
}

NodoHola hola_de(const Marcos& marcos) {
  REQUIRE(marcos.size() == 1);
  REQUIRE(marcos[0].tipo == TipoMensaje::nodo_hola);
  return leido<NodoHola>(marcos[0]);
}

NodoHola hola_con_reloj(std::uint64_t ahora) {
  NodoHola hola;
  hola.ahora = ahora;
  return hola;
}
}

TEST_CASE("LadosDeNodoLlamarMandaHola") {
  auto lista = lista_abierta();
  sembrar(lista, 0, 3);
  IntercambioDeNodo yo(lista, quien());
  const auto marcos = yo.empezar_llamando(kFecha, al_rato());
  const auto hola = hola_de(marcos);
  CHECK(marcos[0].cuerpo.size() == 526u);
  CHECK(hola.protocolo_minimo == kProtocoloDeNodo);
  CHECK(hola.protocolo_maximo == kProtocoloDeNodo);
  CHECK(hola.ahora == kFecha);
  CHECK(hola.fichas == 3);
  CHECK(hola.resumenes == resumenes(lista, kFecha));
  CHECK(yo.bytes_mandados() == 526u);
  CHECK_FALSE(yo.cortado());
  CHECK_FALSE(yo.terminado());
}

TEST_CASE("LadosDeNodoIgualesTerminanEnElSaludo") {
  auto mia = lista_abierta();
  auto suya = lista_abierta();
  sembrar(mia, 0, 3);
  sembrar(suya, 0, 3);
  IntercambioDeNodo llama(suya, quien());
  IntercambioDeNodo atiende(mia, quien());
  const auto marcos = atiende.empezar_atendiendo(hola_de(llama.empezar_llamando(kFecha, al_rato())), kFecha, al_rato());
  REQUIRE(marcos.size() == 1);
  CHECK(marcos[0].tipo == TipoMensaje::nodo_cajones);
  CHECK(marcos[0].cuerpo.size() == 20u);
  const auto cajones = leido<NodoCajones>(marcos[0]);
  CHECK(cajones.protocolo == kProtocoloDeNodo);
  CHECK(cajones.ahora == kFecha);
  CHECK(cajones.fichas == 3);
  CHECK(cajones.mascara == 0u);
  CHECK(atiende.terminado());
  CHECK_FALSE(atiende.revisar_plazos(al_rato(std::chrono::hours(1))));
  CHECK(atiende.terminado());
}

TEST_CASE("LadosDeNodoDistintosMandanLaMascara") {
  auto mia = lista_abierta();
  auto suya = lista_abierta();
  sembrar(mia, 0, 2);
  sembrar(suya, 0, 3);
  IntercambioDeNodo llama(suya, quien());
  IntercambioDeNodo atiende(mia, quien());
  const auto marcos = atiende.empezar_atendiendo(hola_de(llama.empezar_llamando(kFecha, al_rato())), kFecha, al_rato());
  REQUIRE(marcos.size() == 1);
  const auto cajones = leido<NodoCajones>(marcos[0]);
  CHECK(cajones.mascara != 0u);
  CHECK(cajones.mascara == cajones_distintos(resumenes(mia, kFecha), resumenes(suya, kFecha)));
  CHECK(cajones.fichas == 2);
  CHECK(atiende.bytes_mandados() == 20u);
  CHECK_FALSE(atiende.terminado());
  CHECK_FALSE(atiende.cortado());
}

TEST_CASE("LadosDeNodoRelojLejosNoContesta") {
  auto lista = lista_abierta();
  IntercambioDeNodo adelantado(lista, quien());
  CHECK(adelantado.empezar_atendiendo(hola_con_reloj(kFecha + 7201), kFecha, al_rato()).empty());
  CHECK(adelantado.corte() == CorteDeNodo::reloj);
  CHECK(adelantado.bytes_mandados() == 0u);
  IntercambioDeNodo atrasado(lista, quien());
  CHECK(atrasado.empezar_atendiendo(hola_con_reloj(kFecha - 7201), kFecha, al_rato()).empty());
  CHECK(atrasado.corte() == CorteDeNodo::reloj);
  IntercambioDeNodo justo(lista, quien());
  CHECK(justo.empezar_atendiendo(hola_con_reloj(kFecha + 7200), kFecha, al_rato()).size() == 1);
  CHECK_FALSE(justo.cortado());
}

TEST_CASE("LadosDeNodoProtocoloAjenoNoContesta") {
  auto lista = lista_abierta();
  auto nuevo = hola_con_reloj(kFecha);
  nuevo.protocolo_minimo = 2;
  nuevo.protocolo_maximo = 3;
  IntercambioDeNodo uno(lista, quien());
  CHECK(uno.empezar_atendiendo(nuevo, kFecha, al_rato()).empty());
  CHECK(uno.corte() == CorteDeNodo::protocolo);
  auto viejo = hola_con_reloj(kFecha);
  viejo.protocolo_minimo = 0;
  viejo.protocolo_maximo = 0;
  IntercambioDeNodo otro(lista, quien());
  CHECK(otro.empezar_atendiendo(viejo, kFecha, al_rato()).empty());
  CHECK(otro.corte() == CorteDeNodo::protocolo);
}

TEST_CASE("LadosDeNodoEmpezarDosVecesCorta") {
  auto lista = lista_abierta();
  IntercambioDeNodo dos_veces(lista, quien());
  CHECK(dos_veces.empezar_llamando(kFecha, al_rato()).size() == 1);
  CHECK(dos_veces.empezar_llamando(kFecha, al_rato()).empty());
  CHECK(dos_veces.corte() == CorteDeNodo::fuera_de_orden);
  IntercambioDeNodo los_dos(lista, quien());
  CHECK(los_dos.empezar_llamando(kFecha, al_rato()).size() == 1);
  CHECK(los_dos.empezar_atendiendo(hola_con_reloj(kFecha), kFecha, al_rato()).empty());
  CHECK(los_dos.corte() == CorteDeNodo::fuera_de_orden);
}

TEST_CASE("LadosDeNodoPlazos") {
  auto lista = lista_abierta();
  IntercambioDeNodo sin_empezar(lista, quien());
  CHECK_FALSE(sin_empezar.revisar_plazos(al_rato(std::chrono::hours(1))));
  CHECK_FALSE(sin_empezar.cortado());
  IntercambioDeNodo quieto(lista, quien());
  quieto.empezar_llamando(kFecha, al_rato());
  CHECK_FALSE(quieto.revisar_plazos(al_rato(std::chrono::seconds(9))));
  CHECK(quieto.revisar_plazos(al_rato(std::chrono::seconds(10))));
  CHECK(quieto.corte() == CorteDeNodo::quieto);
  CHECK(quieto.revisar_plazos(al_rato(std::chrono::seconds(70))));
  CHECK(quieto.corte() == CorteDeNodo::quieto);
  TopesDeIntercambio corto;
  corto.total = std::chrono::seconds(5);
  IntercambioDeNodo largo(lista, quien(), corto);
  largo.empezar_llamando(kFecha, al_rato());
  CHECK_FALSE(largo.revisar_plazos(al_rato(std::chrono::seconds(4))));
  CHECK(largo.revisar_plazos(al_rato(std::chrono::seconds(5))));
  CHECK(largo.corte() == CorteDeNodo::tiempo);
}

TEST_CASE("LadosDeNodoTopeDeSubida") {
  auto lista = lista_abierta();
  TopesDeIntercambio justo;
  justo.mandados = 526;
  IntercambioDeNodo entra(lista, quien(), justo);
  CHECK(entra.empezar_llamando(kFecha, al_rato()).size() == 1);
  CHECK_FALSE(entra.cortado());
  TopesDeIntercambio poco;
  poco.mandados = 525;
  IntercambioDeNodo no_entra(lista, quien(), poco);
  CHECK(no_entra.empezar_llamando(kFecha, al_rato()).empty());
  CHECK(no_entra.corte() == CorteDeNodo::bytes);
  CHECK(no_entra.bytes_mandados() == 0u);
  TopesDeIntercambio menos;
  menos.mandados = 19;
  IntercambioDeNodo sin_cajones(lista, quien(), menos);
  CHECK(sin_cajones.empezar_atendiendo(hola_con_reloj(kFecha), kFecha, al_rato()).empty());
  CHECK(sin_cajones.corte() == CorteDeNodo::bytes);
}
