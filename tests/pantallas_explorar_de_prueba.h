#pragma once

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "client/guardados.h"
#include "client/ui/explorar.h"
#include "client/ui/piezas.h"
#include "directorio_fichas_de_prueba.h"

struct IUnknown;
#include <d3d9.h>

#include <doctest/doctest.h>
#include <imgui.h>
#include <imgui_impl_null.h>
#include <imgui_internal.h>

namespace pantalla_de_prueba {

namespace ui = ventrik::ui;
namespace cliente = ventrik::cliente;
namespace protocolo = ventrik::protocolo;
namespace red = ventrik::red;

constexpr std::uint64_t kFecha = 1760000000000ull;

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

  ImVec2 tamano() const { return tamano_; }

 private:
  ImVec2 tamano_;
  ImGuiKey soltar_ = ImGuiKey_None;
};

using Zona = void (*)(ui::PantallaExplorar&, ui::PedidoExplorar&, ImVec2, ImVec2);
using Dibujo = std::function<ui::PedidoExplorar(ImVec2 mouse, bool clic)>;

struct Pedidos {
  std::set<std::size_t> elegir;
  std::set<std::size_t> conectar_ficha;
  std::set<std::size_t> estrella;
  std::set<std::size_t> conectar_guardado;
  std::set<std::size_t> directorio;
  std::set<int> pestanas;
  std::map<int, std::vector<float>> x_de_pestana;
  int bajar_de_nuevo = 0;
  int volver = 0;
  int cuadros = 0;
  int mezclados = 0;
  std::size_t mas_relays = 0;

  void sumar(const ui::PedidoExplorar& pedido, ImVec2 mouse) {
    ++cuadros;
    int familias = 0;
    if (pedido.elegir) {
      elegir.insert(*pedido.elegir);
      ++familias;
    }
    if (pedido.conectar_ficha) {
      conectar_ficha.insert(*pedido.conectar_ficha);
      ++familias;
    }
    if (pedido.estrella) {
      estrella.insert(*pedido.estrella);
      ++familias;
    }
    if (pedido.conectar_guardado) {
      conectar_guardado.insert(*pedido.conectar_guardado);
    }
    if (pedido.directorio) {
      directorio.insert(*pedido.directorio);
    }
    if (pedido.pestana) {
      pestanas.insert(static_cast<int>(*pedido.pestana));
      x_de_pestana[static_cast<int>(*pedido.pestana)].push_back(mouse.x);
    }
    bajar_de_nuevo += pedido.bajar_de_nuevo ? 1 : 0;
    volver += pedido.volver ? 1 : 0;
    mezclados += familias > 1 ? 1 : 0;
    mas_relays = std::max(mas_relays, pedido.relays_visibles.size());
  }

  bool nada() const {
    return elegir.empty() && conectar_ficha.empty() && estrella.empty() && conectar_guardado.empty() &&
           directorio.empty() && pestanas.empty() && bajar_de_nuevo == 0 && volver == 0;
  }
};

inline Pedidos barrer(const Dibujo& dibujo, ImVec2 hasta, bool con_clic, const std::function<void()>& antes = {},
                      float fino_x = 29.0f, float fino_y = 13.0f) {
  Pedidos pedidos;
  const float paso_x = con_clic ? fino_x : 53.0f;
  const float paso_y = con_clic ? fino_y : 37.0f;
  for (float y = 5; y < hasta.y; y += paso_y) {
    for (float x = 5; x < hasta.x; x += paso_x) {
      for (const bool clic : {false, true, false}) {
        if (clic && !con_clic) {
          continue;
        }
        if (antes) {
          antes();
        }
        pedidos.sumar(dibujo(ImVec2(x, y), clic), ImVec2(x, y));
      }
    }
  }
  return pedidos;
}

inline Dibujo dibujo_de_zona(SinVentana& sin_ventana, ui::PantallaExplorar& pantalla, Zona zona, ImVec2 desde,
                             ImVec2 tamano) {
  return [&sin_ventana, &pantalla, zona, desde, tamano](ImVec2 mouse, bool clic) {
    ui::PedidoExplorar pedido;
    sin_ventana.cuadro([&] { zona(pantalla, pedido, desde, tamano); }, mouse, clic);
    return pedido;
  };
}

inline Dibujo dibujo_de_explorar(SinVentana& sin_ventana, ui::PantallaExplorar& pantalla) {
  return [&sin_ventana, &pantalla](ImVec2 mouse, bool clic) {
    ui::PedidoExplorar pedido;
    sin_ventana.cuadro([&] { pedido = ui::dibujar_explorar(pantalla); }, mouse, clic);
    return pedido;
  };
}

inline bool hay_popup() { return ImGui::GetCurrentContext()->OpenPopupStack.Size > 0; }

