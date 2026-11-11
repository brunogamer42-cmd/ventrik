#include <chrono>
#include <cstdint>
#include <optional>
#include <set>
#include <string>
#include <type_traits>
#include <vector>

#include <windows.h>

#include "antivirus_falso.h"
#include "client/mis_servidores.h"
#include "common/archivos.h"
#include "common/protocol/hostear.h"
#include "common/sin_administrador.h"
#include "common/textos.h"
#include "common/utf.h"
#include "proceso_de_prueba.h"
#include "server/firewall.h"
#include "servidor_externo.h"
#include <doctest/doctest.h>

using namespace std::chrono_literals;

namespace {

using ventrik::antivirus::falso::CarpetaTemporal;
using ventrik::protocolo::SalidaServidor;

constexpr DWORD kUso = static_cast<DWORD>(SalidaServidor::uso);

std::set<std::wstring> nombres_en(const std::wstring& carpeta) {
  std::set<std::wstring> nombres;
  WIN32_FIND_DATAW dato{};
  const HANDLE busqueda = FindFirstFileW((carpeta + L"\\*").c_str(), &dato);
  if (busqueda == INVALID_HANDLE_VALUE) {
    return nombres;
  }
  do {
    nombres.insert(dato.cFileName);
  } while (FindNextFileW(busqueda, &dato) != 0);
  FindClose(busqueda);
  return nombres;
}

std::wstring carpeta_actual() {
  std::vector<wchar_t> carpeta(32768);
  const DWORD largo = GetCurrentDirectoryW(static_cast<DWORD>(carpeta.size()), carpeta.data());
  return std::wstring(carpeta.data(), largo < carpeta.size() ? largo : 0);
}

std::wstring exe_del_relay() {
  const std::wstring exe = ventrik::antivirus::falso::carpeta_del_exe() + L"\\ventrik_relay.exe";
  return GetFileAttributesW(exe.c_str()) == INVALID_FILE_ATTRIBUTES ? std::wstring() : exe;
}

std::string texto_de(ventrik::Clave clave) {
  return std::string(ventrik::texto(ventrik::idioma_de_windows(), clave));
}

struct Corrida {
  std::optional<DWORD> codigo;
  std::string salida;
};

Corrida correr(const std::wstring& exe, const std::vector<std::wstring>& argumentos, const std::wstring& carpeta) {
  const std::wstring archivo = carpeta + L"\\salida.txt";
  Corrida corrida;
  {
    const prueba::Proceso proceso(exe, argumentos, archivo);
    corrida.codigo = proceso.esperar_salida(20s);
  }
  corrida.salida = prueba::leer_todo(archivo);
  return corrida;
}

void firewall_con_puerto_invalido_sale_con_uso(const std::wstring& exe) {
  CarpetaTemporal temporal(L"firewall");
  const std::wstring servidor = ventrik::carpeta_de_datos(L"Servidor");
  const std::wstring relay = ventrik::carpeta_de_datos(L"Relay");
  const std::wstring actual = carpeta_actual();
  const auto en_servidor = nombres_en(servidor);
  const auto en_relay = nombres_en(relay);
  const auto en_actual = nombres_en(actual);
  for (const wchar_t* puerto : {L"80", L"1023", L"0", L"65536", L"99999", L"abc", L"", L"01024", L"-5000", L"40000x",
                                L"1e4", L" 4000", L"123456789012345678901234567890"}) {
    INFO(ventrik::a_utf8(puerto));
    const Corrida corrida = correr(exe, {L"--firewall", puerto}, temporal.ruta);
    REQUIRE(corrida.codigo);
    CHECK(*corrida.codigo == kUso);
    CHECK(corrida.salida.empty());
  }
  CHECK(nombres_en(servidor) == en_servidor);
  CHECK(nombres_en(relay) == en_relay);
  CHECK(nombres_en(actual) == en_actual);
}

}

TEST_CASE("firewall: la función del firewall tiene la firma del contrato") {
  static_assert(std::is_same<decltype(ventrik::servidor::abrir_en_el_firewall(std::uint16_t{}, false, false)), int>::value,
                "abrir_en_el_firewall");
  CHECK(std::wstring(ventrik::kOpcionSinAdministrador) == L"--sin-administrador");
}

TEST_CASE("ventrik_servidor.exe --firewall con un puerto inválido sale con uso sin crear carpetas") {
  const std::wstring exe = ventrik::cliente::exe_del_servidor();
  REQUIRE_FALSE(exe.empty());
  firewall_con_puerto_invalido_sale_con_uso(exe);
}

