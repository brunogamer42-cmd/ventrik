#include "client/ui/explorar.h"
#include "client/ui/piezas.h"
#include "client/ui/theme.h"
#include "common/textos.h"

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace ventrik::ui {

namespace {

constexpr float kAltoFila = 76;
constexpr float kEntreFilas = 8;
constexpr float kLadoAvatar = 46;

bool fila(Idioma idioma, const cliente::ServidorGuardado& guardado, ImVec2 desde, float ancho) {
  const ImVec2 hasta(desde.x + ancho, desde.y + px(kAltoFila));
  panel(desde, hasta);

  const float medio = desde.y + px(kAltoFila) / 2;
  const std::string_view nombre = guardado.nombre_servidor.empty()
                                     ? std::string_view(guardado.nombre)
                                     : std::string_view(guardado.nombre_servidor);

  avatar(ImVec2(desde.x + px(14), desde.y + px(15)), px(kLadoAvatar), iniciales(nombre),
         color_de_avatar(nombre), color::tinta, medida::letra_tarjeta);

  bool por_relay = false;
  if (guardado.caminos.relay.has_value() && guardado.caminos.directos.empty()) {
    por_relay = red::a_texto(guardado.caminos.relay->camino.direccion) ==
                red::a_texto(guardado.direccion);
  }

  const std::string direccion = por_relay
                                    ? std::string(texto(idioma, Clave::explorar_ip_oculta))
                                    : red::a_texto(guardado.direccion);
  const std::string_view conectar = texto(idioma, Clave::explorar_conectar);
  const float ancho_conectar = ancho_boton(conectar, Estilo::principal);
  const float izquierda = desde.x + px(74);
  const float derecha = hasta.x - px(14) - ancho_conectar;

  escribir_cortado(ImVec2(izquierda, desde.y + px(14)), derecha - izquierda - px(14), nombre,
                   color::texto, Letra::fuerte, medida::letra_tarjeta);
  escribir_cortado(ImVec2(izquierda, desde.y + px(38)), derecha - izquierda - px(14), direccion,
                   color::apagado, Letra::normal, medida::letra_chica);

  ImGui::SetCursorScreenPos(ImVec2(derecha, medio - px(medida::alto_principal) / 2));
  return boton("##conectar", conectar, Estilo::principal,
               ImVec2(ancho_conectar, px(medida::alto_principal)));
}

}

void dibujar_guardados(PantallaExplorar& pantalla, PedidoExplorar& pedido, ImVec2 desde, ImVec2 tamano) {
  ImGui::SetCursorScreenPos(desde);
  ImGui::BeginChild("##guardados", tamano);

  const ImVec2 origen = ImGui::GetCursorScreenPos();
  const std::size_t n = pantalla.guardados == nullptr ? 0 : pantalla.guardados->size();
  const float alto_total = static_cast<float>(n) * px(kAltoFila + kEntreFilas);
  const float ancho = tamano.x - (alto_total > tamano.y ? ImGui::GetStyle().ScrollbarSize + px(4) : 0);

  if (n == 0) {
    escribir(origen, texto(pantalla.idioma, Clave::explorar_sin_guardados), color::apagado);
  }

  float abajo = origen.y;
  for (std::size_t i = 0; i < n; ++i) {
    const ImVec2 fila_desde(origen.x, abajo);
    if (ImGui::IsRectVisible(fila_desde, ImVec2(fila_desde.x + ancho, fila_desde.y + px(kAltoFila)))) {
      ImGui::PushID(static_cast<int>(i));
      ImGui::BeginDisabled(!pantalla.nombre_valido);
      const bool pulsado = fila(pantalla.idioma, (*pantalla.guardados)[i], fila_desde, ancho);
      ImGui::EndDisabled();
      if (pulsado && pantalla.nombre_valido) pedido.conectar_guardado = i;
      ImGui::PopID();
    }
    abajo += px(kAltoFila + kEntreFilas);
  }

  if (alto_total > 0) {
    ImGui::SetCursorScreenPos(origen);
    ImGui::Dummy(ImVec2(ancho, alto_total));
  }

  ImGui::EndChild();
}

}
