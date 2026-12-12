#include <algorithm>
#include <chrono>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "pantallas_explorar_de_prueba.h"

using namespace pantalla_de_prueba;

namespace {

const ImVec2 kDesde(20, 100);
const ImVec2 kZona(1000, 600);

void con_filas(ui::PantallaExplorar& pantalla) {
  pantalla.publicos.filas.clear();
  for (std::size_t i = 0; i < pantalla.publicos.estado.fichas.size(); ++i) {
    pantalla.publicos.filas.push_back(cliente::FilaPublica{i, true});
  }
  pantalla.publicos.rehacer = false;
}

ui::PantallaExplorar con_cinco() {
  auto pantalla = pantalla_publicos(fichas_numeradas(5));
  con_filas(pantalla);
  return pantalla;
}

Pedidos con_clics(SinVentana& sin_ventana, ui::PantallaExplorar& pantalla) {
  const auto elegida = pantalla.publicos.elegida;
  return barrer(dibujo_de_zona(sin_ventana, pantalla, ui::dibujar_filas, kDesde, kZona), ImVec2(1030, 720), true,
                [&] { pantalla.publicos.elegida = elegida; }, 13.0f, 9.0f);
}

}

TEST_CASE("FilasSeDibujanATodosLosTamanosYSinClicNoPiden") {
  for (const auto& [escala, tamano] : escalas_y_tamanos()) {
    for (const char* codigo : {"es", "en"}) {
      for (const bool con_elegida : {false, true}) {
        SinVentana sin_ventana(escala, tamano);
        auto pantalla = pantalla_publicos(fichas_numeradas(5), codigo);
        con_filas(pantalla);
        if (con_elegida) {
          pantalla.publicos.elegida = 2;
        }
        const Pedidos pedidos =
            barrer(dibujo_de_zona(sin_ventana, pantalla, ui::dibujar_filas, kDesde, ImVec2(tamano.x * 0.6f, tamano.y - 120)),
                   tamano, false);
        CHECK(pedidos.nada());
        CHECK(pedidos.cuadros > 0);
      }
    }
  }
}

TEST_CASE("ListaVaciaNoPideNada") {
  SinVentana sin_ventana(1.0f, ImVec2(1376, 768));
  auto pantalla = pantalla_publicos({});
  const Pedidos pedidos = con_clics(sin_ventana, pantalla);
  CHECK(pedidos.nada());
  CHECK(pedidos.mas_relays == 0);
}

TEST_CASE("ClicEnFilaPideElegir") {
  SinVentana sin_ventana(1.0f, ImVec2(1376, 768));
  auto pantalla = con_cinco();
  const Pedidos pedidos = con_clics(sin_ventana, pantalla);
  CHECK(pedidos.elegir.size() == 5);
  for (const std::size_t cual : pedidos.elegir) {
    CHECK(cual < 5);
  }
  CHECK(pedidos.mezclados == 0);
}

TEST_CASE("ClicEnConectarPideConectarFicha") {
  SinVentana sin_ventana(1.0f, ImVec2(1376, 768));
  auto pantalla = con_cinco();
  const Pedidos pedidos = con_clics(sin_ventana, pantalla);
  CHECK(pedidos.conectar_ficha.size() == 5);
  for (const std::size_t cual : pedidos.conectar_ficha) {
    CHECK(cual < 5);
  }
  CHECK(pedidos.mezclados == 0);
}

TEST_CASE("ClicEnEstrellaPideEstrella") {
  SinVentana sin_ventana(1.0f, ImVec2(1376, 768));
  auto pantalla = con_cinco();
  const Pedidos pedidos = con_clics(sin_ventana, pantalla);
  CHECK(pedidos.estrella.size() == 5);
  for (const std::size_t cual : pedidos.estrella) {
    CHECK(cual < 5);
  }
}

