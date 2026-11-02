#include <algorithm>
#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "common/cifrado/boveda.h"
#include "server/almacen.h"
#include <doctest/doctest.h>

using namespace ventrik::servidor;
using ventrik::protocolo::HuellaArchivo;
using ventrik::protocolo::IdArchivo;
using ventrik::protocolo::kBytesPedazo;
using ventrik::protocolo::kMaximoTamanoArchivo;
using ventrik::protocolo::TipoArchivo;
namespace cifrado = ventrik::cifrado;

namespace {
IdArchivo id_de_prueba(std::uint8_t semilla) {
  IdArchivo id{};
  for (std::size_t i = 0; i < id.size(); ++i) {
    id[i] = static_cast<std::uint8_t>(semilla + i);
  }
  return id;
}

cifrado::Boveda maestra_de_prueba() {
  auto boveda = cifrado::Boveda::crear_nueva();
  REQUIRE(boveda);
  auto maestra = maestra_de_archivos(*boveda);
  REQUIRE(maestra);
  return std::move(*maestra);
}

std::vector<std::uint8_t> claro_de(std::size_t largo, std::uint8_t semilla) {
  std::vector<std::uint8_t> claro(largo);
  for (std::size_t i = 0; i < largo; ++i) {
    claro[i] = static_cast<std::uint8_t>((semilla + i) % 251);
  }
  return claro;
}

bool iguales(gsl::span<const std::uint8_t> a, gsl::span<const std::uint8_t> b) {
  return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin());
}
}

TEST_CASE("La cabecera de un archivo guardado va y vuelve") {
  const IdArchivo id = id_de_prueba(0);
  for (const bool cifrado : {false, true}) {
    for (const std::uint64_t tamano : {std::uint64_t{1}, std::uint64_t{kBytesPedazo}, kMaximoTamanoArchivo}) {
      const auto bytes = armar_cabecera({cifrado, tamano, id});
      const auto leida = leer_cabecera(bytes);
      REQUIRE(leida);
      CHECK(leida->cifrado == cifrado);
      CHECK(leida->tamano == tamano);
      CHECK(leida->id == id);
      CHECK(bytes[0] == 'V');
      CHECK(bytes[1] == 'K');
      CHECK(bytes[2] == 'A');
      CHECK(bytes[3] == 'R');
      CHECK(bytes[4] == 1);
    }
  }
}

TEST_CASE("Una cabecera rota no se lee") {
  const auto buena = armar_cabecera({false, 12345, id_de_prueba(1)});
  REQUIRE(leer_cabecera(buena));
  const auto rota = [&buena](std::size_t lugar, std::uint8_t valor) {
    auto cambiada = buena;
    cambiada[lugar] = valor;
    return leer_cabecera(cambiada).has_value();
  };
  CHECK_FALSE(rota(0, 'X'));
  CHECK_FALSE(rota(4, 2));
  CHECK_FALSE(rota(5, 2));
  CHECK_FALSE(rota(6, 1));
  auto sin_tamano = buena;
  std::fill(sin_tamano.begin() + 8, sin_tamano.begin() + 16, std::uint8_t{0});
  CHECK_FALSE(leer_cabecera(sin_tamano));
  const auto grande = armar_cabecera({false, kMaximoTamanoArchivo, id_de_prueba(1)});
  auto mas_grande = grande;
  mas_grande[11] = 0x80;
  CHECK_FALSE(leer_cabecera(mas_grande));
  const std::vector<std::uint8_t> corta(buena.begin(), buena.begin() + 31);
  CHECK_FALSE(leer_cabecera(corta));
  std::vector<std::uint8_t> larga(buena.begin(), buena.end());
  larga.push_back(0);
  CHECK_FALSE(leer_cabecera(larga));
}

TEST_CASE("El nombre en disco sale del id") {
  const IdArchivo id = id_de_prueba(0x12);
  const std::wstring nombre = nombre_en_disco(id);
  CHECK(nombre.size() == 36);
  CHECK(nombre.substr(32) == L".vka");
  REQUIRE(id_de_nombre(nombre));
  CHECK(*id_de_nombre(nombre) == id);
  CHECK(a_hexa(id_de_prueba(0)) == "000102030405060708090a0b0c0d0e0f");
  std::wstring mayuscula = nombre;
  mayuscula[0] = L'A';
  CHECK_FALSE(id_de_nombre(mayuscula));
  CHECK_FALSE(id_de_nombre(nombre.substr(0, 32) + L".VKA"));
  CHECK_FALSE(id_de_nombre(nombre.substr(0, 32) + L".vkt"));
  CHECK_FALSE(id_de_nombre(nombre.substr(0, 32)));
  CHECK_FALSE(id_de_nombre(nombre.substr(1)));
  CHECK_FALSE(id_de_nombre(L"..\\" + nombre));
  std::wstring con_g = nombre;
  con_g[18] = L'g';
  CHECK_FALSE(id_de_nombre(con_g));
  const auto temporal = id_con(nombre_con(id, kExtensionTemporal), kExtensionTemporal);
  REQUIRE(temporal);
  CHECK(*temporal == id);
}

