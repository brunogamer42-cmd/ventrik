#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "directorio_fichas_de_prueba.h"
#include "directorio_mensajes_de_prueba.h"
#include "common/protocol/bytes.h"
#include "common/protocol/directorio_mensajes.h"
#include "common/protocol/marcos.h"
#include <doctest/doctest.h>

using namespace ventrik::protocolo;
using namespace directorio_de_prueba;

namespace {

DirectorioAnotar anotar_de_prueba(std::size_t largo_de_firma = 70) {
  DirectorioAnotar mensaje;
  mensaje.clave[0] = 0x04;
  for (std::size_t i = 1; i < mensaje.clave.size(); ++i) {
    mensaje.clave[i] = static_cast<std::uint8_t>(i);
  }
  mensaje.firma.assign(largo_de_firma, 0x30);
  mensaje.prueba_de_trabajo = 0x0102030405060708ULL;
  mensaje.ficha = anotada_directa();
  return mensaje;
}

Bytes anotar_crudo(std::uint8_t primero, std::size_t largo_de_firma) {
  const DirectorioAnotar base = anotar_de_prueba();
  Escritor escritor;
  escritor.escribir_u8(primero);
  for (std::size_t i = 1; i < base.clave.size(); ++i) {
    escritor.escribir_u8(base.clave[i]);
  }
  escritor.escribir_u16(static_cast<std::uint16_t>(largo_de_firma));
  for (std::size_t i = 0; i < largo_de_firma; ++i) {
    escritor.escribir_u8(0x30);
  }
  escritor.escribir_u64(base.prueba_de_trabajo);
  escribir_ficha_anotada(escritor, base.ficha);
  REQUIRE(escritor.ok());
  return escritor.datos();
}

Bytes anotado_crudo(std::uint8_t estado, std::uint16_t segundos, std::uint8_t con_ip, const Bytes& direccion) {
  Bytes bytes = {estado, static_cast<std::uint8_t>(segundos & 0xFF), static_cast<std::uint8_t>(segundos >> 8), con_ip};
  bytes.insert(bytes.end(), direccion.begin(), direccion.end());
  return bytes;
}

Bytes negado_crudo(std::uint16_t pedido, std::uint8_t motivo, std::uint32_t segundos) {
  return Bytes{static_cast<std::uint8_t>(pedido & 0xFF),
               static_cast<std::uint8_t>(pedido >> 8),
               motivo,
               static_cast<std::uint8_t>(segundos & 0xFF),
               static_cast<std::uint8_t>((segundos >> 8) & 0xFF),
               static_cast<std::uint8_t>((segundos >> 16) & 0xFF),
               static_cast<std::uint8_t>(segundos >> 24)};
}

Bytes direccion_escrita(const char* texto) {
  return escrito(escribir_direccion, ip(texto));
}

}

TEST_CASE("AnotarIdaYVuelta") {
  const DirectorioAnotar mensaje = anotar_de_prueba();
  const Bytes bytes = cuerpo_de(mensaje);
  Bytes esperado(mensaje.clave.begin(), mensaje.clave.end());
  esperado.push_back(70);
  esperado.push_back(0);
  esperado.insert(esperado.end(), 70, 0x30);
  for (std::uint8_t i = 8; i >= 1; --i) {
    esperado.push_back(i);
  }
  const Bytes ficha = escrito(escribir_ficha_anotada, mensaje.ficha);
  esperado.insert(esperado.end(), ficha.begin(), ficha.end());
  CHECK(bytes == esperado);
  const auto leido = leido_como<DirectorioAnotar>(bytes);
  REQUIRE(leido);
  CHECK(leido->clave == mensaje.clave);
  CHECK(leido->firma == mensaje.firma);
  CHECK(leido->prueba_de_trabajo == 0x0102030405060708ULL);
  CHECK(leido->ficha.puerto == 7700);
  comparar(mensaje.ficha.ficha, leido->ficha.ficha);
  CHECK(bytes == anotar_crudo(0x04, 70));
}

TEST_CASE("AnotarConFirmaDeMasNoPasa") {
  for (const std::size_t largo : {0, 1, 7, 73, 200}) {
    CHECK(no_se_escribe_mensaje(anotar_de_prueba(largo)));
    CHECK_FALSE(leido_como<DirectorioAnotar>(anotar_crudo(0x04, largo)));
  }
  for (const std::size_t largo : {8, 72}) {
    CHECK_FALSE(no_se_escribe_mensaje(anotar_de_prueba(largo)));
    CHECK(leido_como<DirectorioAnotar>(anotar_crudo(0x04, largo)));
  }
}

TEST_CASE("AnotarClaveSinCuatroNoPasa") {
  for (const std::uint8_t primero : {std::uint8_t{0}, std::uint8_t{2}, std::uint8_t{3}, std::uint8_t{5}, std::uint8_t{255}}) {
    DirectorioAnotar mensaje = anotar_de_prueba();
    mensaje.clave[0] = primero;
    CHECK(no_se_escribe_mensaje(mensaje));
    CHECK_FALSE(leido_como<DirectorioAnotar>(anotar_crudo(primero, 70)));
  }
  DirectorioBaja baja;
  baja.clave[0] = 0x03;
  baja.firma.assign(70, 0x30);
  CHECK(no_se_escribe_mensaje(baja));
}

