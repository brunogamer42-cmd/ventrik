#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

#include <doctest/doctest.h>

#include "client/busqueda_publica.h"

using ventrik::cliente::FichaBuscable;
using ventrik::cliente::FilaPublica;
using ventrik::cliente::Filtro;
using ventrik::cliente::OrdenPublico;
using ventrik::cliente::Pais;

static_assert(std::is_same_v<std::underlying_type_t<OrdenPublico>, std::uint8_t>);
static_assert(static_cast<int>(OrdenPublico::ping) == 0);
static_assert(static_cast<int>(OrdenPublico::personas) == 1);
static_assert(static_cast<int>(OrdenPublico::nombre) == 2);
static_assert(std::is_same_v<decltype(Filtro::texto), std::string>);
static_assert(std::is_same_v<decltype(Filtro::categoria), std::uint8_t>);
static_assert(std::is_same_v<decltype(Filtro::pais), std::string>);
static_assert(std::is_same_v<decltype(Filtro::con_lugar), bool>);
static_assert(std::is_same_v<decltype(Filtro::sin_contrasena), bool>);
static_assert(std::is_same_v<decltype(Filtro::orden), OrdenPublico>);
static_assert(std::is_same_v<decltype(Pais::codigo), std::string>);
static_assert(std::is_same_v<decltype(Pais::nombre), std::string>);
static_assert(std::is_same_v<decltype(FichaBuscable::nombre), std::wstring>);
static_assert(std::is_same_v<decltype(FichaBuscable::otros), std::wstring>);
static_assert(std::is_same_v<decltype(FichaBuscable::forma), std::wstring>);
static_assert(std::is_same_v<decltype(FichaBuscable::parece_falso), bool>);
static_assert(std::is_same_v<decltype(FichaBuscable::guardado), bool>);
static_assert(std::is_same_v<decltype(FilaPublica::cual), std::size_t>);
static_assert(std::is_same_v<decltype(FilaPublica::por_nombre), bool>);
static_assert(std::is_same_v<decltype(&ventrik::cliente::leer_paises), std::vector<Pais> (*)(std::string_view)>);
static_assert(std::is_same_v<decltype(&ventrik::cliente::preparar),
                             std::vector<FichaBuscable> (*)(const std::vector<ventrik::protocolo::FichaPublica>&,
                                                            const std::vector<Pais>&)>);
static_assert(std::is_same_v<decltype(&ventrik::cliente::marcar_publicas),
                             void (*)(std::vector<FichaBuscable>&, const std::vector<ventrik::protocolo::FichaPublica>&,
                                      const std::vector<ventrik::cliente::ServidorGuardado>&)>);
static_assert(std::is_same_v<decltype(&ventrik::cliente::filtrar),
                             std::vector<FilaPublica> (*)(const std::vector<ventrik::protocolo::FichaPublica>&,
                                                          const std::vector<FichaBuscable>&, const Filtro&,
                                                          const ventrik::cliente::PingsDeExplorar&)>);
static_assert(std::is_same_v<decltype(&ventrik::cliente::guardado_igual),
                             std::optional<std::size_t> (*)(const ventrik::protocolo::FichaPublica&,
                                                            const std::vector<ventrik::cliente::ServidorGuardado>&)>);
static_assert(std::is_same_v<decltype(&ventrik::cliente::destino_de),
                             ventrik::red::Direccion (*)(const ventrik::protocolo::FichaPublica&)>);
static_assert(std::is_same_v<decltype(&ventrik::cliente::guardado_de_ficha),
                             ventrik::cliente::ServidorGuardado (*)(const ventrik::protocolo::FichaPublica&,
                                                                    std::string_view, std::uint64_t)>);
static_assert(std::is_same_v<decltype(&ventrik::cliente::en_red_local),
                             std::optional<std::size_t> (*)(const ventrik::protocolo::FichaPublica&,
                                                            const std::vector<ventrik::cliente::Encontrado>&)>);

TEST_CASE("CabeceraBusquedaPublica") {
  const Filtro filtro;
  CHECK(filtro.texto.empty());
  CHECK(filtro.categoria == 0);
  CHECK(filtro.pais.empty());
  CHECK_FALSE(filtro.con_lugar);
  CHECK_FALSE(filtro.sin_contrasena);
  CHECK(filtro.orden == OrdenPublico::ping);
  CHECK(std::string(ventrik::cliente::kSinPais) == "--");
  const FichaBuscable buscable;
  CHECK_FALSE(buscable.parece_falso);
  CHECK_FALSE(buscable.guardado);
  const FilaPublica fila;
  CHECK(fila.cual == 0);
  CHECK(fila.por_nombre);
}
