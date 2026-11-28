#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "caminos_de_prueba.h"
#include "common/protocol/pedidos.h"
#include "common/protocol/ping_publico.h"
#include "common/protocol/relay.h"
#include <doctest/doctest.h>

using namespace ventrik::protocolo;
using namespace caminos_de_prueba;

namespace {

Bytes como_bytes(const std::array<std::uint8_t, kBytesPingPublico>& datos) {
  return Bytes(datos.begin(), datos.end());
}

Bytes como_bytes(const std::array<std::uint8_t, kBytesPongPublico>& datos) {
  return Bytes(datos.begin(), datos.end());
}

Bytes como_bytes(const std::array<std::uint8_t, kBytesPedidoDeComprobacion>& datos) {
  return Bytes(datos.begin(), datos.end());
}

PedidoDeComprobacion pedido_comun() {
  PedidoDeComprobacion pedido;
  for (std::size_t i = 0; i < pedido.desafio.size(); ++i) {
    pedido.desafio[i] = static_cast<std::uint8_t>(0x40 + i);
  }
  pedido.huella = huella_de(9);
  return pedido;
}

Bytes firma_de(std::size_t largo) {
  return Bytes(largo, 0x30);
}

}

TEST_CASE("PingPublicoIdaYVuelta") {
  const Bytes ping = como_bytes(armar_ping_publico(0x0102030405060708ULL));
  REQUIRE(ping.size() == 48);
  CHECK(Bytes(ping.begin(), ping.begin() + 18) ==
        Bytes{0, 0, 0, 0, 0, 0, 0, 0, 0x50, 1, 8, 7, 6, 5, 4, 3, 2, 1});
  for (std::size_t i = 18; i < 48; ++i) {
    CHECK(ping[i] == 0);
  }
  const auto numero = leer_ping_publico(ping);
  REQUIRE(numero);
  CHECK(*numero == 0x0102030405060708ULL);
  const Bytes pong = como_bytes(armar_pong_publico(0x0102030405060708ULL));
  CHECK(pong == Bytes{0, 0, 0, 0, 0, 0, 0, 0, 0x51, 1, 8, 7, 6, 5, 4, 3, 2, 1});
  const auto vuelta = leer_pong_publico(pong);
  REQUIRE(vuelta);
  CHECK(*vuelta == 0x0102030405060708ULL);
  CHECK_FALSE(leer_ping_publico(pong));
  CHECK_FALSE(leer_pong_publico(ping));
  CHECK_FALSE(leer_ping_publico(Bytes(ping.begin(), ping.end() - 1)));
  Bytes de_mas = ping;
  de_mas.push_back(0);
  CHECK_FALSE(leer_ping_publico(de_mas));
  CHECK_FALSE(leer_ping_publico(Bytes{}));
  Bytes pong_de_mas = pong;
  pong_de_mas.push_back(0);
  CHECK_FALSE(leer_pong_publico(pong_de_mas));
  CHECK_FALSE(leer_pong_publico(Bytes(pong.begin(), pong.end() - 1)));
  Bytes version_dos = ping;
  version_dos[9] = 2;
  CHECK_FALSE(leer_ping_publico(version_dos));
  Bytes pong_version_dos = pong;
  pong_version_dos[9] = 2;
  CHECK_FALSE(leer_pong_publico(pong_version_dos));
  Bytes con_tipo_raro = ping;
  con_tipo_raro[8] = 0x52;
  CHECK_FALSE(leer_ping_publico(con_tipo_raro));
}

TEST_CASE("PongNuncaMasGrandeQuePing") {
  static_assert(kBytesPongPublico < kBytesPingPublico);
  for (const std::uint64_t numero : {1ULL, 255ULL, 0xFFFFFFFFULL, 0xFFFFFFFFFFFFFFFFULL}) {
    const Bytes ping = como_bytes(armar_ping_publico(numero));
    const auto leido = leer_ping_publico(ping);
    REQUIRE(leido);
    const Bytes pong = como_bytes(armar_pong_publico(*leido));
    CHECK(pong.size() < ping.size());
    CHECK(pong.size() == 18);
    const auto vuelta = leer_pong_publico(pong);
    REQUIRE(vuelta);
    CHECK(*vuelta == numero);
  }
}

