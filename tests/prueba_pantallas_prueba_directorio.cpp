#include <algorithm>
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
#include "client/ui/hostear.h"
#include "client/ui/piezas.h"
#include "client/ui/theme.h"
#include "common/protocol/caminos.h"
#include "common/textos.h"

namespace ui = ventrik::ui;
namespace cliente = ventrik::cliente;
using ventrik::Clave;

namespace {
class SinPantalla {
 public:
  explicit SinPantalla(float escala = 1.0f, ImVec2 tamano = ImVec2(900, 1400)) : tamano_(tamano) {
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
    ImGui::NewFrame();
    CHECK(ImGui::GetCurrentContext()->DebugDrawIdConflictsId == 0);
    ui::pantalla_completa(dibujar);
    ImGui::Render();
    CHECK(ImGui::GetCurrentContext()->ErrorCountCurrentFrame == 0);
    std::vector<float> vertices;
    colores_.clear();
    const ImDrawData* datos = ImGui::GetDrawData();
    for (int i = 0; i < datos->CmdListsCount; ++i) {
      for (const ImDrawVert& vertice : datos->CmdLists[i]->VtxBuffer) {
        vertices.push_back(vertice.pos.x);
        vertices.push_back(vertice.pos.y);
        vertices.push_back(static_cast<float>(vertice.col));
        colores_.push_back(vertice.col);
      }
    }
    return vertices;
  }

  std::vector<float> quieto(const std::function<void()>& dibujar) {
    cuadro(dibujar, ImVec2(5, 5), false);
    const auto primero = cuadro(dibujar, ImVec2(5, 5), false);
    CHECK(cuadro(dibujar, ImVec2(5, 5), false) == primero);
    return primero;
  }

  std::ptrdiff_t cuantos_de(ImU32 color) const { return std::count(colores_.begin(), colores_.end(), color); }

  bool barrer(const std::function<void()>& dibujar, float escala, const std::function<bool()>& listo) {
    for (float y = 990; y > 20 * escala; y -= 5) {
      for (const float x : {28.0f, 70.0f, 160.0f}) {
        for (const bool clic : {false, true, false}) {
          cuadro(dibujar, ImVec2(x * escala, y), clic);
          if (listo()) {
            return true;
          }
        }
      }
    }
    return false;
  }

 private:
  ImVec2 tamano_;
  std::vector<ImU32> colores_;
};

ventrik::protocolo::RelayConocido relay_guardado(std::uint8_t marca) {
  ventrik::protocolo::RelayConocido relay;
  relay.nombre = "relay" + std::to_string(marca) + ".ventrik.example";
  relay.camino = caminos_de_prueba::camino_nombre(relay.nombre, 7703);
  relay.huella.fill(marca);
  return relay;
}

ui::RedDelPaso red_con_directorio() {
  ui::RedDelPaso red;
  ui::poner_red(red, ventrik::protocolo::ConfigDeRed{});
  red.hay_directorio = true;
  return red;
}

cliente::PruebaDesdeInternet prueba_con(cliente::Alcance alcance) {
  ventrik::red::Direccion publica;
  publica.ipv4 = 0xCB00712D;
  return cliente::PruebaDesdeInternet{alcance, publica, ventrik::protocolo::EstadoUpnp::apagado};
}

struct Panel {
  ui::CambioDeRed cambio;
  std::optional<std::pair<ImVec2, ImVec2>> caja;
  std::function<void()> dibujar(ui::RedDelPaso& red, float escala) {
    return [this, &red, escala] {
      ui::dibujar_desde_internet(ventrik::elegir_idioma("es"), red, cambio, caja, 30 * escala, 40 * escala, 440 * escala);
    };
  }
};
}

TEST_CASE("TextosPorDirectorioSinIp") {
  for (const char* codigo : {"es", "en"}) {
    const auto idioma = ventrik::elegir_idioma(codigo);
    for (const Clave clave : {Clave::hostear_red_responde_dir, Clave::hostear_red_no_responde_dir,
                              Clave::hostear_red_demasiadas_dir, Clave::hostear_red_sin_relay_dir,
                              Clave::hostear_red_sin_relay_ni_dir, Clave::hostear_red_prueba_por_directorio,
                              Clave::hostear_red_misma_casa_directorio}) {
      const std::string texto(ventrik::texto(idioma, clave));
      CHECK_FALSE(texto.empty());
      CHECK(texto.find('{') == std::string::npos);
    }
  }
}

