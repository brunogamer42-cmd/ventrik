#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <optional>
#include <string>
#include <vector>

#include <gsl/gsl>

#include <mbedtls/sha256.h>

#include "common/protocol/relay.h"
#include <doctest/doctest.h>

using namespace ventrik::protocolo;

TEST_CASE("Los formatos del relay tienen sus constantes y sus valores de fábrica") {
  CHECK(kPrimerByteTls == 0x16);
  CHECK(kSaludoPuente == 0xB1);
  CHECK(kSaludoDatos == 0xB2);
  CHECK(kSaludoPrueba == 0xB3);
  CHECK(kVersionSaludo == 1);
  CHECK(kBytesSaludoBinario == 34);
  CHECK(kBytesValorDeSaludo == 32);
  CHECK(kBytesNumeroDeVoz == 8);
  CHECK(kSinNumero == 0);
  CHECK(kMarcaRedLocal == std::array<std::uint8_t, 4>{'V', 'K', 'R', 'L'});
  CHECK(kVersionRedLocal == 1);
  CHECK(kBytesPreguntaRedLocal == 160);
  CHECK(kBytesNumeroRedLocal == 8);
  CHECK(kBytesDesafioRelay == 32);
  CHECK(kBytesTestigo == 32);
  CHECK(kBytesHuellaLenta == 32);
  CHECK(kDificultadMaxima == 24);
  CHECK(sizeof(kEtiquetaAnotarse) == 17);
  CHECK(std::string(kEtiquetaAnotarse) == "ventrik relay v1");
  CHECK(static_cast<int>(TipoDeControlUdp::testigo) == 1);
  CHECK(static_cast<int>(TipoDeControlUdp::prueba) == 5);
  CHECK(static_cast<int>(ResultadoDePrueba::anda) == 1);
  CHECK(static_cast<int>(ResultadoDePrueba::no_probado) == 6);
  CHECK(static_cast<int>(MotivoRelay::lleno) == 1);
  CHECK(static_cast<int>(MotivoRelay::no_permitido) == 8);
  CHECK(SaludoBinario{}.clase == ClaseDeSaludo::invalido);
  CHECK(ControlUdp{}.tipo == TipoDeControlUdp::aviso);
  CHECK(RelayPedirPrueba{}.tcp);
  CHECK(RelayPedirPrueba{}.udp);
  CHECK(RelayResultadoDePrueba{}.tcp == ResultadoDePrueba::no_probado);
  CHECK(RelayNegado{}.pedido == TipoMensaje::hola);
  CHECK(RelayNegado{}.motivo == MotivoRelay::no_permitido);
  CHECK(RelayDesafio::kTipo == TipoMensaje::relay_desafio);
  CHECK(RelayNegado::kTipo == TipoMensaje::relay_negado);
  CHECK(RelayAltaDeVoz::kTipo == TipoMensaje::relay_alta_de_voz);
  CHECK(RespuestaRedLocal{}.nombre.empty());
}

namespace {
using Bytes = std::vector<std::uint8_t>;

std::array<std::uint8_t, 32> lleno_de(std::uint8_t valor) {
  std::array<std::uint8_t, 32> bytes{};
  bytes.fill(valor);
  return bytes;
}

std::array<unsigned char, 32> resumen_de(const std::array<std::uint8_t, 32>& desafio,
                                         const ventrik::cifrado::Huella::Bytes& huella, std::uint64_t prueba) {
  std::vector<unsigned char> datos(desafio.begin(), desafio.end());
  datos.insert(datos.end(), huella.begin(), huella.end());
  for (int i = 0; i < 8; ++i) {
    datos.push_back(static_cast<unsigned char>(prueba >> (8 * i)));
  }
  std::array<unsigned char, 32> resumen{};
  mbedtls_sha256(datos.data(), datos.size(), resumen.data(), 0);
  return resumen;
}

std::size_t ceros_al_principio(const std::array<unsigned char, 32>& resumen) {
  std::size_t ceros = 0;
  for (const unsigned char byte : resumen) {
    for (int bit = 7; bit >= 0; --bit) {
      if ((byte >> bit) & 1) {
        return ceros;
      }
      ++ceros;
    }
  }
  return ceros;
}

RespuestaRedLocal respuesta_de_prueba() {
  RespuestaRedLocal respuesta;
  for (std::size_t i = 0; i < respuesta.numero.size(); ++i) {
    respuesta.numero[i] = static_cast<std::uint8_t>(i + 1);
  }
  respuesta.huella = lleno_de(0xAA);
  respuesta.puerto = 7700;
  respuesta.personas = 3;
  respuesta.tope = 20;
  respuesta.con_contrasena = true;
  respuesta.nombre = "Casa de Tano";
  return respuesta;
}
}

