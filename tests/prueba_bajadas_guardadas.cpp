#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include <doctest/doctest.h>

#include "client/guardados.h"
#include "guardados_de_prueba.h"

using ventrik::cifrado::Huella;
using ventrik::cliente::armar_guardados;
using ventrik::cliente::bajada_de;
using ventrik::cliente::BajadaRecordada;
using ventrik::cliente::Guardados;
using ventrik::cliente::kMaximoBajadasRecordadas;
using ventrik::cliente::kMaximoBytesRuta;
using ventrik::cliente::LecturaGuardados;
using ventrik::cliente::leer_guardados;
using ventrik::cliente::olvidar_bajada;
using ventrik::cliente::recordar_bajada;
using ventrik::cliente::ServidorGuardado;

namespace {
ServidorGuardado un_servidor(std::uint32_t ip, std::uint8_t huella) {
  ServidorGuardado guardado;
  guardado.direccion = {ip, 7700};
  guardado.huella.fill(huella);
  guardado.nombre = "Tano";
  guardado.nombre_canal = "General";
  return guardado;
}

BajadaRecordada una_bajada(std::uint16_t cual, std::string ruta = "C:\\Users\\Tano\\Downloads\\Ventrik\\foto.jpg") {
  BajadaRecordada bajada;
  bajada.archivo[0] = static_cast<std::uint8_t>(cual & 0xFF);
  bajada.archivo[1] = static_cast<std::uint8_t>(cual >> 8);
  bajada.archivo[15] = 1;
  bajada.tamano = 1000u + cual;
  bajada.huella.fill(static_cast<std::uint8_t>(cual & 0xFF));
  bajada.huella[31] = 7;
  bajada.ruta = std::move(ruta);
  return bajada;
}

BajadaRecordada puesta(std::uint16_t cual, const ServidorGuardado& servidor) {
  BajadaRecordada bajada = una_bajada(cual);
  bajada.servidor = servidor.direccion;
  bajada.huella_servidor = servidor.huella;
  return bajada;
}

LecturaGuardados leer(const std::vector<std::uint8_t>& bytes) {
  Guardados guardados;
  return leer_guardados(bytes, guardados);
}
}

TEST_CASE("programa.dat versión 11 recuerda los archivos bajados, y uno de la 10 se lee sin ellos") {
  Guardados guardados;
  guardados.nombre = "Tano";
  guardados.servidores = {un_servidor(0xC0A80099, 0xAB), un_servidor(0x0A000001, 0xCD)};
  const ServidorGuardado primero = guardados.servidores[0];
  const ServidorGuardado segundo = guardados.servidores[1];
  REQUIRE(recordar_bajada(guardados, primero, una_bajada(1)));
  REQUIRE(recordar_bajada(guardados, primero, una_bajada(2, "D:\\Bajadas\\Ñandú.pdf")));
  REQUIRE(recordar_bajada(guardados, segundo, una_bajada(1)));
  REQUIRE(guardados.bajadas.size() == 3u);
  const auto bytes = armar_guardados(guardados);
  REQUIRE_FALSE(bytes.empty());
  CHECK(bytes[4] == 14);
  Guardados leidos;
  REQUIRE(leer_guardados(bytes, leidos) == LecturaGuardados::leidos);
  CHECK(armar_guardados(leidos) == bytes);
  REQUIRE(leidos.bajadas.size() == 3u);
  for (std::size_t i = 0; i < 3; ++i) {
    CHECK(leidos.bajadas[i].servidor == guardados.bajadas[i].servidor);
    CHECK(leidos.bajadas[i].huella_servidor == guardados.bajadas[i].huella_servidor);
    CHECK(leidos.bajadas[i].archivo == guardados.bajadas[i].archivo);
    CHECK(leidos.bajadas[i].tamano == guardados.bajadas[i].tamano);
    CHECK(leidos.bajadas[i].huella == guardados.bajadas[i].huella);
    CHECK(leidos.bajadas[i].ruta == guardados.bajadas[i].ruta);
  }
  CHECK(leidos.bajadas[0].servidor == primero.direccion);
  CHECK(leidos.bajadas[0].huella_servidor == primero.huella);
  CHECK(leidos.bajadas[1].ruta == "D:\\Bajadas\\Ñandú.pdf");
  CHECK(leidos.bajadas[2].servidor == segundo.direccion);
  CHECK(leidos.bajadas[2].huella_servidor == segundo.huella);

  Guardados sin;
  sin.servidores = {primero};
  const auto actual = armar_guardados(sin);
  const auto de_la_11 = prueba::a_la_11(actual);
  REQUIRE(de_la_11.size() > 2);
  CHECK(de_la_11[de_la_11.size() - 2] == 0);
  CHECK(de_la_11.back() == 0);
  Guardados de_la_11_leido;
  REQUIRE(leer_guardados(de_la_11, de_la_11_leido) == LecturaGuardados::leidos);
  CHECK(armar_guardados(de_la_11_leido) == actual);
  auto de_la_10 = de_la_11;
  de_la_10[4] = 10;
  de_la_10.resize(de_la_10.size() - 2);
  Guardados viejo;
  REQUIRE(leer_guardados(de_la_10, viejo) == LecturaGuardados::leidos);
  CHECK(viejo.bajadas.empty());
  CHECK(armar_guardados(viejo) == actual);
  auto de_la_10_con_cola = de_la_11;
  de_la_10_con_cola[4] = 10;
  CHECK(leer(de_la_10_con_cola) == LecturaGuardados::danados);
}

