#include <chrono>
#include <optional>
#include <string>
#include <vector>

#include <windows.h>

#include "antivirus_falso.h"
#include "client/ui/ventana.h"
#include "proceso_de_prueba.h"
#include <doctest/doctest.h>

using namespace std::chrono_literals;

namespace {
using ventrik::ui::kCopiaEnlace;

COPYDATASTRUCT copia_de(ULONG_PTR marca, const std::string& texto) {
  COPYDATASTRUCT copia{};
  copia.dwData = marca;
  copia.cbData = static_cast<DWORD>(texto.size());
  copia.lpData = const_cast<char*>(texto.data());
  return copia;
}

LRESULT mandar(HWND ventana, ULONG_PTR marca, const std::string& texto) {
  COPYDATASTRUCT copia = copia_de(marca, texto);
  return SendMessageW(ventana, WM_COPYDATA, 0, reinterpret_cast<LPARAM>(&copia));
}

struct ColaVaciaAlSalir {
  ColaVaciaAlSalir() = default;
  ColaVaciaAlSalir(const ColaVaciaAlSalir&) = delete;
  ColaVaciaAlSalir& operator=(const ColaVaciaAlSalir&) = delete;
  ~ColaVaciaAlSalir() {
    MSG mensaje;
    while (PeekMessageW(&mensaje, nullptr, 0, 0, PM_REMOVE)) {
    }
  }
};

struct Bombeo {
  int traer_al_frente = 0;

  void una_vuelta() {
    MSG mensaje;
    while (PeekMessageW(&mensaje, nullptr, 0, 0, PM_REMOVE)) {
      if (mensaje.message == WM_COMMAND && mensaje.wParam == ventrik::ui::kOrdenAbrir) {
        ++traer_al_frente;
        continue;
      }
      TranslateMessage(&mensaje);
      DispatchMessageW(&mensaje);
    }
  }
};
}

TEST_CASE("Un enlace copiado vale solo con su marca, de 1 a 1024 bytes, en UTF-8 y sin ceros") {
  using ventrik::ui::enlace_copiado;
  const std::string bien = "ventrik://invitacion/ABCD";
  CHECK(enlace_copiado(copia_de(kCopiaEnlace, bien)) == std::optional<std::string>(bien));
  const std::string con_tildes = "ventrik://\xC3\x91" "and\xC3\xBA";
  CHECK(enlace_copiado(copia_de(kCopiaEnlace, con_tildes)) == std::optional<std::string>(con_tildes));
  CHECK_FALSE(enlace_copiado(copia_de(kCopiaEnlace + 1, bien)));
  CHECK_FALSE(enlace_copiado(copia_de(0, bien)));
  CHECK_FALSE(enlace_copiado(copia_de(kCopiaEnlace, "")));
  const std::string al_tope(1024, 'a');
  CHECK(enlace_copiado(copia_de(kCopiaEnlace, al_tope)) == std::optional<std::string>(al_tope));
  CHECK_FALSE(enlace_copiado(copia_de(kCopiaEnlace, std::string(1025, 'a'))));
  CHECK_FALSE(enlace_copiado(copia_de(kCopiaEnlace, std::string("ventrik://a\0b", 13))));
  CHECK_FALSE(enlace_copiado(copia_de(kCopiaEnlace, std::string(1, '\0'))));
  CHECK_FALSE(enlace_copiado(copia_de(kCopiaEnlace, "ventrik://\xC3")));
  CHECK_FALSE(enlace_copiado(copia_de(kCopiaEnlace, "ventrik://\xFF\xFE")));
  COPYDATASTRUCT sin_datos = copia_de(kCopiaEnlace, bien);
  sin_datos.lpData = nullptr;
  CHECK_FALSE(enlace_copiado(sin_datos));
  COPYDATASTRUCT corto = copia_de(kCopiaEnlace, bien);
  corto.cbData = 7;
  CHECK(enlace_copiado(corto) == std::optional<std::string>("ventrik"));
}

TEST_CASE("La ventana recibe por WM_COPYDATA un enlace por segundo y se lo pasa a quien lo pidió" * doctest::timeout(60)) {
  const ColaVaciaAlSalir vaciar;
  ventrik::ui::Ventana ventana(L"Ventrik prueba de enlace", SW_HIDE);
  if (!ventana.ok()) {
    MESSAGE("Sin Direct3D o sin escritorio: se saltea");
    return;
  }
  std::vector<std::string> recibidos;
  CHECK(mandar(ventana.hwnd(), kCopiaEnlace, "ventrik://antes") == TRUE);
  ventana.al_recibir_enlace([&recibidos](std::string enlace) { recibidos.push_back(std::move(enlace)); });
  Sleep(1100);
  CHECK(mandar(ventana.hwnd(), kCopiaEnlace, "ventrik://uno") == TRUE);
  CHECK(mandar(ventana.hwnd(), kCopiaEnlace, "ventrik://dos") == FALSE);
  CHECK(recibidos == std::vector<std::string>{"ventrik://uno"});
  Sleep(1100);
  CHECK(mandar(ventana.hwnd(), kCopiaEnlace + 1, "ventrik://otra-marca") == FALSE);
  CHECK(mandar(ventana.hwnd(), kCopiaEnlace, std::string(1025, 'a')) == FALSE);
  CHECK(mandar(ventana.hwnd(), kCopiaEnlace, "ventrik://\xC3") == FALSE);
  CHECK(mandar(ventana.hwnd(), kCopiaEnlace, "") == FALSE);
  CHECK(SendMessageW(ventana.hwnd(), WM_COPYDATA, 0, 0) == FALSE);
  CHECK(mandar(ventana.hwnd(), kCopiaEnlace, "ventrik://tres") == TRUE);
  CHECK(recibidos == std::vector<std::string>{"ventrik://uno", "ventrik://tres"});
}