TEST_CASE("El primer byte dice la clase de conexión y el saludo binario tiene 34 bytes exactos") {
  for (int byte = 0; byte < 256; ++byte) {
    const auto clase = clase_de_saludo(static_cast<std::uint8_t>(byte));
    const ClaseDeSaludo esperada = byte == 0x16   ? ClaseDeSaludo::tls
                                   : byte == 0xB1 ? ClaseDeSaludo::puente
                                   : byte == 0xB2 ? ClaseDeSaludo::datos
                                   : byte == 0xB3 ? ClaseDeSaludo::prueba
                                   : byte == 0xB4 ? ClaseDeSaludo::comprobacion
                                                  : ClaseDeSaludo::invalido;
    CHECK(clase == esperada);
  }
  for (const auto& [clase, byte] : {std::make_pair(ClaseDeSaludo::puente, 0xB1), std::make_pair(ClaseDeSaludo::datos, 0xB2),
                                    std::make_pair(ClaseDeSaludo::prueba, 0xB3)}) {
    const auto armado = armar_saludo({clase, lleno_de(7)});
    Bytes esperado{static_cast<std::uint8_t>(byte), 1};
    esperado.insert(esperado.end(), 32, 7);
    CHECK(Bytes(armado.begin(), armado.end()) == esperado);
    const auto leido = leer_saludo(armado);
    REQUIRE(leido);
    CHECK(leido->clase == clase);
    CHECK(leido->valor == lleno_de(7));
  }
  CHECK(armar_saludo({ClaseDeSaludo::tls, lleno_de(7)}) == std::array<std::uint8_t, 34>{});
  CHECK(armar_saludo({ClaseDeSaludo::invalido, lleno_de(7)}) == std::array<std::uint8_t, 34>{});

  const auto bueno = armar_saludo({ClaseDeSaludo::puente, lleno_de(1)});
  const Bytes bytes(bueno.begin(), bueno.end());
  CHECK_FALSE(leer_saludo(gsl::span<const std::uint8_t>(bytes).first(33)));
  Bytes de_mas = bytes;
  de_mas.push_back(0);
  CHECK_FALSE(leer_saludo(de_mas));
  for (const std::uint8_t primero : std::initializer_list<std::uint8_t>{0x16, 0x00, 0xB0, 0xB4, 0xFF}) {
    Bytes otro = bytes;
    otro[0] = primero;
    CHECK_FALSE(leer_saludo(otro));
  }
  Bytes otra_version = bytes;
  otra_version[1] = 2;
  CHECK_FALSE(leer_saludo(otra_version));
  CHECK_FALSE(leer_saludo(Bytes{}));
}

