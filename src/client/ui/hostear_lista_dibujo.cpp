#include "client/ui/hostear.h"
#include "client/ui/piezas.h"
#include "client/ui/theme.h"
#include "common/textos.h"
#include <algorithm>
#include <string>
#include <string_view>
#include <vector>

namespace ventrik::ui {

float dibujar_lista_publica(Idioma idioma, ListaDelPaso& lista, bool& cambio, float x, float y, float ancho) {
  if (lista.paises.empty()) {
    std::string_view paises_texto = texto(idioma, Clave::hostear_publica_paises);
    lista.paises = {std::string(texto(idioma, Clave::hostear_publica_sin_pais))};
    lista.codigos = {""};
    std::size_t inicio = 0;
    while (inicio < paises_texto.size()) {
      std::size_t fin = paises_texto.find('|', inicio);
      if (fin == std::string_view::npos) fin = paises_texto.size();
      std::string_view entrada = paises_texto.substr(inicio, fin - inicio);
      if (entrada.size() >= 4 && entrada[2] == ' ') {
        lista.codigos.push_back(std::string(entrada.substr(0, 2)));
        lista.paises.push_back(std::string(entrada.substr(3)));
      }
      inicio = fin + 1;
    }
  }

  auto al_terminar_edicion = [&](bool editado) {
    if (!editado) return;
    auto candidato = candidato_de_lista(lista);
    if (candidato) {
      lista.config = *candidato;
      cambio = true;
      if (lista.problema == std::string(texto(idioma, Clave::hostear_publica_invalida))) lista.problema.clear();
    } else {
      lista.problema = std::string(texto(idioma, Clave::hostear_publica_invalida));
    }
  };

  ImGui::SetCursorScreenPos(ImVec2(x, y));
  escribir(ImVec2(x, y), texto(idioma, Clave::hostear_publica_titulo), color::texto, Letra::fuerte);
  y += px(30);

  ImGui::SetCursorScreenPos(ImVec2(x, y));
  bool edito_descripcion = campo("##lista_descripcion", std::string_view{},
                                 gsl::span<char>(lista.descripcion), ImVec2(ancho, px(38)), Icono::ninguno,
                                 ImGuiInputTextFlags_EnterReturnsTrue, color::pozo);
  al_terminar_edicion(edito_descripcion || ImGui::IsItemDeactivatedAfterEdit());
  y += px(46);

  escribir(ImVec2(x, y), texto(idioma, Clave::hostear_publica_categoria), color::apagado, Letra::normal,
           medida::letra_chica);
  y += px(20);

  std::optional<int> nueva_categoria = desplegable("##lista_categoria", ImVec2(x, y), ancho, idioma,
                                                   {Clave::hostear_publica_categoria_shooters,
                                                    Clave::hostear_publica_categoria_mmo,
                                                    Clave::hostear_publica_categoria_estrategia,
                                                    Clave::hostear_publica_categoria_survival,
                                                    Clave::hostear_publica_categoria_charla,
                                                    Clave::hostear_publica_categoria_musica},
                                                   static_cast<int>(lista.config.categoria) - 1);
  if (nueva_categoria) {
    lista.config.categoria = static_cast<protocolo::Categoria>(*nueva_categoria + 1);
    cambio = true;
  }
  y += px(30);

  float ancho_etiqueta = (ancho - 2 * px(8)) / 3.0f;
  for (std::size_t i = 0; i < 3; ++i) {
    std::string id = "##lista_etiqueta_" + std::to_string(i);
    ImGui::SetCursorScreenPos(ImVec2(x + static_cast<float>(i) * (ancho_etiqueta + px(8)), y));
    bool edito_etiqueta = campo(id.c_str(), texto(idioma, Clave::hostear_publica_etiqueta_pista),
                                gsl::span<char>(lista.etiquetas[i]), ImVec2(ancho_etiqueta, px(30)), Icono::ninguno,
                                ImGuiInputTextFlags_EnterReturnsTrue);
    al_terminar_edicion(edito_etiqueta || ImGui::IsItemDeactivatedAfterEdit());
  }
  y += px(38);

  float ancho_mitad = (ancho - px(8)) / 2.0f;
  int indice_pais = -1;
  auto it = std::find(lista.codigos.begin(), lista.codigos.end(), lista.config.pais);
  if (it != lista.codigos.end()) {
    indice_pais = static_cast<int>(it - lista.codigos.begin());
  }
  std::string_view vista_pais;
  if (indice_pais == -1 && !lista.config.pais.empty()) {
    vista_pais = lista.config.pais;
  }
  std::optional<int> nuevo_pais = desplegable("##lista_pais", ImVec2(x, y), ancho_mitad, lista.paises, indice_pais,
                                              vista_pais);
  if (nuevo_pais) {
    lista.config.pais = lista.codigos[*nuevo_pais];
    cambio = true;
  }

  ImGui::SetCursorScreenPos(ImVec2(x + ancho_mitad + px(8), y));
  bool edito_ciudad = campo("##lista_ciudad", texto(idioma, Clave::hostear_publica_ciudad_pista),
                            gsl::span<char>(lista.ciudad), ImVec2(ancho_mitad, px(30)), Icono::ninguno,
                            ImGuiInputTextFlags_EnterReturnsTrue);
  al_terminar_edicion(edito_ciudad || ImGui::IsItemDeactivatedAfterEdit());
  y += px(38);

  ImGui::SetCursorScreenPos(ImVec2(x, y));
  bool edito_reglas = campo("##lista_reglas", texto(idioma, Clave::hostear_publica_reglas_pista),
                            gsl::span<char>(lista.reglas), ImVec2(ancho, px(30)), Icono::ninguno,
                            ImGuiInputTextFlags_EnterReturnsTrue);
  al_terminar_edicion(edito_reglas || ImGui::IsItemDeactivatedAfterEdit());
  y += px(38);

  if (lista.problema == std::string(texto(idioma, Clave::hostear_publica_invalida))) {
    float alto = alto_envuelto(lista.problema, ancho, medida::letra_chica);
    escribir_envuelto(ImVec2(x, y), lista.problema, color::rojo, ancho, medida::letra_chica);
    y += alto + px(6);
  }

  if (!lista.error.empty()) {
    float alto = alto_envuelto(lista.error, ancho, medida::letra_chica);
    escribir_envuelto(ImVec2(x, y), lista.error, color::rojo, ancho, medida::letra_chica);
    y += alto + px(6);
  }

  return y + px(6);
}

}
