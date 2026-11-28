#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include <windows.h>

#include <doctest/doctest.h>

#include "caminos_de_prueba.h"
#include "directorio_de_prueba.h"
#include "client/lista_guardada.h"
#include "common/cifrado/base32.h"
#include "common/protocol/bytes.h"
#include "common/protocol/directorio_fichas.h"

using ventrik::cifrado::Huella;
using ventrik::cliente::ListaGuardada;
using ventrik::protocolo::FichaPublica;
using ventrik::protocolo::ReglasDeEnlace;

namespace {
constexpr std::size_t kCabecera = 56;

ReglasDeEnlace con_esta_pc() {
  ReglasDeEnlace reglas;
  reglas.permitir_esta_pc = true;
  return reglas;
}

FichaPublica ficha_de(std::uint8_t semilla, const char* direccion = "127.0.0.1:7700") {
  FichaPublica ficha;
  ficha.huella = caminos_de_prueba::huella_de(semilla);
  ficha.version_de_protocolo = 12;
  ficha.ficha = directorio_de_prueba::ficha_comun();
  ficha.ficha.nombre = "Servidor " + std::to_string(semilla);
  ficha.directo = caminos_de_prueba::ip(direccion);
  return ficha;
}

ListaGuardada lista_de(std::uint8_t directorio, std::size_t cuantas) {
  ListaGuardada lista;
  lista.directorio = caminos_de_prueba::huella_de(directorio);
  lista.version = 7;
  lista.fecha_ms = 1760000000000ull;
  for (std::size_t i = 0; i < cuantas; ++i) {
    lista.fichas.push_back(ficha_de(static_cast<std::uint8_t>(40 + 3 * i)));
  }
  return lista;
}

std::vector<std::uint8_t> escrita(const FichaPublica& ficha) {
  ventrik::protocolo::Escritor escritor;
  ventrik::protocolo::escribir_ficha_publica(escritor, ficha);
  REQUIRE(escritor.ok());
  return escritor.datos();
}

std::wstring carpeta_de_prueba(const wchar_t* nombre) {
  std::array<wchar_t, MAX_PATH> carpeta{};
  REQUIRE(GetTempPathW(static_cast<DWORD>(carpeta.size()), carpeta.data()) > 0);
  return std::wstring(carpeta.data()) + L"ventrik_lista_guardada_" + std::to_wstring(GetCurrentProcessId()) + L"_" +
         nombre;
}

bool existe(const std::wstring& ruta) { return GetFileAttributesW(ruta.c_str()) != INVALID_FILE_ATTRIBUTES; }

void limpiar(const std::wstring& carpeta, const std::vector<Huella::Bytes>& directorios) {
  for (const auto& directorio : directorios) {
    DeleteFileW(ventrik::cliente::archivo_de_lista(carpeta, directorio).c_str());
  }
  RemoveDirectoryW(carpeta.c_str());
}

bool son_iguales(const ListaGuardada& a, const ListaGuardada& b) {
  return a.directorio == b.directorio && a.version == b.version && a.fecha_ms == b.fecha_ms &&
         ventrik::cliente::armar_lista_guardada(a) == ventrik::cliente::armar_lista_guardada(b);
}
}

TEST_CASE("ListaGuardadaIdaYVuelta") {
  const ListaGuardada lista = lista_de(9, 3);
  const auto bytes = ventrik::cliente::armar_lista_guardada(lista);
  REQUIRE(!bytes.empty());
  CHECK(bytes[0] == 0x56);
  CHECK(bytes[1] == 0x4B);
  CHECK(bytes[2] == 0x4C);
  CHECK(bytes[3] == 0x53);
  CHECK(bytes[4] == 1);
  CHECK(bytes[5] == 0);
  CHECK(bytes.size() == kCabecera + escrita(lista.fichas[0]).size() + escrita(lista.fichas[1]).size() +
                            escrita(lista.fichas[2]).size());
  CHECK(bytes.size() <= ventrik::cliente::kMaximoArchivoLista);
  const auto leida = ventrik::cliente::leer_lista_guardada(bytes, lista.directorio, con_esta_pc());
  REQUIRE(leida);
  CHECK(leida->fichas.size() == 3);
  CHECK(leida->version == 7);
  CHECK(leida->fecha_ms == 1760000000000ull);
  CHECK(leida->directorio == lista.directorio);
  CHECK(son_iguales(*leida, lista));
  CHECK(ventrik::cliente::armar_lista_guardada(*leida) == bytes);
  const auto vacia = ventrik::cliente::armar_lista_guardada(lista_de(9, 0));
  CHECK(vacia.size() == kCabecera);
  const auto leida_vacia = ventrik::cliente::leer_lista_guardada(vacia, lista.directorio, ReglasDeEnlace{});
  REQUIRE(leida_vacia);
  CHECK(leida_vacia->fichas.empty());
  ListaGuardada de_mas;
  de_mas.fichas.resize(ventrik::protocolo::kMaximoFichas + 1);
  CHECK(ventrik::cliente::armar_lista_guardada(de_mas).empty());
  const std::wstring carpeta = carpeta_de_prueba(L"ida");
  REQUIRE(ventrik::cliente::guardar_lista_guardada(carpeta, lista));
  const auto de_disco = ventrik::cliente::cargar_lista_guardada(carpeta, lista.directorio, con_esta_pc());
  REQUIRE(de_disco);
  CHECK(son_iguales(*de_disco, lista));
  limpiar(carpeta, {lista.directorio});
}

