#include <atomic>
#include <chrono>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <type_traits>
#include <vector>

#include <doctest/doctest.h>

#include "client/explorar_publicos.h"

using ventrik::cliente::EstadoPublicos;
using ventrik::cliente::ExplorarPublicos;
using ventrik::cliente::Medidores;

static_assert(ventrik::cliente::kDormidoSinPantalla == std::chrono::hours(24));
static_assert(std::is_same_v<decltype(EstadoPublicos::fichas), std::vector<ventrik::protocolo::FichaPublica>>);
static_assert(std::is_same_v<decltype(EstadoPublicos::lista_nueva), bool>);
static_assert(std::is_same_v<decltype(EstadoPublicos::version), std::uint64_t>);
static_assert(std::is_same_v<decltype(EstadoPublicos::fecha_ms), std::uint64_t>);
static_assert(std::is_same_v<decltype(EstadoPublicos::bajando), bool>);
static_assert(std::is_same_v<decltype(EstadoPublicos::midiendo), bool>);
static_assert(std::is_same_v<decltype(EstadoPublicos::ultimo), ventrik::cliente::ResultadoDeLista>);
static_assert(std::is_same_v<decltype(EstadoPublicos::segundos_de_espera), std::uint32_t>);
static_assert(std::is_same_v<decltype(EstadoPublicos::pings), ventrik::cliente::PingsDeExplorar>);
static_assert(std::is_same_v<decltype(EstadoPublicos::numero_de_pings), std::uint64_t>);
static_assert(std::is_same_v<decltype(EstadoPublicos::respondio), std::optional<ventrik::cifrado::Huella::Bytes>>);
static_assert(std::is_same_v<decltype(Medidores::lista),
                             std::function<ventrik::cliente::ListaBajada(const ventrik::protocolo::RelayConocido&,
                                                                         std::uint64_t, const ventrik::red::Socket*,
                                                                         const std::atomic<bool>&)>>);
static_assert(std::is_same_v<decltype(Medidores::directo),
                             std::function<std::optional<std::uint16_t>(const ventrik::red::Direccion&,
                                                                        const ventrik::red::Socket*)>>);
static_assert(std::is_same_v<decltype(Medidores::relay),
                             std::function<std::optional<std::uint16_t>(const ventrik::protocolo::RelayDeFicha&,
                                                                        const ventrik::red::Socket*)>>);
static_assert(std::is_same_v<decltype(&ventrik::cliente::nombre_para_mostrar),
                             std::string (*)(const ventrik::protocolo::RelayConocido&)>);
static_assert(std::is_same_v<decltype(&ventrik::cliente::hay_que_bajar), bool (*)(std::uint64_t, std::uint64_t)>);
static_assert(std::is_same_v<decltype(&ventrik::cliente::directorios_para_mirar),
                             std::vector<ventrik::protocolo::RelayConocido> (*)(
                                 const ventrik::cliente::Guardados&,
                                 const std::optional<ventrik::protocolo::RelayConocido>&)>);
static_assert(!std::is_copy_constructible_v<ExplorarPublicos>);
static_assert(!std::is_copy_assignable_v<ExplorarPublicos>);
static_assert(std::is_constructible_v<ExplorarPublicos>);
static_assert(std::is_constructible_v<ExplorarPublicos, std::function<void()>>);
static_assert(std::is_constructible_v<ExplorarPublicos, std::function<void()>, Medidores>);
static_assert(std::is_same_v<decltype(&ExplorarPublicos::abrir),
                             void (ExplorarPublicos::*)(std::wstring, ventrik::protocolo::RelayConocido)>);
static_assert(std::is_same_v<decltype(&ExplorarPublicos::cerrar), void (ExplorarPublicos::*)()>);
static_assert(std::is_same_v<decltype(&ExplorarPublicos::medir),
                             void (ExplorarPublicos::*)(const ventrik::protocolo::FichaPublica&)>);
static_assert(std::is_same_v<decltype(&ExplorarPublicos::visibles),
                             void (ExplorarPublicos::*)(std::vector<ventrik::protocolo::RelayDeFicha>)>);
static_assert(std::is_same_v<decltype(&ExplorarPublicos::bajar_de_nuevo), void (ExplorarPublicos::*)()>);
static_assert(std::is_same_v<decltype(&ExplorarPublicos::novedades), std::optional<EstadoPublicos> (ExplorarPublicos::*)()>);

TEST_CASE("CabeceraExplorarPublicos") {
  const EstadoPublicos estado;
  CHECK(estado.fichas.empty());
  CHECK_FALSE(estado.lista_nueva);
  CHECK(estado.version == 0);
  CHECK(estado.fecha_ms == 0);
  CHECK_FALSE(estado.bajando);
  CHECK_FALSE(estado.midiendo);
  CHECK(estado.ultimo == ventrik::cliente::ResultadoDeLista::sin_directorio);
  CHECK(estado.segundos_de_espera == 0);
  CHECK(estado.numero_de_pings == 0);
  CHECK_FALSE(estado.respondio.has_value());
}