TEST_CASE("La voz y el relay ponen un número de 8 bytes delante, y el control lleva 8 ceros") {
  Bytes salida{9, 9};
  CHECK_FALSE(poner_numero(0, Bytes{1}, salida));
  CHECK_FALSE(poner_numero(5, Bytes{}, salida));
  CHECK_FALSE(poner_numero(5, Bytes(kMaximoDatagrama + 1, 1), salida));
  CHECK(salida == Bytes{9, 9});
  REQUIRE(poner_numero(0x0102030405060708ull, Bytes{9}, salida));
  CHECK(salida == Bytes{8, 7, 6, 5, 4, 3, 2, 1, 9});
  const auto separado = separar_numero(salida);
  REQUIRE(separado);
  CHECK(separado->numero == 0x0102030405060708ull);
  CHECK(Bytes(separado->resto.begin(), separado->resto.end()) == Bytes{9});
  REQUIRE(poner_numero(1, Bytes(kMaximoDatagrama, 3), salida));
  CHECK(salida.size() == kMaximoDatagrama + 8);
  CHECK(separar_numero(salida));
  salida.push_back(3);
  CHECK_FALSE(separar_numero(salida));
  CHECK_FALSE(separar_numero(Bytes(8, 1)));
  CHECK_FALSE(separar_numero(Bytes(9, 0)));
  CHECK_FALSE(separar_numero(Bytes(kMaximoDatagrama + 8, 0)));
  Bytes cero_y_datos(41, 7);
  std::fill(cero_y_datos.begin(), cero_y_datos.begin() + 8, std::uint8_t{0});
  CHECK_FALSE(separar_numero(cero_y_datos));
  for (const std::size_t byte : {std::size_t{0}, std::size_t{7}}) {
    CAPTURE(byte);
    Bytes casi_cero(9, 0);
    casi_cero[byte] = 1;
    const auto separado_casi = separar_numero(casi_cero);
    REQUIRE(separado_casi);
    CHECK(separado_casi->numero == (std::uint64_t{1} << (8 * byte)));
    CHECK(separado_casi->numero != kSinNumero);
    CHECK(separado_casi->resto.size() == 1);
  }

  for (std::uint8_t tipo = 1; tipo <= 5; ++tipo) {
    const ControlUdp control{static_cast<TipoDeControlUdp>(tipo), lleno_de(static_cast<std::uint8_t>(tipo + 10))};
    const Bytes armado = armar_control_udp(control);
    Bytes esperado(8, 0);
    esperado.push_back(tipo);
    if (tipo != 4) {
      esperado.insert(esperado.end(), 32, static_cast<std::uint8_t>(tipo + 10));
    }
    CHECK(armado == esperado);
    CHECK_FALSE(separar_numero(armado));
    const auto leido = leer_control_udp(armado);
    REQUIRE(leido);
    CHECK(leido->tipo == control.tipo);
    CHECK(leido->valor == (tipo == 4 ? lleno_de(0) : control.valor));
    CHECK_FALSE(leer_control_udp(gsl::span<const std::uint8_t>(armado).first(armado.size() - 1)));
    Bytes de_mas = armado;
    de_mas.push_back(0);
    CHECK_FALSE(leer_control_udp(de_mas));
    Bytes con_numero = armado;
    con_numero[3] = 1;
    CHECK_FALSE(leer_control_udp(con_numero));
  }
  CHECK(armar_control_udp({static_cast<TipoDeControlUdp>(0), {}}).empty());
  CHECK(armar_control_udp({static_cast<TipoDeControlUdp>(6), {}}).empty());
  Bytes tipo_raro(41, 0);
  tipo_raro[8] = 6;
  CHECK_FALSE(leer_control_udp(tipo_raro));
  tipo_raro[8] = 0;
  CHECK_FALSE(leer_control_udp(tipo_raro));
  Bytes aviso_largo(41, 0);
  aviso_largo[8] = 4;
  CHECK_FALSE(leer_control_udp(aviso_largo));
  Bytes testigo_corto(9, 0);
  testigo_corto[8] = 1;
  CHECK_FALSE(leer_control_udp(testigo_corto));
}

