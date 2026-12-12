#include "client/ui/explorar.h"
#include "client/ui/piezas.h"
#include "client/ui/theme.h"
#include "common/textos.h"
#include "common/cifrado/huella.h"
#include <array>
#include <string>

namespace ventrik::ui {

void dibujar_detalle(PantallaExplorar& pantalla, PedidoExplorar& pedido, ImVec2 desde, ImVec2 tamano) {
  if (!pantalla.publicos.elegida) return;
  const std::size_t cual = *pantalla.publicos.elegida;
  if (cual >= pantalla.publicos.estado.fichas.size() || cual >= pantalla.publicos.buscables.size()) return;

  const protocolo::FichaPublica& ficha = pantalla.publicos.estado.fichas[cual];
  const cliente::FichaBuscable& buscable = pantalla.publicos.buscables[cual];
  const Idioma idioma = pantalla.idioma;
  const auto local = cliente::en_red_local(ficha, pantalla.encontrados);
  const bool activa = !buscable.parece_falso && pantalla.nombre_valido;

  constexpr std::array<Clave, 4> claves_nivel = {Clave::nivel_basico, Clave::nivel_reforzado,
                                                 Clave::nivel_maximo, Clave::nivel_personalizado};

  ImGui::SetCursorScreenPos(desde);
  ImGui::BeginChild("##detalle_publico", tamano);
  const ImVec2 origen = ImGui::GetCursorScreenPos();
  const float margen = px(14);
  const float ancho = tamano.x - margen * 2.0f;
  float y = origen.y + margen;

  if (buscable.parece_falso) {
    escribir(ImVec2(origen.x + margen, y), texto(idioma, Clave::explorar_parece_falso), color::naranja, Letra::fuerte, medida::letra_chica);
    y += px(22);
  }

  avatar(ImVec2(origen.x + margen, y), px(44), iniciales(ficha.ficha.nombre), color_de_avatar(ficha.ficha.nombre), color::tinta, medida::letra_tarjeta);
  const float x_nombre = origen.x + margen + px(56);
  const float ancho_nombre = ancho - px(56);
  const float alto_nombre = alto_envuelto(ficha.ficha.nombre, ancho_nombre, medida::letra_tarjeta);
  escribir_envuelto(ImVec2(x_nombre, y), ficha.ficha.nombre, color::texto, ancho_nombre, medida::letra_tarjeta);

  y += std::max(px(52), alto_nombre + px(8));
  const float alto_descripcion = alto_envuelto(ficha.ficha.descripcion, ancho, medida::letra_chica);
  escribir_envuelto(ImVec2(origen.x + margen, y), ficha.ficha.descripcion, color::texto2, ancho, medida::letra_chica);
  y += std::max(px(18), alto_descripcion + px(10));

  const auto par = [&](Clave titulo, std::string_view valor, ImU32 color_valor = color::texto2) {
    const float x_titulo = origen.x + margen, x_valor = x_titulo + px(105);
    const float ancho_valor = std::max(px(40), ancho - px(105));
    escribir(ImVec2(x_titulo, y), texto(idioma, titulo), color::apagado, Letra::normal, medida::letra_chica);
    const float alto_valor = alto_envuelto(valor, ancho_valor, medida::letra_chica);
    escribir_envuelto(ImVec2(x_valor, y), valor, color_valor, ancho_valor, medida::letra_chica);
    y += std::max(px(22), alto_valor + px(6));
  };

  std::string ping = std::string(texto(idioma, Clave::explorar_sin_ping));
  if (local) ping = con_datos(texto(idioma, Clave::explorar_ping), {std::to_string(pantalla.encontrados[*local].ping_ms)});
  else if (pantalla.publicos.estado.midiendo) ping = std::string(texto(idioma, Clave::explorar_midiendo));
  else {
    const std::uint16_t medido = cliente::ping_de(ficha, pantalla.publicos.estado.pings);
    if (medido != protocolo::kSinMedir) ping = con_datos(texto(idioma, Clave::explorar_ping), {std::to_string(medido)});
  }
  par(Clave::explorar_det_ping, ping);

  if (local) {
    escribir(ImVec2(origen.x + margen, y), texto(idioma, Clave::explorar_det_red_local), color::texto2, Letra::normal, medida::letra_chica);
    y += px(22);
  }

  par(Clave::explorar_det_personas, con_datos(texto(idioma, ficha.ficha.personas >= ficha.ficha.tope ? Clave::explorar_lleno : Clave::explorar_personas), {std::to_string(ficha.ficha.personas), std::to_string(ficha.ficha.tope)}));

  std::string region = ficha.ficha.pais;
  if (region.empty()) region = std::string(texto(idioma, Clave::hostear_publica_sin_pais));
  else if (!ficha.ficha.ciudad.empty()) region.append(" · ").append(ficha.ficha.ciudad);
  par(Clave::explorar_det_region, region);

  const std::string direccion = ficha.directo ? red::a_texto(*ficha.directo) : std::string(texto(idioma, Clave::explorar_ip_oculta));
  par(Clave::explorar_det_direccion, direccion);

  const Clave acceso = ficha.ficha.solo_con_invitacion ? Clave::explorar_solo_invitacion
                           : ficha.ficha.con_contrasena    ? Clave::explorar_contrasena
                                                          : Clave::explorar_abierto;
  par(Clave::explorar_det_acceso, texto(idioma, acceso));

  const std::size_t nivel = static_cast<std::size_t>(ficha.ficha.nivel) % claves_nivel.size();
  par(Clave::explorar_det_seguridad, texto(idioma, claves_nivel[nivel]));

  escribir(ImVec2(origen.x + margen, y), texto(idioma, Clave::explorar_det_canales), color::apagado,
           Letra::normal, medida::letra_chica);
  y += px(20);
  for (const auto& canal : ficha.ficha.canales) {
    escribir(ImVec2(origen.x + margen + px(10), y),
             con_datos(texto(idioma, Clave::explorar_det_canal), {canal.nombre, std::to_string(canal.personas)}),
             color::texto2, Letra::normal, medida::letra_chica);
    y += px(20);
  }
  if (ficha.ficha.canales.empty()) y += px(4);

  escribir(ImVec2(origen.x + margen, y), texto(idioma, Clave::explorar_det_reglas), color::apagado,
           Letra::normal, medida::letra_chica);
  y += px(20);
  const float alto_reglas = alto_envuelto(ficha.ficha.reglas, ancho, medida::letra_chica);
  escribir_envuelto(ImVec2(origen.x + margen, y), ficha.ficha.reglas, color::texto2, ancho, medida::letra_chica);
  y += std::max(px(18), alto_reglas + px(10));

  par(Clave::explorar_det_huella, cifrado::Huella(ficha.huella).a_texto());
  escribir(ImVec2(origen.x + margen, y), texto(idioma, Clave::explorar_det_confia), color::apagado,
           Letra::normal, medida::letra_mini);
  y += px(22);

  const std::string_view texto_estrella = texto(idioma, buscable.guardado ? Clave::explorar_quitar_favorito
                                                                         : Clave::explorar_agregar_favorito);
  const std::string_view texto_conectar = texto(idioma, Clave::explorar_conectar);
  const float ancho_estrella = ancho_boton(texto_estrella, Estilo::contorneado);
  const float ancho_conectar = ancho_boton(texto_conectar, Estilo::principal);
  const float x_conectar = origen.x + tamano.x - margen - ancho_conectar;
  const float x_estrella = x_conectar - px(10) - ancho_estrella;
  const float alto_boton = px(medida::alto_principal);

  bool estrella_click = false;
  bool conectar_click = false;
  if (activa) {
    ImGui::SetCursorScreenPos(ImVec2(x_estrella, y));
    estrella_click = boton("##detalle_estrella", texto_estrella, Estilo::contorneado,
                            ImVec2(ancho_estrella, alto_boton));
    ImGui::SetCursorScreenPos(ImVec2(x_conectar, y));
    conectar_click = boton("##detalle_conectar", texto_conectar, Estilo::principal,
                            ImVec2(ancho_conectar, alto_boton));
  } else {
    escribir_cortado(ImVec2(x_estrella, y), ancho_estrella, texto_estrella, color::apagado,
                     Letra::normal, medida::letra_chica);
    escribir_cortado(ImVec2(x_conectar, y), ancho_conectar, texto_conectar, color::apagado,
                     Letra::normal, medida::letra_chica);
  }
  if (estrella_click) pedido.estrella = cual;
  if (conectar_click) pedido.conectar_ficha = cual;

  y += alto_boton;
  ImGui::SetCursorScreenPos(origen);
  ImGui::Dummy(ImVec2(tamano.x, y - origen.y));
  ImGui::EndChild();
}

}
