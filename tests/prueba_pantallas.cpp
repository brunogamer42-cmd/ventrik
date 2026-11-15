#include <algorithm>
#include <chrono>
#include <cmath>
#include <functional>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <variant>
#include <vector>

struct IUnknown;
#include <d3d9.h>

#include <doctest/doctest.h>
#include <imgui.h>
#include <imgui_impl_null.h>
#include <imgui_internal.h>

#include "client/horas.h"
#include "common/cifrado/huella.h"
#include "client/mi_identidad.h"
#include "client/sala.h"
#include "client/ui/ajustes.h"
#include "client/ui/aviso_ventana.h"
#include "client/ui/dibujante.h"
#include "client/ui/hostear.h"
#include "client/ui/inicio.h"
#include "client/ui/invitar.h"
#include "client/ui/menu_avisos.h"
#include "client/ui/piezas.h"
#include "client/ui/protegido.h"
#include "client/ui/servidor.h"
#include "client/ui/ventana.h"

namespace ui = ventrik::ui;
using ventrik::cliente::Guardados;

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
    io.AddMouseButtonEvent(boton_, clic);
    if (rueda_ != 0) {
      io.AddMouseWheelEvent(0, std::exchange(rueda_, 0.0f));
    }
    io.AddInputCharactersUTF8(texto_.c_str());
    texto_.clear();
    if (soltar_ != ImGuiKey_None) {
      io.AddKeyEvent(soltar_, false);
      io.AddKeyEvent(ImGuiMod_Ctrl, false);
    }
    soltar_ = tecla_;
    if (tecla_ != ImGuiKey_None) {
      io.AddKeyEvent(ImGuiMod_Ctrl, control_);
      io.AddKeyEvent(tecla_, true);
    }
    tecla_ = ImGuiKey_None;
    ImGui::NewFrame();
    CHECK(ImGui::GetCurrentContext()->DebugDrawIdConflictsId == 0);
    ui::pantalla_completa(dibujar);
    ImGui::Render();
    CHECK(ImGui::GetCurrentContext()->ErrorCountCurrentFrame == 0);
  }

  ui::Pedido cuadro(ui::PantallaInicio& pantalla, const Guardados& guardados, ImVec2 mouse, bool clic = false) {
    ui::Pedido pedido;
    cuadro([&] { pedido = ui::dibujar_inicio(pantalla, guardados); }, mouse, clic);
    return pedido;
  }

  ui::PedidoServidor cuadro(ui::PantallaServidor& pantalla, ventrik::cliente::Sala& sala, ImVec2 mouse,
                            bool clic = false) {
    ui::PedidoServidor pedido;
    cuadro([&] { pedido = ui::dibujar_servidor(pantalla, sala); }, mouse, clic);
    return pedido;
  }

  ui::PedidoAjustes cuadro(ui::PantallaAjustes& pantalla, const Guardados& guardados, ImVec2 mouse,
                           bool clic = false) {
    ui::PedidoAjustes pedido;
    cuadro([&] { pedido = ui::dibujar_ajustes(pantalla, guardados); }, mouse, clic);
    return pedido;
  }

  ImVec2 tamano() const { return tamano_; }
  void teclear(std::string texto) { texto_ = std::move(texto); }
  void apretar(ImGuiKey tecla, bool control = false) {
    tecla_ = tecla;
    control_ = control;
  }
  void usar_boton(int boton) { boton_ = boton; }
  void rodar(float cuanto) { rueda_ = cuanto; }

 private:
  ImVec2 tamano_;
  float rueda_ = 0;
  std::string texto_;
  ImGuiKey tecla_ = ImGuiKey_None;
  ImGuiKey soltar_ = ImGuiKey_None;
  bool control_ = false;
  int boton_ = 0;
};

Guardados muchos() {
  Guardados guardados;
  guardados.nombre = "Tano";
  for (std::uint32_t i = 1; i <= 32; ++i) {
    ventrik::cliente::ServidorGuardado servidor;
    servidor.direccion = {0xC0A80000 + i, static_cast<std::uint16_t>(7700 + i)};
    servidor.nombre = i % 2 == 0 ? "Tano" : "Un nombre bastante largo, de 32";
    servidor.nombre_canal = i % 3 == 0 ? "" : "Canal con un nombre largo de 30";
    servidor.ultima_vez_ms = 1761234567890 + i;
    guardados.servidores.push_back(servidor);
  }
  ventrik::cliente::poner_susurro(guardados, 0, ventrik::cliente::Susurro{0x05, "", {"Sofi", "Meli"}});
  ventrik::cliente::poner_susurro(guardados, 1, ventrik::cliente::Susurro{0, "Partida 2", {}});
  return guardados;
}

void recorrer(SinPantalla& sin_pantalla, ui::PantallaInicio& pantalla, const Guardados& guardados) {
  for (float y = 5; y < sin_pantalla.tamano().y; y += 37) {
    for (float x = 5; x < sin_pantalla.tamano().x; x += 53) {
      CHECK(sin_pantalla.cuadro(pantalla, guardados, ImVec2(x, y)).accion == ui::Accion::ninguna);
    }
  }
}

}

TEST_CASE("Barlow se mide como en el navegador: el tamaño de ImGui es 1,2 veces el de CSS") {
  SinPantalla sin_pantalla;
  ImGui_ImplNull_NewFrame();
  ImGui::NewFrame();
  ImFontAtlas& atlas = *ImGui::GetIO().Fonts;
  REQUIRE(atlas.Fonts.Size == 4);
  for (ImFont* fuente : atlas.Fonts) {
    const ImFontBaked* medida = fuente->GetFontBaked(100 * ui::medida::em);
    CHECK(medida->Ascent == doctest::Approx(100).epsilon(0.02));
    CHECK(medida->Descent == doctest::Approx(-20).epsilon(0.05));
  }
  ImGui::EndFrame();
}

TEST_CASE("la pantalla Inicio se dibuja sin errores ni identificadores repetidos") {
  SinPantalla sin_pantalla;
  ui::PantallaInicio pantalla;
  Guardados vacio;
  recorrer(sin_pantalla, pantalla, vacio);

  const Guardados guardados = muchos();
  recorrer(sin_pantalla, pantalla, guardados);

  pantalla.intento = {guardados.servidores[0].direccion, false, ui::Fase::conectando, {}};
  recorrer(sin_pantalla, pantalla, guardados);
  pantalla.intento = {guardados.servidores[1].direccion, false, ui::Fase::error, std::string(300, 'x')};
  pantalla.error_formulario = std::string(200, 'y');
  pantalla.aviso = "aviso";
  recorrer(sin_pantalla, pantalla, guardados);

  ui::poner(pantalla.buscar, "nada que coincida");
  recorrer(sin_pantalla, pantalla, guardados);
}

TEST_CASE("en Inicio, el botón Entrar de una tarjeta pide entrar a ese servidor") {
  SinPantalla sin_pantalla;
  ui::PantallaInicio pantalla;
  const Guardados guardados = muchos();
  const ImVec2 entrar(200, 350);
  sin_pantalla.cuadro(pantalla, guardados, entrar);
  sin_pantalla.cuadro(pantalla, guardados, entrar, true);
  const ui::Pedido pedido = sin_pantalla.cuadro(pantalla, guardados, entrar, false);
  CHECK(pedido.accion == ui::Accion::entrar_a_guardado);
  CHECK(pedido.cual == 0);
}

TEST_CASE("Inicio se dibuja en el tamaño mínimo y con la escala de Windows al 125 y al 150 %") {
  for (const auto& [escala, tamano] : {std::make_pair(1.0f, ImVec2(1100, 640)), std::make_pair(1.25f, ImVec2(1375, 800)),
                                       std::make_pair(1.5f, ImVec2(1650, 960))}) {
    SinPantalla sin_pantalla(escala, tamano);
    ui::PantallaInicio pantalla;
    pantalla.intento = {muchos().servidores[1].direccion, false, ui::Fase::error, std::string(300, 'x')};
    recorrer(sin_pantalla, pantalla, muchos());
  }
}

TEST_CASE("en Inicio, \"Entrar como dueño\" del menú de una tarjeta completa el formulario") {
  SinPantalla sin_pantalla;
  ui::PantallaInicio pantalla;
  const Guardados guardados = muchos();
  const auto clic = [&](ImVec2 donde) {
    sin_pantalla.cuadro(pantalla, guardados, donde);
    sin_pantalla.cuadro(pantalla, guardados, donde, true);
    sin_pantalla.cuadro(pantalla, guardados, donde);
  };
  clic(ImVec2(425, 351));
  clic(ImVec2(460, 366));
  CHECK(std::string(pantalla.direccion.data()) == "192.168.0.1:7701");
  CHECK(std::string(pantalla.nombre.data()) == guardados.servidores[0].nombre);
  CHECK(std::string(pantalla.huella.data()).size() == 64);
  CHECK(pantalla.codigo[0] == '\0');
}

namespace {
using namespace ventrik::protocolo;

ventrik::cliente::Sala sala_llena(bool dueno, std::size_t canales, std::size_t personas, std::size_t mensajes,
                                  const std::string& largo = std::string(4000, 'w')) {
  Presentado presentado;
  presentado.tu_id = 1;
  presentado.rol = dueno ? ventrik::protocolo::Rol::dueno : ventrik::protocolo::Rol::ninguno;
  for (std::uint32_t id = 1; id <= canales; ++id) {
    const bool texto = id % 2 == 0;
    presentado.canales.push_back({id, (texto ? "texto " : "voz ") + std::to_string(id) + std::string(id == 2 ? 20 : 0, 'x'),
                                  texto ? TipoCanal::texto : TipoCanal::voz, texto && id % 4 == 0, id * 3});
  }
  for (std::uint32_t id = 1; id <= personas; ++id) {
    presentado.usuarios.push_back(
        {id, "Persona con nombre largo " + std::to_string(id), id % 5 == 4 ? 0 : 1 + (id % 3) * 2});
  }
  ventrik::cliente::Sala sala(presentado);
  sala.empezar();
  Historial historial{sala.tu_canal(), 0, Sentido::viejos, true, {}};
  for (std::uint64_t id = mensajes; id >= 1; --id) {
    historial.mensajes.push_back({id, static_cast<std::uint32_t>(id), "Persona con nombre largo 2",
                                  1761234567890 + id * 3600000, id % 7 == 0 ? largo : "hola " + std::to_string(id)});
  }
  sala.aplicar(historial);
  sala.aplicar(MensajesNuevos{{{2, 50}, {4, 7}}});
  return sala;
}

ui::PantallaServidor pantalla_servidor() {
  ui::PantallaServidor pantalla;
  pantalla.direccion = "203.0.113.20:7700";
  pantalla.nombre_servidor = "203.0.113.20:7700";
  pantalla.hablando = {2};
  pantalla.personas = {{"Persona con nombre largo 3", 50, true}, {"Persona con nombre largo 2", 150, false}};
  pantalla.transmitiendo = true;
  pantalla.nivel = 7;
  for (std::uint32_t i = 0; i < ui::kMuestrasDelGrafico; ++i) {
    pantalla.grafico.push_back({20 + i % 9, i % 13 == 0 ? 1u : 0u, 50});
  }
  return pantalla;
}

void recorrer(SinPantalla& sin_pantalla, ui::PantallaServidor& pantalla, ventrik::cliente::Sala& sala) {
  for (float y = 5; y < sin_pantalla.tamano().y; y += 41) {
    for (float x = 5; x < sin_pantalla.tamano().x; x += 59) {
      sin_pantalla.cuadro(pantalla, sala, ImVec2(x, y));
    }
  }
}

}

TEST_CASE("La pantalla del servidor se dibuja sin errores a cualquier tamaño, escala y cantidad") {
  for (const auto& [escala, tamano] : {std::make_pair(1.0f, ImVec2(1376, 768)), std::make_pair(1.0f, ImVec2(1200, 700)),
                                       std::make_pair(1.0f, ImVec2(1100, 640)), std::make_pair(1.25f, ImVec2(1720, 960)),
                                       std::make_pair(1.5f, ImVec2(1650, 960)), std::make_pair(1.0f, ImVec2(2560, 1440))}) {
    SinPantalla sin_pantalla(escala, tamano);
    CAPTURE(escala);
    CAPTURE(tamano.x);
    for (const bool dueno : {false, true}) {
      CAPTURE(dueno);
      auto sala = sala_llena(dueno, 60, 512, 300);
      auto pantalla = pantalla_servidor();
      recorrer(sin_pantalla, pantalla, sala);
      pantalla.susurrando = 1;
      pantalla.susurros[0] = "Susurrando a Un nombre bastante largo, de 32, Otro nombre bastante largo y Tano";
      pantalla.te_susurra = "Te susurra: Un nombre bastante largo, de 32";
      recorrer(sin_pantalla, pantalla, sala);
      pantalla.susurrando = 0;
      pantalla.te_susurra.clear();
      sala.elegir_texto(4);
      recorrer(sin_pantalla, pantalla, sala);
      pantalla.silencio = 1;
      recorrer(sin_pantalla, pantalla, sala);
      sala.aplicar(UsuarioCambioCanal{1, 0});
      pantalla.ultima_voz = 3;
      pantalla.silencio = 3;
      recorrer(sin_pantalla, pantalla, sala);
    }
    auto vacia = sala_llena(false, 1, 1, 0);
    ui::PantallaServidor pantalla;
    recorrer(sin_pantalla, pantalla, vacia);
    vacia.aplicar(UsuarioCambioCanal{1, 0});
    CHECK(vacia.revisar().empty());
    recorrer(sin_pantalla, pantalla, vacia);
  }
}

TEST_CASE("Con voz, \"Salir del canal\" pide salir; sin voz, \"Volver a\" pide entrar al último canal") {
  SinPantalla sin_pantalla(1.0f, ImVec2(1376, 768));
  auto sala = sala_llena(false, 4, 3, 5);
  auto pantalla = pantalla_servidor();
  const auto clic = [&](ImVec2 donde) {
    sin_pantalla.cuadro(pantalla, sala, donde);
    sin_pantalla.cuadro(pantalla, sala, donde, true);
    return sin_pantalla.cuadro(pantalla, sala, donde);
  };
  const auto buscar = [&](float desde, float hasta) {
    std::optional<EntrarACanal> pedido;
    for (float y = desde; y < hasta && !pedido; y += 4) {
      const auto ordenes = clic(ImVec2(230, y)).ordenes;
      if (!ordenes.empty() && std::holds_alternative<EntrarACanal>(ordenes.back())) {
        pedido = std::get<EntrarACanal>(ordenes.back());
      }
    }
    return pedido;
  };
  const auto salir = buscar(630, 672);
  REQUIRE(salir);
  CHECK(salir->canal == 0);
  sala.aplicar(UsuarioCambioCanal{1, 0});
  CHECK(sala.revisar().size() == 2);
  CHECK_FALSE(buscar(586, 628));
  pantalla.ultima_voz = 3;
  const auto volver = buscar(586, 628);
  REQUIRE(volver);
  CHECK(volver->canal == 3);
}

TEST_CASE("Un clic en un canal de texto lo mira y uno en otro canal de voz entra") {
  SinPantalla sin_pantalla(1.0f, ImVec2(1376, 768));
  auto sala = sala_llena(false, 4, 3, 5);
  auto pantalla = pantalla_servidor();
  const auto clic = [&](ImVec2 donde) {
    sin_pantalla.cuadro(pantalla, sala, donde);
    sin_pantalla.cuadro(pantalla, sala, donde, true);
    return sin_pantalla.cuadro(pantalla, sala, donde);
  };
  const auto texto = clic(ImVec2(100, 192));
  REQUIRE(texto.ordenes.size() == 2);
  CHECK(std::get<MirarCanal>(texto.ordenes[0]).canal == 2);
  CHECK(sala.mirando() == 2);
  const auto voz = clic(ImVec2(100, 285));
  REQUIRE(voz.ordenes.size() == 2);
  CHECK(std::get<MirarCanal>(voz.ordenes[0]).canal == 0);
  CHECK(std::get<EntrarACanal>(voz.ordenes[1]).canal == 1);
}

TEST_CASE("El nombre de la tecla para hablar sale de los textos o de Windows") {
  const ventrik::Idioma espanol = ventrik::elegir_idioma("es");
  CHECK(ui::nombre_tecla(espanol, 0) == "Alt izq.");
  CHECK(ui::nombre_tecla(espanol, 0xA4) == "Alt izq.");
  CHECK(ui::nombre_tecla(espanol, 0x05) == "Botón 4 del mouse");
  CHECK_FALSE(ui::nombre_tecla(espanol, 'V').empty());
}

namespace {
bool hay_ventana_emergente() { return ImGui::GetCurrentContext()->OpenPopupStack.Size > 0; }

ImVec2 en_menu(int fila) {
  const ImGuiWindow& menu = *ImGui::GetCurrentContext()->OpenPopupStack.back().Window;
  return ImVec2(menu.Pos.x + 40, menu.Pos.y + 16 + 22 * static_cast<float>(fila));
}

ImVec2 en_dialogo(float x, float y) {
  const ImGuiWindow& dialogo = *ImGui::GetCurrentContext()->OpenPopupStack.back().Window;
  return ImVec2(dialogo.Pos.x + x, dialogo.Pos.y + y);
}

std::pair<bool, bool> velo_y_ventana(std::string_view nombre) {
  bool velo = false;
  bool ventana = false;
  const ImDrawData& datos = *ImGui::GetDrawData();
  for (const ImDrawList* lista : datos.CmdLists) {
    ventana = ventana || (lista->_OwnerName != nullptr && nombre == lista->_OwnerName);
    for (int v = 0; v + 2 < lista->VtxBuffer.Size; ++v) {
      const ImDrawVert& desde = lista->VtxBuffer[v];
      const ImDrawVert& hasta = lista->VtxBuffer[v + 2];
      velo = velo || (desde.pos.x <= 0.5f && desde.pos.y <= 0.5f && hasta.pos.x >= datos.DisplaySize.x - 1 &&
                      hasta.pos.y >= datos.DisplaySize.y - 1 && (desde.col >> IM_COL32_A_SHIFT) < 255);
    }
  }
  return {velo, ventana};
}

template <typename Pedido>
std::optional<ventrik::cliente::AvisosDelServidor> avisos_de(const std::vector<Pedido>& pedidos) {
  std::optional<ventrik::cliente::AvisosDelServidor> avisos;
  for (const auto& pedido : pedidos) {
    if (pedido.avisos) {
      avisos = pedido.avisos;
    }
  }
  return avisos;
}

template <typename Orden>
std::vector<Orden> ordenes_de(const std::vector<ui::PedidoServidor>& pedidos) {
  std::vector<Orden> encontradas;
  for (const auto& pedido : pedidos) {
    for (const auto& orden : pedido.ordenes) {
      if (const auto* cual = std::get_if<Orden>(&orden)) {
        encontradas.push_back(*cual);
      }
    }
  }
  return encontradas;
}

}

TEST_CASE("El dueño crea un canal de texto con el + y el invitado no tiene +") {
  SinPantalla sin_pantalla(1.0f, ImVec2(1376, 768));
  auto sala = sala_llena(true, 4, 3, 5);
  auto pantalla = pantalla_servidor();
  const ImVec2 mas(264, 165);
  sin_pantalla.cuadro(pantalla, sala, mas);
  sin_pantalla.cuadro(pantalla, sala, mas, true);
  sin_pantalla.cuadro(pantalla, sala, mas);
  CHECK(pantalla.dialogo == ui::Dialogo::crear_texto);
  std::vector<ui::PedidoServidor> pedidos;
  pedidos.push_back(sin_pantalla.cuadro(pantalla, sala, ImVec2(5, 5)));
  sin_pantalla.teclear("Novedades");
  pedidos.push_back(sin_pantalla.cuadro(pantalla, sala, ImVec2(5, 5)));
  sin_pantalla.apretar(ImGuiKey_Enter);
  pedidos.push_back(sin_pantalla.cuadro(pantalla, sala, ImVec2(5, 5)));
  pedidos.push_back(sin_pantalla.cuadro(pantalla, sala, ImVec2(5, 5)));
  const auto creados = ordenes_de<CrearCanal>(pedidos);
  REQUIRE(creados.size() == 1);
  CHECK(creados[0].nombre == "Novedades");
  CHECK(creados[0].tipo == TipoCanal::texto);
  CHECK_FALSE(creados[0].solo_admins);
  CHECK(pantalla.dialogo == ui::Dialogo::ninguno);

  auto invitado = sala_llena(false, 4, 3, 5);
  auto otra = pantalla_servidor();
  sin_pantalla.cuadro(otra, invitado, mas);
  sin_pantalla.cuadro(otra, invitado, mas, true);
  sin_pantalla.cuadro(otra, invitado, mas);
  CHECK(otra.dialogo == ui::Dialogo::ninguno);
}

TEST_CASE("Con un nombre inválido el cuadro avisa y no manda nada") {
  SinPantalla sin_pantalla(1.0f, ImVec2(1376, 768));
  auto sala = sala_llena(true, 4, 3, 5);
  auto pantalla = pantalla_servidor();
  pantalla.dialogo = ui::Dialogo::crear_voz;
  pantalla.abrir_dialogo = true;
  std::vector<ui::PedidoServidor> pedidos;
  pedidos.push_back(sin_pantalla.cuadro(pantalla, sala, ImVec2(5, 5)));
  pedidos.push_back(sin_pantalla.cuadro(pantalla, sala, ImVec2(5, 5)));
  sin_pantalla.teclear(" ");
  pedidos.push_back(sin_pantalla.cuadro(pantalla, sala, ImVec2(5, 5)));
  sin_pantalla.apretar(ImGuiKey_Enter);
  pedidos.push_back(sin_pantalla.cuadro(pantalla, sala, ImVec2(5, 5)));
  pedidos.push_back(sin_pantalla.cuadro(pantalla, sala, ImVec2(5, 5)));
  CHECK(ordenes_de<CrearCanal>(pedidos).empty());
  CHECK(pantalla.dialogo == ui::Dialogo::crear_voz);
  CHECK_FALSE(pantalla.error_dialogo.empty());
  sin_pantalla.apretar(ImGuiKey_Escape);
  sin_pantalla.cuadro(pantalla, sala, ImVec2(5, 5));
  sin_pantalla.cuadro(pantalla, sala, ImVec2(5, 5));
  CHECK(pantalla.dialogo == ui::Dialogo::ninguno);
}

TEST_CASE("El clic derecho del dueño abre el menú, y cambiar o borrar mandan su orden") {
  SinPantalla sin_pantalla(1.0f, ImVec2(1376, 768));
  auto sala = sala_llena(true, 4, 3, 5);
  auto pantalla = pantalla_servidor();
  const ImVec2 fila(100, 192);
  sin_pantalla.usar_boton(1);
  sin_pantalla.cuadro(pantalla, sala, fila);
  sin_pantalla.cuadro(pantalla, sala, fila, true);
  sin_pantalla.cuadro(pantalla, sala, fila);
  CHECK(hay_ventana_emergente());
  sin_pantalla.usar_boton(0);
  const ImVec2 cambiar(130, 305);
  sin_pantalla.cuadro(pantalla, sala, cambiar);
  sin_pantalla.cuadro(pantalla, sala, cambiar, true);
  sin_pantalla.cuadro(pantalla, sala, cambiar);
  CHECK(pantalla.dialogo == ui::Dialogo::cambiar);
  CHECK(pantalla.id_dialogo == 2);
  CHECK(std::string(pantalla.nombre_dialogo.data()) == sala.canal(2)->nombre);
  std::vector<ui::PedidoServidor> pedidos;
  pedidos.push_back(sin_pantalla.cuadro(pantalla, sala, ImVec2(5, 5)));
  pedidos.push_back(sin_pantalla.cuadro(pantalla, sala, ImVec2(5, 5)));
  sin_pantalla.apretar(ImGuiKey_Enter);
  pedidos.push_back(sin_pantalla.cuadro(pantalla, sala, ImVec2(5, 5)));
  pedidos.push_back(sin_pantalla.cuadro(pantalla, sala, ImVec2(5, 5)));
  const auto cambiados = ordenes_de<CambiarCanal>(pedidos);
  REQUIRE(cambiados.size() == 1);
  CHECK(cambiados[0].canal == 2);

  pantalla.dialogo = ui::Dialogo::borrar;
  pantalla.id_dialogo = 3;
  pantalla.abrir_dialogo = true;
  pedidos.clear();
  pedidos.push_back(sin_pantalla.cuadro(pantalla, sala, ImVec2(5, 5)));
  sin_pantalla.apretar(ImGuiKey_Enter);
  pedidos.push_back(sin_pantalla.cuadro(pantalla, sala, ImVec2(5, 5)));
  pedidos.push_back(sin_pantalla.cuadro(pantalla, sala, ImVec2(5, 5)));
  CHECK(ordenes_de<BorrarCanal>(pedidos).empty());
  pantalla.dialogo = ui::Dialogo::borrar;
  pantalla.abrir_dialogo = true;
  for (float x = 520; x < 880 && pantalla.dialogo == ui::Dialogo::borrar; x += 8) {
    const ImVec2 boton(x, 425);
    pedidos.push_back(sin_pantalla.cuadro(pantalla, sala, boton));
    pedidos.push_back(sin_pantalla.cuadro(pantalla, sala, boton, true));
    pedidos.push_back(sin_pantalla.cuadro(pantalla, sala, boton));
  }
  const auto borrados = ordenes_de<BorrarCanal>(pedidos);
  REQUIRE(borrados.size() == 1);
  CHECK(borrados[0].canal == 3);
}

TEST_CASE("El gráfico de la barra de estado abre el diagnóstico") {
  SinPantalla sin_pantalla(1.0f, ImVec2(1376, 768));
  auto sala = sala_llena(false, 4, 3, 5);
  auto pantalla = pantalla_servidor();
  pantalla.diagnostico = {true, 12, 3.6, 70 * 1024 * 1024, 40, 7, 0};
  bool abierto = false;
  for (float x = 150; x < 700 && !abierto; x += 16) {
    const ImVec2 donde(x, 756);
    sin_pantalla.cuadro(pantalla, sala, donde);
    sin_pantalla.cuadro(pantalla, sala, donde, true);
    sin_pantalla.cuadro(pantalla, sala, donde);
    abierto = hay_ventana_emergente();
  }
  CHECK(abierto);
  for (int i = 0; i < 3; ++i) {
    sin_pantalla.cuadro(pantalla, sala, ImVec2(5, 5));
  }
}

TEST_CASE("El botón del modo abre \"Cómo transmitís\": Por voz, sensibilidad y volumen del micrófono; afuera lo cierra") {
  SinPantalla sin_pantalla(1.0f, ImVec2(1376, 768));
  auto sala = sala_llena(false, 4, 3, 5);
  auto pantalla = pantalla_servidor();
  const auto clic = [&](ImVec2 donde) {
    sin_pantalla.cuadro(pantalla, sala, donde);
    sin_pantalla.cuadro(pantalla, sala, donde, true);
    return sin_pantalla.cuadro(pantalla, sala, donde);
  };
  CHECK_FALSE(pantalla.ajustando);
  clic(ImVec2(140, 705));
  REQUIRE(pantalla.ajustando);
  const auto voz = clic(ImVec2(200, 524));
  REQUIRE(voz.por_voz);
  CHECK(*voz.por_voz);
  pantalla.por_voz = true;
  pantalla.sensibilidad = 30;
  pantalla.nivel = 6;
  sin_pantalla.cuadro(pantalla, sala, ImVec2(100, 538));
  const auto marca = sin_pantalla.cuadro(pantalla, sala, ImVec2(100, 538), true);
  REQUIRE(marca.sensibilidad);
  CHECK(*marca.sensibilidad > 25);
  CHECK(*marca.sensibilidad < 35);
  const auto arrastre = sin_pantalla.cuadro(pantalla, sala, ImVec2(200, 538), true);
  REQUIRE(arrastre.sensibilidad);
  CHECK(*arrastre.sensibilidad > 70);
  CHECK_FALSE(arrastre.guardar);
  CHECK(sin_pantalla.cuadro(pantalla, sala, ImVec2(200, 538)).guardar);
  sin_pantalla.cuadro(pantalla, sala, ImVec2(144, 620));
  const auto microfono = sin_pantalla.cuadro(pantalla, sala, ImVec2(144, 620), true);
  REQUIRE(microfono.volumen_microfono);
  CHECK(*microfono.volumen_microfono >= 95);
  CHECK(*microfono.volumen_microfono <= 105);
  CHECK(sin_pantalla.cuadro(pantalla, sala, ImVec2(144, 620)).guardar);
  clic(ImVec2(800, 300));
  CHECK_FALSE(pantalla.ajustando);

  clic(ImVec2(230, 705));
  sin_pantalla.cuadro(pantalla, sala, ImVec2(87, 620));
  const auto salida = sin_pantalla.cuadro(pantalla, sala, ImVec2(87, 620), true);
  REQUIRE(salida.volumen_salida);
  CHECK(*salida.volumen_salida >= 45);
  CHECK(*salida.volumen_salida <= 55);
  CHECK_FALSE(salida.volumen_microfono);
}