TEST_CASE("La pregunta de la red local mide 160 bytes y la respuesta nunca la supera") {
  PreguntaRedLocal pregunta;
  pregunta.numero = {1, 2, 3, 4, 5, 6, 7, 8};
  const auto armada = armar_pregunta(pregunta);
  Bytes esperada{'V', 'K', 'R', 'L', 1, 1, 1, 2, 3, 4, 5, 6, 7, 8};
  esperada.resize(160, 0);
  CHECK(Bytes(armada.begin(), armada.end()) == esperada);
  const auto leida = leer_pregunta(armada);
  REQUIRE(leida);
  CHECK(leida->numero == pregunta.numero);
  for (const std::size_t lugar : std::initializer_list<std::size_t>{0, 3, 4, 5, 14, 100, 159}) {
    Bytes rota = esperada;
    rota[lugar] = static_cast<std::uint8_t>(rota[lugar] + 1);
    CHECK_FALSE(leer_pregunta(rota));
  }
  CHECK_FALSE(leer_pregunta(gsl::span<const std::uint8_t>(esperada).first(159)));
  Bytes larga = esperada;
  larga.push_back(0);
  CHECK_FALSE(leer_pregunta(larga));

  const auto respuesta = respuesta_de_prueba();
  const Bytes armada_respuesta = armar_respuesta(respuesta);
  Bytes esperada_respuesta{'V', 'K', 'R', 'L', 1, 2, 1, 2, 3, 4, 5, 6, 7, 8};
  esperada_respuesta.insert(esperada_respuesta.end(), 32, 0xAA);
  esperada_respuesta.insert(esperada_respuesta.end(), {0x14, 0x1E, 3, 0, 20, 0, 1, 12, 0});
  const std::string nombre = "Casa de Tano";
  esperada_respuesta.insert(esperada_respuesta.end(), nombre.begin(), nombre.end());
  CHECK(armada_respuesta == esperada_respuesta);
  const auto leida_respuesta = leer_respuesta(armada_respuesta);
  REQUIRE(leida_respuesta);
  CHECK(leida_respuesta->numero == respuesta.numero);
  CHECK(leida_respuesta->huella == respuesta.huella);
  CHECK(leida_respuesta->puerto == 7700);
  CHECK(leida_respuesta->personas == 3);
  CHECK(leida_respuesta->tope == 20);
  CHECK(leida_respuesta->con_contrasena);
  CHECK_FALSE(leida_respuesta->solo_con_invitacion);
  CHECK(leida_respuesta->nombre == nombre);

  auto con_invitacion = respuesta;
  con_invitacion.con_contrasena = false;
  con_invitacion.solo_con_invitacion = true;
  const Bytes solo_invitacion = armar_respuesta(con_invitacion);
  REQUIRE_FALSE(solo_invitacion.empty());
  CHECK(solo_invitacion[52] == 2);
  CHECK(leer_respuesta(solo_invitacion)->solo_con_invitacion);

  auto largo = respuesta;
  largo.nombre.clear();
  for (int i = 0; i < 32; ++i) {
    largo.nombre += "\xC3\xB1";
  }
  REQUIRE(largo.nombre.size() == 64);
  const Bytes mas_larga = armar_respuesta(largo);
  REQUIRE_FALSE(mas_larga.empty());
  CHECK(mas_larga.size() <= kBytesPreguntaRedLocal);
  CHECK(leer_respuesta(mas_larga));

  auto puerto_bajo = respuesta;
  puerto_bajo.puerto = 1023;
  CHECK(armar_respuesta(puerto_bajo).empty());
  auto nombre_malo = respuesta;
  nombre_malo.nombre = " Casa";
  CHECK(armar_respuesta(nombre_malo).empty());
  nombre_malo.nombre.clear();
  CHECK(armar_respuesta(nombre_malo).empty());
  nombre_malo.nombre = std::string(65, 'n');
  CHECK(armar_respuesta(nombre_malo).empty());

  for (const auto& [lugar, valor] : {std::make_pair(0, 0x58), std::make_pair(4, 2), std::make_pair(5, 1),
                                     std::make_pair(47, 3), std::make_pair(52, 4), std::make_pair(52, 0x81),
                                     std::make_pair(55, 0x20)}) {
    Bytes rota = esperada_respuesta;
    rota[static_cast<std::size_t>(lugar)] = static_cast<std::uint8_t>(valor);
    CHECK_FALSE(leer_respuesta(rota));
  }
  Bytes de_mas = esperada_respuesta;
  de_mas.push_back('x');
  CHECK_FALSE(leer_respuesta(de_mas));
  CHECK_FALSE(leer_respuesta(gsl::span<const std::uint8_t>(esperada_respuesta).first(esperada_respuesta.size() - 1)));
  Bytes enorme = mas_larga;
  enorme.resize(161, 0);
  CHECK_FALSE(leer_respuesta(enorme));
}

TEST_CASE("Lo que firma el servidor para anotarse lleva la etiqueta, la huella del relay y el desafío") {
  const auto huella = lleno_de(0x55);
  const auto desafio = lleno_de(0x66);
  const Bytes firmado = lo_que_firma_el_servidor(huella, desafio);
  Bytes esperado{'v', 'e', 'n', 't', 'r', 'i', 'k', ' ', 'r', 'e', 'l', 'a', 'y', ' ', 'v', '1'};
  esperado.insert(esperado.end(), 32, 0x55);
  esperado.insert(esperado.end(), 32, 0x66);
  CHECK(firmado == esperado);
  CHECK(lo_que_firma_el_servidor(huella, Bytes(31, 0x66)).empty());
  CHECK(lo_que_firma_el_servidor(huella, Bytes(33, 0x66)).empty());
  CHECK(lo_que_firma_el_servidor(huella, Bytes{}).empty());
}

TEST_CASE("La prueba de trabajo vale si el SHA-256 empieza con tantos bits en cero como pide la dificultad") {
  const auto desafio = lleno_de(0x21);
  const auto huella = lleno_de(0x42);
  std::size_t con_ocho = 0;
  for (std::uint64_t prueba = 0; prueba < 3000; ++prueba) {
    const std::size_t ceros = ceros_al_principio(resumen_de(desafio, huella, prueba));
    for (const std::uint8_t dificultad : std::initializer_list<std::uint8_t>{0, 1, 2, 3, 7, 8, 9, 12, 16, 24}) {
      CHECK(prueba_de_trabajo_valida(desafio, huella, prueba, dificultad) == (ceros >= dificultad));
    }
    CHECK_FALSE(prueba_de_trabajo_valida(desafio, huella, prueba, 25));
    CHECK_FALSE(prueba_de_trabajo_valida(gsl::span<const std::uint8_t>(desafio).first(31), huella, prueba, 0));
    if (ceros >= 8) {
      ++con_ocho;
    }
  }
  CHECK(con_ocho > 0);
  CHECK(prueba_de_trabajo_valida(desafio, huella, 12345, 0));
}

