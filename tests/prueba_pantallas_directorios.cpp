#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <doctest/doctest.h>
#include <imgui.h>
#include <imgui_impl_null.h>
#include <imgui_internal.h>

#include "caminos_de_prueba.h"
#include "client/guardados.h"
#include "client/lista_de_directorios.h"
#include "client/ui/ajustes.h"
#include "client/ui/ajustes_directorios.h"
#include "client/ui/hostear.h"
#include "client/ui/piezas.h"
#include "common/protocol/caminos.h"
#include "common/textos.h"

namespace ui = ventrik::ui;
namespace cliente = ventrik::cliente;
namespace protocolo = ventrik::protocolo;
using ventrik::Clave;
using cliente::Guardados;
using protocolo::RelayConocido;

namespace {
class SinPantalla {
 public:
  explicit SinPantalla(float escala = 1.0f, ImVec2 tamano = ImVec2(1280, 900)) : tamano_(tamano) {
    REQUIRE(ui::preparar_interfaz(escala));
    REQUIRE(ImGui_ImplNull_Init());
  }
  ~SinPantalla() {
    ImGui_ImplNull_Shutdown();
    ImGui::DestroyContext();
  }
  SinPantalla(const SinPantalla&) = delete;
  SinPantalla& operator=(const SinPantalla&) = delete;

  std::vector<float> cuadro(const std::function<void()>& dibujar, ImVec2 mouse, bool clic) {
    ImGui_ImplNull_NewFrame();
    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = tamano_;
    io.AddMousePosEvent(mouse.x, mouse.y);
    io.AddMouseButtonEvent(0, clic);
    if (soltar_ != ImGuiKey_None) {
      io.AddKeyEvent(soltar_, false);
    }
    soltar_ = std::exchange(tecla_, ImGuiKey_None);
    if (soltar_ != ImGuiKey_None) {
      io.AddKeyEvent(soltar_, true);
    }
    ImGui::NewFrame();
    CHECK(ImGui::GetCurrentContext()->DebugDrawIdConflictsId == 0);
    ui::pantalla_completa(dibujar);
    ImGui::Render();
    CHECK(ImGui::GetCurrentContext()->ErrorCountCurrentFrame == 0);
    std::vector<float> vertices;
    const ImDrawData* datos = ImGui::GetDrawData();
    for (int i = 0; i < datos->CmdListsCount; ++i) {
      for (const ImDrawVert& vertice : datos->CmdLists[i]->VtxBuffer) {
        vertices.push_back(vertice.pos.x);
        vertices.push_back(vertice.pos.y);
        vertices.push_back(static_cast<float>(vertice.col));
      }
    }
    return vertices;
  }

  bool quieta(const std::function<void()>& dibujar) {
    cuadro(dibujar, ImVec2(5, 5), false);
    const auto primero = cuadro(dibujar, ImVec2(5, 5), false);
    return cuadro(dibujar, ImVec2(5, 5), false) == primero;
  }

  bool barrer(const std::function<void()>& dibujar, const std::function<bool()>& listo, bool desde_la_derecha = false,
              bool desde_abajo = false) {
    for (float fila = 40; fila < tamano_.y - 4; fila += 8) {
      const float y = desde_abajo ? tamano_.y - 4 - (fila - 40) : fila;
      for (int paso = 0; paso < 34; ++paso) {
        const float x = desde_la_derecha ? 835.0f - static_cast<float>(paso) * 24.0f : 45.0f + static_cast<float>(paso) * 24.0f;
        for (const bool clic : {false, true, false}) {
          cuadro(dibujar, ImVec2(x, y), clic);
          if (listo()) {
            return true;
          }
        }
      }
    }
    return false;
  }

  void apretar(ImGuiKey tecla) { tecla_ = tecla; }