TEST_CASE("Los botones y Ctrl+M / Ctrl+D silencian como en Discord, también escribiendo en el chat") {
  SinPantalla sin_pantalla(1.0f, ImVec2(1376, 768));
  auto sala = sala_llena(false, 4, 3, 5);
  auto pantalla = pantalla_servidor();
  const auto clic = [&](ImVec2 donde) {
    sin_pantalla.cuadro(pantalla, sala, donde);
    sin_pantalla.cuadro(pantalla, sala, donde, true);
    return sin_pantalla.cuadro(pantalla, sala, donde);
  };
  const auto aplicar = [&](const ui::PedidoServidor& pedido) {
    REQUIRE(pedido.silencio);
    pantalla.silencio = *pedido.silencio;
    return static_cast<int>(*pedido.silencio);
  };
  const ImVec2 microfono(38, 705);
  const ImVec2 audio(76, 705);
  CHECK(aplicar(clic(microfono)) == 1);
  CHECK(aplicar(clic(audio)) == 3);
  CHECK(aplicar(clic(audio)) == 1);
  CHECK(aplicar(clic(microfono)) == 0);
  CHECK(aplicar(clic(audio)) == 3);
  CHECK(aplicar(clic(microfono)) == 0);
  const auto atajo = [&](ImGuiKey tecla, bool control) {
    sin_pantalla.apretar(tecla, control);
    const auto pedido = sin_pantalla.cuadro(pantalla, sala, ImVec2(800, 300));
    sin_pantalla.cuadro(pantalla, sala, ImVec2(800, 300));
    return pedido;
  };
  CHECK(aplicar(atajo(ImGuiKey_M, true)) == 1);
  CHECK(aplicar(atajo(ImGuiKey_D, true)) == 3);
  pantalla.enfocar_mensaje = true;
  for (int vez = 0; vez < 5 && !ImGui::GetIO().WantTextInput; ++vez) {
    sin_pantalla.cuadro(pantalla, sala, ImVec2(800, 300));
  }
  REQUIRE(ImGui::GetIO().WantTextInput);
  CHECK(aplicar(atajo(ImGuiKey_D, true)) == 1);
  CHECK(aplicar(atajo(ImGuiKey_M, true)) == 0);
  CHECK_FALSE(atajo(ImGuiKey_M, false).silencio);
}

namespace {
Historial pagina(std::uint32_t canal, std::uint64_t desde, Sentido sentido, std::uint64_t primero, std::uint64_t ultimo,
                 bool hay_mas) {
  Historial historial{canal, desde, sentido, hay_mas, {}};
  for (std::uint64_t id = primero; id <= ultimo; ++id) {
    historial.mensajes.push_back({id, static_cast<std::uint32_t>(id), id % 3 == 0 ? "Ana" : "Beto",
                                  1761234567890 + id * 60000, "mensaje " + std::to_string(id)});
  }
  if (sentido == Sentido::viejos) {
    std::reverse(historial.mensajes.begin(), historial.mensajes.end());
  }
  return historial;
}

ventrik::cliente::Sala sala_con_chat(std::uint64_t primero, std::uint64_t ultimo) {
  auto sala = sala_llena(false, 4, 3, 0);
  REQUIRE(sala.pedir_mas_viejos());
  sala.aplicar(pagina(sala.tu_canal(), 0, Sentido::viejos, primero, ultimo, true));
  return sala;
}

std::vector<ui::PedidoServidor> cuadros(SinPantalla& sin_pantalla, ui::PantallaServidor& pantalla,
                                        ventrik::cliente::Sala& sala, int cuantos, float rueda = 0) {
  std::vector<ui::PedidoServidor> pedidos;
  sin_pantalla.rodar(rueda);
  for (int i = 0; i < cuantos; ++i) {
    pedidos.push_back(sin_pantalla.cuadro(pantalla, sala, ImVec2(900, 400)));
  }
  return pedidos;
}

float borde_de(const ui::PantallaServidor& pantalla, std::uint64_t id) {
  const ImGuiWindow* lista = nullptr;
  for (const ImGuiWindow* ventana : ImGui::GetCurrentContext()->Windows) {
    if (std::string_view(ventana->Name).find("##mensajes") != std::string_view::npos) {
      lista = ventana;
    }
  }
  REQUIRE(lista != nullptr);
  const auto& ids = pantalla.alturas.ids;
  const auto i = static_cast<std::size_t>(std::lower_bound(ids.begin(), ids.end(), id) - ids.begin());
  REQUIRE(i < ids.size());
  REQUIRE(ids[i] == id);
  return pantalla.alturas.desde[i + 1] - lista->Scroll.y;
}
}

TEST_CASE("La lista pide los más viejos arriba y los más nuevos abajo, y al cargarlos no salta") {
  SinPantalla sin_pantalla(1.0f, ImVec2(1376, 768));
  auto sala = sala_con_chat(1001, 1300);
  auto pantalla = pantalla_servidor();
  CHECK(ordenes_de<PedirHistorial>(cuadros(sin_pantalla, pantalla, sala, 3)).empty());
  CHECK(sala.chat().ancla == 0);
  const auto viejos = ordenes_de<PedirHistorial>(cuadros(sin_pantalla, pantalla, sala, 3, 100000));
  REQUIRE(viejos.size() == 1);
  CHECK(viejos[0].sentido == Sentido::viejos);
  CHECK(viejos[0].desde == 1001);
  CHECK(viejos[0].cantidad == ventrik::cliente::kMensajesAlMoverse);
  CHECK(sala.chat().ancla == 1001);
  const float arriba = borde_de(pantalla, 1001);
  sala.aplicar(pagina(sala.tu_canal(), 1001, Sentido::viejos, 873, 1000, true));
  REQUIRE(sala.chat().hay_nuevos);
  cuadros(sin_pantalla, pantalla, sala, 3);
  CHECK(std::abs(borde_de(pantalla, 1001) - arriba) < 1);

  const auto nuevos = ordenes_de<PedirHistorial>(cuadros(sin_pantalla, pantalla, sala, 3, -100000));
  REQUIRE(nuevos.size() == 1);
  CHECK(nuevos[0].sentido == Sentido::nuevos);
  CHECK(nuevos[0].desde == sala.chat().mensajes.back().id);
  const auto abajo = sala.chat().ancla;
  REQUIRE(abajo != 0);
  const float antes = borde_de(pantalla, abajo);
  sala.aplicar(pagina(sala.tu_canal(), nuevos[0].desde, Sentido::nuevos, nuevos[0].desde + 1, 1300, false));
  CHECK_FALSE(sala.chat().hay_nuevos);
  CHECK(sala.chat().mensajes.front().id > 873);
  cuadros(sin_pantalla, pantalla, sala, 3);
  CHECK(std::abs(borde_de(pantalla, abajo) - antes) < 1);
  CHECK(ordenes_de<PedirHistorial>(cuadros(sin_pantalla, pantalla, sala, 3, -100000)).empty());
  CHECK(sala.chat().ancla == 0);
}

TEST_CASE("Al escribir mientras faltan los mensajes más nuevos, la lista salta a lo último") {
  SinPantalla sin_pantalla(1.0f, ImVec2(1376, 768));
  auto sala = sala_con_chat(1001, 1300);
  auto pantalla = pantalla_servidor();
  pantalla.enfocar_mensaje = true;
  cuadros(sin_pantalla, pantalla, sala, 2);
  REQUIRE(ordenes_de<PedirHistorial>(cuadros(sin_pantalla, pantalla, sala, 2, 100000)).size() == 1);
  sala.aplicar(pagina(sala.tu_canal(), 1001, Sentido::viejos, 873, 1000, true));
  REQUIRE(sala.chat().hay_nuevos);
  cuadros(sin_pantalla, pantalla, sala, 2);
  sin_pantalla.teclear("hola");
  std::vector<ui::PedidoServidor> pedidos = cuadros(sin_pantalla, pantalla, sala, 2);
  sin_pantalla.apretar(ImGuiKey_Enter);
  const auto despues = cuadros(sin_pantalla, pantalla, sala, 2);
  pedidos.insert(pedidos.end(), despues.begin(), despues.end());
  const auto enviados = ordenes_de<EnviarChat>(pedidos);
  REQUIRE(enviados.size() == 1);
  CHECK(enviados[0].texto == "hola");
  const auto pedidos_historial = ordenes_de<PedirHistorial>(pedidos);
  REQUIRE(pedidos_historial.size() == 1);
  CHECK(pedidos_historial[0].desde == 0);
  CHECK(pedidos_historial[0].sentido == Sentido::viejos);
  CHECK(sala.chat().mensajes.empty());
  sala.aplicar(pagina(sala.tu_canal(), 0, Sentido::viejos, 1237, 1301, true));
  cuadros(sin_pantalla, pantalla, sala, 3);
  CHECK(sala.chat().ancla == 0);
}

TEST_CASE("Los textos guardados de la pantalla cambian con el dato y con el idioma") {
  SinPantalla sin_pantalla(1.0f, ImVec2(1376, 768));
  auto sala = sala_llena(false, 4, 3, 5);
  auto pantalla = pantalla_servidor();
  pantalla.idioma = ventrik::elegir_idioma("es");
  cuadros(sin_pantalla, pantalla, sala, 1);
  CHECK(pantalla.textos.conectados.texto == "3 conectados");
  const std::string tecla = pantalla.textos.tecla.texto;
  CHECK(tecla == ui::nombre_tecla(pantalla.idioma, 0));
  CHECK(pantalla.textos.ping.texto == std::string(ventrik::texto(pantalla.idioma, ventrik::Clave::servidor_sin_ping)));
  sala.aplicar(UsuarioEntro{{9, "Nueva", 1}});
  sala.aplicar(ventrik::cliente::PingMedido{42});
  pantalla.tecla = 0x05;
  cuadros(sin_pantalla, pantalla, sala, 1);
  CHECK(pantalla.textos.conectados.texto == "4 conectados");
  CHECK(pantalla.textos.tecla.texto == ui::nombre_tecla(pantalla.idioma, 0x05));
  CHECK(pantalla.textos.ping.texto == "Ping 42 ms");
  const std::string subtitulo = pantalla.textos.subtitulo.texto;
  pantalla.idioma = ventrik::elegir_idioma("en");
  cuadros(sin_pantalla, pantalla, sala, 1);
  CHECK(pantalla.textos.conectados.texto != "4 conectados");
  CHECK(pantalla.textos.subtitulo.texto != subtitulo);
  CHECK_FALSE(pantalla.caras.empty());
  ui::soltar_lejanos(pantalla);
  CHECK(pantalla.caras.empty());
  CHECK(pantalla.fechas.empty());
}

TEST_CASE("Si borran el canal mientras su cuadro está abierto, el cuadro se cierra; el invitado no puede editar") {
  SinPantalla sin_pantalla(1.0f, ImVec2(1376, 768));
  auto sala = sala_llena(true, 4, 3, 5);
  auto pantalla = pantalla_servidor();
  pantalla.dialogo = ui::Dialogo::cambiar;
  pantalla.id_dialogo = 2;
  pantalla.abrir_dialogo = true;
  sin_pantalla.cuadro(pantalla, sala, ImVec2(5, 5));
  CHECK(hay_ventana_emergente());
  sala.aplicar(CanalBorrado{2, 1});
  sin_pantalla.cuadro(pantalla, sala, ImVec2(5, 5));
  sin_pantalla.cuadro(pantalla, sala, ImVec2(5, 5));
  CHECK(pantalla.dialogo == ui::Dialogo::ninguno);
  CHECK_FALSE(hay_ventana_emergente());

  auto invitado = sala_llena(false, 4, 3, 5);
  auto otra = pantalla_servidor();
  const ImVec2 fila(100, 192);
  sin_pantalla.usar_boton(1);
  sin_pantalla.cuadro(otra, invitado, fila);
  sin_pantalla.cuadro(otra, invitado, fila, true);
  sin_pantalla.cuadro(otra, invitado, fila);
  CHECK(hay_ventana_emergente());
  sin_pantalla.usar_boton(0);
  const ImVec2 editar(130, 305);
  sin_pantalla.cuadro(otra, invitado, editar);
  sin_pantalla.cuadro(otra, invitado, editar, true);
  sin_pantalla.cuadro(otra, invitado, editar);
  CHECK(otra.dialogo == ui::Dialogo::ninguno);
}

TEST_CASE("Con clic derecho en un canal, cualquiera lo silencia, elige de qué avisar, lo reactiva y lo marca leído") {
  using ventrik::cliente::ajuste_de;
  using ventrik::cliente::Avisar;
  SinPantalla sin_pantalla(1.0f, ImVec2(1376, 768));
  auto sala = sala_llena(false, 4, 3, 5);
  auto pantalla = pantalla_servidor();
  std::vector<ui::PedidoServidor> pedidos;
  const auto cuadro = [&](ImVec2 donde, bool clic = false) {
    pedidos.push_back(sin_pantalla.cuadro(pantalla, sala, donde, clic));
  };
  const auto tocar = [&](ImVec2 donde) {
    cuadro(donde);
    cuadro(donde, true);
    cuadro(donde);
  };
  const auto abrir_menu = [&] {
    pedidos.clear();
    sin_pantalla.usar_boton(1);
    tocar(ImVec2(100, 192));
    sin_pantalla.usar_boton(0);
    REQUIRE(hay_ventana_emergente());
  };
  const ImVec2 silenciar(130, 254);
  const ImVec2 avisarme(130, 276);
  const auto elegir = [&](ImVec2 submenu, int fila) {
    abrir_menu();
    cuadro(submenu);
    cuadro(submenu);
    tocar(en_menu(fila));
    const auto avisos = avisos_de(pedidos);
    if (avisos) {
      pantalla.avisos = *avisos;
    }
    return avisos.has_value();
  };

  const std::uint64_t antes = ventrik::cliente::ahora_ms();
  REQUIRE(elegir(silenciar, 1));
  CHECK_FALSE(hay_ventana_emergente());
  CHECK(ajuste_de(pantalla.avisos, 2).silenciado_hasta >= antes + 3600000);
  CHECK(ajuste_de(pantalla.avisos, 2).silenciado_hasta <= ventrik::cliente::ahora_ms() + 3600000);
  CHECK(ajuste_de(pantalla.avisos, 2).aun_con_mencion);
  CHECK(pantalla.avisos.servidor.silenciado_hasta == 0);
  cuadro(ImVec2(5, 5));

  REQUIRE(elegir(avisarme, 1));
  CHECK(ajuste_de(pantalla.avisos, 2).avisar == Avisar::todos);
  CHECK(ventrik::cliente::silenciado(ajuste_de(pantalla.avisos, 2), ventrik::cliente::ahora_ms()));

  REQUIRE(elegir(silenciar, 0));
  CHECK(ajuste_de(pantalla.avisos, 2).silenciado_hasta == 0);
  CHECK(ajuste_de(pantalla.avisos, 2).avisar == Avisar::todos);
  REQUIRE(elegir(avisarme, 0));
  CHECK(pantalla.avisos.canales.empty());

  abrir_menu();
  tocar(ImVec2(130, 232));
  const bool marcado = std::any_of(pedidos.begin(), pedidos.end(), [](const ui::PedidoServidor& pedido) {
    return pedido.leidos == std::vector<std::uint32_t>{2};
  });
  CHECK(marcado);
}

TEST_CASE("El ▾ del servidor lo silencia por 1 hora y la cabecera lo dice; el diálogo cambia de qué avisar y quita un canal") {
  using ventrik::cliente::Avisar;
  SinPantalla sin_pantalla(1.0f, ImVec2(1376, 768));
  auto sala = sala_llena(true, 4, 3, 5);
  auto pantalla = pantalla_servidor();
  pantalla.avisos.canales = {{4, {0, true, Avisar::nada}}};
  std::vector<ui::PedidoServidor> pedidos;
  const auto cuadro = [&](ImVec2 donde, bool clic = false) {
    pedidos.push_back(sin_pantalla.cuadro(pantalla, sala, donde, clic));
  };
  const auto tocar = [&](ImVec2 donde) {
    cuadro(donde);
    cuadro(donde, true);
    cuadro(donde);
  };
  const ImVec2 nombre(150, 20);
  const auto aplicar = [&] {
    const auto avisos = avisos_de(pedidos);
    if (avisos) {
      pantalla.avisos = *avisos;
    }
    pedidos.clear();
    return avisos.has_value();
  };

  const std::uint64_t antes = ventrik::cliente::ahora_ms();
  cuadro(ImVec2(5, 5));
  tocar(nombre);
  REQUIRE(hay_ventana_emergente());
  cuadro(en_menu(2));
  cuadro(en_menu(2));
  tocar(en_menu(1));
  const auto guarda = [&] {
    return std::any_of(pedidos.begin(), pedidos.end(), [](const ui::PedidoServidor& pedido) { return pedido.guardar; });
  };
  CHECK(guarda());
  REQUIRE(aplicar());
  const std::uint64_t hasta = pantalla.avisos.servidor.silenciado_hasta;
  CHECK(hasta >= antes + 3600000);
  CHECK(hasta <= ventrik::cliente::ahora_ms() + 3600000);
  cuadro(ImVec2(5, 5));
  CHECK(pantalla.textos.silenciado.texto == ui::estado_de_silencio(pantalla.idioma, pantalla.avisos.servidor));
  CHECK(pantalla.textos.silenciado.texto.find(ventrik::cliente::hora_local(hasta)) != std::string::npos);

  tocar(nombre);
  tocar(en_menu(3));
  const bool todos = std::any_of(pedidos.begin(), pedidos.end(), [](const ui::PedidoServidor& pedido) {
    return pedido.leidos == std::vector<std::uint32_t>{1, 2, 3, 4};
  });
  CHECK(todos);
  pedidos.clear();

  tocar(nombre);
  tocar(en_menu(1));
  cuadro(ImVec2(5, 5));
  REQUIRE(hay_ventana_emergente());
  pedidos.clear();
  tocar(en_dialogo(110, 177));
  CHECK_FALSE(guarda());
  REQUIRE(aplicar());
  CHECK(pantalla.avisos.servidor.avisar == Avisar::todos);
  CHECK(pantalla.avisos.canales.size() == 1);
  tocar(en_dialogo(582, 354));
  CHECK_FALSE(guarda());
  REQUIRE(aplicar());
  CHECK(pantalla.avisos.canales.empty());
  CHECK(pantalla.avisos.servidor.silenciado_hasta == hasta);
  cuadro(ImVec2(5, 5));
  tocar(en_dialogo(40, 233));
  CHECK_FALSE(guarda());
  REQUIRE(aplicar());
  CHECK(pantalla.avisos.contar_todos);
  sin_pantalla.apretar(ImGuiKey_Escape);
  cuadro(ImVec2(5, 5));
  cuadro(ImVec2(5, 5));
  CHECK_FALSE(hay_ventana_emergente());
  CHECK(guarda());
  pedidos.clear();

  tocar(nombre);
  tocar(ImVec2(100, 265));
  const bool desconectar = std::any_of(pedidos.begin(), pedidos.end(),
                                       [](const ui::PedidoServidor& pedido) { return pedido.desconectar; });
  CHECK(desconectar);
}

TEST_CASE("Dos cuadros iguales no cambian nada, y el mouse sobre una fila cambia solo una zona chica") {
  SinPantalla sin_pantalla(1.0f, ImVec2(1376, 768));
  auto sala = sala_llena(false, 4, 3, 5);
  auto pantalla = pantalla_servidor();
  ui::Zonas zonas;
  const auto cambiadas = [&](ImVec2 mouse) {
    sin_pantalla.cuadro(pantalla, sala, mouse);
    return zonas.cambiadas(*ImGui::GetDrawData());
  };
  for (int i = 0; i < 3; ++i) {
    cambiadas(ImVec2(900, 400));
  }
  CHECK(cambiadas(ImVec2(900, 400)).empty());
  CHECK(cambiadas(ImVec2(901, 401)).empty());
  const std::vector<RECT> fila = cambiadas(ImVec2(100, 192));
  REQUIRE(fila.size() == 1);
  CHECK(PtInRect(&fila.front(), POINT{100, 192}));
  CHECK((fila.front().right - fila.front().left) * (fila.front().bottom - fila.front().top) < 1376 * 768 / 8);
  CHECK(cambiadas(ImVec2(100, 192)).empty());
  const std::vector<RECT> vuelta = cambiadas(ImVec2(900, 400));
  REQUIRE(vuelta.size() == 1);
  CHECK(PtInRect(&vuelta.front(), POINT{100, 192}));
}

TEST_CASE("Una ventana sin bordes que cubre el monitor es pantalla completa") {
  const RECT monitor = {0, 0, 1920, 1080};
  CHECK(ui::tapa_el_monitor({0, 0, 1920, 1080}, monitor, WS_POPUP | WS_VISIBLE, 0));
  CHECK(ui::tapa_el_monitor({-8, -8, 1928, 1088}, monitor, WS_POPUP, 0));
  CHECK_FALSE(ui::tapa_el_monitor({0, 0, 1920, 1040}, monitor, WS_POPUP, 0));
  CHECK_FALSE(ui::tapa_el_monitor({-8, -8, 1928, 1088}, monitor, WS_OVERLAPPEDWINDOW | WS_MAXIMIZE, 0));
  CHECK_FALSE(ui::tapa_el_monitor({0, 0, 1920, 1080}, monitor, WS_POPUP, WS_EX_TOOLWINDOW));
  CHECK_FALSE(ui::tapa_el_monitor({1920, 0, 3840, 1080}, monitor, WS_POPUP, 0));
}

TEST_CASE("Si Direct3D no vuelve con Reset en 2 segundos, se arma de nuevo") {
  CHECK(ui::como_recuperar(S_OK, false, 0) == ui::Arreglo::ninguno);
  CHECK(ui::como_recuperar(S_PRESENT_OCCLUDED, false, 0) == ui::Arreglo::ninguno);
  CHECK(ui::como_recuperar(S_OK, true, 0) == ui::Arreglo::reiniciar);
  CHECK(ui::como_recuperar(D3DERR_DEVICENOTRESET, false, 0) == ui::Arreglo::reiniciar);
  CHECK(ui::como_recuperar(D3DERR_DEVICEHUNG, false, 1999) == ui::Arreglo::reiniciar);
  CHECK(ui::como_recuperar(D3DERR_DEVICELOST, true, 1999) == ui::Arreglo::esperar);
  CHECK(ui::como_recuperar(D3DERR_DEVICELOST, false, 2000) == ui::Arreglo::recrear);
  CHECK(ui::como_recuperar(D3DERR_DEVICENOTRESET, false, 2000) == ui::Arreglo::recrear);
  CHECK(ui::como_recuperar(D3DERR_DEVICEREMOVED, false, 0) == ui::Arreglo::recrear);
}

TEST_CASE("Las teclas repetidas no piden cuadros salvo las de edición escribiendo, los caracteres solo escribiendo, y los cuadros lentos se espacian") {
  constexpr LPARAM kRepetida = 0x40000000;
  std::optional<LPARAM> mouse;
  CHECK(ui::pide_cuadros(WM_KEYDOWN, VK_CONTROL, 0, false, mouse));
  CHECK_FALSE(ui::pide_cuadros(WM_KEYDOWN, VK_CONTROL, kRepetida, true, mouse));
  CHECK_FALSE(ui::pide_cuadros(WM_SYSKEYDOWN, VK_MENU, kRepetida, false, mouse));
  CHECK_FALSE(ui::pide_cuadros(WM_KEYDOWN, VK_BACK, kRepetida, false, mouse));
  CHECK(ui::pide_cuadros(WM_KEYDOWN, VK_BACK, kRepetida, true, mouse));
  CHECK(ui::pide_cuadros(WM_KEYDOWN, VK_LEFT, kRepetida, true, mouse));
  CHECK(ui::pide_cuadros(WM_KEYDOWN, VK_DELETE, kRepetida, true, mouse));
  CHECK_FALSE(ui::pide_cuadros(WM_KEYDOWN, VK_F5, kRepetida, true, mouse));
  CHECK_FALSE(ui::pide_cuadros(WM_KEYDOWN, VK_CAPITAL, kRepetida, true, mouse));
  CHECK_FALSE(ui::pide_cuadros(WM_KEYDOWN, 'V', kRepetida, true, mouse));
  CHECK(ui::pide_cuadros(WM_KEYDOWN, VK_F5, 0, true, mouse));
  CHECK_FALSE(ui::pide_cuadros(WM_CHAR, 'v', 0, false, mouse));
  CHECK_FALSE(ui::pide_cuadros(WM_CHAR, 'v', kRepetida, false, mouse));
  CHECK_FALSE(ui::pide_cuadros(WM_DEADCHAR, '`', kRepetida, false, mouse));
  CHECK(ui::pide_cuadros(WM_CHAR, 'v', kRepetida, true, mouse));
  CHECK_FALSE(ui::pide_cuadros(WM_NCMOUSEMOVE, 0, 0, false, mouse));
  CHECK(ui::pide_cuadros(WM_MOUSEMOVE, 0, 7, false, mouse));
  CHECK_FALSE(ui::pide_cuadros(WM_MOUSEMOVE, 0, 7, false, mouse));
  CHECK(ui::pide_cuadros(WM_MOUSEMOVE, 0, 8, false, mouse));
  CHECK(ui::pide_cuadros(WM_MOUSELEAVE, 0, 0, false, mouse));
  CHECK(ui::pide_cuadros(WM_MOUSEMOVE, 0, 8, false, mouse));
  CHECK(ui::espera_entre_cuadros(1.4) == 15);
  CHECK(ui::espera_entre_cuadros(16) == 80);
}

TEST_CASE("La ventanita de avisos se abre, se actualiza, no pasa de 3, se cierra y un clic la marca tocada") {
  using ventrik::cliente::Notificacion;
  ui::AvisosEnPantalla en_pantalla(nullptr, 1.0f);
  en_pantalla.mostrar({Notificacion{5, false, "srv \xC2\xB7 #general", "Tano: hola", 1}});
  CHECK(en_pantalla.abiertas() == 1);
  CHECK(en_pantalla.mostrados() == 1);
  en_pantalla.mostrar({Notificacion{5, false, "srv \xC2\xB7 #general", "Tano: hola", 1}});
  CHECK(en_pantalla.mostrados() == 1);
  en_pantalla.mostrar({Notificacion{5, false, "srv \xC2\xB7 #general", "2 mensajes de Tano", 2}});
  CHECK(en_pantalla.abiertas() == 1);
  CHECK(en_pantalla.mostrados() == 1);
  en_pantalla.mostrar({Notificacion{5, false, "a", "b", 2}, Notificacion{6, false, "a", "b", 3},
                       Notificacion{7, false, "a", "b", 4}, Notificacion{8, true, "a", "b", 5}});
  CHECK(en_pantalla.abiertas() == ui::kAvisosALaVez);
  CHECK(en_pantalla.mostrados() == 4);
  const auto alguna = [] {
    HWND ventana = nullptr;
    while ((ventana = FindWindowExW(nullptr, ventana, L"VentrikAviso", nullptr)) != nullptr &&
           GetWindowThreadProcessId(ventana, nullptr) != GetCurrentThreadId()) {
    }
    return ventana;
  };
  const auto clic = [](HWND ventana, int x, int y) {
    SendMessageW(ventana, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(x, y));
    SendMessageW(ventana, WM_LBUTTONUP, 0, MAKELPARAM(x, y));
  };
  HWND ventana = alguna();
  REQUIRE(ventana != nullptr);
  SendMessageW(ventana, WM_LBUTTONUP, 0, MAKELPARAM(20, 20));
  CHECK_FALSE(en_pantalla.tocado());
  CHECK(en_pantalla.abiertas() == ui::kAvisosALaVez);
  RECT area = {};
  GetClientRect(ventana, &area);
  clic(ventana, area.right - 5, 5);
  CHECK_FALSE(en_pantalla.tocado());
  CHECK(en_pantalla.abiertas() == ui::kAvisosALaVez - 1);
  ventana = alguna();
  REQUIRE(ventana != nullptr);
  clic(ventana, 20, 20);
  const auto tocado = en_pantalla.tocado();
  REQUIRE(tocado);
  CHECK(tocado->canal >= 6);
  CHECK_FALSE(en_pantalla.tocado());
  CHECK(en_pantalla.abiertas() == ui::kAvisosALaVez - 2);
  en_pantalla.ocultar();
  CHECK(en_pantalla.abiertas() == 0);
  en_pantalla.mostrar({Notificacion{6, false, "a", "b", 3}});
  CHECK(en_pantalla.abiertas() == 0);
}

TEST_CASE("banco del aviso" * doctest::skip()) {
  constexpr int kVueltas = 1000;
  const ui::PiezasAviso piezas(1.0f);
  const ventrik::cliente::Notificacion aviso{5, false, "192.168.0.10:7700 \xC2\xB7 #general",
                                             "3 mensajes de Tano, Sofi y 1 m\xC3\xA1s", 1};
  const HDC pantalla = GetDC(nullptr);
  const HDC dc = CreateCompatibleDC(pantalla);
  const SIZE tamano = ui::medir_aviso(dc, aviso, piezas);
  const HBITMAP lienzo = CreateCompatibleBitmap(pantalla, tamano.cx, tamano.cy);
  const HGDIOBJ antes = SelectObject(dc, lienzo);
  const RECT area = {0, 0, tamano.cx, tamano.cy};
  const auto desde = std::chrono::steady_clock::now();
  for (int i = 0; i < kVueltas; ++i) {
    ui::medir_aviso(dc, aviso, piezas);
    ui::pintar_aviso(dc, area, aviso, piezas, false);
  }
  MESSAGE("ventanita de aviso de " << tamano.cx << "x" << tamano.cy << ": "
                                   << std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - desde)
                                              .count() / kVueltas
                                   << " us por dibujo");
  SelectObject(dc, antes);
  DeleteObject(lienzo);
  DeleteDC(dc);
  ReleaseDC(nullptr, pantalla);
}