TEST_CASE("Cada lado de las consultas del relay tiene su lista cerrada de mensajes") {
  using T = TipoMensaje;
  const std::vector<T> relay_siempre = {T::rechazo, T::ping, T::pong, T::relay_ip, T::relay_negado};
  const std::vector<T> relay_anotado = {T::relay_persona_nueva, T::relay_testigo};
  const std::vector<T> relay_sin_anotar = {T::bienvenida,           T::relay_desafio,
                                           T::relay_anotado,        T::relay_numero_de_prueba,
                                           T::relay_resultado_de_prueba, T::relay_codigo};
  const std::vector<T> servidor = {T::ping,
                                   T::pong,
                                   T::relay_admitida, T::relay_cortar,
                                   T::relay_alta_de_voz, T::relay_baja_de_voz,
                                   T::relay_anotar_codigo, T::relay_quitar_codigo,
                                   T::relay_pedir_ip};
  const std::vector<T> programa = {T::hola,           T::ping,        T::pong,
                                   T::relay_pedir_ip, T::relay_pedir_prueba, T::relay_probar,
                                   T::relay_buscar_codigo, T::relay_anotar};
  const auto esta = [](const std::vector<T>& lista, T tipo) {
    return std::find(lista.begin(), lista.end(), tipo) != lista.end();
  };
  for (int numero = 0; numero <= 120; ++numero) {
    const auto tipo = static_cast<T>(numero);
    CAPTURE(numero);
    CHECK(permitido_en_consultas(tipo, LadoDeConsulta::relay, true) ==
          (esta(relay_siempre, tipo) || esta(relay_anotado, tipo)));
    CHECK(permitido_en_consultas(tipo, LadoDeConsulta::relay, false) ==
          (esta(relay_siempre, tipo) || esta(relay_sin_anotar, tipo)));
    CHECK(permitido_en_consultas(tipo, LadoDeConsulta::servidor, true) == esta(servidor, tipo));
    CHECK(permitido_en_consultas(tipo, LadoDeConsulta::servidor, false) == (tipo == T::relay_anotar));
    CHECK(permitido_en_consultas(tipo, LadoDeConsulta::programa, false) == esta(programa, tipo));
    CHECK_FALSE(permitido_en_consultas(tipo, LadoDeConsulta::programa, true));
    CHECK_FALSE(permitido_en_consultas(tipo, static_cast<LadoDeConsulta>(3), false));
    CHECK_FALSE(permitido_en_consultas(tipo, static_cast<LadoDeConsulta>(3), true));
  }
  CHECK_FALSE(permitido_en_consultas(T::relay_anotar, LadoDeConsulta::servidor, true));
  CHECK(permitido_en_consultas(T::relay_anotar, LadoDeConsulta::servidor, false));
  CHECK(permitido_en_consultas(T::relay_anotar, LadoDeConsulta::programa, false));
  CHECK(permitido_en_consultas(T::relay_anotado, LadoDeConsulta::relay, false));
  CHECK_FALSE(permitido_en_consultas(T::relay_anotado, LadoDeConsulta::relay, true));
  CHECK_FALSE(permitido_en_consultas(T::hola, LadoDeConsulta::servidor, true));
  CHECK_FALSE(permitido_en_consultas(T::bienvenida, LadoDeConsulta::relay, true));
  CHECK_FALSE(permitido_en_consultas(T::relay_desafio, LadoDeConsulta::relay, true));
}

