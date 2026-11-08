#include <chrono>
#include <cstdint>

#include <windows.h>

#include "client/ui/ventana.h"

#include <doctest/doctest.h>

namespace {

using Reloj = std::chrono::steady_clock;

TEST_CASE("la ventana se vuelve a presentar entera si Windows le pide repintar fuera de su bucle" *
          doctest::timeout(60)) {
  ventrik::ui::Ventana ventana(L"Ventrik prueba de repintado", SW_SHOWNOACTIVATE);
  if (!ventana.ok()) {
    MESSAGE("Sin Direct3D o sin escritorio: se saltea");
    return;
  }
  const auto empezo = Reloj::now();
  Reloj::time_point pedido{};
  bool pidio = false;
  bool salteada = false;
  RECT area{};
  ventrik::ui::UsoVentana uso;
  const int salida = ventana.correr(
      [&]() -> bool {
        const auto ahora = Reloj::now();
        if (!pidio && ahora - empezo > std::chrono::milliseconds(2500)) {
          if (!ventana.situacion().dibuja()) {
            salteada = true;
            PostQuitMessage(0);
            return false;
          }
          ventana.tomar_uso();
          GetClientRect(ventana.hwnd(), &area);
          RedrawWindow(ventana.hwnd(), nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW);
          pidio = true;
          pedido = ahora;
        } else if (pidio && ahora - pedido > std::chrono::milliseconds(2500)) {
          uso = ventana.tomar_uso();
          PostQuitMessage(0);
        } else if (ahora - empezo > std::chrono::seconds(30)) {
          PostQuitMessage(1);
        }
        return false;
      },
      [] {});
  if (salteada) {
    MESSAGE("La ventana no dibuja ahora (minimizada, tapada, bloqueada o con un juego adelante): se saltea");
    return;
  }
  CHECK(salida == 0);
  REQUIRE(pidio);
  const std::uint64_t entera =
      static_cast<std::uint64_t>(area.right - area.left) * static_cast<std::uint64_t>(area.bottom - area.top);
  CAPTURE(entera);
  CAPTURE(uso.presentados);
  CAPTURE(uso.pixeles);
  CHECK(uso.presentados >= 1u);
  CHECK(uso.pixeles >= entera);
}

}
