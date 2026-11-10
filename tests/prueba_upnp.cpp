#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

#include <gsl/gsl>

#include "common/protocol/hostear.h"
#include "client/mis_servidores.h"
#include "common/red/red.h"
#include "server/upnp.h"
#include "antivirus_falso.h"
#include "modem_de_prueba.h"
#include <doctest/doctest.h>

namespace {

using Bytes = std::vector<std::uint8_t>;

}

TEST_CASE("Los tipos de UPnP y de probar el puerto existen con sus topes") {
  using namespace ventrik::protocolo;
  CHECK(static_cast<int>(AccionUpnp::poner) == 1);
  CHECK(static_cast<int>(AccionUpnp::quitar) == 2);
  CHECK(kMaximoReenviosUpnp == 64);
  CHECK(kMaximoPuestosUpnp == 2);
  CHECK(kMaximoBytesIpUpnp == 64);
  CHECK(kMaximoBytesUrlUpnp == 512);
  CHECK(kMaximoRelaysAProbar == 8);
  CHECK(kSegundosUpnp == 3600);
  CHECK(kMaximoSegundosUpnp == 604800);
  CHECK(kSegundosProbarPuerto == 120);
  const PedidoUpnp pedido;
  CHECK(pedido.accion == AccionUpnp::poner);
  CHECK(pedido.puerto == 0);
  CHECK(pedido.segundos == kSegundosUpnp);
  CHECK(pedido.ip_interna.empty());
  CHECK(pedido.viejos.empty());
  CHECK(pedido.descripcion_url.empty());
  const RespuestaUpnp respuesta;
  CHECK(respuesta.estado == EstadoUpnp::fallo);
  CHECK_FALSE(respuesta.ip_externa.has_value());
  CHECK(respuesta.puestos.empty());
  CHECK(respuesta.quitados.empty());
  const PedidoProbarPuerto probar;
  CHECK(probar.puerto == 0);
  CHECK_FALSE(probar.upnp);
  CHECK(probar.numero.size() == kBytesNumeroDePrueba);
  CHECK(probar.relays.empty());
  const ReenvioDeUpnp reenvio;
  CHECK(reenvio.puerto == 0);
  CHECK_FALSE(reenvio.udp);
  const PuestoDeUpnp puesto;
  CHECK(puesto.segundos == 0);
}

