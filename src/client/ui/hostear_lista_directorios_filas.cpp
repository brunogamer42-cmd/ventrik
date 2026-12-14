#include "client/ui/hostear.h"
#include "client/ui/piezas.h"
#include "client/ui/theme.h"
#include "common/cifrado/huella.h"
#include "common/protocol/lista_del_servidor.h"
#include "common/red/red.h"
#include "common/textos.h"
#include <algorithm>
#include <cstddef>
#include <string>

namespace ventrik::ui {

float dibujar_filas_de_directorios(Idioma idioma, ListaDelPaso& lista, bool relay_en_uso, bool configurando,
                                   bool& cambio, float x, float y, float ancho) {
  ImGui::SetCursorScreenPos(ImVec2(x, y));
  escribir(ImVec2(x, y), texto(idioma, Clave::ajustes_red_directorios), color::texto, Letra::fuerte);
  y += px(30);

  if (relay_en_uso) {
    ImGui::SetCursorScreenPos(ImVec2(x, y));
    const auto aviso_relay = texto(idioma, Clave::hostear_publica_aviso_relay);
    escribir_envuelto(ImVec2(x, y), aviso_relay, color::texto2, ancho, medida::letra_chica);
    y += alto_envuelto(aviso_relay, ancho, medida::letra_chica) + px(10);
  }

  const float ancho_quitar = ancho_boton(texto(idioma, Clave::ajustes_red_quitar), Estilo::contorneado);
  const float ancho_nombre = ancho - ancho_quitar - px(10);
  for (std::size_t i = 0; i < lista.config.directorios.size(); ++i) {
    const auto& directorio = lista.config.directorios[i];
    ImGui::PushID(static_cast<int>(i));
    ImGui::SetCursorScreenPos(ImVec2(x, y));

    const std::string nombre =
        directorio.nombre.empty() ? red::a_texto(directorio.camino.direccion) : directorio.nombre;
    escribir_cortado(ImVec2(x, y), ancho_nombre, nombre, color::texto, Letra::fuerte);

    const std::string huella_corta = cifrado::Huella(directorio.huella).a_texto().substr(0, 9);
    ImGui::SetCursorScreenPos(ImVec2(x, y + px(26)));
    escribir(ImVec2(x, y + px(26)), huella_corta, color::texto2, Letra::normal, medida::letra_chica);

    if (configurando) {
      const auto it = std::find_if(lista.estados.begin(), lista.estados.end(),
                                   [&](const protocolo::EstadoEnDirectorio& e) { return e.huella == directorio.huella; });
      if (it != lista.estados.end()) {
        const auto estado_texto = texto_de_estado(idioma, *it);
        const float ancho_huella = medir(huella_corta, Letra::normal, medida::letra_chica).x;
        ImGui::SetCursorScreenPos(ImVec2(x + ancho_huella + px(10), y + px(26)));
        escribir(ImVec2(x + ancho_huella + px(10), y + px(26)), estado_texto, color::apagado, Letra::normal,
                 medida::letra_chica);
      }
    }

    ImGui::SetCursorScreenPos(ImVec2(x + ancho - ancho_quitar, y + px(9)));
    if (boton("##quitar_directorio", texto(idioma, Clave::ajustes_red_quitar), Estilo::contorneado,
              ImVec2(ancho_quitar, px(34)))) {
      lista.config.directorios.erase(lista.config.directorios.begin() + static_cast<std::ptrdiff_t>(i));
      cambio = true;
      ImGui::PopID();
      break;
    }

    ImGui::PopID();
    y += px(52);
  }

  if (lista.config.directorios.empty()) {
    ImGui::SetCursorScreenPos(ImVec2(x, y));
    const auto texto_sin = texto(idioma, Clave::hostear_publica_sin_directorios);
    escribir_envuelto(ImVec2(x, y), texto_sin, color::amarillo, ancho);
    y += alto_envuelto(texto_sin, ancho) + px(10);
  }

  return y + px(6);
}

}
