#include "client/ui/reportar.h"
#include <algorithm>
#include <vector>
#include <imgui.h>
#include "client/horas.h"
#include "client/ui/piezas.h"

namespace ventrik::ui {

PedidoReportar dibujar_mios(PantallaReportar& pantalla) {
  PedidoReportar pedido;
  const auto t = [&](Clave clave) { return texto(pantalla.idioma, clave); };

  if (barra_con_volver(t(Clave::ajustes_volver), t(Clave::reportar_mis_reportes), {}, {})) {
    pedido.volver_a_nuevo = true;
  }
  if (ImGui::IsKeyPressed(ImGuiKey_Escape, false) &&
      !ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel)) {
    pedido.volver_a_nuevo = true;
  }

  const ImVec2 pantalla_entera = ImGui::GetIO().DisplaySize;
  const float arriba = px(55);
  ImGui::SetCursorScreenPos(ImVec2(0, arriba));
  ImGui::BeginChild("##mis_reportes", ImVec2(pantalla_entera.x, std::max(px(40), pantalla_entera.y - arriba)));
  const ImVec2 origen = ImGui::GetCursorScreenPos();
  const float ancho = std::min(pantalla_entera.x - px(48), px(760));
  const float x = origen.x + (pantalla_entera.x - ancho) / 2;
  float y = origen.y + px(20);
  ImGui::SetCursorScreenPos(ImVec2(x, y));

  if (pantalla.consultando) {
    escribir_parrafo(t(Clave::reportar_mios_consultando), color::apagado, ancho, medida::letra);
    y += px(28);
  } else if (pantalla.sin_respuesta) {
    escribir_parrafo(t(Clave::reportar_mios_sin_respuesta), color::amarillo, ancho, medida::letra);
    y += px(28);
  }

  if (pantalla.mios.empty()) {
    ImGui::SetCursorScreenPos(ImVec2(x, y));
    escribir_parrafo(t(Clave::reportar_mios_vacio), color::apagado, ancho, medida::letra);
    y = ImGui::GetCursorScreenPos().y;
  } else {
    std::vector<const cliente::ReporteGuardado*> ordenados;
    ordenados.reserve(pantalla.mios.size());
    for (const auto& reporte : pantalla.mios) {
      ordenados.push_back(&reporte);
    }
    std::sort(ordenados.begin(), ordenados.end(), [](const cliente::ReporteGuardado* a, const cliente::ReporteGuardado* b) {
      return a->creado_ms > b->creado_ms;
    });

    for (const auto* reporte : ordenados) {
      y += px(32);

      std::string numero_str;
      ImU32 color_numero = color::texto;
      if (reporte->estado == cliente::EstadoLocalDeReporte::enviado) {
        numero_str = protocolo::nombre_de_reporte(reporte->numero);
        color_numero = color::texto;
      } else {
        if (reporte->intentos == cliente::kIntentosRechazado) {
          numero_str = t(Clave::reportar_estado_rechazado);
          color_numero = color::amarillo;
        } else {
          numero_str = t(Clave::reportar_mios_esperando);
          color_numero = color::apagado;
        }
      }
      escribir(ImVec2(x, y), numero_str, color_numero, Letra::normal, medida::letra);

      std::string tipo_str;
      if (reporte->tipo == protocolo::TipoDeReporte::algo_anda_mal) {
        tipo_str = t(Clave::reportar_algo_anda_mal);
      } else {
        tipo_str = t(Clave::reportar_tengo_una_idea);
      }
      escribir(ImVec2(x + 0.22f * ancho, y), tipo_str, color::texto, Letra::normal, medida::letra);

      const std::string fecha_str = cliente::fecha_y_hora_local(reporte->creado_ms);
      escribir(ImVec2(x + 0.45f * ancho, y), fecha_str, color::texto, Letra::normal, medida::letra);

      if (reporte->estado == cliente::EstadoLocalDeReporte::enviado) {
        std::string estado_str;
        switch (reporte->ultimo_estado) {
          case protocolo::EstadoDeReporte::nuevo:
            estado_str = t(Clave::reportar_estado_nuevo);
            break;
          case protocolo::EstadoDeReporte::visto:
            estado_str = t(Clave::reportar_estado_visto);
            break;
          case protocolo::EstadoDeReporte::resuelto:
            estado_str = t(Clave::reportar_estado_resuelto);
            break;
          default:
            estado_str = t(Clave::reportar_estado_desconocido);
            break;
        }
        escribir(ImVec2(x + 0.75f * ancho, y), estado_str, color::texto, Letra::normal, medida::letra);
      }
    }
  }

  ImGui::SetCursorScreenPos(origen);
  ImGui::Dummy(ImVec2(ancho, y - origen.y + px(24)));
  ImGui::EndChild();

  return pedido;
}

}