TEST_CASE("banco de las zonas que cambian" * doctest::skip()) {
  constexpr int kVueltas = 1000;
  SinPantalla sin_pantalla(1.0f, ImVec2(1376, 768));
  auto sala = sala_llena(true, 60, 512, 300, "hola, este es un mensaje comun de unas cuantas palabras");
  auto pantalla = pantalla_servidor();
  sin_pantalla.cuadro(pantalla, sala, ImVec2(900, 400));
  ui::Zonas zonas;
  const auto desde = std::chrono::steady_clock::now();
  for (int i = 0; i < kVueltas; ++i) {
    zonas.cambiadas(*ImGui::GetDrawData());
  }
  MESSAGE("zonas que cambian, servidor con 60 canales y 512 personas: "
          << std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - desde).count() / kVueltas
          << " us por cuadro");
}

TEST_CASE("banco de las pantallas" * doctest::skip()) {
  static constexpr int kCuadros = 1000;
  const auto medir = [](const std::function<void()>& cuadro) {
    for (int i = 0; i < 30; ++i) {
      cuadro();
    }
    const auto desde = std::chrono::steady_clock::now();
    for (int i = 0; i < kCuadros; ++i) {
      cuadro();
    }
    return std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - desde).count() / kCuadros;
  };
  for (const auto& [canales, personas] : {std::make_pair(6u, 10u), std::make_pair(60u, 512u)}) {
    SinPantalla sin_pantalla(1.0f, ImVec2(1376, 768));
    auto sala = sala_llena(true, canales, personas, 300, "hola, este es un mensaje comun de unas cuantas palabras");
    auto pantalla = pantalla_servidor();
    const double us = medir([&] { sin_pantalla.cuadro(pantalla, sala, ImVec2(900, 400)); });
    MESSAGE("servidor con " << canales << " canales y " << personas << " personas: " << us << " us por cuadro, "
                            << ImGui::GetDrawData()->TotalVtxCount << " vertices");
  }
  {
    using ventrik::cliente::kHastaQueLoActive;
    SinPantalla sin_pantalla(1.0f, ImVec2(1376, 768));
    auto sala = sala_llena(true, 60, 512, 300, "hola, este es un mensaje comun de unas cuantas palabras");
    auto pantalla = pantalla_servidor();
    pantalla.avisos.servidor.silenciado_hasta = kHastaQueLoActive;
    for (std::uint32_t canal = 1; canal <= 60; canal += 2) {
      ventrik::cliente::cambiar_canal(pantalla.avisos, canal, {kHastaQueLoActive, true, ventrik::cliente::Avisar::nada});
    }
    double us = medir([&] { sin_pantalla.cuadro(pantalla, sala, ImVec2(900, 400)); });
    MESSAGE("servidor silenciado, con 30 de sus 60 canales silenciados: " << us << " us por cuadro, "
                                                                           << ImGui::GetDrawData()->TotalVtxCount
                                                                           << " vertices");
    pantalla.abrir_avisos = true;
    us = medir([&] { sin_pantalla.cuadro(pantalla, sala, ImVec2(900, 400)); });
    MESSAGE("con el dialogo de avisos abierto y 30 canales en la lista: "
            << us << " us por cuadro, " << ImGui::GetDrawData()->TotalVtxCount << " vertices");
  }
  SinPantalla sin_pantalla(1.0f, ImVec2(1376, 768));
  ui::PantallaInicio pantalla;
  Guardados guardados;
  for (int i = 0; i < 10; ++i) {
    guardados.servidores.push_back({{0x7F000001u, static_cast<std::uint16_t>(7700 + i)}, {}, "Servidor", 0, {}, 0, {}});
  }
  const double us = medir([&] { sin_pantalla.cuadro(pantalla, guardados, ImVec2(900, 400)); });
  MESSAGE("inicio con 10 servidores: " << us << " us por cuadro, " << ImGui::GetDrawData()->TotalVtxCount
                                       << " vertices");
}

TEST_CASE("en Inicio, el clic derecho en una tarjeta silencia ese servidor y abre sus avisos sin conexión") {
  SinPantalla sin_pantalla;
  ui::PantallaInicio pantalla;
  Guardados guardados = muchos();
  guardados.servidores[0].avisos.canales = {{7, {0, true, ventrik::cliente::Avisar::nada}}};
  std::vector<ui::Pedido> pedidos;
  const auto cuadro = [&](ImVec2 donde, bool clic = false) {
    pedidos.push_back(sin_pantalla.cuadro(pantalla, guardados, donde, clic));
  };
  const auto tocar = [&](ImVec2 donde) {
    cuadro(donde);
    cuadro(donde, true);
    cuadro(donde);
  };
  const auto abrir_menu = [&] {
    pedidos.clear();
    sin_pantalla.usar_boton(1);
    tocar(ImVec2(200, 280));
    sin_pantalla.usar_boton(0);
    REQUIRE(hay_ventana_emergente());
  };

  const std::uint64_t antes = ventrik::cliente::ahora_ms();
  abrir_menu();
  cuadro(en_menu(2));
  cuadro(en_menu(2));
  tocar(en_menu(5));
  auto avisos = avisos_de(pedidos);
  REQUIRE(avisos);
  CHECK(avisos->servidor.silenciado_hasta == ventrik::cliente::kHastaQueLoActive);
  CHECK(avisos->servidor.silenciado_hasta > antes);
  CHECK(avisos->canales.size() == 1);

  abrir_menu();
  tocar(en_menu(3));
  CHECK_FALSE(avisos_de(pedidos));
  CHECK(hay_ventana_emergente());
  sin_pantalla.apretar(ImGuiKey_Escape);
  cuadro(ImVec2(5, 5));
  cuadro(ImVec2(5, 5));
  CHECK_FALSE(hay_ventana_emergente());

  abrir_menu();
  tocar(en_menu(1));
  cuadro(ImVec2(5, 5));
  REQUIRE(hay_ventana_emergente());
  CHECK(pantalla.avisos_de == guardados.servidores[0].direccion);
  pedidos.clear();
  tocar(en_dialogo(527, 177));
  avisos = avisos_de(pedidos);
  REQUIRE(avisos);
  CHECK(avisos->servidor.avisar == ventrik::cliente::Avisar::nada);
  CHECK(avisos->canales.size() == 1);
  const bool del_primero = std::all_of(pedidos.begin(), pedidos.end(),
                                       [](const ui::Pedido& pedido) { return !pedido.avisos || pedido.cual == 0; });
  CHECK(del_primero);
}

TEST_CASE("El diálogo de avisos entra en la pantalla y se desplaza aunque tenga los 60 canales con ajuste propio") {
  for (const auto& [escala, tamano] : {std::make_pair(1.0f, ImVec2(1100, 640)), std::make_pair(1.5f, ImVec2(1650, 960))}) {
    SinPantalla sin_pantalla(escala, tamano);
    auto sala = sala_llena(true, 60, 3, 5);
    auto pantalla = pantalla_servidor();
    for (std::uint32_t canal = 1; canal <= 60; ++canal) {
      ventrik::cliente::cambiar_canal(pantalla.avisos, canal, {0, true, ventrik::cliente::Avisar::todos});
    }
    pantalla.abrir_avisos = true;
    sin_pantalla.cuadro(pantalla, sala, ImVec2(5, 5));
    sin_pantalla.cuadro(pantalla, sala, ImVec2(5, 5));
    REQUIRE(hay_ventana_emergente());
    const ImGuiWindow& dialogo = *ImGui::GetCurrentContext()->OpenPopupStack.back().Window;
    CHECK(dialogo.Pos.y >= 0);
    CHECK(dialogo.Pos.y + dialogo.Size.y <= tamano.y);
    const ImVec2 lista = en_dialogo(dialogo.Size.x / 2, ui::px(360));
    for (int i = 0; i < 40; ++i) {
      sin_pantalla.rodar(-1);
      sin_pantalla.cuadro(pantalla, sala, lista);
    }
    CHECK(pantalla.avisos.canales.size() == 60);
  }
}

TEST_CASE("Listo cierra el diálogo de avisos, con canales propios o sin ninguno, y el fondo se oscurece de una vez") {
  for (const std::size_t propios : {0u, 1u}) {
    for (const ImVec2 tamano : {ImVec2(1376, 768), ImVec2(1024, 540)}) {
      SinPantalla sin_pantalla(1.0f, tamano);
      auto sala = sala_llena(true, 4, 3, 5);
      auto pantalla = pantalla_servidor();
      if (propios > 0) {
        pantalla.avisos.canales = {{4, {0, true, ventrik::cliente::Avisar::nada}}};
      }
      pantalla.abrir_avisos = true;
      sin_pantalla.cuadro(pantalla, sala, ImVec2(5, 5));
      REQUIRE(hay_ventana_emergente());
      CHECK(ImGui::GetCurrentContext()->DimBgRatio == 1.0f);
      sin_pantalla.cuadro(pantalla, sala, ImVec2(5, 5));
      const ImGuiWindow& dialogo = *ImGui::GetCurrentContext()->OpenPopupStack.back().Window;
      CHECK(dialogo.Pos.y + dialogo.Size.y <= tamano.y);
      const ImVec2 listo = en_dialogo(dialogo.Size.x - 40, dialogo.Size.y - 39);
      bool guarda = false;
      for (const bool clic : {false, true, false}) {
        guarda = sin_pantalla.cuadro(pantalla, sala, listo, clic).guardar || guarda;
      }
      CHECK_FALSE(hay_ventana_emergente());
      CHECK(guarda);
    }
  }
}

TEST_CASE("Los cuadros y su fondo oscuro aparecen y se van en el mismo dibujo, sin pasos intermedios") {
  for (const int como : {0, 1, 2}) {
    SinPantalla sin_pantalla(1.0f, ImVec2(1376, 768));
    auto sala = sala_llena(true, 4, 3, 5);
    auto pantalla = pantalla_servidor();
    const std::string_view nombre = como == 2 ? "##dialogo" : "##avisos";
    const auto abrir = [&] {
      if (como == 2) {
        pantalla.dialogo = ui::Dialogo::crear_texto;
        pantalla.abrir_dialogo = true;
      } else {
        pantalla.abrir_avisos = true;
      }
    };
    std::vector<std::pair<bool, bool>> vistos;
    const auto cuadro = [&](ImVec2 donde, bool clic = false) {
      sin_pantalla.cuadro(pantalla, sala, donde, clic);
      vistos.push_back(velo_y_ventana(nombre));
    };
    for (int vez = 0; vez < 2; ++vez) {
      abrir();
      for (int i = 0; i < 3; ++i) {
        cuadro(ImVec2(5, 5));
      }
      REQUIRE(vistos.back() == std::make_pair(true, true));
      if (como == 0) {
        const ImGuiWindow& dialogo = *ImGui::GetCurrentContext()->OpenPopupStack.back().Window;
        const ImVec2 listo = en_dialogo(dialogo.Size.x - 40, dialogo.Size.y - 39);
        cuadro(listo);
        cuadro(listo, true);
        cuadro(listo);
      } else {
        sin_pantalla.apretar(ImGuiKey_Escape);
        cuadro(ImVec2(5, 5));
      }
      for (int i = 0; i < 3; ++i) {
        cuadro(ImVec2(5, 5));
      }
      CHECK(vistos.back() == std::make_pair(false, false));
    }
    for (const auto& [velo, ventana] : vistos) {
      CHECK(velo == ventana);
    }
  }
}

TEST_CASE("En Rendimiento nada se anima: con el mouse quieto, ninguna pantalla, menú ni cuadro cambia solo") {
  SinPantalla sin_pantalla(1.0f, ImVec2(1376, 768));
  auto sala = sala_llena(true, 4, 3, 5);
  const ImVec2 quieto(5, 5);
  const auto preparar = [&](int cual, ui::PantallaServidor& pantalla) {
    const auto tocar = [&](ImVec2 donde) {
      sin_pantalla.cuadro(pantalla, sala, donde);
      sin_pantalla.cuadro(pantalla, sala, donde, true);
      sin_pantalla.cuadro(pantalla, sala, donde);
    };
    switch (cual) {
      case 1:
        pantalla.abrir_avisos = true;
        break;
      case 2:
        pantalla.dialogo = ui::Dialogo::crear_texto;
        pantalla.abrir_dialogo = true;
        break;
      case 3:
        tocar(ImVec2(150, 20));
        break;
      case 4:
        sin_pantalla.usar_boton(1);
        tocar(ImVec2(100, 192));
        sin_pantalla.usar_boton(0);
        break;
      default:
        break;
    }
  };
  for (int cual = 0; cual <= 4; ++cual) {
    auto pantalla = pantalla_servidor();
    sin_pantalla.cuadro(pantalla, sala, quieto);
    preparar(cual, pantalla);
    for (int i = 0; i < 3; ++i) {
      sin_pantalla.cuadro(pantalla, sala, quieto);
    }
    CHECK(hay_ventana_emergente() == (cual != 0));
    ui::Zonas zonas;
    zonas.cambiadas(*ImGui::GetDrawData());
    std::size_t cambios = 0;
    for (int i = 0; i < 90; ++i) {
      sin_pantalla.cuadro(pantalla, sala, quieto);
      cambios += zonas.cambiadas(*ImGui::GetDrawData()).size();
    }
    CHECK_MESSAGE(cambios == 0, "lo abierto número " << cual << " cambió solo con el tiempo");
    ImGui::GetCurrentContext()->OpenPopupStack.resize(0);
    pantalla.dialogo = ui::Dialogo::ninguno;
  }
}

TEST_CASE("Los menús aparecen enteros de una vez: el dibujo en que nacen ocultos pide otro, y después no se mueven") {
  SinPantalla sin_pantalla(1.0f, ImVec2(1376, 768));
  auto sala = sala_llena(false, 4, 3, 5);
  auto pantalla = pantalla_servidor();
  std::vector<std::pair<int, ImRect>> vistos;
  const auto cuadro = [&](ImVec2 donde, bool clic = false) {
    sin_pantalla.cuadro(pantalla, sala, donde, clic);
    const auto& pila = ImGui::GetCurrentContext()->OpenPopupStack;
    const ImGuiWindow* menu = pila.empty() ? nullptr : pila.back().Window;
    if (menu != nullptr && menu->Active) {
      CHECK((!menu->Hidden || ui::por_aparecer()));
      vistos.emplace_back(pila.Size, menu->Hidden ? ImRect() : menu->Rect());
    }
  };
  const auto revisar = [&] {
    for (std::size_t i = 1; i < vistos.size(); ++i) {
      const auto& [nivel, caja] = vistos[i];
      const auto& [nivel_antes, caja_antes] = vistos[i - 1];
      if (nivel == nivel_antes && caja_antes.GetWidth() > 0) {
        CHECK(caja.Min.x == caja_antes.Min.x);
        CHECK(caja.Min.y == caja_antes.Min.y);
        CHECK(caja.Max.x == caja_antes.Max.x);
        CHECK(caja.Max.y == caja_antes.Max.y);
      }
    }
    vistos.clear();
  };
  cuadro(ImVec2(5, 5));
  for (const ImVec2 nombre : {ImVec2(150, 20), ImVec2(150, 20)}) {
    cuadro(nombre);
    cuadro(nombre, true);
    for (int i = 0; i < 4; ++i) {
      cuadro(nombre);
    }
    for (int i = 0; i < 4; ++i) {
      cuadro(en_menu(2));
    }
    revisar();
    sin_pantalla.apretar(ImGuiKey_Escape);
    cuadro(ImVec2(5, 5));
    sin_pantalla.apretar(ImGuiKey_Escape);
    cuadro(ImVec2(5, 5));
    cuadro(ImVec2(5, 5));
    vistos.clear();
  }
  sin_pantalla.usar_boton(1);
  cuadro(ImVec2(100, 192));
  cuadro(ImVec2(100, 192), true);
  sin_pantalla.usar_boton(0);
  for (int i = 0; i < 4; ++i) {
    cuadro(ImVec2(130, 254));
  }
  revisar();
}

TEST_CASE("En el diálogo de avisos, Escape cierra primero el menú de \"Agregar canal\" y después el diálogo") {
  SinPantalla sin_pantalla(1.0f, ImVec2(1376, 768));
  auto sala = sala_llena(true, 4, 3, 5);
  auto pantalla = pantalla_servidor();
  pantalla.abrir_avisos = true;
  sin_pantalla.cuadro(pantalla, sala, ImVec2(5, 5));
  sin_pantalla.cuadro(pantalla, sala, ImVec2(5, 5));
  const ImVec2 agregar = en_dialogo(560, 314);
  sin_pantalla.cuadro(pantalla, sala, agregar);
  sin_pantalla.cuadro(pantalla, sala, agregar, true);
  sin_pantalla.cuadro(pantalla, sala, agregar);
  sin_pantalla.cuadro(pantalla, sala, ImVec2(5, 5));
  REQUIRE(ImGui::GetCurrentContext()->OpenPopupStack.Size == 2);
  sin_pantalla.apretar(ImGuiKey_Escape);
  sin_pantalla.cuadro(pantalla, sala, ImVec2(5, 5));
  sin_pantalla.cuadro(pantalla, sala, ImVec2(5, 5));
  CHECK(ImGui::GetCurrentContext()->OpenPopupStack.Size == 1);
  sin_pantalla.apretar(ImGuiKey_Escape);
  sin_pantalla.cuadro(pantalla, sala, ImVec2(5, 5));
  sin_pantalla.cuadro(pantalla, sala, ImVec2(5, 5));
  CHECK_FALSE(hay_ventana_emergente());
}

namespace {
ui::PantallaAjustes pantalla_ajustes() {
  ui::PantallaAjustes pantalla;
  pantalla.dispositivos = {{"Micrófono USB", "Micrófono de la cámara con un nombre muy largo que no entra"},
                           {"Auriculares", "Parlantes"}};
  pantalla.hay_bajar_otros = true;
  pantalla.personas = {"Sofi", "Meli", "Un nombre bastante largo, de 32"};
  pantalla.canales = {"General", "Partida 2"};
  return pantalla;
}

ui::PantallaAjustes pantalla_segura(bool con_maestra) {
  auto pantalla = pantalla_ajustes();
  pantalla.seccion = ui::Seccion::seguridad;
  pantalla.estado_identidad = ui::EstadoDeIdentidad::lista;
  pantalla.identidad = "CTBC-P44I-2FC4-QX7M";
  pantalla.con_maestra = con_maestra;
  return pantalla;
}

ui::PedidoAjustes bloqueo(SinPantalla& sin_pantalla, ui::PantallaAjustes& pantalla, const Guardados& guardados,
                          ImVec2 mouse, bool clic = false) {
  ui::PedidoAjustes pedido;
  sin_pantalla.cuadro([&] { pedido = ui::dibujar_bloqueo(pantalla, guardados); }, mouse, clic);
  return pedido;
}

}

TEST_CASE("Ajustes se dibuja sin errores en todas sus secciones, a cualquier tamaño y escala") {
  for (const auto& [escala, tamano] : {std::make_pair(1.0f, ImVec2(1100, 640)), std::make_pair(1.0f, ImVec2(1376, 768)),
                                       std::make_pair(1.5f, ImVec2(1650, 960))}) {
    SinPantalla sin_pantalla(escala, tamano);
    const Guardados guardados = muchos();
    for (std::size_t seccion = 0; seccion < ui::kSecciones; ++seccion) {
      auto pantalla = pantalla_ajustes();
      pantalla.seccion = static_cast<ui::Seccion>(seccion);
      pantalla.probando_microfono = seccion % 2 == 0;
      pantalla.nivel = 13;
      for (float y = 5; y < tamano.y; y += 61) {
        for (float x = 5; x < tamano.x; x += 97) {
          const auto pedido = sin_pantalla.cuadro(pantalla, guardados, ImVec2(x, y));
          CHECK_FALSE(pedido.guardados);
        }
      }
    }
  }
}

TEST_CASE("En Ajustes, el buscador salta a la sección del ajuste, una casilla lo cambia y Volver o Escape salen") {
  SinPantalla sin_pantalla(1.0f, ImVec2(1280, 900));
  Guardados guardados = muchos();
  auto pantalla = pantalla_ajustes();
  pantalla.idioma = ventrik::elegir_idioma("es");
  ui::poner(pantalla.buscar, "eco");
  sin_pantalla.cuadro(pantalla, guardados, ImVec2(5, 5));
  CHECK(pantalla.seccion == ui::Seccion::audio);
  CHECK(pantalla.coinciden[static_cast<std::size_t>(ui::Seccion::audio)]);
  CHECK_FALSE(pantalla.coinciden[static_cast<std::size_t>(ui::Seccion::general)]);
  ui::poner(pantalla.buscar, "");
  sin_pantalla.cuadro(pantalla, guardados, ImVec2(5, 5));
  CHECK(std::all_of(pantalla.coinciden.begin(), pantalla.coinciden.end(), [](bool si) { return si; }));

  pantalla.seccion = ui::Seccion::general;
  std::vector<ui::PedidoAjustes> pedidos;
  const auto tocar = [&](ImVec2 donde) {
    pedidos.clear();
    for (const bool clic : {false, true, false}) {
      pedidos.push_back(sin_pantalla.cuadro(pantalla, guardados, donde, clic));
    }
  };
  sin_pantalla.cuadro(pantalla, guardados, ImVec2(5, 5));
  tocar(ImVec2(305, 197));
  const auto cambiados = std::find_if(pedidos.begin(), pedidos.end(), [](const auto& pedido) { return pedido.guardados; });
  REQUIRE(cambiados != pedidos.end());
  CHECK(ventrik::cliente::ajuste_u8(*cambiados->guardados, ventrik::cliente::Ajuste::entrar_al_ultimo) == 0);
  tocar(ImVec2(305, 151));
  CHECK(std::any_of(pedidos.begin(), pedidos.end(), [](const auto& pedido) { return pedido.arrancar_con_windows == true; }));

  tocar(ImVec2(50, 27));
  CHECK(std::any_of(pedidos.begin(), pedidos.end(), [](const auto& pedido) { return pedido.volver; }));
  sin_pantalla.apretar(ImGuiKey_Escape);
  CHECK(sin_pantalla.cuadro(pantalla, guardados, ImVec2(5, 5)).volver);
}

TEST_CASE("En Ajustes, el Escape que cancela la tecla o cierra una lista no saca de la pantalla") {
  SinPantalla sin_pantalla(1.0f, ImVec2(1280, 900));
  const Guardados guardados = muchos();
  auto pantalla = pantalla_ajustes();
  pantalla.seccion = ui::Seccion::teclas;
  pantalla.eligiendo_tecla = true;
  sin_pantalla.cuadro(pantalla, guardados, ImVec2(5, 5));
  pantalla.eligiendo_tecla = false;
  sin_pantalla.apretar(ImGuiKey_Escape);
  CHECK_FALSE(sin_pantalla.cuadro(pantalla, guardados, ImVec2(5, 5)).volver);

  pantalla.seccion = ui::Seccion::general;
  sin_pantalla.cuadro(pantalla, guardados, ImVec2(5, 5));
  for (const bool clic : {false, true, false}) {
    sin_pantalla.cuadro(pantalla, guardados, ImVec2(350, 270), clic);
  }
  sin_pantalla.cuadro(pantalla, guardados, ImVec2(350, 270));
  REQUIRE(ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel));
  sin_pantalla.apretar(ImGuiKey_Escape);
  CHECK_FALSE(sin_pantalla.cuadro(pantalla, guardados, ImVec2(5, 5)).volver);
  sin_pantalla.cuadro(pantalla, guardados, ImVec2(5, 5));
  CHECK_FALSE(ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel));
  sin_pantalla.apretar(ImGuiKey_Escape);
  CHECK(sin_pantalla.cuadro(pantalla, guardados, ImVec2(5, 5)).volver);
}

TEST_CASE("En Ajustes, Agregar susurro suma uno y abre a quién; con cuatro ya no se puede") {
  SinPantalla sin_pantalla(1.0f, ImVec2(1280, 900));
  Guardados guardados = muchos();
  auto pantalla = pantalla_ajustes();
  pantalla.seccion = ui::Seccion::teclas;
  const auto tocar = [&](ImVec2 donde) {
    std::optional<Guardados> cambiados;
    for (const bool clic : {false, true, false}) {
      auto pedido = sin_pantalla.cuadro(pantalla, guardados, donde, clic);
      if (pedido.guardados) {
        cambiados = std::move(pedido.guardados);
      }
    }
    return cambiados;
  };
  sin_pantalla.cuadro(pantalla, guardados, ImVec2(5, 5));
  const auto agregado = tocar(ImVec2(1170, 328));
  REQUIRE(agregado);
  CHECK(ventrik::cliente::susurro_de(*agregado, 2));
  CHECK(pantalla.destinos_de == 2);
  guardados = *agregado;
  sin_pantalla.cuadro(pantalla, guardados, ImVec2(5, 5));
  CHECK(ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel));
  const auto quieta = [&] {
    ui::Zonas zonas;
    zonas.cambiadas(*ImGui::GetDrawData());
    std::size_t cambios = 0;
    for (int i = 0; i < 60; ++i) {
      sin_pantalla.cuadro(pantalla, guardados, ImVec2(5, 5));
      cambios += zonas.cambiadas(*ImGui::GetDrawData()).size();
    }
    return cambios == 0;
  };
  CHECK(quieta());
  sin_pantalla.apretar(ImGuiKey_Escape);
  sin_pantalla.cuadro(pantalla, guardados, ImVec2(5, 5));
  sin_pantalla.cuadro(pantalla, guardados, ImVec2(5, 5));
  CHECK_FALSE(ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel));
  for (const bool clic : {false, true, false}) {
    sin_pantalla.cuadro(pantalla, guardados, ImVec2(1190, 222), clic);
  }
  sin_pantalla.cuadro(pantalla, guardados, ImVec2(5, 5));
  CHECK(ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel));
  CHECK(quieta());
  sin_pantalla.apretar(ImGuiKey_Escape);
  sin_pantalla.cuadro(pantalla, guardados, ImVec2(5, 5));
  sin_pantalla.cuadro(pantalla, guardados, ImVec2(5, 5));
  ventrik::cliente::poner_susurro(guardados, 3, ventrik::cliente::Susurro{});
  sin_pantalla.cuadro(pantalla, guardados, ImVec2(5, 5));
  CHECK_FALSE(tocar(ImVec2(1170, 434)));
}

TEST_CASE("En Ajustes, las secciones que llegan más adelante no tienen controles") {
  SinPantalla sin_pantalla(1.0f, ImVec2(1280, 900));
  const Guardados guardados = muchos();
  for (const auto seccion : {ui::Seccion::apariencia, ui::Seccion::prestar, ui::Seccion::seguridad,
                             ui::Seccion::amigos, ui::Seccion::copias, ui::Seccion::acerca}) {
    auto pantalla = pantalla_ajustes();
    pantalla.seccion = seccion;
    for (float y = 70; y < 400; y += 23) {
      for (float x = 270; x < 1270; x += 47) {
        for (const bool clic : {false, true, false}) {
          const auto pedido = sin_pantalla.cuadro(pantalla, guardados, ImVec2(x, y), clic);
          CHECK_FALSE(pedido.guardados);
          CHECK_FALSE(pedido.probar_salida);
          CHECK_FALSE(pedido.elegir_tecla);
        }
      }
    }
    CHECK(pantalla.seccion == seccion);
  }
}

TEST_CASE("Ajustes no se anima con el mouse quieto") {
  SinPantalla sin_pantalla(1.0f, ImVec2(1376, 768));
  const Guardados guardados = muchos();
  for (std::size_t seccion = 0; seccion < ui::kSecciones; ++seccion) {
    auto pantalla = pantalla_ajustes();
    pantalla.seccion = static_cast<ui::Seccion>(seccion);
    for (int i = 0; i < 3; ++i) {
      sin_pantalla.cuadro(pantalla, guardados, ImVec2(5, 5));
    }
    ui::Zonas zonas;
    zonas.cambiadas(*ImGui::GetDrawData());
    std::size_t cambios = 0;
    for (int i = 0; i < 60; ++i) {
      sin_pantalla.cuadro(pantalla, guardados, ImVec2(5, 5));
      cambios += zonas.cambiadas(*ImGui::GetDrawData()).size();
    }
    CHECK_MESSAGE(cambios == 0, "la sección " << seccion << " cambió sola");
  }
}

TEST_CASE("banco de ajustes" * doctest::skip()) {
  SinPantalla sin_pantalla(1.0f, ImVec2(1376, 768));
  const Guardados guardados = muchos();
  for (const auto seccion : {ui::Seccion::general, ui::Seccion::audio, ui::Seccion::avisos, ui::Seccion::descargas}) {
    auto pantalla = pantalla_ajustes();
    pantalla.seccion = seccion;
    for (int i = 0; i < 30; ++i) {
      sin_pantalla.cuadro(pantalla, guardados, ImVec2(900, 400));
    }
    const auto desde = std::chrono::steady_clock::now();
    for (int i = 0; i < 1000; ++i) {
      sin_pantalla.cuadro(pantalla, guardados, ImVec2(900, 400));
    }
    MESSAGE("ajustes, sección " << static_cast<int>(seccion) << ": "
                                << std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - desde)
                                           .count() /
                                       1000
                                << " us por cuadro, " << ImGui::GetDrawData()->TotalVtxCount << " vertices");
  }
}

TEST_CASE("La pantalla de la contraseña maestra se dibuja sin errores a cualquier tamaño, al abrir y bloqueado") {
  for (const auto& [escala, tamano] : {std::make_pair(1.0f, ImVec2(1100, 640)), std::make_pair(1.0f, ImVec2(1376, 768)),
                                       std::make_pair(1.5f, ImVec2(1650, 960))}) {
    SinPantalla sin_pantalla(escala, tamano);
    const Guardados guardados = muchos();
    for (const bool conectado : {false, true}) {
      for (const bool calculando : {false, true}) {
        auto pantalla = pantalla_ajustes();
        pantalla.con_conexion = conectado;
        pantalla.calculando = calculando;
        pantalla.error_identidad = "La contraseña no es correcta.";
        for (float y = 5; y < tamano.y; y += 61) {
          for (float x = 5; x < tamano.x; x += 97) {
            const auto pedido = bloqueo(sin_pantalla, pantalla, guardados, ImVec2(x, y));
            CHECK_FALSE(pedido.desbloquear);
            CHECK_FALSE(pedido.guardados);
          }
        }
      }
    }
  }
}

