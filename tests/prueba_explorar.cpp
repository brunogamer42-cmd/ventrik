#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <set>
#include <type_traits>
#include <utility>
#include <vector>

struct IUnknown;
#include <d3d9.h>

#include <doctest/doctest.h>
#include <imgui.h>
#include <imgui_impl_null.h>
#include <imgui_internal.h>

#include "client/guardados.h"
#include "client/ui/explorar.h"
#include "client/ui/inicio.h"
#include "client/ui/piezas.h"

namespace ui = ventrik::ui;

namespace {
class SinVentana {
 public:
  SinVentana(float escala, ImVec2 tamano) : tamano_(tamano) {
    REQUIRE(ui::preparar_interfaz(escala));
    REQUIRE(ImGui_ImplNull_Init());
  }
  ~SinVentana() {
    ImGui_ImplNull_Shutdown();
    ImGui::DestroyContext();
  }
  SinVentana(const SinVentana&) = delete;
  SinVentana& operator=(const SinVentana&) = delete;

  void cuadro(const std::function<void()>& dibujar, ImVec2 mouse, bool clic, ImGuiKey tecla = ImGuiKey_None) {
    ImGui_ImplNull_NewFrame();
    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = tamano_;
    io.AddMousePosEvent(mouse.x, mouse.y);
    io.AddMouseButtonEvent(0, clic);
    if (soltar_ != ImGuiKey_None) {
      io.AddKeyEvent(std::exchange(soltar_, ImGuiKey_None), false);
    }
    if (tecla != ImGuiKey_None) {
      io.AddKeyEvent(tecla, true);
      soltar_ = tecla;
    }
    ImGui::NewFrame();
    CHECK(ImGui::GetCurrentContext()->DebugDrawIdConflictsId == 0);
    ui::pantalla_completa(dibujar);
    ImGui::Render();
    CHECK(ImGui::GetCurrentContext()->ErrorCountCurrentFrame == 0);
  }

 private:
  ImVec2 tamano_;
  ImGuiKey soltar_ = ImGuiKey_None;
};

ui::PedidoExplorar explorar(SinVentana& sin_ventana, ui::PantallaExplorar& pantalla, ImVec2 mouse, bool clic = false,
                            ImGuiKey tecla = ImGuiKey_None) {
  ui::PedidoExplorar pedido;
  sin_ventana.cuadro([&] { pedido = ui::dibujar_explorar(pantalla); }, mouse, clic, tecla);
  return pedido;
}

bool tocar(SinVentana& sin_ventana, ui::PantallaExplorar& pantalla, ImVec2 donde) {
  bool volver = false;
  for (const bool clic : {false, true, false}) {
    volver = explorar(sin_ventana, pantalla, donde, clic).volver || volver;
  }
  return volver;
}
}

TEST_CASE("Explorar se dibuja sin errores a cualquier tamano y escala, y sin clic no pide nada") {
  for (const auto& [escala, tamano] : {std::make_pair(1.0f, ImVec2(1100, 640)), std::make_pair(1.0f, ImVec2(1376, 768)),
                                       std::make_pair(1.25f, ImVec2(1375, 800)), std::make_pair(1.5f, ImVec2(1650, 960))}) {
    for (const char* codigo : {"es", "en"}) {
      SinVentana sin_ventana(escala, tamano);
      ui::PantallaExplorar pantalla{ventrik::elegir_idioma(codigo)};
      for (float y = 5; y < tamano.y; y += 37) {
        for (float x = 5; x < tamano.x; x += 53) {
          CHECK_FALSE(explorar(sin_ventana, pantalla, ImVec2(x, y)).volver);
        }
      }
    }
  }
}

TEST_CASE("En Explorar, Volver y Escape piden volver, y la pestana Red local no pide nada") {
  SinVentana sin_ventana(1.0f, ImVec2(1376, 768));
  ui::PantallaExplorar pantalla{ventrik::elegir_idioma("es")};
  explorar(sin_ventana, pantalla, ImVec2(5, 5));
  CHECK(tocar(sin_ventana, pantalla, ImVec2(40, 27)));
  CHECK_FALSE(tocar(sin_ventana, pantalla, ImVec2(60, 93)));
  CHECK_FALSE(tocar(sin_ventana, pantalla, ImVec2(700, 400)));
  CHECK(explorar(sin_ventana, pantalla, ImVec2(700, 400), false, ImGuiKey_Escape).volver);
  CHECK_FALSE(explorar(sin_ventana, pantalla, ImVec2(700, 400)).volver);
}

