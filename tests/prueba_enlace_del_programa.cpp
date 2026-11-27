#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include <windows.h>

#include "antivirus_falso.h"
#include "client/guardados.h"
#include "client/mis_servidores.h"
#include "client/ui/ventana.h"
#include "common/archivos.h"
#include "common/protocol/caminos.h"
#include "common/utf.h"
#include "proceso_de_prueba.h"
#include "servidor_externo.h"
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

TEST_CASE("El enlace se le pasa solo a un proceso de igual o más integridad" * doctest::timeout(60)) {
  using ventrik::ui::tiene_igual_o_mas_integridad;
  CHECK(tiene_igual_o_mas_integridad(GetCurrentProcessId()));
  HANDLE crudo = nullptr;
  REQUIRE(OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY | TOKEN_DUPLICATE | TOKEN_ASSIGN_PRIMARY, &crudo) != 0);
  const prueba::Manija propio(crudo, &CloseHandle);
  DWORD largo = 0;
  GetTokenInformation(propio.get(), TokenIntegrityLevel, nullptr, 0, &largo);
  if (largo == 0) {
    MESSAGE("Sin niveles de integridad (XP): se saltea");
    return;
  }
  CHECK_FALSE(tiene_igual_o_mas_integridad(0));
  HANDLE copia = nullptr;
  REQUIRE(DuplicateTokenEx(propio.get(), MAXIMUM_ALLOWED, nullptr, SecurityImpersonation, TokenPrimary, &copia) != 0);
  const prueba::Manija bajo(copia, &CloseHandle);
  SID_IDENTIFIER_AUTHORITY autoridad = SECURITY_MANDATORY_LABEL_AUTHORITY;
  std::vector<std::uint8_t> sid(GetSidLengthRequired(1));
  REQUIRE(InitializeSid(sid.data(), &autoridad, 1) != 0);
  *GetSidSubAuthority(sid.data(), 0) = SECURITY_MANDATORY_LOW_RID;
  TOKEN_MANDATORY_LABEL etiqueta{};
  etiqueta.Label.Sid = sid.data();
  etiqueta.Label.Attributes = SE_GROUP_INTEGRITY;
  REQUIRE(SetTokenInformation(bajo.get(), TokenIntegrityLevel, &etiqueta,
                              static_cast<DWORD>(sizeof(etiqueta) + sid.size())) != 0);
  std::vector<wchar_t> sistema(MAX_PATH);
  const UINT largo_sistema = GetSystemDirectoryW(sistema.data(), static_cast<UINT>(sistema.size()));
  REQUIRE(largo_sistema > 0);
  REQUIRE(largo_sistema < sistema.size());
  const std::wstring cmd = std::wstring(sistema.data(), largo_sistema) + L"\\cmd.exe";
  std::wstring linea = L"cmd.exe";
  STARTUPINFOW inicio{};
  inicio.cb = sizeof(inicio);
  PROCESS_INFORMATION hijo{};
  REQUIRE(CreateProcessAsUserW(bajo.get(), cmd.c_str(), &linea[0], nullptr, nullptr, FALSE,
                               CREATE_SUSPENDED | CREATE_NO_WINDOW, nullptr, nullptr, &inicio, &hijo) != 0);
  const prueba::Manija proceso(hijo.hProcess, &CloseHandle);
  const prueba::Manija hilo(hijo.hThread, &CloseHandle);
  CHECK_FALSE(tiene_igual_o_mas_integridad(hijo.dwProcessId));
  TerminateProcess(proceso.get(), 0);
  WaitForSingleObject(proceso.get(), 5000);
}

