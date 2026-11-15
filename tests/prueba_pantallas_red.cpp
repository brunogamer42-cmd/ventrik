#include <chrono>
#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include <doctest/doctest.h>
#include <imgui.h>
#include <imgui_impl_null.h>
#include <imgui_internal.h>

#include "caminos_de_prueba.h"
#include "client/guardados.h"
#include "client/ui/ajustes.h"
#include "client/ui/piezas.h"
#include "common/protocol/caminos.h"
#include "common/textos.h"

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

  std::vector<float> cuadro(const std::function<void()>& dibujar, ImVec2 mouse, bool clic) {
    ImGui_ImplNull_NewFrame();
    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = tamano_;
    io.AddMousePosEvent(mouse.x, mouse.y);
    io.AddMouseButtonEvent(0, clic);
    if (soltar_ != ImGuiKey_None) {
      io.AddKeyEvent(soltar_, false);
    }
    soltar_ = std::exchange(tecla_, ImGuiKey_None);
    if (soltar_ != ImGuiKey_None) {
      io.AddKeyEvent(soltar_, true);
    }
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

  ui::PedidoAjustes cuadro(ui::PantallaAjustes& pantalla, const Guardados& guardados, ImVec2 mouse,
                           bool clic = false) {
    ui::PedidoAjustes pedido;
    cuadro([&] { pedido = ui::dibujar_ajustes(pantalla, guardados); }, mouse, clic);
    return pedido;
  }

  bool quieta(ui::PantallaAjustes& pantalla, const Guardados& guardados) {
    const auto dibujar = [&] { ui::dibujar_ajustes(pantalla, guardados); };
    cuadro(dibujar, ImVec2(5, 5), false);
    const auto primero = cuadro(dibujar, ImVec2(5, 5), false);
    return cuadro(dibujar, ImVec2(5, 5), false) == primero;
  }

  bool barrer(ui::PantallaAjustes& pantalla, const Guardados& guardados,
              const std::function<bool(const ui::PedidoAjustes&)>& listo) {
    for (float y = 70; y < tamano_.y - 4; y += 16) {
      for (float x = 270; x < tamano_.x - 4; x += 28) {
        for (const bool clic : {false, true, false}) {
          if (listo(cuadro(pantalla, guardados, ImVec2(x, y), clic))) {
            return true;
          }
        }
      }
    }
    return false;
  }

  void apretar(ImGuiKey tecla) { tecla_ = tecla; }

 private:
  ImVec2 tamano_;
  ImGuiKey tecla_ = ImGuiKey_None;
  ImGuiKey soltar_ = ImGuiKey_None;
};

ventrik::protocolo::RelayConocido relay_guardado(std::uint8_t marca) {
  ventrik::protocolo::RelayConocido relay;
  relay.nombre = "relay" + std::to_string(marca) + ".ventrik.example";
  relay.camino = caminos_de_prueba::camino_nombre(relay.nombre, 7703);
  relay.huella.fill(marca);
  return relay;
}

Guardados con_relays(std::uint8_t cuantos) {
  Guardados guardados;
  for (std::uint8_t marca = 1; marca <= cuantos; ++marca) {
    guardados.relays.push_back(relay_guardado(marca));
  }
  return guardados;
}

std::string enlace_de(const ventrik::protocolo::RelayConocido& relay) {
  ventrik::protocolo::EnlaceDeRelay enlace;
  enlace.camino = relay.camino;
  enlace.huella = relay.huella;
  return ventrik::protocolo::armar_enlace(enlace);
}
}

TEST_CASE("Ajustes → Red se dibuja quieta a todos los tamaños, con la lista vacía y llena") {
  for (const float escala : {1.0f, 1.5f, 2.0f}) {
    for (const ImVec2 tamano : {ImVec2(800, 600), ImVec2(1280, 900), ImVec2(1920, 1080)}) {
      SinPantalla sin_pantalla(escala, tamano);
      for (const std::uint8_t cuantos : {std::uint8_t{0}, std::uint8_t{2}, std::uint8_t{8}}) {
        ui::PantallaAjustes pantalla;
        pantalla.seccion = ui::Seccion::red;
        const Guardados guardados = con_relays(cuantos);
        CHECK(sin_pantalla.quieta(pantalla, guardados));
        CHECK(pantalla.seccion == ui::Seccion::red);
      }
    }
  }
}