TEST_CASE("En la pantalla de la contraseña maestra, Enter desbloquea solo con algo escrito") {
  SinPantalla sin_pantalla(1.0f, ImVec2(1376, 768));
  const Guardados guardados = muchos();
  auto pantalla = pantalla_ajustes();
  const auto desbloquea = [&] {
    bool desbloquear = false;
    for (int i = 0; i < 3; ++i) {
      desbloquear = bloqueo(sin_pantalla, pantalla, guardados, ImVec2(5, 5)).desbloquear || desbloquear;
    }
    return desbloquear;
  };
  pantalla.enfocar_contrasena = true;
  desbloquea();
  sin_pantalla.apretar(ImGuiKey_Enter);
  CHECK_FALSE(desbloquea());
  pantalla.enfocar_contrasena = true;
  desbloquea();
  sin_pantalla.teclear("secreta");
  desbloquea();
  sin_pantalla.apretar(ImGuiKey_Enter);
  CHECK(desbloquea());
  CHECK(std::string(pantalla.contrasena.data()) == "secreta");
}

TEST_CASE("Olvidar la contraseña maestra ofrece importar una copia o crear otra identidad, solo sin conexión") {
  for (const bool conectado : {false, true}) {
    SinPantalla sin_pantalla(1.0f, ImVec2(1376, 768));
    const Guardados guardados = muchos();
    auto pantalla = pantalla_ajustes();
    pantalla.con_conexion = conectado;
    bool importar = false;
    for (float y = 190; y < 600 && pantalla.dialogo_identidad == ui::DialogoIdentidad::ninguno; y += 12) {
      for (float x = 470; x < 910 && pantalla.dialogo_identidad == ui::DialogoIdentidad::ninguno; x += 20) {
        for (const bool clic : {false, true, false}) {
          const auto pedido = bloqueo(sin_pantalla, pantalla, guardados, ImVec2(x, y), clic);
          importar = importar || pedido.importar_identidad;
          CHECK_FALSE(pedido.desbloquear);
        }
      }
    }
    CHECK(importar == !conectado);
    CHECK((pantalla.dialogo_identidad == ui::DialogoIdentidad::crear) == !conectado);
  }
}

TEST_CASE("En Seguridad, Activar o Cambiar y Quitar abren su diálogo, y el bloqueo automático pide la contraseña maestra") {
  for (const bool con_maestra : {false, true}) {
    SinPantalla sin_pantalla(1.0f, ImVec2(1376, 768));
    const Guardados guardados = muchos();
    auto pantalla = pantalla_segura(con_maestra);
    std::vector<ui::DialogoIdentidad> abiertos;
    bool cambio = false;
    for (float y = 150; y < 262; y += 12) {
      for (float x = 1000; x < 1330; x += 14) {
        for (const bool clic : {false, true, false}) {
          cambio = sin_pantalla.cuadro(pantalla, guardados, ImVec2(x, y), clic).guardados.has_value() || cambio;
        }
        if (pantalla.dialogo_identidad == ui::DialogoIdentidad::ninguno) {
          continue;
        }
        if (std::find(abiertos.begin(), abiertos.end(), pantalla.dialogo_identidad) == abiertos.end()) {
          abiertos.push_back(pantalla.dialogo_identidad);
        }
        for (int i = 0; i < 4 && pantalla.dialogo_identidad != ui::DialogoIdentidad::ninguno; ++i) {
          sin_pantalla.apretar(ImGuiKey_Escape);
          sin_pantalla.cuadro(pantalla, guardados, ImVec2(5, 5));
          sin_pantalla.cuadro(pantalla, guardados, ImVec2(5, 5));
        }
        REQUIRE(pantalla.dialogo_identidad == ui::DialogoIdentidad::ninguno);
      }
    }
    std::sort(abiertos.begin(), abiertos.end());
    if (con_maestra) {
      CHECK(abiertos == std::vector<ui::DialogoIdentidad>{ui::DialogoIdentidad::cambiar, ui::DialogoIdentidad::quitar});
    } else {
      CHECK(abiertos == std::vector<ui::DialogoIdentidad>{ui::DialogoIdentidad::activar});
      CHECK_FALSE(cambio);
    }
  }
}

TEST_CASE("Los diálogos de la contraseña maestra se dibujan a cualquier tamaño y piden lo necesario") {
  for (const auto& [escala, tamano] : {std::make_pair(1.0f, ImVec2(1100, 640)), std::make_pair(1.5f, ImVec2(1650, 960))}) {
    SinPantalla sin_pantalla(escala, tamano);
    const Guardados guardados = muchos();
    for (const auto cual : {ui::DialogoIdentidad::activar, ui::DialogoIdentidad::cambiar, ui::DialogoIdentidad::quitar}) {
      for (const bool calculando : {false, true}) {
        auto pantalla = pantalla_segura(cual != ui::DialogoIdentidad::activar);
        pantalla.dialogo_identidad = cual;
        pantalla.abrir_dialogo_identidad = true;
        pantalla.calculando = calculando;
        pantalla.error_identidad = calculando ? "" : "La contraseña no es correcta.";
        for (int i = 0; i < 3; ++i) {
          CHECK_FALSE(sin_pantalla.cuadro(pantalla, guardados, ImVec2(5, 5)).confirmar_identidad);
        }
        CHECK(pantalla.dialogo_identidad == cual);
        for (int i = 0; i < 2; ++i) {
          sin_pantalla.apretar(ImGuiKey_Escape);
          sin_pantalla.cuadro(pantalla, guardados, ImVec2(5, 5));
          sin_pantalla.cuadro(pantalla, guardados, ImVec2(5, 5));
        }
        CHECK((pantalla.dialogo_identidad == ui::DialogoIdentidad::ninguno) == !calculando);
      }
    }
  }
  SinPantalla sin_pantalla(1.0f, ImVec2(1376, 768));
  const Guardados guardados = muchos();
  auto pantalla = pantalla_segura(true);
  const auto confirma = [&] {
    bool confirmar = false;
    for (int i = 0; i < 3; ++i) {
      confirmar = sin_pantalla.cuadro(pantalla, guardados, ImVec2(5, 5)).confirmar_identidad || confirmar;
    }
    return confirmar;
  };
  pantalla.dialogo_identidad = ui::DialogoIdentidad::quitar;
  pantalla.abrir_dialogo_identidad = true;
  confirma();
  sin_pantalla.apretar(ImGuiKey_Enter);
  CHECK_FALSE(confirma());
  pantalla.enfocar_contrasena = true;
  confirma();
  sin_pantalla.teclear("la de antes");
  confirma();
  sin_pantalla.apretar(ImGuiKey_Enter);
  CHECK(confirma());
  CHECK(std::string(pantalla.actual.data()) == "la de antes");
}

TEST_CASE("La fila de la llave: apagada sin Windows 10 (1903), Agregar llave la pide, y con la llave puesta no se exporta ni hay contraseña maestra") {
  SinPantalla sin_pantalla(1.0f, ImVec2(1376, 768));
  const Guardados guardados = muchos();
  for (const int caso : {0, 1, 2}) {
    CAPTURE(caso);
    auto pantalla = pantalla_segura(false);
    pantalla.llaves_posibles = caso != 0;
    pantalla.llaves = caso == 2 ? 2 : 0;
    bool agregar = false;
    bool exportar = false;
    bool dialogo = false;
    for (float y = 130; y < 420; y += 10) {
      for (float x = 900; x < 1340; x += 14) {
        for (const bool clic : {false, true, false}) {
          const auto pedido = sin_pantalla.cuadro(pantalla, guardados, ImVec2(x, y), clic);
          agregar = agregar || pedido.agregar_llave;
          exportar = exportar || pedido.exportar_identidad;
        }
        dialogo = dialogo || pantalla.dialogo_identidad != ui::DialogoIdentidad::ninguno;
        for (int i = 0; i < 4 && pantalla.dialogo_identidad != ui::DialogoIdentidad::ninguno; ++i) {
          sin_pantalla.apretar(ImGuiKey_Escape);
          sin_pantalla.cuadro(pantalla, guardados, ImVec2(5, 5));
          sin_pantalla.cuadro(pantalla, guardados, ImVec2(5, 5));
        }
      }
    }
    CHECK(agregar == (caso == 1));
    CHECK(exportar == (caso != 2));
    CHECK(dialogo == (caso != 2));
  }
}

TEST_CASE("El diálogo de la llave se dibuja a cualquier tamaño: Seguir pide una llave lista y Agregar otra tiene tope") {
  for (const auto& [escala, tamano] : {std::make_pair(1.0f, ImVec2(1100, 640)), std::make_pair(1.5f, ImVec2(1650, 960))}) {
    SinPantalla sin_pantalla(escala, tamano);
    const Guardados guardados = muchos();
    for (const std::size_t llaves : {std::size_t{0}, std::size_t{1}, ventrik::cliente::kMaximoLlaves}) {
      for (const bool calculando : {false, true}) {
        auto pantalla = pantalla_segura(false);
        pantalla.dialogo_identidad = ui::DialogoIdentidad::llave;
        pantalla.abrir_dialogo_identidad = true;
        pantalla.llaves_nuevas = llaves;
        pantalla.calculando = calculando;
        pantalla.error_identidad = calculando ? "" : std::string(200, 'e');
        for (int i = 0; i < 3; ++i) {
          sin_pantalla.cuadro(pantalla, guardados, ImVec2(5, 5));
        }
        CHECK(pantalla.dialogo_identidad == ui::DialogoIdentidad::llave);
      }
    }
  }
  SinPantalla sin_pantalla(1.0f, ImVec2(1376, 768));
  const Guardados guardados = muchos();
  for (const std::size_t llaves : {std::size_t{0}, std::size_t{1}, ventrik::cliente::kMaximoLlaves}) {
    for (const bool calculando : {false, true}) {
      CAPTURE(llaves);
      CAPTURE(calculando);
      auto pantalla = pantalla_segura(false);
      pantalla.llaves_nuevas = llaves;
      pantalla.calculando = calculando;
      bool confirmar = false;
      bool otra = false;
      bool cancelar = false;
      for (float y = 384; y < 560; y += 6) {
        for (float x = 468; x < 910; x += 10) {
          if (pantalla.dialogo_identidad == ui::DialogoIdentidad::ninguno) {
            pantalla.dialogo_identidad = ui::DialogoIdentidad::llave;
            pantalla.abrir_dialogo_identidad = true;
            sin_pantalla.cuadro(pantalla, guardados, ImVec2(5, 5));
          }
          for (const bool clic : {false, true, false}) {
            const auto pedido = sin_pantalla.cuadro(pantalla, guardados, ImVec2(x, y), clic);
            confirmar = confirmar || pedido.confirmar_identidad;
            otra = otra || pedido.agregar_llave;
            cancelar = cancelar || pedido.cancelar_identidad;
          }
        }
      }
      CHECK(confirmar == (!calculando && llaves > 0));
      CHECK(otra == (!calculando && llaves < ventrik::cliente::kMaximoLlaves));
      CHECK(cancelar == !calculando);
    }
  }
}

TEST_CASE("El diálogo de la llave no se anima con el mouse quieto") {
  SinPantalla sin_pantalla(1.0f, ImVec2(1376, 768));
  const Guardados guardados = muchos();
  for (const bool calculando : {false, true}) {
    auto pantalla = pantalla_segura(false);
    pantalla.dialogo_identidad = ui::DialogoIdentidad::llave;
    pantalla.abrir_dialogo_identidad = true;
    pantalla.llaves_nuevas = 1;
    pantalla.calculando = calculando;
    for (int i = 0; i < 3; ++i) {
      sin_pantalla.cuadro(pantalla, guardados, ImVec2(5, 5));
    }
    ui::Zonas zonas;
    zonas.cambiadas(*ImGui::GetDrawData());
    std::size_t cambios = 0;
    for (int i = 0; i < 60; ++i) {
      sin_pantalla.cuadro(pantalla, guardados, ImVec2(5, 5));
      cambios += zonas.cambiadas(*ImGui::GetDrawData()).size();
    }
    CHECK(cambios == 0);
  }
}

TEST_CASE("banco del diálogo de la llave" * doctest::skip()) {
  SinPantalla sin_pantalla(1.0f, ImVec2(1376, 768));
  const Guardados guardados = muchos();
  auto pantalla = pantalla_segura(false);
  pantalla.dialogo_identidad = ui::DialogoIdentidad::llave;
  pantalla.abrir_dialogo_identidad = true;
  pantalla.llaves_nuevas = 1;
  pantalla.llaves_posibles = true;
  for (int i = 0; i < 30; ++i) {
    sin_pantalla.cuadro(pantalla, guardados, ImVec2(900, 400));
  }
  const auto desde = std::chrono::steady_clock::now();
  for (int i = 0; i < 1000; ++i) {
    sin_pantalla.cuadro(pantalla, guardados, ImVec2(900, 400));
  }
  MESSAGE("diálogo de la llave: "
          << std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - desde).count() / 1000
          << " us por cuadro, " << ImGui::GetDrawData()->TotalVtxCount << " vertices");
}

TEST_CASE("Los avisos de seguridad se ven juntos a cualquier tamaño, esperan a otro diálogo y Entendido los borra") {
  for (const auto& [escala, tamano] : {std::make_pair(1.0f, ImVec2(1100, 640)), std::make_pair(1.0f, ImVec2(1376, 768)),
                                       std::make_pair(1.5f, ImVec2(1650, 960))}) {
    SinPantalla sin_pantalla(escala, tamano);
    auto sala = sala_llena(true, 4, 3, 5);
    auto pantalla = pantalla_servidor();
    pantalla.dialogo = ui::Dialogo::crear_texto;
    pantalla.abrir_dialogo = true;
    for (int i = 0; i < 30; ++i) {
      pantalla.seguridad.push_back("Persona con nombre largo 2 borr\xC3\xB3 el canal \xC2\xABtexto " + std::to_string(i) +
                                   "\xC2\xBB (27/10/2026 21:40).");
    }
    for (int i = 0; i < 3; ++i) {
      sin_pantalla.cuadro(pantalla, sala, ImVec2(5, 5));
    }
    CHECK(ImGui::GetCurrentContext()->OpenPopupStack.Size == 1);
    sin_pantalla.apretar(ImGuiKey_Escape);
    for (int i = 0; i < 3; ++i) {
      sin_pantalla.cuadro(pantalla, sala, ImVec2(5, 5));
    }
    CHECK(pantalla.dialogo == ui::Dialogo::ninguno);
    CHECK(hay_ventana_emergente());
    CHECK(pantalla.seguridad.size() == 30);
    for (float y = 5; y < tamano.y; y += 61) {
      sin_pantalla.cuadro(pantalla, sala, ImVec2(tamano.x / 2, y));
    }
    sin_pantalla.apretar(ImGuiKey_Enter);
    sin_pantalla.cuadro(pantalla, sala, ImVec2(5, 5));
    sin_pantalla.cuadro(pantalla, sala, ImVec2(5, 5));
    CHECK(pantalla.seguridad.empty());
    CHECK_FALSE(hay_ventana_emergente());
  }
}

TEST_CASE("El dueño hace admin con clic derecho y confirmación, y saca admin sin ella; los demás no tienen ese menú") {
  using ventrik::protocolo::Rol;
  for (const Rol mio : {Rol::dueno, Rol::admin}) {
    SinPantalla sin_pantalla(1.0f, ImVec2(1376, 768));
    Presentado presentado{1, mio, "Servidor", {{1, "General"}},
                          {{1, "Ana", 1}, {2, "Beto", 1}, {3, "Carla", 1, 0, Rol::admin}}};
    ventrik::cliente::Sala sala(presentado);
    sala.empezar();
    auto pantalla = pantalla_servidor();
    std::vector<ui::PedidoServidor> pedidos;
    const auto tocar = [&](ImVec2 donde, int boton = 0) {
      sin_pantalla.usar_boton(boton);
      for (const bool clic : {false, true, false}) {
        pedidos.push_back(sin_pantalla.cuadro(pantalla, sala, donde, clic));
      }
      sin_pantalla.usar_boton(0);
    };
    bool confirmo = false;
    for (float y = 100; y < 500; y += 6) {
      tocar(ImVec2(100, y), 1);
      if (hay_ventana_emergente()) {
        tocar(en_menu(0));
      }
      if (pantalla.dialogo == ui::Dialogo::admin) {
        CHECK(pantalla.id_dialogo == 2);
        const ImGuiWindow& dialogo = *ImGui::GetCurrentContext()->OpenPopupStack.back().Window;
        const ImVec2 desde = dialogo.Pos;
        const ImVec2 tamano = dialogo.Size;
        for (float x = desde.x + 20; x < desde.x + tamano.x && pantalla.dialogo == ui::Dialogo::admin; x += 8) {
          tocar(ImVec2(x, desde.y + tamano.y - 30));
        }
        confirmo = true;
      }
      for (int i = 0; i < 3 && hay_ventana_emergente(); ++i) {
        sin_pantalla.apretar(ImGuiKey_Escape);
        pedidos.push_back(sin_pantalla.cuadro(pantalla, sala, ImVec2(5, 5)));
        pedidos.push_back(sin_pantalla.cuadro(pantalla, sala, ImVec2(5, 5)));
      }
    }
    const auto nombrados = ordenes_de<NombrarAdmin>(pedidos);
    const auto hace = [&](std::uint32_t id, bool admin) {
      return std::any_of(nombrados.begin(), nombrados.end(),
                         [&](const NombrarAdmin& orden) { return orden.usuario == id && orden.admin == admin; });
    };
    CHECK(confirmo == (mio == Rol::dueno));
    CHECK(hace(2, true) == (mio == Rol::dueno));
    CHECK(hace(3, false) == (mio == Rol::dueno));
    CHECK(std::all_of(nombrados.begin(), nombrados.end(), [](const NombrarAdmin& orden) {
      return (orden.usuario == 2 && orden.admin) || (orden.usuario == 3 && !orden.admin);
    }));
  }
}

TEST_CASE("El dueño permite activar el segundo paso con clic derecho en una persona; los demás no tienen ese menú") {
  using ventrik::protocolo::Rol;
  for (const Rol mio : {Rol::dueno, Rol::admin}) {
    SinPantalla sin_pantalla(1.0f, ImVec2(1376, 768));
    Presentado presentado{1, mio, "Servidor", {{1, "General"}},
                          {{1, "Ana", 1}, {2, "Beto", 1}, {3, "Carla", 1, 0, Rol::admin}}};
    ventrik::cliente::Sala sala(presentado);
    sala.empezar();
    auto pantalla = pantalla_servidor();
    std::vector<ui::PedidoServidor> pedidos;
    const auto tocar = [&](ImVec2 donde, int boton = 0) {
      sin_pantalla.usar_boton(boton);
      for (const bool clic : {false, true, false}) {
        pedidos.push_back(sin_pantalla.cuadro(pantalla, sala, donde, clic));
      }
      sin_pantalla.usar_boton(0);
    };
    for (float y = 100; y < 500; y += 6) {
      tocar(ImVec2(100, y), 1);
      if (hay_ventana_emergente()) {
        tocar(en_menu(1));
      }
      for (int i = 0; i < 3 && hay_ventana_emergente(); ++i) {
        sin_pantalla.apretar(ImGuiKey_Escape);
        pedidos.push_back(sin_pantalla.cuadro(pantalla, sala, ImVec2(5, 5)));
        pedidos.push_back(sin_pantalla.cuadro(pantalla, sala, ImVec2(5, 5)));
      }
    }
    const auto permitidos = ordenes_de<ventrik::protocolo::PermitirSegundoPaso>(pedidos);
    CHECK(permitidos.empty() == (mio != Rol::dueno));
    CHECK(std::all_of(permitidos.begin(), permitidos.end(), [](const ventrik::protocolo::PermitirSegundoPaso& orden) {
      return orden.usuario == 2 || orden.usuario == 3;
    }));
    CHECK(ordenes_de<NombrarAdmin>(pedidos).empty());
  }
}

TEST_CASE("El ▾ del servidor del dueño libera un nombre: lo pide y lo manda, y sin un nombre válido no") {
  SinPantalla sin_pantalla(1.0f, ImVec2(1376, 768));
  auto sala = sala_llena(true, 4, 3, 5);
  auto pantalla = pantalla_servidor();
  std::vector<ui::PedidoServidor> pedidos;
  const auto cuadro = [&](ImVec2 donde, bool clic = false) {
    pedidos.push_back(sin_pantalla.cuadro(pantalla, sala, donde, clic));
  };
  const auto tocar = [&](ImVec2 donde) {
    cuadro(donde);
    cuadro(donde, true);
    cuadro(donde);
  };
  cuadro(ImVec2(5, 5));
  tocar(ImVec2(150, 20));
  tocar(ImVec2(100, 221));
  REQUIRE(pantalla.dialogo == ui::Dialogo::liberar);
  cuadro(ImVec2(5, 5));
  cuadro(ImVec2(5, 5));
  sin_pantalla.apretar(ImGuiKey_Enter);
  cuadro(ImVec2(5, 5));
  cuadro(ImVec2(5, 5));
  CHECK(pantalla.dialogo == ui::Dialogo::liberar);
  CHECK_FALSE(pantalla.error_dialogo.empty());
  cuadro(ImVec2(5, 5));
  sin_pantalla.teclear("Tano");
  cuadro(ImVec2(5, 5));
  sin_pantalla.apretar(ImGuiKey_Enter);
  cuadro(ImVec2(5, 5));
  cuadro(ImVec2(5, 5));
  CHECK(pantalla.dialogo == ui::Dialogo::ninguno);
  const auto liberados = ordenes_de<LiberarNombre>(pedidos);
  REQUIRE(liberados.size() == 1);
  CHECK(liberados[0].nombre == "Tano");

  auto invitado = sala_llena(false, 4, 3, 5);
  auto otra = pantalla_servidor();
  for (const ImVec2 donde : {ImVec2(150, 20), ImVec2(100, 221)}) {
    sin_pantalla.cuadro(otra, invitado, donde);
    sin_pantalla.cuadro(otra, invitado, donde, true);
    sin_pantalla.cuadro(otra, invitado, donde);
  }
  CHECK(otra.dialogo == ui::Dialogo::ninguno);
}

TEST_CASE("banco de los avisos de seguridad" * doctest::skip()) {
  SinPantalla sin_pantalla(1.0f, ImVec2(1376, 768));
  auto sala = sala_llena(true, 4, 3, 5);
  auto pantalla = pantalla_servidor();
  for (int i = 0; i < 5; ++i) {
    pantalla.seguridad.push_back("Persona con nombre largo 2 borr\xC3\xB3 el canal \xC2\xABtexto\xC2\xBB (27/10/2026 21:40).");
  }
  for (int i = 0; i < 30; ++i) {
    sin_pantalla.cuadro(pantalla, sala, ImVec2(600, 400));
  }
  const auto desde = std::chrono::steady_clock::now();
  for (int i = 0; i < 1000; ++i) {
    sin_pantalla.cuadro(pantalla, sala, ImVec2(600, 400));
  }
  MESSAGE("avisos de seguridad: "
          << std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - desde).count() / 1000
          << " us por cuadro, " << ImGui::GetDrawData()->TotalVtxCount << " vertices");
}

TEST_CASE("banco de la contraseña maestra" * doctest::skip()) {
  SinPantalla sin_pantalla(1.0f, ImVec2(1376, 768));
  const Guardados guardados = muchos();
  auto pantalla = pantalla_ajustes();
  for (int i = 0; i < 30; ++i) {
    bloqueo(sin_pantalla, pantalla, guardados, ImVec2(600, 400));
  }
  const auto desde = std::chrono::steady_clock::now();
  for (int i = 0; i < 1000; ++i) {
    bloqueo(sin_pantalla, pantalla, guardados, ImVec2(600, 400));
  }
  MESSAGE("contraseña maestra: "
          << std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - desde).count() / 1000
          << " us por cuadro, " << ImGui::GetDrawData()->TotalVtxCount << " vertices");
}

namespace {
ui::PedidoHostear hostear(SinPantalla& sin_pantalla, ui::PantallaHostear& pantalla, ImVec2 mouse, bool clic = false) {
  ui::PedidoHostear pedido;
  sin_pantalla.cuadro([&] { pedido = ui::dibujar_hostear(pantalla); }, mouse, clic);
  return pedido;
}

std::vector<ui::PedidoHostear> tocar_hostear(SinPantalla& sin_pantalla, ui::PantallaHostear& pantalla, ImVec2 donde) {
  std::vector<ui::PedidoHostear> pedidos;
  for (const bool clic : {false, true, false}) {
    pedidos.push_back(hostear(sin_pantalla, pantalla, donde, clic));
  }
  return pedidos;
}

bool vacio(const ui::PedidoHostear& pedido) {
  return !pedido.cerrar && !pedido.crear && !pedido.nombre && !pedido.contrasena && !pedido.seguridad &&
         !pedido.exportar && !pedido.importar && !pedido.cambiar_clave && !pedido.sacar_admin && !pedido.archivos &&
         !pedido.elegir_carpeta;
}

bool todos_vacios(const std::vector<ui::PedidoHostear>& pedidos) {
  return std::all_of(pedidos.begin(), pedidos.end(), vacio);
}

ui::PantallaHostear asistente_es() { return ui::asistente(ventrik::elegir_idioma("es")); }

ui::PantallaHostear configuracion_llena(bool en_esta_pc) {
  auto pantalla = ui::configuracion(ventrik::elegir_idioma("es"), "Mi servidor", en_esta_pc);
  pantalla.huella = "CTBC-P44I-2FC4-QX7M-AB3D-EFGH-JKLM-NPQR-STUV-WXYZ-2345-67AB-CD";
  pantalla.admins = {{"Sofi", "CTBC-P44I-2FC4-QX7M"}, {"Un nombre bastante largo, de 32", "AAAA-BBBB-CCCC-DDDD"}};
  for (int i = 0; i < 150; ++i) {
    pantalla.registro.push_back({"hoy 21:" + std::to_string(i % 60), "Tano borró #partidas con un nombre bastante largo"});
  }
  return pantalla;
}

std::size_t cambios_quieto(SinPantalla& sin_pantalla, ui::PantallaHostear& pantalla) {
  for (int i = 0; i < 3; ++i) {
    hostear(sin_pantalla, pantalla, ImVec2(5, 5));
  }
  ui::Zonas zonas;
  zonas.cambiadas(*ImGui::GetDrawData());
  std::size_t cambios = 0;
  for (int i = 0; i < 60; ++i) {
    hostear(sin_pantalla, pantalla, ImVec2(5, 5));
    cambios += zonas.cambiadas(*ImGui::GetDrawData()).size();
  }
  return cambios;
}

}

TEST_CASE("Hostear y la configuración del servidor se dibujan sin errores en cada paso, a cualquier tamaño y escala") {
  for (const auto& [escala, tamano] : {std::make_pair(1.0f, ImVec2(1100, 640)), std::make_pair(1.0f, ImVec2(1376, 768)),
                                       std::make_pair(1.5f, ImVec2(1650, 960))}) {
    SinPantalla sin_pantalla(escala, tamano);
    for (const bool configurando : {false, true}) {
      for (std::size_t paso = 0; paso < ui::kPasos; ++paso) {
        for (const bool ver_opciones : {false, true}) {
          if (ver_opciones && static_cast<ui::Paso>(paso) != ui::Paso::seguridad) {
            continue;
          }
          auto pantalla = configurando ? configuracion_llena(paso % 2 == 0) : asistente_es();
          pantalla.paso = static_cast<ui::Paso>(paso);
          pantalla.ver_opciones = ver_opciones;
          pantalla.xp = true;
          pantalla.limitado = paso % 2 == 1;
          pantalla.exportada = paso % 3 == 0;
          ventrik::elegir_nivel(pantalla.seguridad, ver_opciones ? ventrik::Nivel::maximo : ventrik::Nivel::reforzado);
          pantalla.error = std::string(300, 'e');
          pantalla.aviso = "Se guardó la identidad del servidor.";
          ui::poner(pantalla.nombre, "Un nombre bastante largo, de 32");
          pantalla.carpeta = paso % 2 == 0 ? std::string()
                                           : std::string("D:\\Una carpeta con un nombre bastante largo\\para ver si se corta");
          pantalla.revision.pendrive = pantalla.revision.sin_ntfs = pantalla.revision.onedrive = paso % 2 == 1;
          pantalla.antivirus = paso % 2 == 0 ? ventrik::protocolo::EstadoAntivirus::listo
                                             : ventrik::protocolo::EstadoAntivirus::sin_base_en_xp;
          pantalla.fecha_base_ms = 1761000000000;
          pantalla.version_antivirus = "1.4.6";
          pantalla.clamav_viejo = paso % 2 == 1;
          for (float y = 5; y < tamano.y; y += 61) {
            for (float x = 5; x < tamano.x; x += 97) {
              CHECK(vacio(hostear(sin_pantalla, pantalla, ImVec2(x, y))));
            }
          }
          sin_pantalla.rodar(-60);
          for (float y = 5; y < tamano.y; y += 61) {
            CHECK(vacio(hostear(sin_pantalla, pantalla, ImVec2(tamano.x / 2, y))));
          }
          CHECK(pantalla.paso == static_cast<ui::Paso>(paso));
        }
      }
    }
  }
}