TEST_CASE("Los pedidos y las respuestas de UPnP van y vuelven y se rechazan rotos") {
  using namespace ventrik::protocolo;
  PedidoUpnp pedido;
  pedido.puerto = 40123;
  pedido.ip_interna = "192.168.1.20";
  pedido.viejos = {ReenvioDeUpnp{40000, false, "192.168.1.20"}, ReenvioDeUpnp{40000, true, "192.168.1.21"}};
  pedido.descripcion_url = "http://127.0.0.1:5000/descripcion.xml";
  const Bytes datos = armar_pedido_upnp(pedido);
  REQUIRE_FALSE(datos.empty());
  const auto leido = leer_pedido_upnp(datos);
  REQUIRE(leido.has_value());
  CHECK(leido->accion == AccionUpnp::poner);
  CHECK(leido->puerto == 40123);
  CHECK(leido->segundos == kSegundosUpnp);
  CHECK(leido->ip_interna == "192.168.1.20");
  REQUIRE(leido->viejos.size() == 2);
  CHECK(leido->viejos[0].puerto == 40000);
  CHECK_FALSE(leido->viejos[0].udp);
  CHECK(leido->viejos[1].udp);
  CHECK(leido->viejos[1].ip_interna == "192.168.1.21");
  CHECK(leido->descripcion_url == pedido.descripcion_url);
  for (std::size_t largo = 0; largo < datos.size(); ++largo) {
    CHECK_FALSE(leer_pedido_upnp(gsl::make_span(datos.data(), largo)).has_value());
  }
  const auto cambiado = [](Bytes copia, std::size_t lugar, std::uint8_t valor) {
    copia.at(lugar) = valor;
    return copia;
  };
  Bytes de_mas = datos;
  de_mas.push_back(0);
  CHECK_FALSE(leer_pedido_upnp(de_mas).has_value());
  CHECK_FALSE(leer_pedido_upnp(cambiado(datos, 0, 2)).has_value());
  CHECK_FALSE(leer_pedido_upnp(cambiado(datos, 1, 0)).has_value());
  CHECK_FALSE(leer_pedido_upnp(cambiado(datos, 1, 3)).has_value());
  CHECK_FALSE(leer_pedido_upnp(cambiado(cambiado(datos, 2, 0), 3, 0)).has_value());
  CHECK_FALSE(leer_pedido_upnp(cambiado(datos, 7, 0xFF)).has_value());
  const auto no_se_arma = [&pedido](const std::function<void(PedidoUpnp&)>& romper) {
    PedidoUpnp copia = pedido;
    romper(copia);
    return armar_pedido_upnp(copia).empty();
  };
  CHECK(no_se_arma([](PedidoUpnp& roto) { roto.puerto = 0; }));
  CHECK(no_se_arma([](PedidoUpnp& roto) { roto.segundos = kMaximoSegundosUpnp + 1; }));
  CHECK(no_se_arma([](PedidoUpnp& roto) { roto.accion = static_cast<AccionUpnp>(3); }));
  CHECK(no_se_arma([](PedidoUpnp& roto) { roto.viejos.assign(kMaximoReenviosUpnp + 1, roto.viejos[0]); }));
  CHECK(no_se_arma([](PedidoUpnp& roto) { roto.viejos[1].puerto = 0; }));
  CHECK(no_se_arma([](PedidoUpnp& roto) { roto.ip_interna.assign(kMaximoBytesIpUpnp + 1, '1'); }));
  CHECK(no_se_arma([](PedidoUpnp& roto) { roto.viejos[0].ip_interna.assign(kMaximoBytesIpUpnp + 1, '1'); }));
  CHECK(no_se_arma([](PedidoUpnp& roto) { roto.descripcion_url.assign(kMaximoBytesUrlUpnp + 1, 'h'); }));
  PedidoUpnp lleno = pedido;
  lleno.accion = AccionUpnp::quitar;
  lleno.segundos = kMaximoSegundosUpnp;
  lleno.viejos.assign(kMaximoReenviosUpnp, pedido.viejos[0]);
  const auto leido_lleno = leer_pedido_upnp(armar_pedido_upnp(lleno));
  REQUIRE(leido_lleno.has_value());
  CHECK(leido_lleno->accion == AccionUpnp::quitar);
  CHECK(leido_lleno->segundos == kMaximoSegundosUpnp);
  CHECK(leido_lleno->viejos.size() == kMaximoReenviosUpnp);

  RespuestaUpnp respuesta;
  respuesta.estado = EstadoUpnp::abierto;
  respuesta.ip_externa = ventrik::red::leer_direccion("203.0.113.7");
  REQUIRE(respuesta.ip_externa.has_value());
  respuesta.ip_interna = "192.168.1.20";
  respuesta.puestos = {PuestoDeUpnp{40123, false, 3600}, PuestoDeUpnp{40123, true, 0}};
  respuesta.quitados = {ReenvioDeUpnp{40000, true, "192.168.1.21"}};
  const Bytes cuerpo = armar_respuesta_upnp(respuesta);
  REQUIRE_FALSE(cuerpo.empty());
  const auto vuelta = leer_respuesta_upnp(cuerpo);
  REQUIRE(vuelta.has_value());
  CHECK(vuelta->estado == EstadoUpnp::abierto);
  REQUIRE(vuelta->ip_externa.has_value());
  CHECK(ventrik::red::a_texto(*vuelta->ip_externa) == ventrik::red::a_texto(*respuesta.ip_externa));
  CHECK(vuelta->ip_interna == "192.168.1.20");
  REQUIRE(vuelta->puestos.size() == 2);
  CHECK(vuelta->puestos[0].puerto == 40123);
  CHECK_FALSE(vuelta->puestos[0].udp);
  CHECK(vuelta->puestos[0].segundos == 3600);
  CHECK(vuelta->puestos[1].udp);
  CHECK(vuelta->puestos[1].segundos == 0);
  REQUIRE(vuelta->quitados.size() == 1);
  CHECK(vuelta->quitados[0].puerto == 40000);
  CHECK(vuelta->quitados[0].udp);
  CHECK(vuelta->quitados[0].ip_interna == "192.168.1.21");
  for (std::size_t largo = 0; largo < cuerpo.size(); ++largo) {
    CHECK_FALSE(leer_respuesta_upnp(gsl::make_span(cuerpo.data(), largo)).has_value());
  }
  Bytes cuerpo_de_mas = cuerpo;
  cuerpo_de_mas.push_back(0);
  CHECK_FALSE(leer_respuesta_upnp(cuerpo_de_mas).has_value());
  CHECK_FALSE(leer_respuesta_upnp(cambiado(cuerpo, 0, 2)).has_value());
  CHECK_FALSE(leer_respuesta_upnp(cambiado(cuerpo, 1, 6)).has_value());
  CHECK_FALSE(leer_respuesta_upnp(cambiado(cuerpo, 2, 2)).has_value());
  const auto respuesta_no_se_arma = [&respuesta](const std::function<void(RespuestaUpnp&)>& romper) {
    RespuestaUpnp copia = respuesta;
    romper(copia);
    return armar_respuesta_upnp(copia).empty();
  };
  CHECK(respuesta_no_se_arma([](RespuestaUpnp& roto) { roto.estado = static_cast<EstadoUpnp>(6); }));
  CHECK(respuesta_no_se_arma([](RespuestaUpnp& roto) { roto.puestos.push_back(PuestoDeUpnp{40124, false, 1}); }));
  CHECK(respuesta_no_se_arma([](RespuestaUpnp& roto) { roto.puestos[0].puerto = 0; }));
  CHECK(respuesta_no_se_arma([](RespuestaUpnp& roto) { roto.puestos[1].segundos = kMaximoSegundosUpnp + 1; }));
  CHECK(respuesta_no_se_arma([](RespuestaUpnp& roto) { roto.ip_interna.assign(kMaximoBytesIpUpnp + 1, '1'); }));
  CHECK(respuesta_no_se_arma([](RespuestaUpnp& roto) { roto.quitados.assign(kMaximoReenviosUpnp + 1, roto.quitados[0]); }));
  RespuestaUpnp sin_modem;
  sin_modem.estado = EstadoUpnp::sin_modem;
  const auto vacia = leer_respuesta_upnp(armar_respuesta_upnp(sin_modem));
  REQUIRE(vacia.has_value());
  CHECK(vacia->estado == EstadoUpnp::sin_modem);
  CHECK_FALSE(vacia->ip_externa.has_value());
  CHECK(vacia->ip_interna.empty());
  CHECK(vacia->puestos.empty());
  CHECK(vacia->quitados.empty());
}

