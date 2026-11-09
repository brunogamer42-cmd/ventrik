#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

#include <windows.h>
#include <sddl.h>

#include "client/bajados.h"
#include "client/descargas.h"
#include "client/guardados.h"
#include "common/antivirus/caja.h"
#include "common/archivos.h"
#include "common/utf.h"
#include "conexion_de_archivos.h"
#include <doctest/doctest.h>

namespace {
namespace cliente = ventrik::cliente;
using cliente::AlAbrir;
using cliente::Comprobado;
using cliente::Fase;
using cliente::Falla;

struct Carpeta {
  Carpeta() : ruta(prueba::carpeta_temporal_nueva()) { ventrik::crear_carpetas(ruta); }
  ~Carpeta() {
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
  Carpeta(const Carpeta&) = delete;
  Carpeta& operator=(const Carpeta&) = delete;

  std::wstring ruta;
};

std::wstring escribir(const Carpeta& carpeta, const std::wstring& nombre, const std::vector<std::uint8_t>& datos) {
  const std::wstring ruta = carpeta.ruta + L"\\" + nombre;
  REQUIRE(ventrik::escribir_archivo_completo(ruta, datos));
  return ruta;
}

void marcar(const std::wstring& ruta) {
  const HANDLE h = CreateFileW((ruta + L":Zone.Identifier").c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                               FILE_ATTRIBUTE_NORMAL, nullptr);
  REQUIRE(h != INVALID_HANDLE_VALUE);
  const std::string texto = "[ZoneTransfer]\r\nZoneId=3\r\n";
  DWORD escritos = 0;
  CHECK(WriteFile(h, texto.data(), static_cast<DWORD>(texto.size()), &escritos, nullptr) != FALSE);
  CloseHandle(h);
}

ventrik::antivirus::Manija trabar(const std::wstring& ruta) {
  const HANDLE h = CreateFileW(ruta.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
  REQUIRE(h != INVALID_HANDLE_VALUE);
  return ventrik::antivirus::Manija(h);
}

template <typename T>
bool esperar(const T& quien) {
  const auto hasta = std::chrono::steady_clock::now() + std::chrono::seconds(30);
  while (quien.ocupado()) {
    if (std::chrono::steady_clock::now() > hasta) {
      return false;
    }
    Sleep(2);
  }
  return true;
}

ventrik::protocolo::Adjunto adjunto_de(const std::vector<std::uint8_t>& datos, std::string nombre, std::uint8_t cual) {
  ventrik::protocolo::Adjunto adjunto;
  adjunto.id.fill(cual);
  adjunto.nombre = std::move(nombre);
  adjunto.tamano = datos.size();
  adjunto.huella = prueba::huella_de(datos);
  adjunto.marca = static_cast<std::uint8_t>(ventrik::protocolo::EstadoArchivo::analizado);
  return adjunto;
}

cliente::ServidorGuardado tano() {
  cliente::ServidorGuardado servidor;
  servidor.direccion = {0xC0A80099, 7700};
  servidor.huella.fill(0xAB);
  servidor.nombre = "Tano";
  return servidor;
}

cliente::VistaDeArchivo vista_lista(std::uint32_t id, const ventrik::protocolo::Adjunto& adjunto, std::wstring ruta) {
  cliente::VistaDeArchivo vista;
  vista.id = id;
  vista.archivo = adjunto.id;
  vista.nombre = adjunto.nombre;
  vista.tamano = adjunto.tamano;
  vista.hecho = adjunto.tamano;
  vista.fase = Fase::lista;
  vista.ruta = std::move(ruta);
  vista.huella = adjunto.huella;
  return vista;
}

cliente::BajadaRecordada recordada(const ventrik::protocolo::Adjunto& adjunto, const std::wstring& ruta) {
  cliente::BajadaRecordada bajada;
  bajada.archivo = adjunto.id;
  bajada.tamano = adjunto.tamano;
  bajada.huella = adjunto.huella;
  bajada.ruta = ventrik::a_utf8(ruta);
  return bajada;
}

const auto kSeguir = [] { return true; };
}

TEST_CASE("La huella de un archivo ya bajado se calcula entera: coincide, cambió, otro tamaño, no está o es una carpeta") {
  Carpeta c;
  const auto datos = prueba::contenido_de_prueba(3 * (1u << 20) + 17, 5);
  const auto huella = prueba::huella_de(datos);
  const std::wstring ruta = escribir(c, L"foto.png", datos);
  CHECK(cliente::comprobar_archivo(ruta, datos.size(), huella, kSeguir) == Comprobado::coincide);
  auto cambiado = datos;
  cambiado[2 * (1u << 20) + 3] ^= 1;
  const std::wstring otra = escribir(c, L"otra.png", cambiado);
  CHECK(cliente::comprobar_archivo(otra, datos.size(), huella, kSeguir) == Comprobado::distinto);
  CHECK(cliente::comprobar_archivo(ruta, datos.size() + 1, huella, kSeguir) == Comprobado::distinto);
  CHECK(cliente::comprobar_archivo(ruta, datos.size() - 1, huella, kSeguir) == Comprobado::distinto);
  CHECK(cliente::comprobar_archivo(c.ruta + L"\\no_esta.png", datos.size(), huella, kSeguir) == Comprobado::no_esta);
  CHECK(cliente::comprobar_archivo(c.ruta + L"\\no\\esta.png", datos.size(), huella, kSeguir) == Comprobado::no_esta);
  const std::wstring carpeta = c.ruta + L"\\carpeta.png";
  REQUIRE(CreateDirectoryW(carpeta.c_str(), nullptr) != FALSE);
  CHECK(cliente::comprobar_archivo(carpeta, datos.size(), huella, kSeguir) == Comprobado::no_esta);
  RemoveDirectoryW(carpeta.c_str());
  int vueltas = 0;
  CHECK(cliente::comprobar_archivo(ruta, datos.size(), huella, [&vueltas] { return ++vueltas <= 2; }) ==
        Comprobado::cortado);
  CHECK(vueltas == 3);
  CHECK(cliente::comprobar_archivo(ruta, datos.size(), huella, [] { return false; }) == Comprobado::cortado);
  const auto chico = prueba::contenido_de_prueba(10, 1);
  const std::wstring ruta_chica = escribir(c, L"chico.txt", chico);
  CHECK(cliente::comprobar_archivo(ruta_chica, chico.size(), prueba::huella_de(chico), kSeguir) == Comprobado::coincide);
}

TEST_CASE("Un archivo ya bajado que otro programa tiene trabado se reconoce solo por nombre y tamaño") {
  Carpeta c;
  const auto datos = prueba::contenido_de_prueba(2 * (1u << 20) + 5, 8);
  const auto huella = prueba::huella_de(datos);
  const std::wstring ruta = escribir(c, L"planilla.xlsx", datos);
  {
    const auto trabado = trabar(ruta);
    CHECK(cliente::comprobar_archivo(ruta, datos.size(), huella, kSeguir) == Comprobado::solo_nombre_y_tamano);
    CHECK(cliente::comprobar_archivo(ruta, datos.size() + 1, huella, kSeguir) == Comprobado::distinto);
  }
  {
    const HANDLE h = CreateFileW(ruta.c_str(), GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                                 OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    REQUIRE(h != INVALID_HANDLE_VALUE);
    const ventrik::antivirus::Manija abierto(h);
    OVERLAPPED donde{};
    donde.Offset = 1u << 20;
    REQUIRE(LockFileEx(h, LOCKFILE_EXCLUSIVE_LOCK | LOCKFILE_FAIL_IMMEDIATELY, 0, 4096, 0, &donde) != FALSE);
    CHECK(cliente::comprobar_archivo(ruta, datos.size(), huella, kSeguir) == Comprobado::solo_nombre_y_tamano);
    CHECK(UnlockFileEx(h, 0, 4096, 0, &donde) != FALSE);
  }
  CHECK(cliente::comprobar_archivo(ruta, datos.size(), huella, kSeguir) == Comprobado::coincide);
}

TEST_CASE("Los nombres posibles de un archivo bajado son los que usa la bajada, en el mismo orden") {
  const auto rutas = cliente::rutas_posibles(L"C:\\x", "foto.png");
  REQUIRE(rutas.size() == cliente::kMaximoRepetidos);
  CHECK(rutas[0] == L"C:\\x\\foto.png");
  CHECK(rutas[1] == L"C:\\x\\foto (2).png");
  CHECK(rutas.back() == L"C:\\x\\foto (99).png");
  for (std::size_t ocupadas = 0; ocupadas < rutas.size(); ++ocupadas) {
    const auto hasta = rutas.begin() + static_cast<std::ptrdiff_t>(ocupadas);
    const auto elegida = cliente::ruta_para_guardar(
        L"C:\\x", "foto.png", [&rutas, hasta](const std::wstring& ruta) { return std::find(rutas.begin(), hasta, ruta) != hasta; });
    REQUIRE(elegida);
    CHECK(*elegida == rutas[ocupadas]);
  }
  const auto sin_extension = cliente::rutas_posibles(L"C:\\x", "notas");
  REQUIRE(sin_extension.size() == cliente::kMaximoRepetidos);
  CHECK(sin_extension[1] == L"C:\\x\\notas (2)");
  CHECK(cliente::rutas_posibles(L"C:\\x", "CON.txt").empty());
  CHECK(cliente::rutas_posibles(L"", "foto.png").empty());
}

TEST_CASE("La marca de internet de un archivo bajado se mira en su Zone.Identifier") {
  Carpeta c;
  const std::wstring ruta = escribir(c, L"foto.png", prueba::contenido_de_prueba(100, 2));
  CHECK_FALSE(cliente::tiene_marca_de_internet(ruta));
  marcar(ruta);
  CHECK(cliente::tiene_marca_de_internet(ruta));
  CHECK_FALSE(cliente::tiene_marca_de_internet(c.ruta + L"\\no_esta.png"));
}

TEST_CASE("Sin registro, un archivo bajado se busca en la carpeta por nombre y tamaño y se acepta solo si coincide la huella") {
  Carpeta c;
  const auto datos = prueba::contenido_de_prueba(5000, 9);
  const std::wstring primera = escribir(c, L"foto.png", prueba::contenido_de_prueba(5000, 10));
  escribir(c, L"foto (2).png", prueba::contenido_de_prueba(4999, 9));
  const std::wstring buena = escribir(c, L"foto (3).png", datos);
  marcar(buena);
  cliente::PedidoDeComprobacion pedido;
  pedido.archivo.fill(4);
  pedido.nombre = "foto.png";
  pedido.tamano = datos.size();
  pedido.huella = prueba::huella_de(datos);
  pedido.carpeta = c.ruta;

  auto resultado = cliente::comprobar(pedido, kSeguir);
  CHECK(resultado.resultado == Comprobado::coincide);
  CHECK(resultado.ruta == buena);
  CHECK_FALSE(resultado.sin_marca);
  CHECK(resultado.pedido.archivo == pedido.archivo);
  CHECK(resultado.pedido.nombre == "foto.png");
  CHECK(resultado.pedido.carpeta == c.ruta);

  auto con_ruta = pedido;
  con_ruta.ruta = primera;
  resultado = cliente::comprobar(con_ruta, kSeguir);
  CHECK(resultado.resultado == Comprobado::distinto);
  CHECK(resultado.ruta == primera);
  CHECK_FALSE(resultado.sin_marca);
  con_ruta.ruta = buena;
  resultado = cliente::comprobar(con_ruta, kSeguir);
  CHECK(resultado.resultado == Comprobado::coincide);
  CHECK_FALSE(resultado.sin_marca);
  con_ruta.ruta = c.ruta + L"\\borrada.png";
  resultado = cliente::comprobar(con_ruta, kSeguir);
  CHECK(resultado.resultado == Comprobado::no_esta);
  CHECK(resultado.ruta == con_ruta.ruta);

  REQUIRE(DeleteFileW(buena.c_str()) != FALSE);
  resultado = cliente::comprobar(pedido, kSeguir);
  CHECK(resultado.resultado == Comprobado::no_esta);
  CHECK(resultado.ruta.empty());
  CHECK_FALSE(resultado.sin_marca);
  const std::wstring parecida = escribir(c, L"foto (4).png", prueba::contenido_de_prueba(5000, 11));
  {
    const auto trabado = trabar(parecida);
    resultado = cliente::comprobar(pedido, kSeguir);
    CHECK(resultado.resultado == Comprobado::solo_nombre_y_tamano);
    CHECK(resultado.ruta == parecida);
    CHECK(resultado.sin_marca);
    const std::wstring despues = escribir(c, L"foto (6).png", datos);
    resultado = cliente::comprobar(pedido, kSeguir);
    CHECK(resultado.resultado == Comprobado::coincide);
    CHECK(resultado.ruta == despues);
    CHECK(resultado.sin_marca);
  }
  CHECK(cliente::comprobar(pedido, [] { return false; }).resultado == Comprobado::cortado);
}

TEST_CASE("Al abrir un archivo ya bajado: se abre si coincide la huella, se pregunta si solo coinciden nombre y tamaño, y si no se avisa") {
  cliente::ResultadoDeComprobacion resultado;
  resultado.resultado = Comprobado::coincide;
  CHECK(cliente::al_abrir(resultado) == AlAbrir::abrir);
  resultado.resultado = Comprobado::solo_nombre_y_tamano;
  CHECK(cliente::al_abrir(resultado) == AlAbrir::preguntar_sin_huella);
  resultado.pedido.sin_huella_aceptado = true;
  CHECK(cliente::al_abrir(resultado) == AlAbrir::abrir);
  resultado.resultado = Comprobado::distinto;
  CHECK(cliente::al_abrir(resultado) == AlAbrir::avisar_cambio);
  resultado.resultado = Comprobado::no_esta;
  CHECK(cliente::al_abrir(resultado) == AlAbrir::avisar_cambio);
}

TEST_CASE("El comprobador trabaja en otro hilo de baja prioridad, atiende primero lo que se va a abrir y no repite pedidos") {
  Carpeta c;
  const auto grande = prueba::contenido_de_prueba(48u << 20, 3);
  const std::wstring ruta_grande = escribir(c, L"grande.bin", grande);
  const auto chico = prueba::contenido_de_prueba(100, 4);
  const std::wstring ruta_chica = escribir(c, L"chico.bin", chico);
  const auto pedido = [](std::uint8_t cual, const std::wstring& ruta, const std::vector<std::uint8_t>& datos, bool abrir) {
    cliente::PedidoDeComprobacion p;
    p.archivo.fill(cual);
    p.nombre = "x.bin";
    p.tamano = datos.size();
    p.huella = prueba::huella_de(datos);
    p.ruta = ruta;
    p.para_abrir = abrir;
    return p;
  };
  std::mutex candado;
  std::vector<DWORD> hilos;
  std::vector<int> prioridades;
  cliente::Comprobador comprobador([&] {
    const std::lock_guard<std::mutex> guardia(candado);
    hilos.push_back(GetCurrentThreadId());
    prioridades.push_back(GetThreadPriority(GetCurrentThread()));
  });
  CHECK_FALSE(comprobador.ocupado());
  const std::vector<cliente::PedidoDeComprobacion> pedidos = {
      pedido(1, ruta_grande, grande, false), pedido(2, ruta_grande, grande, false),
      pedido(3, ruta_grande, grande, false), pedido(3, ruta_grande, grande, false), pedido(4, ruta_chica, chico, true)};
  for (const auto& uno : pedidos) {
    comprobador.pedir(uno);
  }
  CHECK(comprobador.ocupado());
  REQUIRE(esperar(comprobador));
  const auto listos = comprobador.tomar();
  REQUIRE(listos.size() == 4u);
  const auto lugar = [&listos](std::uint8_t cual) {
    return std::find_if(listos.begin(), listos.end(), [cual](const auto& r) { return r.pedido.archivo[0] == cual; }) -
           listos.begin();
  };
  CHECK(lugar(4) == 0);
  CHECK(lugar(1) == 1);
  CHECK(lugar(2) == 2);
  CHECK(lugar(3) == 3);
  for (const auto& listo : listos) {
    CHECK(listo.resultado == Comprobado::coincide);
  }
  CHECK(comprobador.tomar().empty());
  {
    const std::lock_guard<std::mutex> guardia(candado);
    REQUIRE(hilos.size() >= 4u);
    for (std::size_t i = 0; i < hilos.size(); ++i) {
      CHECK(hilos[i] != GetCurrentThreadId());
      CHECK(prioridades[i] == THREAD_PRIORITY_BELOW_NORMAL);
    }
  }
  comprobador.pedir(pedido(5, ruta_chica, chico, false));
  REQUIRE(esperar(comprobador));
  CHECK(comprobador.tomar().size() == 1u);

  std::vector<cliente::PedidoDeComprobacion> muchos;
  for (std::uint8_t i = 10; i < 20; ++i) {
    muchos.push_back(pedidos[0]);
    muchos.back().archivo.fill(i);
  }
  const auto antes = std::chrono::steady_clock::now();
  {
    cliente::Comprobador apurado([] {});
    for (const auto& uno : muchos) {
      apurado.pedir(uno);
    }
  }
  CHECK(std::chrono::steady_clock::now() - antes < std::chrono::seconds(2));
}

TEST_CASE("Lo bajado se anota y, al volver a entrar, se muestra solo si coincide la huella; si cambió o no está se avisa y se olvida") {
  Carpeta c;
  const auto datos = prueba::contenido_de_prueba(70000, 6);
  const std::wstring ruta = escribir(c, L"foto.png", datos);
  const cliente::ServidorGuardado servidor = tano();
  cliente::Guardados guardados;
  guardados.servidores = {servidor};
  const auto adjunto = adjunto_de(datos, "foto.png", 7);
  const cliente::VistaDeArchivo bajada = vista_lista(12, adjunto, ruta);
  {
    cliente::Recordados recordados([] {});
    auto cambios = recordados.anotar({bajada}, guardados, servidor);
    CHECK(cambios.guardar);
    CHECK(cambios.vistas);
    REQUIRE(cliente::bajada_de(guardados, servidor, adjunto.id) != nullptr);
    CHECK(cliente::bajada_de(guardados, servidor, adjunto.id)->ruta == ventrik::a_utf8(ruta));
    CHECK(cliente::bajada_de(guardados, servidor, adjunto.id)->huella == adjunto.huella);
    REQUIRE(recordados.vistas().size() == 1u);
    CHECK(recordados.vistas()[0].fase == Fase::lista);
    cambios = recordados.anotar({bajada}, guardados, servidor);
    CHECK_FALSE(cambios.guardar);
    CHECK_FALSE(cambios.vistas);
    auto subida = bajada;
    subida.id = 13;
    subida.subida = true;
    subida.archivo->fill(8);
    auto pasando = bajada;
    pasando.id = 14;
    pasando.fase = Fase::pasando;
    pasando.archivo->fill(9);
    auto sin_huella = bajada;
    sin_huella.id = 15;
    sin_huella.huella = {};
    sin_huella.archivo->fill(10);
    cambios = recordados.anotar({bajada, subida, pasando, sin_huella}, guardados, servidor);
    CHECK_FALSE(cambios.guardar);
    CHECK(guardados.bajadas.size() == 1u);
    CHECK(recordados.vistas().size() == 1u);
  }
  {
    cliente::Recordados recordados([] {});
    CHECK(recordados.comprobar(adjunto, guardados, servidor, c.ruta));
    REQUIRE(recordados.vistas().size() == 1u);
    CHECK(recordados.vistas()[0].fase == Fase::comprobando);
    REQUIRE(esperar(recordados));
    const auto cambios = recordados.tomar(guardados, servidor);
    CHECK(cambios.vistas);
    CHECK_FALSE(cambios.guardar);
    CHECK(cambios.para_abrir.empty());
    REQUIRE(recordados.vistas().size() == 1u);
    const cliente::VistaDeArchivo vista = recordados.vistas()[0];
    CHECK(vista.fase == Fase::lista);
    CHECK(vista.ruta == ruta);
    CHECK(vista.sin_marca);
    CHECK_FALSE(vista.sin_huella);
    CHECK_FALSE(vista.subida);
    CHECK(vista.archivo == adjunto.id);
    CHECK(vista.huella == adjunto.huella);
    CHECK(vista.tamano == datos.size());

    CHECK_FALSE(recordados.abrir(c.ruta + L"\\otra.png", false, {}));
    CHECK(recordados.abrir(ruta, false, {}));
    REQUIRE(esperar(recordados));
    auto abrir = recordados.tomar(guardados, servidor);
    REQUIRE(abrir.para_abrir.size() == 1u);
    CHECK(abrir.para_abrir[0].resultado == Comprobado::coincide);
    CHECK(abrir.para_abrir[0].ruta == ruta);
    CHECK(cliente::al_abrir(abrir.para_abrir[0]) == AlAbrir::abrir);

    auto cambiado = datos;
    cambiado[100] ^= 0xFF;
    REQUIRE(ventrik::escribir_archivo_completo(ruta, cambiado));
    CHECK(recordados.abrir(ruta, false, {}));
    REQUIRE(esperar(recordados));
    abrir = recordados.tomar(guardados, servidor);
    REQUIRE(abrir.para_abrir.size() == 1u);
    CHECK(abrir.para_abrir[0].resultado == Comprobado::distinto);
    CHECK(cliente::al_abrir(abrir.para_abrir[0]) == AlAbrir::avisar_cambio);
    CHECK(abrir.guardar);
    CHECK(cliente::bajada_de(guardados, servidor, adjunto.id) == nullptr);
    REQUIRE(recordados.vistas().size() == 1u);
    CHECK(recordados.vistas()[0].fase == Fase::fallo);
    CHECK(recordados.vistas()[0].falla == Falla::cambio_en_la_carpeta);
    CHECK(recordados.vistas()[0].ruta.empty());
    CHECK_FALSE(recordados.abrir(ruta, false, {}));
  }
  REQUIRE(cliente::recordar_bajada(guardados, servidor, recordada(adjunto, ruta)));
  {
    cliente::Recordados recordados([] {});
    CHECK(recordados.comprobar(adjunto, guardados, servidor, c.ruta));
    REQUIRE(esperar(recordados));
    const auto cambios = recordados.tomar(guardados, servidor);
    CHECK(cambios.guardar);
    CHECK(cliente::bajada_de(guardados, servidor, adjunto.id) == nullptr);
    REQUIRE(recordados.vistas().size() == 1u);
    CHECK(recordados.vistas()[0].fase == Fase::fallo);
    CHECK(recordados.vistas()[0].falla == Falla::cambio_en_la_carpeta);
  }
  REQUIRE(DeleteFileW(ruta.c_str()) != FALSE);
  REQUIRE(cliente::recordar_bajada(guardados, servidor, recordada(adjunto, ruta)));
  {
    cliente::Recordados recordados([] {});
    CHECK(recordados.comprobar(adjunto, guardados, servidor, c.ruta));
    REQUIRE(esperar(recordados));
    const auto cambios = recordados.tomar(guardados, servidor);
    CHECK(cambios.guardar);
    CHECK(cliente::bajada_de(guardados, servidor, adjunto.id) == nullptr);
    REQUIRE(recordados.vistas().size() == 1u);
    CHECK(recordados.vistas()[0].fase == Fase::fallo);
    CHECK(recordados.vistas()[0].falla == Falla::no_esta_en_la_carpeta);
  }
}

TEST_CASE("Sin registro se busca en la carpeta, un registro con otra huella no se cree y un resultado viejo no pisa una bajada nueva") {
  Carpeta c;
  const auto datos = prueba::contenido_de_prueba(9000, 12);
  const auto parecido = prueba::contenido_de_prueba(9000, 77);
  const std::wstring primera = escribir(c, L"foto.png", parecido);
  const std::wstring segunda = escribir(c, L"foto (2).png", datos);
  const cliente::ServidorGuardado servidor = tano();
  cliente::Guardados guardados;
  guardados.servidores = {servidor};
  const auto adjunto = adjunto_de(datos, "foto.png", 7);
  {
    cliente::Recordados recordados([] {});
    CHECK_FALSE(recordados.comprobar(adjunto, guardados, servidor, c.ruta));
    CHECK(recordados.vistas().empty());
    REQUIRE(esperar(recordados));
    const auto cambios = recordados.tomar(guardados, servidor);
    CHECK(cambios.guardar);
    REQUIRE(recordados.vistas().size() == 1u);
    CHECK(recordados.vistas()[0].fase == Fase::lista);
    CHECK(recordados.vistas()[0].ruta == segunda);
    REQUIRE(cliente::bajada_de(guardados, servidor, adjunto.id) != nullptr);
    CHECK(cliente::bajada_de(guardados, servidor, adjunto.id)->ruta == ventrik::a_utf8(segunda));
  }
  {
    cliente::Recordados recordados([] {});
    const auto otro = adjunto_de(prueba::contenido_de_prueba(123, 1), "nada.png", 8);
    CHECK_FALSE(recordados.comprobar(otro, guardados, servidor, c.ruta));
    REQUIRE(esperar(recordados));
    const auto cambios = recordados.tomar(guardados, servidor);
    CHECK_FALSE(cambios.guardar);
    CHECK(cambios.para_abrir.empty());
    CHECK(recordados.vistas().empty());
  }
  guardados.bajadas.clear();
  auto falsa = recordada(adjunto, primera);
  falsa.huella = prueba::huella_de(parecido);
  REQUIRE(cliente::recordar_bajada(guardados, servidor, falsa));
  {
    cliente::Recordados recordados([] {});
    CHECK_FALSE(recordados.comprobar(adjunto, guardados, servidor, c.ruta));
    CHECK(recordados.vistas().empty());
    REQUIRE(esperar(recordados));
    const auto cambios = recordados.tomar(guardados, servidor);
    CHECK(cambios.guardar);
    REQUIRE(recordados.vistas().size() == 1u);
    CHECK(recordados.vistas()[0].ruta == segunda);
    REQUIRE(cliente::bajada_de(guardados, servidor, adjunto.id) != nullptr);
    CHECK(cliente::bajada_de(guardados, servidor, adjunto.id)->ruta == ventrik::a_utf8(segunda));
    CHECK(cliente::bajada_de(guardados, servidor, adjunto.id)->huella == adjunto.huella);
  }
  guardados.bajadas.clear();
  {
    cliente::Recordados recordados([] {});
    const auto nueva = adjunto_de(prueba::contenido_de_prueba(321, 2), "nueva.png", 9);
    CHECK_FALSE(recordados.comprobar(nueva, guardados, servidor, c.ruta));
    const auto bajada = vista_lista(30, nueva, c.ruta + L"\\bajada_nueva.png");
    CHECK(recordados.anotar({bajada}, guardados, servidor).guardar);
    REQUIRE(esperar(recordados));
    const auto cambios = recordados.tomar(guardados, servidor);
    CHECK_FALSE(cambios.guardar);
    REQUIRE(recordados.vistas().size() == 1u);
    CHECK(recordados.vistas()[0].fase == Fase::lista);
    CHECK(recordados.vistas()[0].ruta == bajada.ruta);
    CHECK(cliente::bajada_de(guardados, servidor, nueva.id) != nullptr);
  }
  guardados.bajadas.clear();
  {
    const auto trabado = trabar(segunda);
    cliente::Recordados recordados([] {});
    recordados.comprobar(adjunto, guardados, servidor, c.ruta);
    REQUIRE(esperar(recordados));
    const auto cambios = recordados.tomar(guardados, servidor);
    CHECK_FALSE(cambios.guardar);
    CHECK(guardados.bajadas.empty());
    REQUIRE(recordados.vistas().size() == 1u);
    CHECK(recordados.vistas()[0].fase == Fase::lista);
    CHECK(recordados.vistas()[0].sin_huella);
    CHECK(recordados.vistas()[0].ruta == segunda);
    CHECK(recordados.abrir(segunda, false, {}));
    REQUIRE(esperar(recordados));
    auto abrir = recordados.tomar(guardados, servidor);
    REQUIRE(abrir.para_abrir.size() == 1u);
    CHECK(cliente::al_abrir(abrir.para_abrir[0]) == AlAbrir::preguntar_sin_huella);
    CHECK(recordados.abrir(segunda, true, {}));
    REQUIRE(esperar(recordados));
    abrir = recordados.tomar(guardados, servidor);
    REQUIRE(abrir.para_abrir.size() == 1u);
    CHECK(cliente::al_abrir(abrir.para_abrir[0]) == AlAbrir::abrir);
  }
  {
    cliente::Recordados recordados([] {});
    const auto del_motor = vista_lista(40, adjunto, segunda);
    auto subida = del_motor;
    subida.subida = true;
    CHECK_FALSE(recordados.abrir(segunda, false, {subida}));
    CHECK(recordados.abrir(segunda, false, {subida, del_motor}));
    REQUIRE(esperar(recordados));
    const auto abrir = recordados.tomar(guardados, servidor);
    REQUIRE(abrir.para_abrir.size() == 1u);
    CHECK(abrir.para_abrir[0].resultado == Comprobado::coincide);
    CHECK(cliente::al_abrir(abrir.para_abrir[0]) == AlAbrir::abrir);
  }
}

TEST_CASE("Un archivo ya bajado sin permiso de lectura o con comodines en la ruta no se acepta por nombre y tamaño") {
  Carpeta c;
  const auto datos = prueba::contenido_de_prueba(4000, 21);
  const auto huella = prueba::huella_de(datos);
  const std::wstring ruta = escribir(c, L"juego.exe", datos);
  const auto permisos = [&ruta](const wchar_t* sddl) {
    PSECURITY_DESCRIPTOR descriptor = nullptr;
    REQUIRE(ConvertStringSecurityDescriptorToSecurityDescriptorW(sddl, SDDL_REVISION_1, &descriptor, nullptr) != FALSE);
    const BOOL puesto = SetFileSecurityW(ruta.c_str(), DACL_SECURITY_INFORMATION, descriptor);
    LocalFree(descriptor);
    REQUIRE(puesto != FALSE);
  };
  permisos(L"D:P(A;;0x00100080;;;WD)");
  CHECK(cliente::comprobar_archivo(ruta, datos.size(), huella, kSeguir) == Comprobado::distinto);
  permisos(L"D:P(A;;FA;;;WD)");
  CHECK(cliente::comprobar_archivo(ruta, datos.size(), huella, kSeguir) == Comprobado::coincide);
  CHECK(cliente::comprobar_archivo(c.ruta + L"\\jue*.exe", datos.size(), huella, kSeguir) == Comprobado::no_esta);
  CHECK(cliente::comprobar_archivo(c.ruta + L"\\juego.ex?", datos.size(), huella, kSeguir) == Comprobado::no_esta);
}

TEST_CASE("Un pedido en curso no se repite, abrir muestra Comprobando, una bajada nueva en la misma ruta deja sin valor a la vieja y se guarda una vez al terminar") {
  Carpeta c;
  const auto grande = prueba::contenido_de_prueba(64u << 20, 13);
  const std::wstring ruta_grande = escribir(c, L"grande.bin", grande);
  const auto adjunto_grande = adjunto_de(grande, "grande.bin", 3);
  cliente::PedidoDeComprobacion pedido;
  pedido.archivo = adjunto_grande.id;
  pedido.nombre = adjunto_grande.nombre;
  pedido.tamano = adjunto_grande.tamano;
  pedido.huella = adjunto_grande.huella;
  pedido.ruta = ruta_grande;
  std::atomic<int> avisos{0};
  {
    cliente::Comprobador comprobador([&avisos] { ++avisos; });
    comprobador.pedir(pedido);
    Sleep(20);
    comprobador.pedir(pedido);
    REQUIRE(esperar(comprobador));
    const auto listos = comprobador.tomar();
    REQUIRE(listos.size() == 1u);
    CHECK(listos[0].resultado == Comprobado::coincide);
  }
  CHECK(avisos.load() >= 2);

  const cliente::ServidorGuardado servidor = tano();
  cliente::Guardados guardados;
  guardados.servidores = {servidor};
  const auto chico = prueba::contenido_de_prueba(800, 14);
  const std::wstring ruta_chica = escribir(c, L"foto.png", chico);
  const auto adjunto_chico = adjunto_de(chico, "foto.png", 2);
  std::atomic<int> llegados{0};
  cliente::Recordados recordados([&llegados] { ++llegados; });
  const auto en_vistas = [&recordados](const ventrik::protocolo::IdArchivo& id) -> const cliente::VistaDeArchivo* {
    for (const auto& vista : recordados.vistas()) {
      if (vista.archivo == id) {
        return &vista;
      }
    }
    return nullptr;
  };
  CHECK_FALSE(recordados.comprobar(adjunto_chico, guardados, servidor, c.ruta));
  CHECK_FALSE(recordados.comprobar(adjunto_grande, guardados, servidor, c.ruta));
  const auto hasta = std::chrono::steady_clock::now() + std::chrono::seconds(30);
  while (llegados.load() == 0 && std::chrono::steady_clock::now() < hasta) {
    Sleep(1);
  }
  REQUIRE(llegados.load() >= 1);
  auto cambios = recordados.tomar(guardados, servidor);
  CHECK(recordados.ocupado());
  CHECK_FALSE(cambios.guardar);
  CHECK(cliente::bajada_de(guardados, servidor, adjunto_chico.id) != nullptr);
  REQUIRE(esperar(recordados));
  cambios = recordados.tomar(guardados, servidor);
  CHECK(cambios.guardar);
  CHECK(cliente::bajada_de(guardados, servidor, adjunto_grande.id) != nullptr);
  CHECK_FALSE(recordados.tomar(guardados, servidor).guardar);

  CHECK(recordados.abrir(ruta_chica, false, {}));
  REQUIRE(en_vistas(adjunto_chico.id) != nullptr);
  CHECK(en_vistas(adjunto_chico.id)->fase == Fase::comprobando);
  REQUIRE(esperar(recordados));
  const auto abrir = recordados.tomar(guardados, servidor);
  REQUIRE(abrir.para_abrir.size() == 1u);
  CHECK(abrir.para_abrir[0].resultado == Comprobado::coincide);
  REQUIRE(en_vistas(adjunto_chico.id) != nullptr);
  CHECK(en_vistas(adjunto_chico.id)->fase == Fase::lista);

  const auto otro = prueba::contenido_de_prueba(900, 15);
  const auto adjunto_otro = adjunto_de(otro, "foto.png", 4);
  REQUIRE(ventrik::escribir_archivo_completo(ruta_chica, otro));
  cambios = recordados.anotar({vista_lista(50, adjunto_otro, ruta_chica)}, guardados, servidor);
  CHECK(cambios.guardar);
  CHECK(cliente::bajada_de(guardados, servidor, adjunto_chico.id) == nullptr);
  CHECK(cliente::bajada_de(guardados, servidor, adjunto_otro.id) != nullptr);
  REQUIRE(en_vistas(adjunto_chico.id) != nullptr);
  CHECK(en_vistas(adjunto_chico.id)->fase == Fase::fallo);
  CHECK(en_vistas(adjunto_chico.id)->falla == Falla::cambio_en_la_carpeta);
  CHECK(en_vistas(adjunto_chico.id)->ruta.empty());
  CHECK(recordados.abrir(ruta_chica, false, {}));
  REQUIRE(esperar(recordados));
  const auto el_nuevo = recordados.tomar(guardados, servidor);
  REQUIRE(el_nuevo.para_abrir.size() == 1u);
  CHECK(el_nuevo.para_abrir[0].pedido.archivo == adjunto_otro.id);
  CHECK(el_nuevo.para_abrir[0].resultado == Comprobado::coincide);
}
