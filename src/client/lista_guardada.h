#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include <gsl/gsl>

#include "common/cifrado/huella.h"
#include "common/protocol/caminos.h"
#include "common/protocol/directorio.h"
#include "common/protocol/directorio_fichas.h"

namespace ventrik::cliente {
constexpr std::size_t kMaximoArchivoLista = protocolo::kMaximoBytesDeLista + 64;

struct ListaGuardada {
  cifrado::Huella::Bytes directorio{};
  std::uint64_t version = 0;
  std::uint64_t fecha_ms = 0;
  std::vector<protocolo::FichaPublica> fichas;
};

std::vector<std::uint8_t> armar_lista_guardada(const ListaGuardada& lista);
std::optional<ListaGuardada> leer_lista_guardada(gsl::span<const std::uint8_t> datos,
                                                 const cifrado::Huella::Bytes& directorio,
                                                 const protocolo::ReglasDeEnlace& reglas);
std::wstring archivo_de_lista(const std::wstring& carpeta, const cifrado::Huella::Bytes& directorio);
std::optional<ListaGuardada> cargar_lista_guardada(const std::wstring& carpeta,
                                                   const cifrado::Huella::Bytes& directorio,
                                                   const protocolo::ReglasDeEnlace& reglas);
bool guardar_lista_guardada(const std::wstring& carpeta, const ListaGuardada& lista);
bool borrar_lista_guardada(const std::wstring& carpeta, const cifrado::Huella::Bytes& directorio);
}
