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
  const float ancho = tamano.x * (pantalla.publicos.elegida ? 0.6f : 1.0f);
  const float alto = px(76);
  const float abajo = desde.y + tamano.y;
  float y = desde.y;
  for (std::size_t i = 0; i < pantalla.publicos.filas.size(); ++i) {
    if (y >= abajo) {
      break;
    }
    const cliente::FilaPublica& fila = pantalla.publicos.filas[i];
    const ImVec2 esquina(desde.x, y);
    const ImVec2 hasta(desde.x + ancho, y + alto);
    if (!ImGui::IsRectVisible(esquina, hasta)) {
      y += px(84);
      continue;
    }
    if (fila.cual >= pantalla.publicos.estado.fichas.size() ||
        fila.cual >= pantalla.publicos.buscables.size()) {
      y += px(84);
      continue;
    }
    const protocolo::FichaPublica& ficha = pantalla.publicos.estado.fichas[fila.cual];
    const cliente::FichaBuscable& buscable = pantalla.publicos.buscables[fila.cual];
    const auto local = cliente::en_red_local(ficha, pantalla.encontrados);

    panel(esquina, hasta);
    const float medio = y + alto / 2;
    const std::string_view nombre = ficha.ficha.nombre;
    avatar(ImVec2(desde.x + px(14), y + px(15)), px(44), iniciales(nombre),
           color_de_avatar(nombre), color::tinta, medida::letra_tarjeta);

    const float izquierda = desde.x + px(74);
    const std::string_view texto_estrella = texto(idioma, buscable.guardado ? Clave::explorar_quitar_favorito
                                                                           : Clave::explorar_agregar_favorito);
    const std::string_view texto_conectar = texto(idioma, Clave::explorar_conectar);
    const float ancho_conectar = ancho_boton(texto_conectar, Estilo::principal);
    const float x_conectar = hasta.x - px(14) - ancho_conectar;
    const float ancho_estrella = ancho_boton(texto_estrella, Estilo::contorneado);
    const float x_estrella = x_conectar - px(10) - ancho_estrella;
    const float ancho_candado = px(64);
    const float x_candado = x_estrella - px(8) - ancho_candado;
    const float ancho_personas = px(80);
    const float x_personas = x_candado - px(8) - ancho_personas;
    const float ancho_ping = px(60);
    const float x_ping = x_personas - px(8) - ancho_ping;
    const float derecha_texto = std::max(izquierda, x_ping - px(12));
    const float util = std::max(px(40), derecha_texto - izquierda);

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
                     buscable.parece_falso ? color::naranja : color::texto, Letra::fuerte,
                     medida::letra_tarjeta);
    escribir_cortado(ImVec2(izquierda, y + px(28)), util, descripcion, color_descripcion, Letra::normal,
                     medida::letra_chica);

    std::string etiquetas;
    for (const auto& etiqueta : ficha.ficha.etiquetas) {
      if (!etiquetas.empty()) {
        etiquetas += ' ';
      }
      etiquetas += etiqueta;
    }
    if (!etiquetas.empty()) {
      escribir_cortado(ImVec2(izquierda, y + px(44)), util, etiquetas, color::apagado, Letra::normal,
                       medida::letra_mini);
    }

    std::string lugar = ficha.ficha.pais;
    if (!ficha.ficha.ciudad.empty()) {
      if (!lugar.empty()) {
        lugar += " · ";
      }
      lugar += ficha.ficha.ciudad;
    }
    if (lugar.empty()) {
      lugar = cliente::kSinPais;
    }
    const std::string ip = ficha.directo ? red::a_texto(*ficha.directo)
                                         : std::string(texto(idioma, Clave::explorar_ip_oculta));
    escribir_cortado(ImVec2(izquierda, y + px(58)), util, lugar + " · " + ip, color::apagado, Letra::normal,
                     medida::letra_mini);

    std::string texto_ping;
    if (local) {
      texto_ping = con_datos(texto(idioma, Clave::explorar_ping),
                             {std::to_string(pantalla.encontrados[*local].ping_ms)});
    } else {
      const auto ping = cliente::ping_de(ficha, pantalla.publicos.estado.pings);
      if (ping == protocolo::kSinMedir) {
        texto_ping = std::string(texto(idioma, Clave::explorar_sin_ping));
      } else {
        texto_ping = con_datos(texto(idioma, Clave::explorar_ping), {std::to_string(ping)});
      }
    }
    escribir_cortado(ImVec2(x_ping, y + px(24)), ancho_ping, texto_ping, color::texto2, Letra::normal,
                     medida::letra_chica);

    const std::string texto_personas = con_datos(
        texto(idioma, ficha.ficha.personas >= ficha.ficha.tope ? Clave::explorar_lleno : Clave::explorar_personas),
        {std::to_string(ficha.ficha.personas), std::to_string(ficha.ficha.tope)});
    escribir_cortado(ImVec2(x_personas, y + px(24)), ancho_personas, texto_personas, color::texto2, Letra::normal,
                     medida::letra_chica);

    const std::string_view texto_candado = texto(
        idioma, ficha.ficha.solo_con_invitacion ? Clave::explorar_solo_invitacion
                                                : ficha.ficha.con_contrasena ? Clave::explorar_contrasena
                                                                             : Clave::explorar_abierto);
    escribir_cortado(ImVec2(x_candado, y + px(24)), ancho_candado, texto_candado, color::apagado, Letra::normal,
                     medida::letra_chica);

    ImGui::PushID(static_cast<int>(i));
    const float y_boton = medio - px(medida::alto_principal) / 2;
    bool estrella_click = false;
    if (!buscable.parece_falso) {
      ImGui::SetCursorScreenPos(ImVec2(x_estrella, y_boton));
      estrella_click = boton("##estrella", texto_estrella, Estilo::contorneado,
                             ImVec2(ancho_estrella, px(medida::alto_principal)));
    } else {
      escribir_cortado(ImVec2(x_estrella, y_boton), ancho_estrella, texto_estrella, color::apagado, Letra::normal,
                       medida::letra_chica);
    }
    bool conectar_click = false;
    if (!buscable.parece_falso) {
      ImGui::SetCursorScreenPos(ImVec2(x_conectar, y_boton));
      conectar_click = boton("##conectar", texto_conectar, Estilo::principal,
                             ImVec2(ancho_conectar, px(medida::alto_principal)));
    } else {
      escribir_cortado(ImVec2(x_conectar, y_boton), ancho_conectar, texto_conectar, color::apagado,
                       Letra::normal, medida::letra_chica);
    }

    const ImVec2 desde_estrella(x_estrella, y_boton);
    const ImVec2 hasta_estrella(x_estrella + ancho_estrella, y_boton + px(medida::alto_principal));
    const ImVec2 desde_conectar(x_conectar, y_boton);
    const ImVec2 hasta_conectar(x_conectar + ancho_conectar, y_boton + px(medida::alto_principal));
    const bool en_boton = ImGui::IsMouseHoveringRect(desde_estrella, hasta_estrella) ||
                          ImGui::IsMouseHoveringRect(desde_conectar, hasta_conectar);
    if (!en_boton && ImGui::IsMouseClicked(0) && ImGui::IsMouseHoveringRect(esquina, hasta)) {
      pantalla.publicos.elegida = fila.cual;
      pedido.elegir = fila.cual;
    }
    if (estrella_click) {
      pedido.estrella = fila.cual;
    }
    if (conectar_click) {
      pedido.conectar_ficha = fila.cual;
    }
    ImGui::PopID();

    if (!local && ficha.relay) {
      pedido.relays_visibles.push_back(*ficha.relay);
    }
    y += px(84);
  }
}

}