TEST_CASE("Al volver a entrar a un servidor guardado, ventrik.exe conserva sus caminos" * doctest::timeout(120)) {
  const std::wstring programa = ventrik::antivirus::falso::carpeta_del_exe() + L"\\ventrik.exe";
  const std::wstring servidor_exe = ventrik::cliente::exe_del_servidor();
  REQUIRE(ventrik::antivirus::falso::existe(programa));
  REQUIRE_FALSE(servidor_exe.empty());
  if (ventrik::ui::ser_el_unico() == nullptr) {
    MESSAGE("Hay otro Ventrik abierto: se saltea");
    return;
  }
  const ventrik::antivirus::falso::CarpetaTemporal carpeta(L"caminos");
  const std::wstring datos = carpeta.ruta + L"\\programa";
  REQUIRE(ventrik::crear_carpetas(carpeta.ruta + L"\\servidor"));
  REQUIRE(ventrik::crear_carpetas(datos));
  const prueba::ServidorExterno servidor(servidor_exe, carpeta.ruta + L"\\servidor");
  ventrik::cliente::ServidorGuardado guardado;
  guardado.direccion = servidor.direccion();
  guardado.huella = servidor.huella().bytes();
  guardado.nombre = "Ventana";
  guardado.ultima_vez_ms = 1;
  ventrik::protocolo::Camino directo;
  directo.tipo = ventrik::protocolo::TipoDeCamino::ipv4;
  directo.direccion = {0x0A000002, 7701};
  guardado.caminos.directos = {directo};
  ventrik::cliente::Guardados guardados;
  guardados.nombre = "Ventana";
  guardados.servidores = {guardado};
  REQUIRE(ventrik::cliente::guardar_guardados(guardados, datos));
  const prueba::Proceso abierto(programa, {L"--carpeta", datos, L"--entrar",
                                           ventrik::a_utf16(ventrik::red::a_texto(servidor.direccion())),
                                           ventrik::a_utf16(servidor.huella().a_texto()), L"Ventana"});
  const HWND principal = abierto.ventana(20s);
  if (principal == nullptr) {
    const HWND aviso = abierto.ventana(0ms, L"#32770");
    REQUIRE(aviso != nullptr);
    std::wstring cartel(512, L'\0');
    cartel.resize(static_cast<std::size_t>(GetDlgItemTextW(aviso, 0xFFFF, &cartel[0], static_cast<int>(cartel.size()))));
    REQUIRE(cartel == ventrik::a_utf16(ventrik::texto(ventrik::idioma_de_windows(), ventrik::Clave::aviso_ya_abierto)));
    MESSAGE("Hay otro Ventrik abierto: se saltea");
    return;
  }
  ventrik::cliente::Guardados leidos;
  const auto leer = [&] {
    leidos = ventrik::cliente::Guardados{};
    return ventrik::cliente::cargar_guardados(leidos, datos) == ventrik::cliente::LecturaGuardados::leidos &&
           leidos.servidores.size() == 1 && leidos.servidores[0].ultima_vez_ms > 1;
  };
  prueba::esperar_que(leer, 30s);
  PostMessageW(principal, WM_COMMAND, ventrik::ui::kOrdenSalir, 0);
  REQUIRE(abierto.esperar_salida(15s) == std::optional<DWORD>(0));
  REQUIRE(leer());
  const auto& caminos = leidos.servidores[0].caminos.directos;
  REQUIRE(caminos.size() == 1);
  CHECK(caminos[0].tipo == ventrik::protocolo::TipoDeCamino::ipv4);
  CHECK(caminos[0].direccion == ventrik::red::Direccion{0x0A000002, 7701});
}

TEST_CASE("ventrik.exe abierto con un enlace no entra solo al último servidor, y uno de solo relay no lo tira" * doctest::timeout(120)) {
  const std::wstring programa = ventrik::antivirus::falso::carpeta_del_exe() + L"\\ventrik.exe";
  const std::wstring servidor_exe = ventrik::cliente::exe_del_servidor();
  REQUIRE(ventrik::antivirus::falso::existe(programa));
  REQUIRE_FALSE(servidor_exe.empty());
  if (ventrik::ui::ser_el_unico() == nullptr) {
    MESSAGE("Hay otro Ventrik abierto: se saltea");
    return;
  }
  const ventrik::antivirus::falso::CarpetaTemporal carpeta(L"enlace_al_abrir");
  const std::wstring datos = carpeta.ruta + L"\\programa";
  REQUIRE(ventrik::crear_carpetas(carpeta.ruta + L"\\servidor"));
  REQUIRE(ventrik::crear_carpetas(datos));
  const prueba::ServidorExterno servidor(servidor_exe, carpeta.ruta + L"\\servidor");
  ventrik::cliente::ServidorGuardado guardado;
  guardado.direccion = servidor.direccion();
  guardado.huella = servidor.huella().bytes();
  guardado.nombre = "Ventana";
  guardado.ultima_vez_ms = 1;
  ventrik::cliente::Guardados guardados;
  guardados.nombre = "Ventana";
  guardados.servidores = {guardado};
  const auto ultima_vez = [&datos] {
    ventrik::cliente::Guardados leidos;
    return ventrik::cliente::cargar_guardados(leidos, datos) == ventrik::cliente::LecturaGuardados::leidos &&
                   leidos.servidores.size() == 1
               ? leidos.servidores[0].ultima_vez_ms
               : 0;
  };
  REQUIRE(ventrik::cliente::guardar_guardados(guardados, datos));
  {
    const prueba::Proceso abierto(programa, {L"--carpeta", datos});
    CHECK(prueba::esperar_que([&] { return ultima_vez() > 1; }, 30s));
  }
  REQUIRE(ventrik::cliente::guardar_guardados(guardados, datos));
  ventrik::protocolo::EnlaceDeInvitacion enlace;
  enlace.secreto.fill(6);
  enlace.huella = servidor.huella().bytes();
  ventrik::protocolo::RelayConocido relay;
  relay.nombre = "relay.ejemplo.org";
  relay.camino = {ventrik::protocolo::TipoDeCamino::ipv4, ventrik::red::Direccion{0xC8090909u, 7710}, {}};
  relay.huella.fill(0x22);
  enlace.caminos.relay = relay;
  const std::string solo_relay = ventrik::protocolo::armar_enlace(enlace);
  REQUIRE_FALSE(solo_relay.empty());
  const prueba::Proceso abierto(programa, {L"--carpeta", datos, L"--enlace", ventrik::a_utf16(solo_relay)});
  CHECK_FALSE(prueba::esperar_que([&] { return ultima_vez() != 1 || !abierto.vivo(); }, 10s));
  CHECK(abierto.vivo());
  CHECK(ultima_vez() == 1);
}
