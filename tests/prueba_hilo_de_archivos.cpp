#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include <windows.h>

#include "client/hilo_de_archivos.h"
#include "cliente_de_prueba.h"
#include "common/archivos.h"
#include "common/cifrado/codigo_dueno.h"
#include "conexion_de_archivos.h"
#include "server/almacen.h"
#include <doctest/doctest.h>

namespace {
using namespace prueba;
using namespace ventrik::protocolo;
namespace cliente = ventrik::cliente;

struct Montaje {
  Montaje() : carpeta(carpeta_temporal_nueva()) {
    ventrik::servidor::Opciones opciones;
    opciones.archivos.carpeta = carpeta + ventrik::servidor::kSubcarpetaArchivos;
    opciones.archivos.medir_disco = [](std::uint64_t& libre, std::uint64_t& total) {
      libre = 100ull << 30;
      total = 1000ull << 30;
      return true;
    };
    opciones.codigo_dueno = ventrik::cifrado::CodigoDueno::generar();
    codigo = opciones.codigo_dueno;
    servidor = std::make_unique<ServidorDePrueba>(opciones);
  }
  ~Montaje() {
    servidor.reset();
    borrar_carpeta(carpeta);
  }

  std::wstring carpeta;
  std::optional<ventrik::cifrado::CodigoDueno> codigo;
  std::unique_ptr<ServidorDePrueba> servidor;
};

struct Lugar {
  Lugar() : ruta(carpeta_temporal_nueva()) { ventrik::crear_carpetas(ruta); }
  ~Lugar() {
    WIN32_FIND_DATAW datos{};
    const HANDLE busqueda = FindFirstFileW((ruta + L"\\*").c_str(), &datos);
    if (busqueda != INVALID_HANDLE_VALUE) {
      do {
        if ((datos.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0) {
          DeleteFileW((ruta + L"\\" + datos.cFileName).c_str());
        }
      } while (FindNextFileW(busqueda, &datos) != 0);
      FindClose(busqueda);
    }
    RemoveDirectoryW(ruta.c_str());
  }
  Lugar(const Lugar&) = delete;
  Lugar& operator=(const Lugar&) = delete;

  std::wstring ruta;
};

cliente::OpcionesHilo opciones_para(const ServidorDePrueba& servidor, const std::wstring& carpeta) {
  cliente::OpcionesHilo opciones;
  opciones.destino = servidor.direccion();
  opciones.huella = servidor.huella();
  opciones.motor.carpeta = carpeta;
  opciones.motor.tamano_maximo = 2147483647ull;
  opciones.motor.espacio_libre = [](const std::wstring&) -> std::uint64_t { return 100ull << 30; };
  opciones.motor.marcar = [](const std::wstring&) { return true; };
  opciones.espera_minima = std::chrono::milliseconds(0);
  opciones.espera_maxima = std::chrono::milliseconds(0);
  return opciones;
}

std::optional<std::vector<cliente::VistaDeArchivo>> atender(Cliente& persona, cliente::HiloDeArchivos& hilo) {
  auto novedades = hilo.tomar();
  if (novedades.pedir_pase) {
    persona.ordenar(PedirPase{});
    const auto pase = persona.esperar<Pase>();
    REQUIRE(pase);
    hilo.pase(pase->pase);
  }
  return novedades.vistas;
}

void escribir(const std::wstring& ruta, const std::vector<std::uint8_t>& datos) {
  const HANDLE archivo = CreateFileW(ruta.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
  REQUIRE(archivo != INVALID_HANDLE_VALUE);
  DWORD escritos = 0;
  const BOOL bien = WriteFile(archivo, datos.data(), static_cast<DWORD>(datos.size()), &escritos, nullptr);
  CloseHandle(archivo);
  REQUIRE(bien != 0);
  REQUIRE(escritos == datos.size());
}

std::vector<std::uint8_t> leer_todo(const std::wstring& ruta) {
  const HANDLE archivo =
      CreateFileW(ruta.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (archivo == INVALID_HANDLE_VALUE) {
    return {};
  }
  LARGE_INTEGER tamano{};
  if (GetFileSizeEx(archivo, &tamano) == 0 || tamano.QuadPart < 0) {
    CloseHandle(archivo);
    return {};
  }
  std::vector<std::uint8_t> datos(static_cast<std::size_t>(tamano.QuadPart));
  DWORD leidos = 0;
  const BOOL bien = ReadFile(archivo, datos.data(), static_cast<DWORD>(datos.size()), &leidos, nullptr);
  CloseHandle(archivo);
  return bien != 0 && leidos == datos.size() ? datos : std::vector<std::uint8_t>();
}

}

TEST_CASE("El hilo de archivos sube a un servidor real, se publica en el chat y otra persona lo baja con los mismos bytes") {
  Montaje m;
  Cliente ana(*m.servidor, "Ana", m.codigo);
  ana.entrar();
  const auto politica_ana = ana.esperar<PoliticaDeArchivos>();
  REQUIRE(politica_ana);
  ana.ordenar(CrearCanal{"charla", TipoCanal::texto, false});
  const auto creado = ana.esperar<CanalCreado>([](const CanalCreado& c) { return c.canal.nombre == "charla"; });
  REQUIRE(creado);
  const std::uint32_t canal = creado->canal.id;
  ana.ordenar(MirarCanal{canal});
  Cliente beto(*m.servidor, "Beto");
  beto.entrar();
  const auto politica_beto = beto.esperar<PoliticaDeArchivos>();
  REQUIRE(politica_beto);
  beto.ordenar(MirarCanal{canal});

  Lugar origen;
  Lugar descargas;
  const auto datos = contenido_de_prueba(300000, 11);
  const std::wstring ruta = origen.ruta + L"\\informe.txt";
  escribir(ruta, datos);
  cliente::HiloDeArchivos hilo_ana(opciones_para(*m.servidor, origen.ruta));
  hilo_ana.politica(*politica_ana);
  hilo_ana.subir(ruta, canal);
  const auto con_archivo = [canal](const MensajeChat& mensaje) {
    return mensaje.canal == canal && mensaje.adjunto.has_value();
  };
  std::optional<MensajeChat> publicado;
  const auto limite_ana = std::chrono::steady_clock::now() + std::chrono::seconds(30);
  while (!publicado && std::chrono::steady_clock::now() < limite_ana) {
    atender(ana, hilo_ana);
    publicado = ana.esperar<MensajeChat>(con_archivo, std::chrono::milliseconds(50));
  }
  REQUIRE(publicado);
  CHECK(publicado->adjunto->nombre == "informe.txt");
  CHECK(publicado->adjunto->tamano == datos.size());

  const auto para_beto = beto.esperar<MensajeChat>(con_archivo);
  REQUIRE(para_beto);
  cliente::HiloDeArchivos hilo_beto(opciones_para(*m.servidor, descargas.ruta));
  hilo_beto.politica(*politica_beto);
  hilo_beto.bajar(*para_beto->adjunto, canal);
  bool termino = false;
  const auto limite_beto = std::chrono::steady_clock::now() + std::chrono::seconds(30);
  while (!termino && std::chrono::steady_clock::now() < limite_beto) {
    const auto vistas = atender(beto, hilo_beto);
    if (vistas && !vistas->empty()) {
      REQUIRE(vistas->front().fase != cliente::Fase::fallo);
      termino = vistas->front().fase == cliente::Fase::lista;
    }
    Sleep(20);
  }
  CHECK(termino);
  CHECK(leer_todo(descargas.ruta + L"\\informe.txt") == datos);
}

TEST_CASE("Un 7z con contraseña pide la contraseña aunque su cabecera no lo diga") {
  namespace antivirus = ventrik::antivirus;
  const antivirus::Programas siete{antivirus::carpeta_de_programas(antivirus::kCarpeta7zip), antivirus::huellas_de_7zip()};
  if (antivirus::comprobar_programas(siete) != antivirus::Problema::ninguno) {
    MESSAGE("Sin 7-Zip de verdad: se saltea");
    return;
  }
  Lugar origen;
  escribir(origen.ruta + L"\\a.txt", std::vector<std::uint8_t>(100, static_cast<std::uint8_t>('a')));
  antivirus::PedidoDeCaja pedido;
  pedido.programa = siete.carpeta + L"\\7z.exe";
  pedido.argumentos = {L"a", L"-t7z", L"-pclave1", origen.ruta + L"\\x.7z", origen.ruta + L"\\a.txt"};
  pedido.carpeta_de_trabajo = origen.ruta;
  pedido.carpeta_escribible = origen.ruta;
  pedido.tiempo_maximo = std::chrono::seconds(60);
  const antivirus::ResultadoDeCaja resultado = antivirus::correr_en_caja(pedido);
  REQUIRE(resultado.fin == antivirus::FinDeCaja::termino);
  REQUIRE(resultado.codigo == 0);
  cliente::OpcionesHilo opciones;
  opciones.motor.carpeta = origen.ruta;
  opciones.motor.tamano_maximo = 2147483647ull;
  opciones.motor.espacio_libre = [](const std::wstring&) -> std::uint64_t { return 100ull << 30; };
  opciones.motor.marcar = [](const std::wstring&) { return true; };
  opciones.espera_minima = std::chrono::milliseconds(0);
  opciones.espera_maxima = std::chrono::milliseconds(0);
  opciones.comprimidos.siete_zip = siete;
  opciones.comprimidos.carpeta_temporal = origen.ruta;
  cliente::HiloDeArchivos hilo(opciones);
  PoliticaDeArchivos politica;
  politica.tamano_maximo = 1ull << 30;
  politica.antivirus = true;
  hilo.politica(politica);
  hilo.subir(origen.ruta + L"\\x.7z", 7);
  std::optional<cliente::PideContrasena> pide;
  REQUIRE(esperar_que(
      [&] {
        auto novedades = hilo.tomar();
        if (novedades.pide_contrasena) {
          pide = novedades.pide_contrasena;
        }
        return pide.has_value();
      },
      std::chrono::seconds(20)));
  CHECK(pide->nombre == "x.7z");
  CHECK(pide->canal == 7u);
}
