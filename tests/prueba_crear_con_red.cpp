#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <windows.h>

#include "caminos_de_prueba.h"
#include "common/archivos.h"
#include "common/cifrado/boveda.h"
#include "common/cifrado/identidad.h"
#include "common/protocol/hostear.h"
#include "common/protocol/huella_lenta.h"
#include "identidad_de_prueba.h"
#include "server/base.h"
#include "server/consulta.h"
#include "server/crear.h"
#include "server/invitaciones.h"
#include "server/mudanza.h"
#include <doctest/doctest.h>

using ventrik::protocolo::ConfigDeRed;
using ventrik::protocolo::PrimeraInvitacion;
using ventrik::protocolo::ServidorNuevo;
using ventrik::servidor::Creado;

namespace {

class Carpeta {
 public:
  Carpeta() {
    std::array<wchar_t, MAX_PATH> base{};
    REQUIRE(GetTempPathW(static_cast<DWORD>(base.size()), base.data()) > 0);
    static std::atomic<int> creadas{0};
    ruta_ = std::wstring(base.data()) + L"ventrik_crear_red_" + std::to_wstring(GetCurrentProcessId()) + L"_" +
            std::to_wstring(++creadas) + L"_ñ";
  }
  ~Carpeta() { borrar(ruta_); }
  Carpeta(const Carpeta&) = delete;
  Carpeta& operator=(const Carpeta&) = delete;

