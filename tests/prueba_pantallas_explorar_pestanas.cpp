#include <algorithm>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "pantallas_explorar_de_prueba.h"

using namespace pantalla_de_prueba;

namespace {

constexpr int kPublicos = static_cast<int>(ui::PestanaExplorar::publicos);
constexpr int kRedLocal = static_cast<int>(ui::PestanaExplorar::red_local);
constexpr int kGuardados = static_cast<int>(ui::PestanaExplorar::guardados);

const std::vector<cliente::ServidorGuardado>& unos_guardados() {
  static const std::vector<cliente::ServidorGuardado> guardados = {guardado_numero(1), guardado_numero(2)};
  return guardados;
}

ui::PantallaExplorar con_pestana(ui::PestanaExplorar pestana, const char* codigo = "es") {
  auto pantalla = pantalla_publicos(fichas_numeradas(3), codigo);
  pantalla.pestana = pestana;
  pantalla.guardados = &unos_guardados();
  return pantalla;
}

Pedidos con_clics(SinVentana& sin_ventana, ui::PantallaExplorar& pantalla) {
  const auto elegida = pantalla.publicos.elegida;
  const auto filtro = pantalla.publicos.filtro;
  return barrer(dibujo_de_explorar(sin_ventana, pantalla), sin_ventana.tamano(), true,
                [&] {
                  pantalla.publicos.elegida = elegida;
                  pantalla.publicos.filtro = filtro;
                  pantalla.publicos.rehacer = true;
                },
                17.0f, 11.0f);
}

float maximo(const std::vector<float>& xs) { return *std::max_element(xs.begin(), xs.end()); }
float minimo(const std::vector<float>& xs) { return *std::min_element(xs.begin(), xs.end()); }

}

TEST_CASE("LasTresPestanasSinPronto") {
  const std::vector<std::pair<ui::PestanaExplorar, std::set<int>>> casos = {
      {ui::PestanaExplorar::publicos, {kRedLocal, kGuardados}},
      {ui::PestanaExplorar::red_local, {kPublicos, kGuardados}},
      {ui::PestanaExplorar::guardados, {kPublicos, kRedLocal}}};
  for (const char* codigo : {"es", "en"}) {
    for (const auto& [activa, esperadas] : casos) {
      SinVentana sin_ventana(1.0f, ImVec2(1376, 768));
      auto pantalla = con_pestana(activa, codigo);
      const Pedidos pedidos = con_clics(sin_ventana, pantalla);
      CAPTURE(static_cast<int>(activa));
      CHECK(pedidos.pestanas == esperadas);
      CHECK(pantalla.pestana == activa);
    }
  }
}

TEST_CASE("ElegirPestanaPidePestana") {
  SinVentana sin_ventana(1.0f, ImVec2(1376, 768));
  auto desde_red_local = con_pestana(ui::PestanaExplorar::red_local);
  const Pedidos primero = con_clics(sin_ventana, desde_red_local);
  REQUIRE(primero.x_de_pestana.count(kPublicos) == 1);
  REQUIRE(primero.x_de_pestana.count(kGuardados) == 1);
  CHECK(maximo(primero.x_de_pestana.at(kPublicos)) < minimo(primero.x_de_pestana.at(kGuardados)));
  CHECK(primero.x_de_pestana.count(kRedLocal) == 0);
  auto desde_publicos = con_pestana(ui::PestanaExplorar::publicos);
  const Pedidos segundo = con_clics(sin_ventana, desde_publicos);
  REQUIRE(segundo.x_de_pestana.count(kRedLocal) == 1);
  REQUIRE(segundo.x_de_pestana.count(kGuardados) == 1);
  CHECK(maximo(segundo.x_de_pestana.at(kRedLocal)) < minimo(segundo.x_de_pestana.at(kGuardados)));
  CHECK(minimo(segundo.x_de_pestana.at(kRedLocal)) > minimo(primero.x_de_pestana.at(kPublicos)));
  CHECK(segundo.x_de_pestana.count(kPublicos) == 0);
}

TEST_CASE("LasTresPestanasSeDibujanATodosLosTamanosYSinClicNoPiden") {
  for (const auto& [escala, tamano] : escalas_y_tamanos()) {
    for (const char* codigo : {"es", "en"}) {
      for (const auto activa :
           {ui::PestanaExplorar::publicos, ui::PestanaExplorar::red_local, ui::PestanaExplorar::guardados}) {
        SinVentana sin_ventana(escala, tamano);
        auto pantalla = con_pestana(activa, codigo);
        const Pedidos pedidos = barrer(dibujo_de_explorar(sin_ventana, pantalla), tamano, false);
        CHECK(pedidos.nada());
        CHECK(pedidos.cuadros > 0);
      }
    }
  }
}

TEST_CASE("CadaPestanaPideSoloLoSuyo") {
  SinVentana sin_ventana(1.0f, ImVec2(1376, 768));
  auto publicos = con_pestana(ui::PestanaExplorar::publicos);
  const Pedidos en_publicos = con_clics(sin_ventana, publicos);
  CHECK_FALSE(en_publicos.elegir.empty());
  CHECK(en_publicos.conectar_guardado.empty());
  auto guardados = con_pestana(ui::PestanaExplorar::guardados);
  const Pedidos en_guardados = con_clics(sin_ventana, guardados);
  CHECK(en_guardados.conectar_guardado == std::set<std::size_t>{0, 1});
  CHECK(en_guardados.elegir.empty());
  CHECK(en_guardados.conectar_ficha.empty());
  CHECK(en_guardados.estrella.empty());
  auto red_local = con_pestana(ui::PestanaExplorar::red_local);
  const Pedidos en_red_local = con_clics(sin_ventana, red_local);
  CHECK(en_red_local.conectar_guardado.empty());
  CHECK(en_red_local.elegir.empty());
  CHECK(en_red_local.conectar_ficha.empty());
  CHECK(en_red_local.directorio.empty());
}
