#include <winsock2.h>
#include <windows.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <type_traits>
#include <variant>
#include <vector>

#include <gsl/gsl>

#include "directory/libro_piezas.h"
#include <doctest/doctest.h>

using namespace ventrik;
using namespace ventrik::directorio;

static_assert(std::is_same<Huella, cifrado::Huella::Bytes>::value, "huella");
static_assert(std::is_same<ClaveAnotada, decltype(protocolo::DirectorioAnotar::clave)>::value, "clave");
static_assert(std::is_same<Respuesta, std::variant<protocolo::DirectorioAnotado, protocolo::DirectorioNegado>>::value,
              "respuesta");
static_assert(std::is_same<decltype(&es_direccion_propia),
                           bool (*)(const red::Direccion&, gsl::span<const red::Subred>)>::value,
              "es_direccion_propia");
static_assert(std::is_same<decltype(&elegir_camino),
                           Eleccion (*)(const protocolo::FichaAnotada&, const red::Direccion&, const DondeEstoy&)>::value,
              "elegir_camino");
static_assert(std::is_same<decltype(DondeEstoy::relays_propios), gsl::span<const protocolo::EnlaceDeRelay>>::value,
              "relays_propios");
static_assert(std::is_same<decltype(DondeEstoy::redes), gsl::span<const red::Subred>>::value, "redes");
static_assert(std::is_same<decltype(Anotada::vence), Instante>::value, "vence");
static_assert(std::is_same<decltype(Anotada::lugar), LugarDeFicha>::value, "lugar");
static_assert(std::is_same<decltype(Anotada::fallas), std::size_t>::value, "fallas");
static_assert(std::is_same<decltype(PorComprobar::quien), red::ClaveDeIp>::value, "quien");
static_assert(std::is_same<decltype(Foto::marcos), std::vector<std::vector<std::uint8_t>>>::value, "marcos");

TEST_CASE("DirectorioCabLibroPiezasDondeEstoyYEleccion") {
  const DondeEstoy donde{};
  CHECK_FALSE(donde.ip_publica.has_value());
  CHECK_FALSE(donde.esperando_ip_publica);
  CHECK(donde.relays_propios.empty());
  CHECK(donde.redes.empty());
  const Eleccion eleccion{};
  CHECK_FALSE(eleccion.negativa.has_value());
  CHECK_FALSE(eleccion.directo.has_value());
  CHECK_FALSE(eleccion.relay.has_value());
  CHECK_FALSE(eleccion.por_relay);
  CHECK_FALSE(eleccion.relay_propio);
  CHECK_FALSE(eleccion.propia);
  CHECK_FALSE(eleccion.rehacer_redes);
}

TEST_CASE("DirectorioCabLibroPiezasAnotadaValoresDeFabrica") {
  const Anotada anotada{};
  for (const std::uint8_t byte : anotada.clave) {
    CHECK(byte == 0);
  }
  CHECK_FALSE(anotada.relay_anotado.has_value());
  CHECK_FALSE(anotada.lugar.relay.has_value());
  CHECK_FALSE(anotada.por_relay);
  CHECK_FALSE(anotada.relay_propio);
  CHECK_FALSE(anotada.propia);
  CHECK(anotada.bytes == 0);
  CHECK_FALSE(anotada.listada);
  CHECK_FALSE(anotada.ya_paso);
  CHECK_FALSE(anotada.comprobando);
  CHECK(anotada.fallas == 0);
  CHECK(anotada.vence == Instante{});
  CHECK(anotada.proxima_comprobacion == Instante{});
  CHECK(anotada.ultima_comprobacion == Instante{});
  CHECK(anotada.buscando_nombre_desde == Instante{});
  CHECK(anotada.nombre_guardado == Instante{});
  CHECK(anotada.ultimo_nombre.empty());
}

TEST_CASE("DirectorioCabLibroPiezasPorComprobarTrasComprobarYFoto") {
  const PorComprobar por_comprobar{};
  CHECK_FALSE(por_comprobar.por_relay);
  CHECK_FALSE(por_comprobar.relay_propio);
  CHECK_FALSE(por_comprobar.ya_paso);
  const TrasComprobar tras{};
  CHECK(tras.estado == TrasComprobar::Estado::nada);
  CHECK_FALSE(tras.por_relay);
  CHECK_FALSE(tras.propia);
  CHECK_FALSE(tras.ya_paso);
  CHECK(TrasComprobar::Estado::nada != TrasComprobar::Estado::listada);
  CHECK(TrasComprobar::Estado::fallo != TrasComprobar::Estado::sacada);
  const Foto foto{};
  CHECK(foto.version == 0);
  CHECK(foto.marcos.empty());
  CHECK(foto.bytes == 0);
}
