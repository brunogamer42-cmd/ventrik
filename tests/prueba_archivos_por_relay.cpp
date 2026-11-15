#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include <windows.h>

#include "client/hilo_de_archivos.h"
#include "cliente_de_prueba.h"
#include "common/archivos.h"
#include "conexion_de_archivos.h"
#include "relay_de_prueba.h"
#include "server/almacen.h"
#include "servidor_con_relay.h"
#include "servidor_de_prueba.h"
#include <doctest/doctest.h>

namespace {
using namespace prueba;
using namespace std::chrono_literals;
using namespace ventrik::protocolo;
namespace cliente = ventrik::cliente;
namespace red = ventrik::red;

std::uint16_t puerto_sin_nadie() {
  const auto escucha = red::escuchar({kLocal, 0});
  REQUIRE(escucha.valido());
  const auto local = red::direccion_local(escucha);
  REQUIRE(local);
  return local->puerto;
}

struct ArchivosConRelay {
  ArchivosConRelay() : carpeta(carpeta_temporal_nueva()), origen(carpeta_temporal_nueva()) {
    ventrik::crear_carpetas(origen);
    auto opciones = opciones_con_base(archivo);
    opciones.archivos.carpeta = carpeta + ventrik::servidor::kSubcarpetaArchivos;
    opciones.archivos.medir_disco = [](std::uint64_t& libre, std::uint64_t& total) {
      libre = 100ull << 30;
      total = 1000ull << 30;
      return true;
    };
    codigo = opciones.codigo_dueno;
    servidor = std::make_unique<ServidorDePrueba>(opciones);
    REQUIRE(esperar_que([&] { return relay.el_relay().servidores_anotados() == 1; }, 15s));
  }
  ~ArchivosConRelay() {
    servidor.reset();
    borrar_carpeta(carpeta);
    borrar_carpeta(origen);
  }

  RelayDePrueba relay{opciones_del_relay()};
  std::wstring archivo = base_con_relay(relay, false, L"ventrik_archivos_relay_");
  std::wstring carpeta;
  std::wstring origen;
  std::optional<ventrik::cifrado::CodigoDueno> codigo;
  std::unique_ptr<ServidorDePrueba> servidor;
};

cliente::OpcionesHilo opciones_por_relay(const ArchivosConRelay& m) {
  cliente::OpcionesHilo opciones;
  opciones.destino = {kLocal, puerto_sin_nadie()};
  opciones.huella = m.servidor->huella();
  opciones.relay = camino_del_relay(m.relay);
  opciones.motor.carpeta = m.origen;
  opciones.motor.tamano_maximo = 2147483647ull;
  opciones.motor.espacio_libre = [](const std::wstring&) -> std::uint64_t { return 100ull << 30; };
  opciones.motor.marcar = [](const std::wstring&) { return true; };
  opciones.espera_minima = std::chrono::milliseconds(0);
  opciones.espera_maxima = std::chrono::milliseconds(0);
  return opciones;
}

void escribir(const std::wstring& ruta, const std::vector<std::uint8_t>& datos) {
  const HANDLE archivo = CreateFileW(ruta.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
  REQUIRE(archivo != INVALID_HANDLE_VALUE);
  DWORD escritos = 0;
  const BOOL bien = WriteFile(archivo, datos.data(), static_cast<DWORD>(datos.size()), &escritos, nullptr);
  CloseHandle(archivo);
  REQUIRE(bien != 0);
}

}

TEST_CASE("Archivos por relay: una subida chica por el relay llega al chat") {
  ArchivosConRelay m;
  Cliente ana(*m.servidor, "Ana", m.codigo);
  ana.entrar();
  const auto politica = ana.esperar<PoliticaDeArchivos>();
  REQUIRE(politica);
  ana.ordenar(CrearCanal{"charla", TipoCanal::texto, false});
  const auto creado = ana.esperar<CanalCreado>([](const CanalCreado& c) { return c.canal.nombre == "charla"; });
  REQUIRE(creado);
  const std::uint32_t canal = creado->canal.id;
  ana.ordenar(MirarCanal{canal});

  const auto datos = contenido_de_prueba(20000, 7);
  const std::wstring ruta = m.origen + L"\\nota.txt";
  escribir(ruta, datos);
  cliente::HiloDeArchivos hilo(opciones_por_relay(m));
  hilo.politica(*politica);
  hilo.subir(ruta, canal);
  const auto con_archivo = [canal](const MensajeChat& mensaje) {
    return mensaje.canal == canal && mensaje.adjunto.has_value();
  };
  std::optional<MensajeChat> publicado;
  const auto limite = std::chrono::steady_clock::now() + 30s;
  while (!publicado && std::chrono::steady_clock::now() < limite) {
    auto novedades = hilo.tomar();
    if (novedades.pedir_pase) {
      ana.ordenar(PedirPase{});
      const auto pase = ana.esperar<Pase>();
      REQUIRE(pase);
      hilo.pase(pase->pase);
    }
    publicado = ana.esperar<MensajeChat>(con_archivo, 50ms);
  }
  REQUIRE(publicado);
  CHECK(publicado->adjunto->nombre == "nota.txt");
  CHECK(publicado->adjunto->tamano == datos.size());
}