TEST_CASE("ventrik_servidor.exe toma --firewall solo con exactamente un puerto") {
  const std::wstring exe = ventrik::cliente::exe_del_servidor();
  REQUIRE_FALSE(exe.empty());
  CarpetaTemporal temporal(L"firewall_args");
  for (const std::vector<std::wstring>& argumentos :
       {std::vector<std::wstring>{L"--firewall"}, std::vector<std::wstring>{L"--firewall", L"40000", L"--local"},
        std::vector<std::wstring>{L"--local", L"--firewall", L"40000"}}) {
    const Corrida corrida = correr(exe, argumentos, temporal.ruta);
    REQUIRE(corrida.codigo);
    CHECK(*corrida.codigo == kUso);
    CHECK(corrida.salida.find(texto_de(ventrik::Clave::servidor_uso)) != std::string::npos);
  }
}

TEST_CASE("ventrik_servidor.exe acepta --sin-administrador y arranca igual") {
  const std::wstring exe = ventrik::cliente::exe_del_servidor();
  REQUIRE_FALSE(exe.empty());
  CarpetaTemporal carpeta(L"sin_admin");
  const prueba::ServidorExterno servidor(exe, carpeta.ruta, {ventrik::kOpcionSinAdministrador});
  CHECK(servidor.cerrar() == DWORD{0});
}

TEST_CASE("ventrik_relay.exe --firewall con un puerto inválido sale con uso sin crear carpetas") {
  const std::wstring exe = exe_del_relay();
  REQUIRE_FALSE(exe.empty());
  firewall_con_puerto_invalido_sale_con_uso(exe);
}

TEST_CASE("ventrik_relay.exe muestra cómo se usa y sale con uso") {
  const std::wstring exe = exe_del_relay();
  REQUIRE_FALSE(exe.empty());
  CarpetaTemporal temporal(L"relay");
  for (const std::vector<std::wstring>& argumentos :
       {std::vector<std::wstring>{L"--algo"}, std::vector<std::wstring>{L"--firewall"},
        std::vector<std::wstring>{L"--firewall", L"40000", L"--algo"}}) {
    const Corrida corrida = correr(exe, argumentos, temporal.ruta);
    REQUIRE(corrida.codigo);
    CHECK(*corrida.codigo == kUso);
    CHECK(corrida.salida.find(texto_de(ventrik::Clave::relay_uso)) != std::string::npos);
  }
}

TEST_CASE("ventrik_servidor.exe y las opciones del firewall con algo raro no piden permiso") {
  const std::wstring exe = ventrik::cliente::exe_del_servidor();
  REQUIRE_FALSE(exe.empty());
  CarpetaTemporal temporal(L"firewall_nuevas");
  for (const std::vector<std::wstring>& argumentos :
       {std::vector<std::wstring>{L"--firewall-publicas", L"80"}, std::vector<std::wstring>{L"--firewall-publicas", L"abc"},
        std::vector<std::wstring>{L"--firewall", L"7701"},
        std::vector<std::wstring>{L"--firewall-con-permiso", L"40000", L"2"},
        std::vector<std::wstring>{L"--firewall-con-permiso", L"1023", L"0"}}) {
    INFO(ventrik::a_utf8(argumentos[0] + L" " + argumentos[1]));
    const Corrida corrida = correr(exe, argumentos, temporal.ruta);
    REQUIRE(corrida.codigo);
    CHECK(*corrida.codigo == kUso);
    CHECK(corrida.salida.empty());
  }
  for (const std::vector<std::wstring>& argumentos :
       {std::vector<std::wstring>{L"--firewall-publicas"}, std::vector<std::wstring>{L"--firewall-con-permiso", L"40000"},
        std::vector<std::wstring>{L"--firewall-con-permiso", L"40000", L"0", L"--local"}}) {
    const Corrida corrida = correr(exe, argumentos, temporal.ruta);
    REQUIRE(corrida.codigo);
    CHECK(*corrida.codigo == kUso);
    CHECK(corrida.salida.find(texto_de(ventrik::Clave::servidor_uso)) != std::string::npos);
  }
  if (!ventrik::es_administrador()) {
    const Corrida corrida = correr(exe, {L"--firewall-con-permiso", L"40000", L"0"}, temporal.ruta);
    REQUIRE(corrida.codigo);
    CHECK(*corrida.codigo == static_cast<DWORD>(SalidaServidor::error));
    CHECK(corrida.salida.empty());
  }
}