TEST_CASE("PideLosIndicesDeFichaYNoDeFila") {
  SinVentana sin_ventana(1.0f, ImVec2(1376, 768));
  auto pantalla = con_cinco();
  pantalla.publicos.filas = {cliente::FilaPublica{3, true}, cliente::FilaPublica{1, true}};
  const Pedidos pedidos = con_clics(sin_ventana, pantalla);
  CHECK(pedidos.elegir == std::set<std::size_t>{1, 3});
  CHECK(pedidos.conectar_ficha == std::set<std::size_t>{1, 3});
  CHECK(pedidos.estrella == std::set<std::size_t>{1, 3});
}

TEST_CASE("PareceFalsoApagaConectarYEstrella") {
  SinVentana sin_ventana(1.0f, ImVec2(1376, 768));
  auto pantalla = con_cinco();
  pantalla.publicos.buscables[1].parece_falso = true;
  pantalla.publicos.buscables[3].parece_falso = true;
  const Pedidos pedidos = con_clics(sin_ventana, pantalla);
  CHECK(pedidos.conectar_ficha == std::set<std::size_t>{0, 2, 4});
  CHECK(pedidos.estrella == std::set<std::size_t>{0, 2, 4});
  CHECK(pedidos.elegir.count(0) == 1);
}

TEST_CASE("FilasQueNoSeVenNoPidenRelays") {
  SinVentana sin_ventana(1.0f, ImVec2(1376, 768));
  auto pantalla = pantalla_publicos(fichas_numeradas(2000, true));
  con_filas(pantalla);
  const Pedidos pedidos = barrer(dibujo_de_zona(sin_ventana, pantalla, ui::dibujar_filas, kDesde, kZona),
                                 sin_ventana.tamano(), false);
  CHECK(pedidos.mas_relays >= 1);
  CHECK(pedidos.mas_relays <= 20);
  CHECK(pedidos.nada());
}

TEST_CASE("SoloLosVisiblesDanRelays") {
  SinVentana sin_ventana(1.0f, ImVec2(1376, 768));
  auto fichas = fichas_numeradas(30);
  fichas[0] = ficha_por_relay_numero(0);
  fichas[1] = ficha_por_relay_numero(1);
  fichas[29] = ficha_por_relay_numero(29);
  auto pantalla = pantalla_publicos(std::move(fichas));
  con_filas(pantalla);
  ui::PedidoExplorar pedido;
  for (int i = 0; i < 3; ++i) {
    pedido = dibujo_de_zona(sin_ventana, pantalla, ui::dibujar_filas, kDesde, kZona)(ImVec2(5, 5), false);
  }
  REQUIRE(pedido.relays_visibles.size() >= 1);
  CHECK(pedido.relays_visibles.size() <= 2);
  pantalla.publicos.filas = {cliente::FilaPublica{29, true}};
  for (int i = 0; i < 3; ++i) {
    pedido = dibujo_de_zona(sin_ventana, pantalla, ui::dibujar_filas, kDesde, kZona)(ImVec2(5, 5), false);
  }
  CHECK(pedido.relays_visibles.size() == 1);
  pantalla.publicos.filas.clear();
  pedido = dibujo_de_zona(sin_ventana, pantalla, ui::dibujar_filas, kDesde, kZona)(ImVec2(5, 5), false);
  CHECK(pedido.relays_visibles.empty());
}

TEST_CASE("FichaDirectaNoPideRelays") {
  SinVentana sin_ventana(1.0f, ImVec2(1376, 768));
  auto pantalla = con_cinco();
  const Pedidos pedidos = barrer(dibujo_de_zona(sin_ventana, pantalla, ui::dibujar_filas, kDesde, kZona),
                                 sin_ventana.tamano(), false);
  CHECK(pedidos.mas_relays == 0);
}