TEST_CASE("banco de Ajustes → Red" * doctest::skip()) {
  SinPantalla sin_pantalla(1.0f, ImVec2(1376, 768));
  const Guardados guardados = con_relays(8);
  ui::PantallaAjustes pantalla;
  pantalla.seccion = ui::Seccion::red;
  for (int i = 0; i < 30; ++i) {
    sin_pantalla.cuadro(pantalla, guardados, ImVec2(900, 400));
  }
  const auto desde = std::chrono::steady_clock::now();
  for (int i = 0; i < 1000; ++i) {
    sin_pantalla.cuadro(pantalla, guardados, ImVec2(900, 400));
  }
  MESSAGE("Ajustes → Red con 8 relays: "
          << std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - desde).count() / 1000
          << " us por cuadro, " << ImGui::GetDrawData()->TotalVtxCount << " vertices");
}
#include <type_traits>
#include "client/ui/hostear.h"

TEST_CASE("Conexión: el estado y los pedidos tienen la forma del contrato") {
  const ui::RedDelPaso red;
  CHECK(red.config.puerto == 7700);
  CHECK(red.puerto[0] == '\0');
  CHECK(red.placas.empty());
  CHECK(red.firewall == ventrik::servidor::EstadoDelFirewall::no_se_sabe);
  CHECK(red.tipo == ventrik::servidor::TipoDeRed::no_se_sabe);
  CHECK_FALSE(red.sin_upnp);
  CHECK_FALSE(red.puerto_ocupado);
  CHECK_FALSE(red.probando);
  CHECK_FALSE(red.prueba);
  const ui::CambioDeRed cambio;
  CHECK_FALSE(cambio.cambio);
  CHECK_FALSE(cambio.probar);
  const ui::PantallaHostear pantalla;
  CHECK(pantalla.red.config.aparecer_en_red_local);
  const ui::Creacion creacion;
  CHECK(creacion.red.puerto == 7700);
  const ui::PedidoHostear pedido;
  CHECK_FALSE(pedido.probar);
  CHECK_FALSE(pedido.pedir_ip);
  CHECK_FALSE(pedido.red);
  static_assert(std::is_same<decltype(&ui::poner_red), void (*)(ui::RedDelPaso&, const ventrik::protocolo::ConfigDeRed&)>::value,
                "poner_red");
  static_assert(std::is_same<decltype(&ui::ip_local), std::string (*)(const ui::RedDelPaso&)>::value, "ip_local");
  static_assert(std::is_same<decltype(&ui::resumen_de_red),
                             std::string (*)(ventrik::Idioma, const ui::RedDelPaso&, bool)>::value,
                "resumen_de_red");
  static_assert(std::is_same<decltype(&ui::dibujar_puerto_y_placa),
                             float (*)(ventrik::Idioma, ui::RedDelPaso&, bool, ui::CambioDeRed&, float, float, float)>::value,
                "dibujar_puerto_y_placa");
  static_assert(std::is_same<decltype(&ui::dibujar_desde_internet),
                             float (*)(ventrik::Idioma, ui::RedDelPaso&, ui::CambioDeRed&,
                                       std::optional<std::pair<ImVec2, ImVec2>>&, float, float, float)>::value,
                "dibujar_desde_internet");
}

