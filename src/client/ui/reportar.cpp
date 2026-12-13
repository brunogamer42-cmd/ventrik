#include "client/ui/reportar.h"
#include <algorithm>
#include <imgui.h>
#include "client/ui/piezas.h"

namespace ventrik::ui {

cliente::FormularioDeReporte formulario_de(const PantallaReportar& pantalla) {
  cliente::FormularioDeReporte r{};
  r.tipo = pantalla.tipo;
  r.que_paso = std::string(pantalla.que_paso.data());
  r.haciendo = std::string(pantalla.haciendo.data());
  r.frecuencia = pantalla.frecuencia;
  r.datos = pantalla.datos;
  r.despues_de_un_cierre = pantalla.despues_de_un_cierre;
  r.contacto = std::string(pantalla.contacto.data());
  return r;
}

PedidoReportar dibujar_reportar(PantallaReportar& pantalla) {
  PedidoReportar pedido{};
  auto t = [&](Clave clave) { return texto(pantalla.idioma, clave); };
  if (barra_con_volver(t(Clave::ajustes_volver), t(Clave::reportar_titulo), {}, {})) pedido.cerrar = true;
  if (ImGui::IsKeyPressed(ImGuiKey_Escape, false) &&
      !ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel)) pedido.cerrar = true;
  const ImVec2 entera = ImGui::GetIO().DisplaySize;
  float tope = entera.x - px(16);
  if (boton_a_la_izquierda("##mis_reportes", t(Clave::reportar_mis_reportes), Estilo::contorneado, tope, px(10))) pedido.mios = true;
  ImGui::SetCursorScreenPos(ImVec2(0, px(55)));
  ImGui::BeginChild("##reportar", ImVec2(entera.x, std::max(px(40), entera.y - px(55))));
  const ImVec2 origen = ImGui::GetCursorScreenPos();
  const float ancho = std::min(entera.x - px(48), px(760));
  const float x = origen.x + (entera.x - ancho) / 2;
  float y = origen.y + px(20);
  if (pantalla.despues_de_un_cierre) {
    escribir_parrafo(t(Clave::reportar_despues_de_cierre), color::amarillo, ancho, medida::letra_chica);
    y = ImGui::GetCursorScreenPos().y + px(8);
  }
  int tipo_elegido = pantalla.tipo == protocolo::TipoDeReporte::algo_anda_mal ? 0 : 1;
  ImGui::SetCursorScreenPos(ImVec2(x, y));
  int opt_tipo = selector_opciones("##tipo", {t(Clave::reportar_algo_anda_mal), t(Clave::reportar_tengo_una_idea)}, tipo_elegido, ImVec2(ancho, px(34)), -1, {});
  y = ImGui::GetCursorScreenPos().y + px(8);
  if (opt_tipo >= 0 && opt_tipo != tipo_elegido) {
    pantalla.tipo = opt_tipo == 0 ? protocolo::TipoDeReporte::algo_anda_mal : protocolo::TipoDeReporte::tengo_una_idea;
    pedido.cambio = true;
  }
  Clave titulo_que = pantalla.tipo == protocolo::TipoDeReporte::tengo_una_idea ? Clave::reportar_idea : Clave::reportar_que_paso;
  escribir(ImVec2(x, y), t(titulo_que), color::texto);
  y += px(20);
  ImGui::SetCursorScreenPos(ImVec2(x, y));
  if (ImGui::InputTextMultiline("##que_paso", pantalla.que_paso.data(), pantalla.que_paso.size(), ImVec2(ancho, px(120)))) pedido.cambio = true;
  if (pantalla.que_paso[0] == '\0') {
    Clave pista = pantalla.tipo == protocolo::TipoDeReporte::tengo_una_idea ? Clave::reportar_idea_pista : Clave::reportar_que_paso_pista;
    escribir(ImVec2(x + px(6), y + px(6)), t(pista), color::apagado, Letra::normal, medida::letra_chica);
  }
  y = ImGui::GetCursorScreenPos().y + px(8);
  if (pantalla.tipo == protocolo::TipoDeReporte::algo_anda_mal) {
    escribir(ImVec2(x, y), t(Clave::reportar_haciendo), color::texto);
    y += px(20);
    ImGui::SetCursorScreenPos(ImVec2(x, y));
    if (campo("##haciendo", t(Clave::reportar_haciendo_pista), gsl::span<char>(pantalla.haciendo), ImVec2(ancho, px(34)))) pedido.cambio = true;
    y = ImGui::GetCursorScreenPos().y + px(8);
    escribir(ImVec2(x, y), t(Clave::reportar_frecuencia), color::texto);
    y += px(20);
    int freq_elegida = static_cast<int>(pantalla.frecuencia);
    ImGui::SetCursorScreenPos(ImVec2(x, y));
    auto nueva_freq = desplegable("##frecuencia", ImVec2(x, y), ancho, pantalla.idioma, {Clave::reportar_frecuencia_siempre, Clave::reportar_frecuencia_a_veces, Clave::reportar_frecuencia_una_vez}, freq_elegida);
    y = ImGui::GetCursorScreenPos().y + px(8);
    if (nueva_freq && *nueva_freq >= 0 && *nueva_freq != freq_elegida) {
      pantalla.frecuencia = static_cast<cliente::Frecuencia>(*nueva_freq);
      pedido.cambio = true;
    }
  }
  if (casilla(t(Clave::reportar_datos_tecnicos), ImVec2(x, y), pantalla.datos)) {
    pantalla.datos = !pantalla.datos;
    pedido.cambio = true;
  }
  y += px(32);
  escribir_parrafo(t(Clave::reportar_datos_ayuda), color::apagado, ancho, medida::letra_chica);
  y = ImGui::GetCursorScreenPos().y + px(8);
  std::string_view etiqueta_previa = pantalla.ver_previa ? t(Clave::reportar_ocultar_que_se_envia) : t(Clave::reportar_ver_que_se_envia);
  ImVec2 tam_boton_previa(ancho_boton(etiqueta_previa, Estilo::contorneado), px(36));
  ImGui::SetCursorScreenPos(ImVec2(x, y));
  if (boton("##ver_previa", etiqueta_previa, Estilo::contorneado, tam_boton_previa)) pedido.ver_previa = true;
  y = ImGui::GetCursorScreenPos().y + px(8);
  if (pantalla.ver_previa) {
    ImGui::SetCursorScreenPos(ImVec2(x, y));
    ImGui::InputTextMultiline("##previa", pantalla.previa.data(), pantalla.previa.size() + 1, ImVec2(ancho, px(220)), ImGuiInputTextFlags_ReadOnly);
    y = ImGui::GetCursorScreenPos().y + px(8);
  }
  escribir(ImVec2(x, y), t(Clave::reportar_contacto), color::texto);
  y += px(20);
  ImGui::SetCursorScreenPos(ImVec2(x, y));
  if (campo("##contacto", t(Clave::reportar_contacto_pista), gsl::span<char>(pantalla.contacto), ImVec2(ancho, px(34)))) pedido.cambio = true;
  y = ImGui::GetCursorScreenPos().y + px(8);
  escribir_parrafo(t(Clave::reportar_contacto_ayuda), color::apagado, ancho, medida::letra_chica);
  y = ImGui::GetCursorScreenPos().y + px(8);
  float derecha = x + ancho;
  if (boton_a_la_izquierda("##enviar", t(Clave::reportar_enviar), Estilo::principal, derecha, y)) pedido.enviar = true;
  if (boton_a_la_izquierda("##copiar", t(Clave::reportar_copiar_github), Estilo::contorneado, derecha, y)) pedido.copiar = true;
  if (!pantalla.aviso.empty()) {
    auto m = medir(pantalla.aviso, Letra::normal, medida::letra);
    escribir_en(derecha - px(12) - m.x, y + px(18), pantalla.aviso, color::amarillo);
  }
  ImGui::SetCursorScreenPos(origen);
  ImGui::Dummy(ImVec2(ancho, y - origen.y + px(24)));
  ImGui::EndChild();
  if (pedido.cambio) {
    pantalla.ver_previa = false;
    pantalla.previa.clear();
  }
  return pedido;
}

}
