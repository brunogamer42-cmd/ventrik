#include "client/ui/ajustes_directorios.h"
#include "client/lista_de_directorios.h"
#include "client/ui/theme.h"
#include "common/cifrado/huella.h"
#include "common/protocol/lista_del_servidor.h"
#include "common/red/red.h"
#include <string>

namespace ventrik::ui {

void reiniciar_directorios(EstadoDeDirectorios& estado) { estado = EstadoDeDirectorios{}; }

float dibujar_directorios_de_ajustes(Idioma idioma, EstadoDeDirectorios& estado, const cliente::Guardados& actuales,
                                     const std::function<cliente::Guardados&()>& cambiar, float x, float y,
                                     float ancho) {
  const std::string_view nota = texto(idioma, Clave::ajustes_dir_nota);
  escribir_envuelto(ImVec2(x, y), nota, color::apagado, ancho, medida::letra_chica);
  y += alto_envuelto(nota, ancho, medida::letra_chica) + px(12);

  const std::string_view quitar = texto(idioma, Clave::ajustes_red_quitar);
  const float ancho_quitar = ancho_boton(quitar, Estilo::contorneado);
  const float ancho_texto = ancho - ancho_quitar - px(12);
  for (std::size_t i = 0; i < actuales.directorios.size(); ++i) {
    ImGui::PushID(static_cast<int>(i));
    const auto& directorio = actuales.directorios[i];
    const std::string nombre = directorio.nombre.empty() ? red::a_texto(directorio.camino.direccion) : directorio.nombre;
    escribir_cortado(ImVec2(x, y + px(6)), ancho_texto, nombre, color::texto, Letra::fuerte);
    escribir_cortado(ImVec2(x, y + px(28)), ancho_texto,
                     con_datos(texto(idioma, Clave::explorar_huella), {cifrado::Huella(directorio.huella).a_texto()}),
                     color::apagado, Letra::normal, medida::letra_chica);
    escribir_cortado(ImVec2(x, y + px(46)), ancho_texto, texto(idioma, Clave::hostear_publica_aviso_ip), color::apagado,
                     Letra::normal, medida::letra_chica);
    ImGui::SetCursorScreenPos(ImVec2(x + ancho - ancho_quitar, y + px(9)));
    if (boton("##quitar_directorio", quitar, Estilo::contorneado, ImVec2(ancho_quitar, px(34)))) {
      const auto huella = directorio.huella;
      cliente::quitar_directorio(cambiar(), huella);
      ImGui::PopID();
      break;
    }
    ImGui::PopID();
    y += px(70);
  }
  if (actuales.directorios.empty()) {
    escribir_cortado(ImVec2(x, y), ancho, texto(idioma, Clave::ajustes_dir_sin_agregados), color::apagado, Letra::normal,
                     medida::letra_chica);
    y += px(28);
  }
  return dibujar_agregar_directorio(idioma, estado, actuales, cambiar, x, y + px(10), ancho);
}

}