TEST_CASE("Hostear y la configuración no se animan con el mouse quieto") {
  SinPantalla sin_pantalla(1.0f, ImVec2(1376, 768));
  for (const bool configurando : {false, true}) {
    for (std::size_t paso = 0; paso < 7; ++paso) {
      auto pantalla = configurando ? configuracion_llena(true) : asistente_es();
      pantalla.paso = static_cast<ui::Paso>(paso);
      pantalla.ver_opciones = true;
      CHECK_MESSAGE(cambios_quieto(sin_pantalla, pantalla) == 0, "el paso " << paso + 1 << " cambió solo");
    }
  }
}

TEST_CASE("banco de hostear" * doctest::skip()) {
  SinPantalla sin_pantalla(1.0f, ImVec2(1376, 768));
  const auto medir = [&](const std::string& nombre, ui::PantallaHostear& pantalla) {
    for (int i = 0; i < 30; ++i) {
      hostear(sin_pantalla, pantalla, ImVec2(900, 400));
    }
    const auto desde = std::chrono::steady_clock::now();
    for (int i = 0; i < 1000; ++i) {
      hostear(sin_pantalla, pantalla, ImVec2(900, 400));
    }
    MESSAGE(nombre << ": "
                   << std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - desde).count() / 1000
                   << " us por cuadro, " << ImGui::GetDrawData()->TotalVtxCount << " vertices");
  };
  for (const auto paso :
       {ui::Paso::nombre, ui::Paso::conexion, ui::Paso::seguridad, ui::Paso::chat, ui::Paso::revisar}) {
    auto pantalla = asistente_es();
    pantalla.paso = paso;
    medir("asistente, paso " + std::to_string(static_cast<int>(paso) + 1), pantalla);
  }
  auto opciones = asistente_es();
  opciones.paso = ui::Paso::seguridad;
  opciones.ver_opciones = true;
  ventrik::elegir_nivel(opciones.seguridad, ventrik::Nivel::reforzado);
  medir("asistente, paso 4 con las opciones abiertas", opciones);
  auto con_carpeta = asistente_es();
  con_carpeta.paso = ui::Paso::chat;
  ventrik::elegir_nivel(con_carpeta.seguridad, ventrik::Nivel::reforzado);
  con_carpeta.carpeta = "D:\\Archivos del servidor";
  con_carpeta.revision.pendrive = con_carpeta.revision.sin_ntfs = con_carpeta.revision.onedrive = true;
  con_carpeta.antivirus = ventrik::protocolo::EstadoAntivirus::listo;
  con_carpeta.fecha_base_ms = 1761000000000;
  medir("asistente, paso 5 con carpeta, avisos y ClamAV listo", con_carpeta);
  auto configuracion = configuracion_llena(true);
  configuracion.paso = ui::Paso::nombre;
  medir("configuracion, nombre y acceso", configuracion);
  configuracion.paso = ui::Paso::seguridad;
  medir("configuracion, seguridad con 2 admins y 150 entradas del registro", configuracion);
  configuracion.ver_opciones = true;
  medir("configuracion, seguridad con las opciones abiertas", configuracion);
  configuracion.cargando = true;
  medir("configuracion, seguridad cargando", configuracion);
  configuracion.cargando = false;
  ui::pedir_contrasenas(configuracion.dialogo, ui::PideContrasena::exportar, true);
  medir("configuracion, dialogo de exportar abierto", configuracion);
  configuracion.dialogo.cual = ui::PideContrasena::ninguna;
  configuracion.paso = ui::Paso::chat;
  configuracion.antivirus = ventrik::protocolo::EstadoAntivirus::listo;
  configuracion.version_antivirus = "1.4.6";
  configuracion.clamav_viejo = true;
  configuracion.carpeta = "C:\\Users\\Tano\\AppData\\Roaming\\Ventrik\\Servidores\\Casa\\archivos_ventrik";
  medir("configuracion, chat y archivos", configuracion);
}

TEST_CASE("El resumen de Chat y archivos dice el tamaño, el historial y el antivirus como en la captura") {
  const auto idioma = ventrik::elegir_idioma("es");
  const auto resumen = [&](ventrik::Nivel nivel, std::uint8_t tamano, std::uint8_t retencion, bool largo) {
    ventrik::Seguridad seguridad;
    ventrik::elegir_nivel(seguridad, nivel);
    ventrik::protocolo::ConfigDeArchivos archivos;
    archivos.tamano = tamano;
    archivos.retencion = retencion;
    return ui::resumen_de_archivos(idioma, seguridad, archivos, largo);
  };
  using ventrik::Nivel;
  CHECK(resumen(Nivel::reforzado, 2, 0, true) ==
        "500 MB por archivo \xc2\xb7 historial siempre \xc2\xb7 antivirus antes de publicar");
  CHECK(resumen(Nivel::reforzado, 2, 0, false) == "500 MB \xc2\xb7 siempre \xc2\xb7 antivirus");
  CHECK(resumen(Nivel::basico, 0, 2, true) == "25 MB por archivo \xc2\xb7 historial de 7 d\xc3\xad" "as \xc2\xb7 sin antivirus");
  CHECK(resumen(Nivel::basico, 0, 2, false) == "25 MB \xc2\xb7 7 d\xc3\xad" "as \xc2\xb7 sin antivirus");
  CHECK(resumen(Nivel::maximo, 3, 1, true) == "1 GB por archivo \xc2\xb7 sin historial \xc2\xb7 antivirus antes de publicar");
  CHECK(resumen(Nivel::reforzado, 4, 1, false) == "2 GB \xc2\xb7 30 d\xc3\xad" "as \xc2\xb7 antivirus");
}

TEST_CASE("En Hostear, el paso 5 cambia tamaño, historial, velocidad y antivirus sin pedir nada; Cambiar pide elegir la carpeta y De fábrica la borra") {
  SinPantalla sin_pantalla(1.0f, ImVec2(1280, 1300));
  auto pantalla = asistente_es();
  pantalla.paso = ui::Paso::chat;
  ventrik::elegir_nivel(pantalla.seguridad, ventrik::Nivel::reforzado);
  hostear(sin_pantalla, pantalla, ImVec2(5, 5));
  const auto elegir = [&](ImVec2 lista, int opcion) {
    auto pedidos = tocar_hostear(sin_pantalla, pantalla, lista);
    auto de_la_opcion =
        tocar_hostear(sin_pantalla, pantalla, ImVec2(lista.x, lista.y + 31 + 22 * static_cast<float>(opcion)));
    pedidos.insert(pedidos.end(), std::make_move_iterator(de_la_opcion.begin()),
                   std::make_move_iterator(de_la_opcion.end()));
    return pedidos;
  };
  const auto hay_carpeta = [](const std::vector<ui::PedidoHostear>& pedidos) {
    return std::any_of(pedidos.begin(), pedidos.end(), [](const ui::PedidoHostear& pedido) { return pedido.elegir_carpeta; });
  };
  using ventrik::Nivel;
  using ventrik::Opcion;
  using ventrik::protocolo::SiNoSePuedeAnalizar;
  CHECK(todos_vacios(elegir(ImVec2(500, 240), 4)));
  CHECK(pantalla.archivos.tamano == 4);
  CHECK(todos_vacios(elegir(ImVec2(1000, 240), 1)));
  CHECK(pantalla.archivos.retencion == 1);
  CHECK(todos_vacios(elegir(ImVec2(500, 400), 3)));
  CHECK(pantalla.archivos.velocidad == 3);
  CHECK(todos_vacios(elegir(ImVec2(1000, 530), 1)));
  CHECK(pantalla.archivos.si_no_se_puede == SiNoSePuedeAnalizar::publicar_sin_analizar);
  CHECK(todos_vacios(elegir(ImVec2(500, 653), 1)));
  CHECK(pantalla.seguridad.opciones[Opcion::rechazar_comprimidos] == 1);
  CHECK(pantalla.seguridad.nivel == Nivel::personalizado);
  CHECK(todos_vacios(elegir(ImVec2(500, 653), 0)));
  CHECK(pantalla.seguridad.opciones[Opcion::rechazar_comprimidos] == 0);
  CHECK(pantalla.seguridad.nivel == Nivel::reforzado);
  CHECK(todos_vacios(tocar_hostear(sin_pantalla, pantalla, ImVec2(351, 467))));
  CHECK(pantalla.seguridad.opciones[Opcion::antivirus] == 0);
  CHECK(pantalla.seguridad.nivel == Nivel::personalizado);
  CHECK(todos_vacios(elegir(ImVec2(1000, 530), 0)));
  CHECK(pantalla.archivos.si_no_se_puede == SiNoSePuedeAnalizar::publicar_sin_analizar);
  CHECK(todos_vacios(tocar_hostear(sin_pantalla, pantalla, ImVec2(351, 467))));
  CHECK(pantalla.seguridad.opciones[Opcion::antivirus] == 1);
  CHECK(pantalla.seguridad.nivel == Nivel::reforzado);
  CHECK(hay_carpeta(tocar_hostear(sin_pantalla, pantalla, ImVec2(1200, 313))));
  pantalla.carpeta = "D:\\Juegos";
  pantalla.revision.pendrive = true;
  hostear(sin_pantalla, pantalla, ImVec2(5, 5));
  CHECK_FALSE(hay_carpeta(tocar_hostear(sin_pantalla, pantalla, ImVec2(1110, 313))));
  CHECK(pantalla.carpeta.empty());
  CHECK_FALSE(pantalla.revision.pendrive);
}

TEST_CASE("En la configuración del servidor, Chat y archivos manda en vivo los cambios de archivos y del antivirus, y la carpeta no se cambia") {
  SinPantalla sin_pantalla(1.0f, ImVec2(1280, 1300));
  auto pantalla = configuracion_llena(true);
  pantalla.paso = ui::Paso::chat;
  ventrik::elegir_nivel(pantalla.seguridad, ventrik::Nivel::reforzado);
  hostear(sin_pantalla, pantalla, ImVec2(5, 5));
  const auto elegir = [&](ImVec2 lista, int opcion) {
    auto pedidos = tocar_hostear(sin_pantalla, pantalla, lista);
    auto de_la_opcion =
        tocar_hostear(sin_pantalla, pantalla, ImVec2(lista.x, lista.y + 31 + 22 * static_cast<float>(opcion)));
    pedidos.insert(pedidos.end(), std::make_move_iterator(de_la_opcion.begin()),
                   std::make_move_iterator(de_la_opcion.end()));
    return pedidos;
  };
  const auto archivos_de = [](const std::vector<ui::PedidoHostear>& pedidos) {
    std::optional<ventrik::protocolo::ConfigDeArchivos> ultimo;
    for (const auto& pedido : pedidos) {
      if (pedido.archivos) {
        ultimo = pedido.archivos;
      }
    }
    return ultimo;
  };
  const auto seguridad_de = [](const std::vector<ui::PedidoHostear>& pedidos) {
    std::optional<ventrik::Seguridad> ultima;
    for (const auto& pedido : pedidos) {
      if (pedido.seguridad) {
        ultima = pedido.seguridad;
      }
    }
    return ultima;
  };
  const auto tamano = archivos_de(elegir(ImVec2(500, 213), 0));
  REQUIRE(tamano);
  CHECK(tamano->tamano == 0);
  CHECK(pantalla.archivos.tamano == 0);
  const auto velocidad = archivos_de(elegir(ImVec2(500, 374), 5));
  REQUIRE(velocidad);
  CHECK(velocidad->velocidad == 5);
  CHECK(velocidad->tamano == 0);
  CHECK_FALSE(archivos_de(elegir(ImVec2(500, 374), 5)));
  const auto comprimidos = seguridad_de(elegir(ImVec2(500, 627), 1));
  REQUIRE(comprimidos);
  CHECK(comprimidos->opciones[ventrik::Opcion::rechazar_comprimidos] == 1);
  const auto antivirus = seguridad_de(tocar_hostear(sin_pantalla, pantalla, ImVec2(351, 441)));
  REQUIRE(antivirus);
  CHECK(antivirus->opciones[ventrik::Opcion::antivirus] == 0);
  const auto donde_estaria_cambiar = tocar_hostear(sin_pantalla, pantalla, ImVec2(1200, 287));
  CHECK(std::none_of(donde_estaria_cambiar.begin(), donde_estaria_cambiar.end(),
                     [](const ui::PedidoHostear& pedido) { return pedido.elegir_carpeta; }));
  pantalla.cargando_archivos = true;
  hostear(sin_pantalla, pantalla, ImVec2(5, 5));
  CHECK_FALSE(archivos_de(elegir(ImVec2(500, 213), 2)));
  CHECK(pantalla.archivos.tamano == 0);
}

TEST_CASE("En Hostear, Siguiente y Atrás recorren los pasos con clic, Dejar el resto lleva a Revisar y la lista salta a cualquiera") {
  SinPantalla sin_pantalla(1.0f, ImVec2(1280, 1300));
  auto pantalla = asistente_es();
  const auto tocar = [&](ImVec2 donde) { CHECK(todos_vacios(tocar_hostear(sin_pantalla, pantalla, donde))); };
  const auto en_lista = [](int paso) { return ImVec2(150, 113 + 53 * static_cast<float>(paso)); };
  hostear(sin_pantalla, pantalla, ImVec2(5, 5));
  tocar(ImVec2(1170, 453));
  CHECK(pantalla.paso == ui::Paso::conexion);
  tocar(ImVec2(350, 728));
  CHECK(pantalla.paso == ui::Paso::nombre);
  tocar(ImVec2(1170, 453));
  tocar(ImVec2(1150, 728));
  CHECK(pantalla.paso == ui::Paso::capacidad);
  tocar(ImVec2(350, 436));
  CHECK(pantalla.paso == ui::Paso::conexion);
  tocar(en_lista(5));
  CHECK(pantalla.paso == ui::Paso::pantallas);
  tocar(ImVec2(1155, 436));
  CHECK(pantalla.paso == ui::Paso::revisar);
  tocar(ImVec2(350, 850));
  CHECK(pantalla.paso == ui::Paso::pantallas);
  tocar(en_lista(0));
  CHECK(pantalla.paso == ui::Paso::nombre);
  tocar(ImVec2(940, 453));
  CHECK(pantalla.paso == ui::Paso::revisar);
  tocar(ImVec2(1208, 242 + 53 * 3));
  CHECK(pantalla.paso == ui::Paso::seguridad);
  tocar(en_lista(7));
  CHECK(pantalla.paso == ui::Paso::seguridad);
  tocar(en_lista(6));
  CHECK(pantalla.paso == ui::Paso::revisar);

  const auto cierra = [&](const std::vector<ui::PedidoHostear>& pedidos) {
    return std::any_of(pedidos.begin(), pedidos.end(), [](const ui::PedidoHostear& pedido) { return pedido.cerrar; });
  };
  CHECK(cierra(tocar_hostear(sin_pantalla, pantalla, ImVec2(60, 27))));
  sin_pantalla.apretar(ImGuiKey_Escape);
  CHECK(hostear(sin_pantalla, pantalla, ImVec2(5, 5)).cerrar);
  pantalla.paso = ui::Paso::nombre;
  hostear(sin_pantalla, pantalla, ImVec2(5, 5));
  CHECK(cierra(tocar_hostear(sin_pantalla, pantalla, ImVec2(350, 453))));
}

TEST_CASE("En Hostear, elegir un nivel trae sus opciones y tocar una opción de otro nivel pasa a Personalizado") {
  using ventrik::Nivel;
  using ventrik::Opcion;
  for (const bool configurando : {false, true}) {
    SinPantalla sin_pantalla(1.0f, ImVec2(1280, 1300));
    auto pantalla = configurando ? configuracion_llena(true) : asistente_es();
    pantalla.paso = ui::Paso::seguridad;
    const float arriba = configurando ? 26.0f : 0.0f;
    const auto pedida = [&](const std::vector<ui::PedidoHostear>& pedidos) {
      std::optional<ventrik::Seguridad> seguridad;
      for (const auto& pedido : pedidos) {
        CHECK_FALSE(pedido.crear);
        if (pedido.seguridad) {
          seguridad = pedido.seguridad;
        }
      }
      return seguridad;
    };
    const auto tocar = [&](float x, float y) { return pedida(tocar_hostear(sin_pantalla, pantalla, ImVec2(x, y - arriba))); };
    hostear(sin_pantalla, pantalla, ImVec2(5, 5));
    auto seguridad = tocar(670, 260);
    CHECK(pantalla.seguridad.nivel == Nivel::reforzado);
    CHECK(pantalla.seguridad.opciones == ventrik::opciones_de(Nivel::reforzado));
    CHECK(seguridad.has_value() == configurando);
    CHECK_FALSE(tocar(670, 260));
    tocar(600, 350);
    REQUIRE(pantalla.ver_opciones);
    seguridad = tocar(351, 840);
    CHECK(pantalla.seguridad.nivel == Nivel::personalizado);
    CHECK(pantalla.seguridad.opciones[Opcion::voz_fija] == 1);
    CHECK(pantalla.seguridad.opciones[Opcion::antivirus] == 1);
    CHECK(seguridad.has_value() == configurando);
    if (seguridad) {
      CHECK(seguridad->nivel == Nivel::personalizado);
      CHECK(seguridad->opciones == pantalla.seguridad.opciones);
    }
    tocar(351, 840);
    CHECK(pantalla.seguridad.nivel == Nivel::reforzado);
    tocar(351, 720);
    CHECK(pantalla.seguridad.opciones[Opcion::historial_cifrado] == 0);
    CHECK(pantalla.seguridad.nivel == Nivel::personalizado);
    tocar(440, 260);
    CHECK(pantalla.seguridad.nivel == Nivel::basico);
    CHECK(pantalla.seguridad.opciones == ventrik::Opciones{});
    tocar(1130, 260);
    CHECK(pantalla.seguridad.nivel == Nivel::personalizado);
    CHECK(pantalla.seguridad.opciones == ventrik::Opciones{});
  }
}

TEST_CASE("En Hostear, lo que llega en otras etapas está apagado y no hace nada") {
  SinPantalla sin_pantalla(1.0f, ImVec2(1280, 1300));
  auto pantalla = asistente_es();
  const auto tocar = [&](ImVec2 donde) { CHECK(todos_vacios(tocar_hostear(sin_pantalla, pantalla, donde))); };
  hostear(sin_pantalla, pantalla, ImVec2(5, 5));
  tocar(ImVec2(338, 323));
  tocar(ImVec2(150, 484));
  CHECK(pantalla.paso == ui::Paso::nombre);

  pantalla.paso = ui::Paso::seguridad;
  ventrik::elegir_nivel(pantalla.seguridad, ventrik::Nivel::reforzado);
  const ventrik::Seguridad antes = pantalla.seguridad;
  hostear(sin_pantalla, pantalla, ImVec2(5, 5));
  tocar(ImVec2(1183, 511));
  pantalla.ver_opciones = true;
  hostear(sin_pantalla, pantalla, ImVec2(5, 5));
  for (const float y : {880.0f, 920.0f, 960.0f, 1000.0f}) {
    tocar(ImVec2(351, y));
  }
  tocar(ImVec2(560, 607));
  hostear(sin_pantalla, pantalla, ImVec2(5, 5));
  CHECK_FALSE(hay_ventana_emergente());
  CHECK(pantalla.seguridad.nivel == antes.nivel);
  CHECK(pantalla.seguridad.opciones == antes.opciones);

  pantalla.paso = ui::Paso::revisar;
  hostear(sin_pantalla, pantalla, ImVec2(5, 5));
  for (const float y : {647.0f, 693.0f}) {
    tocar(ImVec2(338, y));
  }
  for (const auto paso : {ui::Paso::capacidad, ui::Paso::pantallas}) {
    pantalla.paso = paso;
    for (float y = 185; y < 380; y += 23) {
      for (float x = 320; x < 1260; x += 71) {
        tocar(ImVec2(x, y));
      }
    }
    CHECK(pantalla.paso == paso);
  }
}

TEST_CASE("En Hostear, Iniciar servidor pide crear con lo escrito y borra las contraseñas") {
  SinPantalla sin_pantalla(1.0f, ImVec2(1280, 1300));
  auto pantalla = asistente_es();
  const auto tocar = [&](ImVec2 donde) { return tocar_hostear(sin_pantalla, pantalla, donde); };
  const auto escribir_en_campo = [&](ImVec2 donde, std::string texto) {
    tocar(donde);
    sin_pantalla.apretar(ImGuiKey_A, true);
    hostear(sin_pantalla, pantalla, donde);
    hostear(sin_pantalla, pantalla, donde);
    sin_pantalla.teclear(std::move(texto));
    for (int i = 0; i < 3; ++i) {
      hostear(sin_pantalla, pantalla, donde);
    }
  };
  hostear(sin_pantalla, pantalla, ImVec2(5, 5));
  escribir_en_campo(ImVec2(550, 247), "Casa de Tano");
  escribir_en_campo(ImVec2(1000, 247), "secreta1");
  CHECK(std::string(pantalla.nombre.data()) == "Casa de Tano");
  tocar(ImVec2(150, 272));
  tocar(ImVec2(670, 260));
  escribir_en_campo(ImVec2(550, 424), "arranque1");
  escribir_en_campo(ImVec2(1015, 424), "arranque1");
  tocar(ImVec2(150, 431));
  REQUIRE(pantalla.paso == ui::Paso::revisar);
  std::optional<ui::Creacion> creacion;
  for (auto& pedido : tocar(ImVec2(1188, 850))) {
    if (pedido.crear) {
      creacion = std::move(pedido.crear);
    }
  }
  REQUIRE(creacion);
  CHECK(creacion->nombre == "Casa de Tano");
  CHECK(std::string(ventrik::cifrado::texto_de(creacion->contrasena)) == "secreta1");
  CHECK(std::string(ventrik::cifrado::texto_de(creacion->arranque)) == "arranque1");
  CHECK(creacion->seguridad.nivel == ventrik::Nivel::reforzado);
  for (const ui::Campo* campo : {&pantalla.contrasena, &pantalla.arranque, &pantalla.repetir}) {
    CHECK(std::all_of(campo->begin(), campo->end(), [](char c) { return c == '\0'; }));
  }

  const auto sin_crear = [&](ui::Paso donde_queda) {
    pantalla.paso = ui::Paso::revisar;
    pantalla.error.clear();
    hostear(sin_pantalla, pantalla, ImVec2(5, 5));
    const auto pedidos = tocar(ImVec2(1188, 850));
    CHECK(std::none_of(pedidos.begin(), pedidos.end(), [](const ui::PedidoHostear& pedido) { return pedido.crear.has_value(); }));
    CHECK(pantalla.paso == donde_queda);
    CHECK_FALSE(pantalla.error.empty());
  };
  ui::poner(pantalla.arranque, "arranque1");
  ui::poner(pantalla.repetir, "otra cosa");
  sin_crear(ui::Paso::seguridad);
  ui::poner(pantalla.arranque, "corta");
  ui::poner(pantalla.repetir, "corta");
  sin_crear(ui::Paso::seguridad);
  ui::poner(pantalla.nombre, " Casa");
  sin_crear(ui::Paso::nombre);
  ui::poner(pantalla.nombre, "Casa");
  ventrik::elegir_nivel(pantalla.seguridad, ventrik::Nivel::basico);
  pantalla.paso = ui::Paso::revisar;
  pantalla.error.clear();
  hostear(sin_pantalla, pantalla, ImVec2(5, 5));
  creacion.reset();
  for (auto& pedido : tocar(ImVec2(1188, 850))) {
    if (pedido.crear) {
      creacion = std::move(pedido.crear);
    }
  }
  REQUIRE(creacion);
  CHECK(creacion->arranque.size() == 0);
  CHECK(creacion->contrasena.size() == 0);
}

TEST_CASE("En la configuración del servidor, el nombre, la contraseña y el nivel salen en el pedido al cambiarlos") {
  SinPantalla sin_pantalla(1.0f, ImVec2(1280, 1300));
  auto pantalla = configuracion_llena(true);
  std::vector<ui::PedidoHostear> pedidos;
  const auto cuadro = [&](ImVec2 donde = ImVec2(5, 5), bool clic = false) {
    pedidos.push_back(hostear(sin_pantalla, pantalla, donde, clic));
  };
  const auto tocar = [&](ImVec2 donde) {
    pedidos.clear();
    for (const bool clic : {false, true, false}) {
      cuadro(donde, clic);
    }
  };
  const auto hay = [&](auto&& condicion) { return std::any_of(pedidos.begin(), pedidos.end(), condicion); };
  const auto escribir_nombre = [&](std::string texto) {
    const ImVec2 nombre(550, 221);
    tocar(nombre);
    sin_pantalla.apretar(ImGuiKey_A, true);
    cuadro(nombre);
    cuadro(nombre);
    sin_pantalla.teclear(std::move(texto));
    for (int i = 0; i < 3; ++i) {
      cuadro(nombre);
    }
    sin_pantalla.apretar(ImGuiKey_Enter);
    cuadro(nombre);
    cuadro(nombre);
  };
  cuadro();
  escribir_nombre("Nuevo nombre");
  CHECK(hay([](const ui::PedidoHostear& pedido) { return pedido.nombre == std::optional<std::string>("Nuevo nombre"); }));
  CHECK(pantalla.error.empty());
  pedidos.clear();
  escribir_nombre(" mal");
  CHECK_FALSE(hay([](const ui::PedidoHostear& pedido) { return pedido.nombre.has_value(); }));
  CHECK_FALSE(pantalla.error.empty());

  tocar(ImVec2(940, 221));
  sin_pantalla.teclear("nueva123");
  for (int i = 0; i < 3; ++i) {
    cuadro(ImVec2(940, 221));
  }
  tocar(ImVec2(1172, 221));
  const auto con_contrasena = std::find_if(pedidos.begin(), pedidos.end(),
                                           [](const ui::PedidoHostear& pedido) { return pedido.contrasena.has_value(); });
  REQUIRE(con_contrasena != pedidos.end());
  CHECK(std::string(ventrik::cifrado::texto_de(*con_contrasena->contrasena)) == "nueva123");
  CHECK(pantalla.contrasena[0] == '\0');

  pantalla.paso = ui::Paso::seguridad;
  cuadro();
  tocar(ImVec2(900, 233));
  CHECK(hay([](const ui::PedidoHostear& pedido) {
    return pedido.seguridad && pedido.seguridad->nivel == ventrik::Nivel::maximo;
  }));
  tocar(ImVec2(900, 233));
  CHECK_FALSE(hay([](const ui::PedidoHostear& pedido) { return pedido.seguridad.has_value(); }));
  tocar(ImVec2(920, 388));
  CHECK(hay([](const ui::PedidoHostear& pedido) { return pedido.exportar; }));
  tocar(ImVec2(1072, 388));
  CHECK(hay([](const ui::PedidoHostear& pedido) { return pedido.importar; }));
  tocar(ImVec2(1183, 388));
  CHECK(hay([](const ui::PedidoHostear& pedido) { return pedido.cambiar_clave; }));
  tocar(ImVec2(1193, 609));
  CHECK(hay([](const ui::PedidoHostear& pedido) { return pedido.sacar_admin == std::optional<std::size_t>(1); }));

  pantalla = configuracion_llena(false);
  pantalla.paso = ui::Paso::seguridad;
  cuadro();
  for (const float x : {920.0f, 1072.0f, 1183.0f}) {
    tocar(ImVec2(x, 388));
    CHECK(todos_vacios(pedidos));
  }
}

TEST_CASE("En Inicio, Hostear un servidor pide el asistente y la tarjeta de Mi servidor pide iniciar, detener y configurar") {
  SinPantalla sin_pantalla;
  ui::PantallaInicio pantalla;
  pantalla.mis_servidores = {{"Mi servidor", 7700, false}, {"Otro mío", 7701, true}};
  const Guardados guardados{};
  recorrer(sin_pantalla, pantalla, guardados);
  const auto tocar = [&](ImVec2 donde) {
    ui::Pedido elegido;
    for (const bool clic : {false, true, false}) {
      const ui::Pedido pedido = sin_pantalla.cuadro(pantalla, guardados, donde, clic);
      if (pedido.accion != ui::Accion::ninguna) {
        elegido = pedido;
      }
    }
    return std::make_pair(elegido.accion, elegido.cual);
  };
  CHECK(tocar(ImVec2(860, 129)).first == ui::Accion::hostear);
  CHECK(tocar(ImVec2(150, 350)) == std::make_pair(ui::Accion::iniciar_mio, std::size_t{0}));
  CHECK(tocar(ImVec2(410, 350)) == std::make_pair(ui::Accion::configurar_mio, std::size_t{0}));
  CHECK(tocar(ImVec2(600, 350)) == std::make_pair(ui::Accion::iniciar_mio, std::size_t{1}));
  CHECK(tocar(ImVec2(786, 350)) == std::make_pair(ui::Accion::detener_mio, std::size_t{1}));
  CHECK(tocar(ImVec2(862, 350)) == std::make_pair(ui::Accion::configurar_mio, std::size_t{1}));
  ui::poner(pantalla.buscar, "otro");
  sin_pantalla.cuadro(pantalla, guardados, ImVec2(5, 5));
  CHECK(tocar(ImVec2(410, 350)) == std::make_pair(ui::Accion::configurar_mio, std::size_t{1}));
}

TEST_CASE("El ▾ del servidor abre la configuración solo para el dueño") {
  for (const bool dueno : {true, false}) {
    SinPantalla sin_pantalla(1.0f, ImVec2(1376, 768));
    auto sala = sala_llena(dueno, 4, 3, 5);
    auto pantalla = pantalla_servidor();
    bool configurar = false;
    const auto tocar = [&](ImVec2 donde) {
      for (const bool clic : {false, true, false}) {
        configurar = sin_pantalla.cuadro(pantalla, sala, donde, clic).configurar || configurar;
      }
    };
    sin_pantalla.cuadro(pantalla, sala, ImVec2(5, 5));
    tocar(ImVec2(150, 20));
    REQUIRE(hay_ventana_emergente());
    tocar(ImVec2(100, 192));
    CHECK(configurar == dueno);
  }
}

