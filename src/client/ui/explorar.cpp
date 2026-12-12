#include "client/ui/explorar.h"

#include <algorithm>
#include <string>
#include <string_view>

#include <imgui.h>

#include "client/ui/piezas.h"
#include "client/ui/theme.h"
#include "common/cifrado/huella.h"

namespace ventrik::ui {
namespace {
constexpr float kAltoBarra = 54;
constexpr float kEntreBarraYPestana = 20;
constexpr float kMargen = 28;
constexpr float kEntrePestanas = 8;
constexpr float kDebajoDePestanas = 18;
constexpr float kAltoFila = 76;
constexpr float kEntreFilas = 8;
constexpr float kLadoAvatar = 46;
constexpr float kAltoAviso = 28;
constexpr std::size_t kLetrasDeHuellaCorta = 19;

bool pestana(const char* id, std::string_view etiqueta, float& x, float y, bool activa) {
  const ImVec2 tamano(ancho_boton(etiqueta, Estilo::esquineros), px(medida::alto_esquineros));
  ImGui::SetCursorScreenPos(ImVec2(x, y));
  const bool clic = boton(id, etiqueta, Estilo::esquineros, tamano);
  if (activa) {
    ImGui::GetWindowDrawList()->AddRectFilled(
        ImVec2(x, y + tamano.y),
        ImVec2(x + tamano.x, y + tamano.y + px(2)), tono(color::naranja));
  }
  x += tamano.x + px(kEntrePestanas);
  return clic && !activa;
}

bool fila(Idioma idioma, const cliente::Encontrado& uno, ImVec2 desde, float ancho) {
  const ImVec2 hasta(desde.x + ancho, desde.y + px(kAltoFila));
  panel(desde, hasta);
  const float medio = desde.y + px(kAltoFila) / 2;

  const std::string_view nombre = uno.nombre.empty() ? texto(idioma, Clave::explorar_puerto_abierto)
                                                     : std::string_view(uno.nombre);

  avatar(ImVec2(desde.x + px(14), desde.y + px(15)), px(kLadoAvatar), iniciales(nombre),
         color_de_avatar(nombre), color::tinta, medida::letra_tarjeta);

  const std::string_view conectar = texto(idioma, Clave::explorar_conectar);
  const float ancho_conectar = ancho_boton(conectar, Estilo::principal);
  const float izquierda = desde.x + px(74);
  const float derecha = hasta.x - px(14) - ancho_conectar;
  const float columna = std::max(px(60), (derecha - px(14) - izquierda) / 4);
  const float util = columna - px(12);

  escribir_cortado(ImVec2(izquierda, desde.y + px(14)), util, nombre,
                   uno.parece_falso ? color::naranja : color::texto, Letra::fuerte,
                   medida::letra_tarjeta);
  escribir_cortado(ImVec2(izquierda, desde.y + px(38)), util, red::a_texto(uno.direccion),
                   color::apagado, Letra::normal, medida::letra_chica);

  if (uno.parece_falso || uno.nombre_repetido) {
    escribir_cortado(
        ImVec2(izquierda, desde.y + px(56)), 3 * columna - px(12),
        texto(idioma, uno.parece_falso ? Clave::explorar_parece_falso : Clave::explorar_nombre_repetido),
        color::naranja, Letra::normal, medida::letra_mini);
  }

  escribir_en(izquierda + columna, desde.y + px(24),
              con_datos(texto(idioma, Clave::explorar_ping), {std::to_string(uno.ping_ms)}),
              color::texto2, Letra::normal, medida::letra, util);

  if (uno.huella) {
    escribir_en(izquierda + 2 * columna, desde.y + px(24),
                con_datos(texto(idioma, Clave::explorar_personas),
                          {std::to_string(uno.personas), std::to_string(uno.tope)}),
                color::texto2, Letra::normal, medida::letra, util);
    escribir_en(izquierda + 3 * columna, desde.y + px(24),
                texto(idioma, uno.solo_con_invitacion ? Clave::explorar_solo_invitacion
                                                      : uno.con_contrasena ? Clave::explorar_contrasena
                                                                           : Clave::explorar_abierto),
                color::texto2, Letra::normal, medida::letra, util);
    escribir_en(
        izquierda + 3 * columna, desde.y + px(46),
        con_datos(texto(idioma, Clave::explorar_huella),
                  {cifrado::Huella(*uno.huella).a_texto().substr(0, kLetrasDeHuellaCorta)}),
        color::apagado, Letra::normal, medida::letra_chica, util);
  } else {
    escribir_en(izquierda + 2 * columna, desde.y + px(24),
                texto(idioma, Clave::explorar_sin_huella), color::apagado, Letra::normal,
                medida::letra_chica, 2 * columna - px(12));
  }

  if (uno.parece_falso) {
    return false;
  }

  ImGui::SetCursorScreenPos(ImVec2(derecha, medio - px(medida::alto_principal) / 2));
  return boton("##conectar", conectar, Estilo::principal,
               ImVec2(ancho_conectar, px(medida::alto_principal)));
}

enum class Respuesta { nada, confiar, cancelar };

Respuesta aviso_de_huella(Idioma idioma, const cliente::Encontrado& uno, ImVec2 desde, float ancho) {
  const float x = desde.x + px(24);
  const float util = ancho - px(48);
  const std::string_view ayuda = texto(idioma, Clave::explorar_huella_nueva_ayuda);
  const std::string huella =
      uno.huella ? con_datos(texto(idioma, Clave::explorar_huella), {cifrado::Huella(*uno.huella).a_texto()})
                 : std::string();
  const std::string_view nombre = uno.nombre.empty() ? texto(idioma, Clave::explorar_puerto_abierto)
                                                     : std::string_view(uno.nombre);
  const float alto_ayuda = alto_envuelto(ayuda, util, medida::letra);
  const float alto_huella = alto_envuelto(huella, util, medida::letra);
  const float alto = px(24 + 28) + alto_ayuda + px(18 + 24 + 22) + alto_huella + px(22) + px(medida::alto_principal) + px(24);
  panel(desde, ImVec2(desde.x + ancho, desde.y + alto));
  float y = desde.y + px(24);
  escribir_cortado(ImVec2(x, y), util, texto(idioma, Clave::explorar_huella_nueva), color::naranja, Letra::fuerte,
                   medida::letra_tarjeta);
  y += px(28);
  escribir_envuelto(ImVec2(x, y), ayuda, color::texto2, util, medida::letra);
  y += alto_ayuda + px(18);
  escribir_cortado(ImVec2(x, y), util, nombre, color::texto, Letra::fuerte, medida::letra_tarjeta);
  y += px(24);
  escribir_cortado(ImVec2(x, y), util, red::a_texto(uno.direccion), color::apagado, Letra::normal,
                   medida::letra_chica);
  y += px(22);
  escribir_envuelto(ImVec2(x, y), huella, color::texto, util, medida::letra);
  y += alto_huella + px(22);
  const std::string_view confiar = texto(idioma, Clave::explorar_confiar);
  const std::string_view cancelar = texto(idioma, Clave::explorar_cancelar);
  const float ancho_confiar = ancho_boton(confiar, Estilo::principal);
  Respuesta respuesta = Respuesta::nada;
  ImGui::SetCursorScreenPos(ImVec2(x, y));
  if (boton("##confiar", confiar, Estilo::principal, ImVec2(ancho_confiar, px(medida::alto_principal)))) {
    respuesta = Respuesta::confiar;
  }
  ImGui::SetCursorScreenPos(ImVec2(x + ancho_confiar + px(10), y));
  if (boton("##cancelar", cancelar, Estilo::contorneado,
            ImVec2(ancho_boton(cancelar, Estilo::contorneado), px(medida::alto_principal)))) {
    respuesta = Respuesta::cancelar;
  }
  return respuesta;
}
}

PedidoExplorar dibujar_explorar(PantallaExplorar& pantalla) {
  PedidoExplorar pedido;
  const Idioma idioma = pantalla.idioma;
  if (barra_con_volver(texto(pantalla.idioma, Clave::ajustes_volver),
                       texto(pantalla.idioma, Clave::explorar_titulo), {}, {})) {
    pedido.volver = true;
    pantalla.por_confirmar.reset();
  }
  if (ImGui::IsKeyPressed(ImGuiKey_Escape, false) &&
      !ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel)) {
    if (pantalla.por_confirmar) {
      pantalla.por_confirmar.reset();
    } else {
      pedido.volver = true;
    }
  }