TEST_CASE("Las cuentas de los pedazos") {
  CHECK(pedazos_de(0) == 0);
  CHECK(pedazos_de(1) == 1);
  CHECK(pedazos_de(61440) == 1);
  CHECK(pedazos_de(61441) == 2);
  CHECK(largo_del_pedazo(61441, 0) == 61440);
  CHECK(largo_del_pedazo(61441, 1) == 1);
  CHECK(largo_del_pedazo(61441, 2) == 0);
  CHECK(lugar_del_pedazo(false, 0) == 32);
  CHECK(lugar_del_pedazo(false, 2) == 32 + 2 * 61440);
  CHECK(lugar_del_pedazo(true, 2) == 32 + 2 * 61468);
}

TEST_CASE("Cuántos pedazos enteros quedaron en el disco") {
  const std::uint64_t tamano = 3 * 61440 + 100;
  CHECK(pedazos_enteros_en_disco(false, tamano, 0) == 0);
  CHECK(pedazos_enteros_en_disco(false, tamano, 32) == 0);
  CHECK(pedazos_enteros_en_disco(false, tamano, 32 + 61440) == 1);
  CHECK(pedazos_enteros_en_disco(false, tamano, 32 + 61440 + 5) == 1);
  CHECK(pedazos_enteros_en_disco(false, tamano, 32 + 3 * 61440) == 3);
  CHECK(pedazos_enteros_en_disco(false, tamano, 32 + 3 * 61440 + 99) == 3);
  CHECK(pedazos_enteros_en_disco(false, tamano, 32 + 3 * 61440 + 100) == 4);
  CHECK(pedazos_enteros_en_disco(false, tamano, 32 + 3 * 61440 + 500) == 4);
  CHECK(pedazos_enteros_en_disco(true, tamano, 32 + 61468) == 1);
  CHECK(pedazos_enteros_en_disco(true, tamano, 32 + 3 * 61468 + 100 + 27) == 3);
  CHECK(pedazos_enteros_en_disco(true, tamano, 32 + 3 * 61468 + 128) == 4);
}

TEST_CASE("Cada archivo tiene su clave") {
  const cifrado::Boveda maestra = maestra_de_prueba();
  const auto una = clave_de_archivo(maestra, id_de_prueba(2));
  const auto otra = clave_de_archivo(maestra, id_de_prueba(3));
  const auto otra_vez = clave_de_archivo(maestra, id_de_prueba(2));
  REQUIRE(una);
  REQUIRE(otra);
  REQUIRE(otra_vez);
  CHECK(una->size() == 32);
  CHECK(iguales(una->bytes(), otra_vez->bytes()));
  CHECK_FALSE(iguales(una->bytes(), otra->bytes()));
  const auto de_otra_maestra = clave_de_archivo(maestra_de_prueba(), id_de_prueba(2));
  REQUIRE(de_otra_maestra);
  CHECK_FALSE(iguales(una->bytes(), de_otra_maestra->bytes()));
}

TEST_CASE("Un pedazo cifrado no se puede cambiar, mover ni cortar") {
  const cifrado::Boveda maestra = maestra_de_prueba();
  const IdArchivo id = id_de_prueba(4);
  const auto clave = clave_de_archivo(maestra, id);
  const auto otra_clave = clave_de_archivo(maestra, id_de_prueba(9));
  REQUIRE(clave);
  REQUIRE(otra_clave);
  const std::uint64_t tamano = 61440 + 1000;
  const auto claro = claro_de(61440, 3);
  const auto sellado = sellar_pedazo(*clave, id, 0, tamano, claro);
  REQUIRE(sellado);
  CHECK(sellado->size() == 61440 + kBytesExtraPedazoCifrado);
  const auto abierto = abrir_pedazo(*clave, id, 0, tamano, *sellado);
  REQUIRE(abierto);
  CHECK(iguales(abierto->bytes(), claro));
  CHECK_FALSE(abrir_pedazo(*clave, id, 1, tamano, *sellado));
  CHECK_FALSE(abrir_pedazo(*clave, id, 0, tamano + 1, *sellado));
  CHECK_FALSE(abrir_pedazo(*clave, id_de_prueba(5), 0, tamano, *sellado));
  CHECK_FALSE(abrir_pedazo(*otra_clave, id, 0, tamano, *sellado));
  auto cambiado = *sellado;
  cambiado[cambiado.size() / 2] ^= 0x01;
  CHECK_FALSE(abrir_pedazo(*clave, id, 0, tamano, cambiado));
  const std::vector<std::uint8_t> cortado(sellado->begin(), sellado->end() - 1);
  CHECK_FALSE(abrir_pedazo(*clave, id, 0, tamano, cortado));
  const auto ultimo_claro = claro_de(1000, 7);
  const auto ultimo = sellar_pedazo(*clave, id, 1, tamano, ultimo_claro);
  REQUIRE(ultimo);
  const auto ultimo_abierto = abrir_pedazo(*clave, id, 1, tamano, *ultimo);
  REQUIRE(ultimo_abierto);
  CHECK(iguales(ultimo_abierto->bytes(), ultimo_claro));
  CHECK_FALSE(sellar_pedazo(*clave, id, 1, tamano, claro_de(999, 7)));
  CHECK_FALSE(sellar_pedazo(*clave, id, 2, tamano, claro));
  const auto otra_vez = sellar_pedazo(*clave, id, 0, tamano, claro);
  REQUIRE(otra_vez);
  CHECK(*otra_vez != *sellado);
}

