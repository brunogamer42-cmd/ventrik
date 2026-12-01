#include "client/ui/hostear.h"
#include "client/ui/piezas.h"
#include "client/ui/theme.h"
#include "common/cifrado/huella.h"
#include "common/red/red.h"
#include "common/textos.h"
#include <string>

namespace ventrik::ui {

float dibujar_directorios_de_lista(Idioma idioma, ListaDelPaso& lista, bool relay_en_uso, bool configurando,
                                   bool& cambio, float x, float y, float ancho) {
  y = dibujar_filas_de_directorios(idioma, lista, relay_en_uso, configurando, cambio, x, y, ancho);
  const std::string rotulo_agregar(texto(idioma, Clave::ajustes_red_agregar));
  const float ancho_de_agregar = ancho_boton(rotulo_agregar, Estilo::principal);
  if (!lista.por_agregar.has_value()) {
    const float ancho_del_campo = ancho - ancho_de_agregar - px(8);
    ImGui::SetCursorScreenPos(ImVec2(x, y));
    campo("##enlace_directorio", texto(idioma, Clave::hostear_publica_agregar_pista), lista.enlace,
          ImVec2(ancho_del_campo, px(medida::alto_principal)));
    ImGui::SetCursorScreenPos(ImVec2(x + ancho_del_campo + px(8), y));
    if (boton("##agregar_directorio", rotulo_agregar, Estilo::principal,
              ImVec2(ancho_de_agregar, px(medida::alto_principal)))) {
      const std::optional<protocolo::RelayConocido> nuevo = directorio_de_enlace(lista.enlace.data());
      if (!nuevo.has_value()) {
        lista.problema = std::string(texto(idioma, Clave::hostear_publica_enlace_roto));
      } else {
        const std::optional<Clave> problema = problema_de_agregar(lista, *nuevo);
        if (problema.has_value()) {
          lista.problema = std::string(texto(idioma, *problema));
        } else {
          lista.problema.clear();
          lista.por_agregar = *nuevo;
        }
      }
    }
    y += px(medida::alto_principal) + px(6);
    if (!lista.problema.empty() &&
        lista.problema != std::string(texto(idioma, Clave::hostear_publica_invalida))) {
      escribir_cortado(ImVec2(x, y), ancho, lista.problema, color::rojo, Letra::normal, medida::letra_chica);
      y += px(medida::letra_chica + 6);
    }
  }
  if (lista.por_agregar.has_value()) {
    const protocolo::RelayConocido& nuevo = *lista.por_agregar;
    escribir(ImVec2(x, y), texto(idioma, Clave::hostear_publica_confirmar_titulo), color::naranja, Letra::fuerte,
             medida::letra_tarjeta);
    y += px(medida::letra_tarjeta + 8);
    const std::string ayuda(texto(idioma, Clave::hostear_publica_confirmar_ayuda));
    escribir_envuelto(ImVec2(x, y), ayuda, color::texto2, ancho);
    y += alto_envuelto(ayuda, ancho) + px(8);
    const std::string nombre = nuevo.nombre.empty() ? red::a_texto(nuevo.camino.direccion) : nuevo.nombre;
    escribir(ImVec2(x, y), nombre, color::texto, Letra::fuerte, medida::letra);
    y += px(medida::letra + 6);
    const std::string linea_de_huella(
        con_datos(texto(idioma, Clave::explorar_huella), {cifrado::Huella(nuevo.huella).a_texto()}));
    escribir_envuelto(ImVec2(x, y), linea_de_huella, color::texto, ancho);
    y += alto_envuelto(linea_de_huella, ancho) + px(8);
    const std::string aviso(texto(idioma, Clave::hostear_publica_aviso_ip));
    escribir_envuelto(ImVec2(x, y), aviso, color::amarillo, ancho);
    y += alto_envuelto(aviso, ancho) + px(10);
    const std::string rotulo_cancelar(texto(idioma, Clave::explorar_cancelar));
    ImGui::SetCursorScreenPos(ImVec2(x, y));
    if (boton("##confirmar_directorio", rotulo_agregar, Estilo::principal,
              ImVec2(ancho_de_agregar, px(medida::alto_principal)))) {
      const std::optional<Clave> problema = problema_de_agregar(lista, nuevo);
      if (problema.has_value()) {
        lista.problema = std::string(texto(idioma, *problema));
        lista.por_agregar.reset();
      } else {
        lista.config.directorios.push_back(nuevo);
        cambio = true;
        lista.por_agregar.reset();
        lista.problema.clear();
        poner(lista.enlace, "");
      }
    }
    ImGui::SetCursorScreenPos(ImVec2(x + ancho_de_agregar + px(8), y));
    if (boton("##cancelar_directorio", rotulo_cancelar, Estilo::contorneado,
              ImVec2(ancho_boton(rotulo_cancelar, Estilo::contorneado), px(medida::alto_principal)))) {
      lista.por_agregar.reset();
    }
    y += px(medida::alto_principal);
  }
  return y + px(6);
}

}