  const ImVec2 pantalla_entera = ImGui::GetIO().DisplaySize;
  const float y = px(kAltoBarra + kEntreBarraYPestana);
  float x = px(kMargen);
  const PestanaExplorar activa = pantalla.pestana;
  if (pestana("##publicos", texto(idioma, Clave::explorar_publicos), x, y, activa == PestanaExplorar::publicos)) {
    pedido.pestana = PestanaExplorar::publicos;
  }
  if (pestana("##red_local", texto(idioma, Clave::explorar_red_local), x, y, activa == PestanaExplorar::red_local)) {
    pedido.pestana = PestanaExplorar::red_local;
  }
  if (pestana("##guardados", texto(idioma, Clave::explorar_guardados), x, y, activa == PestanaExplorar::guardados)) {
    pedido.pestana = PestanaExplorar::guardados;
  }
  const float arriba_de_todo = y + px(medida::alto_esquineros + kDebajoDePestanas);
  const ImVec2 lugar(pantalla_entera.x - px(2 * kMargen),
                     std::max(px(kAltoFila), pantalla_entera.y - arriba_de_todo - px(kMargen)));
  if (activa == PestanaExplorar::publicos) {
    dibujar_publicos(pantalla, pedido, ImVec2(px(kMargen), arriba_de_todo), lugar);
    return pedido;
  }
  if (activa == PestanaExplorar::guardados) {
    dibujar_guardados(pantalla, pedido, ImVec2(px(kMargen), arriba_de_todo), lugar);
    return pedido;
  }