TEST_CASE("Ajustes → Red: Quitar saca el relay y las dos casillas se guardan") {
  SinPantalla sin_pantalla;
  const Guardados dos = con_relays(2);
  ui::PantallaAjustes pantalla;
  pantalla.seccion = ui::Seccion::red;
  Guardados quedan;
  REQUIRE(sin_pantalla.barrer(pantalla, dos, [&](const ui::PedidoAjustes& pedido) {
    if (pedido.guardados && pedido.guardados->relays.size() == 1) {
      quedan = *pedido.guardados;
      return true;
    }
    return false;
  }));
  CHECK((quedan.relays[0].huella == dos.relays[0].huella || quedan.relays[0].huella == dos.relays[1].huella));
  using ventrik::cliente::Ajuste;
  using ventrik::cliente::ajuste_o;
  CHECK(sin_pantalla.barrer(pantalla, dos, [&](const ui::PedidoAjustes& pedido) {
    return pedido.guardados &&
           ajuste_o(*pedido.guardados, Ajuste::usar_relay, ventrik::cliente::kUsarRelayDeFabrica) == 0;
  }));
  CHECK(sin_pantalla.barrer(pantalla, dos, [&](const ui::PedidoAjustes& pedido) {
    return pedido.guardados && ajuste_o(*pedido.guardados, Ajuste::buscar_red_local_al_abrir,
                                        ventrik::cliente::kBuscarRedLocalDeFabrica) == 1;
  }));
  CHECK(ventrik::cliente::kBuscarRedLocalDeFabrica == 0);
  CHECK(pantalla.seccion == ui::Seccion::red);
}

namespace {
ventrik::red::Placa placa_de_prueba(std::string id, std::string nombre, std::uint32_t ipv4, bool de_salida) {
  ventrik::red::Placa placa;
  placa.id = std::move(id);
  placa.nombre = std::move(nombre);
  placa.de_salida = de_salida;
  ventrik::red::IpDePlaca seis;
  seis.red.direccion.familia = ventrik::red::Familia::ipv6;
  seis.red.direccion.ipv6[15] = 1;
  seis.para_invitar = true;
  placa.ips.push_back(seis);
  ventrik::red::IpDePlaca cuatro;
  cuatro.red.direccion.ipv4 = ipv4;
  cuatro.red.prefijo = 24;
  cuatro.para_invitar = true;
  placa.ips.push_back(cuatro);
  return placa;
}

ui::RedDelPaso red_de_prueba() {
  ui::RedDelPaso red;
  ui::poner_red(red, ventrik::protocolo::ConfigDeRed{});
  red.placas.push_back(placa_de_prueba("{a}", "Wi-Fi", 0x0A000005, false));
  red.placas.push_back(placa_de_prueba("{b}", "Ethernet", 0xC0A80114, true));
  return red;
}
}

TEST_CASE("Conexión: poner_red, ip_local y el resumen") {
  using ventrik::cliente::Alcance;
  auto red = red_de_prueba();
  CHECK(std::string(red.puerto.data()) == "7700");
  CHECK(ui::ip_local(red) == "192.168.1.20");
  red.config.placa = "{a}";
  CHECK(ui::ip_local(red) == "10.0.0.5");
  red.config.placa = "{nada}";
  CHECK(ui::ip_local(red).empty());
  red.config.placa.clear();
  red.placas.clear();
  CHECK(ui::ip_local(red).empty());

  const auto es = ventrik::elegir_idioma("es");
  CHECK(ui::resumen_de_red(es, red, false) == "Puerto 7700 · sin probar");
  CHECK(ui::resumen_de_red(es, red, true) == "Puerto 7700, TCP y UDP · sin probar");
  red.prueba = ventrik::cliente::PruebaDesdeInternet{Alcance::responde, std::nullopt,
                                                      ventrik::protocolo::EstadoUpnp::apagado};
  CHECK(ui::resumen_de_red(es, red, false) == "Puerto 7700 · abierto desde internet");
  red.prueba->alcance = Alcance::no_responde;
  CHECK(ui::resumen_de_red(es, red, false) == "Puerto 7700 · cerrado desde internet");
  red.config.usar_relay = true;
  CHECK(ui::resumen_de_red(es, red, false) == "Puerto 7700 · por el relay");
  red.config.usar_relay = false;
  red.prueba->alcance = Alcance::sin_relay;
  CHECK(ui::resumen_de_red(es, red, false) == "Puerto 7700 · sin probar");
  red.config.ocultar_ip = true;
  red.config.puerto = 9000;
  CHECK(ui::resumen_de_red(es, red, false) == "Puerto 9000 · por el relay");
}