TEST_CASE("El pedido de probar el puerto va y vuelve, con su numero y sus relays, y se rechaza roto") {
  using namespace ventrik::protocolo;
  const auto uno = ventrik::red::leer_direccion("198.51.100.4:7703");
  const auto dos = ventrik::red::leer_direccion("[2001:db8::1]:7703");
  REQUIRE(uno.has_value());
  REQUIRE(dos.has_value());
  PedidoProbarPuerto pedido;
  pedido.puerto = 40123;
  pedido.upnp = true;
  for (std::size_t lugar = 0; lugar < pedido.numero.size(); ++lugar) {
    pedido.numero[lugar] = static_cast<std::uint8_t>(lugar * 7 + 1);
  }
  pedido.relays = {*uno, *dos};
  pedido.descripcion_url = "http://127.0.0.1:5000/descripcion.xml";
  const Bytes datos = armar_probar_puerto(pedido);
  REQUIRE_FALSE(datos.empty());
  const auto leido = leer_probar_puerto(datos);
  REQUIRE(leido.has_value());
  CHECK(leido->puerto == 40123);
  CHECK(leido->upnp);
  CHECK(leido->numero == pedido.numero);
  REQUIRE(leido->relays.size() == 2);
  CHECK(ventrik::red::a_texto(leido->relays[0]) == ventrik::red::a_texto(*uno));
  CHECK(ventrik::red::a_texto(leido->relays[1]) == ventrik::red::a_texto(*dos));
  CHECK(leido->descripcion_url == pedido.descripcion_url);
  for (std::size_t largo = 0; largo < datos.size(); ++largo) {
    CHECK_FALSE(leer_probar_puerto(gsl::make_span(datos.data(), largo)).has_value());
  }
  const auto cambiado = [](Bytes copia, std::size_t lugar, std::uint8_t valor) {
    copia.at(lugar) = valor;
    return copia;
  };
  Bytes de_mas = datos;
  de_mas.push_back(0);
  CHECK_FALSE(leer_probar_puerto(de_mas).has_value());
  CHECK_FALSE(leer_probar_puerto(cambiado(datos, 0, 2)).has_value());
  CHECK_FALSE(leer_probar_puerto(cambiado(cambiado(datos, 1, 0), 2, 0)).has_value());
  CHECK_FALSE(leer_probar_puerto(cambiado(datos, 3, 2)).has_value());
  CHECK_FALSE(leer_probar_puerto(cambiado(datos, 4 + kBytesNumeroDePrueba, 0)).has_value());
  CHECK_FALSE(leer_probar_puerto(cambiado(datos, 4 + kBytesNumeroDePrueba, 9)).has_value());
  const auto no_se_arma = [&pedido](const std::function<void(PedidoProbarPuerto&)>& romper) {
    PedidoProbarPuerto copia = pedido;
    romper(copia);
    return armar_probar_puerto(copia).empty();
  };
  CHECK(no_se_arma([](PedidoProbarPuerto& roto) { roto.puerto = 0; }));
  CHECK(no_se_arma([](PedidoProbarPuerto& roto) { roto.relays.clear(); }));
  CHECK(no_se_arma([](PedidoProbarPuerto& roto) { roto.relays.assign(kMaximoRelaysAProbar + 1, roto.relays[0]); }));
  CHECK(no_se_arma([](PedidoProbarPuerto& roto) { roto.descripcion_url.assign(kMaximoBytesUrlUpnp + 1, 'h'); }));
  PedidoProbarPuerto ocho = pedido;
  ocho.upnp = false;
  ocho.relays.assign(kMaximoRelaysAProbar, *dos);
  ocho.descripcion_url.clear();
  const auto leido_ocho = leer_probar_puerto(armar_probar_puerto(ocho));
  REQUIRE(leido_ocho.has_value());
  CHECK_FALSE(leido_ocho->upnp);
  CHECK(leido_ocho->relays.size() == kMaximoRelaysAProbar);
  CHECK(leido_ocho->descripcion_url.empty());
}