 private:
  ImVec2 tamano_;
  ImGuiKey tecla_ = ImGuiKey_None;
  ImGuiKey soltar_ = ImGuiKey_None;
};

RelayConocido directorio_de(std::uint8_t marca) {
  RelayConocido directorio;
  directorio.nombre = "d" + std::to_string(marca) + ".ventrik.example";
  directorio.camino = caminos_de_prueba::camino_nombre(directorio.nombre, 7702);
  directorio.huella = caminos_de_prueba::huella_de(marca);
  return directorio;
}

std::string enlace_de(std::uint8_t marca) {
  protocolo::EnlaceDeDirectorio enlace;
  enlace.camino = caminos_de_prueba::camino_nombre(directorio_de(marca).nombre, 7702);
  enlace.huella = caminos_de_prueba::huella_de(marca);
  return protocolo::armar_enlace(enlace);
}

Guardados con_agregados(std::uint8_t cuantos) {
  Guardados guardados;
  for (std::uint8_t marca = 1; marca <= cuantos; ++marca) {
    guardados.directorios.push_back(directorio_de(marca));
  }
  return guardados;
}

constexpr std::uint8_t kOficial = 50;

ui::EstadoDeDirectorios estado_con_oficial(bool hay) {
  ui::EstadoDeDirectorios estado;
  estado.oficial_leido = true;
  if (hay) {
    estado.oficial = directorio_de(kOficial);
  }
  return estado;
}

struct Tablero {
  explicit Tablero(Guardados inicial, bool hay_oficial) : guardados(std::move(inicial)), estado(estado_con_oficial(hay_oficial)) {}
  std::function<void()> dibujar() {
    return [this] {
      ui::dibujar_directorios_de_ajustes(idioma, estado, guardados,
                                         [this]() -> Guardados& {
                                           ++cambios;
                                           return guardados;
                                         },
                                         40, 40, 800);
    };
  }
  ventrik::Idioma idioma = ventrik::elegir_idioma("es");
  Guardados guardados;
  ui::EstadoDeDirectorios estado;
  int cambios = 0;
};

std::string texto_de(const Tablero& tablero, Clave clave) { return std::string(ventrik::texto(tablero.idioma, clave)); }
}

TEST_CASE("AjustesDirectoriosSeDibujaQuieta") {
  for (const float escala : {1.0f, 1.5f, 2.0f}) {
    for (const ImVec2 tamano : {ImVec2(800, 600), ImVec2(1280, 900), ImVec2(1920, 1080)}) {
      SinPantalla sin_pantalla(escala, tamano);
      for (const std::uint8_t cuantos : {std::uint8_t{0}, std::uint8_t{2}, std::uint8_t{8}}) {
        for (const bool hay_oficial : {true, false}) {
          Tablero tablero(con_agregados(cuantos), hay_oficial);
          CHECK(sin_pantalla.quieta(tablero.dibujar()));
          tablero.estado.por_confirmar = directorio_de(9);
          CHECK(sin_pantalla.quieta(tablero.dibujar()));
          tablero.estado.por_confirmar.reset();
          tablero.estado.error = texto_de(tablero, Clave::hostear_publica_enlace_roto);
          CHECK(sin_pantalla.quieta(tablero.dibujar()));
          CHECK(tablero.cambios == 0);
        }
      }
    }
  }
}

TEST_CASE("AjustesDirectoriosSinOficialSeDibuja") {
  SinPantalla sin_pantalla;
  Tablero tablero(Guardados{}, false);
  CHECK(sin_pantalla.quieta(tablero.dibujar()));
  CHECK_FALSE(tablero.estado.oficial.has_value());
  CHECK(tablero.cambios == 0);
  CHECK(cliente::oficial_prendido(tablero.guardados));
}

