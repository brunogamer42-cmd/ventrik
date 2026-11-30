#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <utility>
#include <vector>

#include "caminos_de_prueba.h"
#include "common/cifrado/clave.h"
#include "common/protocol/directorio.h"
#include "common/protocol/directorio_mensajes.h"
#include "common/protocol/ping_publico.h"
#include "common/protocol/relay.h"
#include "directory/comprobaciones.h"
#include "relay/enchufes.h"
#include "relay/listos.h"
#include <doctest/doctest.h>

using namespace ventrik;
using namespace ventrik::directorio;
using caminos_de_prueba::huella_de;
using std::chrono::milliseconds;
using std::chrono::seconds;

namespace {
constexpr std::size_t kPorRelay = protocolo::kBytesSaludoBinario + protocolo::kBytesPedidoDeComprobacion;

struct Par {
  red::Socket escucha = red::escuchar(red::Direccion{0x7F000001, 0});
  red::Socket cliente;
  red::Direccion destino;
  std::vector<std::uint8_t> recibido;
  bool cerrado = false;
  bool respondio = false;

  Par() {
    REQUIRE(escucha.valido());
    const auto local = red::direccion_local(escucha);
    REQUIRE(local.has_value());
    destino = *local;
  }

  void atender() {
    if (!cliente.valido()) {
      bool fallo = false;
      if (auto aceptada = red::aceptar(escucha, fallo)) {
        cliente = std::move(aceptada->first);
      }
    }
    if (!cliente.valido() || cerrado) {
      return;
    }
    for (int vuelta = 0; vuelta < 8; ++vuelta) {
      relay::Listos listos;
      relay::vaciar(listos);
      relay::poner(listos, cliente, true, false);
      if (!relay::esperar(listos, milliseconds(1))) {
        return;
      }
      std::array<std::uint8_t, 256> bytes{};
      const auto leido = relay::recibir_tcp(cliente, bytes);
      if (leido.estado == relay::Lectura::datos) {
        recibido.insert(recibido.end(), bytes.begin(), bytes.begin() + static_cast<std::ptrdiff_t>(leido.largo));
      } else if (leido.estado == relay::Lectura::cerrado) {
        cerrado = true;
        return;
      }
    }
  }

  void responder(const std::vector<std::uint8_t>& datos) {
    relay::enviar_tcp(cliente, datos);
    respondio = true;
  }

  void cortar() {
    cliente = red::Socket();
    recibido.clear();
    cerrado = false;
    respondio = false;
  }
};

using Turno = std::function<void(Par&)>;

PorComprobar pedido_de(const cifrado::Clave& clave, const red::Direccion& destino, bool por_relay, bool ya_paso) {
  PorComprobar pedido;
  pedido.huella = clave.huella().bytes();
  pedido.clave = clave.publica();
  pedido.camino.tipo = protocolo::TipoDeCamino::ipv4;
  pedido.camino.direccion = destino;
  pedido.por_relay = por_relay;
  pedido.ya_paso = ya_paso;
  return pedido;
}

Turno firmar_con(const cifrado::Clave& clave, const Huella& del_directorio, std::size_t desplazamiento) {
  return [&clave, del_directorio, desplazamiento](Par& par) {
    if (par.respondio || par.recibido.size() < desplazamiento + protocolo::kBytesPedidoDeComprobacion) {
      return;
    }
    const auto pedido = protocolo::leer_pedido_de_comprobacion(
        gsl::span<const std::uint8_t>(par.recibido.data() + desplazamiento, protocolo::kBytesPedidoDeComprobacion));
    REQUIRE(pedido.has_value());
    const auto firma = clave.firmar(protocolo::lo_que_se_firma(protocolo::kEtiquetaComprobacion, del_directorio, pedido->desafio));
    REQUIRE(firma.has_value());
    par.responder(protocolo::armar_respuesta_de_comprobacion(*firma));
  };
}

Turno cortar_al_recibir(std::size_t cuantos) {
  return [cuantos](Par& par) {
    if (par.recibido.size() >= cuantos) {
      par.cortar();
    }
  };
}

Turno mandar_basura() {
  return [](Par& par) {
    if (!par.respondio && par.recibido.size() >= protocolo::kBytesPedidoDeComprobacion) {
      par.responder(std::vector<std::uint8_t>(80, 0));
    }
  };
}

Turno callar() {
  return [](Par&) {};
}

std::vector<Comprobada> girar(Comprobaciones& comprobaciones, Instante ahora) {
  relay::Listos listos;
  relay::vaciar(listos);
  comprobaciones.poner_en(listos);
  relay::esperar(listos, milliseconds(10));
  return comprobaciones.avanzar(listos, ahora);
}

std::vector<Comprobada> correr(Comprobaciones& comprobaciones, Par& par, const Turno& turno, Instante ahora, int vueltas = 100) {
  for (int vuelta = 0; vuelta < vueltas; ++vuelta) {
    par.atender();
    turno(par);
    auto salida = girar(comprobaciones, ahora);
    if (!salida.empty()) {
      return salida;
    }
  }
  return {};
}

OpcionesDirectorio sin_espera_entre_conexiones() {
  OpcionesDirectorio opciones;
  opciones.entre_conexiones_por_destino = seconds(0);
  return opciones;
}
}