TEST_CASE("una bajada recordada es del servidor que la dio: se reemplaza al bajarla de nuevo, se olvida, y hay hasta 256") {
  Guardados guardados;
  guardados.servidores = {un_servidor(0xC0A80099, 0xAB)};
  const ServidorGuardado tano = guardados.servidores[0];
  const auto archivo = una_bajada(5).archivo;
  CHECK(bajada_de(guardados, tano, archivo) == nullptr);
  CHECK(recordar_bajada(guardados, tano, una_bajada(5)));
  const BajadaRecordada* hallada = bajada_de(guardados, tano, archivo);
  REQUIRE(hallada != nullptr);
  CHECK(hallada->ruta == una_bajada(5).ruta);
  CHECK(hallada->tamano == una_bajada(5).tamano);
  CHECK(hallada->huella == una_bajada(5).huella);
  CHECK(hallada->servidor == tano.direccion);
  CHECK(hallada->huella_servidor == tano.huella);
  CHECK_FALSE(recordar_bajada(guardados, tano, una_bajada(5)));
  CHECK(guardados.bajadas.size() == 1u);
  const std::string otra_ruta = "C:\\Users\\Tano\\Downloads\\Ventrik\\foto (2).jpg";
  CHECK(recordar_bajada(guardados, tano, una_bajada(5, otra_ruta)));
  REQUIRE(guardados.bajadas.size() == 1u);
  REQUIRE(bajada_de(guardados, tano, archivo) != nullptr);
  CHECK(bajada_de(guardados, tano, archivo)->ruta == otra_ruta);

  CHECK(bajada_de(guardados, un_servidor(0xC0A80099, 0x11), archivo) == nullptr);
  CHECK(bajada_de(guardados, un_servidor(0x0A000001, 0xAB), archivo) == nullptr);
  ServidorGuardado cambiado = tano;
  cambiado.atras = {tano.huella};
  cambiado.huella.fill(0x22);
  CHECK(bajada_de(guardados, cambiado, archivo) != nullptr);
  CHECK(bajada_de(guardados, tano, una_bajada(6).archivo) == nullptr);

  CHECK_FALSE(olvidar_bajada(guardados, un_servidor(0x0A000001, 0xAB), archivo));
  CHECK(guardados.bajadas.size() == 1u);
  CHECK(olvidar_bajada(guardados, tano, archivo));
  CHECK(guardados.bajadas.empty());
  CHECK_FALSE(olvidar_bajada(guardados, tano, archivo));

  bool todas = true;
  for (std::uint16_t i = 0; i <= kMaximoBajadasRecordadas; ++i) {
    todas = recordar_bajada(guardados, tano, una_bajada(i)) && todas;
  }
  CHECK(todas);
  CHECK(guardados.bajadas.size() == kMaximoBajadasRecordadas);
  CHECK(bajada_de(guardados, tano, una_bajada(0).archivo) == nullptr);
  CHECK(bajada_de(guardados, tano, una_bajada(1).archivo) != nullptr);
  CHECK(bajada_de(guardados, tano, una_bajada(256).archivo) != nullptr);
  CHECK(recordar_bajada(guardados, tano, una_bajada(1, "C:\\otra.jpg")));
  CHECK(guardados.bajadas.size() == kMaximoBajadasRecordadas);
  CHECK(guardados.bajadas.back().archivo == una_bajada(1).archivo);
  CHECK(guardados.bajadas.back().ruta == "C:\\otra.jpg");
  CHECK_FALSE(armar_guardados(guardados).empty());
}