TEST_CASE("Los datos del archivo van y vuelven, también sellados") {
  DatosDelArchivo datos{"informe.pdf", TipoArchivo::documento, {}};
  for (std::size_t i = 0; i < datos.huella.size(); ++i) {
    datos.huella[i] = static_cast<std::uint8_t>(i + 1);
  }
  const auto bytes = armar_datos(datos);
  const auto leidos = leer_datos(bytes);
  REQUIRE(leidos);
  CHECK(leidos->nombre == datos.nombre);
  CHECK(leidos->tipo == datos.tipo);
  CHECK(leidos->huella == datos.huella);
  auto de_mas = bytes;
  de_mas.push_back(0);
  CHECK_FALSE(leer_datos(de_mas));
  auto mal_tipo = bytes;
  mal_tipo[mal_tipo.size() - 33] = 8;
  CHECK_FALSE(leer_datos(mal_tipo));
  CHECK_FALSE(leer_datos(armar_datos({"a/b", TipoArchivo::texto, {}})));
  const cifrado::Boveda maestra = maestra_de_prueba();
  const IdArchivo id = id_de_prueba(6);
  const auto clave = clave_de_archivo(maestra, id);
  REQUIRE(clave);
  const auto sellados = sellar_datos(*clave, id, datos);
  REQUIRE(sellados);
  const auto abiertos = abrir_datos(*clave, id, *sellados);
  REQUIRE(abiertos);
  CHECK(abiertos->nombre == datos.nombre);
  CHECK(abiertos->huella == datos.huella);
  CHECK_FALSE(abrir_datos(*clave, id_de_prueba(7), *sellados));
  const std::string buscado = "informe";
  CHECK(std::search(sellados->begin(), sellados->end(), buscado.begin(), buscado.end()) == sellados->end());
}

TEST_CASE("La marca de comprimido con contrasena va en los datos del archivo y sobrevive sellada") {
  const DatosDelArchivo datos{"secreto.zip", TipoArchivo::comprimido, {}, true};
  const auto con_marca = armar_datos(datos);
  const DatosDelArchivo sin{"secreto.zip", TipoArchivo::comprimido, {}, false};
  const auto sin_marca = armar_datos(sin);
  CHECK(con_marca.size() == sin_marca.size() + 1);
  CHECK(con_marca.back() == 1);
  const auto leidos = leer_datos(con_marca);
  REQUIRE(leidos);
  CHECK(leidos->con_contrasena);
  CHECK(leidos->nombre == datos.nombre);
  CHECK(leidos->tipo == datos.tipo);
  const auto viejos = leer_datos(sin_marca);
  REQUIRE(viejos);
  CHECK_FALSE(viejos->con_contrasena);
  auto con_un_dos = sin_marca;
  con_un_dos.push_back(2);
  CHECK_FALSE(leer_datos(con_un_dos));
  auto con_un_cero = sin_marca;
  con_un_cero.push_back(0);
  CHECK_FALSE(leer_datos(con_un_cero));
  auto con_dos_marcas = con_marca;
  con_dos_marcas.push_back(1);
  CHECK_FALSE(leer_datos(con_dos_marcas));
  const cifrado::Boveda maestra = maestra_de_prueba();
  const IdArchivo id = id_de_prueba(9);
  const auto clave = clave_de_archivo(maestra, id);
  REQUIRE(clave);
  const auto sellado = sellar_datos(*clave, id, datos);
  REQUIRE(sellado);
  const auto abierto = abrir_datos(*clave, id, *sellado);
  REQUIRE(abierto);
  CHECK(abierto->con_contrasena);
}
