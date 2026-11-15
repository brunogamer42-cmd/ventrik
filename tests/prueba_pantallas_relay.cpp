#include <functional>
#include <string>
#include <vector>

#include <doctest/doctest.h>
#include <imgui.h>
#include <imgui_impl_null.h>
#include <imgui_internal.h>

#include "client/invitacion.h"
#include "client/sala.h"
#include "client/ui/inicio.h"
#include "client/ui/piezas.h"
#include "client/ui/servidor.h"

namespace ui = ventrik::ui;

namespace {
class SinPantalla {
 public:
  SinPantalla() {
    REQUIRE(ui::preparar_interfaz(1.0f));
    REQUIRE(ImGui_ImplNull_Init());
  }
  ~SinPantalla() {
    ImGui_ImplNull_Shutdown();
    ImGui::DestroyContext();
  }
  SinPantalla(const SinPantalla&) = delete;
  SinPantalla& operator=(const SinPantalla&) = delete;

  std::vector<float> cuadro(const std::function<void()>& dibujar) {
    ImGui_ImplNull_NewFrame();
    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = ImVec2(1280, 900);
    io.AddMousePosEvent(1, 1);
    io.AddMouseButtonEvent(0, false);
    ImGui::NewFrame();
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

  std::vector<float> quieto(const std::function<void()>& dibujar) {
    cuadro(dibujar);
    const auto primero = cuadro(dibujar);
    CHECK(cuadro(dibujar) == primero);
    return primero;
  }
};
}

TEST_CASE("Inicio codigo: sin relay guardado lo dice y con relay muestra su nombre, sin animaciones") {
  SinPantalla sin_pantalla;
  ventrik::cliente::Guardados guardados;
  guardados.nombre = "Tano";
  ui::PantallaInicio pantalla;
  ui::llegar_enlace(pantalla, "K7Q2-XPLM");
  REQUIRE(pantalla.lectura == ventrik::cliente::LecturaDeInvitacion::codigo);
  const auto con_relay = [&](const std::string& nombre) {
    pantalla.relay_del_codigo = nombre;
    return sin_pantalla.quieto([&] { ui::dibujar_inicio(pantalla, guardados); });
  };
  const auto sin_relay = con_relay("");
  const auto corto = con_relay("R");
  const auto largo = con_relay("relay.de.prueba.bastante.largo.org");
  CHECK(sin_relay != corto);
  CHECK(corto.size() < largo.size());
  CHECK(con_relay("") == sin_relay);
}

TEST_CASE("Pantalla sala por relay: la barra de abajo dice por el relay, sin animaciones") {
  SinPantalla sin_pantalla;
  ventrik::protocolo::Presentado presentado{1, ventrik::protocolo::Rol::ninguno, "Servidor", {{1, "General"}},
                                            {{1, "Ana", 1}}};
  ventrik::cliente::Sala sala(presentado);
  sala.empezar();
  ui::PantallaServidor pantalla;
  pantalla.direccion = "203.0.113.20:7700";
  pantalla.nombre_servidor = "Servidor";
  const auto por_relay = [&](bool relay) {
    pantalla.por_relay = relay;
    return sin_pantalla.quieto([&] { ui::dibujar_servidor(pantalla, sala); });
  };
  const auto directo = por_relay(false);
  const auto relay = por_relay(true);
  CHECK(directo.size() < relay.size());
  CHECK(por_relay(false) == directo);
}