TEST_CASE("La cabecera de UPnP del servidor tiene sus topes y sus firmas") {
  using namespace ventrik::servidor;
  using namespace ventrik::protocolo;
  CHECK(std::string(kDescripcionUpnp) == "Ventrik");
  CHECK(kMaximoModemsUpnp == 4);
  CHECK(kTiempoUpnp.count() == 30000);
  CHECK(kTiempoQuitarUpnp.count() == 10000);
  CHECK(kRenovarUpnp.count() == 30);
  CHECK(kMemoriaUpnp == 32ull * 1024 * 1024);
  static_assert(std::is_same_v<decltype(&host_del_modem), std::optional<std::string> (*)(std::string_view)>);
  static_assert(std::is_same_v<decltype(&trabajar_upnp), RespuestaUpnp (*)(const PedidoUpnp&)>);
  static_assert(std::is_same_v<decltype(&atender_pedido_upnp), int (*)(gsl::span<const std::uint8_t>)>);
  static_assert(std::is_same_v<decltype(&upnp_en_la_caja),
                               std::optional<RespuestaUpnp> (*)(const PedidoUpnp&, const std::wstring&,
                                                                const std::wstring&, std::chrono::milliseconds,
                                                                const std::atomic<bool>*)>);
  static_assert(!std::is_copy_constructible_v<TrabajoUpnp>);
  static_assert(!std::is_copy_assignable_v<TrabajoUpnp>);
  static_assert(std::is_constructible_v<TrabajoUpnp, std::wstring, std::wstring>);
  static_assert(std::is_same_v<decltype(&TrabajoUpnp::empezar), bool (TrabajoUpnp::*)(const PedidoUpnp&)>);
  static_assert(std::is_same_v<decltype(&TrabajoUpnp::trabajando), bool (TrabajoUpnp::*)() const>);
  static_assert(std::is_same_v<decltype(&TrabajoUpnp::tomar), std::optional<RespuestaUpnp> (TrabajoUpnp::*)()>);
  static_assert(std::is_same_v<decltype(&TrabajoUpnp::hacer_ya),
                               std::optional<RespuestaUpnp> (TrabajoUpnp::*)(const PedidoUpnp&)>);
}

TEST_CASE("El host del modem sale solo de URLs http con IPv4 privada") {
  using ventrik::servidor::host_del_modem;
  CHECK(host_del_modem("http://192.168.1.1:5000/rootDesc.xml") == std::optional<std::string>("192.168.1.1"));
  CHECK(host_del_modem("http://10.0.0.138/desc.xml") == std::optional<std::string>("10.0.0.138"));
  CHECK(host_del_modem("http://172.16.0.1:80/x") == std::optional<std::string>("172.16.0.1"));
  CHECK(host_del_modem("http://172.31.255.255/x") == std::optional<std::string>("172.31.255.255"));
  CHECK(host_del_modem("http://127.0.0.1:1234/descripcion.xml") == std::optional<std::string>("127.0.0.1"));
  CHECK(host_del_modem("http://192.168.0.1:65535/") == std::optional<std::string>("192.168.0.1"));
  CHECK(host_del_modem("http://192.168.0.1:1/") == std::optional<std::string>("192.168.0.1"));
  const std::string base = "http://192.168.1.1/";
  const std::string justa = base + std::string(ventrik::protocolo::kMaximoBytesUrlUpnp - base.size(), 'a');
  CHECK(host_del_modem(justa) == std::optional<std::string>("192.168.1.1"));
  CHECK_FALSE(host_del_modem(justa + "a").has_value());
  for (const char* mala :
       {"", "http://", "http:///x", "http://:80/x", "https://192.168.1.1/x", "HTTP://192.168.1.1/x",
        "ftp://192.168.1.1/x", "http://192.168.1.1", "http://192.168.1.1:", "http://192.168.1.1:80",
        "http://192.168.1.1:/x", "http://192.168.1.1:0/x", "http://192.168.1.1:65536/x",
        "http://192.168.1.1:123456/x", "http://192.168.1.1:8a/x", "http://192.168.1.1:80@8.8.8.8/x",
        "http://192.168.1.1@8.8.8.8/x", "http://router.local/x", "http://[fe80::1]:5000/x",
        "http://192.168.1/x", "http://192.168.1.1.1/x", "http://256.1.1.1/x", "http://8.8.8.8/x",
        "http://172.15.255.255/x", "http://172.32.0.1/x", "http://192.169.0.1/x", "http://11.0.0.1/x",
        "http://0.0.0.0/x", "http://169.254.1.1/x", "http://203.0.113.7:5000/x", " http://192.168.1.1/x",
        "http://192.168.1.1 /x", "http://-1.0.0.1/x"}) {
    CAPTURE(mala);
    CHECK_FALSE(host_del_modem(mala).has_value());
  }
}

