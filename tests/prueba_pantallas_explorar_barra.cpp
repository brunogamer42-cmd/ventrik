#include <set>
#include <vector>

#include "pantallas_explorar_de_prueba.h"

using namespace pantalla_de_prueba;

namespace {

const ImVec2 kDesde(28, 60);

Dibujo dibujo_barra(SinVentana& sin_ventana, ui::PantallaExplorar& pantalla, float* alto = nullptr) {
  return [&sin_ventana, &pantalla, alto](ImVec2 mouse, bool clic) {
    ui::PedidoExplorar pedido;
    sin_ventana.cuadro(
        [&] {
          const float usado = ui::dibujar_barra_publicos(pantalla, pedido, kDesde, sin_ventana.tamano().x - 56);
          if (alto) {
            *alto = usado;
          }
        },
        mouse, clic);
    return pedido;
  };
}

Pedidos con_clics(SinVentana& sin_ventana, ui::PantallaExplorar& pantalla) {
  return barrer(dibujo_barra(sin_ventana, pantalla), sin_ventana.tamano(), true, {}, 17.0f, 11.0f);
}

}

TEST_CASE("BarraSinClicNoPideNadaATodosLosTamanos") {
  for (const auto& [escala, tamano] : escalas_y_tamanos()) {
    for (const char* codigo : {"es", "en"}) {
      SinVentana sin_ventana(escala, tamano);
      auto pantalla = pantalla_publicos(fichas_numeradas(40), codigo);
      float alto = -1;
      const Pedidos pedidos = barrer(dibujo_barra(sin_ventana, pantalla, &alto), tamano, false);
      CHECK(pedidos.nada());
      CHECK(pedidos.cuadros > 0);
      CHECK(alto > 0);
      CHECK(alto < tamano.y / 2);
      CHECK(pantalla.publicos.filas.empty());
      CHECK(pantalla.publicos.estado.fichas.size() == 40);
    }
  }
}

TEST_CASE("BarraSinDirectoriosNoDibujaNiPide") {
  SinVentana sin_ventana(1.0f, ImVec2(1376, 768));
  auto pantalla = pantalla_publicos(fichas_numeradas(4));
  pantalla.publicos.directorios.clear();
  pantalla.publicos.con_oficial = false;
  float alto = -1;
  dibujo_barra(sin_ventana, pantalla, &alto)(ImVec2(5, 5), false);
  CHECK(alto == 0);
  const Pedidos pedidos = con_clics(sin_ventana, pantalla);
  CHECK(pedidos.nada());
  CHECK(pantalla.publicos.directorios.empty());
}

TEST_CASE("BarraCambiarDirectorioPideDirectorio") {
  SinVentana sin_ventana(1.0f, ImVec2(1376, 768));
  auto pantalla = pantalla_publicos(fichas_numeradas(4));
  const bool pidio = elegir_en_desplegable(dibujo_barra(sin_ventana, pantalla), sin_ventana.tamano(),
                                           [](const ui::PedidoExplorar& pedido) { return pedido.directorio == std::optional<std::size_t>(1); });
  CHECK(pidio);
  CHECK(pantalla.publicos.directorio == 0);
  CHECK(pantalla.publicos.directorios.size() == 2);
}

TEST_CASE("BarraBajarDeNuevoApagadoMientrasBaja") {
  SinVentana sin_ventana(1.0f, ImVec2(1376, 768));
  auto quieta = pantalla_publicos(fichas_numeradas(4));
  const Pedidos libre = con_clics(sin_ventana, quieta);
  CHECK(libre.bajar_de_nuevo > 0);
  auto bajando = pantalla_publicos(fichas_numeradas(4));
  bajando.publicos.estado.bajando = true;
  const Pedidos ocupada = con_clics(sin_ventana, bajando);
  CHECK(ocupada.bajar_de_nuevo == 0);
}

TEST_CASE("BarraChipsDeCategoriaPidenRehacerSinFiltrar") {
  SinVentana sin_ventana(1.0f, ImVec2(1376, 768));
  auto pantalla = pantalla_publicos(fichas_numeradas(4));
  const Dibujo base = dibujo_barra(sin_ventana, pantalla);
  std::set<int> categorias;
  const Dibujo mirar = [&](ImVec2 mouse, bool clic) {
    const ui::PedidoExplorar pedido = base(mouse, clic);
    if (pantalla.publicos.rehacer && pantalla.publicos.filtro.categoria != 0) {
      categorias.insert(pantalla.publicos.filtro.categoria);
    }
    return pedido;
  };
  barrer(mirar, sin_ventana.tamano(), true,
         [&] {
           pantalla.publicos.filtro.categoria = 0;
           pantalla.publicos.rehacer = false;
         },
         17.0f, 11.0f);
  CHECK(categorias == std::set<int>{1, 2, 3, 4, 5, 6});
  CHECK(pantalla.publicos.filas.empty());
  CHECK(pantalla.publicos.estado.fichas.size() == 4);
}
