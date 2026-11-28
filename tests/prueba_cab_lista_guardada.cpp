#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <type_traits>
#include <vector>

#include <gsl/gsl>

#include <doctest/doctest.h>

#include "client/lista_guardada.h"

using ventrik::cliente::ListaGuardada;

static_assert(ventrik::cliente::kMaximoArchivoLista == ventrik::protocolo::kMaximoBytesDeLista + 64);
static_assert(ventrik::cliente::kMaximoArchivoLista == 1048640);
static_assert(std::is_same_v<decltype(ListaGuardada::directorio), ventrik::cifrado::Huella::Bytes>);
static_assert(std::is_same_v<decltype(ListaGuardada::version), std::uint64_t>);
static_assert(std::is_same_v<decltype(ListaGuardada::fecha_ms), std::uint64_t>);
static_assert(std::is_same_v<decltype(ListaGuardada::fichas), std::vector<ventrik::protocolo::FichaPublica>>);
static_assert(std::is_same_v<decltype(&ventrik::cliente::armar_lista_guardada),
                             std::vector<std::uint8_t> (*)(const ListaGuardada&)>);
static_assert(std::is_same_v<decltype(&ventrik::cliente::leer_lista_guardada),
                             std::optional<ListaGuardada> (*)(gsl::span<const std::uint8_t>,
                                                              const ventrik::cifrado::Huella::Bytes&,
                                                              const ventrik::protocolo::ReglasDeEnlace&)>);
static_assert(std::is_same_v<decltype(&ventrik::cliente::archivo_de_lista),
                             std::wstring (*)(const std::wstring&, const ventrik::cifrado::Huella::Bytes&)>);
static_assert(std::is_same_v<decltype(&ventrik::cliente::cargar_lista_guardada),
                             std::optional<ListaGuardada> (*)(const std::wstring&, const ventrik::cifrado::Huella::Bytes&,
                                                              const ventrik::protocolo::ReglasDeEnlace&)>);
static_assert(std::is_same_v<decltype(&ventrik::cliente::guardar_lista_guardada),
                             bool (*)(const std::wstring&, const ListaGuardada&)>);
static_assert(std::is_same_v<decltype(&ventrik::cliente::borrar_lista_guardada),
                             bool (*)(const std::wstring&, const ventrik::cifrado::Huella::Bytes&)>);

TEST_CASE("ListaGuardadaTipos") {
  const ListaGuardada vacia;
  CHECK(vacia.directorio == ventrik::cifrado::Huella::Bytes{});
  CHECK(vacia.version == 0);
  CHECK(vacia.fecha_ms == 0);
  CHECK(vacia.fichas.empty());
  CHECK(ventrik::cliente::kMaximoArchivoLista == 1048576 + 64);
}