TEST_CASE("Los diálogos de Hostear se dibujan a cualquier tamaño, Escape los cierra y piden lo necesario") {
  for (const auto& [escala, tamano] : {std::make_pair(1.0f, ImVec2(1100, 640)), std::make_pair(1.5f, ImVec2(1650, 960))}) {
    SinPantalla sin_pantalla(escala, tamano);
    for (const auto cual : {ui::PideContrasena::arranque, ui::PideContrasena::exportar, ui::PideContrasena::importar,
                            ui::PideContrasena::cambiar_clave}) {
      for (const bool con_arranque : {false, true}) {
        auto pantalla = configuracion_llena(true);
        pantalla.paso = ui::Paso::seguridad;
        ui::pedir_contrasenas(pantalla.dialogo, cual, con_arranque, true);
        pantalla.dialogo.error = "La contraseña no es correcta.";
        for (int i = 0; i < 3; ++i) {
          CHECK_FALSE(hostear(sin_pantalla, pantalla, ImVec2(5, 5)).contrasenas);
        }
        CHECK(hay_ventana_emergente());
        sin_pantalla.apretar(ImGuiKey_Escape);
        for (int i = 0; i < 2; ++i) {
          CHECK_FALSE(hostear(sin_pantalla, pantalla, ImVec2(5, 5)).cerrar);
        }
        CHECK(pantalla.dialogo.cual == ui::PideContrasena::ninguna);
        CHECK_FALSE(hay_ventana_emergente());
      }
    }
  }
  SinPantalla sin_pantalla(1.0f, ImVec2(1376, 768));
  auto pantalla = configuracion_llena(true);
  const auto confirma = [&] {
    std::optional<ui::Contrasenas> hechas;
    for (int i = 0; i < 3; ++i) {
      if (auto pedido = hostear(sin_pantalla, pantalla, ImVec2(5, 5)); pedido.contrasenas) {
        hechas = std::move(pedido.contrasenas);
      }
    }
    return hechas;
  };
  ui::pedir_contrasenas(pantalla.dialogo, ui::PideContrasena::exportar, false);
  confirma();
  sin_pantalla.teclear("corta");
  confirma();
  sin_pantalla.apretar(ImGuiKey_Enter);
  CHECK_FALSE(confirma());
  CHECK_FALSE(pantalla.dialogo.error.empty());
  CHECK(pantalla.dialogo.cual == ui::PideContrasena::exportar);

  ui::pedir_contrasenas(pantalla.dialogo, ui::PideContrasena::arranque, false);
  confirma();
  sin_pantalla.apretar(ImGuiKey_Enter);
  CHECK_FALSE(confirma());
  CHECK_FALSE(pantalla.dialogo.error.empty());

  ui::pedir_contrasenas(pantalla.dialogo, ui::PideContrasena::importar, false);
  confirma();
  sin_pantalla.teclear("del respaldo");
  confirma();
  sin_pantalla.apretar(ImGuiKey_Enter);
  const auto hechas = confirma();
  REQUIRE(hechas);
  CHECK(hechas->cual == ui::PideContrasena::importar);
  CHECK(std::string(ventrik::cifrado::texto_de(hechas->contrasena)) == "del respaldo");
  CHECK(hechas->arranque.size() == 0);
  CHECK(pantalla.dialogo.cual == ui::PideContrasena::ninguna);

  ui::pedir_contrasenas(pantalla.dialogo, ui::PideContrasena::importar, false);
  confirma();
  sin_pantalla.teclear("del respaldo");
  confirma();
  sin_pantalla.apretar(ImGuiKey_Tab);
  confirma();
  sin_pantalla.teclear("corta");
  confirma();
  sin_pantalla.apretar(ImGuiKey_Enter);
  CHECK_FALSE(confirma());
  CHECK_FALSE(pantalla.dialogo.error.empty());
  ui::pedir_contrasenas(pantalla.dialogo, ui::PideContrasena::importar, false);
  confirma();
  sin_pantalla.teclear("del respaldo");
  confirma();
  sin_pantalla.apretar(ImGuiKey_Tab);
  confirma();
  sin_pantalla.teclear("corta pero larga");
  confirma();
  sin_pantalla.apretar(ImGuiKey_Enter);
  const auto con_arranque = confirma();
  REQUIRE(con_arranque);
  CHECK(std::string(ventrik::cifrado::texto_de(con_arranque->contrasena)) == "del respaldo");
  CHECK(std::string(ventrik::cifrado::texto_de(con_arranque->arranque)) == "corta pero larga");
  CHECK(std::all_of(pantalla.dialogo.contrasena.begin(), pantalla.dialogo.contrasena.end(),
                    [](char c) { return c == '\0'; }));
}

TEST_CASE("En el asistente, Exportar y Cambiar la clave esperan a que el servidor exista, y ocupado no deja iniciar otra vez") {
  SinPantalla sin_pantalla(1.0f, ImVec2(1280, 1300));
  auto pantalla = asistente_es();
  pantalla.paso = ui::Paso::seguridad;
  hostear(sin_pantalla, pantalla, ImVec2(5, 5));
  for (const float x : {920.0f, 1183.0f}) {
    CHECK(todos_vacios(tocar_hostear(sin_pantalla, pantalla, ImVec2(x, 388))));
  }
  pantalla.paso = ui::Paso::revisar;
  pantalla.ocupado = true;
  pantalla.aviso = "Creando el servidor…";
  hostear(sin_pantalla, pantalla, ImVec2(5, 5));
  const auto pedidos = tocar_hostear(sin_pantalla, pantalla, ImVec2(1188, 850));
  CHECK(std::none_of(pedidos.begin(), pedidos.end(),
                     [](const ui::PedidoHostear& pedido) { return pedido.crear.has_value(); }));
}

TEST_CASE("En Inicio, la tarjeta de Mi servidor muestra iniciando y los errores, y el diálogo de arranque devuelve la contraseña") {
  for (const auto& [escala, tamano] : {std::make_pair(1.0f, ImVec2(1100, 640)), std::make_pair(1.5f, ImVec2(1650, 960))}) {
    SinPantalla sin_pantalla(escala, tamano);
    ui::PantallaInicio pantalla;
    pantalla.mis_servidores = {{"Mi servidor", 7700, false, true}, {"Otro mío", 7701, false}};
    pantalla.mis_servidores[1].nota = std::string(200, 'e');
    pantalla.mis_servidores[1].nota_es_error = true;
    const Guardados guardados = muchos();
    recorrer(sin_pantalla, pantalla, guardados);
  }
  SinPantalla sin_pantalla;
  ui::PantallaInicio pantalla;
  pantalla.mis_servidores = {{"Mi servidor", 7700, false, true}};
  const Guardados guardados{};
  for (const float x : {150.0f, 410.0f}) {
    for (const bool clic : {false, true, false}) {
      CHECK(sin_pantalla.cuadro(pantalla, guardados, ImVec2(x, 350), clic).accion == ui::Accion::ninguna);
    }
  }
  ui::pedir_contrasenas(pantalla.dialogo, ui::PideContrasena::arranque, true);
  for (int i = 0; i < 3; ++i) {
    sin_pantalla.cuadro(pantalla, guardados, ImVec2(5, 5));
  }
  sin_pantalla.teclear("arranque largo");
  for (int i = 0; i < 3; ++i) {
    sin_pantalla.cuadro(pantalla, guardados, ImVec2(5, 5));
  }
  sin_pantalla.apretar(ImGuiKey_Enter);
  for (int i = 0; i < 3; ++i) {
    sin_pantalla.cuadro(pantalla, guardados, ImVec2(5, 5));
  }
  REQUIRE(pantalla.contrasenas);
  CHECK(pantalla.contrasenas->cual == ui::PideContrasena::arranque);
  CHECK(std::string(ventrik::cifrado::texto_de(pantalla.contrasenas->arranque)) == "arranque largo");
}

TEST_CASE("Los diálogos de Hostear, la tarjeta de Mi servidor y la seguridad cargando no se animan con el mouse quieto") {
  SinPantalla sin_pantalla(1.0f, ImVec2(1376, 768));
  for (const auto cual : {ui::PideContrasena::arranque, ui::PideContrasena::exportar, ui::PideContrasena::importar,
                          ui::PideContrasena::cambiar_clave}) {
    auto pantalla = configuracion_llena(true);
    pantalla.paso = ui::Paso::seguridad;
    ui::pedir_contrasenas(pantalla.dialogo, cual, true, true);
    CHECK_MESSAGE(cambios_quieto(sin_pantalla, pantalla) == 0, "el diálogo " << static_cast<int>(cual) << " cambió solo");
    ImGui::GetCurrentContext()->OpenPopupStack.resize(0);
  }
  auto cargando = configuracion_llena(true);
  cargando.paso = ui::Paso::seguridad;
  cargando.cargando = true;
  cargando.ocupado = true;
  cargando.aviso = "Exportando la identidad del servidor…";
  CHECK(cambios_quieto(sin_pantalla, cargando) == 0);

  ui::PantallaInicio inicio;
  inicio.mis_servidores = {{"Mi servidor", 7700, false, true}, {"Otro mío", 7701, true}};
  inicio.mis_servidores[0].nota = "No arrancó.";
  inicio.mis_servidores[0].nota_es_error = true;
  ui::pedir_contrasenas(inicio.dialogo, ui::PideContrasena::arranque, true);
  const Guardados guardados = muchos();
  for (int i = 0; i < 3; ++i) {
    sin_pantalla.cuadro(inicio, guardados, ImVec2(5, 5));
  }
  CHECK(hay_ventana_emergente());
  ui::Zonas zonas;
  zonas.cambiadas(*ImGui::GetDrawData());
  std::size_t cambios = 0;
  for (int i = 0; i < 60; ++i) {
    sin_pantalla.cuadro(inicio, guardados, ImVec2(5, 5));
    cambios += zonas.cambiadas(*ImGui::GetDrawData()).size();
  }
  CHECK(cambios == 0);
  ImGui::GetCurrentContext()->OpenPopupStack.resize(0);
}

TEST_CASE("Hasta que llega la configuración real, la seguridad del servidor dice Cargando y no deja elegir nivel") {
  SinPantalla sin_pantalla(1.0f, ImVec2(1280, 1300));
  auto pantalla = configuracion_llena(true);
  pantalla.paso = ui::Paso::seguridad;
  pantalla.cargando = true;
  ventrik::elegir_nivel(pantalla.seguridad, ventrik::Nivel::reforzado);
  hostear(sin_pantalla, pantalla, ImVec2(5, 5));
  for (float x = 330; x < 1260; x += 60) {
    for (const float y : {233.0f, 300.0f}) {
      const auto pedidos = tocar_hostear(sin_pantalla, pantalla, ImVec2(x, y));
      CHECK(std::none_of(pedidos.begin(), pedidos.end(),
                         [](const ui::PedidoHostear& pedido) { return pedido.seguridad.has_value(); }));
    }
  }
  CHECK(pantalla.seguridad.nivel == ventrik::Nivel::reforzado);
  pantalla.cargando = false;
  hostear(sin_pantalla, pantalla, ImVec2(5, 5));
  const auto pedidos = tocar_hostear(sin_pantalla, pantalla, ImVec2(900, 233));
  CHECK(std::any_of(pedidos.begin(), pedidos.end(),
                    [](const ui::PedidoHostear& pedido) { return pedido.seguridad.has_value(); }));
}

namespace {
std::vector<std::uint8_t> secreto_de_prueba() {
  std::vector<std::uint8_t> secreto(ventrik::protocolo::kBytesSecretoSegundoPaso);
  for (std::size_t i = 0; i < secreto.size(); ++i) {
    secreto[i] = static_cast<std::uint8_t>(i * 13 + 7);
  }
  return secreto;
}
}

TEST_CASE("El cuadro para activar el segundo paso muestra el QR y la clave a cualquier tamaño, pide 6 cifras y manda el código") {
  for (const auto& [escala, tamano] : {std::make_pair(1.0f, ImVec2(1100, 640)), std::make_pair(1.0f, ImVec2(1376, 768)),
                                       std::make_pair(1.25f, ImVec2(1375, 800)), std::make_pair(1.5f, ImVec2(1650, 960))}) {
    CAPTURE(escala);
    SinPantalla sin_pantalla(escala, tamano);
    auto sala = sala_llena(false, 4, 3, 5);
    auto pantalla = pantalla_servidor();
    ui::mostrar_segundo_paso(pantalla, "Persona con nombre largo 1 en 203.0.113.20:7700", secreto_de_prueba());
    REQUIRE(pantalla.letras_segundo_paso.size() > 0);
    CHECK(pantalla.qr.lado > 0);
    std::vector<ui::PedidoServidor> pedidos;
    const auto cuadro = [&](ImVec2 donde = ImVec2(5, 5)) { pedidos.push_back(sin_pantalla.cuadro(pantalla, sala, donde)); };
    for (int i = 0; i < 3; ++i) {
      cuadro();
    }
    REQUIRE(pantalla.dialogo == ui::Dialogo::segundo_paso);
    REQUIRE(hay_ventana_emergente());
    const ImGuiWindow& dialogo = *ImGui::GetCurrentContext()->OpenPopupStack.back().Window;
    CHECK(dialogo.Pos.y >= 0);
    CHECK(dialogo.Pos.y + dialogo.Size.y <= tamano.y);
    for (float y = 5; y < tamano.y; y += 47) {
      for (float x = 5; x < tamano.x; x += 97) {
        cuadro(ImVec2(x, y));
      }
    }
    sin_pantalla.apretar(ImGuiKey_Enter);
    cuadro();
    cuadro();
    CHECK_FALSE(pantalla.error_dialogo.empty());
    CHECK(ordenes_de<SegundoPaso>(pedidos).empty());
    cuadro();
    sin_pantalla.teclear("123456");
    cuadro();
    sin_pantalla.apretar(ImGuiKey_Enter);
    cuadro();
    cuadro();
    const auto mandados = ordenes_de<SegundoPaso>(pedidos);
    REQUIRE(mandados.size() == 1);
    CHECK(mandados[0].codigo == 123456);
    CHECK(pantalla.dialogo == ui::Dialogo::segundo_paso);
    CHECK(pantalla.nombre_dialogo[0] == '\0');
    ui::olvidar_segundo_paso(pantalla);
    cuadro();
    cuadro();
    CHECK(pantalla.dialogo == ui::Dialogo::ninguno);
    CHECK_FALSE(hay_ventana_emergente());
    ui::mostrar_segundo_paso(pantalla, "Ana en Servidor", secreto_de_prueba());
    cuadro();
    cuadro();
    REQUIRE(pantalla.dialogo == ui::Dialogo::segundo_paso);
    sin_pantalla.apretar(ImGuiKey_Escape);
    cuadro();
    cuadro();
    CHECK(pantalla.dialogo == ui::Dialogo::ninguno);
    CHECK(pantalla.letras_segundo_paso.size() == 0);
    CHECK(pantalla.qr.tramos.empty());
  }
}

TEST_CASE("El cuadro del segundo paso espera a que se cierre otro cuadro abierto") {
  SinPantalla sin_pantalla(1.0f, ImVec2(1376, 768));
  auto sala = sala_llena(true, 4, 3, 5);
  auto pantalla = pantalla_servidor();
  pantalla.dialogo = ui::Dialogo::crear_texto;
  pantalla.abrir_dialogo = true;
  ui::mostrar_segundo_paso(pantalla, "Ana en Servidor", secreto_de_prueba());
  for (int i = 0; i < 3; ++i) {
    sin_pantalla.cuadro(pantalla, sala, ImVec2(5, 5));
  }
  CHECK(pantalla.dialogo == ui::Dialogo::crear_texto);
  sin_pantalla.apretar(ImGuiKey_Escape);
  for (int i = 0; i < 3; ++i) {
    sin_pantalla.cuadro(pantalla, sala, ImVec2(5, 5));
  }
  CHECK(pantalla.dialogo == ui::Dialogo::segundo_paso);
  CHECK(hay_ventana_emergente());
}

TEST_CASE("En Inicio, el cuadro del segundo paso se dibuja a cualquier tamaño, pide 6 cifras y pide entrar con el código") {
  for (const auto& [escala, tamano] : {std::make_pair(1.0f, ImVec2(1100, 640)), std::make_pair(1.25f, ImVec2(1375, 800)),
                                       std::make_pair(1.5f, ImVec2(1650, 960))}) {
    CAPTURE(escala);
    SinPantalla sin_pantalla(escala, tamano);
    ui::PantallaInicio pantalla;
    const Guardados guardados = muchos();
    pantalla.pedir_segundo_paso = true;
    pantalla.error_segundo_paso = std::string(200, 'e');
    std::vector<ui::Pedido> pedidos;
    const auto cuadro = [&](ImVec2 donde = ImVec2(5, 5)) {
      pedidos.push_back(sin_pantalla.cuadro(pantalla, guardados, donde));
    };
    for (float y = 5; y < tamano.y; y += 47) {
      for (float x = 5; x < tamano.x; x += 97) {
        cuadro(ImVec2(x, y));
      }
    }
    REQUIRE(hay_ventana_emergente());
    pantalla.error_segundo_paso.clear();
    sin_pantalla.apretar(ImGuiKey_Enter);
    cuadro();
    cuadro();
    CHECK_FALSE(pantalla.error_segundo_paso.empty());
    CHECK(pantalla.pedir_segundo_paso);
    cuadro();
    sin_pantalla.teclear("654 321");
    cuadro();
    sin_pantalla.apretar(ImGuiKey_Enter);
    cuadro();
    cuadro();
    const auto pedido = std::find_if(pedidos.begin(), pedidos.end(),
                                     [](const ui::Pedido& cual) { return cual.accion == ui::Accion::segundo_paso; });
    REQUIRE(pedido != pedidos.end());
    CHECK(pedido->codigo == 654321);
    CHECK_FALSE(pantalla.pedir_segundo_paso);
    CHECK(pantalla.segundo_paso[0] == '\0');
    CHECK_FALSE(hay_ventana_emergente());
    pantalla.pedir_segundo_paso = true;
    cuadro();
    cuadro();
    sin_pantalla.apretar(ImGuiKey_Escape);
    cuadro();
    cuadro();
    CHECK_FALSE(pantalla.pedir_segundo_paso);
    CHECK_FALSE(hay_ventana_emergente());
  }
}

TEST_CASE("El ▾ del servidor del dueño quita el segundo paso de alguien por su nombre") {
  SinPantalla sin_pantalla(1.0f, ImVec2(1376, 768));
  auto sala = sala_llena(true, 4, 3, 5);
  auto pantalla = pantalla_servidor();
  std::vector<ui::PedidoServidor> pedidos;
  const auto cuadro = [&](ImVec2 donde, bool clic = false) {
    pedidos.push_back(sin_pantalla.cuadro(pantalla, sala, donde, clic));
  };
  for (float y = 221; y < 300 && pantalla.dialogo != ui::Dialogo::quitar_segundo_paso; y += 4) {
    for (const ImVec2 donde : {ImVec2(150, 20), ImVec2(100, y)}) {
      cuadro(donde);
      cuadro(donde, true);
      cuadro(donde);
    }
    for (int i = 0; i < 3 && pantalla.dialogo != ui::Dialogo::quitar_segundo_paso && hay_ventana_emergente(); ++i) {
      sin_pantalla.apretar(ImGuiKey_Escape);
      cuadro(ImVec2(5, 5));
      cuadro(ImVec2(5, 5));
    }
  }
  REQUIRE(pantalla.dialogo == ui::Dialogo::quitar_segundo_paso);
  cuadro(ImVec2(5, 5));
  sin_pantalla.teclear("Beto");
  cuadro(ImVec2(5, 5));
  sin_pantalla.apretar(ImGuiKey_Enter);
  cuadro(ImVec2(5, 5));
  cuadro(ImVec2(5, 5));
  CHECK(pantalla.dialogo == ui::Dialogo::ninguno);
  const auto quitados = ordenes_de<QuitarSegundoPaso>(pedidos);
  REQUIRE(quitados.size() == 1);
  CHECK(quitados[0].nombre == "Beto");
  CHECK(ordenes_de<LiberarNombre>(pedidos).empty());
}

TEST_CASE("banco del segundo paso" * doctest::skip()) {
  SinPantalla sin_pantalla(1.0f, ImVec2(1376, 768));
  auto sala = sala_llena(false, 4, 3, 5);
  auto pantalla = pantalla_servidor();
  ui::mostrar_segundo_paso(pantalla, "Persona con nombre largo 1 en 203.0.113.20:7700", secreto_de_prueba());
  for (int i = 0; i < 30; ++i) {
    sin_pantalla.cuadro(pantalla, sala, ImVec2(600, 400));
  }
  auto desde = std::chrono::steady_clock::now();
  for (int i = 0; i < 1000; ++i) {
    sin_pantalla.cuadro(pantalla, sala, ImVec2(600, 400));
  }
  MESSAGE("activar el segundo paso: "
          << std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - desde).count() / 1000
          << " us por cuadro, " << ImGui::GetDrawData()->TotalVtxCount << " vertices");
  ui::PantallaInicio inicio;
  const Guardados guardados = muchos();
  inicio.pedir_segundo_paso = true;
  for (int i = 0; i < 30; ++i) {
    sin_pantalla.cuadro(inicio, guardados, ImVec2(600, 400));
  }
  desde = std::chrono::steady_clock::now();
  for (int i = 0; i < 1000; ++i) {
    sin_pantalla.cuadro(inicio, guardados, ImVec2(600, 400));
  }
  MESSAGE("pedir el código en Inicio: "
          << std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - desde).count() / 1000
          << " us por cuadro, " << ImGui::GetDrawData()->TotalVtxCount << " vertices");
}

namespace {
std::string copiado_de_prueba;
}

TEST_CASE("La huella del servidor se copia con el botón Copiar, en el formato que se pega para entrar") {
  ventrik::cifrado::Huella::Bytes bytes{};
  bytes.fill(0x5A);
  const ventrik::cifrado::Huella huella(bytes);
  SinPantalla sin_pantalla(1.0f, ImVec2(1280, 1300));
  ImGui::GetPlatformIO().Platform_SetClipboardTextFn = [](ImGuiContext*, const char* texto) { copiado_de_prueba = texto; };
  for (const bool configurando : {true, false}) {
    CAPTURE(configurando);
    auto pantalla = configurando ? configuracion_llena(true) : asistente_es();
    pantalla.paso = ui::Paso::seguridad;
    if (configurando) {
      pantalla.huella = huella.a_texto();
    }
    copiado_de_prueba.clear();
    hostear(sin_pantalla, pantalla, ImVec2(5, 5));
    for (float x = 300; x < 900 && copiado_de_prueba.empty(); x += 10) {
      tocar_hostear(sin_pantalla, pantalla, ImVec2(x, 388));
    }
    CHECK(pantalla.huella_copiada == configurando);
    CHECK(ventrik::cifrado::leer_huella(copiado_de_prueba) ==
          (configurando ? std::optional<ventrik::cifrado::Huella>(huella) : std::nullopt));
  }
  auto copiada = configuracion_llena(true);
  copiada.paso = ui::Paso::seguridad;
  copiada.huella_copiada = true;
  CHECK(cambios_quieto(sin_pantalla, copiada) == 0);
}

TEST_CASE("Enviar con contraseña: se ve a todos los tamaños, Enter manda la contraseña y la borra, y un error vuelve a pedirla") {
  const auto idioma = ventrik::elegir_idioma("es");
  for (const auto& [escala, tamano] : {std::make_pair(1.0f, ImVec2(800.0f, 600.0f)),
                                       std::make_pair(1.0f, ImVec2(1376.0f, 768.0f)),
                                       std::make_pair(1.5f, ImVec2(1650.0f, 960.0f))}) {
    SinPantalla sin_pantalla(escala, tamano);
    ui::DialogoProtegido dialogo;
    std::string recibida;
    int veces = 0;
    dialogo.al_analizar = [&](ventrik::cifrado::Secreto secreto) {
      recibida = std::string(ventrik::cifrado::texto_de(secreto));
      ++veces;
    };
    ui::abrir_protegido(dialogo, "pack_mapas.rar", 48ull * 1024 * 1024, "Partida 1", false, false);
    const auto cuadro = [&]() {
      sin_pantalla.cuadro([&] { ui::dibujar_protegido(idioma, dialogo); }, ImVec2(5.0f, 5.0f), false);
    };
    cuadro();
    cuadro();
    cuadro();
    REQUIRE(hay_ventana_emergente());
    sin_pantalla.teclear("clave");
    cuadro();
    sin_pantalla.apretar(ImGuiKey_Enter);
    cuadro();
    cuadro();
    CHECK(veces == 1);
    CHECK(recibida == "clave");
    CHECK(dialogo.contrasena[0] == '\0');
    CHECK(dialogo.estado == ui::EstadoProtegido::abriendo);
    ui::avance_protegido(dialogo, ventrik::cliente::Etapa::analizando);
    cuadro();
    CHECK(dialogo.estado == ui::EstadoProtegido::analizando);
    ui::fin_protegido(idioma, dialogo, ventrik::cliente::Motivo::contrasena_equivocada);
    cuadro();
    cuadro();
    CHECK(dialogo.abierto);
    CHECK(dialogo.estado == ui::EstadoProtegido::escribiendo);
    CHECK(dialogo.error == std::string(ventrik::texto(idioma, ventrik::Clave::protegido_contrasena_equivocada)));
    sin_pantalla.apretar(ImGuiKey_Enter);
    cuadro();
    cuadro();
    CHECK(veces == 1);
    CHECK(dialogo.error == std::string(ventrik::texto(idioma, ventrik::Clave::protegido_falta_contrasena)));
    sin_pantalla.teclear("otra");
    cuadro();
    sin_pantalla.apretar(ImGuiKey_Enter);
    cuadro();
    cuadro();
    CHECK(veces == 2);
    CHECK(recibida == "otra");
    ui::fin_protegido(idioma, dialogo, ventrik::cliente::Motivo::listo);
    cuadro();
    cuadro();
    CHECK_FALSE(dialogo.abierto);
    CHECK_FALSE(hay_ventana_emergente());
  }
}

TEST_CASE("Enviar con contraseña: un pedido nuevo espera su turno y el fin de otra revisión no toca el diálogo abierto") {
  const auto idioma = ventrik::elegir_idioma("es");
  ui::DialogoProtegido dialogo;
  ui::pedir_protegido(dialogo, {7, "a.zip", 10, "General", false, false});
  CHECK(dialogo.abierto);
  CHECK(dialogo.id == 7u);
  CHECK(dialogo.nombre == "a.zip");
  CHECK(dialogo.en_cola.empty());
  ui::pedir_protegido(dialogo, {9, "b.zip", 20, "General", false, false});
  ui::pedir_protegido(dialogo, {9, "b.zip", 20, "General", false, false});
  CHECK(dialogo.id == 7u);
  CHECK(dialogo.nombre == "a.zip");
  CHECK(dialogo.en_cola.size() == 1u);
  ui::avance_protegido_de(dialogo, 9, ventrik::cliente::Etapa::analizando);
  CHECK(dialogo.estado == ui::EstadoProtegido::escribiendo);
  ui::avance_protegido_de(dialogo, 7, ventrik::cliente::Etapa::abriendo);
  CHECK(dialogo.estado == ui::EstadoProtegido::abriendo);
  ui::fin_protegido_de(idioma, dialogo, 9, ventrik::cliente::Motivo::contrasena_equivocada);
  CHECK(dialogo.abierto);
  CHECK(dialogo.id == 7u);
  CHECK(dialogo.error.empty());
  CHECK(dialogo.en_cola.size() == 1u);
  ui::fin_protegido_de(idioma, dialogo, 7, ventrik::cliente::Motivo::contrasena_equivocada);
  CHECK(dialogo.abierto);
  CHECK(dialogo.id == 7u);
  CHECK_FALSE(dialogo.error.empty());
  ui::fin_protegido_de(idioma, dialogo, 7, ventrik::cliente::Motivo::listo);
  CHECK_FALSE(dialogo.abierto);
  CHECK(dialogo.id == 0u);
  CHECK(ui::siguiente_protegido(dialogo) == 0u);
  CHECK(dialogo.abierto);
  CHECK(dialogo.id == 9u);
  CHECK(dialogo.nombre == "b.zip");
  CHECK(dialogo.estado == ui::EstadoProtegido::escribiendo);
  CHECK(dialogo.error.empty());
  CHECK(dialogo.en_cola.empty());
  dialogo.abierto = false;
  ui::pedir_protegido(dialogo, {11, "c.zip", 30, "General", false, false});
  ui::pedir_protegido(dialogo, {12, "d.zip", 40, "General", false, false});
  ui::pedir_protegido(dialogo, {13, "e.zip", 50, "General", false, false});
  ui::sacar_de_la_cola(dialogo, 11);
  ui::fin_protegido_de(idioma, dialogo, 12, ventrik::cliente::Motivo::sin_antivirus);
  CHECK(dialogo.en_cola.size() == 2u);
  ui::fin_protegido_de(idioma, dialogo, 12, ventrik::cliente::Motivo::cancelado);
  CHECK(dialogo.en_cola.size() == 1u);
  CHECK(ui::siguiente_protegido(dialogo) == 9u);
  CHECK(dialogo.abierto);
  CHECK(dialogo.id == 13u);
  CHECK(dialogo.nombre == "e.zip");
  CHECK(dialogo.en_cola.empty());
  dialogo.abierto = false;
  CHECK(ui::siguiente_protegido(dialogo) == 13u);
  CHECK(dialogo.id == 0u);
  CHECK_FALSE(dialogo.abierto);
}

