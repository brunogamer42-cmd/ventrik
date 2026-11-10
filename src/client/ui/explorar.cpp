#include "client/ui/explorar.h"

#include <string_view>

#include <imgui.h>

#include "client/ui/piezas.h"
#include "client/ui/theme.h"

namespace ventrik::ui {
namespace {
constexpr float kAltoBarra = 54;
constexpr float kEntreBarraYPestana = 20;
constexpr float kMargen = 28;
}

PedidoExplorar dibujar_explorar(PantallaExplorar& pantalla) {
  PedidoExplorar pedido;
  if (barra_con_volver(texto(pantalla.idioma, Clave::ajustes_volver),
                       texto(pantalla.idioma, Clave::explorar_titulo), {}, {})) {
    pedido.volver = true;
  }
  if (ImGui::IsKeyPressed(ImGuiKey_Escape, false) &&
      !ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel)) {
    pedido.volver = true;
  }
  const std::string_view red_local = texto(pantalla.idioma, Clave::explorar_red_local);
  const ImVec2 desde(px(kMargen), px(kAltoBarra + kEntreBarraYPestana));
  ImGui::SetCursorScreenPos(desde);
  const ImVec2 tamano(ancho_boton(red_local, Estilo::esquineros), px(medida::alto_esquineros));
  boton("##red_local", red_local, Estilo::esquineros, tamano);
  ImGui::GetWindowDrawList()->AddRectFilled(
      ImVec2(desde.x, desde.y + tamano.y),
      ImVec2(desde.x + tamano.x, desde.y + tamano.y + px(2)), tono(color::naranja));
  return pedido;
}
}
