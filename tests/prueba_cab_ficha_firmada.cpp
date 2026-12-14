#include <cstdint>
#include <optional>
#include <ostream>
#include <string_view>
#include <type_traits>
#include <vector>

#include "common/protocol/ficha_firmada.h"
#include <doctest/doctest.h>

using namespace ventrik;
using namespace ventrik::protocolo;

static_assert(kSegundosDeVidaDeFicha == 1800, "");
static_assert(kMargenDeRelojDeFicha == 7200, "");
static_assert(kMinimoFirmaDeFicha == 8, "");
static_assert(std::is_same<decltype(FichaFirmada::clave), cifrado::ClavePublica>::value, "");
static_assert(std::is_same<decltype(FichaFirmada::fecha), std::uint64_t>::value, "");
static_assert(std::is_same<decltype(FichaFirmada::publica), FichaPublica>::value, "");
static_assert(std::is_same<decltype(FichaFirmada::firma), std::vector<std::uint8_t>>::value, "");
static_assert(std::is_same<decltype(&lo_que_firma_la_ficha), std::vector<std::uint8_t> (*)(const FichaFirmada&)>::value, "");
static_assert(std::is_same<decltype(&firmar_ficha),
                           std::optional<FichaFirmada> (*)(const FichaPublica&, const cifrado::Clave&, std::uint64_t)>::value,
              "");
static_assert(std::is_same<decltype(&es_ficha_firmada_valida), bool (*)(const FichaFirmada&, std::uint64_t)>::value, "");
static_assert(std::is_same<decltype(&escribir_ficha_firmada), void (*)(Escritor&, const FichaFirmada&)>::value, "");
static_assert(std::is_same<decltype(&leer_ficha_firmada), void (*)(Lector&, FichaFirmada&)>::value, "");

TEST_CASE("CabFichaFirmada") {
  CHECK(std::string_view(kEtiquetaFichaFirmada) == "ventrik ficha v1");
}