inline bool elegir_en_desplegable(const Dibujo& dibujo, ImVec2 hasta,
                                  const std::function<bool(const ui::PedidoExplorar&)>& listo) {
  bool encontrado = false;
  const auto tocar = [&](ImVec2 donde) {
    for (const bool clic : {false, true, false}) {
      if (listo(dibujo(donde, clic))) {
        encontrado = true;
      }
    }
  };
  for (float y = 5; y < hasta.y; y += 13) {
    for (float x = 5; x < hasta.x; x += 29) {
      const ImVec2 cabeza(x, y);
      tocar(cabeza);
      if (encontrado) {
        return true;
      }
      if (!hay_popup()) {
        continue;
      }
      bool abandonar = false;
      for (float bajada = 8; bajada < 240 && !abandonar; bajada += 6) {
        for (const float lado : {-12.0f, 0.0f, 12.0f}) {
          if (!hay_popup()) {
            tocar(cabeza);
          }
          if (encontrado) {
            return true;
          }
          if (!hay_popup()) {
            abandonar = true;
            break;
          }
          tocar(ImVec2(x + lado, y + bajada));
          if (encontrado) {
            return true;
          }
        }
      }
      tocar(ImVec2(1, 1));
      if (encontrado) {
        return true;
      }
    }
  }
  return false;
}

inline protocolo::FichaPublica ficha_numero(std::size_t n) {
  auto ficha = directorio_de_prueba::publica_directa();
  ficha.huella.fill(0);
  ficha.huella[0] = static_cast<std::uint8_t>(n & 0xFF);
  ficha.huella[1] = static_cast<std::uint8_t>((n >> 8) & 0xFF);
  ficha.huella[2] = 1;
  ficha.ficha.nombre = "Servidor " + std::to_string(n);
  ficha.directo = red::Direccion{0x08080000u + static_cast<std::uint32_t>(n), 7700};
  ficha.relay.reset();
  return ficha;
}

inline protocolo::FichaPublica ficha_por_relay_numero(std::size_t n) {
  auto ficha = ficha_numero(n);
  ficha.directo.reset();
  protocolo::RelayDeFicha relay;
  const std::string destino = "198.51.100.20:" + std::to_string(7703 + n % 1000);
  relay.camino = directorio_de_prueba::camino_ip(destino.c_str());
  relay.huella = directorio_de_prueba::huella_de(100);
  ficha.relay = relay;
  ficha.ms_al_relay = 30;
  return ficha;
}

inline std::vector<protocolo::FichaPublica> fichas_numeradas(std::size_t cuantas, bool por_relay = false) {
  std::vector<protocolo::FichaPublica> fichas;
  for (std::size_t i = 0; i < cuantas; ++i) {
    fichas.push_back(por_relay ? ficha_por_relay_numero(i) : ficha_numero(i));
  }
  return fichas;
}

inline ui::PantallaExplorar pantalla_publicos(std::vector<protocolo::FichaPublica> fichas, const char* codigo = "es",
                                              const std::vector<cliente::ServidorGuardado>& guardados = {}) {
  ui::PantallaExplorar pantalla{ventrik::elegir_idioma(codigo)};
  pantalla.pestana = ui::PestanaExplorar::publicos;
  pantalla.publicos.directorios = {"Oficial", "Otro"};
  pantalla.publicos.con_oficial = true;
  cliente::EstadoPublicos estado;
  estado.lista_nueva = true;
  estado.fichas = std::move(fichas);
  estado.fecha_ms = kFecha;
  estado.ultimo = cliente::ResultadoDeLista::nueva;
  pantalla.publicos.ahora_ms = kFecha + 120000;
  ui::recibir_publicos(pantalla.publicos, std::move(estado), guardados);
  return pantalla;
}

inline cliente::Encontrado encontrado_con_huella(const protocolo::FichaPublica& ficha, std::uint32_t ping_ms) {
  cliente::Encontrado encontrado;
  encontrado.direccion = red::Direccion{0xC0A8010Au, 7700};
  encontrado.huella = ficha.huella;
  encontrado.nombre = ficha.ficha.nombre;
  encontrado.ping_ms = ping_ms;
  return encontrado;
}

inline cliente::ServidorGuardado guardado_numero(std::uint8_t n) {
  cliente::ServidorGuardado guardado;
  guardado.direccion = red::Direccion{0xC0A80000u + n, 7700};
  guardado.huella = directorio_de_prueba::huella_de(n);
  guardado.nombre = "Apodo " + std::to_string(n);
  guardado.nombre_servidor = "Servidor guardado " + std::to_string(n);
  return guardado;
}

inline cliente::ServidorGuardado guardado_por_relay(std::uint8_t n) {
  auto guardado = guardado_numero(n);
  protocolo::RelayConocido relay;
  relay.camino = directorio_de_prueba::camino_ip("198.51.100.20:7703");
  relay.huella = directorio_de_prueba::huella_de(100);
  guardado.caminos.relay = relay;
  guardado.direccion = red::normalizada(relay.camino.direccion);
  return guardado;
}

inline const std::vector<std::pair<float, ImVec2>>& escalas_y_tamanos() {
  static const std::vector<std::pair<float, ImVec2>> tabla = {{1.0f, ImVec2(1100, 640)},
                                                             {1.0f, ImVec2(1376, 768)},
                                                             {1.25f, ImVec2(1375, 800)},
                                                             {1.5f, ImVec2(1650, 960)}};
  return tabla;
}

}
