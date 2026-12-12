#include <algorithm>
#include <chrono>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "pantallas_explorar_de_prueba.h"

using namespace pantalla_de_prueba;

namespace {

const ImVec2 kDesde(0, 60);

ImVec2 zona_de(ImVec2 tamano) { return ImVec2(tamano.x, tamano.y - 60); }

Dibujo dibujo_publicos(SinVentana& sin_ventana, ui::PantallaExplorar& pantalla) {
  return dibujo_de_zona(sin_ventana, pantalla, ui::dibujar_publicos, kDesde, zona_de(sin_ventana.tamano()));
}

Pedidos con_clics(SinVentana& sin_ventana, ui::PantallaExplorar& pantalla) {
  const auto elegida = pantalla.publicos.elegida;
  const auto filtro = pantalla.publicos.filtro;
  return barrer(dibujo_publicos(sin_ventana, pantalla), sin_ventana.tamano(), true,
                [&] {
                  pantalla.publicos.elegida = elegida;
                  pantalla.publicos.filtro = filtro;
                  pantalla.publicos.rehacer = true;
                }, 17.0f, 11.0f);
}

ui::PantallaExplorar con_resultado(std::vector<protocolo::FichaPublica> fichas, cliente::ResultadoDeLista resultado,
                                   std::uint32_t segundos = 0) {
  auto pantalla = pantalla_publicos(std::move(fichas));
  pantalla.publicos.estado.ultimo = resultado;
  pantalla.publicos.estado.segundos_de_espera = segundos;
  pantalla.publicos.estado.lista_nueva = false;
  return pantalla;
}

}

TEST_CASE("PublicosSeDibujaATodosLosTamanosYSinClicNoPide") {
  for (const auto& [escala, tamano] : escalas_y_tamanos()) {
    for (const char* codigo : {"es", "en"}) {
      for (const bool con_elegida : {false, true}) {
        SinVentana sin_ventana(escala, tamano);
        auto pantalla = pantalla_publicos(fichas_numeradas(40), codigo);
        if (con_elegida) {
          pantalla.publicos.elegida = 3;
        }
        const Pedidos pedidos = barrer(dibujo_publicos(sin_ventana, pantalla), tamano, false);
        CHECK(pedidos.nada());
        CHECK(pedidos.cuadros > 0);
        CHECK(pantalla.publicos.filas.size() == 40);
      }
    }
  }
}

TEST_CASE("RehacerFiltraUnaSolaVez") {
  SinVentana sin_ventana(1.0f, ImVec2(1376, 768));
  auto pantalla = pantalla_publicos(fichas_numeradas(7));
  REQUIRE(pantalla.publicos.rehacer);
  REQUIRE(pantalla.publicos.filas.empty());
  dibujo_publicos(sin_ventana, pantalla)(ImVec2(5, 5), false);
  CHECK_FALSE(pantalla.publicos.rehacer);
  CHECK(pantalla.publicos.filas.size() == 7);
  pantalla.publicos.filas.clear();
  for (int i = 0; i < 5; ++i) {
    dibujo_publicos(sin_ventana, pantalla)(ImVec2(5, 5), false);
  }
  CHECK(pantalla.publicos.filas.empty());
  CHECK_FALSE(pantalla.publicos.rehacer);
  pantalla.publicos.rehacer = true;
  dibujo_publicos(sin_ventana, pantalla)(ImVec2(5, 5), false);
  CHECK(pantalla.publicos.filas.size() == 7);
}

TEST_CASE("SinFichasNoFiltraNiPideNada") {
  SinVentana sin_ventana(1.0f, ImVec2(1376, 768));
  auto pantalla = pantalla_publicos({});
  const Pedidos pedidos = barrer(dibujo_publicos(sin_ventana, pantalla), sin_ventana.tamano(), false);
  CHECK(pedidos.nada());
  CHECK(pantalla.publicos.filas.empty());
}

TEST_CASE("SinDirectorioMuestraElAviso") {
  SinVentana sin_ventana(1.0f, ImVec2(1376, 768));
  auto pantalla = pantalla_publicos({});
  pantalla.publicos.directorios.clear();
  pantalla.publicos.con_oficial = false;
  pantalla.publicos.estado.ultimo = cliente::ResultadoDeLista::sin_directorio;
  const Pedidos pedidos = con_clics(sin_ventana, pantalla);
  CHECK(pedidos.elegir.empty());
  CHECK(pedidos.conectar_ficha.empty());
  CHECK(pedidos.estrella.empty());
  CHECK(pedidos.directorio.empty());
  CHECK(pedidos.bajar_de_nuevo == 0);
  CHECK(pantalla.publicos.directorios.empty());
}

TEST_CASE("NegadoSinCacheMuestraLosSegundos") {
  for (const char* codigo : {"es", "en"}) {
    SinVentana sin_ventana(1.0f, ImVec2(1376, 768));
    auto pantalla = pantalla_publicos({}, codigo);
    pantalla.publicos.estado.ultimo = cliente::ResultadoDeLista::negado;
    pantalla.publicos.estado.segundos_de_espera = 42;
    const Pedidos pedidos = con_clics(sin_ventana, pantalla);
    CHECK(pedidos.elegir.empty());
    CHECK(pedidos.conectar_ficha.empty());
    CHECK(pedidos.estrella.empty());
    CHECK(pantalla.publicos.estado.segundos_de_espera == 42);
  }
}