TEST_CASE("PingConRellenoSucioNoPasa") {
  const Bytes ping = como_bytes(armar_ping_publico(77));
  REQUIRE(leer_ping_publico(ping));
  for (const std::size_t lugar : {0, 7, 18, 30, 47}) {
    Bytes sucio = ping;
    sucio[lugar] = 1;
    CHECK_FALSE(leer_ping_publico(sucio));
  }
  const Bytes pong = como_bytes(armar_pong_publico(77));
  REQUIRE(leer_pong_publico(pong));
  for (const std::size_t lugar : {0, 7}) {
    Bytes sucio = pong;
    sucio[lugar] = 1;
    CHECK_FALSE(leer_pong_publico(sucio));
  }
}

TEST_CASE("PingConNumeroCeroNoPasa") {
  CHECK_FALSE(leer_ping_publico(como_bytes(armar_ping_publico(0))));
  CHECK_FALSE(leer_pong_publico(como_bytes(armar_pong_publico(0))));
  CHECK(leer_ping_publico(como_bytes(armar_ping_publico(1))));
  CHECK(leer_pong_publico(como_bytes(armar_pong_publico(1))));
}

TEST_CASE("PingNoSeConfundeConControlUdp") {
  const Bytes ping = como_bytes(armar_ping_publico(5));
  const Bytes pong = como_bytes(armar_pong_publico(5));
  CHECK_FALSE(leer_control_udp(ping));
  CHECK_FALSE(leer_control_udp(pong));
  for (const TipoDeControlUdp tipo : {TipoDeControlUdp::testigo, TipoDeControlUdp::ida_y_vuelta, TipoDeControlUdp::eco,
                                      TipoDeControlUdp::aviso, TipoDeControlUdp::prueba}) {
    ControlUdp control;
    control.tipo = tipo;
    const Bytes armado = armar_control_udp(control);
    REQUIRE(leer_control_udp(armado));
    CHECK_FALSE(leer_ping_publico(armado));
    CHECK_FALSE(leer_pong_publico(armado));
  }
  CHECK(clase_de_saludo(0x50) == ClaseDeSaludo::invalido);
  CHECK(clase_de_saludo(0x51) == ClaseDeSaludo::invalido);
}

TEST_CASE("PedidoDeComprobacionIdaYVuelta") {
  const PedidoDeComprobacion pedido = pedido_comun();
  const Bytes bytes = como_bytes(armar_pedido_de_comprobacion(pedido));
  REQUIRE(bytes.size() == 66);
  CHECK(bytes[0] == 0xB4);
  CHECK(bytes[1] == 1);
  CHECK(bytes[2] == 0x40);
  CHECK(bytes[33] == 0x40 + 31);
  CHECK(bytes[34] == 9);
  CHECK(bytes[65] == 9 + 31);
  const auto leido = leer_pedido_de_comprobacion(bytes);
  REQUIRE(leido);
  CHECK(leido->desafio == pedido.desafio);
  CHECK(leido->huella == pedido.huella);
  CHECK(como_bytes(armar_pedido_de_comprobacion(*leido)) == bytes);
  Bytes otra_clase = bytes;
  otra_clase[0] = 0xB3;
  CHECK_FALSE(leer_pedido_de_comprobacion(otra_clase));
}