TEST_CASE("banco de explorar" * doctest::skip()) {
  constexpr int kCuadros = 1000;
  SinVentana sin_ventana(1.0f, ImVec2(1376, 768));
  ui::PantallaExplorar pantalla{ventrik::elegir_idioma("es")};
  for (int i = 0; i < 30; ++i) {
    explorar(sin_ventana, pantalla, ImVec2(900, 400));
  }
  const auto desde = std::chrono::steady_clock::now();
  for (int i = 0; i < kCuadros; ++i) {
    explorar(sin_ventana, pantalla, ImVec2(900, 400));
  }
  MESSAGE("explorar vacia: "
          << std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - desde).count() / kCuadros
          << " us por cuadro, " << ImGui::GetDrawData()->TotalVtxCount << " vertices");
}

TEST_CASE("En Inicio, Explorar y Buscar en mi red piden abrir Explorar, y Hostear queda aparte") {
  SinVentana sin_ventana(1.0f, ImVec2(1280, 900));
  ui::PantallaInicio pantalla;
  pantalla.idioma = ventrik::elegir_idioma("es");
  const ventrik::cliente::Guardados guardados{};
  std::vector<float> explorar_en;
  std::vector<float> hostear_en;
  for (float x = 300; x < 1280; x += 6) {
    ui::Accion elegida = ui::Accion::ninguna;
    for (const bool clic : {false, true, false}) {
      ui::Pedido pedido;
      sin_ventana.cuadro([&] { pedido = ui::dibujar_inicio(pantalla, guardados); }, ImVec2(x, 129), clic);
      if (pedido.accion != ui::Accion::ninguna) {
        elegida = pedido.accion;
      }
    }
    CAPTURE(x);
    CHECK((elegida == ui::Accion::ninguna || elegida == ui::Accion::explorar || elegida == ui::Accion::hostear));
    if (elegida == ui::Accion::explorar) {
      explorar_en.push_back(x);
    } else if (elegida == ui::Accion::hostear) {
      hostear_en.push_back(x);
    }
  }
  REQUIRE_FALSE(explorar_en.empty());
  REQUIRE_FALSE(hostear_en.empty());
  CHECK(explorar_en.back() < hostear_en.front());
  int botones_de_explorar = 1;
  for (std::size_t i = 1; i < explorar_en.size(); ++i) {
    botones_de_explorar += explorar_en[i] - explorar_en[i - 1] > 7 ? 1 : 0;
  }
  CHECK(botones_de_explorar == 2);
}

TEST_CASE("Explorar: la cabecera") {
  static_assert(std::is_same_v<decltype(ui::PantallaExplorar::buscando), bool>);
  static_assert(std::is_same_v<decltype(ui::PantallaExplorar::encontrados), std::vector<ventrik::cliente::Encontrado>>);
  static_assert(std::is_same_v<decltype(ui::PedidoExplorar::buscar), bool>);
  static_assert(std::is_same_v<decltype(ui::PedidoExplorar::buscar_por_puerto), bool>);
  static_assert(std::is_same_v<decltype(ui::PedidoExplorar::conectar), std::optional<std::size_t>>);
  static_assert(std::is_same_v<decltype(ui::PantallaExplorar::por_confirmar), std::optional<ventrik::cliente::Encontrado>>);
  static_assert(std::is_same_v<decltype(ui::PedidoExplorar::confiar), std::optional<ventrik::cliente::Encontrado>>);
  const ui::PantallaExplorar pantalla{ventrik::elegir_idioma("en")};
  CHECK_FALSE(pantalla.buscando);
  CHECK(pantalla.encontrados.empty());
  CHECK_FALSE(pantalla.por_confirmar);
  const ui::PedidoExplorar pedido;
  CHECK_FALSE(pedido.confiar);
  CHECK_FALSE((pedido.volver || pedido.buscar || pedido.buscar_por_puerto || pedido.conectar.has_value()));
}

