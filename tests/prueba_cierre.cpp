#include <ostream>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include <windows.h>

#include <doctest/doctest.h>

#include "client/cierre.h"
#include "client/registro_del_programa.h"

using ventrik::cliente::armar_marca;
using ventrik::cliente::ComoSeCerro;
using ventrik::cliente::EventoAnotado;
using ventrik::cliente::EventoDelPrograma;
using ventrik::cliente::kArchivoDeCierre;
using ventrik::cliente::kCabezaDeCierre;
using ventrik::cliente::kBytesPorEvento;
using ventrik::cliente::leer_marca;
using ventrik::cliente::MarcaDeCierre;
using ventrik::cliente::MarcaLeida;
using ventrik::cliente::registro_del_programa;

namespace {
using Bytes = std::vector<std::uint8_t>;

struct Carpeta {
  std::wstring ruta;
  Carpeta() {
    wchar_t base[MAX_PATH] = {};
    REQUIRE(GetTempPathW(MAX_PATH, base) > 0);
    static int contador = 0;
    ruta = std::wstring(base) + L"ventrik_cierre_" + std::to_wstring(GetCurrentProcessId()) + L"_" +
           std::to_wstring(++contador);
    REQUIRE(CreateDirectoryW(ruta.c_str(), nullptr) != 0);
  }
  ~Carpeta() {
    DeleteFileW(archivo().c_str());
    RemoveDirectoryW(ruta.c_str());
  }
  Carpeta(const Carpeta&) = delete;
  Carpeta& operator=(const Carpeta&) = delete;
  std::wstring archivo() const { return ruta + kArchivoDeCierre; }
};

std::optional<Bytes> leer_crudo(const Carpeta& carpeta) {
  const HANDLE archivo = CreateFileW(carpeta.archivo().c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                                     OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (archivo == INVALID_HANDLE_VALUE) {
    return std::nullopt;
  }
  Bytes bytes(8192);
  DWORD leidos = 0;
  const BOOL bien = ReadFile(archivo, bytes.data(), static_cast<DWORD>(bytes.size()), &leidos, nullptr);
  CloseHandle(archivo);
  if (bien == 0) {
    return std::nullopt;
  }
  bytes.resize(leidos);
  return bytes;
}

void escribir_crudo(const Carpeta& carpeta, const Bytes& bytes) {
  const HANDLE archivo =
      CreateFileW(carpeta.archivo().c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
  REQUIRE(archivo != INVALID_HANDLE_VALUE);
  DWORD escritos = 0;
  if (!bytes.empty()) {
    REQUIRE(WriteFile(archivo, bytes.data(), static_cast<DWORD>(bytes.size()), &escritos, nullptr) != 0);
  }
  CloseHandle(archivo);
}

EventoAnotado evento_de(std::uint64_t ms, EventoDelPrograma evento, std::uint32_t a, std::uint32_t b) {
  EventoAnotado anotado;
  anotado.ms = ms;
  anotado.evento = evento;
  anotado.a = a;
  anotado.b = b;
  return anotado;
}

MarcaLeida marca_de(ComoSeCerro como, std::uint32_t codigo, std::size_t eventos) {
  MarcaLeida marca;
  marca.como = como;
  marca.codigo = codigo;
  for (std::size_t i = 0; i < eventos; ++i) {
    marca.eventos.push_back(evento_de(1700000000000ull + i, EventoDelPrograma::reporte_guardado,
                                      static_cast<std::uint32_t>(i), 9));
  }
  return marca;
}

bool mismos(const std::vector<EventoAnotado>& x, const std::vector<EventoAnotado>& y) {
  if (x.size() != y.size()) {
    return false;
  }
  for (std::size_t i = 0; i < x.size(); ++i) {
    if (x[i].ms != y[i].ms || x[i].evento != y[i].evento || x[i].a != y[i].a || x[i].b != y[i].b) {
      return false;
    }
  }
  return true;
}
}

TEST_CASE("PrimeraVezSinMarca") {
  ventrik::cliente::escribir_por_error(1);
  Carpeta carpeta;
  {
    MarcaDeCierre marca(carpeta.ruta);
    CHECK_FALSE(marca.anterior().has_value());
    const auto crudo = leer_crudo(carpeta);
    REQUIRE(crudo.has_value());
    CHECK(crudo->size() == kCabezaDeCierre);
    const auto escrita = leer_marca(*crudo);
    REQUIRE(escrita.has_value());
    CHECK(escrita->como == ComoSeCerro::sin_despedirse);
    CHECK(escrita->codigo == 0);
    CHECK(escrita->eventos.empty());
  }
  const auto final = leer_crudo(carpeta);
  REQUIRE(final.has_value());
  CHECK(leer_marca(*final)->como == ComoSeCerro::bien);

  Carpeta sin_carpeta;
  RemoveDirectoryW(sin_carpeta.ruta.c_str());
  MarcaDeCierre sin_lugar(sin_carpeta.ruta);
  CHECK_FALSE(sin_lugar.anterior().has_value());
  ventrik::cliente::escribir_por_error(2);
  CHECK_FALSE(leer_crudo(sin_carpeta).has_value());
  CreateDirectoryW(sin_carpeta.ruta.c_str(), nullptr);
}

TEST_CASE("CierreBienSeLee") {
  Carpeta carpeta;
  {
    MarcaDeCierre primera(carpeta.ruta);
    primera.cerrar_bien();
  }
  MarcaDeCierre segunda(carpeta.ruta);
  REQUIRE(segunda.anterior().has_value());
  CHECK(segunda.anterior()->como == ComoSeCerro::bien);
  CHECK(segunda.anterior()->codigo == 0);
  CHECK(segunda.anterior()->eventos.empty());
}

TEST_CASE("SinDespedirseSiNoSeCerro") {
  Carpeta carpeta;
  escribir_crudo(carpeta, armar_marca(marca_de(ComoSeCerro::sin_despedirse, 0, 0)));
  MarcaDeCierre marca(carpeta.ruta);
  REQUIRE(marca.anterior().has_value());
  CHECK(marca.anterior()->como == ComoSeCerro::sin_despedirse);
  CHECK(marca.anterior()->eventos.empty());
  const auto crudo = leer_crudo(carpeta);
  REQUIRE(crudo.has_value());
  CHECK(leer_marca(*crudo)->como == ComoSeCerro::sin_despedirse);
}

TEST_CASE("PorErrorConCodigoYEventos") {
  const MarcaLeida ida = marca_de(ComoSeCerro::por_error, 0xE06D7363u, 3);
  const Bytes bytes = armar_marca(ida);
  REQUIRE(bytes.size() == kCabezaDeCierre + 3 * kBytesPorEvento);
  const auto vuelta = leer_marca(bytes);
  REQUIRE(vuelta.has_value());
  CHECK(vuelta->como == ComoSeCerro::por_error);
  CHECK(vuelta->codigo == 0xE06D7363u);
  CHECK(mismos(vuelta->eventos, ida.eventos));
  CHECK(armar_marca(marca_de(ComoSeCerro::bien, 0, 201)).empty());

  Carpeta carpeta;
  escribir_crudo(carpeta, bytes);
  {
    MarcaDeCierre marca(carpeta.ruta);
    REQUIRE(marca.anterior().has_value());
    CHECK(marca.anterior()->como == ComoSeCerro::por_error);
    CHECK(marca.anterior()->codigo == 0xE06D7363u);
    CHECK(mismos(marca.anterior()->eventos, ida.eventos));

    registro_del_programa().anotar(EventoDelPrograma::arranco, 1, 2);
    registro_del_programa().anotar(EventoDelPrograma::reporte_negado, 3, 4);
    ventrik::cliente::escribir_por_error(0xC0000005u);
    const auto crudo = leer_crudo(carpeta);
    REQUIRE(crudo.has_value());
    const auto escrita = leer_marca(*crudo);
    REQUIRE(escrita.has_value());
    CHECK(escrita->como == ComoSeCerro::por_error);
    CHECK(escrita->codigo == 0xC0000005u);
    const auto actuales = registro_del_programa().copia();
    CHECK(escrita->eventos.size() >= 2);
    CHECK(mismos(escrita->eventos, actuales));
    CHECK(crudo->size() == kCabezaDeCierre + actuales.size() * kBytesPorEvento);
    marca.cerrar_bien();
    const auto cerrada = leer_crudo(carpeta);
    REQUIRE(cerrada.has_value());
    CHECK(cerrada->size() == kCabezaDeCierre);
    CHECK(leer_marca(*cerrada)->como == ComoSeCerro::bien);
  }
}

TEST_CASE("MarcaDanadaCuentaComoPrimeraVez") {
  const Bytes buena = armar_marca(marca_de(ComoSeCerro::por_error, 7, 2));
  std::vector<Bytes> malas;
  malas.push_back(Bytes());
  malas.push_back(Bytes(50, 0xAB));
  malas.push_back(Bytes(buena.begin(), buena.begin() + 10));
  Bytes firma = buena;
  firma[0] = static_cast<std::uint8_t>(firma[0] ^ 0xFFu);
  malas.push_back(firma);
  Bytes formato = buena;
  formato[4] = 2;
  malas.push_back(formato);
  Bytes como0 = buena;
  como0[5] = 0;
  malas.push_back(como0);
  Bytes como4 = buena;
  como4[5] = 4;
  malas.push_back(como4);
  Bytes cantidad = buena;
  cantidad[10] = 3;
  malas.push_back(cantidad);
  Bytes cantidad_enorme = buena;
  cantidad_enorme[10] = 201;
  malas.push_back(cantidad_enorme);
  Bytes de_mas = buena;
  de_mas.push_back(0);
  malas.push_back(de_mas);
  Bytes corto = buena;
  corto.pop_back();
  malas.push_back(corto);
  malas.push_back(Bytes(4000, 0));
  for (const Bytes& mala : malas) {
    CHECK_FALSE(leer_marca(mala).has_value());
    Carpeta carpeta;
    escribir_crudo(carpeta, mala);
    MarcaDeCierre marca(carpeta.ruta);
    CHECK_FALSE(marca.anterior().has_value());
  }
}

TEST_CASE("EventoMaloDejaLaListaVacia") {
  Bytes bytes = armar_marca(marca_de(ComoSeCerro::por_error, 77, 2));
  bytes[kCabezaDeCierre + 8] = 9;
  const auto leida = leer_marca(bytes);
  REQUIRE(leida.has_value());
  CHECK(leida->como == ComoSeCerro::por_error);
  CHECK(leida->codigo == 77);
  CHECK(leida->eventos.empty());
  Bytes segundo = armar_marca(marca_de(ComoSeCerro::sin_despedirse, 5, 2));
  segundo[kCabezaDeCierre + kBytesPorEvento + 8] = 0;
  const auto otra = leer_marca(segundo);
  REQUIRE(otra.has_value());
  CHECK(otra->eventos.empty());

  Carpeta carpeta;
  escribir_crudo(carpeta, bytes);
  MarcaDeCierre marca(carpeta.ruta);
  REQUIRE(marca.anterior().has_value());
  CHECK(marca.anterior()->codigo == 77);
  CHECK(marca.anterior()->eventos.empty());
}

TEST_CASE("CerrarBienDosVecesNoRompe") {
  Carpeta carpeta;
  {
    MarcaDeCierre marca(carpeta.ruta);
    marca.cerrar_bien();
    marca.cerrar_bien();
    ventrik::cliente::escribir_por_error(99);
    const auto crudo = leer_crudo(carpeta);
    REQUIRE(crudo.has_value());
    CHECK(crudo->size() == kCabezaDeCierre);
    CHECK(leer_marca(*crudo)->como == ComoSeCerro::bien);
  }
  MarcaDeCierre siguiente(carpeta.ruta);
  REQUIRE(siguiente.anterior().has_value());
  CHECK(siguiente.anterior()->como == ComoSeCerro::bien);
  CHECK(siguiente.anterior()->codigo == 0);
}
