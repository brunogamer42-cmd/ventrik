#include "client/ui/invitar.h"

#include <algorithm>
#include <array>
#include <cstddef>

#include <imgui.h>
#include <mbedtls/platform_util.h>

#include "client/horas.h"
#include "client/sesion.h"
#include "client/ui/piezas.h"

namespace ventrik::ui {
namespace {
constexpr std::array<Clave, 7> kNombresDeVencimiento = {
    Clave::invitar_vence_30m, Clave::invitar_vence_1h, Clave::invitar_vence_6h,   Clave::invitar_vence_12h,
    Clave::invitar_vence_1d,  Clave::invitar_vence_7d, Clave::invitar_vence_nunca};

std::string nombre_de_vencimiento(Idioma idioma, std::uint8_t vence) {
  return std::string(texto(idioma, kNombresDeVencimiento[vence % kNombresDeVencimiento.size()]));
}

std::string nombre_de_usos(Idioma idioma, std::uint8_t usos) {
  const auto cuantos = protocolo::kUsosDeInvitacion[usos % protocolo::kUsosDeInvitacion.size()];
  return cuantos == 0 ? std::string(texto(idioma, Clave::invitar_sin_limite)) : std::to_string(cuantos);
}

template <typename Nombre>
bool elegir(const char* id, ImVec2 donde, float ancho, const std::vector<std::uint8_t>& ofrecidos, std::uint8_t& valor,
            Nombre&& nombre) {
  std::vector<std::string> nombres;
  int elegida = 0;
  for (std::size_t i = 0; i < ofrecidos.size(); ++i) {
    nombres.push_back(nombre(ofrecidos[i]));
    if (ofrecidos[i] == valor) {
      elegida = static_cast<int>(i);
    }
  }
  if (const auto nueva = desplegable(id, donde, ancho, nombres, elegida); nueva && !ofrecidos.empty()) {
    valor = ofrecidos[static_cast<std::size_t>(*nueva) % ofrecidos.size()];
    return true;
  }
  return false;
}

std::string estado_de(Idioma idioma, const protocolo::InvitacionInfo& info) {
  const auto t = [&](Clave clave) { return texto(idioma, clave); };
  std::string estado = info.usos == 0 ? std::string(t(Clave::invitar_sin_usar))
                       : info.usos_maximos == 0
                           ? con_datos(t(Clave::invitar_usos_sin_limite), {std::to_string(info.usos)})
                           : con_datos(t(Clave::invitar_usos_de),
                                       {std::to_string(info.usos), std::to_string(info.usos_maximos)});
  estado = con_datos(t(Clave::invitar_fila),
                     {estado, info.vence_ms == 0 ? std::string(t(Clave::invitar_no_vence))
                                                 : con_datos(t(Clave::invitar_vence_el),
                                                             {cliente::fecha_y_hora_local(info.vence_ms)})});
  if (!info.creador.empty()) {
    estado = con_datos(t(Clave::invitar_fila), {estado, con_datos(t(Clave::invitar_creada_por), {info.creador})});
  }
  if (!info.usada_por.empty()) {
    estado = con_datos(t(Clave::invitar_fila), {estado, con_datos(t(Clave::invitar_usada_por), {info.usada_por})});
  }
  return estado;
}

}

void olvidar_invitacion(PantallaInvitar& pantalla) {
  if (pantalla.vista) {
    for (std::string* texto : {&pantalla.vista->enlace, &pantalla.vista->corto, &pantalla.vista->codigo}) {
      mbedtls_platform_zeroize(&(*texto)[0], texto->size());
    }
  }
  pantalla.vista.reset();
  pantalla.copiado = false;
  pantalla.copiado_completo = false;
}

void negar_invitacion(PantallaInvitar& pantalla, const protocolo::Negado& negado) {
  pantalla.cargando = false;
  pantalla.error = cliente::explicar(pantalla.idioma, negado.motivo);
  if (negado.pedido == protocolo::TipoMensaje::crear_invitacion &&
      negado.motivo == protocolo::MotivoNegado::invitacion_invalida) {
    pantalla.solo_un_uso = true;
  }
}

std::vector<std::uint8_t> vencimientos_que_se_ofrecen(bool solo_un_uso) {
  std::vector<std::uint8_t> ofrecidos;
  for (std::size_t i = 0; i < protocolo::kVencimientosDeInvitacion.size(); ++i) {
    if (!solo_un_uso || protocolo::kVencimientosDeInvitacion[i] != 0) {
      ofrecidos.push_back(static_cast<std::uint8_t>(i));
    }
  }
  return ofrecidos;
}

std::vector<std::uint8_t> usos_que_se_ofrecen(bool solo_un_uso) {
  std::vector<std::uint8_t> ofrecidos;
  for (std::size_t i = 0; i < protocolo::kUsosDeInvitacion.size(); ++i) {
    if (!solo_un_uso || protocolo::kUsosDeInvitacion[i] == 1) {
      ofrecidos.push_back(static_cast<std::uint8_t>(i));
    }
  }
  return ofrecidos;
}

protocolo::OpcionesDeInvitacion opciones_para_recordar(const PantallaInvitar& pantalla,
                                                       const protocolo::OpcionesDeInvitacion& guardadas) {
  protocolo::OpcionesDeInvitacion opciones = pantalla.opciones;
  if (pantalla.solo_un_uso) {
    opciones.vence = guardadas.vence;
    opciones.usos = guardadas.usos;
  }
  return opciones;
}

protocolo::OpcionesDeInvitacion opciones_para_crear(const PantallaInvitar& pantalla, bool de_un_solo_uso) {
  protocolo::OpcionesDeInvitacion opciones = pantalla.opciones;
  opciones.un_solo_uso = de_un_solo_uso;
  const auto vencimientos = vencimientos_que_se_ofrecen(pantalla.solo_un_uso);
  if (std::find(vencimientos.begin(), vencimientos.end(), opciones.vence) == vencimientos.end()) {
    opciones.vence = vencimientos.back();
  }
  const auto usos = usos_que_se_ofrecen(pantalla.solo_un_uso || de_un_solo_uso);
  if (std::find(usos.begin(), usos.end(), opciones.usos) == usos.end()) {
    opciones.usos = usos.front();
  }
  return opciones;
}

float dibujar_invitaciones(PantallaInvitar& pantalla, PedidoInvitar& pedido, float x, float y, float ancho) {
  const Idioma idioma = pantalla.idioma;
  const auto t = [&](Clave clave) { return texto(idioma, clave); };
  const auto nota = [&](float arriba, std::string_view que, ImU32 color_nota) {
    escribir_envuelto(ImVec2(x, arriba), que, color_nota, ancho, medida::letra_chica);
    return arriba + alto_envuelto(que, ancho, medida::letra_chica) + px(8);
  };
  const auto ahora = cliente::ahora_ms();
  if (!pantalla.conectado) {
    return nota(y, t(Clave::invitar_sin_conexion), color::apagado);
  }
  pantalla.opciones = opciones_para_crear(pantalla, false);
  ImDrawList& dibujo = *ImGui::GetWindowDrawList();
  ImGui::PushID("##invitar");
  const auto& vista = pantalla.vista;
  escribir(ImVec2(x, y), t(Clave::invitar_enlace), color::apagado, Letra::normal, medida::letra_chica);
  y += px(20);
  const std::string_view copiar = t(pantalla.copiado ? Clave::invitar_copiado : Clave::invitar_copiar);
  const float ancho_copiar = ancho_boton(copiar, Estilo::principal);
  const float ancho_enlace = std::max(px(40), ancho - ancho_copiar - px(8));
  ImGui::BeginDisabled(pantalla.cargando || !vista);
  dibujo.AddRectFilled(ImVec2(x, y), ImVec2(x + ancho_enlace, y + px(medida::alto_campo)), tono(color::pozo));
  escribir_en(x + px(12), y + px(medida::alto_campo) / 2,
              vista ? std::string_view(vista->corto) : t(Clave::invitar_ninguna_a_la_vista),
              vista ? color::texto : color::apagado, vista ? Letra::fuerte : Letra::normal, medida::letra,
              ancho_enlace - px(24));
  ImGui::BeginDisabled(!vista);
  ImGui::SetCursorScreenPos(ImVec2(x + ancho_enlace + px(8), y));
  if (boton("##copiar_invitacion", copiar, Estilo::principal, ImVec2(ancho_copiar, px(medida::alto_campo))) && vista) {
    ImGui::SetClipboardText(vista->corto.c_str());
    pantalla.copiado = true;
    pantalla.copiado_completo = false;
  }
  ImGui::EndDisabled();
  y += px(medida::alto_campo + 6);
  if (vista) {
    const auto& elegidas = vista->opciones;
    std::string resumen = con_datos(t(Clave::invitar_resumen), {nombre_de_vencimiento(idioma, elegidas.vence),
                                                                nombre_de_usos(idioma, elegidas.un_solo_uso ? 1 : elegidas.usos)});
    for (const auto& [prendida, clave] : {std::make_pair(elegidas.sin_contrasena, Clave::invitar_resumen_sin_contrasena),
                                          std::make_pair(elegidas.temporal, Clave::invitar_resumen_temporal),
                                          std::make_pair(vista->relay.empty(), Clave::invitar_nota_codigo)}) {
      if (prendida) {
        resumen = con_datos(t(Clave::invitar_fila), {resumen, t(clave)});
      }
    }
    if (!vista->relay.empty()) {
      resumen = con_datos(t(Clave::invitar_fila), {resumen, con_datos(t(Clave::invitar_relay), {vista->relay})});
    }
    y = nota(y, resumen, color::apagado);
    ImGui::SetCursorScreenPos(ImVec2(x, y));
    ImGui::BeginDisabled(vista->enlace.empty());
    if (boton("##copiar_completo",
              t(pantalla.copiado_completo ? Clave::invitar_copiado_completo : Clave::invitar_copiar_completo),
              Estilo::esquineros, ImVec2(0, px(medida::alto_esquineros)))) {
      ImGui::SetClipboardText(vista->enlace.c_str());
      pantalla.copiado_completo = true;
      pantalla.copiado = false;
    }
    ImGui::EndDisabled();
    y += px(medida::alto_esquineros + 14);
  }
  const float mitad = (ancho - px(12)) / 2;
  ImGui::EndDisabled();
  const float derecha_x = x + mitad + px(12);
  escribir(ImVec2(x, y), t(Clave::invitar_vence_en), color::apagado, Letra::normal, medida::letra_chica);
  escribir(ImVec2(derecha_x, y), t(Clave::invitar_usos), color::apagado, Letra::normal, medida::letra_chica);
  y += px(20);
  pedido.recordar = elegir("##vence", ImVec2(x, y), mitad, vencimientos_que_se_ofrecen(pantalla.solo_un_uso),
                           pantalla.opciones.vence, [&](std::uint8_t vence) { return nombre_de_vencimiento(idioma, vence); });
  pedido.recordar = elegir("##usos", ImVec2(derecha_x, y), mitad, usos_que_se_ofrecen(pantalla.solo_un_uso),
                           pantalla.opciones.usos, [&](std::uint8_t usos) { return nombre_de_usos(idioma, usos); }) ||
                    pedido.recordar;
  y += px(medida::alto_campo + 16);
  for (auto [valor, clave] : {std::make_pair(&pantalla.opciones.sin_contrasena, Clave::invitar_sin_contrasena),
                              std::make_pair(&pantalla.opciones.temporal, Clave::invitar_temporal)}) {
    if (casilla(t(clave), ImVec2(x, y), *valor)) {
      *valor = !*valor;
      pedido.recordar = true;
    }
    y += px(32);
  }
  if (pantalla.solo_un_uso) {
    y = nota(y, t(Clave::invitar_nivel), color::amarillo);
  }
  ImGui::BeginDisabled(pantalla.cargando);
  ImGui::SetCursorScreenPos(ImVec2(x, y));
  if (boton("##crear_invitacion", t(Clave::invitar_crear), Estilo::contorneado, ImVec2(mitad, px(medida::alto_principal)))) {
    pedido.crear = opciones_para_crear(pantalla, false);
  }
  ImGui::SetCursorScreenPos(ImVec2(derecha_x, y));
  if (boton("##crear_un_uso", t(Clave::invitar_crear_un_uso), Estilo::esquineros, ImVec2(mitad, px(medida::alto_principal)))) {
    pedido.crear = opciones_para_crear(pantalla, true);
  }
  ImGui::EndDisabled();
  y += px(medida::alto_principal + 16);
  if (!pantalla.error.empty()) {
    y = nota(y, pantalla.error, color::rojo);
  }
  escribir(ImVec2(x, y), t(Clave::invitar_activas), color::texto, Letra::fuerte, medida::letra);
  y += px(26);
  std::size_t mostradas = 0;
  for (const auto& info : pantalla.activas) {
    if (info.anulada) {
      continue;
    }
    ++mostradas;
    const float alto = px(52);
    const float medio = y + alto / 2;
    dibujo.AddRectFilled(ImVec2(x, y), ImVec2(x + ancho, y + alto), tono(color::pozo));
    ImGui::PushID(static_cast<int>(info.id));
    float derecha = x + ancho - px(10);
    if (se_puede_anular(info, ahora)) {
      if (boton_a_la_izquierda("##anular", t(Clave::invitar_anular), Estilo::esquineros, derecha, medio - px(16), 32)) {
        pedido.anular = info.id;
      }
    }
    ImGui::PopID();
    const std::string nombre = vista && vista->id == info.id && !vista->codigo.empty()
                                   ? vista->codigo
                                   : con_datos(t(Clave::invitar_numero), {std::to_string(info.id)});
    float izquierda = escribir_en(x + px(12), medio, nombre, color::texto, Letra::fuerte, medida::letra) + px(10);
    if (info.un_solo_uso) {
      chip(ImVec2(izquierda, medio - px(8)), t(Clave::invitar_un_solo_uso));
      izquierda += ancho_chip(t(Clave::invitar_un_solo_uso)) + px(10);
    }
    escribir_en(izquierda, medio, estado_de(idioma, info), color::apagado, Letra::normal, medida::letra_chica,
                std::max(px(10), derecha - izquierda));
    y += alto + px(2);
  }
  if (mostradas == 0) {
    y = nota(y, t(pantalla.cargando ? Clave::invitar_cargando : Clave::invitar_ninguna), color::apagado);
  }
  y += px(10);
  dibujo.AddRectFilled(ImVec2(x, y), ImVec2(x + ancho, y + 1), tono(color::linea));
  y += px(14);
  escribir(ImVec2(x, y), t(Clave::invitar_huella), color::apagado, Letra::normal, medida::letra_chica);
  y += px(20);
  escribir_envuelto(ImVec2(x, y), pantalla.huella, color::texto, ancho, medida::letra);
  y += alto_envuelto(pantalla.huella, ancho, medida::letra) + px(6);
  y = nota(y, t(Clave::invitar_huella_ayuda), color::apagado);
  ImGui::PopID();
  return y;
}

PedidoInvitar dibujar_invitar(PantallaInvitar& pantalla) {
  PedidoInvitar pedido;
  if (barra_con_volver(texto(pantalla.idioma, Clave::ajustes_volver),
                       texto(pantalla.idioma, Clave::invitar_titulo), {}, {})) {
    pedido.cerrar = true;
  }
  if (ImGui::IsKeyPressed(ImGuiKey_Escape, false) &&
      !ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel)) {
    pedido.cerrar = true;
  }
  const ImVec2 pantalla_entera = ImGui::GetIO().DisplaySize;
  const float arriba = px(55);
  ImGui::SetCursorScreenPos(ImVec2(0, arriba));
  ImGui::BeginChild("##invitar_gente", ImVec2(pantalla_entera.x, std::max(px(40), pantalla_entera.y - arriba)));
  const ImVec2 origen = ImGui::GetCursorScreenPos();
  const float ancho = std::min(pantalla_entera.x - px(48), px(860));
  const float abajo = dibujar_invitaciones(pantalla, pedido, origen.x + px(24), origen.y + px(20), ancho);
  ImGui::SetCursorScreenPos(origen);
  ImGui::Dummy(ImVec2(ancho, abajo - origen.y + px(24)));
  ImGui::EndChild();
  return pedido;
}
}
