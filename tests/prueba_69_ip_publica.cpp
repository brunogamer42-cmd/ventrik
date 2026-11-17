#include <cstdint>
#include <optional>
#include <ostream>
#include <string>
#include <string_view>

#include <doctest/doctest.h>

#include "client/ui/hostear.h"
#include "common/textos.h"

namespace ventrik::ui {
std::string ip_publica_para_mostrar(Idioma idioma, const RedDelPaso& red);
}

namespace {
ventrik::ui::RedDelPaso red_con(std::uint32_t ipv4) {
  ventrik::ui::RedDelPaso red;
  ventrik::red::Direccion direccion;
  direccion.ipv4 = ipv4;
  red.prueba = ventrik::cliente::PruebaDesdeInternet{ventrik::cliente::Alcance::responde, direccion,
                                                      ventrik::protocolo::EstadoUpnp::apagado};
  return red;
}
}

TEST_CASE("IpPublica69: solo se muestra una direccion publica") {
  const auto es = ventrik::elegir_idioma("es");
  const std::string no_se_sabe(ventrik::texto(es, ventrik::Clave::hostear_red_no_se_sabe));
  CHECK(ventrik::ui::ip_publica_para_mostrar(es, red_con(0x08080808)) == "8.8.8.8");
  CHECK(ventrik::ui::ip_publica_para_mostrar(es, red_con(0xC0A80099)) == no_se_sabe);
  CHECK(ventrik::ui::ip_publica_para_mostrar(es, red_con(0x0A000001)) == no_se_sabe);
  CHECK(ventrik::ui::ip_publica_para_mostrar(es, red_con(0xAC100001)) == no_se_sabe);
  CHECK(ventrik::ui::ip_publica_para_mostrar(es, red_con(0x7F000001)) == no_se_sabe);
  CHECK(ventrik::ui::ip_publica_para_mostrar(es, red_con(0xA9FE0101)) == no_se_sabe);
  CHECK(ventrik::ui::ip_publica_para_mostrar(es, red_con(0x64400001)) == no_se_sabe);
  CHECK(ventrik::ui::ip_publica_para_mostrar(es, red_con(0x64800001)) == "100.128.0.1");
}

TEST_CASE("IpPublica69: sin prueba pregunta o no se sabe") {
  const auto es = ventrik::elegir_idioma("es");
  ventrik::ui::RedDelPaso red;
  CHECK(ventrik::ui::ip_publica_para_mostrar(es, red) == ventrik::texto(es, ventrik::Clave::hostear_red_no_se_sabe));
  red.probando = true;
  CHECK(ventrik::ui::ip_publica_para_mostrar(es, red) == ventrik::texto(es, ventrik::Clave::hostear_red_preguntando));
}