TEST_CASE("ComprobacionDirectaFirmadaQuedaBien") {
  const auto clave = cifrado::Clave::crear_nueva();
  REQUIRE(clave.has_value());
  Par par;
  const OpcionesDirectorio opciones{};
  const Huella del_directorio = huella_de(1);
  Comprobaciones comprobaciones(del_directorio, opciones);
  const Instante inicio = Reloj::now();
  const auto pedido = pedido_de(*clave, par.destino, false, false);
  REQUIRE(comprobaciones.empezar(par.destino, pedido, inicio));
  CHECK(comprobaciones.cuantas() == 1);
  const auto salida = correr(comprobaciones, par, firmar_con(*clave, del_directorio, 0), inicio + seconds(1));
  REQUIRE(salida.size() == 1);
  CHECK(salida[0].huella == pedido.huella);
  CHECK(salida[0].bien);
  CHECK(par.recibido.size() == protocolo::kBytesPedidoDeComprobacion);
  CHECK(comprobaciones.cuantas() == 0);
  CHECK_FALSE(comprobaciones.proximo_plazo().has_value());
}

TEST_CASE("ComprobacionConFirmaAjenaFalla") {
  const auto clave = cifrado::Clave::crear_nueva();
  const auto otra = cifrado::Clave::crear_nueva();
  REQUIRE(clave.has_value());
  REQUIRE(otra.has_value());
  Par par;
  const OpcionesDirectorio opciones{};
  const Huella del_directorio = huella_de(1);
  Comprobaciones comprobaciones(del_directorio, opciones);
  const Instante inicio = Reloj::now();
  const auto pedido = pedido_de(*clave, par.destino, false, false);
  REQUIRE(comprobaciones.empezar(par.destino, pedido, inicio));
  const auto salida = correr(comprobaciones, par, firmar_con(*otra, del_directorio, 0), inicio + seconds(1));
  REQUIRE(salida.size() == 1);
  CHECK(salida[0].huella == pedido.huella);
  CHECK_FALSE(salida[0].bien);
  CHECK(comprobaciones.cuantas() == 0);
}

TEST_CASE("ComprobacionPorRelayMandaPuenteYPedido") {
  const auto clave = cifrado::Clave::crear_nueva();
  REQUIRE(clave.has_value());
  Par par;
  const OpcionesDirectorio opciones{};
  const Huella del_directorio = huella_de(1);
  Comprobaciones comprobaciones(del_directorio, opciones);
  const Instante inicio = Reloj::now();
  const auto pedido = pedido_de(*clave, par.destino, true, false);
  REQUIRE(comprobaciones.empezar(par.destino, pedido, inicio));
  const auto salida =
      correr(comprobaciones, par, firmar_con(*clave, del_directorio, protocolo::kBytesSaludoBinario), inicio + seconds(1));
  REQUIRE(salida.size() == 1);
  CHECK(salida[0].bien);
  REQUIRE(par.recibido.size() == protocolo::kBytesSaludoBinario + protocolo::kBytesPedidoDeComprobacion);
  const auto saludo = protocolo::leer_saludo(gsl::span<const std::uint8_t>(par.recibido.data(), protocolo::kBytesSaludoBinario));
  REQUIRE(saludo.has_value());
  CHECK(saludo->clase == protocolo::ClaseDeSaludo::puente);
  CHECK(std::equal(pedido.huella.begin(), pedido.huella.end(), saludo->valor.begin()));
  const auto del_pedido = protocolo::leer_pedido_de_comprobacion(gsl::span<const std::uint8_t>(
      par.recibido.data() + protocolo::kBytesSaludoBinario, protocolo::kBytesPedidoDeComprobacion));
  REQUIRE(del_pedido.has_value());
  CHECK(del_pedido->huella == del_directorio);
}

