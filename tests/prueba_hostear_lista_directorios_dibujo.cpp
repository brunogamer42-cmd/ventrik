#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <doctest/doctest.h>
#include <imgui.h>
#include <imgui_impl_null.h>
#include <imgui_internal.h>

#include "caminos_de_prueba.h"
#include "client/ui/hostear.h"
#include "common/protocol/caminos.h"
#include "common/protocol/directorio_config.h"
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

  void cuadro(const std::function<void()>& dibujar, ImVec2 mouse, bool clic) {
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

  bool barrer(const std::function<void()>& dibujar, const std::function<bool()>& listo, float desde_y = 40,
              bool desde_la_derecha = false) {
    for (float y = desde_y; y < 760; y += 8) {
      for (int paso = 0; paso < 34; ++paso) {
        const float x = desde_la_derecha ? 835.0f - static_cast<float>(paso) * 24.0f : 45.0f + static_cast<float>(paso) * 24.0f;
        for (const bool clic : {false, true, false}) {
          cuadro(dibujar, ImVec2(x, y), clic);
          if (listo()) {
            return true;
          }
        }
      }
    }
    return false;
  }

 private:
  ImVec2 tamano_;
};

protocolo::EnlaceDeDirectorio enlace_de_directorio(std::uint8_t marca) {
  protocolo::EnlaceDeDirectorio enlace;
  enlace.camino = caminos_de_prueba::camino_nombre("directorio.ventrik.example", 7702);
  enlace.huella = caminos_de_prueba::huella_de(marca);
  return enlace;
}

protocolo::RelayConocido directorio_de_prueba(std::uint8_t marca) {
  protocolo::RelayConocido directorio;
  directorio.nombre = "d" + std::to_string(marca) + ".ventrik.example";
  directorio.camino = caminos_de_prueba::camino_nombre(directorio.nombre, 7702);
  directorio.huella = caminos_de_prueba::huella_de(marca);
  return directorio;
}

ui::ListaDelPaso lista_de_prueba() {
  protocolo::ConfigDeLista config;
  config.aparecer = true;
  config.categoria = protocolo::Categoria::charla;
  ui::ListaDelPaso lista;
  ui::poner_lista(lista, config);
  return lista;
}
}

TEST_CASE("AgregarDirectorioPideConfirmarConAviso") {
  for (const char* codigo : {"es", "en"}) {
    const std::string aviso(ventrik::texto(ventrik::elegir_idioma(codigo), Clave::hostear_publica_aviso_ip));
    CHECK(aviso.find("IP") != std::string::npos);
  }
  SinPantalla sin_pantalla;
  const auto idioma = ventrik::elegir_idioma("es");
  auto lista = lista_de_prueba();
  ui::poner(lista.enlace, protocolo::armar_enlace(enlace_de_directorio(5)));
  bool cambio = false;
  const auto dibujar = [&] { ui::dibujar_directorios_de_lista(idioma, lista, false, false, cambio, 40, 40, 800); };

  REQUIRE(sin_pantalla.barrer(dibujar, [&] { return lista.por_agregar.has_value(); }));
  CHECK(lista.config.directorios.empty());
  if (!protocolo::directorio_oficial()) {
    CHECK_FALSE(cambio);
  }
  CHECK(lista.problema.empty());
  CHECK(lista.por_agregar->huella == caminos_de_prueba::huella_de(5));
  for (int i = 0; i < 6; ++i) {
    sin_pantalla.cuadro(dibujar, ImVec2(5, 5), false);
  }
  CHECK(lista.config.directorios.empty());
  if (!protocolo::directorio_oficial()) {
    CHECK_FALSE(cambio);
  }
  CHECK(lista.por_agregar.has_value());

  REQUIRE(sin_pantalla.barrer(dibujar, [&] { return !lista.por_agregar.has_value(); }));
  REQUIRE(lista.config.directorios.size() == 1);
  CHECK(cambio);
  CHECK(lista.config.directorios[0].huella == caminos_de_prueba::huella_de(5));
  CHECK(lista.config.directorios[0].nombre == "directorio.ventrik.example");
  CHECK(lista.enlace[0] == '\0');
  CHECK(lista.problema.empty());
  if (!protocolo::directorio_oficial()) {
    CHECK(lista.config.oficial);
  }
}

TEST_CASE("CancelarNoAgregaNada") {
  SinPantalla sin_pantalla;
  const auto idioma = ventrik::elegir_idioma("es");
  auto lista = lista_de_prueba();
  ui::poner(lista.enlace, protocolo::armar_enlace(enlace_de_directorio(5)));
  lista.por_agregar = directorio_de_prueba(5);
  bool cambio = false;
  const auto dibujar = [&] { ui::dibujar_directorios_de_lista(idioma, lista, false, false, cambio, 40, 40, 800); };
  REQUIRE(sin_pantalla.barrer(dibujar, [&] { return !lista.por_agregar.has_value(); }, 40, true));
  CHECK(lista.config.directorios.empty());
  if (!protocolo::directorio_oficial()) {
    CHECK_FALSE(cambio);
  }
}

TEST_CASE("EnlaceRotoDejaUnAvisoSinAgregar") {
  SinPantalla sin_pantalla;
  const auto idioma = ventrik::elegir_idioma("es");
  auto lista = lista_de_prueba();
  ui::poner(lista.enlace, "esto no es un enlace");
  bool cambio = false;
  const auto dibujar = [&] { ui::dibujar_directorios_de_lista(idioma, lista, false, false, cambio, 40, 40, 800); };
  REQUIRE(sin_pantalla.barrer(dibujar, [&] { return !lista.problema.empty(); }));
  CHECK(lista.problema == std::string(ventrik::texto(idioma, Clave::hostear_publica_enlace_roto)));
  CHECK_FALSE(lista.por_agregar.has_value());
  CHECK(lista.config.directorios.empty());
  if (!protocolo::directorio_oficial()) {
    CHECK_FALSE(cambio);
  }
}

TEST_CASE("RepetidoPorPantallaNoPideConfirmar") {
  SinPantalla sin_pantalla;
  const auto idioma = ventrik::elegir_idioma("es");
  auto lista = lista_de_prueba();
  lista.config.directorios.push_back(directorio_de_prueba(5));
  ui::poner(lista.enlace, protocolo::armar_enlace(enlace_de_directorio(5)));
  bool cambio = false;
  const auto dibujar = [&] { ui::dibujar_directorios_de_lista(idioma, lista, false, false, cambio, 40, 40, 800); };
  REQUIRE(sin_pantalla.barrer(dibujar, [&] { return !lista.problema.empty(); }, 172));
  CHECK(lista.problema == std::string(ventrik::texto(idioma, Clave::hostear_publica_repetido)));
  CHECK_FALSE(lista.por_agregar.has_value());
  CHECK(lista.config.directorios.size() == 1);
  CHECK_FALSE(cambio);
}

TEST_CASE("OficialNoSeBorra") {
  SinPantalla sin_pantalla;
  const auto idioma = ventrik::elegir_idioma("es");
  auto lista = lista_de_prueba();
  lista.config.oficial = true;
  bool cambio = false;
  const auto dibujar = [&] { ui::dibujar_directorios_de_lista(idioma, lista, true, true, cambio, 40, 40, 800); };
  CHECK_FALSE(sin_pantalla.barrer(dibujar, [] { return false; }, 40));
  CHECK(lista.config.directorios.empty());
  if (!protocolo::directorio_oficial()) {
    CHECK(lista.config.oficial);
    CHECK_FALSE(cambio);
  }
}