TEST_CASE("ConfirmarDirectorioMuestraElAviso") {
  for (const char* codigo : {"es", "en"}) {
    const std::string aviso(ventrik::texto(ventrik::elegir_idioma(codigo), Clave::hostear_publica_aviso_ip));
    CHECK(aviso.find("IP") != std::string::npos);
  }
  SinPantalla sin_pantalla;
  Tablero tablero(Guardados{}, false);
  ui::poner(tablero.estado.enlace, enlace_de(5));
  REQUIRE(sin_pantalla.barrer(tablero.dibujar(), [&] { return tablero.estado.por_confirmar.has_value(); }));
  CHECK(tablero.guardados.directorios.empty());
  CHECK(tablero.cambios == 0);
  CHECK(tablero.estado.error.empty());
  CHECK(tablero.estado.por_confirmar->huella == caminos_de_prueba::huella_de(5));
  for (int i = 0; i < 6; ++i) {
    sin_pantalla.cuadro(tablero.dibujar(), ImVec2(5, 5), false);
  }
  CHECK(tablero.guardados.directorios.empty());
  CHECK(tablero.cambios == 0);
  CHECK(tablero.estado.por_confirmar.has_value());
}

TEST_CASE("AgregarYQuitarDirectorioPorLaPantalla") {
  SinPantalla sin_pantalla;
  Tablero tablero(Guardados{}, false);
  ui::poner(tablero.estado.enlace, enlace_de(5));
  REQUIRE(sin_pantalla.barrer(tablero.dibujar(), [&] { return tablero.estado.por_confirmar.has_value(); }));
  REQUIRE(sin_pantalla.barrer(tablero.dibujar(), [&] { return !tablero.estado.por_confirmar.has_value(); }));
  REQUIRE(tablero.guardados.directorios.size() == 1);
  CHECK(tablero.guardados.directorios[0].huella == caminos_de_prueba::huella_de(5));
  CHECK(tablero.guardados.directorios[0].camino.nombre == directorio_de(5).camino.nombre);
  CHECK(tablero.cambios == 1);
  CHECK(tablero.estado.enlace[0] == '\0');
  CHECK(tablero.estado.error.empty());
  CHECK(sin_pantalla.quieta(tablero.dibujar()));

  REQUIRE(sin_pantalla.barrer(tablero.dibujar(), [&] { return tablero.guardados.directorios.empty(); }, true));
  CHECK(tablero.cambios == 2);
  CHECK_FALSE(tablero.estado.por_confirmar.has_value());
}

TEST_CASE("CancelarDirectorioNoAgregaNada") {
  SinPantalla sin_pantalla;
  Tablero tablero(Guardados{}, false);
  tablero.estado.por_confirmar = directorio_de(5);
  REQUIRE(sin_pantalla.barrer(tablero.dibujar(), [&] { return !tablero.estado.por_confirmar.has_value(); }, true));
  CHECK(tablero.guardados.directorios.empty());
  CHECK(tablero.cambios == 0);
}

TEST_CASE("EnlaceRotoRepetidoOLlenoNoSeAgregan") {
  SinPantalla sin_pantalla;
  const auto error_con = [&](Tablero& tablero, const std::string& enlace) {
    ui::poner(tablero.estado.enlace, enlace);
    sin_pantalla.barrer(tablero.dibujar(), [&] { return !tablero.estado.error.empty(); }, false, true);
    CHECK_FALSE(tablero.estado.por_confirmar.has_value());
    CHECK(tablero.cambios == 0);
    CHECK(sin_pantalla.quieta(tablero.dibujar()));
    return tablero.estado.error;
  };
  Tablero roto(Guardados{}, false);
  CHECK(error_con(roto, "esto no es un enlace") == texto_de(roto, Clave::hostear_publica_enlace_roto));
  Tablero de_relay(Guardados{}, false);
  protocolo::EnlaceDeRelay relay;
  relay.camino = caminos_de_prueba::camino_nombre("relay.ventrik.example", 7703);
  relay.huella = caminos_de_prueba::huella_de(9);
  CHECK(error_con(de_relay, protocolo::armar_enlace(relay)) == texto_de(de_relay, Clave::hostear_publica_enlace_roto));
  Tablero repetido(con_agregados(3), false);
  CHECK(error_con(repetido, enlace_de(2)) == texto_de(repetido, Clave::hostear_publica_repetido));
  Tablero lleno(con_agregados(8), false);
  CHECK(error_con(lleno, enlace_de(20)) == texto_de(lleno, Clave::hostear_publica_lleno));
  CHECK(lleno.guardados.directorios.size() == 8);
}

