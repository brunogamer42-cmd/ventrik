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
#include "client/ui/piezas.h"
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

  std::vector<float> cuadro(const std::function<void()>& dibujar, ImVec2 mouse, bool clic) {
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
    std::vector<float> vertices;
    const ImDrawData* datos = ImGui::GetDrawData();
    for (int i = 0; i < datos->CmdListsCount; ++i) {
      for (const ImDrawVert& vertice : datos->CmdLists[i]->VtxBuffer) {
        vertices.push_back(vertice.pos.x);
        vertices.push_back(vertice.pos.y);
        vertices.push_back(static_cast<float>(vertice.col));
      }
    }
    return vertices;
  }

 private:
  ImVec2 tamano_;
};

enum class Lista { vacia, marcada, llena };

protocolo::RelayConocido directorio_de_prueba(std::uint8_t marca) {
  protocolo::RelayConocido directorio;
  directorio.nombre = "d" + std::to_string(marca) + ".ventrik.example";
  directorio.camino = caminos_de_prueba::camino_nombre(directorio.nombre, 7702);
  directorio.huella = caminos_de_prueba::huella_de(marca);
  return directorio;
}

protocolo::ConfigDeLista config_de_lista(Lista cual) {
  protocolo::ConfigDeLista config;
  config.categoria = protocolo::Categoria::charla;
  if (cual == Lista::vacia) {
    return config;
  }
  config.aparecer = true;
  if (cual == Lista::llena) {
    config.directorios = {directorio_de_prueba(20), directorio_de_prueba(21), directorio_de_prueba(22)};
    config.descripcion = "Gente tranquila para jugar de noche";
    config.categoria = protocolo::Categoria::musica;
    config.etiquetas = {"rock", "indie", "noche"};
    config.pais = "AR";
    config.ciudad = "Rosario";
    config.reglas = "Sin insultos y sin spoilers";
  }
  return config;
}

ui::PantallaHostear pantalla_de(bool configurando, bool con_relay, Lista cual, bool fabrica = false) {
  const auto es = ventrik::elegir_idioma("es");
  auto pantalla = configurando ? ui::configuracion(es, "Sala de prueba", true) : ui::asistente(es);
  ui::poner(pantalla.nombre, fabrica ? std::string(ventrik::texto(es, Clave::servidor_nombre_de_fabrica)) : "Sala de prueba");
  ui::poner_red(pantalla.red, protocolo::ConfigDeRed{});
  if (con_relay) {
    pantalla.red.config.usar_relay = true;
    pantalla.red.config.relays.push_back(caminos_de_prueba::relay_de_prueba());
  }
  ui::poner_lista(pantalla.lista, config_de_lista(cual));
  pantalla.paso = ui::Paso::revisar;
  return pantalla;
}

std::vector<float> quieta(SinPantalla& sin_pantalla, ui::PantallaHostear& pantalla, ui::PedidoHostear& pedido) {
  const auto dibujar = [&] { pedido = ui::dibujar_hostear(pantalla); };
  sin_pantalla.cuadro(dibujar, ImVec2(5, 5), false);
  const auto primero = sin_pantalla.cuadro(dibujar, ImVec2(5, 5), false);
  CHECK(sin_pantalla.cuadro(dibujar, ImVec2(5, 5), false) == primero);
  return primero;
}

std::optional<ui::PedidoHostear> barrer_hostear(SinPantalla& sin_pantalla, ui::PantallaHostear& pantalla, float x,
                                                float& y, const std::function<bool(const ui::PedidoHostear&)>& busca) {
  for (; y < 2150; y += 5) {
    for (const bool clic : {false, true, false}) {
      ui::PedidoHostear pedido;
      sin_pantalla.cuadro([&] { pedido = ui::dibujar_hostear(pantalla); }, ImVec2(x, y), clic);
      if (busca(pedido)) {
        y += 22;
        return pedido;
      }
    }
  }
  return std::nullopt;
}
}

TEST_CASE("HostearConListaPublicaSeDibuja") {
  for (const auto& [escala, tamano] : {std::make_pair(1.0f, ImVec2(1100, 640)), std::make_pair(1.0f, ImVec2(1376, 768)),
                                       std::make_pair(1.5f, ImVec2(1650, 960)), std::make_pair(2.0f, ImVec2(2560, 1440))}) {
    for (const bool configurando : {false, true}) {
      for (const bool con_relay : {false, true}) {
        SinPantalla sin_pantalla(escala, tamano);
        for (const Lista cual : {Lista::vacia, Lista::marcada, Lista::llena}) {
          auto pantalla = pantalla_de(configurando, con_relay, cual);
          ui::PedidoHostear pedido;
          quieta(sin_pantalla, pantalla, pedido);
          CHECK_FALSE(pedido.lista.has_value());
          CHECK_FALSE(pedido.probar);
        }
      }
    }
  }
}

TEST_CASE("ListaPublicaMarcadaCambiaElDibujo") {
  for (const bool configurando : {false, true}) {
    for (const bool con_relay : {false, true}) {
      SinPantalla sin_pantalla(1.0f, ImVec2(1376, 3200));
      auto vacia = pantalla_de(configurando, con_relay, Lista::vacia);
      auto marcada = pantalla_de(configurando, con_relay, Lista::marcada);
      auto llena = pantalla_de(configurando, con_relay, Lista::llena);
      ui::PedidoHostear pedido;
      const auto cuadro_vacio = quieta(sin_pantalla, vacia, pedido);
      const auto cuadro_marcado = quieta(sin_pantalla, marcada, pedido);
      const auto cuadro_lleno = quieta(sin_pantalla, llena, pedido);
      CHECK(cuadro_vacio != cuadro_marcado);
      CHECK(cuadro_marcado != cuadro_lleno);
    }
  }
}