TEST_CASE("ventrik_relay.exe y las opciones del firewall con algo raro no piden permiso") {
  const std::wstring exe = exe_del_relay();
  REQUIRE_FALSE(exe.empty());
  CarpetaTemporal temporal(L"relay_firewall");
  for (const std::vector<std::wstring>& argumentos :
       {std::vector<std::wstring>{L"--firewall", L"7701"}, std::vector<std::wstring>{L"--firewall-con-permiso", L"40000", L"2"}}) {
    const Corrida corrida = correr(exe, argumentos, temporal.ruta);
    REQUIRE(corrida.codigo);
    CHECK(*corrida.codigo == kUso);
    CHECK(corrida.salida.empty());
  }
  const Corrida publicas = correr(exe, {L"--firewall-publicas", L"40000"}, temporal.ruta);
  REQUIRE(publicas.codigo);
  CHECK(*publicas.codigo == kUso);
  CHECK(publicas.salida.find(texto_de(ventrik::Clave::relay_uso)) != std::string::npos);
  if (!ventrik::es_administrador()) {
    const Corrida corrida = correr(exe, {L"--firewall-con-permiso", L"40000", L"1"}, temporal.ruta);
    REQUIRE(corrida.codigo);
    CHECK(*corrida.codigo == static_cast<DWORD>(SalidaServidor::error));
    CHECK(corrida.salida.empty());
  }
}

TEST_CASE("ventrik_servidor.exe --upnp sin pedido sale con uso y sin escribir nada") {
  const std::wstring exe = ventrik::cliente::exe_del_servidor();
  REQUIRE_FALSE(exe.empty());
  CarpetaTemporal temporal(L"upnp_exe");
  const Corrida corrida = correr(exe, {L"--upnp"}, temporal.ruta);
  REQUIRE(corrida.codigo);
  CHECK(*corrida.codigo == kUso);
  CHECK(corrida.salida.empty());
  const Corrida con_mas = correr(exe, {L"--upnp", L"--local"}, temporal.ruta);
  REQUIRE(con_mas.codigo);
  CHECK(*con_mas.codigo == kUso);
  CHECK(con_mas.salida.find(texto_de(ventrik::Clave::servidor_uso)) != std::string::npos);
}

TEST_CASE("ventrik_servidor.exe --probar-puerto sin pedido sale con uso") {
  const std::wstring exe = ventrik::cliente::exe_del_servidor();
  REQUIRE_FALSE(exe.empty());
  CarpetaTemporal temporal(L"probar_exe");
  const Corrida corrida = correr(exe, {L"--probar-puerto", temporal.ruta}, temporal.ruta);
  REQUIRE(corrida.codigo);
  CHECK(*corrida.codigo == kUso);
  CHECK(corrida.salida.empty());
  for (const std::vector<std::wstring>& argumentos :
       {std::vector<std::wstring>{L"--probar-puerto"}, std::vector<std::wstring>{L"--probar-puerto", L""}}) {
    const Corrida rara = correr(exe, argumentos, temporal.ruta);
    REQUIRE(rara.codigo);
    CHECK(*rara.codigo == kUso);
    CHECK(rara.salida.find(texto_de(ventrik::Clave::servidor_uso)) != std::string::npos);
  }
}
TEST_CASE("ventrik_relay exe arranca con carpeta muestra su enlace y se cierra con el evento") {
  const std::wstring exe = exe_del_relay();
  REQUIRE_FALSE(exe.empty());
  CarpetaTemporal temporal(L"relay_arranca");
  const std::wstring salida = temporal.ruta + L"\\salida.txt";
  const prueba::Proceso proceso(exe, {L"--carpeta", temporal.ruta, L"--puerto", std::to_wstring(prueba::puerto_libre())},
                                salida);
  const std::string enlace = texto_de(ventrik::Clave::relay_enlace);
  REQUIRE(prueba::esperar_que(
      [&] { return !proceso.vivo() || prueba::leer_todo(salida).find(texto_de(ventrik::Clave::relay_salir)) != std::string::npos; },
      20s));
  REQUIRE(proceso.vivo());
  const std::string mostrado = prueba::leer_todo(salida);
  CHECK(mostrado.find(enlace) != std::string::npos);
  CHECK(mostrado.find(texto_de(ventrik::Clave::relay_huella)) != std::string::npos);
  CHECK(mostrado.find("ventrik://") != std::string::npos);
  const HANDLE evento = OpenEventW(EVENT_MODIFY_STATE, FALSE, ventrik::protocolo::evento_de(temporal.ruta).c_str());
  REQUIRE(evento != nullptr);
  CHECK(SetEvent(evento) != 0);
  CloseHandle(evento);
  const auto codigo = proceso.esperar_salida(10s);
  REQUIRE(codigo);
  CHECK(*codigo == DWORD{0});
  const std::string registro = prueba::leer_todo(temporal.ruta + ventrik::protocolo::kArchivoRegistro);
  CHECK(registro.find(texto_de(ventrik::Clave::relay_evento_cerrando)) != std::string::npos);
  CHECK(registro.find(texto_de(ventrik::Clave::relay_evento_arranco)) != std::string::npos);
}
