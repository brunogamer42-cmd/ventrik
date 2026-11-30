#include <winsock2.h>
#include <windows.h>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <type_traits>
#include <vector>

#include "directory/libro.h"
#include <doctest/doctest.h>

using namespace ventrik;
using namespace ventrik::directorio;

static_assert(std::is_same<decltype(&Libro::dificultad), std::uint8_t (Libro::*)(Instante) const>::value, "dificultad");
static_assert(std::is_same<decltype(&Libro::sin_lista_hasta), Instante (Libro::*)() const>::value, "sin_lista_hasta");
static_assert(std::is_same<decltype(&Libro::es_renovacion),
                           bool (Libro::*)(const Huella&, const red::Direccion&, const protocolo::FichaAnotada&) const>::value,
              "es_renovacion");
static_assert(std::is_same<decltype(&Libro::anotar),
                           Respuesta (Libro::*)(const protocolo::DirectorioAnotar&, const Huella&, const red::Direccion&,
                                                std::uint16_t, const Eleccion&, Instante)>::value,
              "anotar");
static_assert(std::is_same<decltype(&Libro::dar_de_baja), bool (Libro::*)(const Huella&)>::value, "dar_de_baja");
static_assert(std::is_same<decltype(&Libro::por_comprobar), std::vector<PorComprobar> (Libro::*)(Instante, std::size_t)>::value,
              "por_comprobar");
static_assert(std::is_same<decltype(&Libro::esperar), void (Libro::*)(const Huella&, Instante)>::value, "esperar");
static_assert(std::is_same<decltype(&Libro::esperar_nombre), bool (Libro::*)(const Huella&, Instante)>::value,
              "esperar_nombre");
static_assert(std::is_same<decltype(&Libro::comprobada), TrasComprobar (Libro::*)(const Huella&, bool, Instante)>::value,
              "comprobada");
static_assert(std::is_same<decltype(&Libro::soltar_nombres), std::vector<NombreConocido> (Libro::*)()>::value,
              "soltar_nombres");
static_assert(std::is_same<decltype(&Libro::vencer), std::vector<Huella> (Libro::*)(Instante)>::value, "vencer");
static_assert(std::is_same<decltype(&Libro::proximo_vencimiento), std::optional<Instante> (Libro::*)() const>::value,
              "proximo_vencimiento");
static_assert(std::is_same<decltype(&Libro::proxima_comprobacion), std::optional<Instante> (Libro::*)() const>::value,
              "proxima_comprobacion");
static_assert(std::is_same<decltype(&Libro::foto), std::shared_ptr<const Foto> (Libro::*)(Instante, std::uint64_t)>::value,
              "foto");
static_assert(std::is_same<decltype(&Libro::cuantas), std::size_t (Libro::*)() const>::value, "cuantas");
static_assert(std::is_same<decltype(&Libro::listadas), std::size_t (Libro::*)() const>::value, "listadas");
static_assert(std::is_same<decltype(&Libro::llenado), const Llenado& (Libro::*)() const>::value, "llenado");
static_assert(std::is_same<decltype(&Libro::tiene_ip), bool (Libro::*)(const red::Direccion&) const>::value, "tiene_ip");
static_assert(std::is_same<decltype(&Libro::buscar), const Anotada* (Libro::*)(const Huella&) const>::value, "buscar");
static_assert(std::is_constructible<Libro, const OpcionesDirectorio&, Instante>::value, "constructor");
static_assert(!std::is_default_constructible<Libro>::value, "sin constructor vacio");

TEST_CASE("DirectorioCabLibroSeConstruyeConOpcionesYArranque") {
  CHECK((std::is_constructible<Libro, const OpcionesDirectorio&, Instante>::value));
  CHECK_FALSE(std::is_default_constructible<Libro>::value);
}
