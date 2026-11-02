#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <gsl/gsl>

#include "common/cifrado/boveda.h"
#include "common/cifrado/secreto.h"
#include "common/cifrado/sobre.h"
#include "common/protocol/pedidos.h"
#include "common/protocol/transferencias.h"

namespace ventrik::servidor {
constexpr std::array<std::uint8_t, 4> kMarcaAlmacen = {'V', 'K', 'A', 'R'};
constexpr std::uint8_t kVersionAlmacen = 1;
constexpr std::size_t kBytesCabeceraAlmacen = 32;
constexpr std::size_t kBytesExtraPedazoCifrado = cifrado::kBytesNonce + cifrado::kBytesEtiqueta;
constexpr std::size_t kBytesAsociadosPedazo = protocolo::kBytesIdArchivo + 8 + 1 + 8;
constexpr wchar_t kSubcarpetaArchivos[] = L"\\archivos_ventrik";
constexpr wchar_t kArchivoMarcaCarpeta[] = L"\\carpeta_ventrik.dat";
constexpr wchar_t kSubcarpetaAnalisis[] = L"\\analisis";
constexpr wchar_t kExtensionAlmacen[] = L".vka";
constexpr wchar_t kExtensionTemporal[] = L".vkt";
constexpr wchar_t kExtensionAnalisis[] = L".vkc";

struct CabeceraAlmacen {
  bool cifrado = false;
  std::uint64_t tamano = 0;
  protocolo::IdArchivo id{};
};

std::array<std::uint8_t, kBytesCabeceraAlmacen> armar_cabecera(const CabeceraAlmacen& cabecera);
std::optional<CabeceraAlmacen> leer_cabecera(gsl::span<const std::uint8_t> bytes);

std::string a_hexa(const protocolo::IdArchivo& id);
std::wstring nombre_con(const protocolo::IdArchivo& id, std::wstring_view extension);
std::optional<protocolo::IdArchivo> id_con(std::wstring_view nombre, std::wstring_view extension);
std::wstring nombre_en_disco(const protocolo::IdArchivo& id);
std::optional<protocolo::IdArchivo> id_de_nombre(std::wstring_view nombre);

std::uint64_t pedazos_de(std::uint64_t tamano);
std::uint64_t largo_del_pedazo(std::uint64_t tamano, std::uint64_t numero);
std::uint64_t lugar_del_pedazo(bool cifrado, std::uint64_t numero);
std::uint64_t pedazos_enteros_en_disco(bool cifrado, std::uint64_t tamano, std::uint64_t largo_en_disco);

std::optional<cifrado::Boveda> maestra_de_archivos(const cifrado::Boveda& boveda);
std::optional<cifrado::Secreto> clave_de_archivo(const cifrado::Boveda& maestra, const protocolo::IdArchivo& id);

std::array<std::uint8_t, kBytesAsociadosPedazo> asociados_del_pedazo(const protocolo::IdArchivo& id,
                                                                      std::uint64_t numero, std::uint64_t tamano);

std::optional<std::vector<std::uint8_t>> sellar_pedazo(const cifrado::Secreto& clave, const protocolo::IdArchivo& id,
                                                       std::uint64_t numero, std::uint64_t tamano,
                                                       gsl::span<const std::uint8_t> claro);
std::optional<cifrado::Secreto> abrir_pedazo(const cifrado::Secreto& clave, const protocolo::IdArchivo& id,
                                             std::uint64_t numero, std::uint64_t tamano,
                                             gsl::span<const std::uint8_t> sellado);

struct DatosDelArchivo {
  std::string nombre;
  protocolo::TipoArchivo tipo = protocolo::TipoArchivo::otro;
  protocolo::HuellaArchivo huella{};
  bool con_contrasena = false;
};

std::vector<std::uint8_t> armar_datos(const DatosDelArchivo& datos);
std::optional<DatosDelArchivo> leer_datos(gsl::span<const std::uint8_t> bytes);
std::optional<std::vector<std::uint8_t>> sellar_datos(const cifrado::Secreto& clave, const protocolo::IdArchivo& id,
                                                      const DatosDelArchivo& datos);
std::optional<DatosDelArchivo> abrir_datos(const cifrado::Secreto& clave, const protocolo::IdArchivo& id,
                                           gsl::span<const std::uint8_t> sellados);

}
