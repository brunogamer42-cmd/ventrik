#include "client/lista_guardada.h"

#include <algorithm>
#include <set>
#include <windows.h>

#include "common/archivos.h"
#include "common/cifrado/base32.h"
#include "common/cifrado/secreto.h"
#include "common/protocol/bytes.h"
#include "common/protocol/directorio_fichas.h"

namespace ventrik::cliente {
namespace {
constexpr std::uint32_t kMarcaLista = 0x534C4B56;
constexpr std::uint16_t kFormatoLista = 1;
constexpr std::size_t kBytesDeHuellaEnNombre = 10;

std::wstring nombre_de_lista(const cifrado::Huella::Bytes& directorio) {
  const std::string letras =
      cifrado::a_base32(gsl::span<const std::uint8_t>(directorio.data(), kBytesDeHuellaEnNombre), false);
  std::wstring nombre;
  for (const char letra : letras) {
    nombre.push_back(static_cast<wchar_t>(letra));
  }
  return nombre;
}
}

std::vector<std::uint8_t> armar_lista_guardada(const ListaGuardada& lista) {
  if (lista.fichas.size() > protocolo::kMaximoFichas) {
    return {};
  }
  protocolo::Escritor escritor;
  escritor.escribir_u32(kMarcaLista);
  escritor.escribir_u16(kFormatoLista);
  escritor.escribir_bytes(
      gsl::span<const std::uint8_t>(lista.directorio.data(), lista.directorio.size()));
  escritor.escribir_u64(lista.version);
  escritor.escribir_u64(lista.fecha_ms);
  escritor.escribir_u16(static_cast<std::uint16_t>(lista.fichas.size()));
  for (const auto& ficha : lista.fichas) {
    protocolo::escribir_ficha_publica(escritor, ficha);
  }
  if (!escritor.ok() || escritor.datos().size() > kMaximoArchivoLista) {
    return {};
  }
  return escritor.datos();
}

std::optional<ListaGuardada> leer_lista_guardada(gsl::span<const std::uint8_t> datos,
                                                 const cifrado::Huella::Bytes& directorio,
                                                 const protocolo::ReglasDeEnlace& reglas) {
  if (static_cast<std::size_t>(datos.size()) > kMaximoArchivoLista) {
    return std::nullopt;
  }
  protocolo::Lector lector(datos);
  const std::uint32_t marca = lector.leer_u32();
  const std::uint16_t formato = lector.leer_u16();
  if (!lector.ok() || marca != kMarcaLista || formato != kFormatoLista) {
    return std::nullopt;
  }
  const gsl::span<const std::uint8_t> huella = lector.leer_bytes(cifrado::Huella::kBytes);
  if (!lector.ok() || !std::equal(huella.begin(), huella.end(), directorio.begin())) {
    return std::nullopt;
  }
  const std::uint64_t version = lector.leer_u64();
  const std::uint64_t fecha_ms = lector.leer_u64();
  const std::uint16_t cantidad = lector.leer_u16();
  if (!lector.ok() || static_cast<std::size_t>(cantidad) > protocolo::kMaximoFichas) {
    return std::nullopt;
  }
  ListaGuardada lista;
  lista.directorio = directorio;
  lista.version = version;
  lista.fecha_ms = fecha_ms;
  std::set<cifrado::Huella::Bytes> vistas;
  for (std::uint16_t i = 0; i < cantidad; ++i) {
    protocolo::FichaPublica ficha;
    protocolo::leer_ficha_publica(lector, ficha);
    if (!lector.ok() || !protocolo::es_ficha_publica_aceptable(ficha, reglas)) {
      return std::nullopt;
    }
    if (!vistas.insert(ficha.huella).second) {
      return std::nullopt;
    }
    lista.fichas.push_back(std::move(ficha));
  }
  if (!lector.terminado()) {
    return std::nullopt;
  }
  return lista;
}

std::wstring archivo_de_lista(const std::wstring& carpeta, const cifrado::Huella::Bytes& directorio) {
  return carpeta + L"\\lista_" + nombre_de_lista(directorio) + L".dat";
}

std::optional<ListaGuardada> cargar_lista_guardada(const std::wstring& carpeta,
                                                   const cifrado::Huella::Bytes& directorio,
                                                   const protocolo::ReglasDeEnlace& reglas) {
  const std::wstring ruta = archivo_de_lista(carpeta, directorio);
  borrar_temporales_de(ruta);
  cifrado::Secreto contenido;
  if (leer_archivo(ruta, kMaximoArchivoLista, contenido) != LecturaArchivo::leido) {
    return std::nullopt;
  }
  return leer_lista_guardada(contenido.bytes(), directorio, reglas);
}

bool guardar_lista_guardada(const std::wstring& carpeta, const ListaGuardada& lista) {
  const std::vector<std::uint8_t> datos = armar_lista_guardada(lista);
  if (datos.empty()) {
    return false;
  }
  return crear_carpetas(carpeta) &&
         escribir_archivo_completo(archivo_de_lista(carpeta, lista.directorio), datos);
}

bool borrar_lista_guardada(const std::wstring& carpeta, const cifrado::Huella::Bytes& directorio) {
  const std::wstring ruta = archivo_de_lista(carpeta, directorio);
  if (DeleteFileW(ruta.c_str()) != 0) {
    return true;
  }
  const DWORD error = GetLastError();
  return error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND;
}
}