  const std::wstring& ruta() const { return ruta_; }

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

ServidorNuevo servidor_nuevo() {
  ServidorNuevo nuevo;
  nuevo.nombre = "Casa con red";
  ventrik::elegir_nivel(nuevo.seguridad, ventrik::Nivel::basico);
  nuevo.dueno = prueba::identidad_de("Dueña de la red")->publica();
  nuevo.nombre_dueno = "Dueña";
  return nuevo;
}

PrimeraInvitacion primera_invitacion() {
  PrimeraInvitacion invitacion;
  invitacion.secreto.fill(0x31);
  invitacion.codigo = {'H', 'K', '4', 'T', 'Z', '7', 'W', 'C'};
  invitacion.opciones.vence = 1;
  invitacion.opciones.usos = 2;
  invitacion.opciones.temporal = true;
  return invitacion;
}

struct Abierta {
  std::unique_ptr<ventrik::servidor::Base> base;
  ventrik::cifrado::Secreto clave_invitaciones;
};

Abierta abrir(const std::wstring& carpeta) {
  auto cargada = ventrik::cifrado::cargar_o_crear_identidad(carpeta, std::nullopt, true);
  REQUIRE(cargada.boveda);
  auto historial = cargada.boveda->derivar(ventrik::cifrado::kEtiquetaHistorial);
  auto invitaciones = cargada.boveda->derivar(ventrik::cifrado::kEtiquetaInvitaciones);
  REQUIRE(historial);
  REQUIRE(invitaciones);
  auto base = ventrik::servidor::Base::abrir(carpeta + ventrik::servidor::kArchivoBase, "General", std::move(*historial));
  REQUIRE(base);
  return {std::move(base), std::move(*invitaciones)};
}

std::vector<std::uint8_t> bytes_de(const ConfigDeRed& config) {
  return caminos_de_prueba::escrito(ventrik::protocolo::escribir_config_de_red, config);
}

bool existe(const std::wstring& ruta) { return GetFileAttributesW(ruta.c_str()) != INVALID_FILE_ATTRIBUTES; }

}

TEST_CASE("Crear guarda la red del asistente y la primera invitación, con el dueño como creador y la clave de la bóveda") {
  Carpeta raiz;
  const std::wstring carpeta = raiz.ruta() + L"\\Casa";
  REQUIRE(ventrik::crear_carpetas(raiz.ruta()));
  auto nuevo = servidor_nuevo();
  nuevo.red.puerto = 7820;
  nuevo.red.upnp = true;
  nuevo.red.usar_relay = true;
  nuevo.red.solo_con_invitacion = true;
  nuevo.red.relays = {caminos_de_prueba::relay_de_prueba()};
  nuevo.invitacion = primera_invitacion();
  const std::uint64_t antes = ventrik::servidor::ahora_ms();
  REQUIRE(ventrik::servidor::crear_servidor(carpeta, nuevo, "General") == Creado::hecho);
  const std::uint64_t despues = ventrik::servidor::ahora_ms();
  auto abierta = abrir(carpeta);
  const std::optional<ConfigDeRed> red = abierta.base->leer_config_de_red();
  REQUIRE(red);
  CHECK(bytes_de(*red) == bytes_de(nuevo.red));
  const auto invitacion = primera_invitacion();
  const auto del_secreto = ventrik::servidor::hmac_del_secreto(abierta.clave_invitaciones, invitacion.secreto);
  const auto del_codigo = ventrik::servidor::hmac_del_codigo(abierta.clave_invitaciones, invitacion.codigo);
  REQUIRE(del_secreto);
  REQUIRE(del_codigo);
  const auto ahora = ventrik::servidor::ahora_ms();
  CHECK(abierta.base->invitaciones_activas(ahora) == 1);
  const auto encontrada = abierta.base->buscar_invitacion(*del_secreto, false, ahora);
  REQUIRE(encontrada);
  CHECK(encontrada->creador == nuevo.dueno);
  CHECK(encontrada->usos_maximos == 5);
  CHECK(encontrada->usos == 0);
  CHECK(encontrada->temporal);
  CHECK_FALSE(encontrada->sin_contrasena);
  CHECK_FALSE(encontrada->un_solo_uso);
  CHECK(encontrada->creada_ms >= antes);
  CHECK(encontrada->creada_ms <= despues);
  CHECK(encontrada->vence_ms == encontrada->creada_ms + 3600000);
  const auto por_codigo = abierta.base->buscar_invitacion(*del_codigo, true, ahora);
  REQUIRE(por_codigo);
  CHECK(por_codigo->id == encontrada->id);
  ventrik::cifrado::Secreto otra_clave(32);
  CHECK_FALSE(abierta.base->buscar_invitacion(*ventrik::servidor::hmac_del_secreto(otra_clave, invitacion.secreto), false,
                                              ahora));
}

TEST_CASE("Crear sin invitación no guarda ninguna, y con la red o las opciones de la invitación rotas no crea nada") {
  Carpeta raiz;
  REQUIRE(ventrik::crear_carpetas(raiz.ruta()));
  {
    const std::wstring carpeta = raiz.ruta() + L"\\Sin";
    REQUIRE(ventrik::servidor::crear_servidor(carpeta, servidor_nuevo(), "General") == Creado::hecho);
    auto abierta = abrir(carpeta);
    CHECK(abierta.base->invitaciones_activas(ventrik::servidor::ahora_ms()) == 0);
    CHECK(abierta.base->invitaciones(ventrik::servidor::ahora_ms()).empty());
    const std::optional<ConfigDeRed> red = abierta.base->leer_config_de_red();
    REQUIRE(red);
    CHECK(bytes_de(*red) == bytes_de(ConfigDeRed{}));
  }
  {
    auto rota = servidor_nuevo();
    rota.red.puerto = 80;
    CHECK(ventrik::servidor::crear_servidor(raiz.ruta() + L"\\Rota", rota, "General") == Creado::datos_rotos);
    CHECK_FALSE(existe(raiz.ruta() + L"\\Rota"));
  }
  {
    auto rota = servidor_nuevo();
    rota.red.relays.resize(ventrik::protocolo::kMaximoRelays + 1, caminos_de_prueba::relay_de_prueba());
    CHECK(ventrik::servidor::crear_servidor(raiz.ruta() + L"\\Relays", rota, "General") == Creado::datos_rotos);
    CHECK_FALSE(existe(raiz.ruta() + L"\\Relays"));
  }
  for (const auto& [vence, usos] : {std::make_pair(std::uint8_t{7}, std::uint8_t{0}), std::make_pair(std::uint8_t{0},
                                                                                                    std::uint8_t{7})}) {
    auto rota = servidor_nuevo();
    auto invitacion = primera_invitacion();
    invitacion.opciones.vence = vence;
    invitacion.opciones.usos = usos;
    rota.invitacion = invitacion;
    CHECK(ventrik::servidor::crear_servidor(raiz.ruta() + L"\\Opciones", rota, "General") == Creado::datos_rotos);
    CHECK_FALSE(existe(raiz.ruta() + L"\\Opciones"));
  }
}

TEST_CASE("Filtro6675 primera invitacion: un codigo invalido no crea nada, y con relay la busqueda y la prueba quedan atadas a la huella del servidor") {
  Carpeta raiz;
  REQUIRE(ventrik::crear_carpetas(raiz.ruta()));
  const auto relay = caminos_de_prueba::relay_de_prueba();
  for (const std::uint8_t letra : {std::uint8_t{'9'}, std::uint8_t{'1'}, std::uint8_t{'a'}, std::uint8_t{0}}) {
    auto rota = servidor_nuevo();
    auto invitacion = primera_invitacion();
    invitacion.codigo[5] = letra;
    rota.invitacion = invitacion;
    CHECK(ventrik::servidor::crear_servidor(raiz.ruta() + L"\\Codigo", rota, "General") == Creado::datos_rotos);
    CHECK_FALSE(existe(raiz.ruta() + L"\\Codigo"));
  }
  {
    auto nuevo = servidor_nuevo();
    nuevo.red.usar_relay = true;
    nuevo.red.relays = {relay};
    auto invitacion = primera_invitacion();
    invitacion.codigo[5] = '3';
    nuevo.invitacion = invitacion;
    const std::wstring carpeta = raiz.ruta() + L"\\Lenta";
    REQUIRE(ventrik::servidor::crear_servidor(carpeta, nuevo, "General") == Creado::hecho);
    auto cargada = ventrik::cifrado::cargar_o_crear_identidad(carpeta, std::nullopt, true);
    REQUIRE(cargada.identidad);
    const ventrik::cifrado::Huella::Bytes huella_servidor = cargada.identidad->huella().bytes();
    ventrik::cifrado::Huella::Bytes otra_huella = huella_servidor;
    otra_huella[0] ^= 1;
    auto abierta = abrir(carpeta);
    const auto lentas = abierta.base->huellas_lentas(ventrik::servidor::ahora_ms());
    REQUIRE(lentas.size() == 1);
    const auto lento = ventrik::protocolo::huella_lenta(invitacion.codigo);
    REQUIRE(lento);
    CHECK(lentas[0].huella_lenta == lento->busqueda);
    CHECK(ventrik::protocolo::prueba_lenta_valida(*lento, huella_servidor, lentas[0].prueba));
    CHECK_FALSE(ventrik::protocolo::prueba_lenta_valida(*lento, otra_huella, lentas[0].prueba));
    CHECK(lentas[0].vence_ms != 0);
  }
  {
    auto nuevo = servidor_nuevo();
    auto invitacion = primera_invitacion();
    invitacion.codigo[5] = '3';
    nuevo.invitacion = invitacion;
    const std::wstring carpeta = raiz.ruta() + L"\\SinRelay";
    REQUIRE(ventrik::servidor::crear_servidor(carpeta, nuevo, "General") == Creado::hecho);
    auto abierta = abrir(carpeta);
    const auto ahora = ventrik::servidor::ahora_ms();
    CHECK(abierta.base->invitaciones_activas(ahora) == 1);
    CHECK(abierta.base->huellas_lentas(ahora).empty());
  }
}