TEST_CASE("ProbarSeHabilitaConDirectorio") {
  for (const float escala : {1.0f, 1.5f}) {
    SinPantalla sin_pantalla(escala);
    auto red = red_con_directorio();
    Panel panel;
    CHECK(sin_pantalla.barrer(panel.dibujar(red, escala), escala, [&] { return panel.cambio.probar; }));
    red.probando = true;
    panel.cambio = {};
    CHECK_FALSE(sin_pantalla.barrer(panel.dibujar(red, escala), escala, [&] { return panel.cambio.probar; }));
  }
}

TEST_CASE("ProbarSigueApagadoSinNada") {
  for (const float escala : {1.0f, 1.5f}) {
    SinPantalla sin_pantalla(escala);
    auto red = red_con_directorio();
    red.hay_directorio = false;
    Panel panel;
    CHECK_FALSE(sin_pantalla.barrer(panel.dibujar(red, escala), escala, [&] { return panel.cambio.probar; }));
    red.config.relays.push_back(relay_guardado(1));
    CHECK(sin_pantalla.barrer(panel.dibujar(red, escala), escala, [&] { return panel.cambio.probar; }));
  }
}

TEST_CASE("PanelPorDirectorioSeDibujaQuietoEnTodosLosEstados") {
  for (const float escala : {1.0f, 1.5f}) {
    SinPantalla sin_pantalla(escala);
    for (int alcance = 0; alcance <= static_cast<int>(cliente::Alcance::no_se_abrio); ++alcance) {
      for (const bool por_directorio : {true, false}) {
        auto red = red_con_directorio();
        red.por_directorio = por_directorio;
        red.prueba = prueba_con(static_cast<cliente::Alcance>(alcance));
        Panel panel;
        sin_pantalla.quieto(panel.dibujar(red, escala));
        REQUIRE(panel.caja);
        CHECK(panel.caja->second.y > 150 * escala);
        CHECK_FALSE(panel.cambio.cambio);
        CHECK_FALSE(panel.cambio.probar);
      }
    }
    auto sin_prueba = red_con_directorio();
    Panel panel;
    sin_pantalla.quieto(panel.dibujar(sin_prueba, escala));
  }
}

TEST_CASE("TextosPorDirectorioConUpnpNoDaRojo") {
  SinPantalla sin_pantalla;
  const auto rojos_con = [&](bool upnp) {
    auto red = red_con_directorio();
    red.por_directorio = true;
    red.config.upnp = upnp;
    red.prueba = prueba_con(cliente::Alcance::no_responde);
    Panel panel;
    sin_pantalla.quieto(panel.dibujar(red, 1.0f));
    return sin_pantalla.cuantos_de(ui::color::rojo);
  };
  const auto sin_upnp = rojos_con(false);
  const auto con_upnp = rojos_con(true);
  CHECK(sin_upnp > 0);
  CHECK(con_upnp < sin_upnp);
}

TEST_CASE("MismaRedPorDirectorioMuestraElAvisoDeMismaCasa") {
  SinPantalla sin_pantalla;
  const auto vertices_con = [&](bool por_directorio) {
    auto red = red_con_directorio();
    red.por_directorio = por_directorio;
    red.prueba = prueba_con(cliente::Alcance::misma_red);
    Panel panel;
    return sin_pantalla.quieto(panel.dibujar(red, 1.0f));
  };
  CHECK(vertices_con(true) != vertices_con(false));
  const std::string es(ventrik::texto(ventrik::elegir_idioma("es"), Clave::hostear_red_misma_casa_directorio));
  CHECK(es.find("misma casa") != std::string::npos);
  CHECK(es.find("otra conexi") != std::string::npos);
}

TEST_CASE("SinRelaysConDirectorioMuestraLaNotaDeLaPruebaPorDirectorio") {
  SinPantalla sin_pantalla;
  const auto vertices_con = [&](bool hay_directorio) {
    auto red = red_con_directorio();
    red.hay_directorio = hay_directorio;
    Panel panel;
    return sin_pantalla.quieto(panel.dibujar(red, 1.0f));
  };
  CHECK(vertices_con(true) != vertices_con(false));
}