namespace {
ventrik::cliente::Encontrado servidor_de_prueba(const char* nombre, std::uint32_t ip, bool falso) {
  ventrik::cliente::Encontrado uno;
  uno.direccion = ventrik::red::Direccion{ip, 7700};
  uno.huella = ventrik::cifrado::Huella::Bytes{};
  uno.huella->fill(static_cast<std::uint8_t>(ip));
  uno.nombre = nombre;
  uno.personas = 7;
  uno.tope = 32;
  uno.con_contrasena = falso;
  uno.ping_ms = 18;
  uno.parece_falso = falso;
  uno.nombre_repetido = ip % 3 == 0;
  return uno;
}

ui::PantallaExplorar con_servidores(const char* codigo, bool buscando, std::uint32_t otros = 40) {
  ui::PantallaExplorar pantalla{ventrik::elegir_idioma(codigo)};
  pantalla.buscando = buscando;
  pantalla.encontrados = {servidor_de_prueba("Escuadron Nocturno", 0xC0A8010A, false),
                          servidor_de_prueba("Radio Pampa con un nombre largo que no entra en la fila", 0xC0A8010B, true)};
  ventrik::cliente::Encontrado por_puerto;
  por_puerto.direccion = ventrik::red::Direccion{0xC0A8010C, 7705};
  por_puerto.ping_ms = 3;
  pantalla.encontrados.push_back(por_puerto);
  for (std::uint32_t i = 0; i < otros; ++i) {
    pantalla.encontrados.push_back(servidor_de_prueba("Otro", 0xC0A80120 + i, false));
  }
  return pantalla;
}

struct Barrido {
  int buscar = 0;
  int por_puerto = 0;
  int volver = 0;
  std::set<std::size_t> conectar;
};

Barrido barrer(SinVentana& sin_ventana, ui::PantallaExplorar& pantalla, ImVec2 tamano, bool con_clic) {
  Barrido barrido;
  const float paso_x = con_clic ? 29.0f : 53.0f;
  const float paso_y = con_clic ? 13.0f : 37.0f;
  for (float y = 5; y < tamano.y; y += paso_y) {
    for (float x = 5; x < tamano.x; x += paso_x) {
      for (const bool clic : {false, true, false}) {
        if (clic && !con_clic) {
          continue;
        }
        const ui::PedidoExplorar pedido = explorar(sin_ventana, pantalla, ImVec2(x, y), clic);
        barrido.buscar += pedido.buscar ? 1 : 0;
        barrido.por_puerto += pedido.buscar_por_puerto ? 1 : 0;
        barrido.volver += pedido.volver ? 1 : 0;
        if (pedido.conectar) {
          CHECK_FALSE((pedido.buscar || pedido.buscar_por_puerto || pedido.volver));
          barrido.conectar.insert(*pedido.conectar);
        }
      }
    }
  }
  return barrido;
}
}

TEST_CASE("Explorar con servidores encontrados se dibuja sin errores y sin clic no pide nada") {
  for (const auto& [escala, tamano] : {std::make_pair(1.0f, ImVec2(1100, 640)), std::make_pair(1.25f, ImVec2(1375, 800)),
                                       std::make_pair(1.5f, ImVec2(1650, 960))}) {
    for (const char* codigo : {"es", "en"}) {
      for (const bool buscando : {false, true}) {
        SinVentana sin_ventana(escala, tamano);
        ui::PantallaExplorar pantalla = con_servidores(codigo, buscando);
        const Barrido barrido = barrer(sin_ventana, pantalla, tamano, false);
        CHECK(barrido.buscar == 0);
        CHECK(barrido.por_puerto == 0);
        CHECK(barrido.volver == 0);
        CHECK(barrido.conectar.empty());
      }
    }
  }
}

TEST_CASE("Explorar pide buscar de nuevo, buscar por puerto y conectar, pero no a un servidor que parece falso") {
  const ImVec2 tamano(1376, 768);
  SinVentana sin_ventana(1.0f, tamano);
  ui::PantallaExplorar pantalla = con_servidores("es", false, 1);
  const Barrido barrido = barrer(sin_ventana, pantalla, tamano, true);
  CHECK(barrido.buscar > 0);
  CHECK(barrido.por_puerto > 0);
  CHECK(barrido.volver > 0);
  CHECK(barrido.conectar.count(0) == 1);
  CHECK(barrido.conectar.count(1) == 0);
  CHECK(barrido.conectar.count(2) == 1);
  CHECK(barrido.conectar.count(3) == 1);
  for (const std::size_t cual : barrido.conectar) {
    CHECK(cual < pantalla.encontrados.size());
  }
}

TEST_CASE("Mientras busca Explorar no pide otra busqueda pero deja conectar") {
  const ImVec2 tamano(1376, 768);
  SinVentana sin_ventana(1.0f, tamano);
  ui::PantallaExplorar pantalla = con_servidores("en", true, 1);
  const Barrido barrido = barrer(sin_ventana, pantalla, tamano, true);
  CHECK(barrido.buscar == 0);
  CHECK(barrido.por_puerto == 0);
  CHECK(barrido.conectar.count(0) == 1);
  CHECK(barrido.conectar.count(1) == 0);
}