TEST_CASE("Enviar con contraseña: un servidor que no acepta comprimidos con contraseña no deja analizar") {
  SinPantalla sin_pantalla(1.0f, ImVec2(1376.0f, 768.0f));
  const auto idioma = ventrik::elegir_idioma("es");
  ui::DialogoProtegido dialogo;
  int analizar = 0;
  int cancelar = 0;
  dialogo.al_analizar = [&](ventrik::cifrado::Secreto) { ++analizar; };
  dialogo.al_cancelar = [&]() { ++cancelar; };
  ui::abrir_protegido(dialogo, "secreto.zip", 1234ull, "General", true, false);
  const auto cuadro = [&]() {
    sin_pantalla.cuadro([&] { ui::dibujar_protegido(idioma, dialogo); }, ImVec2(5.0f, 5.0f), false);
  };
  cuadro();
  cuadro();
  cuadro();
  sin_pantalla.teclear("clave");
  cuadro();
  sin_pantalla.apretar(ImGuiKey_Enter);
  cuadro();
  cuadro();
  CHECK(analizar == 0);
  CHECK(dialogo.abierto);
  sin_pantalla.apretar(ImGuiKey_Escape);
  cuadro();
  cuadro();
  CHECK_FALSE(dialogo.abierto);
  CHECK(cancelar == 0);
  CHECK_FALSE(hay_ventana_emergente());
}

TEST_CASE("Enviar con contraseña: sin base pasa a bajarla y Cancelar mientras trabaja avisa") {
  SinPantalla sin_pantalla(1.0f, ImVec2(1376.0f, 768.0f));
  const auto idioma = ventrik::elegir_idioma("es");
  ui::DialogoProtegido dialogo;
  int analizar = 0;
  int cancelar = 0;
  dialogo.al_analizar = [&](ventrik::cifrado::Secreto) { ++analizar; };
  dialogo.al_cancelar = [&]() { ++cancelar; };
  ui::abrir_protegido(dialogo, "mapas.7z", 5000ull, "General", false, true);
  const auto cuadro = [&]() {
    sin_pantalla.cuadro([&] { ui::dibujar_protegido(idioma, dialogo); }, ImVec2(5.0f, 5.0f), false);
  };
  cuadro();
  cuadro();
  cuadro();
  sin_pantalla.teclear("clave");
  cuadro();
  sin_pantalla.apretar(ImGuiKey_Enter);
  cuadro();
  cuadro();
  CHECK(analizar == 1);
  CHECK(dialogo.estado == ui::EstadoProtegido::bajando_base);
  sin_pantalla.apretar(ImGuiKey_Escape);
  cuadro();
  cuadro();
  CHECK(cancelar == 1);
  CHECK_FALSE(dialogo.abierto);
}

TEST_CASE("El tamaño de un archivo se muestra corto") {
  const auto idioma = ventrik::elegir_idioma("es");
  CHECK(ui::texto_de_tamano(idioma, 48ull * 1024 * 1024) == "48 MB");
  CHECK(ui::texto_de_tamano(idioma, 500ull) == "1 KB");
  CHECK(ui::texto_de_tamano(idioma, 1536ull) == "2 KB");
  CHECK(ui::texto_de_tamano(idioma, 5ull * 1024 * 1024 * 1024) == "5120 MB");
  CHECK(ui::texto_de_tamano(idioma, 20ull * 1024 * 1024 * 1024) == "20 GB");
}

TEST_CASE("banco del diálogo de enviar con contraseña" * doctest::skip()) {
  SinPantalla sin_pantalla(1.0f, ImVec2(1376.0f, 768.0f));
  const auto idioma = ventrik::elegir_idioma("es");
  ui::DialogoProtegido dialogo;
  ui::abrir_protegido(dialogo, "pack_mapas.rar", 48ull * 1024 * 1024, "Partida 1", false, false);
  const auto cuadro = [&]() {
    sin_pantalla.cuadro([&] { ui::dibujar_protegido(idioma, dialogo); }, ImVec2(700.0f, 400.0f), false);
  };
  for (int i = 0; i < 30; ++i) {
    cuadro();
  }
  const auto desde = std::chrono::steady_clock::now();
  for (int i = 0; i < 1000; ++i) {
    cuadro();
  }
  MESSAGE("diálogo de enviar con contraseña: "
          << std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - desde).count() / 1000
          << " us por cuadro, " << ImGui::GetDrawData()->TotalVtxCount << " vertices");
}

namespace {
ventrik::cliente::Sala sala_con_archivos(std::size_t mensajes) {
  Presentado presentado;
  presentado.tu_id = 1;
  presentado.servidor = "Servidor";
  presentado.canales = {CanalInfo{1, "General"}, CanalInfo{2, "charla", TipoCanal::texto}};
  presentado.usuarios = {UsuarioInfo{1, "Ana", 1}, UsuarioInfo{2, "Beto", 1}};
  ventrik::cliente::Sala sala(presentado);
  sala.empezar();
  Historial historial{1, sala.chat().pedido.desde, sala.chat().pedido.sentido, false, {}};
  const char* const nombres[] = {"foto.png",      "juego.exe",
                                 "un nombre de archivo muy largo que no entra en la tarjeta de ninguna manera posible.docx",
                                 "sin_extension", "musica.mp3", "planilla.xlsx"};
  for (std::uint64_t id = mensajes; id >= 1; --id) {
    MensajeGuardado mensaje{id, static_cast<std::uint32_t>(id), id % 2 == 1 ? "Beto" : "Ana", 1761234567890 + id * 60000,
                            id % 4 == 0 ? std::string() : "mensaje " + std::to_string(id), std::nullopt};
    if (id % 2 == 0) {
      Adjunto adjunto;
      adjunto.id.fill(static_cast<std::uint8_t>(id));
      adjunto.nombre = nombres[id % 6];
      adjunto.tamano = id * 12345;
      adjunto.marca = static_cast<std::uint8_t>(id % 12);
      mensaje.adjunto = adjunto;
    }
    historial.mensajes.push_back(mensaje);
  }
  sala.aplicar(historial);
  return sala;
}

std::vector<ventrik::cliente::VistaDeArchivo> vistas_de_prueba() {
  using ventrik::cliente::Fase;
  using ventrik::cliente::Falla;
  std::vector<ventrik::cliente::VistaDeArchivo> vistas;
  const Fase fases[] = {Fase::contrasena, Fase::preparando, Fase::en_cola, Fase::pasando,
                        Fase::analizando, Fase::fallo,      Fase::fallo};
  for (std::uint32_t id = 101; id <= 107; ++id) {
    ventrik::cliente::VistaDeArchivo vista{};
    vista.id = id;
    vista.subida = true;
    vista.canal = 1;
    vista.nombre = "subida " + std::to_string(id) + ".zip";
    vista.tamano = 50ull * 1024 * 1024;
    vista.hecho = 20ull * 1024 * 1024;
    vista.fase = fases[id - 101];
    vista.estado = id == 106 ? static_cast<std::uint8_t>(6) : static_cast<std::uint8_t>(0);
    vista.falla = id == 107 ? Falla::rechazada : Falla::ninguna;
    vista.motivo = MotivoNegado::demasiado_grande;
    vistas.push_back(vista);
  }
  const std::tuple<std::uint8_t, Fase, Falla> bajadas[] = {
      {2, Fase::pasando, Falla::ninguna}, {4, Fase::lista, Falla::ninguna}, {6, Fase::fallo, Falla::huella_distinta}};
  for (const auto& [cual, fase, falla] : bajadas) {
    ventrik::cliente::VistaDeArchivo vista{};
    vista.id = cual;
    vista.canal = 1;
    vista.archivo.emplace();
    vista.archivo->fill(cual);
    vista.nombre = "bajada";
    vista.tamano = cual * 12345ull;
    vista.hecho = vista.tamano / 2;
    vista.fase = fase;
    vista.falla = falla;
    vista.ruta = fase == Fase::lista ? L"C:\\x\\foto.png" : L"";
    vistas.push_back(vista);
  }
  return vistas;
}

std::optional<ui::PedidoServidor> tocar_hasta(SinPantalla& sin_pantalla, ui::PantallaServidor& pantalla,
                                              ventrik::cliente::Sala& sala, ImVec2 desde, ImVec2 hasta, float paso,
                                              const std::function<bool(const ui::PedidoServidor&)>& sirve) {
  for (float y = desde.y; y <= hasta.y; y += paso) {
    for (float x = desde.x; x <= hasta.x; x += paso) {
      for (const bool clic : {false, true, false}) {
        auto pedido = sin_pantalla.cuadro(pantalla, sala, ImVec2(x, y), clic);
        if (sirve(pedido)) {
          return pedido;
        }
      }
    }
  }
  return std::nullopt;
}
}

TEST_CASE("Las tarjetas de archivos se dibujan sin errores a cualquier tamaño, en todos sus estados, y no se animan con el mouse quieto") {
  for (const auto& [escala, tamano] : {std::make_pair(1.0f, ImVec2(1376, 768)), std::make_pair(1.0f, ImVec2(1100, 640)),
                                       std::make_pair(1.25f, ImVec2(1720, 960)), std::make_pair(1.5f, ImVec2(1650, 960))}) {
    CAPTURE(escala);
    SinPantalla sin_pantalla(escala, tamano);
    auto sala = sala_con_archivos(40);
    auto pantalla = pantalla_servidor();
    pantalla.archivos = vistas_de_prueba();
    pantalla.tamano_maximo = 500ull * 1024 * 1024;
    recorrer(sin_pantalla, pantalla, sala);
    sala.elegir_texto(2);
    recorrer(sin_pantalla, pantalla, sala);
  }
  SinPantalla sin_pantalla(1.0f, ImVec2(1376, 768));
  auto sala = sala_con_archivos(40);
  auto pantalla = pantalla_servidor();
  pantalla.archivos = vistas_de_prueba();
  pantalla.tamano_maximo = 500ull * 1024 * 1024;
  for (int i = 0; i < 3; ++i) {
    sin_pantalla.cuadro(pantalla, sala, ImVec2(5, 5));
  }
  ui::Zonas zonas;
  zonas.cambiadas(*ImGui::GetDrawData());
  std::size_t cambios = 0;
  for (int i = 0; i < 60; ++i) {
    sin_pantalla.cuadro(pantalla, sala, ImVec2(5, 5));
    cambios += zonas.cambiadas(*ImGui::GetDrawData()).size();
  }
  CHECK(cambios == 0u);
}

TEST_CASE("La tarjeta dice qué pasa con el archivo y un estado desconocido se muestra como Sin analizar") {
  using ventrik::protocolo::EstadoArchivo;
  const auto es = ventrik::elegir_idioma("es");
  ventrik::protocolo::Adjunto adjunto{};
  adjunto.id.fill(1);
  adjunto.nombre = "foto.png";
  adjunto.tamano = 4096;
  const auto con = [&adjunto](std::uint8_t marca) {
    auto copia = adjunto;
    copia.marca = marca;
    return copia;
  };
  const auto marcado = [&](std::uint8_t marca) {
    const auto copia = con(marca);
    return ui::tarjeta_de(es, &copia, nullptr).detalle;
  };
  CHECK(marcado(static_cast<std::uint8_t>(EstadoArchivo::analizado)) == "4 KB");
  CHECK(marcado(static_cast<std::uint8_t>(EstadoArchivo::sin_analizar)) == "4 KB \xC2\xB7 Sin analizar");
  CHECK(marcado(200) == "4 KB \xC2\xB7 Sin analizar");
  CHECK(marcado(0) == "4 KB \xC2\xB7 Sin analizar");
  CHECK(marcado(static_cast<std::uint8_t>(EstadoArchivo::con_contrasena)) ==
        "4 KB \xC2\xB7 Con contrase\xC3\xB1" "a: lo analiz\xC3\xB3 quien lo envi\xC3\xB3");
  CHECK(marcado(static_cast<std::uint8_t>(EstadoArchivo::bloqueado)) == "El antivirus lo bloque\xC3\xB3");
  CHECK(marcado(static_cast<std::uint8_t>(EstadoArchivo::ya_no_esta)) == "Ya no est\xC3\xA1 en el servidor");
  const auto analizado = con(static_cast<std::uint8_t>(EstadoArchivo::analizado));
  CHECK(ui::tarjeta_de(es, &analizado, nullptr).boton == ui::Boton::descargar);
  const auto bloqueado = con(static_cast<std::uint8_t>(EstadoArchivo::bloqueado));
  CHECK(ui::tarjeta_de(es, &bloqueado, nullptr).boton == ui::Boton::ninguno);
  CHECK(ui::tarjeta_de(es, &bloqueado, nullptr).color == ui::color::rojo);
  const auto sin_poder = con(static_cast<std::uint8_t>(EstadoArchivo::no_se_pudo_analizar));
  CHECK(ui::tarjeta_de(es, &sin_poder, nullptr).color == ui::color::amarillo);

  ventrik::cliente::VistaDeArchivo vista{};
  vista.archivo = adjunto.id;
  vista.tamano = 4096;
  vista.hecho = 2048;
  vista.fase = ventrik::cliente::Fase::pasando;
  const ui::Tarjeta pasando = ui::tarjeta_de(es, &analizado, &vista);
  CHECK(pasando.boton == ui::Boton::cancelar);
  REQUIRE(pasando.avance);
  CHECK(*pasando.avance == 0.5f);
  CHECK(pasando.detalle == "2 KB de 4 KB \xC2\xB7 50 %");
  vista.fase = ventrik::cliente::Fase::lista;
  vista.ruta = L"C:\\x\\foto.png";
  const ui::Tarjeta lista = ui::tarjeta_de(es, &analizado, &vista);
  CHECK(lista.boton == ui::Boton::mostrar);
  CHECK(lista.ruta == L"C:\\x\\foto.png");
  vista.fase = ventrik::cliente::Fase::fallo;
  vista.falla = ventrik::cliente::Falla::huella_distinta;
  CHECK(ui::tarjeta_de(es, &analizado, &vista).color == ui::color::rojo);
  CHECK(ui::tarjeta_de(es, &analizado, &vista).boton == ui::Boton::descargar);
  vista.falla = ventrik::cliente::Falla::rechazada;
  vista.motivo = ventrik::protocolo::MotivoNegado::ya_no_esta;
  CHECK(ui::tarjeta_de(es, &analizado, &vista).boton == ui::Boton::ninguno);

  ventrik::cliente::VistaDeArchivo subida{};
  subida.subida = true;
  subida.fase = ventrik::cliente::Fase::contrasena;
  CHECK(ui::tarjeta_de(es, nullptr, &subida).boton == ui::Boton::cancelar);
  subida.fase = ventrik::cliente::Fase::fallo;
  subida.estado = 6;
  const ui::Tarjeta fallo = ui::tarjeta_de(es, nullptr, &subida);
  CHECK(fallo.color == ui::color::rojo);
  CHECK(fallo.boton == ui::Boton::quitar);
  CHECK(fallo.detalle == "El antivirus lo bloque\xC3\xB3");
  const ui::Tarjeta nula = ui::tarjeta_de(es, nullptr, nullptr);
  CHECK(nula.detalle.empty());
  CHECK(nula.boton == ui::Boton::ninguno);
}

TEST_CASE("En la tarjeta, Descargar pide bajar, Cancelar pide cortar, el nombre de un programa bajado pide confirmación y el clip elige un archivo") {
  SinPantalla sin_pantalla(1.0f, ImVec2(1376, 768));
  auto sala = sala_con_archivos(2);
  EstadoDeArchivo analizado;
  analizado.archivo.fill(2);
  analizado.canal = 1;
  analizado.estado = static_cast<std::uint8_t>(EstadoArchivo::analizado);
  sala.aplicar(analizado);
  auto pantalla = pantalla_servidor();
  pantalla.tamano_maximo = 500ull * 1024 * 1024;
  for (int i = 0; i < 3; ++i) {
    sin_pantalla.cuadro(pantalla, sala, ImVec2(5, 5));
  }
  const ImVec2 desde(380, 380);
  const ImVec2 hasta(760, 665);
  const auto bajar = tocar_hasta(sin_pantalla, pantalla, sala, desde, hasta, 8,
                                 [](const ui::PedidoServidor& p) { return p.bajar.has_value(); });
  REQUIRE(bajar);
  CHECK(bajar->bajar->second == 1u);
  CHECK(bajar->bajar->first.id[0] == 2);

  ventrik::cliente::VistaDeArchivo vista{};
  vista.canal = 1;
  vista.id = 77;
  vista.archivo.emplace();
  vista.archivo->fill(2);
  vista.nombre = "documento.docx";
  vista.tamano = 24690;
  vista.hecho = 1000;
  vista.fase = ventrik::cliente::Fase::pasando;
  pantalla.archivos = {vista};
  for (int i = 0; i < 3; ++i) {
    sin_pantalla.cuadro(pantalla, sala, ImVec2(5, 5));
  }
  const auto cancelar = tocar_hasta(sin_pantalla, pantalla, sala, desde, hasta, 8,
                                    [](const ui::PedidoServidor& p) { return p.cancelar.has_value(); });
  REQUIRE(cancelar);
  CHECK(*cancelar->cancelar == 77u);

  vista.fase = ventrik::cliente::Fase::lista;
  vista.ruta = L"C:\\x\\juego.exe";
  pantalla.archivos = {vista};
  for (int i = 0; i < 3; ++i) {
    sin_pantalla.cuadro(pantalla, sala, ImVec2(5, 5));
  }
  REQUIRE(tocar_hasta(sin_pantalla, pantalla, sala, desde, hasta, 6,
                      [&pantalla](const ui::PedidoServidor&) { return !pantalla.por_abrir.empty(); }));
  CHECK(pantalla.por_abrir == L"C:\\x\\juego.exe");
  const auto abrir = tocar_hasta(sin_pantalla, pantalla, sala, ImVec2(480, 380), ImVec2(900, 480), 8,
                                 [](const ui::PedidoServidor& p) { return p.abrir.has_value(); });
  REQUIRE(abrir);
  CHECK(*abrir->abrir == L"C:\\x\\juego.exe");
  sin_pantalla.cuadro(pantalla, sala, ImVec2(5, 5));
  CHECK(pantalla.por_abrir.empty());

  pantalla.por_abrir = L"C:\\x\\juego.exe";
  sin_pantalla.cuadro(pantalla, sala, ImVec2(5, 5));
  sin_pantalla.apretar(ImGuiKey_Escape);
  CHECK_FALSE(sin_pantalla.cuadro(pantalla, sala, ImVec2(5, 5)).abrir);
  CHECK_FALSE(sin_pantalla.cuadro(pantalla, sala, ImVec2(5, 5)).abrir);
  CHECK(pantalla.por_abrir.empty());

  const auto elige = [](const ui::PedidoServidor& p) { return p.elegir_archivo; };
  pantalla.tamano_maximo = 0;
  CHECK_FALSE(tocar_hasta(sin_pantalla, pantalla, sala, ImVec2(323, 694), ImVec2(323, 694), 1, elige));
  pantalla.tamano_maximo = 500ull * 1024 * 1024;
  CHECK(tocar_hasta(sin_pantalla, pantalla, sala, ImVec2(323, 694), ImVec2(323, 694), 1, elige));
}

TEST_CASE("Un archivo bajado sin la marca de internet lo avisa en la tarjeta y pide confirmación antes de abrirlo") {
  const auto es = ventrik::elegir_idioma("es");
  Adjunto adjunto{};
  adjunto.nombre = "foto.png";
  adjunto.tamano = 4096;
  adjunto.marca = static_cast<std::uint8_t>(EstadoArchivo::analizado);
  ventrik::cliente::VistaDeArchivo bajada{};
  bajada.fase = ventrik::cliente::Fase::lista;
  bajada.ruta = L"C:\\x\\foto.png";
  bajada.sin_marca = true;
  const auto sin_marca = ui::tarjeta_de(es, &adjunto, &bajada);
  CHECK(sin_marca.sin_marca);
  CHECK(sin_marca.color == ui::color::amarillo);
  CHECK(sin_marca.detalle.find("bajado de internet") != std::string::npos);
  bajada.sin_marca = false;
  CHECK_FALSE(ui::tarjeta_de(es, &adjunto, &bajada).sin_marca);

  SinPantalla sin_pantalla(1.0f, ImVec2(1376, 768));
  auto sala = sala_con_archivos(2);
  EstadoDeArchivo analizado;
  analizado.archivo.fill(2);
  analizado.canal = 1;
  analizado.estado = static_cast<std::uint8_t>(EstadoArchivo::analizado);
  sala.aplicar(analizado);
  auto pantalla = pantalla_servidor();
  pantalla.tamano_maximo = 500ull * 1024 * 1024;
  ventrik::cliente::VistaDeArchivo vista{};
  vista.canal = 1;
  vista.id = 77;
  vista.archivo.emplace();
  vista.archivo->fill(2);
  vista.nombre = "foto.png";
  vista.tamano = 4096;
  vista.fase = ventrik::cliente::Fase::lista;
  vista.ruta = L"C:\\x\\foto.png";
  vista.sin_marca = true;
  const auto mostrar = [&](const ventrik::cliente::VistaDeArchivo& cual) {
    pantalla.archivos = {cual};
    for (int i = 0; i < 3; ++i) {
      sin_pantalla.cuadro(pantalla, sala, ImVec2(5, 5));
    }
    return tocar_hasta(sin_pantalla, pantalla, sala, ImVec2(380, 380), ImVec2(760, 665), 6,
                       [&pantalla](const ui::PedidoServidor&) { return !pantalla.por_abrir.empty(); });
  };
  REQUIRE(mostrar(vista));
  CHECK(pantalla.por_abrir == L"C:\\x\\foto.png");
  CHECK(pantalla.por_abrir_sin_marca);
  const auto abrir = tocar_hasta(sin_pantalla, pantalla, sala, ImVec2(480, 380), ImVec2(900, 480), 8,
                                 [](const ui::PedidoServidor& p) { return p.abrir.has_value(); });
  REQUIRE(abrir);
  CHECK(*abrir->abrir == L"C:\\x\\foto.png");
  sin_pantalla.cuadro(pantalla, sala, ImVec2(5, 5));
  CHECK(pantalla.por_abrir.empty());
  CHECK_FALSE(pantalla.por_abrir_sin_marca);

  vista.nombre = "juego.exe";
  vista.ruta = L"C:\\x\\juego.exe";
  REQUIRE(mostrar(vista));
  CHECK_FALSE(pantalla.por_abrir_sin_marca);
  sin_pantalla.apretar(ImGuiKey_Escape);
  sin_pantalla.cuadro(pantalla, sala, ImVec2(5, 5));
  sin_pantalla.cuadro(pantalla, sala, ImVec2(5, 5));
  CHECK(pantalla.por_abrir.empty());
}

TEST_CASE("En Ajustes, Descargas muestra la carpeta y Cambiar la pide") {
  SinPantalla sin_pantalla(1.0f, ImVec2(1280, 800));
  const Guardados guardados = muchos();
  auto pantalla = pantalla_ajustes();
  pantalla.seccion = ui::Seccion::descargas;
  pantalla.carpeta_descargas = "C:\\Usuarios\\Tano\\Descargas\\Ventrik";
  sin_pantalla.cuadro(pantalla, guardados, ImVec2(5, 5));
  bool pidio = false;
  for (float x = 1150; x <= 1240 && !pidio; x += 10) {
    for (const bool clic : {false, true, false}) {
      pidio = sin_pantalla.cuadro(pantalla, guardados, ImVec2(x, 180), clic).elegir_carpeta || pidio;
    }
  }
  CHECK(pidio);
  CHECK(pantalla.seccion == ui::Seccion::descargas);
}

TEST_CASE("banco de las tarjetas de archivos" * doctest::skip()) {
  SinPantalla sin_pantalla(1.0f, ImVec2(1376, 768));
  auto sala = sala_con_archivos(300);
  auto pantalla = pantalla_servidor();
  pantalla.archivos = vistas_de_prueba();
  pantalla.tamano_maximo = 500ull * 1024 * 1024;
  for (int i = 0; i < 30; ++i) {
    sin_pantalla.cuadro(pantalla, sala, ImVec2(900, 400));
  }
  const auto desde = std::chrono::steady_clock::now();
  for (int i = 0; i < 1000; ++i) {
    sin_pantalla.cuadro(pantalla, sala, ImVec2(900, 400));
  }
  MESSAGE("servidor con 150 tarjetas de archivos y 7 subidas en curso: "
          << std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - desde).count() / 1000
          << " us por cuadro, " << ImGui::GetDrawData()->TotalVtxCount << " vertices");
}

TEST_CASE("Un archivo ya bajado se pide comprobar una sola vez, su tarjeta sale de lo recordado y avisa si cambió o no está") {
  using ventrik::cliente::Falla;
  using ventrik::cliente::Fase;
  const auto es = ventrik::elegir_idioma("es");
  Adjunto adjunto{};
  adjunto.id.fill(1);
  adjunto.nombre = "foto.png";
  adjunto.tamano = 4096;
  adjunto.marca = static_cast<std::uint8_t>(EstadoArchivo::analizado);
  ventrik::cliente::VistaDeArchivo vista{};
  vista.archivo = adjunto.id;
  vista.tamano = 4096;
  vista.fase = Fase::comprobando;
  auto tarjeta = ui::tarjeta_de(es, &adjunto, &vista);
  CHECK(tarjeta.detalle == "Comprobando el archivo\xE2\x80\xA6");
  CHECK(tarjeta.boton == ui::Boton::ninguno);
  CHECK(tarjeta.ruta.empty());
  vista.fase = Fase::fallo;
  vista.falla = Falla::cambio_en_la_carpeta;
  tarjeta = ui::tarjeta_de(es, &adjunto, &vista);
  CHECK(tarjeta.detalle == "El archivo de tu carpeta cambi\xC3\xB3: no es el que bajaste");
  CHECK(tarjeta.boton == ui::Boton::descargar);
  CHECK(tarjeta.color == ui::color::amarillo);
  CHECK(tarjeta.ruta.empty());
  vista.falla = Falla::no_esta_en_la_carpeta;
  tarjeta = ui::tarjeta_de(es, &adjunto, &vista);
  CHECK(tarjeta.detalle == "Ya no est\xC3\xA1 en tu carpeta de descargas");
  CHECK(tarjeta.boton == ui::Boton::descargar);
  CHECK(tarjeta.color == ui::color::apagado);
  vista.falla = Falla::huella_distinta;
  CHECK(ui::tarjeta_de(es, &adjunto, &vista).color == ui::color::rojo);
  vista.fase = Fase::lista;
  vista.falla = Falla::ninguna;
  vista.ruta = L"C:\\x\\foto.png";
  vista.sin_huella = true;
  tarjeta = ui::tarjeta_de(es, &adjunto, &vista);
  CHECK(tarjeta.sin_huella);
  CHECK(tarjeta.color == ui::color::amarillo);
  CHECK(tarjeta.detalle ==
        "4 KB, descargado \xC2\xB7 No se pudo comprobar la huella: solo coinciden nombre y tama\xC3\xB1o");
  CHECK(tarjeta.boton == ui::Boton::mostrar);
  CHECK(tarjeta.ruta == L"C:\\x\\foto.png");
  vista.sin_huella = false;
  CHECK_FALSE(ui::tarjeta_de(es, &adjunto, &vista).sin_huella);

  SinPantalla sin_pantalla(1.0f, ImVec2(1376, 768));
  const auto preparar = [](EstadoArchivo estado) {
    auto sala = sala_con_archivos(2);
    EstadoDeArchivo cambio;
    cambio.archivo.fill(2);
    cambio.canal = 1;
    cambio.estado = static_cast<std::uint8_t>(estado);
    sala.aplicar(cambio);
    return sala;
  };
  const auto pedidos_en = [&sin_pantalla](ventrik::cliente::Sala& sala, ui::PantallaServidor& pantalla) {
    std::vector<Adjunto> pedidos;
    for (int i = 0; i < 4; ++i) {
      const auto pedido = sin_pantalla.cuadro(pantalla, sala, ImVec2(5, 5));
      pedidos.insert(pedidos.end(), pedido.comprobar.begin(), pedido.comprobar.end());
    }
    return pedidos;
  };
  auto bloqueada = preparar(EstadoArchivo::bloqueado);
  auto pantalla_bloqueada = pantalla_servidor();
  pantalla_bloqueada.tamano_maximo = 500ull * 1024 * 1024;
  CHECK(pedidos_en(bloqueada, pantalla_bloqueada).empty());
  auto borrada = preparar(EstadoArchivo::ya_no_esta);
  auto pantalla_borrada = pantalla_servidor();
  pantalla_borrada.tamano_maximo = 500ull * 1024 * 1024;
  CHECK(pedidos_en(borrada, pantalla_borrada).size() == 1u);
  auto sala = preparar(EstadoArchivo::analizado);
  auto pantalla = pantalla_servidor();
  pantalla.tamano_maximo = 500ull * 1024 * 1024;
  const auto pedidos = pedidos_en(sala, pantalla);
  REQUIRE(pedidos.size() == 1u);
  CHECK(pedidos[0].id[0] == 2);
  CHECK(pantalla.comprobados.count(pedidos[0].id) == 1u);

  const ImVec2 desde(380, 380);
  const ImVec2 hasta(760, 665);
  const auto dibujar = [&] {
    for (int i = 0; i < 3; ++i) {
      sin_pantalla.cuadro(pantalla, sala, ImVec2(5, 5));
    }
  };
  ventrik::cliente::VistaDeArchivo recordada{};
  recordada.canal = 1;
  recordada.archivo.emplace();
  recordada.archivo->fill(2);
  recordada.nombre = "juego.exe";
  recordada.tamano = 24690;
  recordada.hecho = 24690;
  recordada.fase = Fase::lista;
  recordada.ruta = L"C:\\x\\juego.exe";
  recordada.huella.fill(3);
  pantalla.recordados = {recordada};
  dibujar();
  REQUIRE(tocar_hasta(sin_pantalla, pantalla, sala, desde, hasta, 6,
                      [&pantalla](const ui::PedidoServidor&) { return !pantalla.por_abrir.empty(); }));
  CHECK(pantalla.por_abrir == L"C:\\x\\juego.exe");
  sin_pantalla.apretar(ImGuiKey_Escape);
  dibujar();
  CHECK(pantalla.por_abrir.empty());

  auto en_curso = recordada;
  en_curso.id = 77;
  en_curso.fase = Fase::pasando;
  en_curso.hecho = 1000;
  en_curso.ruta.clear();
  pantalla.archivos = {en_curso};
  dibujar();
  const auto cancelar = tocar_hasta(sin_pantalla, pantalla, sala, desde, hasta, 8,
                                    [](const ui::PedidoServidor& p) { return p.cancelar.has_value(); });
  REQUIRE(cancelar);
  CHECK(*cancelar->cancelar == 77u);

  auto terminada = recordada;
  terminada.id = 77;
  auto cambiada = recordada;
  cambiada.fase = Fase::fallo;
  cambiada.falla = Falla::cambio_en_la_carpeta;
  cambiada.ruta.clear();
  pantalla.archivos = {terminada};
  pantalla.recordados = {cambiada};
  dibujar();
  const auto bajar = tocar_hasta(sin_pantalla, pantalla, sala, desde, hasta, 8,
                                 [](const ui::PedidoServidor& p) { return p.bajar.has_value(); });
  REQUIRE(bajar);
  CHECK(bajar->bajar->first.id[0] == 2);

  auto nueva = en_curso;
  nueva.id = 78;
  pantalla.recordados.clear();
  pantalla.archivos = {terminada, nueva};
  dibujar();
  const auto la_ultima = tocar_hasta(sin_pantalla, pantalla, sala, desde, hasta, 8,
                                     [](const ui::PedidoServidor& p) { return p.cancelar.has_value(); });
  REQUIRE(la_ultima);
  CHECK(*la_ultima->cancelar == 78u);
}