namespace {

ventrik::protocolo::PedidoUpnp pedido_al(const prueba::ModemDePrueba& modem, std::uint16_t puerto) {
  ventrik::protocolo::PedidoUpnp pedido;
  pedido.puerto = puerto;
  pedido.descripcion_url = modem.url_de_descripcion();
  return pedido;
}

}

TEST_CASE("trabajar_upnp abre el puerto en TCP y UDP, lo renueva y lo quita") {
  using namespace ventrik::protocolo;
  prueba::ModemDePrueba modem;
  REQUIRE(modem.ok());
  auto pedido = pedido_al(modem, 40123);
  auto respuesta = ventrik::servidor::trabajar_upnp(pedido);
  CHECK(respuesta.estado == EstadoUpnp::abierto);
  CHECK(respuesta.ip_interna == "127.0.0.1");
  REQUIRE(respuesta.ip_externa.has_value());
  CHECK(ventrik::red::a_texto(*respuesta.ip_externa) == "203.0.113.7:40123");
  REQUIRE(respuesta.puestos.size() == 2);
  CHECK(respuesta.puestos[0].puerto == 40123);
  CHECK_FALSE(respuesta.puestos[0].udp);
  CHECK(respuesta.puestos[0].segundos == kSegundosUpnp);
  CHECK(respuesta.puestos[1].puerto == 40123);
  CHECK(respuesta.puestos[1].udp);
  CHECK(respuesta.quitados.empty());
  for (const char* protocolo : {"TCP", "UDP"}) {
    CAPTURE(protocolo);
    const auto reenvio = modem.reenvio(40123, protocolo);
    REQUIRE(reenvio.has_value());
    CHECK(reenvio->cliente == "127.0.0.1");
    CHECK(reenvio->puerto_interno == 40123);
    CHECK(reenvio->descripcion == "Ventrik");
    CHECK(reenvio->duracion == kSegundosUpnp);
  }
  pedido.segundos = 1800;
  respuesta = ventrik::servidor::trabajar_upnp(pedido);
  CHECK(respuesta.estado == EstadoUpnp::abierto);
  CHECK(respuesta.puestos.size() == 2);
  CHECK(modem.cantidad_de_reenvios() == 2);
  CHECK(modem.reenvio(40123, "UDP")->duracion == 1800);
  pedido.accion = AccionUpnp::quitar;
  respuesta = ventrik::servidor::trabajar_upnp(pedido);
  CHECK(respuesta.estado == EstadoUpnp::apagado);
  CHECK(modem.cantidad_de_reenvios() == 0);
}

TEST_CASE("trabajar_upnp con un modem que solo acepta permanentes los pone sin vencimiento") {
  using namespace ventrik::protocolo;
  prueba::ModemDePrueba modem;
  REQUIRE(modem.ok());
  modem.solo_permanentes(true);
  const auto respuesta = ventrik::servidor::trabajar_upnp(pedido_al(modem, 40130));
  CHECK(respuesta.estado == EstadoUpnp::abierto);
  REQUIRE(respuesta.puestos.size() == 2);
  CHECK(respuesta.puestos[0].segundos == 0);
  CHECK(respuesta.puestos[1].segundos == 0);
  REQUIRE(modem.reenvio(40130, "TCP").has_value());
  CHECK(modem.reenvio(40130, "TCP")->duracion == 0);
}

TEST_CASE("trabajar_upnp no le habla a un modem que no es de la red de la casa") {
  using namespace ventrik::protocolo;
  prueba::ModemDePrueba modem;
  REQUIRE(modem.ok());
  for (const char* host : {"8.8.8.8", "127.0.0.2", "203.0.113.9"}) {
    CAPTURE(host);
    modem.control_en(host);
    const auto respuesta = ventrik::servidor::trabajar_upnp(pedido_al(modem, 40131));
    CHECK(respuesta.estado == EstadoUpnp::sin_modem);
    CHECK(respuesta.puestos.empty());
  }
  CHECK(modem.cantidad_de_soap() == 0);
  CHECK(modem.cantidad_de_reenvios() == 0);
  modem.control_en("127.0.0.1");
  for (const char* url : {"http://8.8.8.8:1/descripcion.xml", "http://127.0.0.1:1/descripcion.xml",
                          "https://127.0.0.1/x"}) {
    CAPTURE(url);
    auto pedido = pedido_al(modem, 40131);
    pedido.descripcion_url = url;
    CHECK(ventrik::servidor::trabajar_upnp(pedido).estado == EstadoUpnp::sin_modem);
  }
  CHECK(modem.cantidad_de_soap() == 0);
}

