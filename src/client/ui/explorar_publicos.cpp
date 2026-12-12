#include "client/ui/explorar.h"
#include "client/ui/piezas.h"
#include "client/ui/theme.h"
#include "common/textos.h"
#include <algorithm>
#include <string>

namespace ventrik::ui {

void dibujar_publicos(PantallaExplorar& pantalla, PedidoExplorar& pedido, ImVec2 desde, ImVec2 tamano) {
  const Idioma idioma = pantalla.idioma;
  PublicosEnPantalla& publicos = pantalla.publicos;

  if (publicos.directorios.empty()) {
    escribir(ImVec2(desde.x, desde.y + px(10)), texto(idioma, Clave::explorar_sin_directorio), color::texto2);
    return;
  }

  const float alto = dibujar_barra_publicos(pantalla, pedido, desde, tamano.x);

  const bool con_fichas = !publicos.estado.fichas.empty();
  if (publicos.rehacer && con_fichas) {
    publicos.filas = cliente::filtrar(publicos.estado.fichas, publicos.buscables, publicos.filtro,
                                      publicos.estado.pings);
    publicos.rehacer = false;
  }

  escribir_cortado(
      ImVec2(desde.x + tamano.x - px(200), desde.y + alto - px(27)), px(200),
      con_datos(texto(idioma, Clave::explorar_cuantos), {std::to_string(publicos.filas.size())}),
      color::texto2, Letra::normal, medida::letra_chica);

  const float y_pie = desde.y + tamano.y - px(40);
  escribir_cortado(ImVec2(desde.x, y_pie), tamano.x, texto(idioma, Clave::explorar_pie), color::apagado,
                   Letra::normal, medida::letra_chica);

  std::size_t i = publicos.directorio;
  if (i >= publicos.directorios.size()) i = 0;
  std::string_view nombre = publicos.directorios[i];
  if (i == 0 && publicos.con_oficial) nombre = texto(idioma, Clave::explorar_oficial);

  escribir_cortado(ImVec2(desde.x, y_pie + px(20)), tamano.x,
                   hace_cuanto(idioma, nombre, publicos.estado.fecha_ms, publicos.ahora_ms),
                   color::apagado, Letra::normal, medida::letra_chica);

  std::string aviso_datos;
  std::string_view aviso;
  const cliente::ResultadoDeLista ultimo = publicos.estado.ultimo;
  if (publicos.estado.bajando && !con_fichas) {
    aviso = texto(idioma, Clave::explorar_bajando);
  } else if (ultimo == cliente::ResultadoDeLista::sin_directorio ||
             ultimo == cliente::ResultadoDeLista::cortada) {
    aviso = texto(idioma, Clave::explorar_no_responde);
  } else if (ultimo == cliente::ResultadoDeLista::negado) {
    aviso_datos = con_datos(texto(idioma, Clave::explorar_negado),
                            {std::to_string(publicos.estado.segundos_de_espera)});
    aviso = aviso_datos;
  } else if (ultimo == cliente::ResultadoDeLista::dificil) {
    aviso = texto(idioma, Clave::explorar_muy_cargado);
  } else if (ultimo == cliente::ResultadoDeLista::otra_version) {
    aviso = texto(idioma, Clave::explorar_otra_version);
  }

  float y = desde.y + alto + px(8);
  if (!con_fichas) {
    if (!aviso.empty()) {
      escribir(ImVec2(desde.x, y), aviso, color::texto2);
    }
    return;
  }

  if (!aviso.empty()) {
    escribir(ImVec2(desde.x, y), aviso, color::naranja);
    y += px(24);
  }

  if (publicos.filas.empty()) {
    escribir(ImVec2(desde.x, y), texto(idioma, Clave::explorar_ninguno_coincide), color::texto2);
    return;
  }

  const float alto_lista = std::max(px(40), y_pie - px(8) - y);
  if (publicos.elegida) {
    dibujar_filas(pantalla, pedido, ImVec2(desde.x, y), ImVec2(tamano.x * 0.6f, alto_lista));
    dibujar_detalle(pantalla, pedido, ImVec2(desde.x + tamano.x * 0.6f, y),
                    ImVec2(tamano.x * 0.4f, alto_lista));
  } else {
    dibujar_filas(pantalla, pedido, ImVec2(desde.x, y), ImVec2(tamano.x, alto_lista));
  }
}

}