TEST_CASE("AgregarElOficialDaRepetido") {
  SinPantalla sin_pantalla;
  Tablero tablero(Guardados{}, true);
  ui::poner(tablero.estado.enlace, enlace_de(kOficial));
  REQUIRE(sin_pantalla.barrer(tablero.dibujar(), [&] { return !tablero.estado.error.empty(); }));
  CHECK(tablero.estado.error == texto_de(tablero, Clave::hostear_publica_repetido));
  CHECK_FALSE(tablero.estado.por_confirmar.has_value());
  CHECK(tablero.guardados.directorios.empty());
}

TEST_CASE("OficialSeApagaSinBorrarse") {
  SinPantalla sin_pantalla;
  Tablero tablero(con_agregados(1), true);
  REQUIRE(cliente::oficial_prendido(tablero.guardados));
  REQUIRE(sin_pantalla.barrer(tablero.dibujar(), [&] { return !cliente::oficial_prendido(tablero.guardados); }));
  CHECK(tablero.cambios >= 1);
  REQUIRE(tablero.guardados.directorios.size() == 1);
  CHECK(tablero.guardados.directorios[0].huella == caminos_de_prueba::huella_de(1));
  CHECK(tablero.estado.oficial.has_value());
  CHECK(sin_pantalla.quieta(tablero.dibujar()));
  REQUIRE(sin_pantalla.barrer(tablero.dibujar(), [&] { return cliente::oficial_prendido(tablero.guardados); }));
  CHECK(tablero.guardados.directorios.size() == 1);
}

TEST_CASE("AjustesDirectoriosNoReleeElOficialCadaCuadro") {
  SinPantalla sin_pantalla;
  Tablero leido(Guardados{}, false);
  for (int i = 0; i < 5; ++i) {
    sin_pantalla.cuadro(leido.dibujar(), ImVec2(5, 5), false);
  }
  CHECK_FALSE(leido.estado.oficial.has_value());
  CHECK(leido.estado.oficial_leido);

  ui::EstadoDeDirectorios nuevo;
  CHECK_FALSE(nuevo.oficial_leido);
  Guardados guardados;
  const auto dibujar_nuevo = [&] {
    ui::dibujar_directorios_de_ajustes(ventrik::elegir_idioma("es"), nuevo, guardados,
                                       []() -> Guardados& {
                                         FAIL("no se cambia al dibujar");
                                         static Guardados sobra;
                                         return sobra;
                                       },
                                       40, 40, 800);
  };
  sin_pantalla.cuadro(dibujar_nuevo, ImVec2(5, 5), false);
  CHECK(nuevo.oficial_leido);
  nuevo.oficial.reset();
  nuevo.oficial_leido = true;
  sin_pantalla.cuadro(dibujar_nuevo, ImVec2(5, 5), false);
  sin_pantalla.cuadro(dibujar_nuevo, ImVec2(5, 5), false);
  CHECK_FALSE(nuevo.oficial.has_value());
}

TEST_CASE("ReiniciarDirectoriosLoDejaComoAlPrincipio") {
  ui::EstadoDeDirectorios estado = estado_con_oficial(true);
  ui::poner(estado.enlace, "algo");
  estado.por_confirmar = directorio_de(3);
  estado.error = "malo";
  ui::reiniciar_directorios(estado);
  CHECK(estado.enlace[0] == '\0');
  CHECK_FALSE(estado.por_confirmar.has_value());
  CHECK(estado.error.empty());
  CHECK_FALSE(estado.oficial.has_value());
  CHECK_FALSE(estado.oficial_leido);
}