TEST_CASE("trabajar_upnp nunca abre el puerto de la red local ni el puerto cero") {
  using namespace ventrik::protocolo;
  prueba::ModemDePrueba modem;
  REQUIRE(modem.ok());
  for (const std::uint16_t puerto : {ventrik::red::kPuertoRedLocal, std::uint16_t{0}}) {
    CAPTURE(puerto);
    const auto respuesta = ventrik::servidor::trabajar_upnp(pedido_al(modem, puerto));
    CHECK(respuesta.estado == EstadoUpnp::fallo);
    CHECK(respuesta.puestos.empty());
  }
  CHECK(modem.cantidad_de_soap() == 0);
}

TEST_CASE("trabajar_upnp no pisa el puerto de otro equipo") {
  using namespace ventrik::protocolo;
  prueba::ModemDePrueba modem;
  REQUIRE(modem.ok());
  modem.ocupar(40124, "UDP", "192.168.1.50");
  auto respuesta = ventrik::servidor::trabajar_upnp(pedido_al(modem, 40124));
  CHECK(respuesta.estado == EstadoUpnp::ocupado_por_otro);
  CHECK(respuesta.puestos.empty());
  CHECK_FALSE(modem.reenvio(40124, "TCP").has_value());
  CHECK(modem.reenvio(40124, "UDP")->cliente == "192.168.1.50");
  modem.ocupar(40125, "TCP", "127.0.0.1");
  respuesta = ventrik::servidor::trabajar_upnp(pedido_al(modem, 40125));
  CHECK(respuesta.estado == EstadoUpnp::abierto);
  REQUIRE(respuesta.puestos.size() == 1);
  CHECK(respuesta.puestos[0].udp);
  CHECK(modem.reenvio(40125, "TCP")->descripcion == "otro equipo");
  CHECK(modem.reenvio(40125, "UDP")->descripcion == "Ventrik");
  auto quitar = pedido_al(modem, 40125);
  quitar.accion = AccionUpnp::quitar;
  CHECK(ventrik::servidor::trabajar_upnp(quitar).estado == EstadoUpnp::apagado);
  CHECK(modem.reenvio(40125, "TCP").has_value());
  CHECK_FALSE(modem.reenvio(40125, "UDP").has_value());
}

TEST_CASE("trabajar_upnp quita los reenvios viejos que ya no se usan") {
  using namespace ventrik::protocolo;
  prueba::ModemDePrueba modem;
  REQUIRE(modem.ok());
  REQUIRE(ventrik::servidor::trabajar_upnp(pedido_al(modem, 40126)).estado == EstadoUpnp::abierto);
  modem.ocupar(40129, "UDP", "192.168.1.50");
  auto pedido = pedido_al(modem, 40127);
  pedido.viejos = {{40126, false, "127.0.0.1"},
                   {40126, true, "127.0.0.1"},
                   {40128, false, "127.0.0.1"},
                   {40129, true, "127.0.0.1"},
                   {40127, false, "127.0.0.1"}};
  const auto respuesta = ventrik::servidor::trabajar_upnp(pedido);
  CHECK(respuesta.estado == EstadoUpnp::abierto);
  REQUIRE(respuesta.quitados.size() == 4);
  CHECK(respuesta.quitados[0].puerto == 40126);
  CHECK_FALSE(respuesta.quitados[0].udp);
  CHECK(respuesta.quitados[1].puerto == 40126);
  CHECK(respuesta.quitados[1].udp);
  CHECK(respuesta.quitados[2].puerto == 40128);
  CHECK(respuesta.quitados[3].puerto == 40129);
  CHECK_FALSE(modem.reenvio(40126, "TCP").has_value());
  CHECK_FALSE(modem.reenvio(40126, "UDP").has_value());
  CHECK(modem.reenvio(40129, "UDP")->cliente == "192.168.1.50");
  CHECK(modem.reenvio(40127, "TCP").has_value());
  CHECK(modem.reenvio(40127, "UDP").has_value());
  CHECK(modem.cantidad_de_reenvios() == 3);
  auto quitar = pedido_al(modem, 40127);
  quitar.accion = AccionUpnp::quitar;
  quitar.viejos = {{40127, false, "127.0.0.1"}, {40127, true, "127.0.0.1"}};
  const auto quitado = ventrik::servidor::trabajar_upnp(quitar);
  CHECK(quitado.estado == EstadoUpnp::apagado);
  CHECK(quitado.quitados.size() == 2);
  CHECK(modem.cantidad_de_reenvios() == 1);
}