TEST_CASE("OtraVersionMuestraElAviso") {
  SinVentana sin_ventana(1.0f, ImVec2(1376, 768));
  auto pantalla = pantalla_publicos({});
  pantalla.publicos.estado.ultimo = cliente::ResultadoDeLista::otra_version;
  const Pedidos pedidos = con_clics(sin_ventana, pantalla);
  CHECK(pedidos.elegir.empty());
  CHECK(pedidos.conectar_ficha.empty());
  CHECK(pedidos.estrella.empty());
}

TEST_CASE("BajandoSinFichasNoMuestraLista") {
  SinVentana sin_ventana(1.0f, ImVec2(1376, 768));
  auto pantalla = pantalla_publicos({});
  pantalla.publicos.estado.bajando = true;
  const Pedidos pedidos = con_clics(sin_ventana, pantalla);
  CHECK(pedidos.elegir.empty());
  CHECK(pedidos.conectar_ficha.empty());
  CHECK(pedidos.bajar_de_nuevo == 0);
}

TEST_CASE("AvisoConCacheDejaVerLaLista") {
  for (const auto resultado : {cliente::ResultadoDeLista::sin_directorio, cliente::ResultadoDeLista::cortada,
                               cliente::ResultadoDeLista::negado, cliente::ResultadoDeLista::dificil,
                               cliente::ResultadoDeLista::otra_version}) {
    SinVentana sin_ventana(1.0f, ImVec2(1376, 768));
    auto pantalla = con_resultado(fichas_numeradas(4), resultado, 30);
    const Pedidos pedidos = con_clics(sin_ventana, pantalla);
    CAPTURE(static_cast<int>(resultado));
    CHECK(pedidos.conectar_ficha.size() == 4);
    CHECK(pedidos.elegir.size() == 4);
    CHECK(pantalla.publicos.filas.size() == 4);
  }
}

TEST_CASE("NingunoCoincideNoPideFilas") {
  SinVentana sin_ventana(1.0f, ImVec2(1376, 768));
  auto pantalla = pantalla_publicos(fichas_numeradas(4));
  pantalla.publicos.filtro.texto = "zzzzzz";
  std::copy_n("zzzzzz", 7, pantalla.publicos.texto.begin());
  const Pedidos pedidos = con_clics(sin_ventana, pantalla);
  CHECK(pantalla.publicos.filas.empty());
  CHECK(pedidos.elegir.empty());
  CHECK(pedidos.conectar_ficha.empty());
  CHECK(pantalla.publicos.estado.fichas.size() == 4);
}

TEST_CASE("CambiarDirectorioPideDirectorio") {
  SinVentana sin_ventana(1.0f, ImVec2(1376, 768));
  auto pantalla = pantalla_publicos(fichas_numeradas(4));
  const bool pidio = elegir_en_desplegable(dibujo_publicos(sin_ventana, pantalla), sin_ventana.tamano(),
                                           [](const ui::PedidoExplorar& pedido) { return pedido.directorio == std::optional<std::size_t>(1); });
  CHECK(pidio);
  CHECK(pantalla.publicos.directorio == 0);
}

TEST_CASE("ElegidaRepartePantallaYDelegaEnFilasYDetalle") {
  SinVentana sin_ventana(1.0f, ImVec2(1376, 768));
  auto pantalla = pantalla_publicos(fichas_numeradas(4));
  pantalla.publicos.elegida = 2;
  const Pedidos pedidos = con_clics(sin_ventana, pantalla);
  CHECK(pedidos.elegir.size() == 4);
  CHECK(pedidos.conectar_ficha.count(2) == 1);
  CHECK(pedidos.estrella.count(2) == 1);
  CHECK(pedidos.mezclados == 0);
  CHECK(pantalla.publicos.directorio == 0);
  CHECK(pantalla.publicos.directorios.size() == 2);
}

TEST_CASE("PublicosNoCambiaLoQueRecibe") {
  SinVentana sin_ventana(1.0f, ImVec2(1376, 768));
  auto pantalla = pantalla_publicos(fichas_numeradas(4));
  const auto* fichas = pantalla.publicos.estado.fichas.data();
  const auto cuantas = pantalla.publicos.estado.fichas.size();
  con_clics(sin_ventana, pantalla);
  CHECK(pantalla.publicos.estado.fichas.data() == fichas);
  CHECK(pantalla.publicos.estado.fichas.size() == cuantas);
  CHECK(pantalla.publicos.buscables.size() == cuantas);
}

TEST_CASE("banco de publicos de explorar" * doctest::skip()) {
  constexpr int kCuadros = 1000;
  SinVentana sin_ventana(1.0f, ImVec2(1376, 768));
  auto pantalla = pantalla_publicos(fichas_numeradas(2000));
  const auto dibujo = dibujo_publicos(sin_ventana, pantalla);
  for (int i = 0; i < 30; ++i) {
    dibujo(ImVec2(1300, 700), false);
  }
  const auto desde = std::chrono::steady_clock::now();
  for (int i = 0; i < kCuadros; ++i) {
    dibujo(ImVec2(1300, 700), false);
  }
  MESSAGE("publicos con 2000 fichas: "
          << std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - desde).count() / kCuadros
          << " us por cuadro, " << ImGui::GetDrawData()->TotalVtxCount << " vertices");
}
