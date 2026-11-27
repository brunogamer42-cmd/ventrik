#include <algorithm>
#include <atomic>
#include <chrono>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include <windows.h>

#include "antivirus_falso.h"
#include "cliente_de_prueba.h"
#include "common/archivos.h"
#include "common/cifrado/codigo_dueno.h"
#include "common/proceso.h"
#include "conexion_de_archivos.h"
#include "server/almacen.h"
#include <doctest/doctest.h>

using namespace prueba;
using namespace ventrik::protocolo;
using ventrik::servidor::Evento;
namespace falso = ventrik::antivirus::falso;

namespace {
class AntivirusDePrueba : public ventrik::antivirus::Antivirus {
 public:
  ventrik::antivirus::Problema analizar(const std::vector<ventrik::antivirus::ArchivoAAnalizar>& tanda,
                                        std::vector<ventrik::antivirus::Resultado>& resultados) override {
    for (const auto& archivo : tanda) {
      ventrik::cifrado::Secreto contenido;
      ventrik::leer_archivo(archivo.ruta, 64 * 1024 * 1024, contenido);
      const std::string texto(reinterpret_cast<const char*>(contenido.bytes().data()), contenido.size());
      ventrik::antivirus::Resultado resultado;
      if (texto.find("VIRUS") != std::string::npos) {
        resultado.conclusion = ventrik::antivirus::Conclusion::virus;
        resultado.firma = "Prueba.Virus-1";
      } else if (texto.find("ROTO") != std::string::npos) {
        resultado.conclusion = ventrik::antivirus::Conclusion::no_se_pudo;
      } else if (texto.find("TARDE") != std::string::npos) {
        resultado.conclusion = ventrik::antivirus::Conclusion::limpio;
        std::thread([ruta = archivo.ruta] {
          std::this_thread::sleep_for(std::chrono::milliseconds(300));
          DeleteFileW(ruta.c_str());
        }).detach();
      } else {
        resultado.conclusion = ventrik::antivirus::Conclusion::limpio;
      }
      resultados.push_back(resultado);
    }
    return ventrik::antivirus::Problema::ninguno;
  }
  EstadoAntivirus estado() override { return EstadoAntivirus::listo; }
  std::uint64_t fecha_de_la_base_ms() override { return 1; }
};

class AntivirusLento : public ventrik::antivirus::Antivirus {
 public:
  ventrik::antivirus::Problema analizar(const std::vector<ventrik::antivirus::ArchivoAAnalizar>& tanda,
                                        std::vector<ventrik::antivirus::Resultado>& resultados) override {
    empezados_ += static_cast<int>(tanda.size());
    while (!soltar_.load()) {
      std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    for (std::size_t i = 0; i < tanda.size(); ++i) {
      resultados.push_back(ventrik::antivirus::Resultado{ventrik::antivirus::Conclusion::limpio, ""});
    }
    return ventrik::antivirus::Problema::ninguno;
  }
  EstadoAntivirus estado() override { return EstadoAntivirus::listo; }
  std::uint64_t fecha_de_la_base_ms() override { return 1; }
  void soltar() { soltar_.store(true); }
  int empezados() const { return empezados_.load(); }

 private:
  std::atomic<bool> soltar_{false};
  std::atomic<int> empezados_{0};
};

class WindowsSeLoCome : public ventrik::antivirus::Antivirus {
 public:
  explicit WindowsSeLoCome(std::unique_ptr<ventrik::antivirus::Antivirus> adentro) : adentro_(std::move(adentro)) {}
  ventrik::antivirus::Problema analizar(const std::vector<ventrik::antivirus::ArchivoAAnalizar>& tanda,
                                        std::vector<ventrik::antivirus::Resultado>& resultados) override {
    for (const auto& archivo : tanda) {
      DeleteFileW(archivo.ruta.c_str());
    }
    return adentro_->analizar(tanda, resultados);
  }
  EstadoAntivirus estado() override { return adentro_->estado(); }
  std::uint64_t fecha_de_la_base_ms() override { return adentro_->fecha_de_la_base_ms(); }

 private:
  std::unique_ptr<ventrik::antivirus::Antivirus> adentro_;
};

struct Montaje {
  explicit Montaje(std::function<void(ventrik::servidor::Opciones&)> ajustar = {}) : carpeta(carpeta_temporal_nueva()) {
    ventrik::servidor::Opciones opciones;
    opciones.archivos.carpeta = carpeta + ventrik::servidor::kSubcarpetaArchivos;
    opciones.archivos.medir_disco = [](std::uint64_t& libre, std::uint64_t& total) {
      libre = 100ull << 30;
      total = 1000ull << 30;
      return true;
    };
    opciones.codigo_dueno = ventrik::cifrado::CodigoDueno::generar();
    opciones.archivos.espera_para_revisar = std::chrono::milliseconds(0);
    codigo = opciones.codigo_dueno;
    if (ajustar) {
      ajustar(opciones);
    }
    servidor = std::make_unique<ServidorDePrueba>(opciones);
  }
  ~Montaje() {
    servidor.reset();
    falso::borrar_recursivo(carpeta);
  }