TEST_CASE("Si un archivo ya bajado cambió o no se pudo comprobar, el aviso lo dice y solo abre lo que se aceptó") {
  using ventrik::cliente::Fase;
  SinPantalla sin_pantalla(1.0f, ImVec2(1376, 768));
  auto sala = sala_con_archivos(2);
  EstadoDeArchivo analizado;
  analizado.archivo.fill(2);
  analizado.canal = 1;
  analizado.estado = static_cast<std::uint8_t>(EstadoArchivo::analizado);
  sala.aplicar(analizado);
  auto pantalla = pantalla_servidor();
  pantalla.tamano_maximo = 500ull * 1024 * 1024;
  const auto dibujar = [&] {
    for (int i = 0; i < 3; ++i) {
      sin_pantalla.cuadro(pantalla, sala, ImVec2(5, 5));
    }
  };
  dibujar();
  pantalla.por_abrir = L"C:\\x\\foto.png";
  pantalla.por_abrir_cambio = true;
  sin_pantalla.cuadro(pantalla, sala, ImVec2(5, 5));
  bool abrio = false;
  REQUIRE(tocar_hasta(sin_pantalla, pantalla, sala, ImVec2(480, 300), ImVec2(900, 560), 8,
                      [&](const ui::PedidoServidor& p) {
                        abrio = abrio || p.abrir.has_value();
                        return pantalla.por_abrir.empty();
                      }));
  CHECK_FALSE(abrio);
  CHECK_FALSE(pantalla.por_abrir_cambio);
  pantalla.por_abrir = L"C:\\x\\foto.png";
  pantalla.por_abrir_cambio = true;
  sin_pantalla.cuadro(pantalla, sala, ImVec2(5, 5));
  sin_pantalla.apretar(ImGuiKey_Escape);
  CHECK_FALSE(sin_pantalla.cuadro(pantalla, sala, ImVec2(5, 5)).abrir);
  CHECK_FALSE(sin_pantalla.cuadro(pantalla, sala, ImVec2(5, 5)).abrir);
  CHECK(pantalla.por_abrir.empty());
  CHECK_FALSE(pantalla.por_abrir_cambio);

  ventrik::cliente::VistaDeArchivo vista{};
  vista.canal = 1;
  vista.id = 77;
  vista.archivo.emplace();
  vista.archivo->fill(2);
  vista.nombre = "foto.png";
  vista.tamano = 4096;
  vista.hecho = 4096;
  vista.fase = Fase::lista;
  vista.ruta = L"C:\\x\\foto.png";
  vista.huella.fill(5);
  vista.sin_huella = true;
  pantalla.recordados = {vista};
  dibujar();
  REQUIRE(tocar_hasta(sin_pantalla, pantalla, sala, ImVec2(380, 380), ImVec2(760, 665), 6,
                      [&pantalla](const ui::PedidoServidor&) { return !pantalla.por_abrir.empty(); }));
  CHECK(pantalla.por_abrir_sin_huella);
  CHECK_FALSE(pantalla.por_abrir_sin_marca);
  CHECK_FALSE(pantalla.por_abrir_cambio);
  const auto abrir = tocar_hasta(sin_pantalla, pantalla, sala, ImVec2(480, 300), ImVec2(900, 560), 8,
                                 [](const ui::PedidoServidor& p) { return p.abrir.has_value(); });
  REQUIRE(abrir);
  CHECK(*abrir->abrir == L"C:\\x\\foto.png");
  CHECK(abrir->abrir_sin_huella);
  sin_pantalla.cuadro(pantalla, sala, ImVec2(5, 5));
  CHECK(pantalla.por_abrir.empty());
  CHECK_FALSE(pantalla.por_abrir_sin_huella);

  vista.sin_huella = false;
  pantalla.recordados = {vista};
  dibujar();
  const auto directo = tocar_hasta(sin_pantalla, pantalla, sala, ImVec2(380, 380), ImVec2(760, 665), 6,
                                   [](const ui::PedidoServidor& p) { return p.abrir.has_value(); });
  REQUIRE(directo);
  CHECK(*directo->abrir == L"C:\\x\\foto.png");
  CHECK_FALSE(directo->abrir_sin_huella);
  CHECK(pantalla.por_abrir.empty());

  vista.sin_huella = true;
  vista.sin_marca = true;
  pantalla.recordados = {vista};
  dibujar();
  REQUIRE(tocar_hasta(sin_pantalla, pantalla, sala, ImVec2(380, 380), ImVec2(760, 665), 6,
                      [&pantalla](const ui::PedidoServidor&) { return !pantalla.por_abrir.empty(); }));
  CHECK(pantalla.por_abrir_sin_huella);
  CHECK(pantalla.por_abrir_sin_marca);
  sin_pantalla.apretar(ImGuiKey_Escape);
  dibujar();
  CHECK(pantalla.por_abrir.empty());
}

TEST_CASE("Inicio arranca sin enlace de invitación escrito ni otro esperando") {
  const ventrik::ui::PantallaInicio pantalla;
  CHECK(pantalla.enlace[0] == 0);
  CHECK(pantalla.lectura == ventrik::cliente::LecturaDeInvitacion::vacia);
  CHECK(pantalla.otro_enlace.empty());
}

namespace {
std::string enlace_publico(std::uint8_t secreto, std::uint16_t puerto) {
  ventrik::protocolo::EnlaceDeInvitacion enlace;
  enlace.secreto.fill(secreto);
  enlace.huella.fill(0x5A);
  ventrik::red::Direccion donde;
  donde.ipv4 = 0xC8010203u;
  donde.puerto = puerto;
  enlace.caminos.directos.push_back({ventrik::protocolo::TipoDeCamino::ipv4, donde, {}});
  return ventrik::protocolo::armar_enlace(enlace);
}
}

TEST_CASE("Inicio: un enlace que llega llena dirección y huella, y los que llegan después no pisan el que mirás") {
  ui::PantallaInicio pantalla;
  const std::string primero = enlace_publico(1, 7700);
  ui::llegar_enlace(pantalla, primero);
  CHECK(pantalla.lectura == ventrik::cliente::LecturaDeInvitacion::enlace);
  CHECK(std::string(pantalla.enlace.data()) == primero);
  CHECK(std::string(pantalla.direccion.data()) == "200.1.2.3:7700");
  ventrik::cifrado::Huella::Bytes huella{};
  huella.fill(0x5A);
  CHECK(std::string(pantalla.huella.data()) == ventrik::cifrado::Huella(huella).a_texto());
  ui::llegar_enlace(pantalla, primero);
  CHECK(pantalla.otro_enlace.empty());
  for (std::uint16_t i = 0; i < 10; ++i) {
    ui::llegar_enlace(pantalla, enlace_publico(2, static_cast<std::uint16_t>(7701 + i)));
  }
  CHECK(std::string(pantalla.enlace.data()) == primero);
  CHECK(std::string(pantalla.direccion.data()) == "200.1.2.3:7700");
  CHECK(pantalla.otro_enlace == enlace_publico(2, 7710));
  ui::llegar_enlace(pantalla, std::string(2000, 'A'));
  CHECK(pantalla.otro_enlace == enlace_publico(2, 7710));
  ui::elegir_otro_enlace(pantalla, false);
  CHECK(pantalla.otro_enlace.empty());
  CHECK(std::string(pantalla.enlace.data()) == primero);
  ui::llegar_enlace(pantalla, enlace_publico(3, 7800));
  ui::elegir_otro_enlace(pantalla, true);
  CHECK(pantalla.otro_enlace.empty());
  CHECK(std::string(pantalla.enlace.data()) == enlace_publico(3, 7800));
  CHECK(std::string(pantalla.direccion.data()) == "200.1.2.3:7800");
}

TEST_CASE("Inicio: un enlace roto o un código corto no llenan la dirección, y un enlace vacío no cuenta como mirado") {
  ui::PantallaInicio roto;
  ui::poner(roto.direccion, "10.0.0.1:7700");
  ui::llegar_enlace(roto, "ventrik://invitar/roto");
  CHECK(roto.lectura == ventrik::cliente::LecturaDeInvitacion::ilegible);
  CHECK(std::string(roto.direccion.data()) == "10.0.0.1:7700");
  ui::PantallaInicio con_codigo;
  ui::llegar_enlace(con_codigo, "K7Q2-XPLM");
  CHECK(con_codigo.lectura == ventrik::cliente::LecturaDeInvitacion::codigo);
  CHECK(std::string(con_codigo.direccion.data()).empty());
  ui::PantallaInicio vacia;
  ui::llegar_enlace(vacia, "");
  ui::llegar_enlace(vacia, enlace_publico(4, 7700));
  CHECK(vacia.otro_enlace.empty());
  CHECK(vacia.lectura == ventrik::cliente::LecturaDeInvitacion::enlace);
}

TEST_CASE("Inicio con un enlace roto, un código o \"Llegó otro enlace\" se dibuja sin errores, y Escape sigue con el que mirás") {
  SinPantalla sin_pantalla;
  const Guardados guardados = muchos();
  ui::PantallaInicio roto;
  ui::llegar_enlace(roto, "ventrik://invitar/roto");
  recorrer(sin_pantalla, roto, guardados);
  ui::PantallaInicio con_codigo;
  ui::llegar_enlace(con_codigo, "K7Q2-XPLM");
  recorrer(sin_pantalla, con_codigo, guardados);
  ui::PantallaInicio pantalla;
  ui::llegar_enlace(pantalla, enlace_publico(1, 7700));
  recorrer(sin_pantalla, pantalla, guardados);
  ui::llegar_enlace(pantalla, enlace_publico(2, 7700));
  REQUIRE_FALSE(pantalla.otro_enlace.empty());
  sin_pantalla.cuadro(pantalla, guardados, ImVec2(5, 5));
  sin_pantalla.cuadro(pantalla, guardados, ImVec2(5, 5));
  CHECK_FALSE(pantalla.otro_enlace.empty());
  sin_pantalla.apretar(ImGuiKey_Escape);
  sin_pantalla.cuadro(pantalla, guardados, ImVec2(5, 5));
  sin_pantalla.cuadro(pantalla, guardados, ImVec2(5, 5));
  CHECK(pantalla.otro_enlace.empty());
  CHECK(std::string(pantalla.enlace.data()) == enlace_publico(1, 7700));
}

TEST_CASE("Inicio: un enlace con solo el relay se lee y se dibuja sin caerse, y no deja una dirección vieja") {
  ventrik::protocolo::EnlaceDeInvitacion enlace;
  enlace.secreto.fill(6);
  enlace.huella.fill(0x5A);
  ventrik::protocolo::RelayConocido relay;
  relay.nombre = "relay.ejemplo.org";
  relay.camino = {ventrik::protocolo::TipoDeCamino::ipv4, ventrik::red::Direccion{0xC8090909u, 7710}, {}};
  relay.huella.fill(0x22);
  enlace.caminos.relay = relay;
  const std::string solo_relay = ventrik::protocolo::armar_enlace(enlace);
  REQUIRE_FALSE(solo_relay.empty());
  ventrik::cifrado::Huella::Bytes huella{};
  huella.fill(0x5A);
  ui::PantallaInicio pegado;
  ui::poner(pegado.direccion, "10.0.0.1:7700");
  std::copy(solo_relay.begin(), solo_relay.end(), pegado.enlace.begin());
  ui::leer_enlace_escrito(pegado);
  CHECK(pegado.lectura == ventrik::cliente::LecturaDeInvitacion::enlace);
  CHECK(std::string(pegado.direccion.data()).empty());
  CHECK(std::string(pegado.huella.data()) == ventrik::cifrado::Huella(huella).a_texto());
  ui::PantallaInicio pantalla;
  ui::poner(pantalla.direccion, "10.0.0.1:7700");
  ui::llegar_enlace(pantalla, solo_relay);
  CHECK(pantalla.lectura == ventrik::cliente::LecturaDeInvitacion::enlace);
  CHECK(std::string(pantalla.direccion.data()).empty());
  CHECK(std::string(pantalla.huella.data()) == ventrik::cifrado::Huella(huella).a_texto());
  SinPantalla sin_pantalla;
  const Guardados guardados = muchos();
  recorrer(sin_pantalla, pantalla, guardados);
  ui::PantallaInicio otro;
  ui::llegar_enlace(otro, enlace_publico(5, 7700));
  ui::llegar_enlace(otro, solo_relay);
  ui::elegir_otro_enlace(otro, true);
  CHECK(otro.lectura == ventrik::cliente::LecturaDeInvitacion::enlace);
  CHECK(std::string(otro.direccion.data()).empty());
}

TEST_CASE("Invitar gente arranca sin invitación a la vista ni pedidos") {
  const ventrik::ui::PantallaInvitar pantalla;
  CHECK_FALSE(pantalla.vista.has_value());
  CHECK(pantalla.activas.empty());
  const ventrik::ui::PedidoInvitar pedido;
  CHECK_FALSE(pedido.crear.has_value());
}


namespace {
std::vector<std::string> copias_de_invitar;

ui::PantallaInvitar invitar_lleno() {
  ui::PantallaInvitar pantalla;
  pantalla.idioma = ventrik::elegir_idioma("es");
  pantalla.conectado = true;
  pantalla.huella = "CTBC-P44I-2FC4-QX7M-AB3D-EFGH-JKLM-NPQR-STUV-WXYZ-2345-67AB-CD";
  pantalla.vista = ui::InvitacionALaVista{3, "ventrik://invitar/completo", "ventrik://K7Q2-XPLM", "K7Q2-XPLM",
                                          "relay.ejemplo.org", {}};
  pantalla.vista->opciones.sin_contrasena = true;
  ventrik::protocolo::InvitacionInfo comun;
  comun.id = 3;
  comun.creador = "Ana";
  comun.vence_ms = ventrik::cliente::ahora_ms() + 86400000;
  ventrik::protocolo::InvitacionInfo de_un_uso = comun;
  de_un_uso.id = 4;
  de_un_uso.un_solo_uso = true;
  de_un_uso.usos_maximos = 1;
  de_un_uso.usos = 1;
  de_un_uso.usada_por = "Un nombre bastante largo, de 32";
  ventrik::protocolo::InvitacionInfo anulada = comun;
  anulada.id = 5;
  anulada.anulada = true;
  ventrik::protocolo::InvitacionInfo sin_vencer = comun;
  sin_vencer.id = 6;
  sin_vencer.vence_ms = 0;
  sin_vencer.usos = 7;
  pantalla.activas = {comun, de_un_uso, anulada, sin_vencer};
  return pantalla;
}

ui::PedidoInvitar invitar(SinPantalla& sin_pantalla, ui::PantallaInvitar& pantalla, ImVec2 mouse, bool clic = false) {
  ui::PedidoInvitar pedido;
  sin_pantalla.cuadro([&] { pedido = ui::dibujar_invitar(pantalla); }, mouse, clic);
  return pedido;
}

std::vector<ui::PedidoInvitar> barrer_invitar(SinPantalla& sin_pantalla, ui::PantallaInvitar& pantalla) {
  std::vector<ui::PedidoInvitar> pedidos;
  for (float y = 70; y < 1100; y += 12) {
    for (float x = 30; x < 1250; x += 60) {
      for (const bool clic : {false, true, false}) {
        pedidos.push_back(invitar(sin_pantalla, pantalla, ImVec2(x, y), clic));
      }
      invitar(sin_pantalla, pantalla, ImVec2(5, 1190));
      sin_pantalla.apretar(ImGuiKey_Escape);
      pantalla.copiado = false;
    }
  }
  return pedidos;
}
}

TEST_CASE("Invitar gente se dibuja, crea, anula y copia, y con la opción del nivel solo pide invitaciones de un uso") {
  SinPantalla sin_pantalla(1.0f, ImVec2(1280, 1200));
  ImGui::GetPlatformIO().Platform_SetClipboardTextFn = [](ImGuiContext*, const char* texto) {
    copias_de_invitar.push_back(texto);
  };
  for (const bool solo_un_uso : {false, true}) {
    CAPTURE(solo_un_uso);
    auto pantalla = invitar_lleno();
    pantalla.solo_un_uso = solo_un_uso;
    if (solo_un_uso) {
      pantalla.opciones.vence = 6;
      pantalla.opciones.usos = 0;
    }
    copias_de_invitar.clear();
    bool crear = false;
    bool crear_un_uso = false;
    std::vector<std::uint32_t> anuladas;
    for (const auto& pedido : barrer_invitar(sin_pantalla, pantalla)) {
      if (pedido.anular) {
        anuladas.push_back(*pedido.anular);
      }
      if (pedido.crear) {
        CHECK(ventrik::protocolo::es_opciones_de_invitacion_validas(*pedido.crear));
        (pedido.crear->un_solo_uso ? crear_un_uso : crear) = true;
        if (solo_un_uso || pedido.crear->un_solo_uso) {
          CHECK(ventrik::protocolo::kUsosDeInvitacion[pedido.crear->usos] == 1);
        }
        if (solo_un_uso) {
          CHECK(ventrik::protocolo::kVencimientosDeInvitacion[pedido.crear->vence] != 0);
        }
      }
    }
    CHECK(crear);
    CHECK(crear_un_uso);
    for (const char* esperado : {"ventrik://K7Q2-XPLM", "ventrik://invitar/completo"}) {
      CAPTURE(esperado);
      CHECK(std::find(copias_de_invitar.begin(), copias_de_invitar.end(), esperado) != copias_de_invitar.end());
    }
    for (const std::uint32_t id : {3u, 6u}) {
      CHECK(std::find(anuladas.begin(), anuladas.end(), id) != anuladas.end());
    }
    for (const std::uint32_t id : {4u, 5u}) {
      CHECK(std::find(anuladas.begin(), anuladas.end(), id) == anuladas.end());
    }
  }
}

TEST_CASE("Invitar gente: si el servidor niega crear por el nivel, pasa a ofrecer solo invitaciones de un uso") {
  SinPantalla sin_pantalla(1.0f, ImVec2(1280, 1200));
  ImGui::GetPlatformIO().Platform_SetClipboardTextFn = [](ImGuiContext*, const char* texto) { copiado_de_prueba = texto; };
  using ventrik::protocolo::MotivoNegado;
  using ventrik::protocolo::TipoMensaje;
  auto pantalla = invitar_lleno();
  pantalla.opciones.vence = 6;
  pantalla.opciones.usos = 0;
  for (const auto& negado : {ventrik::protocolo::Negado{TipoMensaje::pedir_invitaciones, MotivoNegado::invitacion_invalida},
                             ventrik::protocolo::Negado{TipoMensaje::crear_invitacion, MotivoNegado::sin_permiso}}) {
    pantalla.cargando = true;
    pantalla.error.clear();
    ui::negar_invitacion(pantalla, negado);
    CHECK_FALSE(pantalla.cargando);
    CHECK_FALSE(pantalla.error.empty());
    CHECK_FALSE(pantalla.solo_un_uso);
  }
  pantalla.cargando = true;
  ui::negar_invitacion(pantalla, {TipoMensaje::crear_invitacion, MotivoNegado::invitacion_invalida});
  CHECK_FALSE(pantalla.cargando);
  CHECK_FALSE(pantalla.error.empty());
  CHECK(pantalla.solo_un_uso);
  pantalla.error.clear();
  bool crear = false;
  for (const auto& pedido : barrer_invitar(sin_pantalla, pantalla)) {
    if (pedido.crear) {
      crear = true;
      CHECK(ventrik::protocolo::kUsosDeInvitacion[pedido.crear->usos] == 1);
      CHECK(ventrik::protocolo::kVencimientosDeInvitacion[pedido.crear->vence] != 0);
    }
  }
  CHECK(crear);
}

TEST_CASE("Invitar gente sin conexión o cargando no pide nada, y sin invitación a la vista crea pero no copia") {
  SinPantalla sin_pantalla(1.0f, ImVec2(1280, 1200));
  ImGui::GetPlatformIO().Platform_SetClipboardTextFn = [](ImGuiContext*, const char* texto) { copiado_de_prueba = texto; };
  auto sin_conexion = invitar_lleno();
  sin_conexion.conectado = false;
  auto cargando = invitar_lleno();
  cargando.cargando = true;
  cargando.activas.clear();
  auto sin_vista = invitar_lleno();
  sin_vista.vista.reset();
  for (auto* pantalla : {&sin_conexion, &cargando, &sin_vista}) {
    copiado_de_prueba.clear();
    bool crear = false;
    for (const auto& pedido : barrer_invitar(sin_pantalla, *pantalla)) {
      crear = crear || pedido.crear.has_value();
      if (pantalla != &sin_vista) {
        CHECK_FALSE(pedido.anular);
      }
    }
    CHECK(crear == (pantalla == &sin_vista));
    CHECK(copiado_de_prueba.empty());
  }
}

TEST_CASE("Invitar gente: Escape o Volver cierran") {
  SinPantalla sin_pantalla;
  auto pantalla = invitar_lleno();
  invitar(sin_pantalla, pantalla, ImVec2(5, 5));
  sin_pantalla.apretar(ImGuiKey_Escape);
  CHECK(invitar(sin_pantalla, pantalla, ImVec2(5, 5)).cerrar);
  bool cerro = false;
  for (float x = 10; x < 200 && !cerro; x += 10) {
    for (const bool clic : {false, true, false}) {
      cerro = invitar(sin_pantalla, pantalla, ImVec2(x, 27), clic).cerrar || cerro;
    }
  }
  CHECK(cerro);
}

TEST_CASE("banco de Invitar gente" * doctest::skip()) {
  SinPantalla sin_pantalla(1.0f, ImVec2(1376, 768));
  auto pantalla = invitar_lleno();
  for (int i = 0; i < 100; ++i) {
    pantalla.activas.push_back(pantalla.activas[i % 4]);
    pantalla.activas.back().id = static_cast<std::uint32_t>(100 + i);
  }
  for (int i = 0; i < 30; ++i) {
    invitar(sin_pantalla, pantalla, ImVec2(600, 400));
  }
  const auto desde = std::chrono::steady_clock::now();
  for (int i = 0; i < 1000; ++i) {
    invitar(sin_pantalla, pantalla, ImVec2(600, 400));
  }
  MESSAGE("Invitar gente: "
          << std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - desde).count() / 1000
          << " us por cuadro, " << ImGui::GetDrawData()->TotalVtxCount << " vertices");
}

TEST_CASE("En Hostear, Solo con invitación se prende en el asistente, va en la creación y en la configuración no se cambia") {
  SinPantalla sin_pantalla(1.0f, ImVec2(1280, 1300));
  auto pantalla = asistente_es();
  hostear(sin_pantalla, pantalla, ImVec2(5, 5));
  for (float y = 290; y < 400 && !pantalla.solo_con_invitacion; y += 6) {
    for (float x = 340; x < 700 && !pantalla.solo_con_invitacion; x += 20) {
      tocar_hostear(sin_pantalla, pantalla, ImVec2(x, y));
    }
  }
  REQUIRE(pantalla.solo_con_invitacion);
  ui::poner(pantalla.nombre, "Casa");
  ventrik::elegir_nivel(pantalla.seguridad, ventrik::Nivel::basico);
  pantalla.paso = ui::Paso::revisar;
  hostear(sin_pantalla, pantalla, ImVec2(5, 5));
  std::optional<ui::Creacion> creacion;
  for (auto& pedido : tocar_hostear(sin_pantalla, pantalla, ImVec2(1188, 850))) {
    if (pedido.crear) {
      creacion = std::move(pedido.crear);
    }
  }
  REQUIRE(creacion);
  CHECK(creacion->solo_con_invitacion);

  auto configurando = configuracion_llena(true);
  hostear(sin_pantalla, configurando, ImVec2(5, 5));
  for (float y = 200; y < 420; y += 6) {
    for (float x = 340; x < 700; x += 20) {
      tocar_hostear(sin_pantalla, configurando, ImVec2(x, y));
    }
  }
  CHECK_FALSE(configurando.solo_con_invitacion);
}

TEST_CASE("En Hostear, el paso Invitar se abre solo en la configuración y pide crear y anular invitaciones") {
  SinPantalla sin_pantalla(1.0f, ImVec2(1280, 1300));
  ImGui::GetPlatformIO().Platform_SetClipboardTextFn = [](ImGuiContext*, const char* texto) { copiado_de_prueba = texto; };
  const auto barrer_lista = [&](ui::PantallaHostear& pantalla) {
    bool llego = false;
    for (float y = 70; y < 760 && !llego; y += 8) {
      tocar_hostear(sin_pantalla, pantalla, ImVec2(150, y));
      llego = pantalla.paso == ui::Paso::invitar;
      pantalla.paso = ui::Paso::nombre;
    }
    return llego;
  };
  auto asistente = asistente_es();
  CHECK_FALSE(barrer_lista(asistente));
  for (const bool de_un_uso : {false, true}) {
    CAPTURE(de_un_uso);
    auto pantalla = configuracion_llena(true);
    CHECK(barrer_lista(pantalla));
    pantalla.paso = ui::Paso::invitar;
    pantalla.invitar = invitar_lleno();
    pantalla.seguridad.opciones[ventrik::Opcion::invitaciones_de_un_uso] = de_un_uso ? 1 : 0;
    pantalla.invitar.opciones.vence = 6;
    bool crear = false;
    bool anular = false;
    for (float y = 150; y < 1250; y += 12) {
      for (float x = 340; x < 1260; x += 60) {
        for (const auto& pedido : tocar_hostear(sin_pantalla, pantalla, ImVec2(x, y))) {
          CHECK_FALSE(pedido.crear);
          anular = anular || pedido.invitar.anular.has_value();
          if (pedido.invitar.crear) {
            crear = true;
            CHECK(ventrik::protocolo::es_opciones_de_invitacion_validas(*pedido.invitar.crear));
            if (de_un_uso) {
              CHECK(ventrik::protocolo::kUsosDeInvitacion[pedido.invitar.crear->usos] == 1);
              CHECK(ventrik::protocolo::kVencimientosDeInvitacion[pedido.invitar.crear->vence] != 0);
            }
          }
        }
        hostear(sin_pantalla, pantalla, ImVec2(5, 1290));
        sin_pantalla.apretar(ImGuiKey_Escape);
        pantalla.paso = ui::Paso::invitar;
      }
    }
    CHECK(crear);
    CHECK(anular);
  }
}

TEST_CASE("El ▾ del servidor abre Invitar gente solo para el dueño o los admins") {
  for (const bool dueno : {true, false}) {
    CAPTURE(dueno);
    SinPantalla sin_pantalla(1.0f, ImVec2(1376, 768));
    auto sala = sala_llena(dueno, 4, 3, 5);
    auto pantalla = pantalla_servidor();
    bool invitar = false;
    sin_pantalla.cuadro(pantalla, sala, ImVec2(5, 5));
    for (float y = 56; y < 100 && !invitar; y += 4) {
      if (!hay_ventana_emergente()) {
        for (const bool clic : {false, true, false}) {
          sin_pantalla.cuadro(pantalla, sala, ImVec2(150, 20), clic);
        }
      }
      for (const bool clic : {false, true, false}) {
        invitar = sin_pantalla.cuadro(pantalla, sala, ImVec2(100, y), clic).invitar || invitar;
      }
      pantalla.abrir_avisos = false;
      sin_pantalla.apretar(ImGuiKey_Escape);
      sin_pantalla.cuadro(pantalla, sala, ImVec2(5, 5));
    }
    CHECK(invitar == dueno);
  }
}
