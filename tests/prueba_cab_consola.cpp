#include <atomic>
#include <cstdint>
#include <string>
#include <string_view>
#include <type_traits>

#include <windows.h>

#include "common/protocol/caminos.h"
#include "common/red/red.h"
#include "relay/consola.h"
#include <doctest/doctest.h>

TEST_CASE("CabConsola") {
  using namespace ventrik;
  static_assert(std::is_same_v<decltype(&relay::escribir_linea), void (*)(std::string_view)>);
  static_assert(std::is_same_v<decltype(&relay::camino_del_enlace), protocolo::Camino (*)(const std::string&, std::uint16_t)>);
  static_assert(std::is_same_v<decltype(&relay::sigue_andando), const std::atomic<bool>& (*)()>);
  static_assert(std::is_same_v<decltype(&relay::atender_cierre), bool (*)(HANDLE, HANDLE&, const red::Despertador*)>);
  static_assert(std::is_same_v<decltype(&relay::soltar_cierre), void (*)()>);
  CHECK(std::is_same_v<decltype(relay::sigue_andando()), const std::atomic<bool>&>);
}
