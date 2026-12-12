#include "client/ui/explorar.h"

#include "client/ui/piezas.h"
#include "client/ui/theme.h"
#include "common/textos.h"

#include <string>
#include <vector>

namespace ventrik::ui {

float dibujar_barra_publicos(PantallaExplorar& pantalla, PedidoExplorar& pedido, ImVec2 desde, float ancho) {
  auto& publicos = pantalla.publicos;
  if (publicos.directorios.empty()) {
    return 0;
  }

  const float x = desde.x;
  const float y1 = desde.y;
  const float y2 = desde.y + px(46);
  const float y3 = desde.y + px(92);

  ImGui::SetCursorScreenPos(ImVec2(x, y1));
  campo("##buscar_publicos", texto(pantalla.idioma, Clave::explorar_buscar_pista), publicos.texto,
        ImVec2(px(320), px(medida::alto_campo)), Icono::lupa);
  if (publicos.filtro.texto != publicos.texto.data()) {
    publicos.filtro.texto = publicos.texto.data();
    publicos.rehacer = true;
  }

  float derecha = x + ancho;
  ImGui::BeginDisabled(publicos.estado.bajando);
  pedido.bajar_de_nuevo = boton_a_la_izquierda("##bajar_de_nuevo", texto(pantalla.idioma, Clave::explorar_bajar_de_nuevo),
                                               Estilo::contorneado, derecha, y1, medida::alto_esquineros);
  ImGui::EndDisabled();

  std::vector<std::string> nombres = publicos.directorios;
  if (publicos.con_oficial) {
    nombres[0] = texto(pantalla.idioma, Clave::explorar_oficial);
  }
  const std::size_t directorio = publicos.directorio < nombres.size() ? publicos.directorio : 0;
  const auto elegido_directorio = desplegable("##directorio_publicos", ImVec2(derecha - px(260), y1), px(260), nombres,
                                               static_cast<int>(directorio),
                                               con_datos(texto(pantalla.idioma, Clave::explorar_directorio),
                                                         {std::string_view(nombres[directorio])}));
  if (elegido_directorio && static_cast<std::size_t>(*elegido_directorio) != publicos.directorio) {
    pedido.directorio = static_cast<std::size_t>(*elegido_directorio);
  }

  const Clave categorias[] = {
      Clave::explorar_categoria_todas,
      Clave::hostear_publica_categoria_shooters,
      Clave::hostear_publica_categoria_mmo,
      Clave::hostear_publica_categoria_estrategia,
      Clave::hostear_publica_categoria_survival,
      Clave::hostear_publica_categoria_charla,
      Clave::hostear_publica_categoria_musica,
  };
  float cx = x;
  for (std::size_t i = 0; i < std::size(categorias); ++i) {
    const std::string_view etiqueta = texto(pantalla.idioma, categorias[i]);
    const float ancho_chip = ancho_boton(etiqueta, Estilo::esquineros);
    ImGui::PushID(static_cast<int>(i));
    ImGui::SetCursorScreenPos(ImVec2(cx, y2));
    if (boton("##chip", etiqueta, Estilo::esquineros,
              ImVec2(ancho_chip, px(medida::alto_esquineros)))) {
      publicos.filtro.categoria = static_cast<std::uint8_t>(i);
      publicos.rehacer = true;
    }
    ImGui::PopID();
    if (publicos.filtro.categoria == i) {
      const float alto = px(medida::alto_esquineros);
      ImGui::GetWindowDrawList()->AddRectFilled(ImVec2(cx, y2 + alto), ImVec2(cx + ancho_chip, y2 + alto + px(2)),
                                               tono(color::naranja));
    }
    cx += ancho_chip + px(8);
  }

  std::vector<std::string> regiones;
  regiones.reserve(publicos.paises.size() + 2);
  regiones.push_back(std::string(texto(pantalla.idioma, Clave::explorar_region_todas)));
  for (const auto& pais : publicos.paises) {
    regiones.push_back(pais.nombre);
  }
  regiones.push_back(std::string(texto(pantalla.idioma, Clave::hostear_publica_sin_pais)));

  int elegida = 0;
  if (publicos.filtro.pais == cliente::kSinPais) {
    elegida = static_cast<int>(publicos.paises.size() + 1);
  } else if (!publicos.filtro.pais.empty()) {
    for (std::size_t i = 0; i < publicos.paises.size(); ++i) {
      if (publicos.paises[i].codigo == publicos.filtro.pais) {
        elegida = static_cast<int>(i + 1);
        break;
      }
    }
  }
  const auto elegida_region = desplegable("##region_publicos", ImVec2(x, y3), px(200), regiones, elegida);
  if (elegida_region) {
    const int indice = *elegida_region;
    if (indice == 0) {
      publicos.filtro.pais.clear();
    } else if (indice == static_cast<int>(publicos.paises.size() + 1)) {
      publicos.filtro.pais = cliente::kSinPais;
    } else {
      publicos.filtro.pais = publicos.paises[static_cast<std::size_t>(indice - 1)].codigo;
    }
    publicos.rehacer = true;
  }

  if (casilla(texto(pantalla.idioma, Clave::explorar_con_lugar), ImVec2(x + px(216), y3 + px(10)),
              publicos.filtro.con_lugar)) {
    publicos.filtro.con_lugar = !publicos.filtro.con_lugar;
    publicos.rehacer = true;
  }
  if (casilla(texto(pantalla.idioma, Clave::explorar_sin_contrasena), ImVec2(x + px(380), y3 + px(10)),
              publicos.filtro.sin_contrasena)) {
    publicos.filtro.sin_contrasena = !publicos.filtro.sin_contrasena;
    publicos.rehacer = true;
  }

  escribir(ImVec2(x + px(550), y3 + px(11)), texto(pantalla.idioma, Clave::explorar_ordenar), color::texto2);
  const auto elegido_orden = desplegable("##orden_publicos", ImVec2(x + px(640), y3), px(160), pantalla.idioma,
                                          {Clave::explorar_orden_ping, Clave::explorar_orden_personas,
                                           Clave::explorar_orden_nombre},
                                          static_cast<int>(publicos.filtro.orden));
  if (elegido_orden) {
    publicos.filtro.orden = static_cast<cliente::OrdenPublico>(*elegido_orden);
    publicos.rehacer = true;
  }

  return px(130);
}

}