namespace {
template <typename Mensaje>
Bytes en_bytes(const Mensaje& mensaje) {
  Escritor escritor;
  escribir(escritor, mensaje);
  REQUIRE(escritor.ok());
  return escritor.datos();
}

template <typename Mensaje>
bool se_escribe(const Mensaje& mensaje) {
  Escritor escritor;
  escribir(escritor, mensaje);
  return escritor.ok();
}

template <typename Mensaje>
Bytes ida_y_vuelta(const Mensaje& mensaje) {
  const Bytes bytes = en_bytes(mensaje);
  const auto leido = leer_mensaje<Mensaje>(bytes);
  REQUIRE(leido);
  CHECK(en_bytes(*leido) == bytes);
  for (std::size_t largo = 0; largo < bytes.size(); ++largo) {
    CHECK_FALSE(leer_mensaje<Mensaje>(gsl::span<const std::uint8_t>(bytes).first(largo)));
  }
  Bytes de_mas = bytes;
  de_mas.push_back(0);
  CHECK_FALSE(leer_mensaje<Mensaje>(de_mas));
  std::vector<std::uint8_t> marco;
  CHECK(armar_mensaje(mensaje, marco));
  return bytes;
}

ventrik::red::Direccion direccion_de_prueba() {
  ventrik::red::Direccion direccion;
  direccion.ipv4 = 0x01020304;
  direccion.puerto = 7700;
  return direccion;
}

Bytes con(Bytes bytes, std::initializer_list<std::uint8_t> cola) {
  bytes.insert(bytes.end(), cola.begin(), cola.end());
  return bytes;
}

Bytes de_direccion(const ventrik::red::Direccion& direccion) {
  Escritor escritor;
  escribir_direccion(escritor, direccion);
  REQUIRE(escritor.ok());
  return escritor.datos();
}
}