TEST_CASE("CasillaDeListaPublicaPideSoloLaListaConRelay") {
  SinPantalla sin_pantalla(1.0f, ImVec2(1376, 2200));
  auto pantalla = pantalla_de(false, true, Lista::vacia);
  REQUIRE(protocolo::relay_en_uso(pantalla.red.config));
  const auto antes = pantalla.red.config;
  ui::PedidoHostear libre;
  quieta(sin_pantalla, pantalla, libre);

  float y = 300;
  const auto prendida = barrer_hostear(sin_pantalla, pantalla, 340, y, [](const ui::PedidoHostear& p) { return p.lista.has_value(); });
  REQUIRE(prendida);
  CHECK(prendida->lista->aparecer);
  CHECK(pantalla.lista.config.aparecer);
  CHECK_FALSE(prendida->red.has_value());
  CHECK_FALSE(prendida->probar);
  CHECK_FALSE(prendida->pedir_ip);
  CHECK_FALSE(prendida->crear.has_value());
  CHECK(pantalla.red.config.usar_relay);
  CHECK(pantalla.red.config.upnp == antes.upnp);
  CHECK(pantalla.red.config.relays.size() == antes.relays.size());

  y = 300;
  const auto apagada = barrer_hostear(sin_pantalla, pantalla, 340, y, [](const ui::PedidoHostear& p) { return p.lista.has_value(); });
  REQUIRE(apagada);
  CHECK_FALSE(apagada->lista->aparecer);
  CHECK_FALSE(pantalla.lista.config.aparecer);
  CHECK_FALSE(apagada->red.has_value());
  CHECK_FALSE(apagada->probar);
}

TEST_CASE("ConfiguracionConEstadosSeDibuja") {
  SinPantalla sin_pantalla(1.0f, ImVec2(1376, 3200));
  auto sin_estados = pantalla_de(true, false, Lista::llena);
  auto con_estados = pantalla_de(true, false, Lista::llena);
  const auto estado_de = [](std::uint8_t marca, protocolo::EstadoDeLista estado, std::optional<protocolo::MotivoDirectorio> motivo,
                            std::uint32_t segundos) {
    protocolo::EstadoEnDirectorio resultado;
    resultado.huella = caminos_de_prueba::huella_de(marca);
    resultado.estado = estado;
    resultado.motivo = motivo;
    resultado.segundos = segundos;
    return resultado;
  };
  con_estados.lista.estados = {estado_de(20, protocolo::EstadoDeLista::listado, std::nullopt, 0),
                               estado_de(21, protocolo::EstadoDeLista::negado, protocolo::MotivoDirectorio::no_responde_directo, 270),
                               estado_de(22, protocolo::EstadoDeLista::sin_respuesta, std::nullopt, 300)};
  ui::PedidoHostear pedido_sin;
  ui::PedidoHostear pedido_con;
  const auto vertices_sin = quieta(sin_pantalla, sin_estados, pedido_sin);
  const auto vertices_con = quieta(sin_pantalla, con_estados, pedido_con);
  CHECK(vertices_sin != vertices_con);
  CHECK_FALSE(pedido_con.lista.has_value());
  CHECK(con_estados.lista.estados.size() == 3);
  CHECK(con_estados.lista.config.directorios.size() == 3);
}

TEST_CASE("NombreDeFabricaApagaLaCasilla") {
  SinPantalla sin_pantalla(1.0f, ImVec2(1376, 2200));
  auto marcada = pantalla_de(false, false, Lista::marcada, true);
  auto vacia = pantalla_de(false, false, Lista::vacia, true);
  ui::PedidoHostear pedido;
  const auto con_marca = quieta(sin_pantalla, marcada, pedido);
  CHECK_FALSE(pedido.lista.has_value());
  const auto sin_marca = quieta(sin_pantalla, vacia, pedido);
  CHECK(con_marca == sin_marca);
  float y = 300;
  CHECK_FALSE(barrer_hostear(sin_pantalla, marcada, 340, y, [](const ui::PedidoHostear& p) { return p.lista.has_value(); }));
  CHECK(marcada.lista.config.aparecer);
  CHECK(marcada.lista.config.directorios.empty());
}

TEST_CASE("ConfirmacionDeDirectorioSeDibuja") {
  for (const bool configurando : {false, true}) {
    for (const bool con_relay : {false, true}) {
      SinPantalla sin_pantalla(1.0f, ImVec2(1376, 3200));
      auto sin_confirmar = pantalla_de(configurando, con_relay, Lista::llena);
      auto por_confirmar = pantalla_de(configurando, con_relay, Lista::llena);
      por_confirmar.lista.por_agregar = directorio_de_prueba(30);
      ui::PedidoHostear pedido_sin;
      ui::PedidoHostear pedido_con;
      const auto vertices_sin = quieta(sin_pantalla, sin_confirmar, pedido_sin);
      const auto vertices_con = quieta(sin_pantalla, por_confirmar, pedido_con);
      CHECK(vertices_sin != vertices_con);
      CHECK_FALSE(pedido_con.lista.has_value());
      CHECK_FALSE(pedido_con.red.has_value());
      CHECK_FALSE(pedido_con.probar);
      CHECK(por_confirmar.lista.por_agregar.has_value());
      CHECK(por_confirmar.lista.config.directorios.size() == 3);
    }
  }
}