TEST_CASE("CorteDelRelaySeCuenta") {
  const auto clave = cifrado::Clave::crear_nueva();
  REQUIRE(clave.has_value());
  Par par;
  const OpcionesDirectorio opciones = sin_espera_entre_conexiones();
  Comprobaciones comprobaciones(huella_de(1), opciones);
  const Instante inicio = Reloj::now();
  const auto falsa = pedido_de(*clave, par.destino, true, false);
  REQUIRE(comprobaciones.empezar(par.destino, falsa, inicio));
  const Instante corte = inicio + seconds(1);
  const auto salida = correr(comprobaciones, par, cortar_al_recibir(kPorRelay), corte);
  REQUIRE(salida.size() == 1);
  CHECK_FALSE(salida[0].bien);
  const auto otra_falsa = pedido_de(*clave, par.destino, true, false);
  const auto espera = comprobaciones.espera_para(par.destino, otra_falsa, corte);
  REQUIRE(espera.has_value());
  CHECK(*espera == corte + seconds(60));
  CHECK_FALSE(comprobaciones.espera_para(par.destino, otra_falsa, corte + seconds(61)).has_value());
}

TEST_CASE("PlazoDeDiezSegundos") {
  const auto clave = cifrado::Clave::crear_nueva();
  REQUIRE(clave.has_value());
  Par par;
  const OpcionesDirectorio opciones{};
  Comprobaciones comprobaciones(huella_de(1), opciones);
  const Instante inicio = Reloj::now();
  const auto pedido = pedido_de(*clave, par.destino, false, false);
  REQUIRE(comprobaciones.empezar(par.destino, pedido, inicio));
  CHECK(comprobaciones.proximo_plazo() == std::optional<Instante>(inicio + seconds(10)));
  CHECK(correr(comprobaciones, par, callar(), inicio + seconds(9), 30).empty());
  CHECK(comprobaciones.cuantas() == 1);
  const auto salida = correr(comprobaciones, par, callar(), inicio + seconds(10), 30);
  REQUIRE(salida.size() == 1);
  CHECK(salida[0].huella == pedido.huella);
  CHECK_FALSE(salida[0].bien);
  CHECK(comprobaciones.cuantas() == 0);
  CHECK_FALSE(comprobaciones.proximo_plazo().has_value());
}

TEST_CASE("RespuestaDeMasDe75Corta") {
  const auto clave = cifrado::Clave::crear_nueva();
  REQUIRE(clave.has_value());
  Par par;
  const OpcionesDirectorio opciones{};
  Comprobaciones comprobaciones(huella_de(1), opciones);
  const Instante inicio = Reloj::now();
  const auto pedido = pedido_de(*clave, par.destino, false, false);
  REQUIRE(comprobaciones.empezar(par.destino, pedido, inicio));
  const auto salida = correr(comprobaciones, par, mandar_basura(), inicio + seconds(1));
  REQUIRE(salida.size() == 1);
  CHECK_FALSE(salida[0].bien);
  CHECK(comprobaciones.cuantas() == 0);
}

