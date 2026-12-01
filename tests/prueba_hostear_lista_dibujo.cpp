#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <tuple>

#include <doctest/doctest.h>
#include <imgui.h>
#include <imgui_impl_null.h>
#include <imgui_internal.h>

#include "caminos_de_prueba.h"
#include "client/ui/hostear.h"
#include "common/protocol/lista_del_servidor.h"
#include "common/textos.h"

namespace ui = ventrik::ui;
namespace protocolo = ventrik::protocolo;
using ventrik::Clave;

namespace {
class SinPantalla {
 public:
  explicit SinPantalla(float escala = 1.0f, ImVec2 tamano = ImVec2(1280, 900)) : tamano_(tamano) {
    REQUIRE(ui::preparar_interfaz(escala));
    REQUIRE(ImGui_ImplNull_Init());
  }
  ~SinPantalla() {
    ImGui_ImplNull_Shutdown();
    ImGui::DestroyContext();
  }
  SinPantalla(const SinPantalla&) = delete;
  SinPantalla& operator=(const SinPantalla&) = delete;

  void cuadro(const std::function<void()>& dibujar, ImVec2 mouse = ImVec2(5, 5), bool clic = false) {
    ImGui_ImplNull_NewFrame();
    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = tamano_;
    io.AddMousePosEvent(mouse.x, mouse.y);
    io.AddMouseButtonEvent(0, clic);
    ImGui::NewFrame();
    CHECK(ImGui::GetCurrentContext()->DebugDrawIdConflictsId == 0);
    ui::pantalla_completa(dibujar);
    ImGui::Render();
    CHECK(ImGui::GetCurrentContext()->ErrorCountCurrentFrame == 0);
  }

 private:
  ImVec2 tamano_;
};

protocolo::RelayConocido directorio_de_prueba(std::uint8_t marca) {
  protocolo::RelayConocido directorio;
  directorio.nombre = "d" + std::to_string(marca) + ".ventrik.example";
  directorio.camino = caminos_de_prueba::camino_nombre(directorio.nombre, 7702);
  directorio.huella = caminos_de_prueba::huella_de(marca);
  return directorio;
}

protocolo::ConfigDeLista config_llena() {
  protocolo::ConfigDeLista config;
  config.aparecer = true;
  config.oficial = false;
  config.directorios.push_back(directorio_de_prueba(7));
  config.descripcion = "Gente tranquila para jugar de noche";
  config.categoria = protocolo::Categoria::musica;
  config.etiquetas = {"rock", "indie", "noche"};
  config.pais = "AR";
  config.ciudad = "Rosario";
  config.reglas = "Sin insultos y sin spoilers";
  return config;
}
}

TEST_CASE("PaisesSalenDelTexto") {
  for (const auto& [codigo, primero, segundo, cantidad] :
       {std::make_tuple("es", "DE", "Alemania", 32), std::make_tuple("en", "AR", "Argentina", 32)}) {
    SinPantalla sin_pantalla;
    const auto idioma = ventrik::elegir_idioma(codigo);
    ui::ListaDelPaso lista;
    ui::poner_lista(lista, config_llena());
    bool cambio = false;
    float y = 0;
    sin_pantalla.cuadro([&] { y = ui::dibujar_lista_publica(idioma, lista, cambio, 40, 40, 800); });
    CHECK(y > 40);
    CHECK_FALSE(cambio);
    REQUIRE(lista.paises.size() == static_cast<std::size_t>(cantidad));
    REQUIRE(lista.codigos.size() == lista.paises.size());
    CHECK(lista.codigos[0].empty());
    CHECK(lista.paises[0] == std::string(ventrik::texto(idioma, Clave::hostear_publica_sin_pais)));
    CHECK(lista.codigos[1] == primero);
    CHECK(lista.paises[1] == segundo);
    for (std::size_t i = 1; i < lista.codigos.size(); ++i) {
      CHECK(lista.codigos[i].size() == 2);
      CHECK(lista.paises[i].size() > 2);
      CHECK(lista.paises[i].find('|') == std::string::npos);
    }
    CHECK(std::find(lista.codigos.begin(), lista.codigos.end(), "AR") != lista.codigos.end());
    const auto antes = lista.paises;
    sin_pantalla.cuadro([&] { y = ui::dibujar_lista_publica(idioma, lista, cambio, 40, 40, 800); });
    CHECK(lista.paises == antes);
    CHECK_FALSE(cambio);
  }
}

TEST_CASE("PaisGuardadoQueNoEstaEnLaListaSeDibuja") {
  SinPantalla sin_pantalla;
  const auto idioma = ventrik::elegir_idioma("es");
  auto config = config_llena();
  config.pais = "ZZ";
  ui::ListaDelPaso lista;
  ui::poner_lista(lista, config);
  bool cambio = false;
  sin_pantalla.cuadro([&] { ui::dibujar_lista_publica(idioma, lista, cambio, 40, 40, 800); });
  CHECK(lista.config.pais == "ZZ");
  CHECK_FALSE(cambio);
}
