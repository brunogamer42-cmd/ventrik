#include <chrono>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <map>
#include <utility>
#include <vector>

#include "lista_de_nodo_de_prueba.h"
#include "common/protocol/intercambio_nodo.h"
#include <doctest/doctest.h>

using namespace ventrik;
using namespace ventrik::protocolo;
using namespace lista_de_nodo_de_prueba;

namespace {
using Marcos = std::vector<MarcoDeNodo>;
using Cuenta = std::map<TipoMensaje, int>;

red::Direccion de_a() {
  return directorio_de_prueba::ip("198.51.100.7:7700");
}

red::Direccion de_b() {
  return directorio_de_prueba::ip("192.0.2.7:7700");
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

void comprobar(ListaDeNodo& lista) {
  comprobar_fichas(lista, [](const FichaFirmada&) { return true; }, al_rato());
}

void sembrar(ListaDeNodo& lista, std::size_t desde, std::size_t hasta) {
  for (std::size_t i = desde; i < hasta; ++i) {
    CHECK(admitir(lista, directa(i, en("203.0.113.", 1 + static_cast<int>(i)))) == Admision::nueva);
  }
  comprobar(lista);
}

template <typename T>
std::vector<std::uint8_t> cuerpo_de(const T& mensaje) {
  Escritor escritor;
  escribir(escritor, mensaje);
  REQUIRE(escritor.ok());
  return std::move(escritor).soltar();
}

template <typename T>
T leido(const MarcoDeNodo& marco) {
  Lector lector(gsl::span<const std::uint8_t>(marco.cuerpo.data(), marco.cuerpo.size()));
  T mensaje;
  leer(lector, mensaje);
  REQUIRE(lector.ok());
  return mensaje;
}

Marcos dar(IntercambioDeNodo& destino, TipoMensaje tipo, const std::vector<std::uint8_t>& cuerpo,
           std::chrono::seconds despues = std::chrono::seconds(0)) {
  return destino.recibir(tipo, gsl::span<const std::uint8_t>(cuerpo.data(), cuerpo.size()), kFecha, al_rato(despues));
}

Marcos dar_todos(IntercambioDeNodo& destino, const Marcos& marcos) {
  Marcos vuelta;
  for (const auto& marco : marcos) {
    for (auto& nuevo : dar(destino, marco.tipo, marco.cuerpo)) vuelta.push_back(std::move(nuevo));
  }
  return vuelta;
}

NodoHola hola_de(const Marcos& marcos) {
  REQUIRE(marcos.size() == 1);
  REQUIRE(marcos[0].tipo == TipoMensaje::nodo_hola);
  return leido<NodoHola>(marcos[0]);
}

Cuenta intercambiar(IntercambioDeNodo& llama, IntercambioDeNodo& atiende) {
  Cuenta cuenta;
  const auto hola = hola_de(llama.empezar_llamando(kFecha, al_rato()));
  ++cuenta[TipoMensaje::nodo_hola];
  std::deque<std::pair<bool, MarcoDeNodo>> cola;
  for (auto& marco : atiende.empezar_atendiendo(hola, kFecha, al_rato())) cola.emplace_back(false, std::move(marco));
  for (int vueltas = 0; !cola.empty() && vueltas < 100000; ++vueltas) {
    auto par = std::move(cola.front());
    cola.pop_front();
    ++cuenta[par.second.tipo];
    auto& destino = par.first ? atiende : llama;
    for (auto& marco : dar(destino, par.second.tipo, par.second.cuerpo)) cola.emplace_back(!par.first, std::move(marco));
  }
  CHECK(cola.empty());
  return cuenta;
}

int veces(const Cuenta& cuenta, TipoMensaje tipo) {
  const auto donde = cuenta.find(tipo);
  return donde == cuenta.end() ? 0 : donde->second;
}

void intercambiar_listas(ListaDeNodo& llama, ListaDeNodo& atiende) {
  IntercambioDeNodo de_llama(llama, de_b());
  IntercambioDeNodo de_atiende(atiende, de_a());
  intercambiar(de_llama, de_atiende);
  CHECK(de_llama.terminado());
  CHECK(de_atiende.terminado());
  comprobar(llama);
  comprobar(atiende);
}

Marcos hasta_el_pedido(IntercambioDeNodo& llama, IntercambioDeNodo& atiende) {
  const auto cajones = atiende.empezar_atendiendo(hola_de(llama.empezar_llamando(kFecha, al_rato())), kFecha, al_rato());
  const auto indices_del_que_llama = dar_todos(llama, cajones);
  const auto del_que_atiende = dar_todos(atiende, indices_del_que_llama);
  return dar_todos(llama, del_que_atiende);
}

NodoCajones cajones_con(std::uint64_t ahora, std::uint64_t mascara) {
  NodoCajones cajones;
  cajones.ahora = ahora;
  cajones.mascara = mascara;
  return cajones;
}
}

TEST_CASE("IntercambioNodoTresListasQuedanIguales") {
  auto a = lista_abierta();
  auto b = lista_abierta();
  auto c = lista_abierta();
  sembrar(a, 0, 4);
  sembrar(b, 4, 8);
  sembrar(c, 8, 12);
  intercambiar_listas(a, b);
  intercambiar_listas(b, c);
  intercambiar_listas(a, c);
  CHECK(a.fichas.size() == 12u);
  CHECK(b.fichas.size() == 12u);
  CHECK(c.fichas.size() == 12u);
  CHECK(resumenes(a, kFecha) == resumenes(b, kFecha));
  CHECK(resumenes(b, kFecha) == resumenes(c, kFecha));
}

TEST_CASE("IntercambioNodoSoloPasaLoQueCambio") {
  auto a = lista_abierta();
  auto b = lista_abierta();
  sembrar(a, 0, 7);
  sembrar(b, 0, 6);
  IntercambioDeNodo de_a_lado(a, de_b());
  IntercambioDeNodo de_b_lado(b, de_a());
  const auto cuenta = intercambiar(de_a_lado, de_b_lado);
  CHECK(de_a_lado.terminado());
  CHECK(de_b_lado.terminado());
  CHECK(veces(cuenta, TipoMensaje::nodo_cajones) == 1);
  CHECK(veces(cuenta, TipoMensaje::nodo_indice) == 2);
  CHECK(veces(cuenta, TipoMensaje::nodo_pedir_fichas) == 1);
  CHECK(veces(cuenta, TipoMensaje::nodo_fichas) == 1);
  CHECK(veces(cuenta, TipoMensaje::nodo_listo) == 2);
  CHECK(b.fichas.size() == 7u);
  comprobar(b);
  CHECK(resumenes(a, kFecha) == resumenes(b, kFecha));
  IntercambioDeNodo otra_a(a, de_b());
  IntercambioDeNodo otra_b(b, de_a());
  const auto iguales = intercambiar(otra_a, otra_b);
  CHECK(otra_a.terminado());
  CHECK(otra_b.terminado());
  CHECK(veces(iguales, TipoMensaje::nodo_indice) == 0);
  CHECK(veces(iguales, TipoMensaje::nodo_fichas) == 0);
}

TEST_CASE("IntercambioNodoVacioNoBorraAlOtro") {
  auto vacia = lista_abierta();
  auto llena = lista_abierta();
  sembrar(llena, 0, 5);
  intercambiar_listas(vacia, llena);
  CHECK(vacia.fichas.size() == 5u);
  CHECK(llena.fichas.size() == 5u);
  CHECK(resumenes(vacia, kFecha) == resumenes(llena, kFecha));
  auto otra_llena = lista_abierta();
  auto otra_vacia = lista_abierta();
  sembrar(otra_llena, 10, 13);
  intercambiar_listas(otra_llena, otra_vacia);
  CHECK(otra_llena.fichas.size() == 3u);
  CHECK(otra_vacia.fichas.size() == 3u);
}

TEST_CASE("IntercambioNodoRelojMuyDistintoCorta") {
  auto lista = lista_abierta();
  sembrar(lista, 0, 2);
  NodoHola adelantado;
  adelantado.ahora = kFecha + 7201;
  IntercambioDeNodo atiende(lista, de_a());
  CHECK(atiende.empezar_atendiendo(adelantado, kFecha, al_rato()).empty());
  CHECK(atiende.corte() == CorteDeNodo::reloj);
  CHECK(dar(atiende, TipoMensaje::nodo_indice, cuerpo_de(NodoIndice{})).empty());
  CHECK(atiende.corte() == CorteDeNodo::reloj);
  NodoHola atrasado;
  atrasado.ahora = kFecha - 7201;
  IntercambioDeNodo otro(lista, de_a());
  CHECK(otro.empezar_atendiendo(atrasado, kFecha, al_rato()).empty());
  CHECK(otro.corte() == CorteDeNodo::reloj);
}

TEST_CASE("IntercambioNodoRelojMuyDistintoEnLaRespuestaCorta") {
  auto lista = lista_abierta();
  IntercambioDeNodo lejos(lista, de_b());
  lejos.empezar_llamando(kFecha, al_rato());
  CHECK(dar(lejos, TipoMensaje::nodo_cajones, cuerpo_de(cajones_con(kFecha - 7201, 1))).empty());
  CHECK(lejos.corte() == CorteDeNodo::reloj);
  IntercambioDeNodo adelantado(lista, de_b());
  adelantado.empezar_llamando(kFecha, al_rato());
  CHECK(dar(adelantado, TipoMensaje::nodo_cajones, cuerpo_de(cajones_con(kFecha + 7201, 1))).empty());
  CHECK(adelantado.corte() == CorteDeNodo::reloj);
  IntercambioDeNodo cerca(lista, de_b());
  cerca.empezar_llamando(kFecha, al_rato());
  const auto indices = dar(cerca, TipoMensaje::nodo_cajones, cuerpo_de(cajones_con(kFecha + 7200, 1)));
  CHECK_FALSE(cerca.cortado());
  REQUIRE(indices.size() == 1);
  CHECK(indices[0].tipo == TipoMensaje::nodo_indice);
}

TEST_CASE("IntercambioNodoPedidoDeLoQueNoMandeCorta") {
  auto a = lista_abierta();
  auto b = lista_abierta();
  sembrar(b, 0, 2);
  IntercambioDeNodo llama(a, de_b());
  IntercambioDeNodo atiende(b, de_a());
  const auto pedido = hasta_el_pedido(llama, atiende);
  REQUIRE(pedido.size() == 1);
  REQUIRE(pedido[0].tipo == TipoMensaje::nodo_pedir_fichas);
  NodoPedirFichas ajeno;
  ajeno.huellas.push_back(clave(7).huella().bytes());
  CHECK(dar(atiende, TipoMensaje::nodo_pedir_fichas, cuerpo_de(ajeno)).empty());
  CHECK(atiende.corte() == CorteDeNodo::no_pedido);
  auto c = lista_abierta();
  auto d = lista_abierta();
  sembrar(d, 0, 2);
  IntercambioDeNodo otra_llama(c, de_b());
  IntercambioDeNodo otra_atiende(d, de_a());
  const auto otro_pedido = hasta_el_pedido(otra_llama, otra_atiende);
  REQUIRE(otro_pedido.size() == 1);
  const auto fichas = dar_todos(otra_atiende, otro_pedido);
  REQUIRE(fichas.size() == 1);
  CHECK(fichas[0].tipo == TipoMensaje::nodo_fichas);
  CHECK(dar(otra_atiende, otro_pedido[0].tipo, otro_pedido[0].cuerpo).empty());
  CHECK(otra_atiende.corte() == CorteDeNodo::no_pedido);
}

TEST_CASE("IntercambioNodoTopeDeBytesCorta") {
  auto a = lista_abierta();
  auto b = lista_abierta();
  sembrar(a, 0, 20);
  TopesDeIntercambio poco_mandado;
  poco_mandado.mandados = 1000;
  IntercambioDeNodo llama(a, de_b(), poco_mandado);
  IntercambioDeNodo atiende(b, de_a());
  intercambiar(llama, atiende);
  CHECK(llama.corte() == CorteDeNodo::bytes);
  CHECK(llama.bytes_mandados() <= 1000u);
  CHECK(b.fichas.empty());
  auto c = lista_abierta();
  auto d = lista_abierta();
  sembrar(c, 0, 20);
  TopesDeIntercambio poco_recibido;
  poco_recibido.recibidos = 300;
  IntercambioDeNodo otra_llama(c, de_b());
  IntercambioDeNodo otra_atiende(d, de_a(), poco_recibido);
  intercambiar(otra_llama, otra_atiende);
  CHECK(otra_atiende.corte() == CorteDeNodo::bytes);
  CHECK(otra_atiende.bytes_recibidos() <= 300u);
  CHECK(d.fichas.empty());
}

TEST_CASE("IntercambioNodoFichaNoPedidaCorta") {
  auto a = lista_abierta();
  auto b = lista_abierta();
  sembrar(b, 0, 2);
  IntercambioDeNodo llama(a, de_b());
  IntercambioDeNodo atiende(b, de_a());
  const auto pedido = hasta_el_pedido(llama, atiende);
  REQUIRE(pedido.size() == 1);
  const auto pedidas = leido<NodoPedirFichas>(pedido[0]);
  REQUIRE(!pedidas.huellas.empty());
  NodoFichas mezcla;
  mezcla.fichas.push_back(b.fichas.at(pedidas.huellas[0]).ficha);
  mezcla.fichas.push_back(directa(7, en("203.0.113.", 77)));
  CHECK(dar(llama, TipoMensaje::nodo_fichas, cuerpo_de(mezcla)).empty());
  CHECK(llama.corte() == CorteDeNodo::no_pedido);
  CHECK(a.fichas.empty());
  auto c = lista_abierta();
  IntercambioDeNodo sin_pedir(c, de_b());
  sin_pedir.empezar_llamando(kFecha, al_rato());
  CHECK(dar(sin_pedir, TipoMensaje::nodo_cajones, cuerpo_de(cajones_con(kFecha, 1))).size() == 1);
  NodoFichas sola;
  sola.fichas.push_back(directa(7, en("203.0.113.", 77)));
  CHECK(dar(sin_pedir, TipoMensaje::nodo_fichas, cuerpo_de(sola)).empty());
  CHECK(sin_pedir.corte() == CorteDeNodo::no_pedido);
  CHECK(c.fichas.empty());
}

TEST_CASE("IntercambioNodoQuietoDiezSegundosCorta") {
  auto lista = lista_abierta();
  IntercambioDeNodo quieto(lista, de_b());
  quieto.empezar_llamando(kFecha, al_rato());
  CHECK_FALSE(quieto.revisar_plazos(al_rato(std::chrono::seconds(9))));
  CHECK(quieto.revisar_plazos(al_rato(std::chrono::seconds(10))));
  CHECK(quieto.corte() == CorteDeNodo::quieto);
  const auto todos = cajones_con(kFecha, ~std::uint64_t{0});
  IntercambioDeNodo tarde(lista, de_b());
  tarde.empezar_llamando(kFecha, al_rato());
  CHECK(dar(tarde, TipoMensaje::nodo_cajones, cuerpo_de(todos), std::chrono::seconds(11)).empty());
  CHECK(tarde.corte() == CorteDeNodo::quieto);
  IntercambioDeNodo vivo(lista, de_b());
  vivo.empezar_llamando(kFecha, al_rato());
  CHECK(dar(vivo, TipoMensaje::nodo_cajones, cuerpo_de(todos), std::chrono::seconds(5)).size() == 64);
  for (int cajon = 0; cajon < 10; ++cajon) {
    NodoIndice indice;
    indice.cajon = static_cast<std::uint8_t>(cajon);
    CHECK(dar(vivo, TipoMensaje::nodo_indice, cuerpo_de(indice), std::chrono::seconds(10 + 5 * cajon)).empty());
    CHECK_FALSE(vivo.cortado());
  }
  NodoIndice ultimo;
  ultimo.cajon = 10;
  CHECK(dar(vivo, TipoMensaje::nodo_indice, cuerpo_de(ultimo), std::chrono::seconds(60)).empty());
  CHECK(vivo.corte() == CorteDeNodo::tiempo);
}
