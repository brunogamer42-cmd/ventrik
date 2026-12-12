#include "client/ui/explorar.h"
#include "client/ui/piezas.h"
#include "client/ui/theme.h"
#include "common/textos.h"
#include <algorithm>
#include <string>
namespace ventrik::ui {
void dibujar_filas(PantallaExplorar& pantalla, PedidoExplorar& pedido, ImVec2 desde, ImVec2 tamano) {
  pedido.relays_visibles.clear();
  const Idioma idioma = pantalla.idioma;
  const float ancho = tamano.x;
  const float alto = px(76), salto = px(84);
  const float alto_total = static_cast<float>(pantalla.publicos.filas.size()) * salto;
  ImGui::SetCursorScreenPos(desde);
  ImGui::BeginChild("##filas_publicas", ImVec2(ancho, tamano.y));
  const ImVec2 origen = ImGui::GetCursorScreenPos();
  float y = origen.y;
  std::size_t i = 0;
  for (const cliente::FilaPublica& fila : pantalla.publicos.filas) {
    const ImVec2 esquina(origen.x, y), hasta(origen.x + ancho, y + alto);
    if (!ImGui::IsRectVisible(esquina, hasta) || fila.cual >= pantalla.publicos.estado.fichas.size() ||
        fila.cual >= pantalla.publicos.buscables.size()) { y += salto; ++i; continue; }
    const protocolo::FichaPublica& ficha = pantalla.publicos.estado.fichas[fila.cual];
    const cliente::FichaBuscable& buscable = pantalla.publicos.buscables[fila.cual];
    const auto local = cliente::en_red_local(ficha, pantalla.encontrados);
    panel(esquina, hasta);
    const std::string_view nombre = ficha.ficha.nombre;
    avatar(ImVec2(origen.x + px(14), y + px(15)), px(44), iniciales(nombre), color_de_avatar(nombre), color::tinta,
           medida::letra_tarjeta);
    const float izquierda = origen.x + px(74);
    const std::string_view texto_estrella = texto(idioma, buscable.guardado ? Clave::explorar_quitar_favorito
                                                                           : Clave::explorar_agregar_favorito);
    const std::string_view texto_conectar = texto(idioma, Clave::explorar_conectar);
    const float ancho_conectar = ancho_boton(texto_conectar, Estilo::principal);
    const float x_conectar = hasta.x - px(14) - ancho_conectar;
    const float ancho_estrella = ancho_boton(texto_estrella, Estilo::contorneado);
    const float x_estrella = x_conectar - px(10) - ancho_estrella;
    const float ancho_candado = px(64), x_candado = x_estrella - px(8) - ancho_candado;
    const float ancho_personas = px(80), x_personas = x_candado - px(8) - ancho_personas;
    const float ancho_ping = px(60), x_ping = x_personas - px(8) - ancho_ping;
    const float util = std::max(px(40), std::max(izquierda, x_ping - px(12)) - izquierda);
    std::string_view descripcion = ficha.ficha.descripcion;
    ImU32 color_descripcion = color::texto2;
    if (buscable.parece_falso) {
      descripcion = texto(idioma, Clave::explorar_parece_falso);
      color_descripcion = color::naranja;
    } else if (!fila.por_nombre) {
      descripcion = texto(idioma, Clave::explorar_coincidio_otro);
      color_descripcion = color::apagado;
    }
    escribir_cortado(ImVec2(izquierda, y + px(8)), util, nombre,
                     buscable.parece_falso ? color::naranja : color::texto, Letra::fuerte, medida::letra_tarjeta);
    escribir_cortado(ImVec2(izquierda, y + px(28)), util, descripcion, color_descripcion, Letra::normal,
                     medida::letra_chica);
    std::string etiquetas;
    for (const auto& etiqueta : ficha.ficha.etiquetas) {
      etiquetas.append(etiquetas.empty() ? "" : " ").append(etiqueta);
    }
    if (!etiquetas.empty()) {
      escribir_cortado(ImVec2(izquierda, y + px(44)), util, etiquetas, color::apagado, Letra::normal,
                       medida::letra_mini);
    }
    std::string lugar = ficha.ficha.pais;
    if (!ficha.ficha.ciudad.empty()) lugar.append(lugar.empty() ? "" : " · ").append(ficha.ficha.ciudad);
    if (lugar.empty()) lugar = std::string(texto(idioma, Clave::hostear_publica_sin_pais));
    const std::string ip = ficha.directo ? red::a_texto(*ficha.directo)
                                         : std::string(texto(idioma, Clave::explorar_ip_oculta));
    escribir_cortado(ImVec2(izquierda, y + px(58)), util, lugar + " · " + ip, color::apagado, Letra::normal,
                     medida::letra_mini);
    std::string texto_ping = std::string(texto(idioma, Clave::explorar_sin_ping));
    if (local) texto_ping = con_datos(texto(idioma, Clave::explorar_ping), {std::to_string(pantalla.encontrados[*local].ping_ms)});
    else { const auto ping = cliente::ping_de(ficha, pantalla.publicos.estado.pings); if (ping != protocolo::kSinMedir) texto_ping = con_datos(texto(idioma, Clave::explorar_ping), {std::to_string(ping)}); }
    const std::string textos[] = {
      texto_ping,
      con_datos(texto(idioma, ficha.ficha.personas >= ficha.ficha.tope ? Clave::explorar_lleno : Clave::explorar_personas),
                {std::to_string(ficha.ficha.personas), std::to_string(ficha.ficha.tope)}),
      std::string(texto(idioma, ficha.ficha.solo_con_invitacion ? Clave::explorar_solo_invitacion : ficha.ficha.con_contrasena ? Clave::explorar_contrasena : Clave::explorar_abierto))};
    const float x_derecha[] = {x_ping, x_personas, x_candado};
    const float anchos_derecha[] = {ancho_ping, ancho_personas, ancho_candado};
    const ImU32 colores_derecha[] = {color::texto2, color::texto2, color::apagado};
    for (int c = 0; c < 3; ++c) {
      escribir_cortado(ImVec2(x_derecha[c], y + px(24)), anchos_derecha[c], textos[c], colores_derecha[c],
                       Letra::normal, medida::letra_chica);
    }
    ImGui::PushID(static_cast<int>(i));
    const float y_boton = y + (alto - px(medida::alto_principal)) / 2;
    bool estrella_click = false, conectar_click = false;
    const auto accion = [&](const char* id, std::string_view texto_b, Estilo estilo, float x, float ancho_b,
                            bool& pulsado) {
      if (buscable.parece_falso) escribir_cortado(ImVec2(x, y_boton), ancho_b, texto_b, color::apagado, Letra::normal, medida::letra_chica);
      else { ImGui::SetCursorScreenPos(ImVec2(x, y_boton)); pulsado = boton(id, texto_b, estilo, ImVec2(ancho_b, px(medida::alto_principal))); }
    };
    accion("##estrella", texto_estrella, Estilo::contorneado, x_estrella, ancho_estrella, estrella_click);
    accion("##conectar", texto_conectar, Estilo::principal, x_conectar, ancho_conectar, conectar_click);
    const ImVec2 desde_estrella(x_estrella, y_boton), hasta_estrella(x_estrella + ancho_estrella, y_boton + px(medida::alto_principal));
    const ImVec2 desde_conectar(x_conectar, y_boton), hasta_conectar(x_conectar + ancho_conectar, y_boton + px(medida::alto_principal));
    const bool en_boton = ImGui::IsMouseHoveringRect(desde_estrella, hasta_estrella) ||
                          ImGui::IsMouseHoveringRect(desde_conectar, hasta_conectar);
    if (!en_boton && ImGui::IsWindowHovered() && ImGui::IsMouseClicked(0) && ImGui::IsMouseHoveringRect(esquina, hasta)) { pantalla.publicos.elegida = fila.cual; pedido.elegir = fila.cual; }
    if (estrella_click) pedido.estrella = fila.cual;
    if (conectar_click) pedido.conectar_ficha = fila.cual;
    ImGui::PopID();
    if (!local && ficha.relay && ficha.relay->camino.tipo != protocolo::TipoDeCamino::nombre) pedido.relays_visibles.push_back(*ficha.relay);
    y += salto; ++i;
  }
  ImGui::SetCursorScreenPos(origen);
  ImGui::Dummy(ImVec2(ancho, alto_total));
  ImGui::EndChild();
}
}