TEST_CASE("ventrik.exe --enlace le pasa el enlace al Ventrik abierto y sale" * doctest::timeout(120)) {
  const std::wstring programa = ventrik::antivirus::falso::carpeta_del_exe() + L"\\ventrik.exe";
  REQUIRE(ventrik::antivirus::falso::existe(programa));
  const auto unico = ventrik::ui::ser_el_unico();
  if (!unico) {
    MESSAGE("Hay otro Ventrik abierto: se saltea");
    return;
  }
  const ColaVaciaAlSalir vaciar;
  ventrik::ui::Ventana ventana(L"Ventrik prueba de enlace", SW_HIDE);
  if (!ventana.ok()) {
    MESSAGE("Sin Direct3D o sin escritorio: se saltea");
    return;
  }
  std::vector<std::string> recibidos;
  ventana.al_recibir_enlace([&recibidos](std::string enlace) { recibidos.push_back(std::move(enlace)); });
  const ventrik::antivirus::falso::CarpetaTemporal carpeta(L"enlace");
  Bombeo bombeo;
  const auto lanzar = [&](const std::vector<std::wstring>& argumentos, bool cerrar_aviso = false) {
    Sleep(1100);
    bombeo.traer_al_frente = 0;
    const prueba::Proceso abierto(programa, argumentos);
    bool aviso_cerrado = false;
    std::optional<DWORD> salida;
    const auto empezo = std::chrono::steady_clock::now();
    while (!salida && std::chrono::steady_clock::now() - empezo < 20s) {
      bombeo.una_vuelta();
      if (cerrar_aviso && !aviso_cerrado) {
        const HWND aviso = abierto.ventana(50ms, L"#32770");
        if (aviso != nullptr) {
          PostMessageW(aviso, WM_CLOSE, 0, 0);
          aviso_cerrado = true;
        }
      }
      salida = abierto.esperar_salida(20ms);
    }
    bombeo.una_vuelta();
    CHECK(aviso_cerrado == cerrar_aviso);
    CHECK(bombeo.traer_al_frente == 1);
    return salida;
  };

  CHECK(lanzar({L"--carpeta", carpeta.ruta, L"--enlace", L"ventrik://invitacion/ABCD", L"de", L"prueba"}) ==
        std::optional<DWORD>(4));
  CHECK(recibidos == std::vector<std::string>{"ventrik://invitacion/ABCD de prueba"});

  CHECK(lanzar({L"--registro", carpeta.ruta + L"\\registro.txt", L"--carpeta", carpeta.ruta, L"--enlace",
                L"ventrik://r", L"--carpeta", L"otra", L"--registro", L"x"}) == std::optional<DWORD>(4));
  REQUIRE(recibidos.size() == 2);
  CHECK(recibidos[1] == "ventrik://r --carpeta otra --registro x");
  CHECK_FALSE(ventrik::antivirus::falso::existe(carpeta.ruta + L"\\registro.txt"));

  CHECK(lanzar({L"--carpeta", carpeta.ruta, L"--enlace", std::wstring(L"ventrik://") + wchar_t{0xD1} + L"and" + wchar_t{0xFA}}) == std::optional<DWORD>(4));
  REQUIRE(recibidos.size() == 3);
  CHECK(recibidos[2] == "ventrik://\xC3\x91" "and\xC3\xBA");

  CHECK(lanzar({L"--carpeta", carpeta.ruta, L"--enlace", std::wstring(1024, L'a')}) == std::optional<DWORD>(4));
  REQUIRE(recibidos.size() == 4);
  CHECK(recibidos[3] == std::string(1024, 'a'));

  CHECK(lanzar({L"--carpeta", carpeta.ruta, L"--enlace", std::wstring(1020, L'a'), L"bbbbb"}, true) ==
        std::optional<DWORD>(4));
  CHECK(lanzar({L"--carpeta", carpeta.ruta, L"--enlace"}, true) == std::optional<DWORD>(4));
  CHECK(recibidos.size() == 4);
}