TEST_CASE("Los mensajes de consultas del relay tienen bytes fijos y van y vuelven") {
  RelayDesafio desafio;
  desafio.desafio = lleno_de(1);
  desafio.dificultad = 20;
  CHECK(ida_y_vuelta(desafio) == con(Bytes(32, 1), {20}));
  desafio.dificultad = kDificultadMaxima;
  ida_y_vuelta(desafio);
  desafio.dificultad = 25;
  CHECK_FALSE(se_escribe(desafio));
  CHECK_FALSE(leer_mensaje<RelayDesafio>(con(Bytes(32, 1), {25})));

  RelayAnotar anotar;
  anotar.clave.fill(9);
  anotar.clave[0] = 0x04;
  anotar.firma = {1, 2, 3};
  anotar.prueba_de_trabajo = 0x0102030405060708ull;
  Bytes anotar_bytes(anotar.clave.begin(), anotar.clave.end());
  anotar_bytes = con(anotar_bytes, {3, 0, 1, 2, 3, 8, 7, 6, 5, 4, 3, 2, 1});
  CHECK(ida_y_vuelta(anotar) == anotar_bytes);
  anotar.firma.assign(kMaximoFirma, 5);
  ida_y_vuelta(anotar);
  auto sin_punto = anotar;
  sin_punto.clave[0] = 0x02;
  CHECK_FALSE(se_escribe(sin_punto));
  Bytes sin_punto_bytes = anotar_bytes;
  sin_punto_bytes[0] = 0x02;
  CHECK_FALSE(leer_mensaje<RelayAnotar>(sin_punto_bytes));
  auto sin_firma = anotar;
  sin_firma.firma.clear();
  CHECK_FALSE(se_escribe(sin_firma));
  sin_firma.firma.assign(kMaximoFirma + 1, 5);
  CHECK_FALSE(se_escribe(sin_firma));
  Bytes firma_vacia(anotar.clave.begin(), anotar.clave.end());
  CHECK_FALSE(leer_mensaje<RelayAnotar>(con(firma_vacia, {0, 0, 8, 7, 6, 5, 4, 3, 2, 1})));

  RelayAnotado anotado;
  anotado.tope_personas = 0x0102;
  anotado.tope_bytes_por_segundo = 0x03040506;
  anotado.cuota_diaria = 7;
  anotado.ip_publica = direccion_de_prueba();
  const Bytes anotado_bytes = en_bytes(anotado);
  Bytes anotado_esperado{2, 1, 6, 5, 4, 3, 7, 0, 0, 0, 0, 0, 0, 0};
  const Bytes direccion = de_direccion(direccion_de_prueba());
  anotado_esperado.insert(anotado_esperado.end(), direccion.begin(), direccion.end());
  CHECK(anotado_bytes == anotado_esperado);
  ida_y_vuelta(anotado);
  auto ipv6 = anotado;
  ipv6.ip_publica.familia = ventrik::red::Familia::ipv6;
  ipv6.ip_publica.ipv6[15] = 1;
  ida_y_vuelta(ipv6);
  ipv6.ip_publica.zona = 3;
  CHECK_FALSE(se_escribe(ipv6));

  RelayPersonaNueva nueva;
  nueva.pase = lleno_de(4);
  nueva.ip = direccion_de_prueba();
  Bytes nueva_esperada(32, 4);
  nueva_esperada.insert(nueva_esperada.end(), direccion.begin(), direccion.end());
  CHECK(ida_y_vuelta(nueva) == nueva_esperada);

  RelayAdmitida admitida;
  admitida.pase = lleno_de(5);
  CHECK(ida_y_vuelta(admitida) == Bytes(32, 5));

  RelayCortar cortar;
  cortar.ip = direccion_de_prueba();
  cortar.segundos = 600;
  CHECK(ida_y_vuelta(cortar) == con(direccion, {0x58, 0x02, 0, 0}));

  RelayTestigo testigo;
  testigo.testigo = lleno_de(6);
  CHECK(ida_y_vuelta(testigo) == Bytes(32, 6));

  RelayAltaDeVoz alta;
  alta.pase = lleno_de(7);
  alta.numero = 1;
  CHECK(ida_y_vuelta(alta) == con(Bytes(32, 7), {1, 0, 0, 0, 0, 0, 0, 0}));
  alta.numero = 0;
  CHECK_FALSE(se_escribe(alta));
  CHECK_FALSE(leer_mensaje<RelayAltaDeVoz>(con(Bytes(32, 7), {0, 0, 0, 0, 0, 0, 0, 0})));

  CHECK(ida_y_vuelta(RelayBajaDeVoz{0x0102030405060708ull}) == Bytes{8, 7, 6, 5, 4, 3, 2, 1});
  CHECK_FALSE(se_escribe(RelayBajaDeVoz{0}));
  CHECK_FALSE(leer_mensaje<RelayBajaDeVoz>(Bytes(8, 0)));

  CHECK(en_bytes(RelayPedirIp{}).empty());
  CHECK(leer_mensaje<RelayPedirIp>(Bytes{}));
  CHECK_FALSE(leer_mensaje<RelayPedirIp>(Bytes{0}));
  CHECK(en_bytes(RelayProbar{}).empty());
  CHECK(leer_mensaje<RelayProbar>(Bytes{}));
  CHECK_FALSE(leer_mensaje<RelayProbar>(Bytes{0}));

  CHECK(ida_y_vuelta(RelayIp{direccion_de_prueba()}) == direccion);

  CHECK(ida_y_vuelta(RelayPedirPrueba{7700, true, false}) == Bytes{0x14, 0x1E, 1, 0});
  CHECK(ida_y_vuelta(RelayPedirPrueba{1024, false, true}) == Bytes{0, 4, 0, 1});
  ida_y_vuelta(RelayPedirPrueba{65535, true, true});
  CHECK_FALSE(se_escribe(RelayPedirPrueba{1023, true, true}));
  CHECK_FALSE(se_escribe(RelayPedirPrueba{7700, false, false}));
  CHECK_FALSE(leer_mensaje<RelayPedirPrueba>(Bytes{0xFF, 0x03, 1, 1}));
  CHECK_FALSE(leer_mensaje<RelayPedirPrueba>(Bytes{0x14, 0x1E, 0, 0}));
  CHECK_FALSE(leer_mensaje<RelayPedirPrueba>(Bytes{0x14, 0x1E, 2, 0}));

  RelayNumeroDePrueba numero;
  numero.numero = lleno_de(8);
  CHECK(ida_y_vuelta(numero) == Bytes(32, 8));

  CHECK(ida_y_vuelta(RelayResultadoDePrueba{ResultadoDePrueba::anda, ResultadoDePrueba::no_probado}) == Bytes{1, 6});
  for (std::uint8_t tcp = 1; tcp <= 6; ++tcp) {
    CHECK(leer_mensaje<RelayResultadoDePrueba>(Bytes{tcp, 3}));
  }
  for (const std::uint8_t malo : std::initializer_list<std::uint8_t>{0, 7, 255}) {
    CHECK_FALSE(leer_mensaje<RelayResultadoDePrueba>(Bytes{malo, 1}));
    CHECK_FALSE(leer_mensaje<RelayResultadoDePrueba>(Bytes{1, malo}));
    CHECK_FALSE(se_escribe(RelayResultadoDePrueba{static_cast<ResultadoDePrueba>(malo), ResultadoDePrueba::anda}));
    CHECK_FALSE(se_escribe(RelayResultadoDePrueba{ResultadoDePrueba::anda, static_cast<ResultadoDePrueba>(malo)}));
  }

  RelayAnotarCodigo anotar_codigo;
  anotar_codigo.huella_lenta = lleno_de(9);
  anotar_codigo.vence_ms = 0x10;
  anotar_codigo.prueba = lleno_de(13);
  Bytes bytes_anotar = con(Bytes(32, 9), {0x10, 0, 0, 0, 0, 0, 0, 0});
  bytes_anotar.insert(bytes_anotar.end(), 32, 13);
  CHECK(ida_y_vuelta(anotar_codigo) == bytes_anotar);
  RelayQuitarCodigo quitar;
  quitar.huella_lenta = lleno_de(10);
  CHECK(ida_y_vuelta(quitar) == Bytes(32, 10));
  RelayBuscarCodigo buscar;
  buscar.huella_lenta = lleno_de(11);
  CHECK(ida_y_vuelta(buscar) == Bytes(32, 11));
  RelayCodigo codigo;
  codigo.huella_servidor = lleno_de(12);
  codigo.prueba = lleno_de(14);
  Bytes bytes_codigo = Bytes(32, 12);
  bytes_codigo.insert(bytes_codigo.end(), 32, 14);
  CHECK(ida_y_vuelta(codigo) == bytes_codigo);

  CHECK(ida_y_vuelta(RelayNegado{TipoMensaje::relay_anotar, MotivoRelay::prueba_de_trabajo}) == Bytes{0x5D, 0, 5});
  for (std::uint8_t motivo = 1; motivo <= 8; ++motivo) {
    CHECK(leer_mensaje<RelayNegado>(Bytes{0x6D, 0, motivo}));
  }
  CHECK(leer_mensaje<RelayNegado>(Bytes{1, 0, 1}));
  CHECK(leer_mensaje<RelayNegado>(Bytes{0x67, 0, 6}));
  CHECK_FALSE(leer_mensaje<RelayNegado>(Bytes{0x5D, 0, 0}));
  CHECK_FALSE(leer_mensaje<RelayNegado>(Bytes{0x5D, 0, 9}));
  CHECK_FALSE(leer_mensaje<RelayNegado>(Bytes{10, 0, 1}));
  CHECK_FALSE(leer_mensaje<RelayNegado>(Bytes{0x5C, 0, 1}));
  CHECK_FALSE(leer_mensaje<RelayNegado>(Bytes{0x6F, 0, 1}));
  CHECK_FALSE(se_escribe(RelayNegado{TipoMensaje::presentarse, MotivoRelay::lleno}));
  CHECK_FALSE(se_escribe(RelayNegado{TipoMensaje::relay_negado, MotivoRelay::lleno}));
  CHECK_FALSE(se_escribe(RelayNegado{TipoMensaje::relay_anotar, static_cast<MotivoRelay>(9)}));
}

