#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <type_traits>
#include <vector>

#include "server/nodo_del_servidor.h"
#include <doctest/doctest.h>

using namespace ventrik;
using namespace ventrik::servidor;

using Bytes = std::vector<std::uint8_t>;
using Cuerpo = gsl::span<const std::uint8_t>;

static_assert(kMaximoCuerpoSaludoDeNodo == 526, "");
static_assert(std::is_same<std::underlying_type<HolaDeNodo>::type, std::uint8_t>::value, "");
static_assert(std::is_same<std::underlying_type<PasoDeNodo>::type, std::uint8_t>::value, "");
static_assert(std::is_same<decltype(OpcionesDeNodo::puertas), std::vector<protocolo::RelayConocido>>::value, "");
static_assert(std::is_same<decltype(OpcionesDeNodo::cada), std::chrono::milliseconds>::value, "");
static_assert(std::is_same<decltype(OpcionesDeNodo::a_la_vez), std::size_t>::value, "");
static_assert(std::is_same<decltype(OpcionesDeNodo::a_la_vez_por_ip), std::size_t>::value, "");
static_assert(std::is_same<decltype(OpcionesDeNodo::intercambios_por_ip), double>::value, "");
static_assert(std::is_same<decltype(OpcionesDeNodo::ventana_por_ip), std::chrono::seconds>::value, "");
static_assert(std::is_same<decltype(OpcionesDeNodo::intercambios_por_minuto), double>::value, "");
static_assert(std::is_same<decltype(OpcionesDeNodo::subida_por_minuto), std::size_t>::value, "");
static_assert(std::is_same<decltype(OpcionesDeNodo::intercambio), protocolo::TopesDeIntercambio>::value, "");
static_assert(std::is_same<decltype(OpcionesDeNodo::comprobador), protocolo::ComprobadorDeNodo>::value, "");
static_assert(std::is_same<decltype(SalidaElegida::huella), cifrado::Huella::Bytes>::value, "");
static_assert(std::is_same<decltype(SalidaElegida::direccion), red::Direccion>::value, "");
static_assert(std::is_same<decltype(&siguiente_de_la_rueda),
                           std::optional<SalidaElegida> (*)(const std::vector<protocolo::RelayConocido>&,
                                                            const protocolo::LibretaDeNodos&, std::size_t&)>::value,
              "");
static_assert(std::is_same<decltype(&al_terminar_salida),
                           void (*)(protocolo::LibretaDeNodos&, const SalidaElegida&, bool, std::uint64_t)>::value,
              "");
static_assert(std::is_same<decltype(&fecha_de_nodo), std::uint64_t (*)()>::value, "");
static_assert(std::is_constructible<NodoDelServidor, const cifrado::Huella::Bytes&, OpcionesDeNodo>::value, "");
static_assert(!std::is_copy_constructible<NodoDelServidor>::value, "");
static_assert(!std::is_copy_assignable<NodoDelServidor>::value, "");
static_assert(std::is_same<decltype(&NodoDelServidor::atender_hola),
                           HolaDeNodo (NodoDelServidor::*)(std::uint32_t, const red::Direccion&, Cuerpo, bool,
                                                           std::uint64_t, Instante, Bytes&)>::value,
              "");
static_assert(std::is_same<decltype(&NodoDelServidor::recibir),
                           PasoDeNodo (NodoDelServidor::*)(std::uint32_t, std::uint16_t, Cuerpo, std::uint64_t,
                                                           Instante, Bytes&)>::value,
              "");
static_assert(std::is_same<decltype(&NodoDelServidor::sigue), bool (NodoDelServidor::*)(std::uint32_t, Instante)>::value,
              "");
static_assert(std::is_same<decltype(&NodoDelServidor::soltar), void (NodoDelServidor::*)(std::uint32_t)>::value, "");
static_assert(std::is_same<decltype(&NodoDelServidor::atender),
                           void (NodoDelServidor::*)(bool, std::uint64_t, Instante)>::value,
              "");
static_assert(std::is_same<decltype(&NodoDelServidor::socket_de_salida),
                           const red::Socket* (NodoDelServidor::*)() const>::value,
              "");
static_assert(std::is_same<decltype(&NodoDelServidor::salida_quiere_escribir), bool (NodoDelServidor::*)() const>::value,
              "");

TEST_CASE("CabNodoDelServidorValoresDeFabrica") {
  const OpcionesDeNodo opciones;
  CHECK(opciones.puertas.empty());
  CHECK(opciones.cada == std::chrono::minutes(5));
  CHECK(opciones.a_la_vez == 4);
  CHECK(opciones.a_la_vez_por_ip == 1);
  CHECK(opciones.intercambios_por_ip == doctest::Approx(2));
  CHECK(opciones.ventana_por_ip == std::chrono::minutes(10));
  CHECK(opciones.intercambios_por_minuto == doctest::Approx(20));
  CHECK(opciones.subida_por_minuto == 2u * 1024u * 1024u);
  CHECK(!opciones.comprobador);
  CHECK(fecha_de_nodo() > 1700000000u);
}
