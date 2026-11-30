#include <windows.h>

#include <chrono>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <vector>

#include "antivirus_falso.h"
#include "common/protocol/hostear.h"
#include "common/textos.h"
#include "directory/opciones_directorio.h"
#include "proceso_de_prueba.h"
#include "servidor_de_prueba.h"
#include "servidor_externo.h"
#include <doctest/doctest.h>

using namespace std::chrono_literals;

namespace {

using ventrik::antivirus::falso::CarpetaTemporal;
using ventrik::protocolo::SalidaServidor;

std::wstring exe_del_directorio() {
  const std::wstring exe = ventrik::antivirus::falso::carpeta_del_exe() + L"\\ventrik_directorio.exe";
  return GetFileAttributesW(exe.c_str()) == INVALID_FILE_ATTRIBUTES ? std::wstring() : exe;
}

std::string texto_de(ventrik::Clave clave) {
  return std::string(ventrik::texto(ventrik::idioma_de_windows(), clave));
}

std::string leer_exe(const std::wstring& nombre) {
  const std::wstring ruta = ventrik::antivirus::falso::carpeta_del_exe() + L"\\" + nombre;
  std::ifstream entrada(ruta.c_str(), std::ios::binary);
  return std::string(std::istreambuf_iterator<char>(entrada), std::istreambuf_iterator<char>());
}

std::vector<std::wstring> argumentos_en(const std::wstring& carpeta) {
  return {L"--carpeta", carpeta, L"--puerto", std::to_wstring(prueba::puerto_libre())};
}

bool esta_andando(const prueba::Proceso& proceso, const std::wstring& salida) {
  return prueba::esperar_que(
      [&] {
        return !proceso.vivo() || prueba::leer_todo(salida).find(texto_de(ventrik::Clave::directorio_salir)) != std::string::npos;
      },
      20s);
}

void cerrar_con_el_evento(const std::wstring& carpeta) {
  const HANDLE evento = OpenEventW(EVENT_MODIFY_STATE, FALSE, ventrik::protocolo::evento_de(carpeta).c_str());
  REQUIRE(evento != nullptr);
  CHECK(SetEvent(evento) != 0);
  CloseHandle(evento);
}

}

TEST_CASE("ExeDelDirectorioArrancaYSeCierra") {
  const std::wstring exe = exe_del_directorio();
  REQUIRE_FALSE(exe.empty());
  CarpetaTemporal temporal(L"directorio_arranca");
  const std::wstring salida = temporal.ruta + L"\\salida.txt";
  const prueba::Proceso proceso(exe, argumentos_en(temporal.ruta), salida);
  REQUIRE(esta_andando(proceso, salida));
  REQUIRE(proceso.vivo());
  const std::string mostrado = prueba::leer_todo(salida);
  CHECK(mostrado.find(texto_de(ventrik::Clave::directorio_titulo)) != std::string::npos);
  CHECK(mostrado.find(texto_de(ventrik::Clave::directorio_enlace)) != std::string::npos);
  CHECK(mostrado.find(texto_de(ventrik::Clave::directorio_huella)) != std::string::npos);
  CHECK(mostrado.find(texto_de(ventrik::Clave::directorio_enlace_solo_local)) != std::string::npos);
  CHECK(mostrado.find("ventrik://directorio/") != std::string::npos);
  CHECK(GetFileAttributesW((temporal.ruta + ventrik::directorio::kArchivoBaseDirectorio).c_str()) != INVALID_FILE_ATTRIBUTES);
  cerrar_con_el_evento(temporal.ruta);
  const auto codigo = proceso.esperar_salida(10s);
  REQUIRE(codigo);
  CHECK(*codigo == DWORD{0});
  const std::string registro = prueba::leer_todo(temporal.ruta + ventrik::protocolo::kArchivoRegistro);
  CHECK(registro.find(texto_de(ventrik::Clave::directorio_evento_arranco)) != std::string::npos);
  CHECK(registro.find(texto_de(ventrik::Clave::directorio_evento_cerrando)) != std::string::npos);
}

TEST_CASE("ExeDelDirectorioYaAndandoNoSeRepite") {
  const std::wstring exe = exe_del_directorio();
  REQUIRE_FALSE(exe.empty());
  CarpetaTemporal temporal(L"directorio_repetido");
  const std::wstring salida = temporal.ruta + L"\\salida.txt";
  const prueba::Proceso primero(exe, argumentos_en(temporal.ruta), salida);
  REQUIRE(esta_andando(primero, salida));
  REQUIRE(primero.vivo());
  const std::wstring salida_2 = temporal.ruta + L"\\salida_2.txt";
  const prueba::Proceso segundo(exe, argumentos_en(temporal.ruta), salida_2);
  const auto codigo_2 = segundo.esperar_salida(20s);
  REQUIRE(codigo_2);
  CHECK(*codigo_2 == static_cast<DWORD>(SalidaServidor::andando));
  CHECK(prueba::leer_todo(salida_2).find(texto_de(ventrik::Clave::directorio_ya_andando)) != std::string::npos);
  CHECK(primero.vivo());
  cerrar_con_el_evento(temporal.ruta);
  const auto codigo = primero.esperar_salida(10s);
  REQUIRE(codigo);
  CHECK(*codigo == DWORD{0});
}

TEST_CASE("ExeDelDirectorioConPuertoMaloMuestraElUso") {
  const std::wstring exe = exe_del_directorio();
  REQUIRE_FALSE(exe.empty());
  CarpetaTemporal temporal(L"directorio_uso");
  const std::wstring salida = temporal.ruta + L"\\salida.txt";
  std::optional<DWORD> codigo;
  {
    const prueba::Proceso proceso(exe, {L"--carpeta", temporal.ruta, L"--puerto", L"80"}, salida);
    codigo = proceso.esperar_salida(20s);
  }
  REQUIRE(codigo);
  CHECK(*codigo == static_cast<DWORD>(SalidaServidor::uso));
  CHECK(prueba::leer_todo(salida).find(texto_de(ventrik::Clave::directorio_uso)) != std::string::npos);
}

TEST_CASE("DirectorioNoEnlazaUpnp") {
  const std::string directorio = leer_exe(L"ventrik_directorio.exe");
  REQUIRE(directorio.size() > 100000);
  CHECK(directorio.find("schemas-upnp-org") == std::string::npos);
  CHECK(directorio.find("miniupnpc") == std::string::npos);
}