TEST_CASE("Conexión: el panel del puerto se dibuja quieto, cambia el puerto y la placa") {
  for (const float escala : {1.0f, 1.5f}) {
    for (const bool configurando : {false, true}) {
      SinPantalla sin_pantalla(escala, ImVec2(900, 700));
      auto red = red_de_prueba();
      ui::CambioDeRed cambio;
      float fin = 0;
      const auto dibujar = [&] {
        fin = ui::dibujar_puerto_y_placa(ventrik::elegir_idioma("es"), red, configurando, cambio, 20 * escala, 20 * escala,
                                         500 * escala);
      };
      sin_pantalla.cuadro(dibujar, ImVec2(5, 5), false);
      const auto primero = sin_pantalla.cuadro(dibujar, ImVec2(5, 5), false);
      CHECK(sin_pantalla.cuadro(dibujar, ImVec2(5, 5), false) == primero);
      CHECK(fin > 200 * escala);
      CHECK(fin < 520 * escala);
      CHECK_FALSE(cambio.cambio);

      const ImVec2 en_el_campo(60 * escala, 59 * escala);
      const auto escribir_puerto = [&](const char* numero) {
        ui::poner(red.puerto, "");
        sin_pantalla.cuadro(dibujar, en_el_campo, true);
        sin_pantalla.cuadro(dibujar, en_el_campo, false);
        for (const char* letra = numero; *letra != '\0'; ++letra) {
          ImGui::GetIO().AddInputCharacter(static_cast<unsigned>(*letra));
        }
        sin_pantalla.cuadro(dibujar, en_el_campo, false);
        sin_pantalla.apretar(ImGuiKey_Enter);
        sin_pantalla.cuadro(dibujar, en_el_campo, false);
        sin_pantalla.cuadro(dibujar, ImVec2(5, 5), false);
      };
      escribir_puerto("80");
      CHECK_FALSE(cambio.cambio);
      CHECK(red.config.puerto == 7700);
      escribir_puerto("9000");
      CHECK(cambio.cambio);
      CHECK(red.config.puerto == 9000);

      cambio = {};
      auto& contexto = *ImGui::GetCurrentContext();
      for (float y = 100 * escala; y < 660 && contexto.OpenPopupStack.Size == 0; y += 4) {
        for (const bool clic : {false, true, false}) {
          sin_pantalla.cuadro(dibujar, ImVec2(200 * escala, y), clic);
        }
      }
      REQUIRE(contexto.OpenPopupStack.Size > 0);
      sin_pantalla.cuadro(dibujar, ImVec2(5, 5), false);
      const ImGuiWindow* lista = contexto.OpenPopupStack[0].Window;
      REQUIRE(lista != nullptr);
      const ImVec2 medio(lista->Pos.x + lista->Size.x / 2, lista->Pos.y + lista->Size.y / 2);
      for (const bool clic : {false, true, false}) {
        sin_pantalla.cuadro(dibujar, medio, clic);
      }
      CHECK(red.config.placa == "{a}");
      CHECK(cambio.cambio);
      CHECK(red.config.puerto == 9000);
    }
  }
}

TEST_CASE("Ajustes → Red: un enlace de relay pide confirmar la huella y recién ahí se agrega") {
  SinPantalla sin_pantalla;
  const Guardados vacios;
  ui::PantallaAjustes pantalla;
  pantalla.seccion = ui::Seccion::red;
  const auto relay = relay_guardado(7);
  ui::poner(pantalla.enlace_relay, enlace_de(relay));
  bool agrego_sin_confirmar = false;
  REQUIRE(sin_pantalla.barrer(pantalla, vacios, [&](const ui::PedidoAjustes& pedido) {
    agrego_sin_confirmar = agrego_sin_confirmar || (pedido.guardados && !pedido.guardados->relays.empty());
    return pantalla.relay_por_confirmar.has_value();
  }));
  CHECK_FALSE(agrego_sin_confirmar);
  CHECK(pantalla.relay_por_confirmar->huella == relay.huella);
  CHECK(pantalla.error_relay.empty());
  CHECK(sin_pantalla.quieta(pantalla, vacios));
  Guardados agregados;
  REQUIRE(sin_pantalla.barrer(pantalla, vacios, [&](const ui::PedidoAjustes& pedido) {
    if (pedido.guardados && pedido.guardados->relays.size() == 1) {
      agregados = *pedido.guardados;
      return true;
    }
    return false;
  }));
  CHECK(agregados.relays[0].huella == relay.huella);
  CHECK(agregados.relays[0].camino.nombre == relay.camino.nombre);
  CHECK_FALSE(pantalla.relay_por_confirmar);
  CHECK(pantalla.seccion == ui::Seccion::red);

  pantalla.relay_por_confirmar = relay;
  sin_pantalla.apretar(ImGuiKey_Escape);
  CHECK_FALSE(sin_pantalla.cuadro(pantalla, vacios, ImVec2(5, 5)).volver);
  sin_pantalla.cuadro(pantalla, vacios, ImVec2(5, 5));
  CHECK_FALSE(pantalla.relay_por_confirmar);
  CHECK(pantalla.seccion == ui::Seccion::red);
}