TEST_CASE("Filtro6660 la prueba lenta mide 32 bytes y viaja al anotar y al encontrar un código") {
  static_assert(kBytesPruebaLenta == 32, "prueba lenta de 32 bytes");
  RelayAnotarCodigo anotar;
  RelayCodigo codigo;
  CHECK(anotar.prueba.size() == kBytesPruebaLenta);
  CHECK(codigo.prueba.size() == kBytesPruebaLenta);
  CHECK(std::all_of(anotar.prueba.begin(), anotar.prueba.end(), [](std::uint8_t b) { return b == 0; }));
  CHECK(std::all_of(codigo.prueba.begin(), codigo.prueba.end(), [](std::uint8_t b) { return b == 0; }));
}

TEST_CASE("Filtro6661 anotar lleva 72 bytes y el código encontrado 64, y otro largo se rechaza") {
  RelayAnotarCodigo anotar;
  anotar.huella_lenta = lleno_de(1);
  anotar.vence_ms = 0x0102030405060708u;
  anotar.prueba = lleno_de(2);
  const Bytes anotado = ida_y_vuelta(anotar);
  REQUIRE(anotado.size() == 72);
  CHECK(Bytes(anotado.begin() + 40, anotado.end()) == Bytes(32, 2));
  const auto anotado_leido = leer_mensaje<RelayAnotarCodigo>(anotado);
  REQUIRE(anotado_leido);
  CHECK(anotado_leido->prueba == anotar.prueba);
  CHECK(anotado_leido->vence_ms == anotar.vence_ms);
  RelayCodigo codigo;
  codigo.huella_servidor = lleno_de(3);
  codigo.prueba = lleno_de(4);
  const Bytes hallado = ida_y_vuelta(codigo);
  REQUIRE(hallado.size() == 64);
  const auto hallado_leido = leer_mensaje<RelayCodigo>(hallado);
  REQUIRE(hallado_leido);
  CHECK(hallado_leido->huella_servidor == codigo.huella_servidor);
  CHECK(hallado_leido->prueba == codigo.prueba);
  CHECK_FALSE(leer_mensaje<RelayAnotarCodigo>(Bytes(40, 1)));
  CHECK_FALSE(leer_mensaje<RelayCodigo>(Bytes(32, 3)));
}