TEST_CASE("trabajar_upnp abre el puerto solo hacia esta PC") {
  using namespace ventrik::protocolo;
  prueba::ModemDePrueba modem;
  REQUIRE(modem.ok());
  auto pedido = pedido_al(modem, 40132);
  pedido.ip_interna = "192.168.1.77";
  auto respuesta = ventrik::servidor::trabajar_upnp(pedido);
  CHECK(respuesta.estado == EstadoUpnp::fallo);
  CHECK(respuesta.puestos.empty());
  CHECK(modem.cantidad_de_reenvios() == 0);
  pedido.ip_interna = "127.0.0.1";
  respuesta = ventrik::servidor::trabajar_upnp(pedido);
  CHECK(respuesta.estado == EstadoUpnp::abierto);
  REQUIRE(modem.reenvio(40132, "TCP").has_value());
  CHECK(modem.reenvio(40132, "TCP")->cliente == "127.0.0.1");
}

TEST_CASE("trabajar_upnp no toma un error raro del modem como puerto libre") {
  using namespace ventrik::protocolo;
  prueba::ModemDePrueba modem;
  REQUIRE(modem.ok());
  modem.fallar_consulta(501);
  auto respuesta = ventrik::servidor::trabajar_upnp(pedido_al(modem, 40133));
  CHECK(respuesta.estado == EstadoUpnp::fallo);
  CHECK(respuesta.puestos.empty());
  CHECK(modem.cantidad_de_reenvios() == 0);
  modem.fallar_consulta(0);
  REQUIRE(ventrik::servidor::trabajar_upnp(pedido_al(modem, 40134)).estado == EstadoUpnp::abierto);
  modem.fallar_consulta(501);
  auto pedido = pedido_al(modem, 40135);
  pedido.viejos = {{40134, false, "127.0.0.1"}};
  respuesta = ventrik::servidor::trabajar_upnp(pedido);
  CHECK(respuesta.estado == EstadoUpnp::fallo);
  CHECK(respuesta.quitados.empty());
  CHECK(modem.reenvio(40134, "TCP").has_value());
  CHECK(modem.cantidad_de_reenvios() == 2);
}

TEST_CASE("trabajar_upnp no deja el TCP abierto si el UDP falla") {
  using namespace ventrik::protocolo;
  prueba::ModemDePrueba modem;
  REQUIRE(modem.ok());
  modem.fallar_agregar_udp(501);
  auto respuesta = ventrik::servidor::trabajar_upnp(pedido_al(modem, 40136));
  CHECK(respuesta.estado == EstadoUpnp::fallo);
  CHECK(respuesta.puestos.empty());
  CHECK(modem.cantidad_de_reenvios() == 0);
  modem.fallar_agregar_udp(718);
  respuesta = ventrik::servidor::trabajar_upnp(pedido_al(modem, 40136));
  CHECK(respuesta.estado == EstadoUpnp::ocupado_por_otro);
  CHECK(respuesta.puestos.empty());
  CHECK(modem.cantidad_de_reenvios() == 0);
}

TEST_CASE("trabajar_upnp con la prueba de puerto no pone reenvios permanentes") {
  using namespace ventrik::protocolo;
  prueba::ModemDePrueba modem;
  REQUIRE(modem.ok());
  modem.solo_permanentes(true);
  auto pedido = pedido_al(modem, 40137);
  pedido.segundos = kSegundosProbarPuerto;
  const auto respuesta = ventrik::servidor::trabajar_upnp(pedido);
  CHECK(respuesta.estado == EstadoUpnp::fallo);
  CHECK(respuesta.puestos.empty());
  CHECK(modem.cantidad_de_reenvios() == 0);
}

TEST_CASE("trabajar_upnp no cree en una IP externa privada") {
  using namespace ventrik::protocolo;
  for (const char* ip : {"192.168.0.9", "10.1.2.3", "100.64.0.1", "0.0.0.0", "127.0.0.1", "169.254.3.4"}) {
    CAPTURE(ip);
    prueba::ModemDePrueba modem(0, ip);
    REQUIRE(modem.ok());
    const auto respuesta = ventrik::servidor::trabajar_upnp(pedido_al(modem, 40138));
    CHECK(respuesta.estado == EstadoUpnp::abierto);
    CHECK_FALSE(respuesta.ip_externa.has_value());
  }
}

namespace {

bool esperar_trabajo(const ventrik::servidor::TrabajoUpnp& trabajo) {
  for (int i = 0; i < 2000 && trabajo.trabajando(); ++i) {
    Sleep(10);
  }
  return !trabajo.trabajando();
}

}

