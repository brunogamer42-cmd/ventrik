#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <type_traits>
#include <utility>
#include <vector>

#include "directory/directorio.h"
#include <doctest/doctest.h>

using namespace ventrik;
using namespace ventrik::directorio;

TEST_CASE("DirectorioCabTipos") {
  static_assert(!std::is_copy_constructible<Directorio>::value, "el directorio no se copia");
  static_assert(!std::is_copy_assignable<Directorio>::value, "el directorio no se asigna");
  static_assert(std::is_constructible<Directorio, cifrado::IdentidadServidor&, OpcionesDirectorio, BaseDirectorio*,
                                      RegistroDelDirectorio&>::value,
                "constructor con los cuatro primeros");
  static_assert(std::is_same<Redes, std::function<std::vector<red::Subred>()>>::value, "Redes");

  static_assert(std::is_same<decltype(std::declval<const Directorio&>().puerto()), std::uint16_t>::value, "puerto");
  static_assert(std::is_same<decltype(std::declval<const Directorio&>().consultas()), std::size_t>::value, "consultas");
  static_assert(std::is_same<decltype(std::declval<const Directorio&>().proximo_despertar(Instante{})),
                             std::chrono::milliseconds>::value,
                "proximo_despertar");
  static_assert(std::is_same<decltype(std::declval<const Directorio&>().libro()), const Libro&>::value, "libro");
  static_assert(std::is_same<decltype(std::declval<const Directorio&>().despertador()), const red::Despertador&>::value,
                "despertador");
  static_assert(std::is_same<decltype(std::declval<const Directorio&>().huella()), const cifrado::Huella&>::value,
                "huella");

  static_assert(std::is_same<decltype(&Directorio::escuchar), bool (Directorio::*)()>::value, "escuchar");
  static_assert(std::is_same<decltype(&Directorio::correr), void (Directorio::*)(const std::atomic<bool>&)>::value, "correr");
  static_assert(std::is_same<decltype(&Directorio::una_vuelta), void (Directorio::*)(std::chrono::milliseconds)>::value,
                "una_vuelta");
  static_assert(std::is_same<decltype(&Directorio::armar), void (Directorio::*)(relay::Listos&, Instante) const>::value,
                "armar");
  static_assert(std::is_same<decltype(&Directorio::aceptar), void (Directorio::*)(const relay::Listos&, Instante)>::value,
                "aceptar");
  static_assert(
      std::is_same<decltype(&Directorio::avanzar_consultas), void (Directorio::*)(const relay::Listos&, Instante)>::value,
      "avanzar_consultas");
  static_assert(std::is_same<decltype(&Directorio::atender_udp), void (Directorio::*)(const relay::Listos&, Instante)>::value,
                "atender_udp");
  static_assert(std::is_same<decltype(&Directorio::empezar_comprobaciones), void (Directorio::*)(Instante)>::value,
                "empezar_comprobaciones");
  static_assert(std::is_same<decltype(&Directorio::avanzar_comprobaciones),
                             void (Directorio::*)(const relay::Listos&, Instante)>::value,
                "avanzar_comprobaciones");
  static_assert(std::is_same<decltype(&Directorio::vencer), void (Directorio::*)(Instante)>::value, "vencer");
  static_assert(std::is_same<decltype(&Directorio::guardar_nombres), void (Directorio::*)(Instante)>::value,
                "guardar_nombres");
  static_assert(std::is_same<decltype(&Directorio::avanzar_pruebas), void (Directorio::*)(Instante)>::value,
                "avanzar_pruebas");
  static_assert(std::is_same<decltype(&Directorio::rehacer_redes), void (Directorio::*)(Instante, bool)>::value,
                "rehacer_redes");

  static_assert(std::is_same<decltype(&juntar_nombres),
                             void (*)(std::vector<NombreConocido>&, std::vector<NombreConocido>, std::size_t)>::value,
                "juntar_nombres");
  CHECK(true);
}
