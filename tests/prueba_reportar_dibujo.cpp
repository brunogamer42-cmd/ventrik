#include <ostream>
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <utility>

struct IUnknown;
#include <d3d9.h>

#include <doctest/doctest.h>
#include <imgui.h>
#include <imgui_impl_null.h>
#include <imgui_internal.h>

#include "client/ui/piezas.h"
#include "client/ui/reportar.h"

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

  void cuadro(const std::function<void()>& dibujar, ImVec2 mouse, bool clic, const char* texto = "",
              ImGuiKey tecla = ImGuiKey_None) {
    ImGui_ImplNull_NewFrame();
    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = tamano_;
    io.AddMousePosEvent(mouse.x, mouse.y);
    io.AddMouseButtonEvent(0, clic);
    io.AddInputCharactersUTF8(texto);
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

  bool escribiendo() const { return ImGui::GetIO().WantTextInput; }

 private:
  ImVec2 tamano_;
  ImGuiKey soltar_ = ImGuiKey_None;
};

ui::PantallaReportar pantalla_de(const char* idioma) {
  ui::PantallaReportar pantalla;
  pantalla.idioma = ventrik::elegir_idioma(idioma);
  return pantalla;
}

ui::PedidoReportar dibujar(SinVentana& sin_ventana, ui::PantallaReportar& pantalla, ImVec2 mouse, bool clic = false,
                           const char* texto = "", ImGuiKey tecla = ImGuiKey_None) {
  ui::PedidoReportar pedido;
  sin_ventana.cuadro([&] { pedido = ui::dibujar_reportar(pantalla); }, mouse, clic, texto, tecla);
  return pedido;
}

bool sin_pedidos(const ui::PedidoReportar& pedido) {
  return !pedido.cerrar && !pedido.enviar && !pedido.copiar && !pedido.ver_previa && !pedido.cambio &&
         !pedido.mios && !pedido.volver_a_nuevo;
}
}

TEST_CASE("ReportarDibujaSinVentana") {
  for (const auto& tamano : {ImVec2(800, 600), ImVec2(1280, 720)}) {
    SinVentana sin_ventana(1.0f, tamano);
    for (const auto tipo : {ventrik::protocolo::TipoDeReporte::algo_anda_mal,
                            ventrik::protocolo::TipoDeReporte::tengo_una_idea}) {
      for (const bool datos : {true, false}) {
        for (const bool con_previa : {false, true}) {
          for (const char* idioma : {"es", "en"}) {
            ui::PantallaReportar pantalla = pantalla_de(idioma);
            pantalla.tipo = tipo;
            pantalla.datos = datos;
            pantalla.despues_de_un_cierre = datos;
            pantalla.ver_previa = con_previa;
            pantalla.previa = con_previa ? "Tipo: prueba\n\nTexto de la previa" : "";
            pantalla.aviso = con_previa ? "aviso de prueba" : "";
            for (int i = 0; i < 3; ++i) {
              CHECK(sin_pedidos(dibujar(sin_ventana, pantalla, ImVec2(5, tamano.y - 5))));
            }
            CHECK(pantalla.ver_previa == con_previa);
          }
        }
      }
    }
  }

  {
  SinVentana sin_ventana(1.0f, ImVec2(1280, 720));
  ui::PantallaReportar pantalla = pantalla_de("es");
  pantalla.ver_previa = true;
  pantalla.previa = "previa de prueba";
  bool cerrar = false;
  bool enviar = false;
  bool copiar = false;
  bool ver_previa = false;
  bool mios = false;
  for (float y = 5; y < 720; y += 18) {
    for (float x = 5; x < 1280; x += 26) {
      for (const bool clic : {false, true, false}) {
        const ui::PedidoReportar pedido = dibujar(sin_ventana, pantalla, ImVec2(x, y), clic);
        cerrar = cerrar || pedido.cerrar;
        enviar = enviar || pedido.enviar;
        copiar = copiar || pedido.copiar;
        ver_previa = ver_previa || pedido.ver_previa;
        mios = mios || pedido.mios;
        CHECK_FALSE(pedido.volver_a_nuevo);
      }
    }
  }
  CHECK(cerrar);
  CHECK(enviar);
  CHECK(copiar);
  CHECK(ver_previa);
  CHECK(mios);
  }

  SinVentana otra(1.0f, ImVec2(1280, 720));
  ui::PantallaReportar con_escape = pantalla_de("es");
  dibujar(otra, con_escape, ImVec2(700, 400));
  CHECK(dibujar(otra, con_escape, ImVec2(700, 400), false, "", ImGuiKey_Escape).cerrar);
  CHECK_FALSE(dibujar(otra, con_escape, ImVec2(700, 400)).cerrar);
}

TEST_CASE("CambiarCampoCierraLaVistaPrevia") {
  SinVentana sin_ventana(1.0f, ImVec2(1280, 720));
  ui::PantallaReportar pantalla = pantalla_de("es");
  pantalla.ver_previa = true;
  pantalla.previa = "previa vieja";
  float donde = 0;
  for (float y = 60; y < 700 && donde == 0; y += 6) {
    for (const bool clic : {false, true, false}) {
      dibujar(sin_ventana, pantalla, ImVec2(300, y), clic);
    }
    dibujar(sin_ventana, pantalla, ImVec2(300, y));
    if (sin_ventana.escribiendo()) {
      donde = y;
    }
  }
  REQUIRE(donde > 0);
  CHECK(pantalla.ver_previa);
  CHECK(pantalla.previa == "previa vieja");

  const ui::PedidoReportar pedido = dibujar(sin_ventana, pantalla, ImVec2(300, donde), false, "a");
  CHECK(pedido.cambio);
  CHECK_FALSE(pantalla.ver_previa);
  CHECK(pantalla.previa.empty());
  CHECK(pantalla.que_paso[0] == 'a');
  CHECK(ui::formulario_de(pantalla).que_paso == "a");
}

TEST_CASE("FormularioDeCopiaLosCampos") {
  ui::PantallaReportar pantalla = pantalla_de("es");
  pantalla.tipo = ventrik::protocolo::TipoDeReporte::tengo_una_idea;
  pantalla.frecuencia = ventrik::cliente::Frecuencia::siempre;
  pantalla.datos = false;
  pantalla.despues_de_un_cierre = true;
  const std::string que_paso = "no anda el microfono";
  const std::string haciendo = "hablando en un canal";
  const std::string contacto = "alguien@example.com";
  std::copy(que_paso.begin(), que_paso.end(), pantalla.que_paso.begin());
  std::copy(haciendo.begin(), haciendo.end(), pantalla.haciendo.begin());
  std::copy(contacto.begin(), contacto.end(), pantalla.contacto.begin());
  const ventrik::cliente::FormularioDeReporte formulario = ui::formulario_de(pantalla);
  CHECK(formulario.tipo == ventrik::protocolo::TipoDeReporte::tengo_una_idea);
  CHECK(formulario.frecuencia == ventrik::cliente::Frecuencia::siempre);
  CHECK_FALSE(formulario.datos);
  CHECK(formulario.despues_de_un_cierre);
  CHECK(formulario.que_paso == que_paso);
  CHECK(formulario.haciendo == haciendo);
  CHECK(formulario.contacto == contacto);
}
