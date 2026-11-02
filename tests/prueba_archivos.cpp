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
      resultado.conclusion = texto.find("VIRUS") != std::string::npos   ? ventrik::antivirus::Conclusion::virus
                             : texto.find("ROTO") != std::string::npos ? ventrik::antivirus::Conclusion::no_se_pudo
                                                                       : ventrik::antivirus::Conclusion::limpio;
      resultado.firma = resultado.conclusion == ventrik::antivirus::Conclusion::virus ? "Prueba.Virus-1" : "";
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
    const std::vector<std::uint8_t> cambiado(1, 0x5A);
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
  {
    const ventrik::red::Direccion otra_ip{0x7F000002, 0};
    ConexionDeArchivosDePrueba de_otra(*montaje.servidor, pedir_pase(ana), &otra_ip);
    CHECK_FALSE(de_otra.abierta());
  }
  const Pase32 viejo = pedir_pase(ana);
  std::this_thread::sleep_for(std::chrono::milliseconds(1300));
  ConexionDeArchivosDePrueba vencida(*montaje.servidor, viejo);
  CHECK_FALSE(vencida.abierta());
  CHECK(esperar_que([&] { return montaje.servidor->cuantos(Evento::pase_invalido) >= 3; }));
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
  std::string oficial;
  for (const wchar_t c : falso::base_oficial()) {
    oficial.push_back(static_cast<char>(c));
  }
  falso::Falso clamav(0);
  REQUIRE(clamav.listo);
  Montaje montaje([&clamav, &oficial](ventrik::servidor::Opciones& opciones) {
    opciones.seguridad = con_antivirus();
    const std::wstring datos = opciones.archivos.carpeta + ventrik::servidor::kSubcarpetaAnalisis + L"\\fresh\\datos";
    ventrik::crear_carpetas(datos);
    falso::escribir_texto(datos + L"\\ventrik_falso.txt", "fresh_vieja\n" + oficial);
    ventrik::servidor::usar_clamav(opciones.archivos, clamav.opciones(), true);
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
