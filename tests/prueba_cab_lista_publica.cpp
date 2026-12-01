#include <chrono>
#include <cstdint>
#include <functional>
#include <optional>
#include <type_traits>
#include <vector>

#include "server/lista_publica.h"
#include <doctest/doctest.h>

using namespace ventrik;
using namespace ventrik::servidor;

static_assert(kEntreCambiosDeFicha == std::chrono::seconds(60), "");
static_assert(kPrimeraEsperaSinRespuesta == std::chrono::seconds(60), "");
static_assert(kMaximaEsperaSinRespuesta == std::chrono::seconds(1800), "");
static_assert(kMinimaEsperaParaRenovar == std::chrono::seconds(60), "");
static_assert(kMaximaEsperaParaRenovar == std::chrono::seconds(300), "");
static_assert(kMaximaEsperaTrasNegado == std::chrono::seconds(86400), "");
static_assert(kEntrePruebasDeTrabajo == std::chrono::seconds(3600), "");
static_assert(kEsperaDeFichaInvalida == std::chrono::seconds(600), "");
static_assert(kEsperaDeVersionVieja == std::chrono::seconds(1800), "");
static_assert(std::is_same<decltype(DatosParaLista::canales), std::vector<protocolo::CanalDeFicha>>::value, "");
static_assert(std::is_same<decltype(FichaArmada::ficha), std::optional<protocolo::FichaAnotada>>::value, "");
static_assert(std::is_same<decltype(DirectorioActivo::ip), std::optional<red::Direccion>>::value, "");
static_assert(std::is_same<decltype(&TopePorIp::tomar), bool (TopePorIp::*)(const red::Direccion&, Instante)>::value,
              "");
static_assert(std::is_constructible<TopePorIp, double, double, double, double, std::size_t, std::uint16_t>::value, "");
static_assert(std::is_same<Firmar, std::function<std::optional<std::vector<std::uint8_t>>(gsl::span<const std::uint8_t>)>>::value,
              "");

TEST_CASE("ListaPublicaCabeceraDeclara") {
  const DatosParaLista datos;
  CHECK(datos.nivel == Nivel::basico);
  CHECK(datos.puerto == 0);
  CHECK(datos.canales.empty());
  const FichaArmada armada;
  CHECK_FALSE(armada.ficha.has_value());
  CHECK(armada.si_no_hay == protocolo::EstadoDeLista::esperando);
  const DirectorioActivo activo;
  CHECK_FALSE(activo.ip.has_value());
}