TEST_CASE("no se recuerda ni se arma una bajada inválida, y programa.dat no se lee con más de 256") {
  Guardados guardados;
  const ServidorGuardado tano = un_servidor(0xC0A80099, 0xAB);
  guardados.servidores = {tano};
  const auto rechaza = [&](const std::function<void(BajadaRecordada&)>& cambiar) {
    BajadaRecordada bajada = puesta(3, tano);
    cambiar(bajada);
    Guardados copia = guardados;
    const bool recordada = recordar_bajada(copia, tano, bajada);
    Guardados directo = guardados;
    directo.bajadas.push_back(bajada);
    return !recordada && copia.bajadas.empty() && !ventrik::cliente::es_valida(bajada) &&
           armar_guardados(directo).empty();
  };
  CHECK(ventrik::cliente::es_valida(puesta(3, tano)));
  CHECK(rechaza([](BajadaRecordada& b) { b.tamano = 0; }));
  CHECK(rechaza([](BajadaRecordada& b) { b.tamano = ventrik::protocolo::kMaximoTamanoArchivo + 1; }));
  CHECK(rechaza([](BajadaRecordada& b) { b.ruta.clear(); }));
  CHECK(rechaza([](BajadaRecordada& b) { b.ruta = std::string(kMaximoBytesRuta + 1, 'c'); }));
  CHECK(rechaza([](BajadaRecordada& b) { b.ruta = "C:\\" + std::string(1, static_cast<char>(0xC3)); }));
  CHECK(rechaza([](BajadaRecordada& b) { b.archivo = {}; }));
  CHECK(rechaza([](BajadaRecordada& b) { b.huella = {}; }));

  for (const auto& cambiar : std::vector<std::function<void(BajadaRecordada&)>>{
           [](BajadaRecordada& b) { b.servidor.ipv4 = 0; }, [](BajadaRecordada& b) { b.servidor.puerto = 0; },
           [](BajadaRecordada& b) { b.huella_servidor = {}; }}) {
    BajadaRecordada bajada = puesta(3, tano);
    cambiar(bajada);
    CHECK_FALSE(ventrik::cliente::es_valida(bajada));
    Guardados directo = guardados;
    directo.bajadas.push_back(bajada);
    CHECK(armar_guardados(directo).empty());
  }
  ServidorGuardado sin_huella = tano;
  sin_huella.huella = {};
  CHECK_FALSE(recordar_bajada(guardados, sin_huella, una_bajada(3)));
  ServidorGuardado sin_puerto = tano;
  sin_puerto.direccion.puerto = 0;
  CHECK_FALSE(recordar_bajada(guardados, sin_puerto, una_bajada(3)));
  CHECK(guardados.bajadas.empty());

  CHECK(recordar_bajada(guardados, tano, una_bajada(4, std::string(kMaximoBytesRuta, 'c'))));
  const auto con_una = armar_guardados(guardados);
  REQUIRE_FALSE(con_una.empty());
  auto mal_utf8 = con_una;
  mal_utf8.back() = 0xC3;
  CHECK(leer(mal_utf8) == LecturaGuardados::danados);
  auto cortado = con_una;
  cortado.pop_back();
  CHECK(leer(cortado) == LecturaGuardados::danados);
  Guardados doble = guardados;
  doble.bajadas.push_back(doble.bajadas.back());
  doble.bajadas.back().ruta = "C:\\otra.bin";
  CHECK(armar_guardados(doble).empty());

  Guardados muchas;
  muchas.servidores = {tano};
  for (std::uint16_t i = 0; i <= kMaximoBajadasRecordadas; ++i) {
    BajadaRecordada bajada = puesta(i, tano);
    bajada.ruta = std::string(kMaximoBytesRuta, 'd');
    muchas.bajadas.push_back(bajada);
  }
  CHECK(armar_guardados(muchas).empty());
  muchas.bajadas.pop_back();
  const auto llenas = armar_guardados(muchas);
  REQUIRE_FALSE(llenas.empty());
  CHECK(llenas.size() <= ventrik::cliente::kMaximoArchivoGuardados);
  Guardados leidas;
  REQUIRE(leer_guardados(llenas, leidas) == LecturaGuardados::leidos);
  CHECK(leidas.bajadas.size() == kMaximoBajadasRecordadas);

  Guardados vacio;
  vacio.servidores = {tano};
  auto contadas = armar_guardados(vacio);
  REQUIRE(contadas.size() > 2);
  contadas[contadas.size() - 2] = 0x01;
  contadas[contadas.size() - 1] = 0x01;
  CHECK(leer(contadas) == LecturaGuardados::danados);
}
