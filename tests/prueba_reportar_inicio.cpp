#include <ostream>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

struct IUnknown;
#include <d3d9.h>

#include <doctest/doctest.h>
#include <imgui.h>
#include <imgui_impl_null.h>
#include <imgui_internal.h>

#include "client/guardados.h"
#include "client/ui/inicio.h"
#include "client/ui/piezas.h"

namespace ui = ventrik::ui;

namespace {
constexpr float kAncho = 1376;
constexpr float kAlto = 768;

class SinVentana {
 public:
  explicit SinVentana(float escala, ImVec2 tamano = ImVec2(kAncho, kAlto)) : tamano_(tamano) {
    REQUIRE(ui::preparar_interfaz(escala));
    REQUIRE(ImGui_ImplNull_Init());
  }
  ~SinVentana() {
    ImGui_ImplNull_Shutdown();
    ImGui::DestroyContext();
  }
  SinVentana(const SinVentana&) = delete;
  SinVentana& operator=(const SinVentana&) = delete;

  void cuadro(const std::function<void()>& dibujar, ImVec2 mouse, bool clic) {
    ImGui_ImplNull_NewFrame();
    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = tamano_;
    io.AddMousePosEvent(mouse.x, mouse.y);
    io.AddMouseButtonEvent(0, clic);
    ImGui::NewFrame();
    CHECK(ImGui::GetCurrentContext()->DebugDrawIdConflictsId == 0);
    ui::pantalla_completa(dibujar);
    ImGui::Render();
    CHECK(ImGui::GetCurrentContext()->ErrorCountCurrentFrame == 0);
  }

 private:
  ImVec2 tamano_;
};

struct Hallazgos {
  std::vector<float> ajustes;
  std::vector<float> reportar;
  std::vector<float> reportarlo;
  std::vector<float> ahora_no;
  bool otro_pedido = false;
};

Hallazgos barrer(bool ofrecer, float desde_y, float hasta_y, float paso_y) {
  SinVentana sin_ventana(1.0f);
  ui::PantallaInicio pantalla;
  pantalla.idioma = ventrik::elegir_idioma("es");
  pantalla.ofrecer_reporte = ofrecer;
  const ventrik::cliente::Guardados guardados{};
  Hallazgos hallazgos;
  for (float y = desde_y; y < hasta_y; y += paso_y) {
    for (float x = 300; x < kAncho; x += 6) {
      bool ajustes = false;
      bool reportar = false;
      bool reportarlo = false;
      bool ahora_no = false;
      for (const bool clic : {false, true, false}) {
        ui::Pedido pedido;
        sin_ventana.cuadro([&] { pedido = ui::dibujar_inicio(pantalla, guardados); }, ImVec2(x, y), clic);
        ajustes = ajustes || pedido.ajustes;
        reportar = reportar || pedido.reportar;
        reportarlo = reportarlo || pedido.reportar_cierre;
        ahora_no = ahora_no || pedido.olvidar_cierre;
      }
      const int cuantos = static_cast<int>(ajustes) + static_cast<int>(reportar) + static_cast<int>(reportarlo) +
                          static_cast<int>(ahora_no);
      if (cuantos > 1) {
        hallazgos.otro_pedido = true;
      }
      if (ajustes) {
        hallazgos.ajustes.push_back(x);
      }
      if (reportar) {
        hallazgos.reportar.push_back(x);
      }
      if (reportarlo) {
        hallazgos.reportarlo.push_back(x);
      }
      if (ahora_no) {
        hallazgos.ahora_no.push_back(x);
      }
    }
  }
  return hallazgos;
}

int vertices_con(const std::string& aviso, bool ofrecer) {
  SinVentana sin_ventana(1.0f);
  ui::PantallaInicio pantalla;
  pantalla.idioma = ventrik::elegir_idioma("es");
  pantalla.aviso = aviso;
  pantalla.ofrecer_reporte = ofrecer;
  const ventrik::cliente::Guardados guardados{};
  for (int i = 0; i < 3; ++i) {
    sin_ventana.cuadro([&] { ui::dibujar_inicio(pantalla, guardados); }, ImVec2(5, 400), false);
  }
  return ImGui::GetDrawData()->TotalVtxCount;
}
}

TEST_CASE("BotonReportarActivo") {
  const Hallazgos hallazgos = barrer(false, 8, 80, 8);
  REQUIRE_FALSE(hallazgos.reportar.empty());
  REQUIRE_FALSE(hallazgos.ajustes.empty());
  CHECK(hallazgos.reportar.back() < hallazgos.ajustes.front());
  CHECK(hallazgos.reportarlo.empty());
  CHECK(hallazgos.ahora_no.empty());
  CHECK_FALSE(hallazgos.otro_pedido);
}

TEST_CASE("OfertaEnInicio") {
  const Hallazgos con_oferta = barrer(true, kAlto - 30, kAlto, 4);
  REQUIRE_FALSE(con_oferta.reportarlo.empty());
  REQUIRE_FALSE(con_oferta.ahora_no.empty());
  CHECK(con_oferta.ahora_no.back() < con_oferta.reportarlo.front());
  CHECK(con_oferta.reportar.empty());
  CHECK_FALSE(con_oferta.otro_pedido);

  const Hallazgos sin_oferta = barrer(false, kAlto - 30, kAlto, 4);
  CHECK(sin_oferta.reportarlo.empty());
  CHECK(sin_oferta.ahora_no.empty());

  const std::string aviso = "aviso de prueba largo para el pie";
  CHECK(vertices_con(aviso, true) == vertices_con(std::string(), true));
  CHECK(vertices_con(aviso, false) > vertices_con(std::string(), false));
}
