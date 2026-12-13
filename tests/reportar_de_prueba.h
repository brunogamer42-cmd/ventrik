#pragma once

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <windows.h>

struct IUnknown;
#include <d3d9.h>

#include <doctest/doctest.h>
#include <imgui.h>
#include <imgui_impl_null.h>
#include <imgui_internal.h>

#include "client/cierre.h"
#include "client/reportes_guardados.h"
#include "client/ui/piezas.h"
#include "client/ui/reportar.h"

namespace reportar_de_prueba {

namespace ui = ventrik::ui;
namespace cliente = ventrik::cliente;

constexpr float kAnchoGrande = 1280;
constexpr float kAltoGrande = 1100;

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

  void cuadro(const std::function<void()>& dibujar, ImVec2 mouse, bool clic, const char* texto = "") {
    ImGui_ImplNull_NewFrame();
    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = tamano_;
    io.AddMousePosEvent(mouse.x, mouse.y);
    io.AddMouseButtonEvent(0, clic);
    io.AddInputCharactersUTF8(texto);
    ImGui::NewFrame();
    CHECK(ImGui::GetCurrentContext()->DebugDrawIdConflictsId == 0);
    ui::pantalla_completa(dibujar);
    ImGui::Render();
    CHECK(ImGui::GetCurrentContext()->ErrorCountCurrentFrame == 0);
  }

  bool escribiendo() const { return ImGui::GetIO().WantTextInput; }

 private:
  ImVec2 tamano_;
};

inline void cuadro(ui::Reportar& reportar, SinVentana& sin_ventana, ImVec2 mouse, bool clic = false,
                   const char* texto = "") {
  sin_ventana.cuadro([&] { reportar.dibujar(); }, mouse, clic, texto);
}

inline void tocar(ui::Reportar& reportar, SinVentana& sin_ventana, ImVec2 donde) {
  for (const bool clic : {false, true, false}) {
    cuadro(reportar, sin_ventana, donde, clic);
  }
  cuadro(reportar, sin_ventana, donde);
}

inline std::wstring carpeta_nueva(const wchar_t* nombre) {
  std::array<wchar_t, MAX_PATH> temporal{};
  REQUIRE(GetTempPathW(static_cast<DWORD>(temporal.size()), temporal.data()) > 0);
  const std::wstring carpeta = std::wstring(temporal.data()) + L"ventrik_reportar_" +
                               std::to_wstring(GetCurrentProcessId()) + L"_" + nombre;
  CreateDirectoryW(carpeta.c_str(), nullptr);
  DeleteFileW((carpeta + L"\\reportes.dat").c_str());
  DeleteFileW((carpeta + L"\\cierre.dat").c_str());
  return carpeta;
}

inline void limpiar(const std::wstring& carpeta) {
  DeleteFileW((carpeta + L"\\reportes.dat").c_str());
  DeleteFileW((carpeta + L"\\cierre.dat").c_str());
  RemoveDirectoryW(carpeta.c_str());
}

inline bool existe(const std::wstring& ruta) { return GetFileAttributesW(ruta.c_str()) != INVALID_FILE_ATTRIBUTES; }

inline std::vector<std::uint8_t> leer_archivo(const std::wstring& ruta) {
  std::vector<std::uint8_t> bytes;
  const HANDLE archivo = CreateFileW(ruta.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                                     OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (archivo == INVALID_HANDLE_VALUE) {
    return bytes;
  }
  bytes.resize(8192);
  DWORD leidos = 0;
  if (!ReadFile(archivo, bytes.data(), static_cast<DWORD>(bytes.size()), &leidos, nullptr)) {
    leidos = 0;
  }
  bytes.resize(leidos);
  CloseHandle(archivo);
  return bytes;
}

inline void escribir_archivo(const std::wstring& ruta, const std::vector<std::uint8_t>& bytes) {
  const HANDLE archivo =
      CreateFileW(ruta.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
  REQUIRE(archivo != INVALID_HANDLE_VALUE);
  DWORD escritos = 0;
  WriteFile(archivo, bytes.data(), static_cast<DWORD>(bytes.size()), &escritos, nullptr);
  CloseHandle(archivo);
}

inline void poner_cierre(const std::wstring& carpeta, cliente::ComoSeCerro como, std::uint32_t codigo = 0,
                         std::vector<cliente::EventoAnotado> eventos = {}) {
  cliente::MarcaLeida marca;
  marca.como = como;
  marca.codigo = codigo;
  marca.eventos = std::move(eventos);
  escribir_archivo(carpeta + L"\\cierre.dat", cliente::armar_marca(marca));
}

inline std::optional<cliente::MarcaLeida> leer_cierre(const std::wstring& carpeta) {
  return cliente::leer_marca(leer_archivo(carpeta + L"\\cierre.dat"));
}

inline bool enviar_uno(ui::Reportar& reportar, SinVentana& sin_ventana, const std::wstring& carpeta) {
  float donde = 0;
  for (float y = 60; y < kAltoGrande - 10 && donde == 0; y += 6) {
    tocar(reportar, sin_ventana, ImVec2(300, y));
    if (sin_ventana.escribiendo()) {
      donde = y;
    }
  }
  if (donde == 0) {
    return false;
  }
  cuadro(reportar, sin_ventana, ImVec2(300, donde), false, "no anda el microfono");
  for (float y = 100; y < kAltoGrande - 10; y += 6) {
    for (float x = 1010; x > 900; x -= 12) {
      tocar(reportar, sin_ventana, ImVec2(x, y));
      if (!cliente::cargar_reportes(carpeta).empty()) {
        return true;
      }
    }
  }
  return false;
}

inline std::chrono::steady_clock::time_point dentro_de(std::chrono::milliseconds cuanto) {
  return std::chrono::steady_clock::now() + cuanto;
}

}