TEST_CASE("Ajustes → Red: un enlace roto, un relay repetido o la lista llena no se agregan y lo dicen") {
  SinPantalla sin_pantalla;
  const auto error_con = [&](const Guardados& guardados, const std::string& enlace) {
    ui::PantallaAjustes pantalla;
    pantalla.seccion = ui::Seccion::red;
    ui::poner(pantalla.enlace_relay, enlace);
    bool agrego = false;
    sin_pantalla.barrer(pantalla, guardados, [&](const ui::PedidoAjustes& pedido) {
      agrego = agrego || (pedido.guardados && pedido.guardados->relays.size() > guardados.relays.size());
      return !pantalla.error_relay.empty();
    });
    CHECK_FALSE(agrego);
    CHECK_FALSE(pantalla.relay_por_confirmar);
    CHECK(sin_pantalla.quieta(pantalla, guardados));
    return pantalla.error_relay;
  };
  const ventrik::Idioma idioma{};
  CHECK(error_con(Guardados{}, "ventrik://relay/AAAA") ==
        std::string(ventrik::texto(idioma, ventrik::Clave::ajustes_red_enlace_roto)));
  CHECK(error_con(Guardados{}, "https://ventrik.example") ==
        std::string(ventrik::texto(idioma, ventrik::Clave::ajustes_red_enlace_roto)));
  CHECK(error_con(con_relays(3), enlace_de(relay_guardado(2))) ==
        std::string(ventrik::texto(idioma, ventrik::Clave::ajustes_red_repetido)));
  CHECK(error_con(con_relays(8), enlace_de(relay_guardado(9))) ==
        ventrik::con_datos(ventrik::texto(idioma, ventrik::Clave::ajustes_red_lleno), {"8"}));
}

TEST_CASE("Conexión: la caja y las filas de Desde internet se dibujan quietas") {
  using ventrik::cliente::Alcance;
  using ventrik::servidor::EstadoDelFirewall;
  for (const float escala : {1.0f, 1.5f}) {
    SinPantalla sin_pantalla(escala, ImVec2(900, 1400));
    for (int caso = 0; caso < 12; ++caso) {
      auto red = red_de_prueba();
      red.sin_upnp = caso % 3 == 0;
      red.tipo = caso % 4 == 1 ? ventrik::servidor::TipoDeRed::publica : ventrik::servidor::TipoDeRed::privada;
      red.firewall = static_cast<EstadoDelFirewall>(caso % 4);
      if (caso > 4) {
        ventrik::red::Direccion publica;
        publica.ipv4 = 0xCB00712D;
        red.prueba = ventrik::cliente::PruebaDesdeInternet{
            static_cast<Alcance>(caso - 5), caso == 6 ? std::optional<ventrik::red::Direccion>() : publica,
            ventrik::protocolo::EstadoUpnp::abierto};
      }
      ui::CambioDeRed cambio;
      std::optional<std::pair<ImVec2, ImVec2>> caja;
      float fin = 0;
      const auto dibujar = [&] {
        fin = ui::dibujar_desde_internet(ventrik::elegir_idioma("es"), red, cambio, caja, 30 * escala, 40 * escala,
                                        440 * escala);
      };
      sin_pantalla.cuadro(dibujar, ImVec2(5, 5), false);
      const auto primero = sin_pantalla.cuadro(dibujar, ImVec2(5, 5), false);
      CHECK(sin_pantalla.cuadro(dibujar, ImVec2(5, 5), false) == primero);
      REQUIRE(caja);
      CHECK(caja->first.x == 30 * escala);
      CHECK(caja->first.y == 40 * escala);
      CHECK(caja->second.x == 470 * escala);
      CHECK(caja->second.y > 150 * escala);
      CHECK(fin > caja->second.y + 60 * escala);
      CHECK(fin < 1300);
      CHECK_FALSE(cambio.cambio);
      CHECK_FALSE(cambio.probar);
    }
  }
}


