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
#include "client/ui/ajustes.h"
#include "client/ui/ajustes_directorios.h"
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

  bool barrer(const std::function<void()>& dibujar, const std::function<bool()>& listo, bool desde_la_derecha = false) {
    for (float y = 40; y < tamano_.y - 4; y += 8) {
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
}

TEST_CASE("AjustesRedMuestraLaSeccionDirectoriosQuieta") {
  for (const float escala : {1.0f, 1.5f, 2.0f}) {
    SinPantalla sin_pantalla(escala, ImVec2(1280, 900));
    for (const std::uint8_t cuantos : {std::uint8_t{0}, std::uint8_t{2}, std::uint8_t{8}}) {
      ui::PantallaAjustes pantalla;
      pantalla.seccion = ui::Seccion::red;
      pantalla.directorios = estado_con_oficial(true);
      const Guardados guardados = con_agregados(cuantos);
      CHECK(sin_pantalla.quieta([&] { ui::dibujar_ajustes(pantalla, guardados); }));
      CHECK(pantalla.seccion == ui::Seccion::red);
    }
  }
}

TEST_CASE("AjustesRedEscapeCierraLaConfirmacionDelDirectorio") {
  SinPantalla sin_pantalla;
  const Guardados vacios;
  ui::PantallaAjustes pantalla;
  pantalla.seccion = ui::Seccion::red;
  pantalla.directorios = estado_con_oficial(false);
  ui::PedidoAjustes pedido;
  const auto dibujar = [&] { pedido = ui::dibujar_ajustes(pantalla, vacios); };
  sin_pantalla.cuadro(dibujar, ImVec2(5, 5), false);
  pantalla.directorios.por_confirmar = directorio_de(7);
  sin_pantalla.cuadro(dibujar, ImVec2(5, 5), false);
  sin_pantalla.cuadro(dibujar, ImVec2(5, 5), false);
  CHECK(pantalla.directorios.por_confirmar.has_value());
  sin_pantalla.apretar(ImGuiKey_Escape);
  sin_pantalla.cuadro(dibujar, ImVec2(5, 5), false);
  CHECK_FALSE(pedido.volver);
  CHECK_FALSE(pantalla.directorios.por_confirmar.has_value());
  CHECK(pantalla.seccion == ui::Seccion::red);
}