TEST_CASE("AnotarMasGrandeMide3689") {
  DirectorioAnotar mensaje = anotar_de_prueba(72);
  mensaje.ficha = anotada_maxima();
  const Bytes bytes = cuerpo_de(mensaje);
  CHECK(bytes.size() == 3689);
  CHECK(bytes.size() < ventrik::protocolo::kMaximoCuerpo);
  const auto leido = leido_como<DirectorioAnotar>(bytes);
  REQUIRE(leido);
  CHECK(cuerpo_de(*leido) == bytes);
  Bytes de_mas = bytes;
  de_mas.push_back(0);
  CHECK_FALSE(leido_como<DirectorioAnotar>(de_mas));
}

TEST_CASE("AnotadoEstadoFueraDeLista") {
  for (const std::uint8_t bueno : {std::uint8_t{1}, std::uint8_t{2}, std::uint8_t{3}}) {
    CHECK(leido_como<DirectorioAnotado>(anotado_crudo(bueno, 60, 0, {})));
  }
  for (const std::uint8_t malo : {std::uint8_t{0}, std::uint8_t{4}, std::uint8_t{255}}) {
    CHECK_FALSE(leido_como<DirectorioAnotado>(anotado_crudo(malo, 60, 0, {})));
    DirectorioAnotado mensaje;
    mensaje.estado = static_cast<EstadoDeAnotacion>(malo);
    mensaje.segundos_para_renovar = 60;
    CHECK(no_se_escribe_mensaje(mensaje));
  }
  DirectorioAnotado listado;
  listado.estado = EstadoDeAnotacion::listado;
  listado.segundos_para_renovar = 300;
  CHECK(cuerpo_de(listado) == Bytes{1, 0x2C, 0x01, 0});
}

TEST_CASE("AnotadoRenovarFueraDeTopeNoPasa") {
  for (const std::uint16_t malo : {std::uint16_t{0}, std::uint16_t{1}, std::uint16_t{59}, std::uint16_t{301}, std::uint16_t{65535}}) {
    CHECK_FALSE(leido_como<DirectorioAnotado>(anotado_crudo(1, malo, 0, {})));
    DirectorioAnotado mensaje;
    mensaje.estado = EstadoDeAnotacion::listado;
    mensaje.segundos_para_renovar = malo;
    CHECK(no_se_escribe_mensaje(mensaje));
  }
  for (const std::uint16_t bueno : {std::uint16_t{60}, std::uint16_t{61}, std::uint16_t{299}, std::uint16_t{300}}) {
    CHECK(leido_como<DirectorioAnotado>(anotado_crudo(1, bueno, 0, {})));
  }
}

TEST_CASE("AnotadoConIpPrivadaNoPasa") {
  DirectorioAnotado mensaje;
  mensaje.estado = EstadoDeAnotacion::listado;
  mensaje.segundos_para_renovar = 60;
  mensaje.ip_publica = ip("203.0.113.10:7700");
  const Bytes publica = cuerpo_de(mensaje);
  CHECK(publica.size() == 4 + 7);
  CHECK(publica == anotado_crudo(1, 60, 1, direccion_escrita("203.0.113.10:7700")));
  const auto leido = leido_como<DirectorioAnotado>(publica);
  REQUIRE(leido);
  REQUIRE(leido->ip_publica.has_value());
  CHECK(leido->ip_publica->puerto == 7700);
  for (const char* mala : {"192.168.1.5:7700", "10.0.0.1:7700", "127.0.0.1:7700", "100.64.0.1:7700",
                           "169.254.1.1:7700", "203.0.113.10:80", "[::1]:7700"}) {
    mensaje.ip_publica = ip(mala);
    CHECK(no_se_escribe_mensaje(mensaje));
    CHECK_FALSE(leido_como<DirectorioAnotado>(anotado_crudo(1, 60, 1, direccion_escrita(mala))));
  }
  CHECK_FALSE(leido_como<DirectorioAnotado>(anotado_crudo(1, 60, 2, direccion_escrita("203.0.113.10:7700"))));
  CHECK_FALSE(leido_como<DirectorioAnotado>(anotado_crudo(1, 60, 1, {})));
}