TEST_CASE("ListaGuardadaDeOtroDirectorioSeIgnora") {
  const ListaGuardada lista = lista_de(9, 2);
  const auto bytes = ventrik::cliente::armar_lista_guardada(lista);
  REQUIRE(!bytes.empty());
  CHECK(ventrik::cliente::leer_lista_guardada(bytes, lista.directorio, con_esta_pc()));
  CHECK_FALSE(ventrik::cliente::leer_lista_guardada(bytes, caminos_de_prueba::huella_de(10), con_esta_pc()));
  CHECK_FALSE(ventrik::cliente::leer_lista_guardada(bytes, Huella::Bytes{}, con_esta_pc()));
  const std::wstring carpeta = carpeta_de_prueba(L"otro");
  REQUIRE(ventrik::cliente::guardar_lista_guardada(carpeta, lista));
  CHECK_FALSE(ventrik::cliente::cargar_lista_guardada(carpeta, caminos_de_prueba::huella_de(10), con_esta_pc()));
  limpiar(carpeta, {lista.directorio});
}

TEST_CASE("ListaGuardadaConFichaRepetidaSeIgnora") {
  const ListaGuardada lista = lista_de(9, 2);
  auto bytes = ventrik::cliente::armar_lista_guardada(lista);
  REQUIRE(!bytes.empty());
  CHECK(ventrik::cliente::leer_lista_guardada(bytes, lista.directorio, con_esta_pc()));
  const std::size_t segunda = kCabecera + escrita(lista.fichas[0]).size();
  REQUIRE(bytes.size() > segunda + lista.fichas[0].huella.size());
  std::copy(lista.fichas[0].huella.begin(), lista.fichas[0].huella.end(),
            bytes.begin() + static_cast<std::ptrdiff_t>(segunda));
  CHECK_FALSE(ventrik::cliente::leer_lista_guardada(bytes, lista.directorio, con_esta_pc()));
  ListaGuardada igual = lista_de(9, 1);
  igual.fichas.push_back(igual.fichas[0]);
  const auto repetida = ventrik::cliente::armar_lista_guardada(igual);
  CHECK((repetida.empty() || !ventrik::cliente::leer_lista_guardada(repetida, igual.directorio, con_esta_pc())));
}

TEST_CASE("ListaGuardadaConFichaPrivadaSeIgnora") {
  const ListaGuardada lista = lista_de(9, 2);
  const auto bytes = ventrik::cliente::armar_lista_guardada(lista);
  REQUIRE(!bytes.empty());
  CHECK(ventrik::cliente::leer_lista_guardada(bytes, lista.directorio, con_esta_pc()));
  CHECK_FALSE(ventrik::cliente::leer_lista_guardada(bytes, lista.directorio, ReglasDeEnlace{}));
  ListaGuardada privada = lista_de(9, 1);
  privada.fichas.push_back(ficha_de(99, "192.168.1.5:7700"));
  const auto con_privada = ventrik::cliente::armar_lista_guardada(privada);
  REQUIRE(!con_privada.empty());
  CHECK_FALSE(ventrik::cliente::leer_lista_guardada(con_privada, privada.directorio, con_esta_pc()));
  CHECK_FALSE(ventrik::cliente::leer_lista_guardada(con_privada, privada.directorio, ReglasDeEnlace{}));
  const std::wstring carpeta = carpeta_de_prueba(L"privada");
  REQUIRE(ventrik::cliente::guardar_lista_guardada(carpeta, lista));
  CHECK(ventrik::cliente::cargar_lista_guardada(carpeta, lista.directorio, con_esta_pc()));
  CHECK_FALSE(ventrik::cliente::cargar_lista_guardada(carpeta, lista.directorio, ReglasDeEnlace{}));
  limpiar(carpeta, {lista.directorio});
}