TEST_CASE("UPnP en la caja no corre un pedido roto ni un programa que no existe") {
  using namespace ventrik::protocolo;
  ventrik::antivirus::falso::CarpetaTemporal carpeta(L"upnp");
  PedidoUpnp pedido;
  pedido.puerto = 40140;
  pedido.descripcion_url = "http://127.0.0.1:1/descripcion.xml";
  CHECK_FALSE(ventrik::servidor::upnp_en_la_caja(pedido, L"C:\\no\\existe\\ventrik_servidor.exe", carpeta.ruta,
                                                 std::chrono::milliseconds(3000), nullptr)
                  .has_value());
  PedidoUpnp roto = pedido;
  roto.puerto = 0;
  CHECK_FALSE(ventrik::servidor::upnp_en_la_caja(roto, L"C:\\no\\existe\\ventrik_servidor.exe", carpeta.ruta,
                                                 std::chrono::milliseconds(3000), nullptr)
                  .has_value());
  const std::vector<std::uint8_t> vacio;
  CHECK(ventrik::servidor::atender_pedido_upnp(vacio) == static_cast<int>(SalidaServidor::uso));
  auto bytes = armar_pedido_upnp(pedido);
  REQUIRE_FALSE(bytes.empty());
  bytes.push_back(0);
  CHECK(ventrik::servidor::atender_pedido_upnp(bytes) == static_cast<int>(SalidaServidor::uso));
}

TEST_CASE("UPnP en la caja trabaja en un solo hilo que termina solo") {
  using namespace ventrik::protocolo;
  ventrik::antivirus::falso::CarpetaTemporal carpeta(L"upnp_hilo");
  PedidoUpnp pedido;
  pedido.puerto = 40141;
  ventrik::servidor::TrabajoUpnp trabajo(L"C:\\no\\existe\\ventrik_servidor.exe", carpeta.ruta);
  CHECK_FALSE(trabajo.trabajando());
  CHECK_FALSE(trabajo.tomar().has_value());
  CHECK(trabajo.empezar(pedido));
  CHECK_FALSE(trabajo.empezar(pedido));
  REQUIRE(esperar_trabajo(trabajo));
  CHECK_FALSE(trabajo.empezar(pedido));
  const auto respuesta = trabajo.tomar();
  REQUIRE(respuesta.has_value());
  CHECK(respuesta->estado == EstadoUpnp::fallo);
  CHECK(respuesta->puestos.empty());
  CHECK_FALSE(trabajo.tomar().has_value());
  CHECK(trabajo.empezar(pedido));
  CHECK_FALSE(trabajo.hacer_ya(pedido).has_value());
  CHECK_FALSE(trabajo.trabajando());
  CHECK(trabajo.empezar(pedido));
}

TEST_CASE("UPnP en la caja con el servidor de verdad abre y quita en el modem") {
  using namespace ventrik::protocolo;
  const std::wstring exe = ventrik::cliente::exe_del_servidor();
  REQUIRE_FALSE(exe.empty());
  prueba::ModemDePrueba modem;
  REQUIRE(modem.ok());
  ventrik::antivirus::falso::CarpetaTemporal carpeta(L"upnp_exe_caja");
  PedidoUpnp pedido;
  pedido.puerto = 40142;
  pedido.descripcion_url = modem.url_de_descripcion();
  const auto puesto = ventrik::servidor::upnp_en_la_caja(pedido, exe, carpeta.ruta, ventrik::servidor::kTiempoUpnp,
                                                         nullptr);
  REQUIRE(puesto.has_value());
  CHECK(puesto->estado == EstadoUpnp::abierto);
  CHECK(puesto->puestos.size() == 2);
  CHECK(modem.reenvio(40142, "TCP").has_value());
  CHECK(modem.reenvio(40142, "UDP").has_value());
  pedido.accion = AccionUpnp::quitar;
  const auto quitado = ventrik::servidor::upnp_en_la_caja(pedido, exe, carpeta.ruta,
                                                          ventrik::servidor::kTiempoQuitarUpnp, nullptr);
  REQUIRE(quitado.has_value());
  CHECK(quitado->estado == EstadoUpnp::apagado);
  CHECK(modem.cantidad_de_reenvios() == 0);
}

TEST_CASE("UPnP en la caja con el servidor de verdad corta un modem que no termina") {
  using namespace ventrik::protocolo;
  const std::wstring exe = ventrik::cliente::exe_del_servidor();
  REQUIRE_FALSE(exe.empty());
  prueba::ModemDePrueba modem;
  REQUIRE(modem.ok());
  modem.sin_fin(true);
  ventrik::antivirus::falso::CarpetaTemporal carpeta(L"upnp_exe_sin_fin");
  PedidoUpnp pedido;
  pedido.puerto = 40143;
  pedido.descripcion_url = modem.url_de_descripcion();
  const auto antes = std::chrono::steady_clock::now();
  CHECK_FALSE(ventrik::servidor::upnp_en_la_caja(pedido, exe, carpeta.ruta, std::chrono::milliseconds(4000), nullptr)
                  .has_value());
  CHECK(std::chrono::steady_clock::now() - antes < std::chrono::seconds(15));
  CHECK(modem.cantidad_de_reenvios() == 0);
}
