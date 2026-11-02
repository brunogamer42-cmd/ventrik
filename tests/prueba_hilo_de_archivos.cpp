#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include <windows.h>

#include "antivirus_falso.h"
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

struct ComprimidosDeMentira {
  ventrik::antivirus::falso::Falso clam{ventrik::antivirus::falso::segundos_de_ahora()};
  ventrik::antivirus::falso::CarpetaTemporal siete{L"siete"};
  ventrik::antivirus::falso::CarpetaTemporal temporales{L"tmp"};
  std::array<ventrik::antivirus::HuellaFija, 1> huellas{};
  bool listo = false;

  ComprimidosDeMentira() {
    const std::wstring destino = siete.ruta + L"\\7z.exe";
    if (!ventrik::antivirus::falso::copiar(ventrik::antivirus::falso::carpeta_del_exe() + L"\\clamav_falso.exe", destino)) {
      return;
    }
    const auto huella = ventrik::antivirus::falso::sha256_de(destino);
    if (!huella) {
      return;
    }
    huellas[0] = {L"7z.exe", *huella};
    listo = clam.listo;
  }

  void preparar(cliente::OpcionesHilo& opciones) const {
    opciones.antivirus.clamav = clam.opciones().clamav;
    opciones.antivirus.carpeta_base = clam.base.ruta;
    opciones.antivirus.carpeta_trabajo = clam.trabajo.ruta;
    opciones.antivirus.espera_por_memoria = std::chrono::minutes(0);
    opciones.antivirus.espera_por_voz = std::chrono::minutes(0);
    opciones.comprimidos.siete_zip = {siete.ruta,
                                      gsl::span<const ventrik::antivirus::HuellaFija>(huellas.data(), huellas.size())};
    opciones.comprimidos.carpeta_temporal = temporales.ruta;
    opciones.comprimidos.tiempo_de_lista = std::chrono::seconds(20);
    opciones.comprimidos.tiempo_de_abrir = std::chrono::seconds(30);
    opciones.comprimidos.espacio_libre = [](const std::wstring&) -> std::uint64_t { return 100ull << 30; };
    opciones.freshclam = false;
  }
};

struct Seguimiento {
  std::optional<cliente::PideContrasena> pide;
  std::vector<cliente::Etapa> etapas;
  std::optional<cliente::Motivo> fin;
};

void atender_todo(Cliente& persona, cliente::HiloDeArchivos& hilo, Seguimiento& seguimiento) {
  auto novedades = hilo.tomar();
  if (novedades.pedir_pase) {
    persona.ordenar(PedirPase{});
    const auto pase = persona.esperar<Pase>();
    REQUIRE(pase);
    hilo.pase(pase->pase);
  }
  if (novedades.pide_contrasena) {
    seguimiento.pide = novedades.pide_contrasena;
  }
  seguimiento.etapas.insert(seguimiento.etapas.end(), novedades.etapas.begin(), novedades.etapas.end());
  if (novedades.fin_protegido) {
    seguimiento.fin = novedades.fin_protegido;
  }
}

std::vector<std::uint8_t> con_cabecera(std::vector<std::uint8_t> cabecera, const std::string& resto) {
  cabecera.push_back(static_cast<std::uint8_t>('\n'));
  cabecera.insert(cabecera.end(), resto.begin(), resto.end());
  return cabecera;
}

std::vector<std::uint8_t> zip_protegido(const std::string& resto) {
  std::vector<std::uint8_t> cabecera = {'P', 'K', 3, 4, 20, 0, 1, 0};
  cabecera.resize(30, 0);
  return con_cabecera(std::move(cabecera), resto);
}

std::vector<std::uint8_t> siete_z(const std::string& resto) {
  return con_cabecera({0x37, 0x7A, 0xBC, 0xAF, 0x27, 0x1C, 0x00, 0x04}, resto);
}

