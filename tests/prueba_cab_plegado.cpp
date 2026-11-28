#include <cstdint>
#include <string>
#include <string_view>
#include <type_traits>

#include "common/plegado.h"
#include <doctest/doctest.h>

TEST_CASE("CabPlegado: la cabecera") {
  using namespace ventrik;
  static_assert(kMaximoBytesPlegado == 1024);
  static_assert(std::is_same_v<decltype(Plegado::busqueda), std::wstring>);
  static_assert(std::is_same_v<decltype(Plegado::base), std::wstring>);
  static_assert(std::is_same_v<decltype(Plegado::forma_de_letras), std::wstring>);
  static_assert(std::is_same_v<decltype(Plegado::forma), std::wstring>);
  static_assert(std::is_same_v<std::underlying_type_t<Parecido>, std::uint8_t>);
  static_assert(static_cast<int>(Parecido::distintos) == 0);
  static_assert(static_cast<int>(Parecido::iguales) == 1);
  static_assert(static_cast<int>(Parecido::imitacion) == 2);
  static_assert(static_cast<int>(Parecido::se_parece) == 3);
  static_assert(std::is_same_v<decltype(plegar), Plegado(std::string_view)>);
  static_assert(std::is_same_v<decltype(parecido), Parecido(const Plegado&, const Plegado&)>);
  static_assert(std::is_same_v<decltype(es_nombre_de_fabrica), bool(std::string_view)>);
  const Plegado vacio;
  CHECK(vacio.busqueda.empty());
  CHECK(vacio.base.empty());
  CHECK(vacio.forma_de_letras.empty());
  CHECK(vacio.forma.empty());
}
