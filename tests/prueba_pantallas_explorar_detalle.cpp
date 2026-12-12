#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "pantallas_explorar_de_prueba.h"

using namespace pantalla_de_prueba;

namespace {

const ImVec2 kDesde(560, 100);
const ImVec2 kZona(540, 600);

ui::PantallaExplorar con_elegida(std::size_t elegida, const char* codigo = "es") {
  auto pantalla = pantalla_publicos(fichas_numeradas(3), codigo);
  pantalla.publicos.filas = {cliente::FilaPublica{0, true}, cliente::FilaPublica{1, true}, cliente::FilaPublica{2, true}};
  pantalla.publicos.rehacer = false;
  pantalla.publicos.elegida = elegida;
  return pantalla;
}

Pedidos con_clics(SinVentana& sin_ventana, ui::PantallaExplorar& pantalla) {
  return barrer(dibujo_de_zona(sin_ventana, pantalla, ui::dibujar_detalle, kDesde, kZona), ImVec2(1120, 720), true, {}, 13.0f,
                9.0f);
}

}

TEST_CASE("DetalleSinElegidaNoDibujaNiPide") {
  SinVentana sin_ventana(1.0f, ImVec2(1376, 768));
  auto pantalla = con_elegida(1);
  pantalla.publicos.elegida.reset();
  const Pedidos pedidos = con_clics(sin_ventana, pantalla);
  CHECK(pedidos.nada());
  CHECK(pedidos.mas_relays == 0);
}

TEST_CASE("DetalleSeDibujaATodosLosTamanosYSinClicNoPide") {
  for (const auto& [escala, tamano] : escalas_y_tamanos()) {
    for (const char* codigo : {"es", "en"}) {
      SinVentana sin_ventana(escala, tamano);
      for (const int variante : {0, 1, 2, 3, 4}) {
        auto pantalla = con_elegida(1, codigo);
        auto& ficha = pantalla.publicos.estado.fichas[1];
        if (variante == 1) {
          ficha = ficha_por_relay_numero(1);
        } else if (variante == 2) {
          pantalla.publicos.buscables[1].parece_falso = true;
        } else if (variante == 3) {
          pantalla.publicos.buscables[1].guardado = true;
          pantalla.publicos.estado.midiendo = true;
          pantalla.encontrados = {encontrado_con_huella(ficha, 12)};
        } else if (variante == 4) {
          ficha.ficha = directorio_de_prueba::ficha_maxima();
          ficha.ficha.solo_con_invitacion = true;
        }
        const Pedidos pedidos = barrer(
            dibujo_de_zona(sin_ventana, pantalla, ui::dibujar_detalle, ImVec2(tamano.x * 0.6f, 100),
                           ImVec2(tamano.x * 0.4f - 20, tamano.y - 120)),
            tamano, false);
        CHECK(pedidos.nada());
        CHECK(pedidos.mas_relays == 0);
      }
    }
  }
}

TEST_CASE("ConectarYEstrellaDelDetallePidenLaFichaElegida") {
  SinVentana sin_ventana(1.0f, ImVec2(1376, 768));
  auto pantalla = con_elegida(1);
  const Pedidos pedidos = con_clics(sin_ventana, pantalla);
  CHECK(pedidos.conectar_ficha == std::set<std::size_t>{1});
  CHECK(pedidos.estrella == std::set<std::size_t>{1});
  CHECK(pedidos.elegir.empty());
  CHECK(pedidos.mezclados == 0);
  CHECK(pedidos.mas_relays == 0);
}

TEST_CASE("DetalleDeUnaFichaPorRelayTambienConecta") {
  SinVentana sin_ventana(1.0f, ImVec2(1376, 768));
  auto pantalla = con_elegida(2);
  pantalla.publicos.estado.fichas[2] = ficha_por_relay_numero(2);
  const Pedidos pedidos = con_clics(sin_ventana, pantalla);
  CHECK(pedidos.conectar_ficha == std::set<std::size_t>{2});
  CHECK(pedidos.estrella == std::set<std::size_t>{2});
}

TEST_CASE("PareceFalsoApagaConectarYEstrellaDelDetalle") {
  SinVentana sin_ventana(1.0f, ImVec2(1376, 768));
  auto pantalla = con_elegida(1);
  pantalla.publicos.buscables[1].parece_falso = true;
  const Pedidos pedidos = con_clics(sin_ventana, pantalla);
  CHECK(pedidos.conectar_ficha.empty());
  CHECK(pedidos.estrella.empty());
  CHECK(pedidos.nada());
}

TEST_CASE("ConectarDelDetalleApagadoSinNombre") {
  SinVentana sin_ventana(1.0f, ImVec2(1376, 768));
  auto pantalla = con_elegida(1);
  pantalla.nombre_valido = false;
  const Pedidos sin_nombre = con_clics(sin_ventana, pantalla);
  CHECK(sin_nombre.conectar_ficha.empty());
  pantalla.nombre_valido = true;
  const Pedidos con_nombre = con_clics(sin_ventana, pantalla);
  CHECK(con_nombre.conectar_ficha == std::set<std::size_t>{1});
}

TEST_CASE("DetalleDeLaRedLocalYGuardadoSeDibujaYPide") {
  SinVentana sin_ventana(1.0f, ImVec2(1376, 768));
  auto pantalla = con_elegida(0);
  pantalla.publicos.buscables[0].guardado = true;
  pantalla.encontrados = {encontrado_con_huella(pantalla.publicos.estado.fichas[0], 9)};
  const Pedidos pedidos = con_clics(sin_ventana, pantalla);
  CHECK(pedidos.conectar_ficha == std::set<std::size_t>{0});
  CHECK(pedidos.estrella == std::set<std::size_t>{0});
}

TEST_CASE("DetalleNoPideMedirNiRelays") {
  SinVentana sin_ventana(1.0f, ImVec2(1376, 768));
  auto pantalla = con_elegida(1);
  pantalla.publicos.estado.fichas[1] = ficha_por_relay_numero(1);
  const Pedidos pedidos = con_clics(sin_ventana, pantalla);
  CHECK(pedidos.mas_relays == 0);
  CHECK(pedidos.directorio.empty());
  CHECK(pedidos.bajar_de_nuevo == 0);
  CHECK(pedidos.pestanas.empty());
}
