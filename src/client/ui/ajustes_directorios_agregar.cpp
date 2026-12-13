#include "client/ui/ajustes_directorios.h"
#include "client/lista_de_directorios.h"
#include "client/ui/hostear.h"
#include "client/ui/theme.h"
#include "common/cifrado/huella.h"
#include "common/protocol/lista_del_servidor.h"
#include "common/red/red.h"
#include <algorithm>
#include <string>

namespace ventrik::ui {

float dibujar_agregar_directorio(Idioma idioma, EstadoDeDirectorios& estado, const cliente::Guardados& actuales,
                                 const std::function<cliente::Guardados&()>& cambiar, float x, float y, float ancho) {
  const std::string_view agregar = texto(idioma, Clave::ajustes_red_agregar);
  if (!estado.por_confirmar.has_value()) {
    const float ancho_agregar = ancho_boton(agregar, Estilo::principal);
    ImGui::SetCursorScreenPos(ImVec2(x, y));
    campo("##enlace_directorio", texto(idioma, Clave::hostear_publica_agregar_pista), estado.enlace,
          ImVec2(ancho - ancho_agregar - px(8), px(38)), Icono::ninguno, 0, color::pozo);
    ImGui::SetCursorScreenPos(ImVec2(x + ancho - ancho_agregar, y));
    if (boton("##agregar_directorio", agregar, Estilo::principal, ImVec2(ancho_agregar, px(38)))) {
      const std::optional<protocolo::RelayConocido> directorio = directorio_de_enlace(estado.enlace.data());
      if (!directorio.has_value()) {
        estado.error = std::string(texto(idioma, Clave::hostear_publica_enlace_roto));
      } else if ((estado.oficial.has_value() && directorio->huella == estado.oficial->huella) ||
                 std::any_of(actuales.directorios.begin(), actuales.directorios.end(),
                             [&](const protocolo::RelayConocido& d) { return d.huella == directorio->huella; })) {
        estado.error = std::string(texto(idioma, Clave::hostear_publica_repetido));
      } else if (actuales.directorios.size() >= protocolo::kMaximoDirectoriosAgregados) {
        estado.error = std::string(texto(idioma, Clave::hostear_publica_lleno));
      } else {
        estado.error.clear();
        estado.por_confirmar = *directorio;
      }
    }
    if (!estado.error.empty()) {
      escribir_cortado(ImVec2(x, y + px(46)), ancho, estado.error, color::rojo, Letra::normal, medida::letra_chica);
      y += px(24);
    }
    return y + px(38);
  }

  const protocolo::RelayConocido nuevo = *estado.por_confirmar;
  escribir_cortado(ImVec2(x, y), ancho, texto(idioma, Clave::hostear_publica_confirmar_titulo), color::naranja,
                   Letra::fuerte, medida::letra_tarjeta);
  y += px(28);
  const std::string_view ayuda = texto(idioma, Clave::hostear_publica_confirmar_ayuda);
  escribir_envuelto(ImVec2(x, y), ayuda, color::texto2, ancho, medida::letra_chica);
  y += alto_envuelto(ayuda, ancho, medida::letra_chica);
  const std::string nombre = nuevo.nombre.empty() ? red::a_texto(nuevo.camino.direccion) : nuevo.nombre;
  escribir_cortado(ImVec2(x, y), ancho, nombre, color::texto, Letra::fuerte);
  y += px(28);
  const std::string huella = con_datos(texto(idioma, Clave::explorar_huella), {cifrado::Huella(nuevo.huella).a_texto()});
  escribir_envuelto(ImVec2(x, y), huella, color::texto, ancho, medida::letra);
  y += alto_envuelto(huella, ancho, medida::letra);
  const std::string_view aviso = texto(idioma, Clave::hostear_publica_aviso_ip);
  escribir_envuelto(ImVec2(x, y), aviso, color::naranja, ancho, medida::letra);
  y += alto_envuelto(aviso, ancho, medida::letra);

  const float alto = px(medida::alto_principal);
  const std::string_view cancelar = texto(idioma, Clave::explorar_cancelar);
  const float ancho_agregar = ancho_boton(agregar, Estilo::principal);
  ImGui::SetCursorScreenPos(ImVec2(x, y));
  if (boton("##confirmar_directorio", agregar, Estilo::principal, ImVec2(ancho_agregar, alto))) {
    cliente::agregar_directorio(cambiar(), nuevo);
    estado.por_confirmar.reset();
    estado.error.clear();
    poner(estado.enlace, "");
  }
  ImGui::SetCursorScreenPos(ImVec2(x + ancho_agregar + px(10), y));
  if (boton("##cancelar_directorio", cancelar, Estilo::contorneado,
            ImVec2(ancho_boton(cancelar, Estilo::contorneado), alto))) {
    estado.por_confirmar.reset();
  }
  return y + alto;
}

}