TEST_CASE("Explorar sin servidores no pide conectar") {
  const ImVec2 tamano(1100, 640);
  SinVentana sin_ventana(1.0f, tamano);
  ui::PantallaExplorar pantalla{ventrik::elegir_idioma("es")};
  const Barrido barrido = barrer(sin_ventana, pantalla, tamano, true);
  CHECK(barrido.buscar > 0);
  CHECK(barrido.conectar.empty());
}

namespace {
template <typename Listo>
bool clic_hasta(SinVentana& sin_ventana, ui::PantallaExplorar& pantalla, ImVec2 tamano, bool desde_la_derecha,
                Listo listo) {
  for (float y = 100; y < tamano.y; y += 13) {
    for (float i = 5; i < tamano.x; i += 29) {
      const float x = desde_la_derecha ? tamano.x - i : i;
      for (const bool clic : {false, true, false}) {
        if (listo(explorar(sin_ventana, pantalla, ImVec2(x, y), clic))) {
          return true;
        }
      }
    }
  }
  return false;
}
}

TEST_CASE("Explorar pide confirmar una huella nueva antes de conectar, y Confiar o Cancelar responden") {
  const ImVec2 tamano(1376, 768);
  SinVentana sin_ventana(1.0f, tamano);
  ui::PantallaExplorar pantalla = con_servidores("es", false, 0);
  pantalla.encontrados[0].huella_nueva = true;
  bool conecto_a_la_nueva = false;
  REQUIRE(clic_hasta(sin_ventana, pantalla, tamano, true, [&](const ui::PedidoExplorar& pedido) {
    conecto_a_la_nueva = conecto_a_la_nueva || pedido.conectar == std::optional<std::size_t>(0);
    return pantalla.por_confirmar.has_value();
  }));
  CHECK_FALSE(conecto_a_la_nueva);
  REQUIRE(pantalla.por_confirmar);
  CHECK(pantalla.por_confirmar->huella == pantalla.encontrados[0].huella);
  CHECK_FALSE(explorar(sin_ventana, pantalla, ImVec2(700, 400), false, ImGuiKey_Escape).volver);
  CHECK_FALSE(pantalla.por_confirmar);

  pantalla.por_confirmar = pantalla.encontrados[0];
  std::optional<ventrik::cliente::Encontrado> confiado;
  REQUIRE(clic_hasta(sin_ventana, pantalla, tamano, false, [&](const ui::PedidoExplorar& pedido) {
    CHECK_FALSE(pedido.conectar);
    if (pedido.confiar) {
      confiado = pedido.confiar;
    }
    return !pantalla.por_confirmar.has_value();
  }));
  REQUIRE(confiado);
  CHECK(confiado->huella == pantalla.encontrados[0].huella);
  CHECK(confiado->direccion == pantalla.encontrados[0].direccion);

  pantalla.por_confirmar = pantalla.encontrados[0];
  bool confio = false;
  REQUIRE(clic_hasta(sin_ventana, pantalla, tamano, true, [&](const ui::PedidoExplorar& pedido) {
    CHECK_FALSE(pedido.conectar);
    confio = confio || pedido.confiar.has_value();
    return !pantalla.por_confirmar.has_value();
  }));
  CHECK_FALSE(confio);

  pantalla.encontrados[0].huella_nueva = false;
  REQUIRE(clic_hasta(sin_ventana, pantalla, tamano, true, [&](const ui::PedidoExplorar& pedido) {
    CHECK_FALSE(pedido.confiar);
    return pedido.conectar == std::optional<std::size_t>(0);
  }));
  CHECK_FALSE(pantalla.por_confirmar);
}

TEST_CASE("Explorar con una huella por confirmar se dibuja sin errores a cualquier tamano y sin clic no pide nada") {
  for (const auto& [escala, tamano] : {std::make_pair(1.0f, ImVec2(1100, 640)), std::make_pair(1.25f, ImVec2(1375, 800)),
                                       std::make_pair(1.5f, ImVec2(1650, 960))}) {
    for (const char* codigo : {"es", "en"}) {
      SinVentana sin_ventana(escala, tamano);
      ui::PantallaExplorar pantalla = con_servidores(codigo, false, 1);
      pantalla.encontrados[0].huella_nueva = true;
      pantalla.por_confirmar = pantalla.encontrados[0];
      const Barrido barrido = barrer(sin_ventana, pantalla, tamano, false);
      CHECK(barrido.buscar == 0);
      CHECK(barrido.volver == 0);
      CHECK(barrido.conectar.empty());
      CHECK(pantalla.por_confirmar);
    }
  }
}