  float derecha = pantalla_entera.x - px(kMargen);
  ImGui::BeginDisabled(pantalla.buscando);
  pedido.buscar = boton_a_la_izquierda("##buscar", texto(idioma, Clave::explorar_buscar_de_nuevo),
                                       Estilo::contorneado, derecha, y, medida::alto_esquineros);
  pedido.buscar_por_puerto = boton_a_la_izquierda(
      "##por_puerto", texto(idioma, Clave::explorar_buscar_por_puerto), Estilo::contorneado, derecha,
      y, medida::alto_esquineros);
  ImGui::EndDisabled();

  const float arriba = y + px(medida::alto_esquineros + kDebajoDePestanas);
  const ImVec2 tamano(pantalla_entera.x - px(2 * kMargen),
                      std::max(px(kAltoFila), pantalla_entera.y - arriba - px(kMargen)));
  ImGui::SetCursorScreenPos(ImVec2(px(kMargen), arriba));
  ImGui::BeginChild("##encontrados", tamano);
  const ImVec2 origen = ImGui::GetCursorScreenPos();
  float abajo = origen.y;

  if (pantalla.por_confirmar) {
    const Respuesta respuesta = aviso_de_huella(idioma, *pantalla.por_confirmar, origen, tamano.x);
    if (respuesta == Respuesta::confiar) {
      pedido.confiar = pantalla.por_confirmar;
    }
    if (respuesta != Respuesta::nada) {
      pantalla.por_confirmar.reset();
    }
    ImGui::EndChild();
    return pedido;
  }

  if (pantalla.buscando || pantalla.encontrados.empty()) {
    escribir(origen,
             texto(idioma, pantalla.buscando ? Clave::explorar_buscando : Clave::explorar_nada),
             color::apagado);
    abajo += px(kAltoAviso);
  }

  const float alto_total = abajo - origen.y +
                           static_cast<float>(pantalla.encontrados.size()) * px(kAltoFila + kEntreFilas);
  const float ancho = tamano.x - (alto_total > tamano.y ? ImGui::GetStyle().ScrollbarSize + px(4) : 0);

  for (std::size_t i = 0; i < pantalla.encontrados.size(); ++i) {
    const ImVec2 desde(origen.x, abajo);
    if (ImGui::IsRectVisible(desde, ImVec2(desde.x + ancho, desde.y + px(kAltoFila)))) {
      ImGui::PushID(static_cast<int>(i));
      if (fila(idioma, pantalla.encontrados[i], desde, ancho)) {
        if (pantalla.encontrados[i].huella_nueva) {
          pantalla.por_confirmar = pantalla.encontrados[i];
        } else {
          pedido.conectar = i;
        }
      }
      ImGui::PopID();
    }
    abajo += px(kAltoFila + kEntreFilas);
  }

  if (alto_total > 0) {
    ImGui::SetCursorScreenPos(origen);
    ImGui::Dummy(ImVec2(ancho, alto_total));
  }
  ImGui::EndChild();
  return pedido;
}
}