TEST_CASE("ListaGuardadaFormatoNuevoSeIgnora") {
  const ListaGuardada lista = lista_de(9, 2);
  const auto bytes = ventrik::cliente::armar_lista_guardada(lista);
  REQUIRE(!bytes.empty());
  const auto lee = [&](const std::vector<std::uint8_t>& copia) {
    return ventrik::cliente::leer_lista_guardada(copia, lista.directorio, con_esta_pc()).has_value();
  };
  CHECK(lee(bytes));
  auto formato = bytes;
  formato[4] = 2;
  CHECK_FALSE(lee(formato));
  auto formato_cero = bytes;
  formato_cero[4] = 0;
  CHECK_FALSE(lee(formato_cero));
  auto marca = bytes;
  marca[0] = 0x57;
  CHECK_FALSE(lee(marca));
  auto con_cola = bytes;
  con_cola.push_back(0);
  CHECK_FALSE(lee(con_cola));
  auto cortada = bytes;
  cortada.pop_back();
  CHECK_FALSE(lee(cortada));
  auto de_mas = bytes;
  de_mas[kCabecera - 2] = 0xD1;
  de_mas[kCabecera - 1] = 0x07;
  CHECK_FALSE(lee(de_mas));
  auto una_menos = bytes;
  una_menos[kCabecera - 2] = 1;
  CHECK_FALSE(lee(una_menos));
  CHECK_FALSE(lee({}));
  CHECK_FALSE(lee(std::vector<std::uint8_t>(ventrik::cliente::kMaximoArchivoLista + 1, 0)));
}

TEST_CASE("ListaGuardadaNombreDeArchivoFijo") {
  const std::wstring carpeta = L"C:\\Datos de prueba";
  const Huella::Bytes huella = caminos_de_prueba::huella_de(5);
  const std::string letras = ventrik::cifrado::a_base32(gsl::span<const std::uint8_t>(huella.data(), 10), false);
  REQUIRE(letras.size() == 16);
  const std::wstring esperado = carpeta + L"\\lista_" + std::wstring(letras.begin(), letras.end()) + L".dat";
  CHECK(ventrik::cliente::archivo_de_lista(carpeta, huella) == esperado);
  Huella::Bytes otra_cola = huella;
  otra_cola[10] = static_cast<std::uint8_t>(otra_cola[10] + 1);
  otra_cola[31] = static_cast<std::uint8_t>(otra_cola[31] + 1);
  CHECK(ventrik::cliente::archivo_de_lista(carpeta, otra_cola) == esperado);
  Huella::Bytes otra_cabeza = huella;
  otra_cabeza[9] = static_cast<std::uint8_t>(otra_cabeza[9] + 1);
  CHECK(ventrik::cliente::archivo_de_lista(carpeta, otra_cabeza) != esperado);
  CHECK(ventrik::cliente::archivo_de_lista(carpeta, huella) == ventrik::cliente::archivo_de_lista(carpeta, huella));
  CHECK(ventrik::cliente::archivo_de_lista(carpeta, huella).size() == carpeta.size() + 1 + 6 + 16 + 4);
}

TEST_CASE("ListaGuardadaBorrarQuitaElArchivo") {
  const std::wstring carpeta = carpeta_de_prueba(L"borrar");
  const ListaGuardada una = lista_de(9, 1);
  const ListaGuardada otra = lista_de(12, 1);
  REQUIRE(ventrik::cliente::guardar_lista_guardada(carpeta, una));
  REQUIRE(ventrik::cliente::guardar_lista_guardada(carpeta, otra));
  CHECK(existe(ventrik::cliente::archivo_de_lista(carpeta, una.directorio)));
  CHECK(existe(ventrik::cliente::archivo_de_lista(carpeta, otra.directorio)));
  CHECK(ventrik::cliente::borrar_lista_guardada(carpeta, una.directorio));
  CHECK_FALSE(existe(ventrik::cliente::archivo_de_lista(carpeta, una.directorio)));
  CHECK(existe(ventrik::cliente::archivo_de_lista(carpeta, otra.directorio)));
  CHECK_FALSE(ventrik::cliente::cargar_lista_guardada(carpeta, una.directorio, con_esta_pc()));
  CHECK(ventrik::cliente::cargar_lista_guardada(carpeta, otra.directorio, con_esta_pc()));
  CHECK(ventrik::cliente::borrar_lista_guardada(carpeta, una.directorio));
  limpiar(carpeta, {una.directorio, otra.directorio});
}