template <typename Condicion>
std::optional<MensajeChat> esperar_publicado(Cliente& persona, cliente::HiloDeArchivos& hilo, Seguimiento& seguimiento,
                                             std::uint32_t canal, Condicion al_publicar) {
  const auto hasta = std::chrono::steady_clock::now() + std::chrono::seconds(30);
  while (std::chrono::steady_clock::now() < hasta) {
    atender_todo(persona, hilo, seguimiento);
    auto mensaje = persona.esperar<MensajeChat>(
        [canal](const MensajeChat& m) { return m.canal == canal && m.adjunto && m.adjunto->nombre == "informe.txt"; },
        std::chrono::milliseconds(50));
    if (mensaje) {
      al_publicar();
      return mensaje;
    }
  }
  return std::nullopt;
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

TEST_CASE("Mientras 7-Zip mira si un comprimido pide contraseña, otra subida sigue y se publica") {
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

  ComprimidosDeMentira cm;
  REQUIRE(cm.listo);
  Lugar origen;
  const std::wstring informe = origen.ruta + L"\\informe.txt";
  const std::wstring lento = origen.ruta + L"\\lento.7z";
  escribir(informe, contenido_de_prueba(300000, 12));
  escribir(lento, siete_z("lenta\nclave\n"));
  auto opciones = opciones_para(*m.servidor, origen.ruta);
  cm.preparar(opciones);
  cliente::HiloDeArchivos hilo(opciones);
  PoliticaDeArchivos politica = *politica_ana;
  politica.antivirus = true;
  hilo.politica(politica);
  Seguimiento seguimiento;
  hilo.subir(lento, canal);
  hilo.subir(informe, canal);
  bool pedia_antes = false;
  REQUIRE(esperar_publicado(ana, hilo, seguimiento, canal, [&] { pedia_antes = seguimiento.pide.has_value(); }));
  CHECK_FALSE(pedia_antes);
  REQUIRE(esperar_que(
      [&] {
        atender_todo(ana, hilo, seguimiento);
        return seguimiento.pide.has_value();
      },
      std::chrono::seconds(20)));
  CHECK(seguimiento.pide->nombre == "lento.7z");
}

TEST_CASE("Mientras se revisa un comprimido con contraseña, otra subida sigue y se publica") {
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

  ComprimidosDeMentira cm;
  REQUIRE(cm.listo);
  Lugar origen;
  const std::wstring informe = origen.ruta + L"\\informe.txt";
  const std::wstring protegido = origen.ruta + L"\\protegido.zip";
  escribir(informe, contenido_de_prueba(300000, 12));
  escribir(protegido, zip_protegido("tarda\nclave\n"));
  auto opciones = opciones_para(*m.servidor, origen.ruta);
  cm.preparar(opciones);
  cliente::HiloDeArchivos hilo(opciones);
  PoliticaDeArchivos politica = *politica_ana;
  politica.antivirus = true;
  hilo.politica(politica);
  Seguimiento seguimiento;
  hilo.subir(protegido, canal);
  REQUIRE(esperar_que(
      [&] {
        atender_todo(ana, hilo, seguimiento);
        return seguimiento.pide.has_value();
      },
      std::chrono::seconds(20)));
  hilo.contrasena(seguimiento.pide->id, ventrik::cifrado::secreto_de("clave"));
  REQUIRE(esperar_que(
      [&] {
        atender_todo(ana, hilo, seguimiento);
        return seguimiento.fin.has_value() ||
               std::find(seguimiento.etapas.begin(), seguimiento.etapas.end(), cliente::Etapa::abriendo) !=
                   seguimiento.etapas.end();
      },
      std::chrono::seconds(20)));
  if (seguimiento.fin && *seguimiento.fin == cliente::Motivo::sin_memoria) {
    MESSAGE("Esta PC no tiene memoria para analizar: se saltea");
    return;
  }
  REQUIRE_FALSE(seguimiento.fin);
  hilo.subir(informe, canal);
  bool termino_antes = false;
  REQUIRE(esperar_publicado(ana, hilo, seguimiento, canal, [&] { termino_antes = seguimiento.fin.has_value(); }));
  CHECK_FALSE(termino_antes);
  hilo.cancelar(seguimiento.pide->id);
  hilo.dejar_de_revisar();
  REQUIRE(esperar_que(
      [&] {
        atender_todo(ana, hilo, seguimiento);
        return seguimiento.fin.has_value();
      },
      std::chrono::seconds(15)));
  CHECK(*seguimiento.fin == cliente::Motivo::cancelado);
}