namespace {
template <typename Listo>
bool barrer_panel(SinPantalla& sin_pantalla, const std::function<void()>& dibujar, float escala, Listo&& listo) {
  for (float y = 990; y > 20 * escala; y -= 5) {
    for (const float x : {28.0f, 70.0f, 160.0f}) {
      for (const bool clic : {false, true, false}) {
        sin_pantalla.cuadro(dibujar, ImVec2(x * escala, y), clic);
        if (listo()) {
          return true;
        }
      }
    }
  }
  return false;
}
}

TEST_CASE("Conexión: el panel Desde internet se dibuja quieto en todos sus estados") {
  using ventrik::cliente::Alcance;
  using ventrik::servidor::EstadoDelFirewall;
  for (const float escala : {1.0f, 1.5f}) {
    SinPantalla sin_pantalla(escala, ImVec2(900, 1400));
    for (int caso = 0; caso < 12; ++caso) {
      auto red = red_de_prueba();
      if (caso % 2 == 0) {
        red.config.relays.push_back(relay_guardado(1));
      }
      red.sin_upnp = caso % 3 == 0;
      red.probando = caso == 4;
      red.tipo = caso % 4 == 1 ? ventrik::servidor::TipoDeRed::publica : ventrik::servidor::TipoDeRed::privada;
      red.firewall = static_cast<EstadoDelFirewall>(caso % 4);
      if (caso > 4) {
        ventrik::red::Direccion publica;
        publica.ipv4 = 0xCB00712D;
        red.prueba = ventrik::cliente::PruebaDesdeInternet{
            static_cast<Alcance>(caso - 5), caso == 6 ? std::optional<ventrik::red::Direccion>() : publica,
            ventrik::protocolo::EstadoUpnp::abierto};
      }
      ui::CambioDeRed cambio;
      std::optional<std::pair<ImVec2, ImVec2>> caja;
      float fin = 0;
      const auto dibujar = [&] {
        fin = ui::dibujar_desde_internet(ventrik::elegir_idioma("es"), red, cambio, caja, 30 * escala, 40 * escala,
                                        440 * escala);
      };
      sin_pantalla.cuadro(dibujar, ImVec2(5, 5), false);
      const auto primero = sin_pantalla.cuadro(dibujar, ImVec2(5, 5), false);
      CHECK(sin_pantalla.cuadro(dibujar, ImVec2(5, 5), false) == primero);
      REQUIRE(caja);
      CHECK(caja->first.x == 30 * escala);
      CHECK(caja->first.y == 40 * escala);
      CHECK(caja->second.x == 470 * escala);
      CHECK(caja->second.y > 150 * escala);
      CHECK(fin > caja->second.y + 200 * escala);
      CHECK(fin < 1300);
      CHECK_FALSE(cambio.cambio);
      CHECK_FALSE(cambio.probar);
    }
  }
}

