#include <array>
#include <atomic>
#include <chrono>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <windows.h>

#include "client/conexion.h"
#include "client/mis_servidores.h"
#include "common/archivos.h"
#include "common/protocol/hostear.h"
#include "common/protocol/pedidos.h"
#include "cliente_de_prueba.h"
#include "identidad_de_prueba.h"
#include "servidor_externo.h"
#include <doctest/doctest.h>

using namespace std::chrono_literals;
using namespace prueba;
using ventrik::cliente::EstadoConexion;
using ventrik::cliente::ProcesoDelServidor;
using ventrik::protocolo::SalidaServidor;

namespace {

class Raiz {
 public:
  Raiz() {
    std::array<wchar_t, MAX_PATH> base{};
    REQUIRE(GetTempPathW(static_cast<DWORD>(base.size()), base.data()) > 0);
    static std::atomic<int> creadas{0};
    ruta_ = std::wstring(base.data()) + L"ventrik_real_invitaciones_" + std::to_wstring(GetCurrentProcessId()) + L"_" +
            std::to_wstring(++creadas) + L"_ñ";
    REQUIRE(ventrik::crear_carpetas(ruta_));
  }
  ~Raiz() { borrar(ruta_); }
  Raiz(const Raiz&) = delete;
  Raiz& operator=(const Raiz&) = delete;

  std::wstring de(const std::wstring& nombre) const { return ruta_ + L"\\" + nombre; }

 private:
  static void borrar(const std::wstring& carpeta) {
    WIN32_FIND_DATAW encontrado = {};
    const HANDLE busqueda = FindFirstFileW((carpeta + L"\\*").c_str(), &encontrado);
    if (busqueda != INVALID_HANDLE_VALUE) {
      do {
        const std::wstring nombre = encontrado.cFileName;
        if (nombre == L"." || nombre == L"..") {
          continue;
        }
        if ((encontrado.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) {
          borrar(carpeta + L"\\" + nombre);
        } else {
          DeleteFileW((carpeta + L"\\" + nombre).c_str());
        }
      } while (FindNextFileW(busqueda, &encontrado) != 0);
      FindClose(busqueda);
    }
    RemoveDirectoryW(carpeta.c_str());
  }

  std::wstring ruta_;
};

std::optional<SalidaServidor> esperar_salida(const ProcesoDelServidor& proceso) {
  std::optional<SalidaServidor> salida;
  esperar_que([&] { return (salida = proceso.salida()).has_value(); }, 60s);
  return salida;
}

std::optional<ventrik::protocolo::DatosPublicos> datos_publicos(const std::wstring& carpeta) {
  ventrik::cifrado::Secreto leido;
  return ventrik::leer_archivo(carpeta + ventrik::protocolo::kArchivoPublico, ventrik::protocolo::kMaximoDatosPublicos,
                               leido) == ventrik::LecturaArchivo::leido
             ? ventrik::protocolo::leer_datos_publicos(leido.bytes())
             : std::nullopt;
}

ventrik::protocolo::ServidorNuevo con_primera_invitacion() {
  ventrik::protocolo::ServidorNuevo nuevo;
  nuevo.nombre = "Con invitaciones";
  ventrik::elegir_nivel(nuevo.seguridad, ventrik::Nivel::basico);
  nuevo.dueno = identidad_de("Dueño")->publica();
  nuevo.nombre_dueno = "Dueño";
  nuevo.red.solo_con_invitacion = true;
  nuevo.invitacion.emplace();
  nuevo.invitacion->secreto.fill(0x31);
  nuevo.invitacion->codigo = {'A', 'B', 'C', 'D', '2', '3', '4', '5'};
  nuevo.invitacion->opciones.usos = 2;
  return nuevo;
}

}

TEST_CASE("ventrik_servidor.exe real: el dueño crea invitaciones y la primera de --crear deja entrar a alguien nuevo") {
  const std::wstring exe = ventrik::cliente::exe_del_servidor();
  REQUIRE_FALSE(exe.empty());
  Raiz raiz;
  const std::wstring carpeta = raiz.de(L"Invitaciones");
  auto creado = ProcesoDelServidor::lanzar(exe, {L"--crear", L"--carpeta", carpeta},
                                           ventrik::protocolo::armar_servidor_nuevo(con_primera_invitacion()).bytes());
  REQUIRE(creado);
  const auto salida_crear = esperar_salida(*creado);
  REQUIRE(salida_crear);
  REQUIRE(static_cast<int>(*salida_crear) == static_cast<int>(SalidaServidor::bien));

  const std::uint16_t puerto = puerto_libre();
  auto andando = ProcesoDelServidor::lanzar(
      exe, {L"--carpeta", carpeta, L"--sin-consola", L"--local", L"--puerto", std::to_wstring(puerto)},
      ventrik::protocolo::armar_entrada({}, {}).bytes(), carpeta);
  REQUIRE(andando);
  REQUIRE(esperar_que([&] { return ventrik::cliente::esta_andando(carpeta); }, 60s));
  const auto publicos = datos_publicos(carpeta);
  REQUIRE(publicos);
  const ventrik::red::Direccion destino{kLocal, puerto};
  const ventrik::cifrado::Huella huella(publicos->huella);

  {
    auto quien = presentacion("Nueva invitada");
    auto invitacion = std::make_shared<ventrik::protocolo::UsarInvitacion>();
    invitacion->secreto.fill(0x31);
    quien.invitacion = std::move(invitacion);
    ventrik::cliente::OpcionesConexion opciones;
    opciones.tiempo_para_saludar = 30s;
    const auto estado = ventrik::cliente::conectar(destino, huella, quien, opciones).estado;
    CHECK(estado != EstadoConexion::invitacion_invalida);
    CHECK(estado == EstadoConexion::conectado);
  }

  {
    Cliente dueno(destino, huella, "Dueño");
    CHECK(dueno.entrar().rol == ventrik::protocolo::Rol::dueno);
    dueno.ordenar(ventrik::protocolo::CrearInvitacion{});
    const auto negado = dueno.esperar<ventrik::protocolo::Negado>(
        [](const ventrik::protocolo::Negado& cual) {
          return cual.pedido == ventrik::protocolo::TipoMensaje::crear_invitacion;
        },
        3s);
    CHECK_FALSE(negado);
    CHECK(dueno.esperar<ventrik::protocolo::InvitacionCreada>({}, 10s));
  }

  REQUIRE(ventrik::cliente::detener_servidor(carpeta));
  CHECK(esperar_salida(*andando) == SalidaServidor::bien);
}