TEST_CASE("TopeDeCortesPorRelay") {
  const auto clave = cifrado::Clave::crear_nueva();
  REQUIRE(clave.has_value());
  Par par;
  OpcionesDirectorio opciones = sin_espera_entre_conexiones();
  opciones.cortes_por_clase_por_minuto = 2;
  Comprobaciones comprobaciones(huella_de(1), opciones);
  const Instante inicio = Reloj::now();
  const auto pedido = pedido_de(*clave, par.destino, true, false);
  const Instante primer_corte = inicio + seconds(1);
  const Instante segundo_corte = inicio + seconds(2);
  REQUIRE(comprobaciones.empezar(par.destino, pedido, inicio));
  REQUIRE(correr(comprobaciones, par, cortar_al_recibir(kPorRelay), primer_corte).size() == 1);
  CHECK_FALSE(comprobaciones.espera_para(par.destino, pedido, primer_corte).has_value());
  REQUIRE(comprobaciones.empezar(par.destino, pedido, primer_corte));
  REQUIRE(correr(comprobaciones, par, cortar_al_recibir(kPorRelay), segundo_corte).size() == 1);
  const auto espera = comprobaciones.espera_para(par.destino, pedido, segundo_corte);
  REQUIRE(espera.has_value());
  CHECK(*espera == primer_corte + seconds(60));
  CHECK_FALSE(comprobaciones.espera_para(par.destino, pedido, primer_corte + seconds(61)).has_value());
}

TEST_CASE("CortesDeFalsasNoFrenanALasListadas") {
  const auto clave = cifrado::Clave::crear_nueva();
  REQUIRE(clave.has_value());
  Par par;
  const OpcionesDirectorio opciones = sin_espera_entre_conexiones();
  Comprobaciones comprobaciones(huella_de(1), opciones);
  const Instante inicio = Reloj::now();
  const auto falsa = pedido_de(*clave, par.destino, true, false);
  const auto listada = pedido_de(*clave, par.destino, true, true);
  REQUIRE(comprobaciones.empezar(par.destino, falsa, inicio));
  const Instante corte = inicio + seconds(1);
  REQUIRE(correr(comprobaciones, par, cortar_al_recibir(kPorRelay), corte).size() == 1);
  CHECK(comprobaciones.espera_para(par.destino, falsa, corte).has_value());
  CHECK_FALSE(comprobaciones.espera_para(par.destino, listada, corte).has_value());
}

TEST_CASE("RelayPropioUnCortePorMinuto") {
  const auto clave = cifrado::Clave::crear_nueva();
  REQUIRE(clave.has_value());
  Par par;
  const OpcionesDirectorio opciones = sin_espera_entre_conexiones();
  CHECK(opciones.cortes_por_clase_por_minuto == 1);
  Comprobaciones comprobaciones(huella_de(1), opciones);
  const Instante inicio = Reloj::now();
  auto propio = pedido_de(*clave, par.destino, true, false);
  propio.relay_propio = true;
  REQUIRE(comprobaciones.empezar(par.destino, propio, inicio));
  const Instante corte = inicio + seconds(1);
  REQUIRE(correr(comprobaciones, par, cortar_al_recibir(kPorRelay), corte).size() == 1);
  const auto espera = comprobaciones.espera_para(par.destino, propio, corte + seconds(30));
  REQUIRE(espera.has_value());
  CHECK(*espera == corte + seconds(60));
}

TEST_CASE("ComprobacionEsperandoRespuestaNoPideEscribir") {
  const auto clave = cifrado::Clave::crear_nueva();
  REQUIRE(clave.has_value());
  Par par;
  const OpcionesDirectorio opciones{};
  Comprobaciones comprobaciones(huella_de(1), opciones);
  const Instante inicio = Reloj::now();
  REQUIRE(comprobaciones.empezar(par.destino, pedido_de(*clave, par.destino, false, false), inicio));
  for (int vuelta = 0; vuelta < 100 && par.recibido.size() < protocolo::kBytesPedidoDeComprobacion; ++vuelta) {
    par.atender();
    girar(comprobaciones, inicio + seconds(1));
  }
  REQUIRE(par.recibido.size() == protocolo::kBytesPedidoDeComprobacion);
  relay::Listos listos;
  relay::vaciar(listos);
  comprobaciones.poner_en(listos);
  CHECK(listos.lectura.fd_count == 1);
  CHECK(listos.escritura.fd_count == 0);
  CHECK(comprobaciones.cuantas() == 1);
}
