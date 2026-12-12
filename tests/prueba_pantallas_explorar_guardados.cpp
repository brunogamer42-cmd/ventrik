#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "pantallas_explorar_de_prueba.h"

using namespace pantalla_de_prueba;

namespace {

const ImVec2 kDesde(20, 100);
const ImVec2 kZona(1000, 600);

std::vector<cliente::ServidorGuardado> varios(std::uint8_t cuantos) {
  std::vector<cliente::ServidorGuardado> guardados;
  for (std::uint8_t i = 1; i <= cuantos; ++i) {
    guardados.push_back(guardado_numero(i));
  }
  return guardados;
}

Pedidos con_clics(SinVentana& sin_ventana, ui::PantallaExplorar& pantalla) {
  return barrer(dibujo_de_zona(sin_ventana, pantalla, ui::dibujar_guardados, kDesde, kZona), ImVec2(1030, 720), true, {}, 13.0f,
                9.0f);
}

}

TEST_CASE("GuardadosSinListaONadaNoPideNada") {
  SinVentana sin_ventana(1.0f, ImVec2(1376, 768));
  ui::PantallaExplorar pantalla{ventrik::elegir_idioma("es")};
  pantalla.pestana = ui::PestanaExplorar::guardados;
  REQUIRE(pantalla.guardados == nullptr);
  CHECK(con_clics(sin_ventana, pantalla).nada());
  const std::vector<cliente::ServidorGuardado> vacios;
  pantalla.guardados = &vacios;
  CHECK(con_clics(sin_ventana, pantalla).nada());
}

TEST_CASE("GuardadosSeDibujanATodosLosTamanosYSinClicNoPiden") {
  const std::vector<cliente::ServidorGuardado> guardados = [] {
    auto lista = varios(5);
    lista.push_back(guardado_por_relay(6));
    return lista;
  }();
  for (const auto& [escala, tamano] : escalas_y_tamanos()) {
    for (const char* codigo : {"es", "en"}) {
      SinVentana sin_ventana(escala, tamano);
      ui::PantallaExplorar pantalla{ventrik::elegir_idioma(codigo)};
      pantalla.pestana = ui::PestanaExplorar::guardados;
      pantalla.guardados = &guardados;
      const Pedidos pedidos = barrer(
          dibujo_de_zona(sin_ventana, pantalla, ui::dibujar_guardados, ImVec2(20, 100), ImVec2(tamano.x - 40, tamano.y - 120)),
          tamano, false);
      CHECK(pedidos.nada());
      CHECK(pedidos.cuadros > 0);
    }
  }
}

TEST_CASE("ConectarPideElIndiceDelGuardado") {
  SinVentana sin_ventana(1.0f, ImVec2(1376, 768));
  const auto guardados = varios(3);
  ui::PantallaExplorar pantalla{ventrik::elegir_idioma("es")};
  pantalla.pestana = ui::PestanaExplorar::guardados;
  pantalla.guardados = &guardados;
  const Pedidos pedidos = con_clics(sin_ventana, pantalla);
  CHECK(pedidos.conectar_guardado == std::set<std::size_t>{0, 1, 2});
  CHECK(pedidos.elegir.empty());
  CHECK(pedidos.estrella.empty());
  CHECK(pedidos.conectar_ficha.empty());
  CHECK(pedidos.mas_relays == 0);
}

TEST_CASE("GuardadoPorRelayTambienConecta") {
  SinVentana sin_ventana(1.0f, ImVec2(1376, 768));
  const std::vector<cliente::ServidorGuardado> guardados = {guardado_por_relay(1), guardado_numero(2)};
  ui::PantallaExplorar pantalla{ventrik::elegir_idioma("en")};
  pantalla.pestana = ui::PestanaExplorar::guardados;
  pantalla.guardados = &guardados;
  const Pedidos pedidos = con_clics(sin_ventana, pantalla);
  CHECK(pedidos.conectar_guardado == std::set<std::size_t>{0, 1});
}

TEST_CASE("ConectarGuardadoApagadoSinNombre") {
  SinVentana sin_ventana(1.0f, ImVec2(1376, 768));
  const auto guardados = varios(3);
  ui::PantallaExplorar pantalla{ventrik::elegir_idioma("es")};
  pantalla.pestana = ui::PestanaExplorar::guardados;
  pantalla.guardados = &guardados;
  pantalla.nombre_valido = false;
  CHECK(con_clics(sin_ventana, pantalla).nada());
  pantalla.nombre_valido = true;
  CHECK_FALSE(con_clics(sin_ventana, pantalla).conectar_guardado.empty());
}

TEST_CASE("TreintaYDosGuardadosSePidenPorIndice") {
  SinVentana sin_ventana(1.0f, ImVec2(1376, 768));
  const auto guardados = varios(32);
  ui::PantallaExplorar pantalla{ventrik::elegir_idioma("es")};
  pantalla.pestana = ui::PestanaExplorar::guardados;
  pantalla.guardados = &guardados;
  const Pedidos pedidos = con_clics(sin_ventana, pantalla);
  CHECK_FALSE(pedidos.conectar_guardado.empty());
  for (const std::size_t cual : pedidos.conectar_guardado) {
    CHECK(cual < 32);
  }
  CHECK(guardados.size() == 32);
  CHECK(guardados[0].nombre == "Apodo 1");
}

TEST_CASE("TreintaYDosGuardadosSeDesplazanHastaElUltimo") {
  SinVentana sin_ventana(1.0f, ImVec2(1376, 768));
  const auto guardados = varios(32);
  ui::PantallaExplorar pantalla{ventrik::elegir_idioma("es")};
  pantalla.pestana = ui::PestanaExplorar::guardados;
  pantalla.guardados = &guardados;
  const Dibujo al_fondo = [&](ImVec2 mouse, bool clic) {
    ui::PedidoExplorar pedido;
    sin_ventana.cuadro(
        [&] {
          ImGui::SetNextWindowScroll(ImVec2(0.0f, 1.0e9f));
          ui::dibujar_guardados(pantalla, pedido, kDesde, kZona);
        },
        mouse, clic);
    return pedido;
  };
  const Pedidos pedidos = barrer(al_fondo, ImVec2(1030, 720), true, {}, 13.0f, 9.0f);
  CHECK(pedidos.conectar_guardado.count(31) == 1);
  CHECK(pedidos.conectar_guardado.count(0) == 0);
}