  std::wstring carpeta;
  std::optional<ventrik::cifrado::CodigoDueno> codigo;
  std::unique_ptr<ServidorDePrueba> servidor;
};

ventrik::Seguridad con_antivirus() {
  ventrik::Seguridad seguridad;
  seguridad.nivel = ventrik::Nivel::personalizado;
  seguridad.opciones[ventrik::Opcion::antivirus] = 1;
  return seguridad;
}

std::wstring carpeta_de_analisis(const Montaje& montaje) {
  return montaje.carpeta + ventrik::servidor::kSubcarpetaArchivos + ventrik::servidor::kSubcarpetaAnalisis;
}

void modo_del_clamscan(const Montaje& montaje, const std::string& modo) {
  const std::wstring carpeta = carpeta_de_analisis(montaje);
  ventrik::crear_carpetas(carpeta);
  falso::escribir_texto(carpeta + L"\\ventrik_falso.txt", modo);
}

std::vector<std::uint8_t> bytes_de(const std::string& texto) { return std::vector<std::uint8_t>(texto.begin(), texto.end()); }

std::uint32_t canal_de_texto(Cliente& dueno) {
  dueno.ordenar(CrearCanal{"charla", TipoCanal::texto, false});
  const auto creado = dueno.esperar<CanalCreado>([](const CanalCreado& c) { return c.canal.nombre == "charla"; });
  REQUIRE(creado);
  return creado->canal.id;
}

std::optional<MensajeChat> publicado(Cliente& cliente) {
  return cliente.esperar<MensajeChat>([](const MensajeChat& m) { return m.adjunto.has_value(); });
}

bool contiene(const std::vector<std::uint8_t>& donde, const std::string& que) {
  return std::search(donde.begin(), donde.end(), que.begin(), que.end()) != donde.end();
}

std::vector<std::uint8_t> bytes_de_la_carpeta(const std::wstring& carpeta) {
  std::vector<std::uint8_t> todo;
  for (const std::wstring& nombre : ventrik::servidor::disco::nombres_en(carpeta)) {
    ventrik::cifrado::Secreto leido;
    if (ventrik::leer_archivo(carpeta + L"\\" + nombre, 64 * 1024 * 1024, leido) == ventrik::LecturaArchivo::leido) {
      todo.insert(todo.end(), leido.bytes().begin(), leido.bytes().end());
    }
  }
  return todo;
}
}

TEST_CASE("Al entrar llega la política de archivos y el pase abre la conexión de archivos") {
  Montaje montaje;
  Cliente ana(*montaje.servidor, "Ana", montaje.codigo);
  ana.entrar();
  const auto politica = ana.esperar<PoliticaDeArchivos>();
  REQUIRE(politica);
  CHECK(politica->tamano_maximo == kTamanosMaximos[kTamanoDeFabrica]);
  CHECK_FALSE(politica->antivirus);
  ConexionDeArchivosDePrueba conexion(*montaje.servidor, pedir_pase(ana));
  CHECK(conexion.abierta());
}

TEST_CASE("Subir y bajar da los mismos bytes y la misma huella, y se publica en el chat") {
  Montaje montaje;
  Cliente ana(*montaje.servidor, "Ana", montaje.codigo);
  ana.entrar();
  const std::uint32_t canal = canal_de_texto(ana);
  ana.ordenar(MirarCanal{canal});
  ConexionDeArchivosDePrueba conexion(*montaje.servidor, pedir_pase(ana));
  REQUIRE(conexion.abierta());
  const auto datos = contenido_de_prueba(3 * kBytesPedazo + 123, 9);
  const auto subida = subir(conexion, 1, canal, "notas.txt", datos);
  REQUIRE(subida.terminada);
  const auto analizando = ana.esperar<EstadoDeArchivo>(
      [](const EstadoDeArchivo& e) { return e.estado == static_cast<std::uint8_t>(EstadoArchivo::analizando); });
  REQUIRE(analizando);
  CHECK(analizando->archivo == subida.terminada->archivo);
  const auto mensaje = publicado(ana);
  REQUIRE(mensaje);
  CHECK(mensaje->adjunto->id == subida.terminada->archivo);
  CHECK(mensaje->adjunto->marca == static_cast<std::uint8_t>(EstadoArchivo::sin_analizar));
  CHECK(mensaje->adjunto->tamano == datos.size());
  CHECK(mensaje->adjunto->huella == huella_de(datos));
  const auto bajados = bajar(conexion, 2, subida.terminada->archivo);
  REQUIRE(bajados);
  CHECK(*bajados == datos);
  ana.ordenar(PedirHistorial{canal, 0, Sentido::viejos, 10});
  const auto historial = ana.esperar<Historial>();
  REQUIRE(historial);
  REQUIRE(historial->mensajes.size() == 1);
  REQUIRE(historial->mensajes[0].adjunto);
  CHECK(historial->mensajes[0].adjunto->nombre == "notas.txt");
}

TEST_CASE("Una huella que no coincide se rechaza y no se publica") {
  Montaje montaje;
  Cliente ana(*montaje.servidor, "Ana", montaje.codigo);
  ana.entrar();
  const std::uint32_t canal = canal_de_texto(ana);
  ConexionDeArchivosDePrueba conexion(*montaje.servidor, pedir_pase(ana));
  REQUIRE(conexion.abierta());
  const auto datos = contenido_de_prueba(1000, 3);
  const auto subida = subir(conexion, 1, canal, "a.txt", datos, huella_de(contenido_de_prueba(1000, 4)));
  REQUIRE(subida.rechazada);
  CHECK(subida.rechazada->motivo == MotivoNegado::huella_distinta);
  CHECK(ana.no_llega<MensajeChat>());
}

TEST_CASE("Un programa disfrazado de foto recibe su extensión real") {
  Montaje montaje;
  Cliente ana(*montaje.servidor, "Ana", montaje.codigo);
  ana.entrar();
  const std::uint32_t canal = canal_de_texto(ana);
  ana.ordenar(MirarCanal{canal});
  ConexionDeArchivosDePrueba conexion(*montaje.servidor, pedir_pase(ana));
  REQUIRE(conexion.abierta());
  std::vector<std::uint8_t> programa = {'M', 'Z', 0x90, 0x00};
  programa.resize(500, 0);
  REQUIRE(subir(conexion, 1, canal, "foto.jpg", programa).terminada);
  const auto mensaje = publicado(ana);
  REQUIRE(mensaje);
  CHECK(mensaje->adjunto->nombre == "foto.jpg.exe");
  CHECK(mensaje->adjunto->tipo == TipoArchivo::programa);
}

TEST_CASE("Nombres con trampas, tipos que no se aceptan, tamaño, cuota y disco lleno") {
  Montaje montaje([](ventrik::servidor::Opciones& opciones) {
    opciones.archivos.bytes_por_persona = 5000;
    opciones.archivos.bytes_por_persona_nueva = 5000;
  });
  Cliente ana(*montaje.servidor, "Ana", montaje.codigo);
  ana.entrar();
  const std::uint32_t canal = canal_de_texto(ana);
  ConexionDeArchivosDePrueba conexion(*montaje.servidor, pedir_pase(ana));
  REQUIRE(conexion.abierta());
  const auto motivo = [&](std::uint32_t numero, std::uint32_t en, const std::string& nombre, std::uint64_t tamano) {
    Subir pedido;
    pedido.transferencia = numero;
    pedido.canal = en;
    pedido.nombre = nombre;
    pedido.tamano = tamano;
    conexion.mandar(pedido);
    const auto rechazo = conexion.esperar<Rechazada>();
    REQUIRE(rechazo);
    CHECK(rechazo->transferencia == numero);
    return rechazo->motivo;
  };
  CHECK(motivo(1, canal, "CON.txt", 10) == MotivoNegado::texto_invalido);
  CHECK(motivo(2, canal, "fin.", 10) == MotivoNegado::texto_invalido);
  CHECK(motivo(3, canal, "acceso.lnk", 10) == MotivoNegado::tipo_no_aceptado);
  CHECK(motivo(4, canal, "desktop.ini", 10) == MotivoNegado::tipo_no_aceptado);
  CHECK(motivo(5, canal, "grande.bin", kTamanosMaximos[kTamanoDeFabrica] + 1) == MotivoNegado::demasiado_grande);
  CHECK(motivo(6, canal, "cuota.bin", 6000) == MotivoNegado::cuota);
  CHECK(motivo(7, 999, "nada.txt", 10) == MotivoNegado::no_existe);
  CHECK(motivo(8, kCanalGeneral, "voz.txt", 10) == MotivoNegado::sin_permiso);
}

TEST_CASE("Sin lugar en el disco no se acepta la subida") {
  Montaje montaje([](ventrik::servidor::Opciones& opciones) {
    opciones.archivos.medir_disco = [](std::uint64_t& libre, std::uint64_t& total) {
      libre = 1ull << 30;
      total = 100ull << 30;
      return true;
    };
  });
  Cliente ana(*montaje.servidor, "Ana", montaje.codigo);
  ana.entrar();
  const std::uint32_t canal = canal_de_texto(ana);
  ConexionDeArchivosDePrueba conexion(*montaje.servidor, pedir_pase(ana));
  REQUIRE(conexion.abierta());
  const auto subida = subir(conexion, 1, canal, "a.txt", contenido_de_prueba(100, 1));
  REQUIRE(subida.rechazada);
  CHECK(subida.rechazada->motivo == MotivoNegado::sin_espacio);
}

TEST_CASE("Una sola subida a la vez por persona y el número de transferencia no se repite") {
  Montaje montaje;
  Cliente ana(*montaje.servidor, "Ana", montaje.codigo);
  ana.entrar();
  const std::uint32_t canal = canal_de_texto(ana);
  ConexionDeArchivosDePrueba conexion(*montaje.servidor, pedir_pase(ana));
  REQUIRE(conexion.abierta());
  const auto datos = contenido_de_prueba(2 * kBytesPedazo, 1);
  REQUIRE(subir(conexion, 1, canal, "uno.bin", datos, {}, {}, kBytesPedazo).aceptada);
  const auto otra = subir(conexion, 2, canal, "dos.bin", datos);
  REQUIRE(otra.rechazada);
  CHECK(otra.rechazada->motivo == MotivoNegado::demasiados_a_la_vez);
  const auto repetida = subir(conexion, 1, canal, "tres.bin", datos);
  REQUIRE(repetida.rechazada);
  CHECK(repetida.rechazada->motivo == MotivoNegado::demasiados_a_la_vez);
}

TEST_CASE("Retomar una subida cortada sigue desde el último pedazo, y otra identidad no puede") {
  Montaje montaje;
  Cliente ana(*montaje.servidor, "Ana", montaje.codigo);
  ana.entrar();
  const std::uint32_t canal = canal_de_texto(ana);
  ana.ordenar(MirarCanal{canal});
  const auto datos = contenido_de_prueba(4 * kBytesPedazo + 10, 5);
  NumeroDeSubida numero{};
  {
    ConexionDeArchivosDePrueba conexion(*montaje.servidor, pedir_pase(ana));
    REQUIRE(conexion.abierta());
    const auto primera = subir(conexion, 1, canal, "largo.bin", datos, {}, {}, 2 * kBytesPedazo);
    REQUIRE(primera.aceptada);
    numero = primera.aceptada->numero;
  }
  Cliente beto(*montaje.servidor, "Beto");
  beto.entrar();
  {
    ConexionDeArchivosDePrueba ajena(*montaje.servidor, pedir_pase(beto));
    REQUIRE(ajena.abierta());
    const auto robada = subir(ajena, 1, canal, "largo.bin", datos, {}, numero);
    REQUIRE(robada.rechazada);
    CHECK(robada.rechazada->motivo == MotivoNegado::sin_permiso);
  }
  ConexionDeArchivosDePrueba otra(*montaje.servidor, pedir_pase(ana));
  REQUIRE(otra.abierta());
  const auto segunda = subir(otra, 7, canal, "largo.bin", datos, {}, numero);
  REQUIRE(segunda.aceptada);
  CHECK(segunda.aceptada->desde == 2 * kBytesPedazo);
  REQUIRE(segunda.terminada);
  const auto mensaje = publicado(ana);
  REQUIRE(mensaje);
  const auto bajados = bajar(otra, 8, segunda.terminada->archivo);
  REQUIRE(bajados);
  CHECK(*bajados == datos);
}

TEST_CASE("Retomar después de reiniciar el servidor, con el último pedazo a medio escribir") {
  const std::wstring carpeta = carpeta_temporal_nueva();
  REQUIRE(ventrik::crear_carpetas(carpeta));
  auto identidad = identidad_nueva();
  ventrik::servidor::Opciones opciones;
  opciones.archivo_base = carpeta + L"\\servidor.db";
  opciones.archivos.carpeta = carpeta + ventrik::servidor::kSubcarpetaArchivos;
  opciones.archivos.medir_disco = [](std::uint64_t& libre, std::uint64_t& total) {
    libre = 100ull << 30;
    total = 1000ull << 30;
    return true;
  };
  opciones.codigo_dueno = ventrik::cifrado::CodigoDueno::generar();
  opciones.cifrar_historial = true;
  const auto datos = contenido_de_prueba(3 * kBytesPedazo + 77, 6);
  NumeroDeSubida numero{};
  std::uint32_t canal = 0;
  {
    ServidorDePrueba servidor(opciones, &identidad);
    Cliente ana(servidor, "Retoma", opciones.codigo_dueno);
    ana.entrar();
    canal = canal_de_texto(ana);
    ConexionDeArchivosDePrueba conexion(servidor, pedir_pase(ana));
    REQUIRE(conexion.abierta());
    const auto primera = subir(conexion, 1, canal, "retoma.bin", datos, {}, {}, 2 * kBytesPedazo);
    REQUIRE(primera.aceptada);
    numero = primera.aceptada->numero;
  }
  const std::wstring archivos = opciones.archivos.carpeta;
  const auto nombres = ventrik::servidor::disco::nombres_en(archivos);
  const auto vka = std::find_if(nombres.begin(), nombres.end(),
                                [](const std::wstring& n) { return ventrik::servidor::id_de_nombre(n).has_value(); });
  REQUIRE(vka != nombres.end());
  {
    unsigned long error = 0;
    auto archivo = ventrik::servidor::disco::Archivo::abrir_para_seguir(archivos + L"\\" + *vka, error);
    REQUIRE(archivo.valido());
    const auto largo = archivo.largo();
    REQUIRE(largo);
    const std::vector<std::uint8_t> basura(1000, 0xAB);
    REQUIRE(archivo.escribir_en(*largo, basura, error));
  }
  opciones.codigo_dueno.reset();
  {
    ServidorDePrueba servidor(opciones, &identidad);
    Cliente ana(servidor, "Retoma");
    ana.entrar();
    ana.ordenar(MirarCanal{canal});
    ConexionDeArchivosDePrueba conexion(servidor, pedir_pase(ana));
    REQUIRE(conexion.abierta());
    const auto segunda = subir(conexion, 2, canal, "retoma.bin", datos, {}, numero);
    REQUIRE(segunda.aceptada);
    CHECK(segunda.aceptada->desde == 2 * kBytesPedazo);
    REQUIRE(segunda.terminada);
    REQUIRE(publicado(ana));
    const auto bajados = bajar(conexion, 3, segunda.terminada->archivo);
    REQUIRE(bajados);
    CHECK(*bajados == datos);
  }
  borrar_carpeta(carpeta);
  DeleteFileW((carpeta + L"\\servidor.db").c_str());
  DeleteFileW((carpeta + L"\\servidor.db-wal").c_str());
  DeleteFileW((carpeta + L"\\servidor.db-shm").c_str());
  RemoveDirectoryW(carpeta.c_str());
}

TEST_CASE("Con cifrado el disco no tiene el contenido ni el nombre, y un pedazo cambiado no se baja") {
  Montaje montaje([](ventrik::servidor::Opciones& opciones) { opciones.cifrar_historial = true; });
  Cliente ana(*montaje.servidor, "Ana", montaje.codigo);
  ana.entrar();
  const std::uint32_t canal = canal_de_texto(ana);
  ana.ordenar(MirarCanal{canal});
  ConexionDeArchivosDePrueba conexion(*montaje.servidor, pedir_pase(ana));
  REQUIRE(conexion.abierta());
  std::string secreto;
  while (secreto.size() < 2 * kBytesPedazo) {
    secreto += "CONTENIDO-SECRETO-";
  }
  const std::vector<std::uint8_t> datos(secreto.begin(), secreto.end());
  const auto subida = subir(conexion, 1, canal, "nombre_secreto.txt", datos);
  REQUIRE(subida.terminada);
  REQUIRE(publicado(ana));
  const std::wstring archivos = montaje.carpeta + ventrik::servidor::kSubcarpetaArchivos;
  const auto en_disco = bytes_de_la_carpeta(archivos);
  CHECK_FALSE(contiene(en_disco, "CONTENIDO-SECRETO"));
  CHECK_FALSE(contiene(en_disco, "nombre_secreto"));
  const std::wstring ruta = archivos + L"\\" + ventrik::servidor::nombre_en_disco(subida.terminada->archivo);
  {
    unsigned long error = 0;
    auto archivo = ventrik::servidor::disco::Archivo::abrir_para_seguir(ruta, error);
    REQUIRE(archivo.valido());
    std::vector<std::uint8_t> cambiado(1);
    REQUIRE(archivo.leer_en(ventrik::servidor::kBytesCabeceraAlmacen + 100, cambiado, error));
    cambiado[0] ^= 0xFF;
    REQUIRE(archivo.escribir_en(ventrik::servidor::kBytesCabeceraAlmacen + 100, cambiado, error));
  }
  std::optional<Rechazada> rechazo;
  CHECK_FALSE(bajar(conexion, 2, subida.terminada->archivo, &rechazo));
  REQUIRE(rechazo);
  CHECK(rechazo->motivo == MotivoNegado::ya_no_esta);
}

TEST_CASE("Prender el cifrado cifra los archivos que ya estaban") {
  Montaje montaje;
  Cliente ana(*montaje.servidor, "Ana", montaje.codigo);
  ana.entrar();
  const std::uint32_t canal = canal_de_texto(ana);
  ana.ordenar(MirarCanal{canal});
  ConexionDeArchivosDePrueba conexion(*montaje.servidor, pedir_pase(ana));
  REQUIRE(conexion.abierta());
  std::string claro;
  while (claro.size() < 3 * kBytesPedazo) {
    claro += "TEXTO-VIEJO-";
  }
  const std::vector<std::uint8_t> datos(claro.begin(), claro.end());
  const auto subida = subir(conexion, 1, canal, "viejo.txt", datos);
  REQUIRE(subida.terminada);
  REQUIRE(publicado(ana));
  const std::wstring archivos = montaje.carpeta + ventrik::servidor::kSubcarpetaArchivos;
  CHECK(contiene(bytes_de_la_carpeta(archivos), "TEXTO-VIEJO"));
  ana.ordenar(PedirConfigSeguridad{});
  const auto actual = ana.esperar<ConfigSeguridad>();
  REQUIRE(actual);
  ventrik::Seguridad cifrada = actual->seguridad;
  cifrada.nivel = ventrik::Nivel::personalizado;
  cifrada.opciones[ventrik::Opcion::historial_cifrado] = 1;
  cifrada.nivel = ventrik::nivel_de(cifrada.opciones);
  ana.ordenar(CambiarConfigSeguridad{cifrada});
  CHECK(esperar_que([&] { return !contiene(bytes_de_la_carpeta(archivos), "TEXTO-VIEJO"); }, std::chrono::seconds(10)));
  const auto bajados = bajar(conexion, 2, subida.terminada->archivo);
  REQUIRE(bajados);
  CHECK(*bajados == datos);
}

TEST_CASE("No se baja de un canal de voz donde no estás ni un archivo que no existe") {
  Montaje montaje;
  Cliente ana(*montaje.servidor, "Ana", montaje.codigo);
  ana.entrar_con_voz();
  ConexionDeArchivosDePrueba conexion(*montaje.servidor, pedir_pase(ana));
  REQUIRE(conexion.abierta());
  const auto subida = subir(conexion, 1, kCanalGeneral, "voz.txt", contenido_de_prueba(100, 2));
  REQUIRE(subida.terminada);
  REQUIRE(publicado(ana));
  Cliente beto(*montaje.servidor, "Beto");
  beto.entrar();
  ConexionDeArchivosDePrueba de_beto(*montaje.servidor, pedir_pase(beto));
  REQUIRE(de_beto.abierta());
  std::optional<Rechazada> rechazo;
  CHECK_FALSE(bajar(de_beto, 1, subida.terminada->archivo, &rechazo));
  REQUIRE(rechazo);
  CHECK(rechazo->motivo == MotivoNegado::sin_permiso);
  IdArchivo inventado{};
  inventado[0] = 1;
  rechazo.reset();
  CHECK_FALSE(bajar(de_beto, 2, inventado, &rechazo));
  REQUIRE(rechazo);
  CHECK(rechazo->motivo == MotivoNegado::no_existe);
}

TEST_CASE("Un pase vencido, repetido o de otra IP no abre nada") {
  Montaje montaje([](ventrik::servidor::Opciones& opciones) { opciones.pase_vence = std::chrono::seconds(1); });
  Cliente ana(*montaje.servidor, "Ana", montaje.codigo);
  ana.entrar();
  const Pase32 pase = pedir_pase(ana);
  {
    ConexionDeArchivosDePrueba primera(*montaje.servidor, pase);
    CHECK(primera.abierta());
  }
  {
    ConexionDeArchivosDePrueba repetida(*montaje.servidor, pase);
    CHECK_FALSE(repetida.abierta());
  }
  const bool xp = ventrik::es_windows_xp();
  if (xp) {
    MESSAGE("En XP no se puede conectar desde 127.0.0.2 (WSA 10065): se saltea la parte de otra IP");
  } else {
    const ventrik::red::Direccion otra_ip{0x7F000002, 0};
    ConexionDeArchivosDePrueba de_otra(*montaje.servidor, pedir_pase(ana), &otra_ip);
    CHECK_FALSE(de_otra.abierta());
  }
  const Pase32 viejo = pedir_pase(ana);
  std::this_thread::sleep_for(std::chrono::milliseconds(1300));
  ConexionDeArchivosDePrueba vencida(*montaje.servidor, viejo);
  CHECK_FALSE(vencida.abierta());
  CHECK(esperar_que([&] { return montaje.servidor->cuantos(Evento::pase_invalido) >= (xp ? 2 : 3); }));
}

TEST_CASE("Una bajada no manda más pedazos que los que se pueden tener en vuelo, y confirmar de más corta") {
  Montaje montaje;
  Cliente ana(*montaje.servidor, "Ana", montaje.codigo);
  ana.entrar();
  const std::uint32_t canal = canal_de_texto(ana);
  ana.ordenar(MirarCanal{canal});
  ConexionDeArchivosDePrueba conexion(*montaje.servidor, pedir_pase(ana));
  REQUIRE(conexion.abierta());
  const auto datos = contenido_de_prueba(12 * kBytesPedazo, 8);
  const auto subida = subir(conexion, 1, canal, "grande.bin", datos);
  REQUIRE(subida.terminada);
  REQUIRE(publicado(ana));
  conexion.mandar(Bajar{2, subida.terminada->archivo, 0});
  REQUIRE(conexion.esperar<BajadaAceptada>());
  std::size_t pedazos = 0;
  while (conexion.esperar<Pedazo>(std::chrono::milliseconds(500))) {
    ++pedazos;
  }
  CHECK(pedazos == kMaximoPedazosEnVuelo);
  conexion.mandar(RecibidoHasta{2, datos.size()});
  CHECK(conexion.cerrada());
}

TEST_CASE("La configuración de archivos la cambia solo el dueño") {
  Montaje montaje;
  Cliente ana(*montaje.servidor, "Ana", montaje.codigo);
  ana.entrar();
  REQUIRE(ana.esperar<PoliticaDeArchivos>());
  Cliente beto(*montaje.servidor, "Beto");
  beto.entrar();
  beto.ordenar(PedirConfigDeArchivos{});
  CHECK(beto.esperar<Negado>([](const Negado& n) {
    return n.pedido == TipoMensaje::pedir_config_de_archivos && n.motivo == MotivoNegado::sin_permiso;
  }));
  ConfigDeArchivos nueva;
  nueva.tamano = 0;
  nueva.retencion = 1;
  nueva.si_no_se_puede = SiNoSePuedeAnalizar::publicar_sin_analizar;
  nueva.velocidad = 2;
  beto.ordenar(CambiarConfigDeArchivos{nueva});
  CHECK(beto.esperar<Negado>([](const Negado& n) { return n.pedido == TipoMensaje::cambiar_config_de_archivos; }));
  ana.ordenar(CambiarConfigDeArchivos{nueva});
  const auto config = ana.esperar<ConfigDeArchivosDelServidor>();
  REQUIRE(config);
  CHECK(config->config == nueva);
  const auto politica = ana.esperar<PoliticaDeArchivos>();
  REQUIRE(politica);
  CHECK(politica->tamano_maximo == kTamanosMaximos[0]);
  CHECK(politica->retencion == 1);
}

TEST_CASE("Con antivirus: lo limpio se publica analizado y lo que tiene virus se bloquea y avisa a los admins") {
  Montaje montaje([](ventrik::servidor::Opciones& opciones) {
    ventrik::Seguridad seguridad;
    seguridad.nivel = ventrik::Nivel::personalizado;
    seguridad.opciones[ventrik::Opcion::antivirus] = 1;
    opciones.seguridad = seguridad;
    opciones.archivos.antivirus = [](const ventrik::servidor::ContextoDelAntivirus&) { return std::make_unique<AntivirusDePrueba>(); };
  });
  Cliente ana(*montaje.servidor, "Ana", montaje.codigo);
  ana.entrar();
  CHECK(ana.esperar<PoliticaDeArchivos>([](const PoliticaDeArchivos& p) { return p.antivirus; }));
  const std::uint32_t canal = canal_de_texto(ana);
  ana.ordenar(MirarCanal{canal});
  Cliente beto(*montaje.servidor, "Beto");
  beto.entrar();
  ConexionDeArchivosDePrueba conexion(*montaje.servidor, pedir_pase(beto));
  REQUIRE(conexion.abierta());
  const std::string limpio = "un texto comun";
  const auto primera = subir(conexion, 1, canal, "limpio.txt", std::vector<std::uint8_t>(limpio.begin(), limpio.end()));
  REQUIRE(primera.terminada);
  const auto mensaje = publicado(ana);
  REQUIRE(mensaje);
  CHECK(mensaje->adjunto->marca == static_cast<std::uint8_t>(EstadoArchivo::analizado));
  const std::string virus = "esto tiene un VIRUS adentro";
  const auto segunda = subir(conexion, 2, canal, "virus.txt", std::vector<std::uint8_t>(virus.begin(), virus.end()));
  REQUIRE(segunda.terminada);
  CHECK(beto.esperar<EstadoDeArchivo>([&](const EstadoDeArchivo& e) {
    return e.archivo == segunda.terminada->archivo && e.estado == static_cast<std::uint8_t>(EstadoArchivo::bloqueado);
  }));
  const auto aviso = ana.esperar<AvisoDeSeguridad>(
      [](const AvisoDeSeguridad& a) { return a.tipo == Seguridad::archivo_bloqueado; });
  REQUIRE(aviso);
  CHECK(aviso->quien == "Beto");
  CHECK(aviso->detalle == "Prueba.Virus-1");
  CHECK(ana.no_llega<MensajeChat>());
  std::optional<Rechazada> rechazo;
  CHECK_FALSE(bajar(conexion, 3, segunda.terminada->archivo, &rechazo));
  CHECK(esperar_que([&] {
    return ventrik::servidor::disco::nombres_en(montaje.carpeta + ventrik::servidor::kSubcarpetaArchivos).size() == 2;
  }));
}

TEST_CASE("Si no se pudo analizar vale lo que eligió el dueño") {
  Montaje montaje([](ventrik::servidor::Opciones& opciones) {
    ventrik::Seguridad seguridad;
    seguridad.nivel = ventrik::Nivel::personalizado;
    seguridad.opciones[ventrik::Opcion::antivirus] = 1;
    opciones.seguridad = seguridad;
    opciones.archivos.antivirus = [](const ventrik::servidor::ContextoDelAntivirus&) { return std::make_unique<AntivirusDePrueba>(); };
  });
  Cliente ana(*montaje.servidor, "Ana", montaje.codigo);
  ana.entrar();
  const std::uint32_t canal = canal_de_texto(ana);
  ana.ordenar(MirarCanal{canal});
  ConexionDeArchivosDePrueba conexion(*montaje.servidor, pedir_pase(ana));
  REQUIRE(conexion.abierta());
  const std::string roto = "esto sale ROTO";
  const auto primera = subir(conexion, 1, canal, "roto.txt", std::vector<std::uint8_t>(roto.begin(), roto.end()));
  REQUIRE(primera.terminada);
  CHECK(ana.esperar<EstadoDeArchivo>([](const EstadoDeArchivo& e) {
    return e.estado == static_cast<std::uint8_t>(EstadoArchivo::no_se_pudo_analizar);
  }));
  CHECK(ana.no_llega<MensajeChat>());
  ConfigDeArchivos publicar;
  publicar.si_no_se_puede = SiNoSePuedeAnalizar::publicar_sin_analizar;
  ana.ordenar(CambiarConfigDeArchivos{publicar});
  REQUIRE(ana.esperar<ConfigDeArchivosDelServidor>([](const ConfigDeArchivosDelServidor& c) {
    return c.config.si_no_se_puede == SiNoSePuedeAnalizar::publicar_sin_analizar;
  }));
  const auto segunda = subir(conexion, 2, canal, "roto2.txt", std::vector<std::uint8_t>(roto.begin(), roto.end()));
  REQUIRE(segunda.terminada);
  const auto mensaje = publicado(ana);
  REQUIRE(mensaje);
  CHECK(mensaje->adjunto->marca == static_cast<std::uint8_t>(EstadoArchivo::sin_analizar));
}

TEST_CASE("Los archivos de los mensajes vencidos se marcan para borrar, y con No guardar a las 24 horas") {
  auto base = ventrik::servidor::Base::abrir(L"", "General");
  REQUIRE(base);
  const auto canal = base->crear_canal("charla", TipoCanal::texto);
  REQUIRE(canal);
  const auto fila = [&](std::uint8_t semilla, std::uint64_t hora) {
    ventrik::servidor::ArchivoGuardado archivo;
    archivo.id[0] = semilla;
    archivo.canal = *canal;
    archivo.tamano = 10;
    archivo.estado = EstadoArchivo::analizando;
    archivo.datos = ventrik::servidor::armar_datos({"a.txt", TipoArchivo::texto, {}});
    REQUIRE(base->guardar_archivo(archivo));
    REQUIRE(base->publicar_archivo(archivo.id, EstadoArchivo::sin_analizar, semilla, "Ana", hora));
    return archivo.id;
  };
  const std::uint64_t ahora = 100ull * ventrik::servidor::kMsPorDia;
  const auto viejo = fila(1, ahora - 2 * ventrik::servidor::kMsPorDia);
  const auto nuevo = fila(2, ahora - 1000);
  REQUIRE(base->guardar_mensaje(*canal, 3, "Ana", ahora - 1000, "hola"));
  REQUIRE(base->cambiar_retencion(ventrik::servidor::Retencion::no_guardar));
  base->borrar_viejos(ahora);
  CHECK(base->archivo(viejo)->estado == EstadoArchivo::por_borrar);
  CHECK(base->archivo(nuevo)->estado == EstadoArchivo::sin_analizar);
  const auto historial = base->historial({*canal, 0, Sentido::viejos, 10}, kMaximoCuerpo);
  REQUIRE(historial.mensajes.size() == 1);
  CHECK(historial.mensajes[0].adjunto);
}


TEST_CASE("Con ClamAV de mentira en el servidor: lo limpio se publica analizado y lo que tiene virus se bloquea y avisa") {
  if (!falso::hay_memoria_para_analizar()) {
    MESSAGE("Con menos de 1,5 GB de memoria libre el antivirus no analiza: se saltea");
    return;
  }
  falso::Falso clamav(falso::segundos_de_ahora());
  REQUIRE(clamav.listo);
  Montaje montaje([&clamav](ventrik::servidor::Opciones& opciones) {
    opciones.seguridad = con_antivirus();
    ventrik::servidor::usar_clamav(opciones.archivos, clamav.opciones(), false);
  });
  Cliente ana(*montaje.servidor, "Ana", montaje.codigo);
  ana.entrar();
  CHECK(ana.esperar<PoliticaDeArchivos>([](const PoliticaDeArchivos& p) { return p.antivirus && p.comparte_base; }));
  ana.ordenar(PedirConfigDeArchivos{});
  const auto config = ana.esperar<ConfigDeArchivosDelServidor>(
      [](const ConfigDeArchivosDelServidor& c) { return c.antivirus == EstadoAntivirus::listo && c.fecha_base_ms > 0; });
  REQUIRE(config);
  CHECK(config->version_antivirus == std::string(ventrik::antivirus::version_de_clamav()));
  const std::uint32_t canal = canal_de_texto(ana);
  ana.ordenar(MirarCanal{canal});
  Cliente beto(*montaje.servidor, "Beto");
  beto.entrar();
  ConexionDeArchivosDePrueba conexion(*montaje.servidor, pedir_pase(beto));
  REQUIRE(conexion.abierta());
  modo_del_clamscan(montaje, "limpio");
  const auto primera = subir(conexion, 1, canal, "limpio.txt", bytes_de("un texto comun"));
  REQUIRE(primera.terminada);
  const auto mensaje = publicado(ana);
  REQUIRE(mensaje);
  CHECK(mensaje->adjunto->marca == static_cast<std::uint8_t>(EstadoArchivo::analizado));
  modo_del_clamscan(montaje, "virus");
  const auto segunda = subir(conexion, 2, canal, "virus.txt", bytes_de("esto trae algo malo"));
  REQUIRE(segunda.terminada);
  CHECK(beto.esperar<EstadoDeArchivo>([&](const EstadoDeArchivo& e) {
    return e.archivo == segunda.terminada->archivo && e.estado == static_cast<std::uint8_t>(EstadoArchivo::bloqueado);
  }));
  const auto aviso = ana.esperar<AvisoDeSeguridad>(
      [](const AvisoDeSeguridad& a) { return a.tipo == Seguridad::archivo_bloqueado; });
  REQUIRE(aviso);
  CHECK(aviso->quien == "Beto");
  CHECK(aviso->detalle == "Win.Test.Falso-1");
  CHECK(ana.no_llega<MensajeChat>());
}

TEST_CASE("Con ClamAV de mentira, si el analisis falla vale lo que eligio el dueno") {
  falso::Falso clamav(falso::segundos_de_ahora());
  REQUIRE(clamav.listo);
  Montaje montaje([&clamav](ventrik::servidor::Opciones& opciones) {
    opciones.seguridad = con_antivirus();
    ventrik::servidor::usar_clamav(opciones.archivos, clamav.opciones(), false);
  });
  Cliente ana(*montaje.servidor, "Ana", montaje.codigo);
  ana.entrar();
  REQUIRE(ana.esperar<PoliticaDeArchivos>([](const PoliticaDeArchivos& p) { return p.antivirus; }));
  const std::uint32_t canal = canal_de_texto(ana);
  ana.ordenar(MirarCanal{canal});
  ConexionDeArchivosDePrueba conexion(*montaje.servidor, pedir_pase(ana));
  REQUIRE(conexion.abierta());
  modo_del_clamscan(montaje, "error");
  const auto primera = subir(conexion, 1, canal, "roto.txt", bytes_de("no se puede analizar"));
  REQUIRE(primera.terminada);
  CHECK(ana.esperar<EstadoDeArchivo>([&](const EstadoDeArchivo& e) {
    return e.archivo == primera.terminada->archivo &&
           e.estado == static_cast<std::uint8_t>(EstadoArchivo::no_se_pudo_analizar);
  }));
  CHECK(ana.no_llega<MensajeChat>());
  ConfigDeArchivos publicar;
  publicar.si_no_se_puede = SiNoSePuedeAnalizar::publicar_sin_analizar;
  ana.ordenar(CambiarConfigDeArchivos{publicar});
  REQUIRE(ana.esperar<ConfigDeArchivosDelServidor>([](const ConfigDeArchivosDelServidor& c) {
    return c.config.si_no_se_puede == SiNoSePuedeAnalizar::publicar_sin_analizar;
  }));
  const auto segunda = subir(conexion, 2, canal, "roto2.txt", bytes_de("tampoco se puede"));
  REQUIRE(segunda.terminada);
  const auto mensaje = publicado(ana);
  REQUIRE(mensaje);
  REQUIRE(mensaje->adjunto);
  CHECK(mensaje->adjunto->marca == static_cast<std::uint8_t>(EstadoArchivo::sin_analizar));
}

TEST_CASE("Si el archivo desaparece mientras ClamAV lo analiza, lo bloqueo el antivirus de Windows") {
  falso::Falso clamav(falso::segundos_de_ahora());
  REQUIRE(clamav.listo);
  Montaje montaje([&clamav](ventrik::servidor::Opciones& opciones) {
    opciones.seguridad = con_antivirus();
    ventrik::servidor::usar_clamav(opciones.archivos, clamav.opciones(), false);
    auto fabrica = opciones.archivos.antivirus;
    opciones.archivos.antivirus =
        [fabrica](const ventrik::servidor::ContextoDelAntivirus& contexto) -> std::unique_ptr<ventrik::antivirus::Antivirus> {
      auto adentro = fabrica(contexto);
      if (!adentro) {
        return nullptr;
      }
      return std::make_unique<WindowsSeLoCome>(std::move(adentro));
    };
  });
  Cliente ana(*montaje.servidor, "Ana", montaje.codigo);
  ana.entrar();
  REQUIRE(ana.esperar<PoliticaDeArchivos>([](const PoliticaDeArchivos& p) { return p.antivirus; }));
  const std::uint32_t canal = canal_de_texto(ana);
  ana.ordenar(MirarCanal{canal});
  Cliente beto(*montaje.servidor, "Beto");
  beto.entrar();
  ConexionDeArchivosDePrueba conexion(*montaje.servidor, pedir_pase(beto));
  REQUIRE(conexion.abierta());
  modo_del_clamscan(montaje, "desaparece");
  const auto subida = subir(conexion, 1, canal, "comido.txt", bytes_de("Windows se lo lleva"));
  REQUIRE(subida.terminada);
  CHECK(beto.esperar<EstadoDeArchivo>([&](const EstadoDeArchivo& e) {
    return e.archivo == subida.terminada->archivo &&
           e.estado == static_cast<std::uint8_t>(EstadoArchivo::bloqueado_por_windows);
  }));
  const auto aviso = ana.esperar<AvisoDeSeguridad>(
      [](const AvisoDeSeguridad& a) { return a.tipo == Seguridad::archivo_bloqueado; });
  REQUIRE(aviso);
  CHECK(aviso->quien == "Beto");
  CHECK(aviso->detalle == "Windows");
  CHECK(ana.no_llega<MensajeChat>());
}

TEST_CASE("En Basico el servidor con ClamAV no analiza y todo sale Sin analizar") {
  falso::Falso clamav(falso::segundos_de_ahora());
  REQUIRE(clamav.listo);
  Montaje montaje([&clamav](ventrik::servidor::Opciones& opciones) {
    ventrik::servidor::usar_clamav(opciones.archivos, clamav.opciones(), false);
  });
  Cliente ana(*montaje.servidor, "Ana", montaje.codigo);
  ana.entrar();
  const auto politica = ana.esperar<PoliticaDeArchivos>();
  REQUIRE(politica);
  CHECK_FALSE(politica->antivirus);
  CHECK_FALSE(politica->comparte_base);
  const std::uint32_t canal = canal_de_texto(ana);
  ana.ordenar(MirarCanal{canal});
  ConexionDeArchivosDePrueba conexion(*montaje.servidor, pedir_pase(ana));
  REQUIRE(conexion.abierta());
  modo_del_clamscan(montaje, "virus");
  const auto subida = subir(conexion, 1, canal, "sin_revisar.txt", bytes_de("nadie lo revisa"));
  REQUIRE(subida.terminada);
  const auto mensaje = publicado(ana);
  REQUIRE(mensaje);
  REQUIRE(mensaje->adjunto);
  CHECK(mensaje->adjunto->marca == static_cast<std::uint8_t>(EstadoArchivo::sin_analizar));
  CHECK(ana.no_llega<AvisoDeSeguridad>());
}

TEST_CASE("En Maximo el servidor rechaza los comprimidos con contrasena") {
  Montaje montaje([](ventrik::servidor::Opciones& opciones) {
    opciones.seguridad = ventrik::Seguridad{ventrik::Nivel::maximo, ventrik::opciones_de(ventrik::Nivel::maximo)};
  });
  Cliente ana(*montaje.servidor, "Ana", montaje.codigo);
  ana.entrar();
  activar_segundo_paso(ana);
  const auto politica = ana.esperar<PoliticaDeArchivos>();
  REQUIRE(politica);
  CHECK(politica->rechaza_comprimidos);
  CHECK_FALSE(politica->comparte_base);
  const std::uint32_t canal = canal_de_texto(ana);
  ConexionDeArchivosDePrueba conexion(*montaje.servidor, pedir_pase(ana));
  REQUIRE(conexion.abierta());
  const std::vector<std::uint8_t> zip{0x50, 0x4B, 0x03, 0x04, 0x14, 0x00, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00,
                                      0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x0C, 0x00, 0x00, 0x00, 0x0C, 0x00,
                                      0x00, 0x00, 0x05, 0x00, 0x00, 0x00, 0x61, 0x2E, 0x74, 0x78, 0x74, 0x5A,
                                      0x5A, 0x5A, 0x5A, 0x5A, 0x5A, 0x5A, 0x5A, 0x5A, 0x5A, 0x5A, 0x5A};
  Subir pedido;
  pedido.transferencia = 1;
  pedido.canal = canal;
  pedido.nombre = "secreto.zip";
  pedido.tamano = static_cast<std::uint64_t>(zip.size());
  pedido.huella = huella_de(zip);
  pedido.con_contrasena = true;
  conexion.mandar(pedido);
  const auto rechazo = conexion.esperar<Rechazada>();
  REQUIRE(rechazo);
  CHECK(rechazo->motivo == MotivoNegado::comprimidos_rechazados);
  const auto escondido = subir(conexion, 2, canal, "escondido.zip", zip);
  REQUIRE(escondido.rechazada);
  CHECK(escondido.rechazada->motivo == MotivoNegado::comprimidos_rechazados);
  const auto texto = subir(conexion, 3, canal, "nota.txt", bytes_de("texto comun"));
  CHECK(texto.terminada);
}

TEST_CASE("El servidor da la base de virus a quien la pide y no traba la actualizacion") {
  if (!falso::hay_base_oficial()) {
    MESSAGE("Sin la base oficial: se saltea");
    return;
  }
  const auto oficial = falso::leer_bytes(falso::base_oficial() + L"\\bytecode.cvd");
  REQUIRE(oficial.size() > ventrik::antivirus::kBytesCabeceraCvd);
  const auto cabecera_oficial = ventrik::antivirus::leer_cabecera_cvd(
      gsl::span<const std::uint8_t>(oficial).first(ventrik::antivirus::kBytesCabeceraCvd));
  REQUIRE(cabecera_oficial);
  falso::Falso clamav(falso::segundos_de_ahora());
  REQUIRE(clamav.listo);
  Montaje montaje([&clamav](ventrik::servidor::Opciones& opciones) {
    opciones.seguridad = con_antivirus();
    ventrik::servidor::usar_clamav(opciones.archivos, clamav.opciones(), false);
  });
  Cliente ana(*montaje.servidor, "Ana", montaje.codigo);
  ana.entrar();
  REQUIRE(ana.esperar<PoliticaDeArchivos>([](const PoliticaDeArchivos& p) { return p.comparte_base; }));
  ConexionDeArchivosDePrueba conexion(*montaje.servidor, pedir_pase(ana));
  REQUIRE(conexion.abierta());
  conexion.mandar(PedirBaseDeVirus{1, BaseDeVirus::bytecode, 0});
  const auto aceptada = conexion.esperar<BajadaAceptada>();
  REQUIRE(aceptada);
  CHECK(aceptada->tamano == 2560);
  const auto pedazo = conexion.esperar<Pedazo>();
  REQUIRE(pedazo);
  REQUIRE(pedazo->datos.size() == aceptada->tamano);
  CHECK(huella_de(pedazo->datos) == aceptada->huella);
  CHECK(ventrik::antivirus::instalar_base(clamav.base.ruta, BaseDeVirus::bytecode, oficial,
                                          std::max(falso::segundos_de_ahora(), cabecera_oficial->fecha_s) * 1000));
  conexion.mandar(RecibidoHasta{1, aceptada->tamano});
  const auto cabecera = ventrik::antivirus::leer_cabecera_cvd(
      gsl::span<const std::uint8_t>(pedazo->datos.data(), ventrik::antivirus::kBytesCabeceraCvd));
  REQUIRE(cabecera);
  CHECK(cabecera->version == 100);
  conexion.mandar(PedirBaseDeVirus{2, BaseDeVirus::bytecode, 100});
  const auto segunda = conexion.esperar<BajadaAceptada>();
  REQUIRE(segunda);
  CHECK(segunda->tamano == oficial.size());
  const auto pedazo_nuevo = conexion.esperar<Pedazo>();
  REQUIRE(pedazo_nuevo);
  REQUIRE(pedazo_nuevo->datos.size() >= ventrik::antivirus::kBytesCabeceraCvd);
  const auto cabecera_nueva = ventrik::antivirus::leer_cabecera_cvd(
      gsl::span<const std::uint8_t>(pedazo_nuevo->datos.data(), ventrik::antivirus::kBytesCabeceraCvd));
  REQUIRE(cabecera_nueva);
  CHECK(cabecera_nueva->version == cabecera_oficial->version);
  conexion.mandar(Cancelar{2});
  conexion.mandar(PedirBaseDeVirus{3, BaseDeVirus::bytecode, cabecera_oficial->version});
  std::optional<Rechazada> nada;
  for (int marcos = 0; marcos < 16 && !nada; ++marcos) {
    nada = conexion.esperar<Rechazada>();
  }
  REQUIRE(nada);
  CHECK(nada->motivo == MotivoNegado::ya_no_esta);
}

TEST_CASE("Sin base, el servidor corre freshclam, queda listo y cuenta si ClamAV quedo viejo") {
  if (!falso::hay_base_oficial()) {
    MESSAGE("Sin la base oficial: se saltea");
    return;
  }
  falso::CarpetaTemporal origen(L"servidor_origen");
  REQUIRE(falso::leible_para_contenedores(origen.ruta));
  std::string oficial;
  for (const wchar_t c : origen.ruta) {
    oficial.push_back(static_cast<char>(c));
  }
  for (const wchar_t* nombre : {L"main.cvd", L"daily.cvd", L"bytecode.cvd"}) {
    REQUIRE(falso::copiar(falso::base_oficial() + L"\\" + nombre, origen.ruta + L"\\" + nombre));
  }
  falso::Falso clamav(0);
  REQUIRE(clamav.listo);
  const auto cabecera = ventrik::antivirus::leer_cabecera_de_archivo(origen.ruta + L"\\daily.cvd");
  REQUIRE(cabecera);
  const std::uint64_t hoy_ms = (cabecera->fecha_s + 86400ull) * 1000ull;
  Montaje montaje([&clamav, &oficial, hoy_ms](ventrik::servidor::Opciones& opciones) {
    opciones.seguridad = con_antivirus();
    const std::wstring datos = opciones.archivos.carpeta + ventrik::servidor::kSubcarpetaAnalisis + L"\\fresh\\datos";
    ventrik::crear_carpetas(datos);
    falso::escribir_texto(datos + L"\\ventrik_falso.txt", "fresh_vieja\n" + oficial);
    auto con_reloj = clamav.opciones();
    con_reloj.ahora_ms = [hoy_ms] { return hoy_ms; };
    ventrik::servidor::usar_clamav(opciones.archivos, con_reloj, true);
    opciones.archivos.antivirus = [propias = clamav.opciones(), hoy_ms](const ventrik::servidor::ContextoDelAntivirus& contexto) {
      auto copia = propias;
      copia.carpeta_trabajo = contexto.carpeta_de_analisis;
      auto entorno = ventrik::antivirus::entorno_de_la_pc(contexto.alguien_en_la_voz);
      entorno.ahora_ms = [hoy_ms] { return hoy_ms; };
      return ventrik::antivirus::clamav(std::move(copia), std::move(entorno));
    };
  });
  Cliente ana(*montaje.servidor, "Ana", montaje.codigo);
  ana.entrar();
  CHECK(ana.esperar<PoliticaDeArchivos>([](const PoliticaDeArchivos& p) { return p.antivirus; },
                                        std::chrono::seconds(30)));
  CHECK(falso::existe(clamav.base.ruta + L"\\main.cvd"));
  CHECK(falso::existe(clamav.base.ruta + L"\\daily.cvd"));
  CHECK(falso::existe(clamav.base.ruta + L"\\bytecode.cvd"));
  ana.ordenar(PedirConfigDeArchivos{});
  const auto config = ana.esperar<ConfigDeArchivosDelServidor>([](const ConfigDeArchivosDelServidor& c) {
    return c.antivirus == EstadoAntivirus::listo && c.freshclam_avisa_vieja;
  });
  REQUIRE(config);
  CHECK(config->fecha_base_ms > 0);
  REQUIRE(esperar_que([&] { return montaje.servidor->cuantos(Evento::base_actualizada) > 0; }));
  const std::string detalle = montaje.servidor->detalle(Evento::base_actualizada);
  CAPTURE(detalle);
  CHECK(detalle.find("main.cvd ") != std::string::npos);
  CHECK(detalle.find(", daily.cvd ") != std::string::npos);
  CHECK(detalle.find(", bytecode.cvd ") != std::string::npos);
  CHECK(montaje.servidor->cuantos(Evento::base_no_actualizada) == 0);
}

TEST_CASE("Si freshclam no baja la base, el servidor lo anota con lo primero que dijo freshclam") {
  falso::Falso clamav(0);
  REQUIRE(clamav.listo);
  Montaje montaje([&clamav](ventrik::servidor::Opciones& opciones) {
    opciones.seguridad = con_antivirus();
    const std::wstring datos = opciones.archivos.carpeta + ventrik::servidor::kSubcarpetaAnalisis + L"\\fresh\\datos";
    ventrik::crear_carpetas(datos);
    falso::escribir_texto(datos + L"\\ventrik_falso.txt", "fresh_falla");
    ventrik::servidor::usar_clamav(opciones.archivos, clamav.opciones(), true);
  });
  REQUIRE(esperar_que([&] { return montaje.servidor->cuantos(Evento::base_no_actualizada) > 0; },
                      std::chrono::seconds(30)));
  CHECK(montaje.servidor->detalle(Evento::base_no_actualizada) == "no se pudo bajar la base");
  CHECK(montaje.servidor->cuantos(Evento::base_actualizada) == 0);
}

TEST_CASE("Con ClamAV real, un archivo con la firma de prueba subido al servidor queda bloqueado" *
          doctest::timeout(300)) {
  if (!falso::hay_clamav_real()) {
    MESSAGE("Sin ClamAV real ni base oficial: se saltea");
    return;
  }
  falso::CarpetaTemporal base(L"servidor_real");
  for (const wchar_t* nombre : {L"main.cvd", L"daily.cvd", L"bytecode.cvd"}) {
    const std::wstring origen = falso::base_oficial() + L"\\" + nombre;
    const std::wstring destino = base.ruta + L"\\" + nombre;
    if (CreateHardLinkW(destino.c_str(), origen.c_str(), nullptr) == 0) {
      CopyFileW(origen.c_str(), destino.c_str(), FALSE);
    }
  }
  falso::escribir_texto(base.ruta + L"\\prueba.ndb",
                        "Ventrik.Prueba.Firma-1:0:*:76656e7472696b2d6669726d612d64652d707275656261\n");
  ventrik::antivirus::Opciones real;
  real.clamav = ventrik::antivirus::Programas{falso::carpeta_clamav_real(), ventrik::antivirus::huellas_de_clamav()};
  real.carpeta_base = base.ruta;
  real.solo_base_oficial = false;
  real.minimo_firmas = 0;
  real.techo_de_memoria = 3ull * 1024 * 1024 * 1024;
  real.espera_por_memoria = std::chrono::minutes(0);
  real.espera_por_voz = std::chrono::minutes(0);
  Montaje montaje([&real](ventrik::servidor::Opciones& opciones) {
    opciones.seguridad = con_antivirus();
    ventrik::servidor::usar_clamav(opciones.archivos, real, false);
  });
  Cliente ana(*montaje.servidor, "Ana", montaje.codigo);
  ana.entrar();
  REQUIRE(ana.esperar<PoliticaDeArchivos>([](const PoliticaDeArchivos& p) { return p.antivirus; },
                                          std::chrono::seconds(60)));
  const std::uint32_t canal = canal_de_texto(ana);
  ana.ordenar(MirarCanal{canal});
  Cliente beto(*montaje.servidor, "Beto");
  beto.entrar();
  ConexionDeArchivosDePrueba conexion(*montaje.servidor, pedir_pase(beto));
  REQUIRE(conexion.abierta());
  const auto subida = subir(conexion, 1, canal, "firma.txt", bytes_de("esto trae ventrik-firma-de-prueba adentro"));
  REQUIRE(subida.terminada);
  CHECK(beto.esperar<EstadoDeArchivo>(
      [&](const EstadoDeArchivo& e) {
        return e.archivo == subida.terminada->archivo && e.estado == static_cast<std::uint8_t>(EstadoArchivo::bloqueado);
      },
      std::chrono::seconds(200)));
  const auto aviso = ana.esperar<AvisoDeSeguridad>(
      [](const AvisoDeSeguridad& a) { return a.tipo == Seguridad::archivo_bloqueado; }, std::chrono::seconds(10));
  REQUIRE(aviso);
  CHECK(aviso->detalle.find("Ventrik.Prueba.Firma") != std::string::npos);
}

TEST_CASE("La base se actualiza una vez por dia, de preferencia sin nadie en la voz, y a las 48 horas igual") {
  constexpr std::uint64_t hora = 60ull * 60 * 1000;
  constexpr std::uint64_t ahora = 100ull * 24 * hora;
  using ventrik::servidor::toca_actualizar_la_base;
  CHECK(toca_actualizar_la_base(ahora, 0, 0, true));
  CHECK_FALSE(toca_actualizar_la_base(ahora, ahora - 23 * hora, 0, false));
  CHECK(toca_actualizar_la_base(ahora, ahora - 25 * hora, 0, false));
  CHECK_FALSE(toca_actualizar_la_base(ahora, ahora - 25 * hora, 0, true));
  CHECK(toca_actualizar_la_base(ahora, ahora - 49 * hora, 0, true));
  CHECK_FALSE(toca_actualizar_la_base(ahora, ahora - 49 * hora, ahora + 1, false));
  CHECK(toca_actualizar_la_base(ahora, ahora - 49 * hora, ahora, false));
  CHECK_FALSE(toca_actualizar_la_base(ahora, ahora + hora, 0, false));
}

TEST_CASE("Con antivirus: tres virus seguidos frenan las subidas de esa identidad y el servidor sigue vivo") {
  Montaje montaje([](ventrik::servidor::Opciones& opciones) {
    opciones.seguridad = con_antivirus();
    opciones.archivos.antivirus = [](const ventrik::servidor::ContextoDelAntivirus&) {
      return std::make_unique<AntivirusDePrueba>();
    };
  });
  Cliente ana(*montaje.servidor, "Ana", montaje.codigo);
  ana.entrar();
  CHECK(ana.esperar<PoliticaDeArchivos>([](const PoliticaDeArchivos& p) { return p.antivirus; }));
  const std::uint32_t canal = canal_de_texto(ana);
  ana.ordenar(MirarCanal{canal});
  Cliente beto(*montaje.servidor, "Beto");
  beto.entrar();
  ConexionDeArchivosDePrueba conexion(*montaje.servidor, pedir_pase(beto));
  REQUIRE(conexion.abierta());
  for (int i = 0; i < 3; ++i) {
    const std::string nombre = "virus" + std::to_string(i) + ".txt";
    const auto subida = subir(conexion, static_cast<std::uint32_t>(1 + i), canal, nombre, bytes_de("contiene un VIRUS malo"));
    REQUIRE(subida.terminada);
    CHECK(beto.esperar<EstadoDeArchivo>([&](const EstadoDeArchivo& e) {
      return e.archivo == subida.terminada->archivo && e.estado == static_cast<std::uint8_t>(EstadoArchivo::bloqueado);
    }));
  }
  const auto cuarta = subir(conexion, 4, canal, "otro.txt", bytes_de("texto comun"));
  REQUIRE(cuarta.rechazada);
  CHECK(cuarta.rechazada->motivo == MotivoNegado::subidas_bloqueadas);
  CHECK(ana.esperar<AvisoDeSeguridad>([](const AvisoDeSeguridad& a) { return a.tipo == Seguridad::archivo_bloqueado; }));
}

TEST_CASE("Con antivirus: la cuarentena llena rechaza más subidas y el servidor sigue vivo") {
  struct Compartido : ventrik::antivirus::Antivirus {
    explicit Compartido(AntivirusLento& real) : real_(real) {}
    ventrik::antivirus::Problema analizar(const std::vector<ventrik::antivirus::ArchivoAAnalizar>& t,
                                          std::vector<ventrik::antivirus::Resultado>& r) override {
      return real_.analizar(t, r);
    }
    EstadoAntivirus estado() override { return real_.estado(); }
    std::uint64_t fecha_de_la_base_ms() override { return real_.fecha_de_la_base_ms(); }
    AntivirusLento& real_;
  };
  AntivirusLento lento;
  Montaje montaje([&lento](ventrik::servidor::Opciones& opciones) {
    opciones.seguridad = con_antivirus();
    opciones.archivos.cuarentena_archivos = 2;
    opciones.archivos.antivirus = [&lento](const ventrik::servidor::ContextoDelAntivirus&) {
      return std::unique_ptr<ventrik::antivirus::Antivirus>(new Compartido(lento));
    };
  });
  Cliente ana(*montaje.servidor, "Ana", montaje.codigo);
  ana.entrar();
  CHECK(ana.esperar<PoliticaDeArchivos>([](const PoliticaDeArchivos& p) { return p.antivirus; }));
  const std::uint32_t canal = canal_de_texto(ana);
  ana.ordenar(MirarCanal{canal});
  Cliente beto(*montaje.servidor, "Beto");
  beto.entrar();
  ConexionDeArchivosDePrueba conexion(*montaje.servidor, pedir_pase(beto));
  REQUIRE(conexion.abierta());
  REQUIRE(subir(conexion, 1, canal, "uno.txt", bytes_de("archivo uno")).terminada);
  REQUIRE(subir(conexion, 2, canal, "dos.txt", bytes_de("archivo dos")).terminada);
  REQUIRE(esperar_que([&] { return lento.empezados() >= 1; }, std::chrono::seconds(10)));
  const auto tercera = subir(conexion, 3, canal, "tres.txt", bytes_de("archivo tres"));
  REQUIRE(tercera.rechazada);
  CHECK(tercera.rechazada->motivo == MotivoNegado::cuarentena_llena);
  lento.soltar();
  CHECK(esperar_que(
      [&] {
        return ana.esperar<MensajeChat>([](const MensajeChat& m) { return m.adjunto.has_value(); },
                                        std::chrono::milliseconds(200))
            .has_value();
      },
      std::chrono::seconds(10)));
}

TEST_CASE("Despues de ClamAV, la copia que falta cuenta como del antivirus de Windows solo si su carpeta existe") {
  using ventrik::antivirus::Conclusion;
  using ventrik::antivirus::Resultado;
  using ventrik::servidor::revisar_copia;
  const std::wstring carpeta = carpeta_temporal_nueva();
  REQUIRE(ventrik::crear_carpetas(carpeta));
  const std::wstring copia = carpeta + L"\\copia.vkc";
  falso::escribir_texto(copia, "contenido de prueba");
  const Resultado limpio{Conclusion::limpio, std::string()};
  const Resultado no_se_pudo{Conclusion::no_se_pudo, std::string()};
  CHECK(revisar_copia(limpio, copia).conclusion == Conclusion::limpio);
  const Resultado virus = revisar_copia(Resultado{Conclusion::virus, "Prueba.Virus-1"}, carpeta + L"\\no_esta.vkc");
  CHECK(virus.conclusion == Conclusion::virus);
  CHECK(virus.firma == "Prueba.Virus-1");
  const HANDLE trabada = CreateFileW(copia.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
  REQUIRE(trabada != INVALID_HANDLE_VALUE);
  CHECK(revisar_copia(limpio, copia).conclusion == Conclusion::no_se_pudo);
  CloseHandle(trabada);
  REQUIRE(DeleteFileW(copia.c_str()) != 0);
  CHECK(revisar_copia(limpio, copia).conclusion == Conclusion::bloqueado_por_windows);
  CHECK(revisar_copia(no_se_pudo, copia).conclusion == Conclusion::bloqueado_por_windows);
  REQUIRE(RemoveDirectoryW(carpeta.c_str()) != 0);
  CHECK(revisar_copia(limpio, copia).conclusion == Conclusion::no_se_pudo);
  using ventrik::servidor::disco::lo_comio_windows;
  CHECK(lo_comio_windows(copia, 225ul));
  CHECK(lo_comio_windows(copia, 226ul));
  CHECK_FALSE(lo_comio_windows(copia, static_cast<unsigned long>(ERROR_ACCESS_DENIED)));
  CHECK_FALSE(lo_comio_windows(copia, static_cast<unsigned long>(ERROR_PATH_NOT_FOUND)));
  CHECK_FALSE(lo_comio_windows(copia, static_cast<unsigned long>(ERROR_FILE_NOT_FOUND)));
  CHECK_FALSE(lo_comio_windows(L"sin_barra.vkc", static_cast<unsigned long>(ERROR_FILE_NOT_FOUND)));
}

TEST_CASE("Lo que el antivirus de Windows se lleva despues de ClamAV queda bloqueado por Windows, y esos bloqueos tienen su propio techo") {
  Montaje montaje([](ventrik::servidor::Opciones& opciones) {
    opciones.seguridad = con_antivirus();
    opciones.archivos.antivirus =
        [](const ventrik::servidor::ContextoDelAntivirus&) -> std::unique_ptr<ventrik::antivirus::Antivirus> {
      return std::make_unique<AntivirusDePrueba>();
    };
    opciones.archivos.espera_para_revisar = std::chrono::milliseconds(1000);
    opciones.archivos.bloqueos_de_windows_para_frenar = 4;
  });
  Cliente ana(*montaje.servidor, "Ana", montaje.codigo);
  ana.entrar();
  REQUIRE(ana.esperar<PoliticaDeArchivos>([](const PoliticaDeArchivos& p) { return p.antivirus; }));
  const std::uint32_t canal = canal_de_texto(ana);
  ana.ordenar(MirarCanal{canal});
  Cliente beto(*montaje.servidor, "Beto");
  beto.entrar();
  ConexionDeArchivosDePrueba conexion(*montaje.servidor, pedir_pase(beto));
  REQUIRE(conexion.abierta());
  auto tarde = [&](std::uint32_t numero) {
    const Subida subida =
        subir(conexion, numero, canal, "tarde" + std::to_string(numero) + ".txt", bytes_de("Windows se lo lleva TARDE"));
    REQUIRE(subida.terminada);
    CHECK(beto.esperar<EstadoDeArchivo>([&](const EstadoDeArchivo& e) {
      return e.archivo == subida.terminada->archivo &&
             e.estado == static_cast<std::uint8_t>(EstadoArchivo::bloqueado_por_windows);
    }));
  };
  tarde(1);
  tarde(2);
  tarde(3);
  const auto cuarta = subir(conexion, 4, canal, "nota.txt", bytes_de("un texto comun"));
  REQUIRE(cuarta.terminada);
  const auto mensaje = publicado(ana);
  REQUIRE(mensaje);
  REQUIRE(mensaje->adjunto);
  CHECK(mensaje->adjunto->marca == static_cast<std::uint8_t>(EstadoArchivo::analizado));
  tarde(5);
  const auto sexta = subir(conexion, 6, canal, "otra.txt", bytes_de("otro texto comun"));
  REQUIRE(sexta.rechazada);
  CHECK(sexta.rechazada->motivo == MotivoNegado::subidas_bloqueadas);
}

TEST_CASE("Verificar o instalar la base de virus con el corte puesto falla enseguida y no deja la base a medias") {
  if (!falso::hay_base_oficial()) {
    MESSAGE("Sin la base oficial: se saltea");
    return;
  }
  using namespace ventrik::antivirus;
  const auto diaria = falso::leer_bytes(falso::base_oficial() + L"\\daily.cvd");
  REQUIRE(diaria.size() > 4 * kBytesParaBuscarLaBase);
  const auto cabecera = leer_cabecera_cvd(gsl::span<const std::uint8_t>(diaria).first(kBytesCabeceraCvd));
  REQUIRE(cabecera);
  const std::uint64_t ahora_ms = std::max(falso::segundos_de_ahora(), cabecera->fecha_s) * 1000;
  falso::CarpetaTemporal carpeta(L"corte");
  const std::wstring ruta = carpeta.ruta + L"\\daily.cvd";
  const auto sin_restos = [&carpeta, &ruta] {
    WIN32_FIND_DATAW datos{};
    const HANDLE h = FindFirstFileW((carpeta.ruta + L"\\*.tmp").c_str(), &datos);
    if (h != INVALID_HANDLE_VALUE) {
      FindClose(h);
    }
    return h == INVALID_HANDLE_VALUE && !falso::existe(ruta + L".parte");
  };
  const std::function<bool()> ya = [] { return true; };
  int vueltas = 0;
  const std::function<bool()> a_la_cuarta = [&vueltas] { return ++vueltas > 3; };
  CHECK_FALSE(instalar_base(carpeta.ruta, BaseDeVirus::diaria, diaria, ahora_ms, ya));
  CHECK_FALSE(instalar_base(carpeta.ruta, BaseDeVirus::diaria, diaria, ahora_ms, a_la_cuarta));
  CHECK(vueltas == 4);
  CHECK_FALSE(falso::existe(ruta));
  CHECK(sin_restos());
  REQUIRE(instalar_base(carpeta.ruta, BaseDeVirus::diaria, diaria, ahora_ms));
  CHECK(verificar_cvd_de_archivo(ruta, BaseDeVirus::diaria));
  CHECK_FALSE(verificar_cvd_de_archivo(ruta, BaseDeVirus::diaria, ya));
  vueltas = 0;
  CHECK_FALSE(verificar_cvd_de_archivo(ruta, BaseDeVirus::diaria, a_la_cuarta));
  CHECK(vueltas == 4);
  vueltas = 0;
  CHECK_FALSE(instalar_base(carpeta.ruta, BaseDeVirus::diaria, diaria, ahora_ms, a_la_cuarta));
  CHECK(falso::leer_bytes(ruta) == diaria);
  CHECK(sin_restos());
}

TEST_CASE("Una conexion en la voz que nunca contesta los Ping no baja la velocidad de los archivos") {
  using namespace ventrik::servidor;
  const Instante inicio = Instante{} + std::chrono::hours(1);
  ventrik::velocidad::OpcionesFreno opciones;
  opciones.maximo_por_segundo = 4u * 1024u * 1024u;
  ventrik::velocidad::Freno freno;
  const auto micros = [](const Instante& t) {
    return std::chrono::duration_cast<std::chrono::microseconds>(t.time_since_epoch()).count();
  };
  ventrik::velocidad::medir(freno, opciones, 0, false, micros(inicio));
  REQUIRE(freno.por_segundo == opciones.maximo_por_segundo);
  MedidaDePing muda;
  for (int segundo = 1; segundo <= 10; ++segundo) {
    const Instante ahora = inicio + std::chrono::seconds(segundo);
    std::vector<std::uint32_t> demoras;
    if (const auto demora = demora_de_la_vuelta(muda, ahora, 1000, 3)) {
      demoras.push_back(*demora);
    }
    CHECK(demoras.empty());
    muda.marca = static_cast<std::uint64_t>(segundo);
    muda.enviado = ahora;
    muda.pendiente = true;
    ventrik::velocidad::medir(freno, opciones, percentil_de(demoras, 75), true, micros(ahora));
  }
  CHECK_FALSE(freno.frenado);
  CHECK(freno.por_segundo == opciones.maximo_por_segundo);
  CHECK_FALSE(muda.contesta);
}

TEST_CASE("El freno de la voz tiene techo por conexion, deja de contar a quien no contesta y usa el percentil 75") {
  using namespace ventrik::servidor;
  using std::chrono::milliseconds;
  using std::chrono::seconds;
  const Instante t0 = Instante{} + std::chrono::hours(1);
  const milliseconds olvidar(60000);
  const auto mandar_ping = [](MedidaDePing& m, std::uint64_t marca, Instante cuando) {
    m.marca = marca;
    m.enviado = cuando;
    m.pendiente = true;
  };
  {
    MedidaDePing lenta;
    mandar_ping(lenta, 1, t0);
    ping_contestado(lenta, 1, t0 + milliseconds(20), olvidar, 1000);
    CHECK(demora_de_la_vuelta(lenta, t0 + seconds(1), 1000, 3) == std::optional<std::uint32_t>(0));
    mandar_ping(lenta, 2, t0 + seconds(1));
    ping_contestado(lenta, 2, t0 + seconds(6), olvidar, 1000);
    CHECK(demora_de_la_vuelta(lenta, t0 + seconds(7), 1000, 3) == std::optional<std::uint32_t>(1000));
    mandar_ping(lenta, 3, t0 + seconds(7));
    ping_contestado(lenta, 99, t0 + seconds(7) + milliseconds(500), olvidar, 1000);
    CHECK(lenta.pendiente);
  }
  {
    MedidaDePing callada;
    mandar_ping(callada, 1, t0);
    ping_contestado(callada, 1, t0 + milliseconds(10), olvidar, 1000);
    REQUIRE(demora_de_la_vuelta(callada, t0 + seconds(1), 1000, 3));
    for (int vuelta = 2; vuelta <= 6; ++vuelta) {
      mandar_ping(callada, static_cast<std::uint64_t>(vuelta), t0 + seconds(vuelta - 1));
      const auto aporte = demora_de_la_vuelta(callada, t0 + seconds(vuelta), 1000, 3);
      if (vuelta <= 3) {
        REQUIRE(aporte.has_value());
        CHECK(*aporte > 900u);
      } else {
        CHECK_FALSE(aporte.has_value());
      }
    }
    mandar_ping(callada, 7, t0 + seconds(6));
    ping_contestado(callada, 7, t0 + seconds(6) + milliseconds(10), olvidar, 1000);
    CHECK(demora_de_la_vuelta(callada, t0 + seconds(7), 1000, 3).has_value());
  }
  CHECK(percentil_de(std::vector<std::uint32_t>{}, 75) == 0u);
  CHECK(percentil_de(std::vector<std::uint32_t>{7}, 75) == 7u);
  CHECK(percentil_de(std::vector<std::uint32_t>{0, 0, 0, 0, 900}, 75) == 0u);
  CHECK(percentil_de(std::vector<std::uint32_t>{0, 900, 0, 900}, 75) == 900u);
  CHECK(percentil_de(std::vector<std::uint32_t>{5, 1}, 75) == 5u);
  CHECK(percentil_de(std::vector<std::uint32_t>{1, 2, 3, 4, 5, 6, 7, 8}, 75) == 7u);
}

TEST_CASE("El freno de la voz usa la mediana con una demora por IP: con dos en la voz frena si se atrasa uno; con tres, o con muchas conexiones atrasadas de una IP, no") {
  using namespace ventrik::servidor;
  const Instante inicio = Instante{} + std::chrono::hours(1);
  const std::chrono::milliseconds olvidar(60000);
  const auto micros = [](const Instante& t) {
    return std::chrono::duration_cast<std::chrono::microseconds>(t.time_since_epoch()).count();
  };
  const auto ping = [olvidar](MedidaDePing& m, std::uint64_t marca, Instante enviado, std::uint32_t respuesta_ms) {
    m.marca = marca;
    m.enviado = enviado;
    m.pendiente = true;
    ping_contestado(m, marca, enviado + std::chrono::milliseconds(respuesta_ms), olvidar, 1000);
  };
  const auto ip = [](std::uint32_t n) { return ip_de_tope(ventrik::red::Direccion{n, 0}); };
  const auto simular = [&](const std::vector<std::pair<std::uint32_t, std::uint32_t>>& ip_y_respuesta_ms) {
    ventrik::velocidad::OpcionesFreno opciones;
    opciones.maximo_por_segundo = 4u * 1024u * 1024u;
    ventrik::velocidad::Freno freno;
    ventrik::velocidad::medir(freno, opciones, 0, false, micros(inicio));
    std::vector<MedidaDePing> medidas(ip_y_respuesta_ms.size());
    for (MedidaDePing& m : medidas) {
      ping(m, 1, inicio, 10);
    }
    for (int vuelta = 1; vuelta <= 12; ++vuelta) {
      const Instante ahora = inicio + std::chrono::seconds(vuelta);
      std::vector<std::pair<IpDeTope, std::uint32_t>> demoras;
      for (std::size_t i = 0; i < medidas.size(); ++i) {
        if (const auto demora = demora_de_la_vuelta(medidas[i], ahora, 1000, 3)) {
          demoras.emplace_back(ip(ip_y_respuesta_ms[i].first), *demora);
        }
      }
      ventrik::velocidad::medir(freno, opciones, demora_por_ip(demoras, Opciones{}.percentil_demora), true,
                                micros(ahora));
      for (std::size_t i = 0; i < medidas.size(); ++i) {
        ping(medidas[i], static_cast<std::uint64_t>(vuelta) + 1, ahora, ip_y_respuesta_ms[i].second);
      }
    }
    return freno.frenado;
  };
  CHECK(Opciones{}.percentil_demora == 50u);
  CHECK(simular({{1, 990}, {2, 10}}));
  CHECK(simular({{1, 10}, {2, 990}}));
  CHECK_FALSE(simular({{1, 10}, {2, 10}}));
  CHECK_FALSE(simular({{1, 990}, {2, 10}, {3, 10}}));
  CHECK_FALSE(simular({{1, 10}, {2, 990}, {3, 10}}));
  CHECK(simular({{1, 990}, {2, 990}, {3, 10}}));
  CHECK_FALSE(simular({{9, 990}, {9, 990}, {9, 990}, {9, 990}, {9, 990}, {9, 990}, {1, 10}, {2, 10}}));
  CHECK_FALSE(simular({{1, 990}, {1, 10}, {2, 10}}));
  CHECK(percentil_de(std::vector<std::uint32_t>{900, 0}, 50) == 900u);
  CHECK(percentil_de(std::vector<std::uint32_t>{0, 900, 900, 0}, 50) == 900u);
  CHECK(percentil_de(std::vector<std::uint32_t>{0, 900, 900}, 50) == 900u);
  CHECK(percentil_de(std::vector<std::uint32_t>{0, 0, 900}, 50) == 0u);
  CHECK(demora_por_ip({{ip(7), 900}, {ip(7), 0}, {ip(8), 900}}, 50) == 900u);
  CHECK(demora_por_ip({{ip(7), 900}, {ip(7), 900}, {ip(7), 900}, {ip(8), 0}, {ip(9), 0}}, 50) == 0u);
}

TEST_CASE("La marca de contrasena de una subida a medias sobrevive al reinicio, y en Maximo la retoma se rechaza") {
  const std::wstring carpeta = carpeta_temporal_nueva();
  REQUIRE(ventrik::crear_carpetas(carpeta));
  auto identidad = identidad_nueva();
  ventrik::servidor::Opciones opciones;
  opciones.archivo_base = carpeta + L"\\servidor.db";
  opciones.archivos.carpeta = carpeta + ventrik::servidor::kSubcarpetaArchivos;
  opciones.archivos.medir_disco = [](std::uint64_t& libre, std::uint64_t& total) {
    libre = 100ull << 30;
    total = 1000ull << 30;
    return true;
  };
  opciones.codigo_dueno = ventrik::cifrado::CodigoDueno::generar();
  std::vector<std::uint8_t> zip{0x50, 0x4B, 0x03, 0x04, 0x14, 0x00, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00,
                                0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x0C, 0x00, 0x00, 0x00, 0x0C, 0x00,
                                0x00, 0x00, 0x05, 0x00, 0x00, 0x00, 0x61, 0x2E, 0x74, 0x78, 0x74};
  zip.resize(2 * kBytesPedazo + 100, 0x5A);
  const auto empezar = [&zip](ConexionDeArchivosDePrueba& conexion, std::uint32_t numero, std::uint32_t canal,
                              const std::string& nombre) -> NumeroDeSubida {
    Subir pedido;
    pedido.transferencia = numero;
    pedido.canal = canal;
    pedido.nombre = nombre;
    pedido.tamano = zip.size();
    pedido.huella = huella_de(zip);
    pedido.con_contrasena = true;
    conexion.mandar(pedido);
    const auto aceptada = conexion.esperar<SubidaAceptada>();
    REQUIRE(aceptada);
    Pedazo pedazo;
    pedazo.transferencia = numero;
    pedazo.desde = 0;
    pedazo.datos.assign(zip.begin(), zip.begin() + static_cast<std::ptrdiff_t>(kBytesPedazo));
    conexion.mandar(pedazo);
    const auto confirmado = conexion.esperar<RecibidoHasta>();
    REQUIRE(confirmado);
    CHECK(confirmado->hasta == kBytesPedazo);
    return aceptada->numero;
  };
  std::uint32_t canal = 0;
  NumeroDeSubida primera{};
  NumeroDeSubida segunda{};
  {
    ServidorDePrueba servidor(opciones, &identidad);
    Cliente ana(servidor, "Retoma", opciones.codigo_dueno);
    ana.entrar();
    canal = canal_de_texto(ana);
    ConexionDeArchivosDePrueba conexion(servidor, pedir_pase(ana));
    REQUIRE(conexion.abierta());
    primera = empezar(conexion, 1, canal, "secreto.zip");
  }
  opciones.codigo_dueno.reset();
  {
    ServidorDePrueba servidor(opciones, &identidad);
    Cliente ana(servidor, "Retoma");
    ana.entrar();
    ana.ordenar(MirarCanal{canal});
    ConexionDeArchivosDePrueba conexion(servidor, pedir_pase(ana));
    REQUIRE(conexion.abierta());
    const auto retomada = subir(conexion, 2, canal, "secreto.zip", zip, {}, primera);
    REQUIRE(retomada.aceptada);
    CHECK(retomada.aceptada->desde == kBytesPedazo);
    REQUIRE(retomada.terminada);
    const auto mensaje = publicado(ana);
    REQUIRE(mensaje);
    REQUIRE(mensaje->adjunto);
    CHECK(mensaje->adjunto->marca == static_cast<std::uint8_t>(EstadoArchivo::con_contrasena));
    segunda = empezar(conexion, 3, canal, "otro.zip");
  }
  {
    opciones.seguridad = ventrik::Seguridad{ventrik::Nivel::maximo, ventrik::opciones_de(ventrik::Nivel::maximo)};
    ServidorDePrueba servidor(opciones, &identidad);
    Cliente ana(servidor, "Retoma");
    ana.entrar();
    activar_segundo_paso(ana);
    REQUIRE(ana.esperar<PoliticaDeArchivos>([](const PoliticaDeArchivos& p) { return p.rechaza_comprimidos; }));
    ConexionDeArchivosDePrueba conexion(servidor, pedir_pase(ana));
    REQUIRE(conexion.abierta());
    const auto rechazada = subir(conexion, 4, canal, "otro.zip", zip, {}, segunda);
    REQUIRE(rechazada.rechazada);
    CHECK(rechazada.rechazada->motivo == MotivoNegado::comprimidos_rechazados);
  }
  borrar_carpeta(carpeta);
  DeleteFileW((carpeta + L"\\servidor.db").c_str());
  DeleteFileW((carpeta + L"\\servidor.db-wal").c_str());
  DeleteFileW((carpeta + L"\\servidor.db-shm").c_str());
  RemoveDirectoryW(carpeta.c_str());
}

TEST_CASE("Retomar una subida vuelve a mirar el tope de la cuarentena") {
  class QueEspera : public ventrik::antivirus::Antivirus {
   public:
    explicit QueEspera(std::shared_ptr<std::atomic<bool>> soltar) : soltar_(std::move(soltar)) {}
    ventrik::antivirus::Problema analizar(const std::vector<ventrik::antivirus::ArchivoAAnalizar>& tanda,
                                          std::vector<ventrik::antivirus::Resultado>& resultados) override {
      for (std::uint32_t i = 0; i < 3000u && !soltar_->load(); ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
      }
      resultados.assign(tanda.size(), ventrik::antivirus::Resultado{ventrik::antivirus::Conclusion::limpio, std::string()});
      return ventrik::antivirus::Problema::ninguno;
    }
    EstadoAntivirus estado() override { return EstadoAntivirus::listo; }
    std::uint64_t fecha_de_la_base_ms() override { return 1; }

   private:
    std::shared_ptr<std::atomic<bool>> soltar_;
  };
  struct Soltar {
    std::shared_ptr<std::atomic<bool>> bandera;
    ~Soltar() { bandera->store(true); }
  };
  const auto soltar = std::make_shared<std::atomic<bool>>(false);
  const Soltar guardian{soltar};
  Montaje montaje([soltar](ventrik::servidor::Opciones& opciones) {
    opciones.seguridad = con_antivirus();
    opciones.archivos.cuarentena_archivos = 1;
    opciones.archivos.edad_de_identidad_nueva = std::chrono::hours(0);
    opciones.archivos.antivirus =
        [soltar](const ventrik::servidor::ContextoDelAntivirus&) -> std::unique_ptr<ventrik::antivirus::Antivirus> {
      return std::make_unique<QueEspera>(soltar);
    };
  });
  Cliente ana(*montaje.servidor, "Ana", montaje.codigo);
  ana.entrar();
  REQUIRE(ana.esperar<PoliticaDeArchivos>([](const PoliticaDeArchivos& p) { return p.antivirus; }));
  const std::uint32_t canal = canal_de_texto(ana);
  ana.ordenar(MirarCanal{canal});
  const auto largo = contenido_de_prueba(3 * kBytesPedazo, 4);
  NumeroDeSubida numero{};
  {
    ConexionDeArchivosDePrueba conexion(*montaje.servidor, pedir_pase(ana));
    REQUIRE(conexion.abierta());
    const auto primera = subir(conexion, 1, canal, "largo.bin", largo, {}, {}, kBytesPedazo);
    REQUIRE(primera.aceptada);
    numero = primera.aceptada->numero;
  }
  ConexionDeArchivosDePrueba conexion(*montaje.servidor, pedir_pase(ana));
  REQUIRE(conexion.abierta());
  const auto corta = subir(conexion, 2, canal, "corto.txt", bytes_de("espera al antivirus"));
  REQUIRE(corta.terminada);
  const auto llena = subir(conexion, 3, canal, "largo.bin", largo, {}, numero);
  REQUIRE(llena.rechazada);
  CHECK(llena.rechazada->motivo == MotivoNegado::cuarentena_llena);
  soltar->store(true);
  REQUIRE(publicado(ana));
  const auto retomada = subir(conexion, 4, canal, "largo.bin", largo, {}, numero);
  REQUIRE(retomada.aceptada);
  CHECK(retomada.aceptada->desde == kBytesPedazo);
  CHECK(retomada.terminada);
}

TEST_CASE("Retomar una subida vuelve a mirar el tamano maximo de ahora") {
  Montaje montaje;
  Cliente ana(*montaje.servidor, "Ana", montaje.codigo);
  ana.entrar();
  const std::uint32_t canal = canal_de_texto(ana);
  ana.ordenar(MirarCanal{canal});
  const auto grande = contenido_de_prueba(static_cast<std::size_t>(kTamanosMaximos[0]) + kBytesPedazo, 7);
  NumeroDeSubida numero{};
  {
    ConexionDeArchivosDePrueba conexion(*montaje.servidor, pedir_pase(ana));
    REQUIRE(conexion.abierta());
    const auto primera = subir(conexion, 1, canal, "grande.bin", grande, {}, {}, kBytesPedazo);
    REQUIRE(primera.aceptada);
    numero = primera.aceptada->numero;
  }
  ConfigDeArchivos chico;
  chico.tamano = 0;
  ana.ordenar(CambiarConfigDeArchivos{chico});
  REQUIRE(ana.esperar<ConfigDeArchivosDelServidor>([](const ConfigDeArchivosDelServidor& c) { return c.config.tamano == 0; }));
  REQUIRE(ana.esperar<PoliticaDeArchivos>([](const PoliticaDeArchivos& p) { return p.tamano_maximo == kTamanosMaximos[0]; }));
  ConexionDeArchivosDePrueba conexion(*montaje.servidor, pedir_pase(ana));
  REQUIRE(conexion.abierta());
  const auto retomada = subir(conexion, 2, canal, "grande.bin", grande, {}, numero);
  REQUIRE(retomada.rechazada);
  CHECK(retomada.rechazada->motivo == MotivoNegado::demasiado_grande);
}

TEST_CASE("Al salir del canal de voz se cortan las bajadas de ese canal que estaban en curso") {
  Montaje montaje;
  Cliente ana(*montaje.servidor, "Ana", montaje.codigo);
  ana.entrar_con_voz();
  ConexionDeArchivosDePrueba de_ana(*montaje.servidor, pedir_pase(ana));
  REQUIRE(de_ana.abierta());
  const auto datos = contenido_de_prueba(12 * kBytesPedazo, 9);
  const auto subida = subir(de_ana, 1, ventrik::servidor::kCanalGeneral, "voz.bin", datos);
  REQUIRE(subida.terminada);
  REQUIRE(publicado(ana));
  Cliente beto(*montaje.servidor, "Beto");
  beto.entrar_con_voz();
  ConexionDeArchivosDePrueba de_beto(*montaje.servidor, pedir_pase(beto));
  REQUIRE(de_beto.abierta());
  de_beto.mandar(Bajar{5, subida.terminada->archivo, 0});
  REQUIRE(de_beto.esperar<BajadaAceptada>());
  std::size_t pedazos = 0;
  while (pedazos < kMaximoPedazosEnVuelo && de_beto.esperar<Pedazo>(std::chrono::milliseconds(2000))) {
    ++pedazos;
  }
  REQUIRE(pedazos == kMaximoPedazosEnVuelo);
  beto.ordenar(EntrarACanal{0});
  const auto cortada = de_beto.esperar<Rechazada>();
  REQUIRE(cortada);
  CHECK(cortada->transferencia == 5u);
  CHECK(cortada->motivo == MotivoNegado::sin_permiso);
}