TEST_CASE("Conexión: Probar y las casillas solo andan cuando corresponde") {
  for (const float escala : {1.0f, 1.5f}) {
    SinPantalla sin_pantalla(escala, ImVec2(900, 1000));
    auto red = red_de_prueba();
    red.sin_upnp = true;
    ui::CambioDeRed cambio;
    std::optional<std::pair<ImVec2, ImVec2>> caja;
    const auto dibujar = [&] {
      ui::dibujar_desde_internet(ventrik::elegir_idioma("es"), red, cambio, caja, 20 * escala, 20 * escala,
                                 440 * escala);
    };
    CHECK_FALSE(barrer_panel(sin_pantalla, dibujar, escala, [&] { return cambio.probar || cambio.cambio; }));
    CHECK_FALSE(red.config.upnp);
    CHECK_FALSE(red.config.usar_relay);
    CHECK_FALSE(red.config.ocultar_ip);

    red.config.relays.push_back(relay_guardado(1));
    red.probando = true;
    CHECK_FALSE(barrer_panel(sin_pantalla, dibujar, escala, [&] { return cambio.probar; }));
    red.probando = false;
    CHECK(barrer_panel(sin_pantalla, dibujar, escala, [&] { return cambio.probar; }));

    red = red_de_prueba();
    red.config.relays.push_back(relay_guardado(1));
    cambio = {};
    CHECK(barrer_panel(sin_pantalla, dibujar, escala, [&] { return red.config.upnp; }));
    CHECK(cambio.cambio);
    cambio = {};
    red.config.usar_relay = true;
    CHECK(barrer_panel(sin_pantalla, dibujar, escala, [&] { return red.config.ocultar_ip; }));
    CHECK(red.config.usar_relay);
    CHECK(cambio.cambio);
    CHECK(barrer_panel(sin_pantalla, dibujar, escala, [&] { return !red.config.usar_relay; }));
    CHECK_FALSE(red.config.ocultar_ip);

    red.tipo = ventrik::servidor::TipoDeRed::publica;
    CHECK(barrer_panel(sin_pantalla, dibujar, escala, [&] { return red.config.abrir_en_redes_publicas; }));
  }
}

TEST_CASE("Conexión: Probar y las casillas de abajo arrancan donde arranca la caja") {
  for (const float escala : {1.0f, 1.5f}) {
    SinPantalla sin_pantalla(escala, ImVec2(900, 1400));
    auto red = red_de_prueba();
    red.config.relays.push_back(relay_guardado(1));
    ui::CambioDeRed cambio;
    std::optional<std::pair<ImVec2, ImVec2>> caja;
    const auto dibujar = [&] {
      ui::dibujar_desde_internet(ventrik::elegir_idioma("es"), red, cambio, caja, 30 * escala, 40 * escala,
                                 440 * escala);
    };
    bool probo = false;
    for (float y = 40 * escala; y < 1300 && !probo; y += 3) {
      for (const bool clic : {false, true, false}) {
        sin_pantalla.cuadro(dibujar, ImVec2(33 * escala, y), clic);
        probo = probo || cambio.probar;
      }
    }
    CHECK(probo);
  }
}

TEST_CASE("Ajustes → Red: Escape en la confirmación del relay la cierra sin borrar la barra de arriba") {
  SinPantalla sin_pantalla;
  const Guardados vacios;
  ui::PantallaAjustes pantalla;
  pantalla.seccion = ui::Seccion::red;
  ui::PedidoAjustes pedido;
  const auto dibujar = [&] { pedido = ui::dibujar_ajustes(pantalla, vacios); };
  sin_pantalla.cuadro(dibujar, ImVec2(5, 5), false);
  sin_pantalla.cuadro(dibujar, ImVec2(5, 5), false);
  const auto sin_confirmar = sin_pantalla.cuadro(dibujar, ImVec2(5, 5), false);
  pantalla.relay_por_confirmar = relay_guardado(7);
  sin_pantalla.cuadro(dibujar, ImVec2(5, 5), false);
  sin_pantalla.cuadro(dibujar, ImVec2(5, 5), false);
  sin_pantalla.apretar(ImGuiKey_Escape);
  const auto con_escape = sin_pantalla.cuadro(dibujar, ImVec2(5, 5), false);
  CHECK_FALSE(pedido.volver);
  CHECK_FALSE(pantalla.relay_por_confirmar);
  CHECK(pantalla.seccion == ui::Seccion::red);
  CHECK(con_escape == sin_confirmar);
}

namespace {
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

ui::PantallaHostear hostear_con_red(bool configurando) {
  const auto es = ventrik::elegir_idioma("es");
  auto pantalla = configurando ? ui::configuracion(es, "Mi servidor", true) : ui::asistente(es);
  pantalla.red = red_de_prueba();
  pantalla.red.config.relays.push_back(relay_guardado(1));
  pantalla.paso = ui::Paso::conexion;
  return pantalla;
}
}