TEST_CASE("PedidoDeComprobacionDe34BytesNoPasa") {
  const Bytes bytes = como_bytes(armar_pedido_de_comprobacion(pedido_comun()));
  CHECK_FALSE(leer_pedido_de_comprobacion(Bytes(bytes.begin(), bytes.begin() + 34)));
  CHECK_FALSE(leer_pedido_de_comprobacion(Bytes(bytes.begin(), bytes.end() - 1)));
  CHECK_FALSE(leer_pedido_de_comprobacion(Bytes{}));
  CHECK_FALSE(leer_pedido_de_comprobacion(Bytes{0xB4}));
  Bytes de_mas = bytes;
  de_mas.push_back(0);
  CHECK_FALSE(leer_pedido_de_comprobacion(de_mas));
  CHECK(leer_pedido_de_comprobacion(bytes));
  CHECK(clase_de_saludo(0xB4) == ClaseDeSaludo::comprobacion);
}

TEST_CASE("PedidoDeComprobacionConVersion2NoPasa") {
  Bytes bytes = como_bytes(armar_pedido_de_comprobacion(pedido_comun()));
  for (const std::uint8_t version : {std::uint8_t{0}, std::uint8_t{2}, std::uint8_t{255}}) {
    bytes[1] = version;
    CHECK_FALSE(leer_pedido_de_comprobacion(bytes));
  }
  bytes[1] = 1;
  CHECK(leer_pedido_de_comprobacion(bytes));
}

TEST_CASE("RespuestaDeComprobacionIdaYVuelta") {
  const Bytes firma = firma_de(70);
  const Bytes respuesta = armar_respuesta_de_comprobacion(firma);
  REQUIRE(respuesta.size() == 73);
  CHECK(respuesta[0] == 0xB4);
  CHECK(respuesta[1] == 1);
  CHECK(respuesta[2] == 70);
  const auto leida = leer_respuesta_de_comprobacion(respuesta);
  REQUIRE(leida);
  CHECK(*leida == firma);
  CHECK(armar_respuesta_de_comprobacion(firma_de(72)).size() == 75);
  CHECK(armar_respuesta_de_comprobacion(firma_de(72)).size() == kMaximoBytesRespuestaDeComprobacion);
  CHECK(leer_respuesta_de_comprobacion(armar_respuesta_de_comprobacion(firma_de(8))));
  CHECK(armar_respuesta_de_comprobacion(firma_de(7)).empty());
  CHECK(armar_respuesta_de_comprobacion(Bytes{}).empty());
  Bytes de_mas = respuesta;
  de_mas.push_back(0);
  CHECK_FALSE(leer_respuesta_de_comprobacion(de_mas));
  CHECK_FALSE(leer_respuesta_de_comprobacion(Bytes(respuesta.begin(), respuesta.end() - 1)));
  CHECK_FALSE(leer_respuesta_de_comprobacion(Bytes{0xB4, 1}));
  Bytes version_dos = respuesta;
  version_dos[1] = 2;
  CHECK_FALSE(leer_respuesta_de_comprobacion(version_dos));
  Bytes otra_clase = respuesta;
  otra_clase[0] = 0xB3;
  CHECK_FALSE(leer_respuesta_de_comprobacion(otra_clase));
}

TEST_CASE("RespuestaDeComprobacionConFirmaDeMasNoPasa") {
  CHECK(armar_respuesta_de_comprobacion(firma_de(73)).empty());
  CHECK(armar_respuesta_de_comprobacion(firma_de(200)).empty());
  Bytes larga(3 + 73, 0x30);
  larga[0] = 0xB4;
  larga[1] = 1;
  larga[2] = 73;
  CHECK_FALSE(leer_respuesta_de_comprobacion(larga));
  Bytes corta(3 + 7, 0x30);
  corta[0] = 0xB4;
  corta[1] = 1;
  corta[2] = 7;
  CHECK_FALSE(leer_respuesta_de_comprobacion(corta));
  Bytes largo_mentiroso = armar_respuesta_de_comprobacion(firma_de(40));
  largo_mentiroso[2] = 60;
  CHECK_FALSE(leer_respuesta_de_comprobacion(largo_mentiroso));
  Bytes enorme(500, 0x30);
  enorme[0] = 0xB4;
  enorme[1] = 1;
  enorme[2] = 255;
  CHECK_FALSE(leer_respuesta_de_comprobacion(enorme));
}
