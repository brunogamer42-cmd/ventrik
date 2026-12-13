#include <ostream>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <utility>
#include <vector>

struct IUnknown;
#include <d3d9.h>

#include <doctest/doctest.h>
#include <imgui.h>
#include <imgui_impl_null.h>
#include <imgui_internal.h>

#include "client/ui/piezas.h"
#include "client/ui/reportar.h"

namespace ui = ventrik::ui;
using ventrik::cliente::EstadoLocalDeReporte;
using ventrik::cliente::ReporteGuardado;
using ventrik::protocolo::EstadoDeReporte;
using ventrik::protocolo::TipoDeReporte;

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

ReporteGuardado reporte(std::uint8_t semilla, EstadoLocalDeReporte estado, std::uint8_t intentos,
                        EstadoDeReporte visto) {
  ReporteGuardado nuevo;
  nuevo.estado = estado;
  nuevo.secreto.fill(semilla);
  nuevo.tipo = semilla % 2 == 0 ? TipoDeReporte::algo_anda_mal : TipoDeReporte::tengo_una_idea;
  nuevo.creado_ms = 1767225600000ull + semilla * 3600000ull;
  nuevo.intentos = intentos;
  nuevo.numero = estado == EstadoLocalDeReporte::enviado ? 40u + semilla : 0u;
  nuevo.ultimo_estado = visto;
  return nuevo;
}

ui::PedidoReportar mios(SinVentana& sin_ventana, ui::PantallaReportar& pantalla, ImVec2 mouse, bool clic = false,
                        ImGuiKey tecla = ImGuiKey_None) {
  ui::PedidoReportar pedido;
  sin_ventana.cuadro([&] { pedido = ui::dibujar_mios(pantalla); }, mouse, clic, tecla);
  return pedido;
}

bool pide_algo_mas_que_volver(const ui::PedidoReportar& pedido) {
  return pedido.cerrar || pedido.enviar || pedido.copiar || pedido.ver_previa || pedido.cambio || pedido.mios;
}
}

TEST_CASE("MisReportesDibuja") {
  std::vector<ReporteGuardado> variados;
  variados.push_back(reporte(1, EstadoLocalDeReporte::pendiente, 0, EstadoDeReporte::desconocido));
  variados.push_back(reporte(2, EstadoLocalDeReporte::pendiente, ventrik::cliente::kIntentosRechazado,
                             EstadoDeReporte::desconocido));
  variados.push_back(reporte(3, EstadoLocalDeReporte::enviado, 1, EstadoDeReporte::nuevo));
  variados.push_back(reporte(4, EstadoLocalDeReporte::enviado, 2, EstadoDeReporte::visto));
  variados.push_back(reporte(5, EstadoLocalDeReporte::enviado, 1, EstadoDeReporte::resuelto));
  std::vector<ReporteGuardado> todos;
  for (std::size_t i = 0; i < ventrik::cliente::kMaximoReportesGuardados; ++i) {
    todos.push_back(reporte(static_cast<std::uint8_t>(i), i % 3 == 0 ? EstadoLocalDeReporte::pendiente : EstadoLocalDeReporte::enviado,
                            static_cast<std::uint8_t>(i % 7 == 0 ? ventrik::cliente::kIntentosRechazado : 1), EstadoDeReporte::nuevo));
  }

  for (const auto& tamano : {ImVec2(800, 600), ImVec2(1280, 720)}) {
    SinVentana sin_ventana(1.0f, tamano);
    for (const char* idioma : {"es", "en"}) {
      for (const bool consultando : {false, true}) {
        for (const bool sin_respuesta : {false, true}) {
          for (const std::vector<ReporteGuardado>* lista : {&variados, &todos}) {
            ui::PantallaReportar pantalla;
            pantalla.idioma = ventrik::elegir_idioma(idioma);
            pantalla.vista = ui::VistaDeReportar::mios;
            pantalla.consultando = consultando;
            pantalla.sin_respuesta = sin_respuesta;
            pantalla.mios = *lista;
            for (int i = 0; i < 3; ++i) {
              CHECK_FALSE(mios(sin_ventana, pantalla, ImVec2(tamano.x / 2, tamano.y - 5)).volver_a_nuevo);
            }
            CHECK(pantalla.mios.size() == lista->size());
          }
        }
      }
    }
  }

  for (const bool consultando : {false, true}) {
    SinVentana sin_ventana(1.0f, ImVec2(1280, 720));
    ui::PantallaReportar pantalla;
    pantalla.idioma = ventrik::elegir_idioma("es");
    pantalla.vista = ui::VistaDeReportar::mios;
    pantalla.consultando = consultando;
    for (int i = 0; i < 3; ++i) {
      CHECK_FALSE(pide_algo_mas_que_volver(mios(sin_ventana, pantalla, ImVec2(640, 360))));
    }
  }
}

TEST_CASE("MisReportesVolverYEscape") {
  SinVentana sin_ventana(1.0f, ImVec2(1280, 720));
  ui::PantallaReportar pantalla;
  pantalla.idioma = ventrik::elegir_idioma("es");
  pantalla.vista = ui::VistaDeReportar::mios;
  pantalla.mios.push_back(reporte(1, EstadoLocalDeReporte::enviado, 1, EstadoDeReporte::nuevo));
  bool volvio = false;
  for (float y = 5; y < 60; y += 6) {
    for (float x = 5; x < 400; x += 10) {
      for (const bool clic : {false, true, false}) {
        const ui::PedidoReportar pedido = mios(sin_ventana, pantalla, ImVec2(x, y), clic);
        volvio = volvio || pedido.volver_a_nuevo;
        CHECK_FALSE(pide_algo_mas_que_volver(pedido));
      }
    }
  }
  CHECK(volvio);
  mios(sin_ventana, pantalla, ImVec2(700, 400));
  CHECK(mios(sin_ventana, pantalla, ImVec2(700, 400), false, ImGuiKey_Escape).volver_a_nuevo);
  CHECK_FALSE(mios(sin_ventana, pantalla, ImVec2(700, 400)).volver_a_nuevo);
}