TEST_CASE("Conexión en Hostear: pide la IP al entrar y se dibuja quieta a todos los tamaños") {
  for (const auto& [escala, tamano] : {std::make_pair(1.0f, ImVec2(1100, 640)), std::make_pair(1.0f, ImVec2(1376, 768)),
                                       std::make_pair(1.5f, ImVec2(1650, 960)), std::make_pair(2.0f, ImVec2(2560, 1440))}) {
    for (const bool configurando : {false, true}) {
      for (const bool sin_upnp : {false, true}) {
        SinPantalla sin_pantalla(escala, tamano);
        auto pantalla = hostear_con_red(configurando);
        pantalla.red.sin_upnp = sin_upnp;
        pantalla.red.tipo = sin_upnp ? ventrik::servidor::TipoDeRed::publica : ventrik::servidor::TipoDeRed::privada;
        ui::PedidoHostear pedido;
        const auto dibujar = [&] { pedido = ui::dibujar_hostear(pantalla); };
        sin_pantalla.cuadro(dibujar, ImVec2(5, 5), false);
        CHECK(pedido.pedir_ip);
        const auto primero = sin_pantalla.cuadro(dibujar, ImVec2(5, 5), false);
        CHECK_FALSE(pedido.pedir_ip);
        CHECK(sin_pantalla.cuadro(dibujar, ImVec2(5, 5), false) == primero);
        CHECK_FALSE(pedido.red);
        CHECK_FALSE(pedido.probar);
        pantalla.paso = ui::Paso::revisar;
        sin_pantalla.cuadro(dibujar, ImVec2(5, 5), false);
        CHECK_FALSE(pedido.pedir_ip);
      }
    }
  }
}

TEST_CASE("Conexión en Hostear: UPnP, Probar y el relay salen en el pedido, en vivo y en el asistente") {
  for (const bool configurando : {false, true}) {
    SinPantalla sin_pantalla(1.0f, ImVec2(1376, 2200));
    auto pantalla = hostear_con_red(configurando);
    float y = 150;
    const auto upnp = barrer_hostear(sin_pantalla, pantalla, 900, y, [](const ui::PedidoHostear& p) { return p.red.has_value(); });
    REQUIRE(upnp);
    CHECK(upnp->red->upnp);
    CHECK(pantalla.red.config.upnp);
    CHECK(y < 700);
    CHECK(barrer_hostear(sin_pantalla, pantalla, 900, y, [](const ui::PedidoHostear& p) { return p.probar; }));
    const auto relay = barrer_hostear(sin_pantalla, pantalla, 900, y, [](const ui::PedidoHostear& p) {
      return p.red && p.red->usar_relay;
    });
    REQUIRE(relay);
    CHECK(relay->red->upnp);
    const auto ocultar = barrer_hostear(sin_pantalla, pantalla, 900, y, [](const ui::PedidoHostear& p) {
      return p.red && p.red->ocultar_ip;
    });
    REQUIRE(ocultar);
    CHECK(pantalla.red.config.ocultar_ip);
    CHECK(pantalla.red.config.usar_relay);
  }
}

TEST_CASE("Conexión en Hostear: Revisar deja elegir la red local e Iniciar lleva la red") {
  SinPantalla sin_pantalla(1.0f, ImVec2(1376, 2200));
  auto pantalla = hostear_con_red(false);
  auto config = pantalla.red.config;
  config.puerto = 9000;
  ui::poner_red(pantalla.red, config);
  pantalla.paso = ui::Paso::revisar;
  float y = 300;
  const auto local = barrer_hostear(sin_pantalla, pantalla, 340, y, [](const ui::PedidoHostear& p) { return p.red.has_value(); });
  REQUIRE(local);
  CHECK_FALSE(local->red->aparecer_en_red_local);
  CHECK(pantalla.paso == ui::Paso::revisar);
  y = 300;
  const auto crear = barrer_hostear(sin_pantalla, pantalla, 1350, y, [](const ui::PedidoHostear& p) { return p.crear.has_value(); });
  REQUIRE(crear);
  CHECK(crear->crear->red.puerto == 9000);
  CHECK_FALSE(crear->crear->red.aparecer_en_red_local);
  CHECK(crear->crear->red.relays.size() == 1);
}
