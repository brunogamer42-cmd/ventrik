#include <chrono>
#include <functional>
#include <utility>
#include <vector>

struct IUnknown;
#include <d3d9.h>

#include <doctest/doctest.h>
#include <imgui.h>
#include <imgui_impl_null.h>
#include <imgui_internal.h>

#include "client/guardados.h"
#include "client/ui/explorar.h"
#include "client/ui/inicio.h"
#include "client/ui/piezas.h"

namespace ui = ventrik::ui;

namespace {
class SinVentana {
 public:
  SinVentana(float escala, ImVec2 tamano) : tamano_(tamano) {
    REQUIRE(ui::preparar_interfaz(escala));
    REQUIRE(ImGui_ImplNull_Init());
  }
  ~SinVentana() {
    ImGui_ImplNull_Shutdown();
    ImGui::DestroyContext();
  }
  SinVentana(const SinVentana&) = delete;
  SinVentana& operator=(const SinVentana&) = delete;

  void cuadro(const std::function<void()>& dibujar, ImVec2 mouse, bool clic, ImGuiKey tecla = ImGuiKey_None) {
    ImGui_ImplNull_NewFrame();
    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = tamano_;
    io.AddMousePosEvent(mouse.x, mouse.y);
    io.AddMouseButtonEvent(0, clic);
    if (soltar_ != ImGuiKey_None) {
      io.AddKeyEvent(std::exchange(soltar_, ImGuiKey_None), false);
    }
    if (tecla != ImGuiKey_None) {
      io.AddKeyEvent(tecla, true);
      soltar_ = tecla;
    }
    ImGui::NewFrame();
    CHECK(ImGui::GetCurrentContext()->DebugDrawIdConflictsId == 0);
    ui::pantalla_completa(dibujar);
    ImGui::Render();
    CHECK(ImGui::GetCurrentContext()->ErrorCountCurrentFrame == 0);
  }

 private:
  ImVec2 tamano_;
  ImGuiKey soltar_ = ImGuiKey_None;
};

ui::PedidoExplorar explorar(SinVentana& sin_ventana, ui::PantallaExplorar& pantalla, ImVec2 mouse, bool clic = false,
                            ImGuiKey tecla = ImGuiKey_None) {
  ui::PedidoExplorar pedido;
  sin_ventana.cuadro([&] { pedido = ui::dibujar_explorar(pantalla); }, mouse, clic, tecla);
  return pedido;
}

bool tocar(SinVentana& sin_ventana, ui::PantallaExplorar& pantalla, ImVec2 donde) {
  bool volver = false;
  for (const bool clic : {false, true, false}) {
    volver = explorar(sin_ventana, pantalla, donde, clic).volver || volver;
  }
  return volver;
}
}

TEST_CASE("Explorar se dibuja sin errores a cualquier tamano y escala, y sin clic no pide nada") {
  for (const auto& [escala, tamano] : {std::make_pair(1.0f, ImVec2(1100, 640)), std::make_pair(1.0f, ImVec2(1376, 768)),
                                       std::make_pair(1.25f, ImVec2(1375, 800)), std::make_pair(1.5f, ImVec2(1650, 960))}) {
    for (const char* codigo : {"es", "en"}) {
      SinVentana sin_ventana(escala, tamano);
      ui::PantallaExplorar pantalla{ventrik::elegir_idioma(codigo)};
      for (float y = 5; y < tamano.y; y += 37) {
        for (float x = 5; x < tamano.x; x += 53) {
          CHECK_FALSE(explorar(sin_ventana, pantalla, ImVec2(x, y)).volver);
        }
      }
    }
  }
}

TEST_CASE("En Explorar, Volver y Escape piden volver, y la pestana Red local no pide nada") {
  SinVentana sin_ventana(1.0f, ImVec2(1376, 768));
  ui::PantallaExplorar pantalla{ventrik::elegir_idioma("es")};
  explorar(sin_ventana, pantalla, ImVec2(5, 5));
  CHECK(tocar(sin_ventana, pantalla, ImVec2(40, 27)));
  CHECK_FALSE(tocar(sin_ventana, pantalla, ImVec2(60, 93)));
  CHECK_FALSE(tocar(sin_ventana, pantalla, ImVec2(700, 400)));
  CHECK(explorar(sin_ventana, pantalla, ImVec2(700, 400), false, ImGuiKey_Escape).volver);
  CHECK_FALSE(explorar(sin_ventana, pantalla, ImVec2(700, 400)).volver);
}

TEST_CASE("banco de explorar" * doctest::skip()) {
  constexpr int kCuadros = 1000;
  SinVentana sin_ventana(1.0f, ImVec2(1376, 768));
  ui::PantallaExplorar pantalla{ventrik::elegir_idioma("es")};
  for (int i = 0; i < 30; ++i) {
    explorar(sin_ventana, pantalla, ImVec2(900, 400));
  }
  const auto desde = std::chrono::steady_clock::now();
  for (int i = 0; i < kCuadros; ++i) {
    explorar(sin_ventana, pantalla, ImVec2(900, 400));
  }
  MESSAGE("explorar vacia: "
          << std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - desde).count() / kCuadros
          << " us por cuadro, " << ImGui::GetDrawData()->TotalVtxCount << " vertices");
}

TEST_CASE("En Inicio, el boton Explorar pide abrir Explorar y Buscar en mi red sigue apagado") {
  SinVentana sin_ventana(1.0f, ImVec2(1280, 900));
  ui::PantallaInicio pantalla;
  pantalla.idioma = ventrik::elegir_idioma("es");
  const ventrik::cliente::Guardados guardados{};
  std::vector<float> explorar_en;
  std::vector<float> hostear_en;
  for (float x = 300; x < 1280; x += 6) {
    ui::Accion elegida = ui::Accion::ninguna;
    for (const bool clic : {false, true, false}) {
      ui::Pedido pedido;
      sin_ventana.cuadro([&] { pedido = ui::dibujar_inicio(pantalla, guardados); }, ImVec2(x, 129), clic);
      if (pedido.accion != ui::Accion::ninguna) {
        elegida = pedido.accion;
      }
    }
    CAPTURE(x);
    CHECK((elegida == ui::Accion::ninguna || elegida == ui::Accion::explorar || elegida == ui::Accion::hostear));
    if (elegida == ui::Accion::explorar) {
      explorar_en.push_back(x);
    } else if (elegida == ui::Accion::hostear) {
      hostear_en.push_back(x);
    }
  }
  REQUIRE_FALSE(explorar_en.empty());
  REQUIRE_FALSE(hostear_en.empty());
  CHECK(explorar_en.back() < hostear_en.front());
  CHECK(hostear_en.front() - explorar_en.back() > 60);
}