TEST_CASE("EnRedLocalNoPideRelay") {
  SinVentana sin_ventana(1.0f, ImVec2(1376, 768));
  auto pantalla = pantalla_publicos(fichas_numeradas(3, true));
  con_filas(pantalla);
  const auto sin_red_local = barrer(dibujo_de_zona(sin_ventana, pantalla, ui::dibujar_filas, kDesde, kZona),
                                    sin_ventana.tamano(), false);
  CHECK(sin_red_local.mas_relays == 3);
  pantalla.encontrados = {encontrado_con_huella(pantalla.publicos.estado.fichas[1], 7)};
  const auto con_red_local = barrer(dibujo_de_zona(sin_ventana, pantalla, ui::dibujar_filas, kDesde, kZona),
                                    sin_ventana.tamano(), false);
  CHECK(con_red_local.mas_relays == 2);
  pantalla.encontrados = {encontrado_con_huella(pantalla.publicos.estado.fichas[0], 7),
                          encontrado_con_huella(pantalla.publicos.estado.fichas[1], 8),
                          encontrado_con_huella(pantalla.publicos.estado.fichas[2], 9)};
  const auto todas = barrer(dibujo_de_zona(sin_ventana, pantalla, ui::dibujar_filas, kDesde, kZona), sin_ventana.tamano(),
                            false);
  CHECK(todas.mas_relays == 0);
}

TEST_CASE("FilasConPingYGuardadasSeDibujanSinErrores") {
  SinVentana sin_ventana(1.0f, ImVec2(1376, 768));
  auto pantalla = con_cinco();
  pantalla.publicos.estado.pings.directos[pantalla.publicos.estado.fichas[0].huella] = 40;
  pantalla.publicos.estado.fichas[1].ficha.personas = pantalla.publicos.estado.fichas[1].ficha.tope;
  pantalla.publicos.buscables[2].guardado = true;
  pantalla.encontrados = {encontrado_con_huella(pantalla.publicos.estado.fichas[3], 7)};
  pantalla.publicos.elegida = 4;
  const Pedidos sin_clic = barrer(dibujo_de_zona(sin_ventana, pantalla, ui::dibujar_filas, kDesde, kZona),
                                  sin_ventana.tamano(), false);
  CHECK(sin_clic.nada());
}

TEST_CASE("LaListaSeDesplazaHastaLaUltimaFila") {
  SinVentana sin_ventana(1.0f, ImVec2(1376, 768));
  auto pantalla = pantalla_publicos(fichas_numeradas(2000, true));
  con_filas(pantalla);
  ui::PedidoExplorar pedido;
  for (int i = 0; i < 4; ++i) {
    sin_ventana.cuadro(
        [&] {
          pedido = ui::PedidoExplorar{};
          ImGui::SetNextWindowScroll(ImVec2(0.0f, 1.0e9f));
          ui::dibujar_filas(pantalla, pedido, kDesde, kZona);
        },
        ImVec2(5, 5), false);
  }
  const auto es = [&](std::size_t n) {
    const auto clave = cliente::clave_de_relay(*ficha_por_relay_numero(n).relay);
    return std::any_of(pedido.relays_visibles.begin(), pedido.relays_visibles.end(),
                       [&](const protocolo::RelayDeFicha& relay) { return cliente::clave_de_relay(relay) == clave; });
  };
  CHECK(pedido.relays_visibles.size() <= 20);
  CHECK(es(1999));
  CHECK_FALSE(es(0));
}

TEST_CASE("banco de filas de explorar" * doctest::skip()) {
  constexpr int kCuadros = 1000;
  SinVentana sin_ventana(1.0f, ImVec2(1376, 768));
  auto pantalla = pantalla_publicos(fichas_numeradas(2000));
  con_filas(pantalla);
  const auto dibujo = dibujo_de_zona(sin_ventana, pantalla, ui::dibujar_filas, kDesde, kZona);
  for (int i = 0; i < 30; ++i) {
    dibujo(ImVec2(1300, 700), false);
  }
  const auto desde = std::chrono::steady_clock::now();
  for (int i = 0; i < kCuadros; ++i) {
    dibujo(ImVec2(1300, 700), false);
  }
  MESSAGE("filas con 2000 fichas: "
          << std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - desde).count() / kCuadros
          << " us por cuadro, " << ImGui::GetDrawData()->TotalVtxCount << " vertices");
}