TEST_CASE("NegadoMotivoFueraDeLista") {
  DirectorioNegado mensaje;
  mensaje.pedido = TipoMensaje::directorio_anotar;
  mensaje.motivo = MotivoDirectorio::prueba_de_trabajo;
  mensaje.segundos_de_espera = 30;
  CHECK(cuerpo_de(mensaje) == Bytes{0x70, 0x00, 0x04, 0x1E, 0x00, 0x00, 0x00});
  const auto leido = leido_como<DirectorioNegado>(negado_crudo(112, 4, 30));
  REQUIRE(leido);
  CHECK(leido->pedido == TipoMensaje::directorio_anotar);
  CHECK(leido->motivo == MotivoDirectorio::prueba_de_trabajo);
  CHECK(leido->segundos_de_espera == 30);
  for (const std::uint8_t malo : {std::uint8_t{0}, std::uint8_t{15}, std::uint8_t{255}}) {
    CHECK_FALSE(leido_como<DirectorioNegado>(negado_crudo(112, malo, 30)));
    mensaje.motivo = static_cast<MotivoDirectorio>(malo);
    CHECK(no_se_escribe_mensaje(mensaje));
  }
  for (const std::uint8_t bueno : {std::uint8_t{1}, std::uint8_t{14}}) {
    CHECK(leido_como<DirectorioNegado>(negado_crudo(112, bueno, 0)));
  }
  CHECK(leido_como<DirectorioNegado>(negado_crudo(112, 1, 86400)));
  CHECK_FALSE(leido_como<DirectorioNegado>(negado_crudo(112, 1, 86401)));
  CHECK_FALSE(leido_como<DirectorioNegado>(negado_crudo(113, 1, 0)));
  CHECK_FALSE(leido_como<DirectorioNegado>(negado_crudo(9999, 1, 0)));
}

TEST_CASE("LoQueSeFirmaLlevaEtiquetaHuellaYDesafio") {
  const auto huella = huella_de(5);
  Bytes desafio(32);
  for (std::size_t i = 0; i < desafio.size(); ++i) {
    desafio[i] = static_cast<std::uint8_t>(0xA0 + i);
  }
  const std::string etiqueta = kEtiquetaDirectorio;
  Bytes esperado(etiqueta.begin(), etiqueta.end());
  esperado.insert(esperado.end(), huella.begin(), huella.end());
  esperado.insert(esperado.end(), desafio.begin(), desafio.end());
  const auto firmado = lo_que_se_firma(kEtiquetaDirectorio, huella, desafio);
  CHECK(firmado.size() == 85);
  CHECK(firmado == esperado);
  const auto de_baja = lo_que_se_firma(kEtiquetaBajaDirectorio, huella, desafio);
  CHECK(de_baja.size() == 90);
  CHECK(de_baja != firmado);
  CHECK(lo_que_se_firma(kEtiquetaComprobacion, huella, desafio).size() == 84);
  CHECK(lo_que_se_firma(kEtiquetaDirectorio, huella_de(6), desafio) != firmado);
}

TEST_CASE("LoQueSeFirmaConDesafioCortoQuedaVacio") {
  const auto huella = huella_de(5);
  for (const std::size_t largo : {0, 1, 31, 33, 64}) {
    CHECK(lo_que_se_firma(kEtiquetaDirectorio, huella, Bytes(largo, 1)).empty());
  }
  CHECK_FALSE(lo_que_se_firma(kEtiquetaDirectorio, huella, Bytes(32, 1)).empty());
}

TEST_CASE("PermitidoEnDirectorioPorLado") {
  const std::vector<TipoMensaje> del_directorio = {
      TipoMensaje::bienvenida, TipoMensaje::rechazo, TipoMensaje::ping, TipoMensaje::pong,
      TipoMensaje::relay_desafio, TipoMensaje::directorio_anotado, TipoMensaje::directorio_parte_de_lista,
      TipoMensaje::directorio_sin_cambios, TipoMensaje::directorio_reporte_recibido,
      TipoMensaje::directorio_estado_de_reportes, TipoMensaje::directorio_negado,
      TipoMensaje::relay_numero_de_prueba, TipoMensaje::relay_resultado_de_prueba};
  const std::vector<TipoMensaje> del_cliente = {
      TipoMensaje::hola, TipoMensaje::ping, TipoMensaje::pong, TipoMensaje::directorio_anotar,
      TipoMensaje::directorio_baja, TipoMensaje::directorio_pedir_lista, TipoMensaje::directorio_mandar_reporte,
      TipoMensaje::directorio_consultar_reportes, TipoMensaje::relay_pedir_prueba, TipoMensaje::relay_probar};
  for (std::uint16_t numero = 0; numero < 200; ++numero) {
    const TipoMensaje tipo = static_cast<TipoMensaje>(numero);
    const bool lo_manda_el_directorio = std::find(del_directorio.begin(), del_directorio.end(), tipo) != del_directorio.end();
    const bool lo_manda_el_cliente = std::find(del_cliente.begin(), del_cliente.end(), tipo) != del_cliente.end();
    CHECK(permitido_en_directorio(tipo, LadoDeDirectorio::directorio) == lo_manda_el_directorio);
    CHECK(permitido_en_directorio(tipo, LadoDeDirectorio::cliente) == lo_manda_el_cliente);
  }
  CHECK_FALSE(permitido_en_directorio(TipoMensaje::directorio_anotar, LadoDeDirectorio::directorio));
  CHECK_FALSE(permitido_en_directorio(TipoMensaje::directorio_anotado, LadoDeDirectorio::cliente));
  CHECK_FALSE(permitido_en_directorio(TipoMensaje::relay_anotar, LadoDeDirectorio::cliente));
}
