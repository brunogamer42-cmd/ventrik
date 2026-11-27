#include <algorithm>
#include <array>
#include <atomic>
#include <functional>
#include <chrono>
#include <cstdint>
#include <memory>
#include <optional>
#include <random>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include <windows.h>
#include <tlhelp32.h>

#include "servidor_falso_relay.h"

#include "client/conexion.h"
#include "cliente_de_prueba.h"
#include "client/puente_voz.h"
#include "common/cifrado/identidad.h"
#include "common/protocol/hostear.h"
#include "common/protocol/pedidos.h"
#include "common/protocol/relay.h"
#include "common/protocol/transferencias.h"
#include "common/red/red.h"
#include "conexion_de_archivos.h"
#include "proceso_de_prueba.h"
#include "relay/voz.h"
#include "relay_de_prueba.h"
#include "server/base.h"
#include "server/contrasena.h"
#include "servidor_externo.h"
#include "common/textos.h"
#include <doctest/doctest.h>

using namespace prueba;
using namespace std::chrono_literals;
using namespace ventrik::protocolo;
using ventrik::cliente::ConexionAbierta;
using ventrik::cliente::EstadoConexion;

namespace {

int env_num(const wchar_t* nombre, int por_defecto) {
  const std::wstring valor = variable(nombre);
  return valor.empty() ? por_defecto : _wtoi(valor.c_str());
}

ventrik::red::Direccion origen_n(unsigned i) { return {0x7F000100u + i, 0}; }

class Liviana {
 public:
  Liviana(const ServidorExterno& servidor, unsigned i, std::optional<ventrik::red::Direccion> origen)
      : resultado_(ventrik::cliente::conectar(servidor.direccion(), servidor.huella(),
                                              prueba::presentacion("carga" + std::to_string(i)), opciones(origen))) {}
  bool conectada() const { return resultado_.estado == EstadoConexion::conectado && resultado_.abierta; }

  void drenar() {
    if (!resultado_.abierta) {
      return;
    }
    std::array<std::uint8_t, 4096> buffer{};
    std::size_t leidos = 0;
    for (int i = 0; i < 16 && resultado_.abierta->tls().leer(buffer, leidos) ==
                                  ventrik::cifrado::Paso::listo && leidos > 0; ++i) {
    }
  }

  void mandar(gsl::span<const std::uint8_t> datos) {
    if (!resultado_.abierta) {
      return;
    }
    std::size_t escritos = 0;
    resultado_.abierta->tls().escribir(datos, escritos);
  }

  bool viva() {
    if (!resultado_.abierta) {
      return false;
    }
    std::array<std::uint8_t, 64> buffer{};
    std::size_t leidos = 0;
    return resultado_.abierta->tls().leer(buffer, leidos) != ventrik::cifrado::Paso::cerrado;
  }

 private:
  static ventrik::cliente::OpcionesConexion opciones(std::optional<ventrik::red::Direccion> origen) {
    ventrik::cliente::OpcionesConexion opciones;
    opciones.origen = origen;
    opciones.tiempo_para_conectar = 4s;
    opciones.tiempo_para_saludar = 4s;
    return opciones;
  }
  ventrik::cliente::ResultadoConexion resultado_;
};

class Canario {
 public:
  explicit Canario(const ServidorExterno& servidor)
      : cliente_(servidor.direccion(), servidor.huella(), "Canario", servidor.codigo()) {
    cliente_.entrar();
    cliente_.ordenar(CrearCanal{"canario", TipoCanal::texto, false});
    const auto creado = cliente_.esperar<CanalCreado>();
    REQUIRE(creado);
    canal_ = creado->canal.id;
    cliente_.ordenar(MirarCanal{canal_});
    cliente_.ordenar(PedirHistorial{canal_, 0});
    REQUIRE(cliente_.esperar<Historial>());
  }

  std::optional<long long> ida_y_vuelta(std::chrono::milliseconds limite) {
    const std::string texto = "ping" + std::to_string(++numero_);
    const auto desde = std::chrono::steady_clock::now();
    cliente_.ordenar(EnviarChat{canal_, texto});
    const auto eco = cliente_.esperar<MensajeChat>([&](const MensajeChat& m) { return m.texto == texto; }, limite);
    if (!eco) {
      return std::nullopt;
    }
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - desde).count();
  }

 private:
  Cliente cliente_;
  std::uint32_t canal_ = 0;
  int numero_ = 0;
};

std::wstring armar_carpeta(const std::wstring& sufijo) {
  const auto servidor_exe = variable(L"VENTRIK_SERVIDOR");
  const auto carpeta_base = variable(L"VENTRIK_CARPETA");
  REQUIRE(!servidor_exe.empty());
  REQUIRE(!carpeta_base.empty());
  static std::atomic<int> corrida{0};
  const auto carpeta = carpeta_base + L"\\" + sufijo + std::to_wstring(++corrida);
  REQUIRE(ventrik::crear_carpetas(carpeta));
  return carpeta;
}

struct AtaqueConArchivos {
  std::wstring carpeta;
  ServidorExterno servidor;
  prueba::Cliente dueno;
  std::uint32_t canal{};
  int ping_ = 0;

  explicit AtaqueConArchivos(const std::wstring& sufijo)
      : carpeta(armar_carpeta(sufijo)),
        servidor(variable(L"VENTRIK_SERVIDOR"), carpeta),
        dueno(servidor.direccion(), servidor.huella(), "Jefe", servidor.codigo()) {
    dueno.entrar();
    REQUIRE(dueno.esperar<PoliticaDeArchivos>());
    dueno.ordenar(CrearCanal{"archivos", TipoCanal::texto, false});
    const auto creado = dueno.esperar<CanalCreado>();
    REQUIRE(creado);
    canal = creado->canal.id;
    dueno.ordenar(MirarCanal{canal});
  }

  AtaqueConArchivos(const AtaqueConArchivos&) = delete;
  AtaqueConArchivos& operator=(const AtaqueConArchivos&) = delete;

  std::optional<long long> ida_y_vuelta(std::chrono::milliseconds limite) {
    const std::string texto = "ping" + std::to_string(++ping_);
    const auto desde = std::chrono::steady_clock::now();
    dueno.ordenar(EnviarChat{canal, texto});
    const auto eco = dueno.esperar<MensajeChat>([&](const MensajeChat& m) { return m.texto == texto; }, limite);
    if (!eco) {
      return std::nullopt;
    }
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - desde).count();
  }

  bool canario_ok() { return ida_y_vuelta(std::chrono::seconds(5)).has_value() && servidor.proceso().vivo(); }
};

IdArchivo subir_y_publicar(AtaqueConArchivos& a, ConexionDeArchivosDePrueba& conexion, const std::string& nombre,
                           const std::vector<std::uint8_t>& datos) {
  const auto subida = prueba::subir(conexion, 1, a.canal, nombre, datos);
  REQUIRE(subida.terminada);
  const auto mensaje = a.dueno.esperar<MensajeChat>([&](const MensajeChat& m) { return m.adjunto.has_value(); });
  REQUIRE(mensaje);
  return mensaje->adjunto->id;
}

}

TEST_CASE("estres: el servidor aguanta carga y ataques, y el canario sigue atendido" * doctest::skip()) {
  const std::wstring servidor_exe = variable(L"VENTRIK_SERVIDOR");
  const std::wstring carpeta_base = variable(L"VENTRIK_CARPETA");
  REQUIRE(!servidor_exe.empty());
  REQUIRE(!carpeta_base.empty());
  const int conexiones = env_num(L"VENTRIK_ESTRES_CONEXIONES", 32);
  const int vueltas_churn = env_num(L"VENTRIK_ESTRES_CHURN", 60);
  static std::atomic<int> corrida{0};
  const std::wstring carpeta = carpeta_base + L"\\r" + std::to_wstring(++corrida);
  REQUIRE(ventrik::crear_carpetas(carpeta));
  ServidorExterno servidor(servidor_exe, carpeta);
  Canario canario(servidor);

  const auto base = canario.ida_y_vuelta(5s);
  REQUIRE(base);
  MESSAGE("canario en reposo: " << *base << " ms; servidor " << servidor.proceso().memoria_kb() / 1024
                                << " MB, " << servidor.proceso().manijas() << " manijas");
  const std::size_t memoria_base = servidor.proceso().memoria_kb();
  const std::uint32_t manijas_base = servidor.proceso().manijas();

  const ventrik::red::Direccion sonda = origen_n(1);
  const bool multi_ip = ventrik::red::conectar(servidor.direccion(), 2s, nullptr, &sonda).valido();
  MESSAGE("IP de origen distinta por conexion, 1=si 127.0.x.y 0=todas 127.0.0.1: " << (multi_ip ? 1 : 0));
  const auto origen_de = [&](unsigned i) -> std::optional<ventrik::red::Direccion> {
    return multi_ip ? std::optional<ventrik::red::Direccion>(origen_n(i)) : std::nullopt;
  };

  SUBCASE("carga: muchas conexiones a la vez, el canario sigue chateando") {
    std::vector<std::unique_ptr<Liviana>> lote;
    int conectadas = 0;
    for (int i = 0; i < conexiones; ++i) {
      auto liviana = std::make_unique<Liviana>(servidor, static_cast<unsigned>(i), origen_de(static_cast<unsigned>(i)));
      if (liviana->conectada()) {
        ++conectadas;
      }
      lote.push_back(std::move(liviana));
    }
    for (auto& liviana : lote) {
      liviana->drenar();
    }
    const auto durante = canario.ida_y_vuelta(5s);
    MESSAGE("con " << conectadas << "/" << conexiones << " conexiones: canario " << (durante ? *durante : -1)
                   << " ms; servidor " << servidor.proceso().memoria_kb() / 1024 << " MB, "
                   << servidor.proceso().manijas() << " manijas");
    CHECK(conectadas >= (multi_ip ? conexiones / 2 : 1));
    CHECK(durante);
    CHECK(servidor.proceso().vivo());
  }

  SUBCASE("inundacion: conexiones TCP que no terminan el saludo") {
    std::vector<ventrik::red::Socket> crudas;
    for (int i = 0; i < conexiones; ++i) {
      const auto origen = origen_de(static_cast<unsigned>(1000 + i));
      ventrik::red::Socket cruda =
          ventrik::red::conectar(servidor.direccion(), 2s, nullptr, origen ? &*origen : nullptr);
      if (cruda.valido()) {
        crudas.push_back(std::move(cruda));
      }
    }
    const auto durante = canario.ida_y_vuelta(5s);
    MESSAGE("con " << crudas.size() << " conexiones a medias: canario " << (durante ? *durante : -1) << " ms");
    CHECK(durante);
    CHECK(servidor.proceso().vivo());
  }

  SUBCASE("basura: un cliente conectado manda un marco imposible y lo echan") {
    Liviana atacante(servidor, 5000, origen_de(5000));
    REQUIRE(atacante.conectada());
    const std::vector<std::uint8_t> basura(100000, 0xFF);
    atacante.mandar(basura);
    bool cerrada = false;
    for (int i = 0; i < 50 && !cerrada; ++i) {
      std::this_thread::sleep_for(100ms);
      cerrada = !atacante.viva();
    }
    MESSAGE("al atacante lo echaron: " << (cerrada ? "SI" : "NO"));
    CHECK(cerrada);
    CHECK(canario.ida_y_vuelta(5s));
    CHECK(servidor.proceso().vivo());
  }

  SUBCASE("entrar y salir muchas veces no deja fugas") {
    int reconectadas = 0;
    for (int i = 0; i < vueltas_churn; ++i) {
      const unsigned cual = static_cast<unsigned>(6000 + (i % 200));
      Liviana ida(servidor, cual, origen_de(cual));
      if (ida.conectada()) {
        ++reconectadas;
      }
    }
    std::this_thread::sleep_for(1s);
    const std::size_t memoria_fin = servidor.proceso().memoria_kb();
    const std::uint32_t manijas_fin = servidor.proceso().manijas();
    MESSAGE("despues de " << vueltas_churn << " idas y vueltas (" << reconectadas
                          << " reconectaron): " << memoria_base / 1024 << " -> " << memoria_fin / 1024 << " MB, "
                          << manijas_base << " -> " << manijas_fin << " manijas");
    CHECK(canario.ida_y_vuelta(5s));
    CHECK(manijas_fin < manijas_base + 128);
    CHECK(servidor.proceso().vivo());
  }

  CHECK(servidor.cerrar() == DWORD{0});
}

TEST_CASE("estres: muchas contraseñas equivocadas a la vez no frenan al canario" * doctest::skip()) {
  const std::wstring servidor_exe = variable(L"VENTRIK_SERVIDOR");
  const std::wstring carpeta_base = variable(L"VENTRIK_CARPETA");
  REQUIRE(!servidor_exe.empty());
  REQUIRE(!carpeta_base.empty());
  const std::wstring carpeta = carpeta_base + L"\\contrasenas";
  REQUIRE(ventrik::crear_carpetas(carpeta));
  for (const auto* archivo : {L"ventrik.db", L"ventrik.db-wal", L"ventrik.db-shm", L"codigo_dueno.txt"}) {
    DeleteFileW((carpeta + L"\\" + archivo).c_str());
  }
  {
    const auto contrasena = ventrik::servidor::guardar_contrasena("sésamo");
    REQUIRE(contrasena);
    const auto base = ventrik::servidor::Base::abrir(carpeta + L"\\ventrik.db", "General");
    REQUIRE(base);
    REQUIRE(base->guardar_texto("contrasena", *contrasena));
  }
  ServidorExterno servidor(servidor_exe, carpeta);
  Canario canario(servidor);
  const auto base = canario.ida_y_vuelta(5s);
  REQUIRE(base);

  const ventrik::red::Direccion sonda = origen_n(1);
  const bool multi_ip = ventrik::red::conectar(servidor.direccion(), 2s, nullptr, &sonda).valido();
  std::atomic<bool> seguir{true};
  std::atomic<int> incorrectas{0};
  std::atomic<int> ocupadas{0};
  std::atomic<int> otras{0};
  std::vector<std::thread> atacantes;
  for (unsigned i = 0; i < 50; ++i) {
    atacantes.emplace_back([&, i] {
      auto quien = prueba::presentacion("intruso" + std::to_string(i));
      quien.contrasena = secreto_de("equivocada");
      ventrik::cliente::OpcionesConexion opciones;
      opciones.origen = multi_ip ? std::optional<ventrik::red::Direccion>(origen_n(3000 + i)) : std::nullopt;
      opciones.tiempo_para_conectar = 4s;
      opciones.tiempo_para_saludar = 4s;
      while (seguir) {
        const auto estado =
            ventrik::cliente::conectar(servidor.direccion(), servidor.huella(), quien, opciones).estado;
        ++(estado == EstadoConexion::contrasena_incorrecta ? incorrectas
           : estado == EstadoConexion::ocupado             ? ocupadas
                                                           : otras);
        std::this_thread::sleep_for(100ms);
      }
    });
  }
  long long peor = 0;
  bool siempre = true;
  for (int i = 0; i < 10; ++i) {
    std::this_thread::sleep_for(300ms);
    const auto durante =
        canario.ida_y_vuelta(servidor_exe.find(L"\\asan64\\") != std::wstring::npos ? 8s : 5s);
    siempre = siempre && durante.has_value();
    peor = std::max(peor, durante.value_or(0));
  }
  seguir = false;
  for (auto& atacante : atacantes) {
    atacante.join();
  }
  MESSAGE("50 intrusos con contraseña equivocada: canario " << *base << " ms en reposo, " << peor << " ms el peor; "
          << incorrectas.load() << " equivocadas, " << ocupadas.load() << " ocupado, " << otras.load() << " otras");
  CHECK(siempre);
  CHECK(incorrectas.load() + ocupadas.load() > 0);
  CHECK(servidor.proceso().vivo());
  CHECK(servidor.cerrar() == DWORD{0});
}

TEST_CASE("estres: transferencias que nunca terminan no inflan al servidor" * doctest::skip()) {
  AtaqueConArchivos a(L"colgadas");
  REQUIRE(a.ida_y_vuelta(5s));
  const std::size_t memoria_base = a.servidor.proceso().memoria_kb();
  const std::uint32_t manijas_base = a.servidor.proceso().manijas();
  ConexionDeArchivosDePrueba conexion(a.servidor, prueba::pedir_pase(a.dueno));
  REQUIRE(conexion.abierta());
  const auto datos = prueba::contenido_de_prueba(12 * kBytesPedazo, 7);
  const IdArchivo id = subir_y_publicar(a, conexion, "grande.bin", datos);
  const auto colgada = prueba::subir(conexion, 3, a.canal, "colgada.bin",
                                     prueba::contenido_de_prueba(20 * kBytesPedazo, 3), {}, {}, 2 * kBytesPedazo);
  REQUIRE(colgada.aceptada);
  conexion.mandar(Bajar{2, id, 0});
  REQUIRE(conexion.esperar<BajadaAceptada>());
  std::size_t pedazos = 0;
  while (conexion.esperar<Pedazo>(500ms)) {
    ++pedazos;
  }
  CHECK(pedazos == kMaximoPedazosEnVuelo);
  std::this_thread::sleep_for(2s);
  const std::size_t memoria_fin = a.servidor.proceso().memoria_kb();
  const std::uint32_t manijas_fin = a.servidor.proceso().manijas();
  MESSAGE("colgadas: " << memoria_base / 1024 << " -> " << memoria_fin / 1024 << " MB, " << manijas_base << " -> "
                       << manijas_fin << " manijas");
  CHECK(a.canario_ok());
  CHECK(manijas_fin < manijas_base + 256);
}

TEST_CASE("estres: marcos de archivos mentirosos echan al atacante o reciben Rechazada" * doctest::skip()) {
  AtaqueConArchivos a(L"mentiras");
  REQUIRE(a.canario_ok());
  ConexionDeArchivosDePrueba rechazos(a.servidor, prueba::pedir_pase(a.dueno));
  REQUIRE(rechazos.abierta());
  const auto datos = prueba::contenido_de_prueba(12 * kBytesPedazo, 5);
  const IdArchivo id = subir_y_publicar(a, rechazos, "real.bin", datos);
  Subir retoma;
  retoma.transferencia = 10;
  retoma.canal = a.canal;
  retoma.nombre = "real.bin";
  retoma.tamano = datos.size();
  retoma.huella = prueba::huella_de(datos);
  retoma.retomar = NumeroDeSubida{};
  rechazos.mandar(retoma);
  const auto r1 = rechazos.esperar<Rechazada>();
  REQUIRE(r1);
  CHECK(r1->motivo == MotivoNegado::no_existe);
  IdArchivo inventado{};
  inventado[0] = 0xAB;
  int rechazadas = 0;
  for (std::uint32_t i = 0; i < 300u; ++i) {
    rechazos.mandar(Bajar{static_cast<std::uint32_t>(100) + i, inventado, 0});
    const auto r = rechazos.esperar<Rechazada>();
    if (r && r->motivo == MotivoNegado::no_existe) {
      ++rechazadas;
    }
  }
  CHECK(rechazadas == 300);
  CHECK(a.canario_ok());
  ConexionDeArchivosDePrueba pedazo_malo(a.servidor, prueba::pedir_pase(a.dueno));
  REQUIRE(pedazo_malo.abierta());
  const auto parcial = prueba::subir(pedazo_malo, 1, a.canal, "parcial.bin",
                                     prueba::contenido_de_prueba(4 * kBytesPedazo, 6), {}, {}, kBytesPedazo);
  REQUIRE(parcial.aceptada);
  Pedazo repetido;
  repetido.transferencia = 1;
  repetido.desde = 0;
  repetido.datos = prueba::contenido_de_prueba(kBytesPedazo, 6);
  pedazo_malo.mandar(repetido);
  CHECK(pedazo_malo.cerrada());
  CHECK(a.canario_ok());
  ConexionDeArchivosDePrueba confirma_mal(a.servidor, prueba::pedir_pase(a.dueno));
  REQUIRE(confirma_mal.abierta());
  confirma_mal.mandar(Bajar{1, id, 0});
  REQUIRE(confirma_mal.esperar<BajadaAceptada>());
  confirma_mal.mandar(RecibidoHasta{1, datos.size()});
  CHECK(confirma_mal.cerrada());
  CHECK(a.canario_ok());
}

TEST_CASE("estres: muchas identidades nuevas suben a la vez" * doctest::skip()) {
  AtaqueConArchivos a(L"identidades");
  REQUIRE(a.canario_ok());
  const ventrik::red::Direccion sonda = origen_n(1);
  const bool multi_ip = ventrik::red::conectar(a.servidor.direccion(), 2s, nullptr, &sonda).valido();
  const int cuantos = multi_ip ? 8 : 4;
  int subieron = 0;
  for (int i = 0; i < cuantos; ++i) {
    ventrik::cliente::OpcionesSesion opciones;
    if (multi_ip) {
      opciones.conexion.origen = origen_n(static_cast<unsigned>(100 + i));
    }
    opciones.conexion.tiempo_para_conectar = 4s;
    opciones.conexion.tiempo_para_saludar = 4s;
    prueba::Cliente nuevo(a.servidor.direccion(), a.servidor.huella(), "nuevo" + std::to_string(i), {}, opciones);
    const auto intento = nuevo.esperar<ventrik::cliente::IntentoDeConexion>();
    if (!intento || intento->estado != EstadoConexion::conectado || !intento->presentado) {
      continue;
    }
    REQUIRE(nuevo.esperar<PoliticaDeArchivos>());
    const ventrik::red::Direccion* ip = multi_ip ? &*opciones.conexion.origen : nullptr;
    ConexionDeArchivosDePrueba conexion(a.servidor, prueba::pedir_pase(nuevo), ip);
    if (!conexion.abierta()) {
      continue;
    }
    const auto subida = prueba::subir(conexion, 1, a.canal, "n" + std::to_string(i) + ".bin",
                                      prueba::contenido_de_prueba(2048, static_cast<std::uint8_t>(i)));
    if (subida.terminada) {
      ++subieron;
    }
  }
  MESSAGE("identidades nuevas que subieron: " << subieron << "/" << cuantos
                                              << std::string(multi_ip ? " (IP distinta)" : " (misma IP)"));
  CHECK(subieron >= 1);
  CHECK(a.canario_ok());
}

TEST_CASE("estres: la voz no se atrasa mientras pasa un archivo de 200 MB" * doctest::skip()) {
  if (env_num(L"VENTRIK_ESTRES_200MB", 0) == 0) {
    return;
  }
  AtaqueConArchivos a(L"voz200");
  REQUIRE(a.canario_ok());
  prueba::Cliente hablante(a.servidor.direccion(), a.servidor.huella(), "Hablante");
  prueba::Cliente oyente(a.servidor.direccion(), a.servidor.huella(), "Oyente");
  hablante.entrar();
  oyente.entrar();
  const auto puente_a = std::make_shared<ventrik::cliente::PuenteVoz>();
  const auto puente_b = std::make_shared<ventrik::cliente::PuenteVoz>();
  hablante.ordenar(EntrarACanal{ventrik::servidor::kCanalGeneral});
  oyente.ordenar(EntrarACanal{ventrik::servidor::kCanalGeneral});
  REQUIRE(hablante.esperar<UsuarioCambioCanal>(
      [](const UsuarioCambioCanal& c) { return c.canal == ventrik::servidor::kCanalGeneral; }));
  REQUIRE(oyente.esperar<UsuarioCambioCanal>(
      [](const UsuarioCambioCanal& c) { return c.canal == ventrik::servidor::kCanalGeneral; }));
  hablante.voz(puente_a);
  oyente.voz(puente_b);
  REQUIRE(prueba::esperar_que(
      [&] {
        return puente_a->estado == ventrik::cliente::EstadoVoz::lista &&
               puente_b->estado == ventrik::cliente::EstadoVoz::lista;
      },
      10s));
  const auto medir = [&](std::chrono::milliseconds ventana) {
    long long suma = 0;
    long long peor = 0;
    int n = 0;
    const auto hasta = std::chrono::steady_clock::now() + ventana;
    while (std::chrono::steady_clock::now() < hasta) {
      const auto t0 = std::chrono::steady_clock::now();
      prueba::hablar(*puente_a);
      if (prueba::escuchar(*puente_b, 500ms)) {
        const long long d =
            std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count();
        suma += d;
        peor = std::max(peor, d);
        ++n;
      }
      std::this_thread::sleep_for(20ms);
    }
    return std::make_pair(n > 0 ? suma / n : -1, peor);
  };
  const auto sin_archivo = medir(3s);
  prueba::Cliente sube(a.servidor.direccion(), a.servidor.huella(), "Sube");
  sube.entrar();
  REQUIRE(sube.esperar<PoliticaDeArchivos>());
  ConexionDeArchivosDePrueba conexion(a.servidor, prueba::pedir_pase(sube));
  REQUIRE(conexion.abierta());
  const std::vector<std::uint8_t> datos = prueba::contenido_de_prueba(200ull * 1024 * 1024, 42);
  std::atomic<bool> termino_subida{false};
  std::thread subidor([&] {
    const auto subida = prueba::subir(conexion, 1, a.canal, "grande.bin", datos);
    termino_subida = subida.terminada.has_value();
  });
  const auto con_archivo = medir(5s);
  subidor.join();
  MESSAGE("voz sin archivo: " << sin_archivo.first << " ms prom, " << sin_archivo.second << " ms peor");
  MESSAGE("voz con 200 MB subiendo: " << con_archivo.first << " ms prom, " << con_archivo.second << " ms peor; subida "
                                      << (termino_subida.load() ? "OK" : "no terminó"));
  CHECK(sin_archivo.first >= 0);
  CHECK(con_archivo.first >= 0);
  CHECK(con_archivo.second < 1000);
  CHECK(a.canario_ok());
}

namespace {

namespace red68 = ventrik::red;
constexpr std::uint64_t kNumero68 = 0x6868686868686868ull;

red68::Direccion ip_atacante(unsigned b, unsigned c) { return {0x7F000000u | (b << 16) | (c << 8) | 1u, 0}; }

long long ms_desde(prueba::Reloj::time_point t0) {
  return std::chrono::duration_cast<std::chrono::milliseconds>(prueba::Reloj::now() - t0).count();
}

std::wstring exe_del_relay_68() {
  const std::wstring servidor = variable(L"VENTRIK_SERVIDOR");
  const auto barra = servidor.find_last_of(L"\\/");
  if (barra == std::wstring::npos) return {};
  const std::wstring exe = servidor.substr(0, barra) + L"\\ventrik_relay.exe";
  return GetFileAttributesW(exe.c_str()) == INVALID_FILE_ATTRIBUTES ? std::wstring{} : exe;
}

class RelayExterno {
 public:
  RelayExterno(const std::wstring& exe, const std::wstring& carpeta, const std::vector<std::wstring>& extra = {})
      : carpeta_(carpeta), puerto_(prueba::puerto_libre()) {
    auto cargada = ventrik::cifrado::cargar_o_crear_identidad(carpeta, std::nullopt, false);
    REQUIRE(cargada.identidad);
    huella_.emplace(cargada.identidad->huella());
    std::vector<std::wstring> argumentos{L"--carpeta", carpeta, L"--puerto", std::to_wstring(puerto_)};
    argumentos.insert(argumentos.end(), extra.begin(), extra.end());
    const std::wstring salida = carpeta + L"\\salida.txt";
    proceso_ = std::make_unique<prueba::Proceso>(exe, argumentos, salida);
    const std::string salir(ventrik::texto(ventrik::idioma_de_windows(), ventrik::Clave::relay_salir));
    REQUIRE(prueba::esperar_que(
        [&] { return !proceso_->vivo() || prueba::leer_todo(salida).find(salir) != std::string::npos; }, 20s));
    REQUIRE(proceso_->vivo());
  }
  ~RelayExterno() {
    const HANDLE evento = OpenEventW(EVENT_MODIFY_STATE, FALSE, ventrik::protocolo::evento_de(carpeta_).c_str());
    if (evento != nullptr) {
      SetEvent(evento);
      CloseHandle(evento);
    }
    proceso_->esperar_salida(10s);
  }
  RelayExterno(const RelayExterno&) = delete;
  RelayExterno& operator=(const RelayExterno&) = delete;
  std::uint16_t puerto() const { return puerto_; }
  const ventrik::cifrado::Huella& huella() const { return *huella_; }
  const prueba::Proceso& proceso() const { return *proceso_; }
  std::string registro() const { return prueba::leer_todo(carpeta_ + ventrik::protocolo::kArchivoRegistro); }

 private:
  std::wstring carpeta_;
  std::uint16_t puerto_;
  std::optional<ventrik::cifrado::Huella> huella_;
  std::unique_ptr<prueba::Proceso> proceso_;
};

struct Puente68 {
  Pase32 pase{};
  std::unique_ptr<prueba::PuntaTls> programa;
  std::unique_ptr<prueba::PuntaTls> servidor;
};

struct Voz68 {
  int enviados = 0;
  int llegados = 0;
  long long suma = 0;
  long long peor = 0;
  long long promedio() const { return llegados > 0 ? suma / llegados : -1; }
};

bool abrir_voz_con(const red68::Socket& udp, std::uint16_t puerto, const std::array<std::uint8_t, kBytesValorDeSaludo>& testigo) {
  if (!red68::enviar_a(udp, {prueba::kLocal, puerto}, armar_control_udp({TipoDeControlUdp::testigo, testigo}))) return false;
  const auto llego = prueba::recibir_udp(udp);
  const auto ida = llego ? leer_control_udp(*llego) : std::nullopt;
  if (!ida || ida->tipo != TipoDeControlUdp::ida_y_vuelta) return false;
  return red68::enviar_a(udp, {prueba::kLocal, puerto}, armar_control_udp({TipoDeControlUdp::eco, ida->valor}));
}

class ServidorDeRelay68 {
 public:
  ServidorDeRelay68(std::uint16_t puerto, const ventrik::cifrado::Huella& huella_relay)
      : identidad_(prueba::identidad_nueva()), puerto_(puerto), canal_(puerto, huella_relay) {
    const auto desafio = canal_.esperar<RelayDesafio>(10s);
    REQUIRE(desafio);
    canal_.mandar(prueba::anotacion(identidad_, huella_relay, *desafio));
    REQUIRE(canal_.esperar<RelayAnotado>());
    const auto testigo = canal_.esperar<RelayTestigo>();
    REQUIRE(testigo);
    testigo_ = testigo->testigo;
    udp_ = red68::abrir_udp({prueba::kLocal, 0});
    REQUIRE(abrir_voz_con(udp_, puerto_, testigo_));
  }
  const ventrik::cifrado::Huella& huella() const { return identidad_.huella(); }
  const std::array<std::uint8_t, kBytesValorDeSaludo>& testigo() const { return testigo_; }
  const red68::Socket& udp() const { return udp_; }
  const red68::Socket& programa_udp() const { return programa_udp_; }

  std::optional<Puente68> abrir_puente(std::chrono::milliseconds plazo = 3s) {
    auto socket = red68::conectar({prueba::kLocal, puerto_}, 2000ms, nullptr, nullptr);
    if (!socket.valido() || !prueba::mandar_crudo(socket, armar_saludo({ClaseDeSaludo::puente, huella().bytes()}))) {
      return std::nullopt;
    }
    std::optional<RelayPersonaNueva> persona;
    for (const auto hasta = prueba::Reloj::now() + plazo; !persona && prueba::Reloj::now() < hasta;) {
      auto otra = canal_.esperar<RelayPersonaNueva>(100ms);
      if (otra && red68::misma_ip(otra->ip, {prueba::kLocal, 0})) persona = std::move(otra);
    }
    if (!persona) return std::nullopt;
    auto datos = red68::conectar({prueba::kLocal, puerto_}, 2000ms, nullptr, nullptr);
    if (!datos.valido() || !prueba::mandar_crudo(datos, armar_saludo({ClaseDeSaludo::datos, persona->pase}))) {
      return std::nullopt;
    }
    Puente68 puente;
    puente.pase = persona->pase;
    puente.servidor = std::make_unique<prueba::PuntaTls>(std::move(datos), ventrik::cifrado::ConfigTls::para_servidor(identidad_));
    puente.programa = std::make_unique<prueba::PuntaTls>(std::move(socket), ventrik::cifrado::ConfigTls::para_programa());
    if (!puente.servidor->valida() || !puente.programa->valida()) return std::nullopt;
    puente.programa->tls().exigir_huella(huella());
    if (!prueba::apretar_las_dos(*puente.programa, *puente.servidor)) return std::nullopt;
    RelayAdmitida admitida;
    admitida.pase = puente.pase;
    canal_.mandar(admitida);
    if (!canal_.sincronizar()) return std::nullopt;
    return puente;
  }

  std::optional<Puente68> abrir_puente_antes_de(std::chrono::milliseconds plazo) {
    for (const auto hasta = prueba::Reloj::now() + plazo; prueba::Reloj::now() < hasta;) {
      if (auto puente = abrir_puente(1s)) return puente;
      std::this_thread::sleep_for(250ms);
    }
    return std::nullopt;
  }

  bool alta_de_voz(const Puente68& puente) {
    RelayAltaDeVoz alta;
    alta.pase = puente.pase;
    alta.numero = kNumero68;
    canal_.mandar(alta);
    if (!canal_.sincronizar()) return false;
    programa_udp_ = red68::abrir_udp({prueba::kLocal, 0});
    const auto ida = prueba::voz_con_numero(kNumero68, 0x11);
    for (int vuelta = 0; vuelta < 30; ++vuelta) {
      red68::enviar_a(programa_udp_, {prueba::kLocal, puerto_}, ida);
      if (const auto llego = prueba::recibir_udp(udp_, 100ms)) {
        if (*llego == ida) return true;
      }
    }
    return false;
  }

  static std::optional<long long> ping(Puente68& puente) {
    const std::vector<std::uint8_t> eco{'p', 'i', 'n', 'g'};
    const auto t0 = prueba::Reloj::now();
    if (prueba::pasar(*puente.programa, *puente.servidor, eco, true, 3s) != eco) return std::nullopt;
    return ms_desde(t0);
  }

  Voz68 medir_voz(std::chrono::milliseconds ventana) {
    Voz68 voz;
    std::array<std::optional<prueba::Reloj::time_point>, 256> salidas{};
    std::array<std::uint8_t, 2048> buffer{};
    const auto drenar = [&] {
      while (const auto llego = red68::recibir_de(udp_, buffer)) {
        if (llego->largo != 61) continue;
        auto& salida = salidas[buffer[60]];
        if (!salida) continue;
        const long long demora = ms_desde(*salida);
        salida.reset();
        ++voz.llegados;
        voz.suma += demora;
        voz.peor = std::max(voz.peor, demora);
      }
    };
    for (const auto hasta = prueba::Reloj::now() + ventana; prueba::Reloj::now() < hasta;) {
      const auto indice = static_cast<std::uint8_t>(voz.enviados++);
      salidas[indice] = prueba::Reloj::now();
      red68::enviar_a(programa_udp_, {prueba::kLocal, puerto_}, prueba::voz_con_numero(kNumero68, indice));
      for (const auto paso = prueba::Reloj::now() + 20ms; prueba::Reloj::now() < paso;) {
        drenar();
        red68::esperar(udp_, true, false, 2ms);
      }
    }
    for (const auto hasta = prueba::Reloj::now() + 500ms; prueba::Reloj::now() < hasta;) {
      drenar();
      red68::esperar(udp_, true, false, 10ms);
    }
    return voz;
  }

  int contar_personas(std::chrono::milliseconds plazo) {
    int cuantas = 0;
    for (const auto hasta = prueba::Reloj::now() + plazo; prueba::Reloj::now() < hasta;) {
      if (canal_.esperar<RelayPersonaNueva>(50ms)) ++cuantas;
    }
    return cuantas;
  }

 private:
  ventrik::cifrado::IdentidadServidor identidad_;
  std::uint16_t puerto_;
  prueba::CanalDeRelay canal_;
  std::array<std::uint8_t, kBytesValorDeSaludo> testigo_{};
  red68::Socket udp_;
  red68::Socket programa_udp_;
};

struct Trafico {
  long long enviados = 0;
  long long bytes_enviados = 0;
  long long recibidos = 0;
  long long bytes_recibidos = 0;
  long long mayor = 0;
};

using Armar68 = std::function<std::vector<std::uint8_t>(std::mt19937_64&, unsigned)>;
using Mirar68 = std::function<void(gsl::span<const std::uint8_t>)>;

Trafico inundar(const std::vector<red68::Socket>& sockets, const red68::Direccion& destino, std::chrono::milliseconds duracion,
                std::chrono::milliseconds pausa, const Armar68& armar, const Mirar68& mirar = {}) {
  Trafico trafico;
  std::mt19937_64 azar(0x68);
  std::array<std::uint8_t, 2048> buffer{};
  const auto drenar = [&] {
    for (const auto& socket : sockets) {
      while (const auto llego = red68::recibir_de(socket, buffer)) {
        ++trafico.recibidos;
        trafico.bytes_recibidos += static_cast<long long>(llego->largo);
        trafico.mayor = std::max(trafico.mayor, static_cast<long long>(llego->largo));
        if (mirar) mirar(gsl::span<const std::uint8_t>(buffer.data(), llego->largo));
      }
    }
  };
  unsigned i = 0;
  for (const auto hasta = prueba::Reloj::now() + duracion; prueba::Reloj::now() < hasta;) {
    for (const auto& socket : sockets) {
      const auto datos = armar(azar, i++);
      if (red68::enviar_a(socket, destino, datos)) {
        ++trafico.enviados;
        trafico.bytes_enviados += static_cast<long long>(datos.size());
      }
    }
    drenar();
    std::this_thread::sleep_for(pausa);
  }
  for (const auto hasta = prueba::Reloj::now() + 300ms; prueba::Reloj::now() < hasta;) {
    drenar();
    std::this_thread::sleep_for(10ms);
  }
  return trafico;
}

std::vector<std::uint8_t> udp_de_mentira(std::mt19937_64& azar, unsigned i) {
  std::vector<std::uint8_t> salida;
  ControlUdp control;
  control.tipo = static_cast<TipoDeControlUdp>(1 + azar() % 5);
  for (auto& b : control.valor) b = static_cast<std::uint8_t>(azar());
  switch (i % 4) {
    case 0: {
      std::vector<std::uint8_t> resto(53, static_cast<std::uint8_t>(azar()));
      resto[0] = 23;
      resto[1] = 0xFE;
      resto[2] = 0xFD;
      ventrik::protocolo::poner_numero(azar(), resto, salida);
      return salida;
    }
    case 1:
      return armar_control_udp(control);
    case 2:
      return armar_control_de_voz(azar(), control);
    default:
      salida.resize(1 + azar() % 1400);
      for (auto& b : salida) b = static_cast<std::uint8_t>(azar());
      return salida;
  }
}

std::vector<red68::Socket> sockets_udp(unsigned cuantos, unsigned b, unsigned c) {
  std::vector<red68::Socket> sockets;
  for (unsigned i = 0; i < cuantos; ++i) {
    sockets.push_back(red68::abrir_udp(ip_atacante(b + i, c)));
    REQUIRE(sockets.back().valido());
  }
  return sockets;
}

enum class Lectura { nada, datos, cortado };

Lectura leer_algo(const red68::Socket& socket, std::uint64_t& bytes) {
  std::array<char, 4096> buffer{};
  const int leido = recv(static_cast<SOCKET>(socket.get()), buffer.data(), static_cast<int>(buffer.size()), 0);
  if (leido > 0) {
    bytes += static_cast<std::uint64_t>(leido);
    return Lectura::datos;
  }
  return leido == 0 || WSAGetLastError() != WSAEWOULDBLOCK ? Lectura::cortado : Lectura::nada;
}

std::string en_hexa(gsl::span<const std::uint8_t> bytes, const char* cifras) {
  std::string texto;
  for (const auto b : bytes) {
    texto += cifras[b >> 4];
    texto += cifras[b & 15];
  }
  return texto;
}

struct RelayConCanario {
  RelayExterno relay;
  ServidorDeRelay68 canario;
  std::optional<Puente68> puente;

  RelayConCanario(const std::wstring& exe, const std::wstring& sufijo, const std::vector<std::wstring>& extra = {})
      : relay(exe, armar_carpeta(sufijo), extra), canario(relay.puerto(), relay.huella()) {
    puente = canario.abrir_puente();
    REQUIRE(puente);
    REQUIRE(canario.alta_de_voz(*puente));
    REQUIRE(ServidorDeRelay68::ping(*puente));
  }
  bool ping_ok() { return ServidorDeRelay68::ping(*puente).has_value() && relay.proceso().vivo(); }
};

}

TEST_CASE("estres: relay puentes a medias no tapan al servidor para siempre" * doctest::skip()) {
  const std::wstring exe = exe_del_relay_68();
  if (exe.empty()) {
    MESSAGE("sin ventrik_relay.exe al lado del servidor");
    return;
  }
  RelayConCanario r(exe, L"medias");
  const std::size_t memoria = r.relay.proceso().memoria_kb();
  const std::uint32_t manijas = r.relay.proceso().manijas();
  std::vector<red68::Socket> atacantes;
  for (unsigned i = 0; i < 40; ++i) {
    const auto origen = ip_atacante(10 + i, 1);
    auto socket = red68::conectar({prueba::kLocal, r.relay.puerto()}, 1000ms, nullptr, &origen);
    if (socket.valido() && prueba::mandar_crudo(socket, armar_saludo({ClaseDeSaludo::puente, r.canario.huella().bytes()}))) {
      atacantes.push_back(std::move(socket));
    }
  }
  const int personas = r.canario.contar_personas(2s);
  MESSAGE("puentes a medias: " << atacantes.size() << " abiertos, " << personas << " avisos al servidor en 2 s");
  CHECK(personas <= 4);
  CHECK(r.ping_ok());
  const bool durante = r.canario.abrir_puente(2s).has_value();
  MESSAGE("puente legitimo durante el ataque: " << (durante ? "si" : "no"));
  std::uint64_t devueltos = 0;
  for (const auto& socket : atacantes) leer_algo(socket, devueltos);
  atacantes.clear();
  const auto t0 = prueba::Reloj::now();
  const bool despues = r.canario.abrir_puente_antes_de(13s).has_value();
  MESSAGE("puente legitimo despues del ataque: " << (despues ? "si" : "no") << " en " << ms_desde(t0) << " ms");
  CHECK(despues);
  CHECK(devueltos == 0);
  CHECK(r.ping_ok());
  MESSAGE("relay: " << memoria / 1024 << " -> " << r.relay.proceso().memoria_kb() / 1024 << " MB, " << manijas << " -> "
                    << r.relay.proceso().manijas() << " manijas");
  CHECK(r.relay.proceso().manijas() < manijas + 200);
}

TEST_CASE("estres: relay con los puentes a medias llenos, quien reintenta no queda bloqueado" * doctest::skip()) {
  auto opciones = prueba::opciones_de_relay_de_prueba();
  const ventrik::relay::OpcionesRelay por_defecto;
  opciones.proteccion = por_defecto.proteccion;
  opciones.medias_por_ip = por_defecto.medias_por_ip;
  opciones.medias_por_servidor = por_defecto.medias_por_servidor;
  opciones.vence_pase = 4s;
  prueba::RelayDePrueba relay(opciones);
  ServidorDeRelay68 servidor(relay.puerto(), relay.huella());
  std::vector<red68::Socket> atacantes;
  for (unsigned i = 0; i < por_defecto.medias_por_servidor; ++i) {
    const auto origen = ip_atacante(10 + i, 1);
    auto socket = red68::conectar({prueba::kLocal, relay.puerto()}, 1000ms, nullptr, &origen);
    REQUIRE(socket.valido());
    REQUIRE(prueba::mandar_crudo(socket, armar_saludo({ClaseDeSaludo::puente, servidor.huella().bytes()})));
    atacantes.push_back(std::move(socket));
  }
  CHECK(servidor.contar_personas(1s) == static_cast<int>(por_defecto.medias_por_servidor));
  CHECK_FALSE(servidor.abrir_puente(200ms));
  int entraron = 0;
  for (int i = 0; i < 2 * por_defecto.proteccion.fallas_para_bloquear; ++i) entraron += servidor.abrir_puente(200ms) ? 1 : 0;
  MESSAGE("reintentos que entraron mientras vencian los lugares del atacante: " << entraron);
  atacantes.clear();
  std::this_thread::sleep_for(opciones.vence_pase);
  CHECK(servidor.abrir_puente_antes_de(5s).has_value());
  CHECK_FALSE(relay.registro_tiene(ventrik::texto(ventrik::idioma_de_windows(), ventrik::Clave::relay_evento_bloqueada)));
}

TEST_CASE("estres: relay saludos eternos se cortan y el canario sigue" * doctest::skip()) {
  const std::wstring exe = exe_del_relay_68();
  if (exe.empty()) {
    MESSAGE("sin ventrik_relay.exe al lado del servidor");
    return;
  }
  RelayConCanario r(exe, L"eternos");
  const std::uint32_t manijas = r.relay.proceso().manijas();
  std::vector<red68::Socket> atacantes;
  for (unsigned i = 0; i < 20; ++i) {
    for (unsigned j = 0; j < 8; ++j) {
      const auto origen = ip_atacante(60 + i, 1);
      auto socket = red68::conectar({prueba::kLocal, r.relay.puerto()}, 1000ms, nullptr, &origen);
      const std::array<std::uint8_t, 1> primero{static_cast<std::uint8_t>(j % 2 == 0 ? 0xB1 : 0xB2)};
      if (socket.valido() && prueba::mandar_crudo(socket, primero)) atacantes.push_back(std::move(socket));
    }
  }
  const auto t0 = prueba::Reloj::now();
  std::vector<bool> cortado(atacantes.size(), false);
  std::uint64_t devueltos = 0;
  int pings_malos = 0;
  long long ultimo_corte = 0;
  bool durante = false;
  bool probado = false;
  while (ms_desde(t0) < 20000 && std::count(cortado.begin(), cortado.end(), false) > 0) {
    const std::array<std::uint8_t, 1> otro{0};
    for (std::size_t i = 0; i < atacantes.size(); ++i) {
      if (cortado[i]) continue;
      if (leer_algo(atacantes[i], devueltos) == Lectura::cortado || !prueba::mandar_crudo(atacantes[i], otro)) {
        cortado[i] = true;
        ultimo_corte = ms_desde(t0);
      }
    }
    if (!r.ping_ok()) ++pings_malos;
    if (!probado && ms_desde(t0) > 1000) {
      probado = true;
      durante = r.canario.abrir_puente(2s).has_value();
    }
    std::this_thread::sleep_for(500ms);
  }
  const auto sin_cortar = std::count(cortado.begin(), cortado.end(), false);
  MESSAGE("saludos eternos: " << atacantes.size() << " conexiones, el ultimo corte a los " << ultimo_corte
                              << " ms, sin cortar " << sin_cortar << ", pings perdidos " << pings_malos
                              << ", puente legitimo durante: " << (durante ? "si" : "no"));
  CHECK(sin_cortar == 0);
  CHECK(devueltos == 0);
  CHECK(pings_malos == 0);
  atacantes.clear();
  CHECK(r.canario.abrir_puente_antes_de(10s).has_value());
  CHECK(r.ping_ok());
  CHECK(r.relay.proceso().manijas() < manijas + 200);
}

TEST_CASE("estres: relay pases inventados no abren nada ni quedan en el registro" * doctest::skip()) {
  const std::wstring exe = exe_del_relay_68();
  if (exe.empty()) {
    MESSAGE("sin ventrik_relay.exe al lado del servidor");
    return;
  }
  RelayConCanario r(exe, L"pases");
  std::mt19937_64 azar(0x6868);
  std::vector<std::string> hexas;
  std::uint64_t devueltos = 0;
  int cortados = 0;
  int intentos = 0;
  for (unsigned i = 0; i < 20; ++i) {
    for (unsigned j = 0; j < 3; ++j) {
      Pase32 pase{};
      for (auto& b : pase) b = static_cast<std::uint8_t>(azar());
      hexas.push_back(en_hexa(pase, "0123456789abcdef"));
      hexas.push_back(en_hexa(pase, "0123456789ABCDEF"));
      const auto origen = ip_atacante(100 + i, 1);
      auto socket = red68::conectar({prueba::kLocal, r.relay.puerto()}, 1000ms, nullptr, &origen);
      if (!socket.valido() || !prueba::mandar_crudo(socket, armar_saludo({ClaseDeSaludo::datos, pase}))) continue;
      ++intentos;
      for (const auto hasta = prueba::Reloj::now() + 3s; prueba::Reloj::now() < hasta;) {
        red68::esperar(socket, true, false, 20ms);
        const auto lectura = leer_algo(socket, devueltos);
        if (lectura == Lectura::cortado) {
          ++cortados;
          break;
        }
      }
    }
  }
  MESSAGE("pases inventados: " << intentos << " intentos, " << cortados << " cortados, " << devueltos << " bytes devueltos");
  CHECK(cortados == intentos);
  CHECK(devueltos == 0);
  CHECK(r.ping_ok());
  const std::string registro = r.relay.registro();
  for (const auto& hexa : hexas) CHECK(registro.find(hexa.substr(0, 16)) == std::string::npos);
}

TEST_CASE("estres: relay una lluvia de UDP de IP falsas no amplifica ni corta la voz" * doctest::skip()) {
  const std::wstring exe = exe_del_relay_68();
  if (exe.empty()) {
    MESSAGE("sin ventrik_relay.exe al lado del servidor");
    return;
  }
  RelayConCanario r(exe, L"udp");
  const Voz68 antes = r.canario.medir_voz(2s);
  const auto atacantes = sockets_udp(30, 150, 1);
  Trafico trafico;
  std::thread lluvia([&] { trafico = inundar(atacantes, {prueba::kLocal, r.relay.puerto()}, 4s, 1ms, udp_de_mentira); });
  const Voz68 durante = r.canario.medir_voz(4s);
  lluvia.join();
  MESSAGE("voz por el relay antes: " << antes.llegados << "/" << antes.enviados << ", " << antes.promedio() << " ms prom, "
                                     << antes.peor << " ms peor");
  MESSAGE("voz con la lluvia: " << durante.llegados << "/" << durante.enviados << ", " << durante.promedio() << " ms prom, "
                                << durante.peor << " ms peor");
  MESSAGE("lluvia: " << trafico.enviados << " paquetes (" << trafico.bytes_enviados << " B), volvieron " << trafico.recibidos
                     << " (" << trafico.bytes_recibidos << " B, el mayor " << trafico.mayor << " B)");
  CHECK(trafico.bytes_recibidos <= trafico.bytes_enviados);
  CHECK(antes.llegados * 10 >= antes.enviados * 9);
  CHECK(durante.llegados * 10 >= durante.enviados * 9);
  CHECK(r.ping_ok());
}

TEST_CASE("estres: relay servidores falsos no lo llenan sin pagar trabajo" * doctest::skip()) {
  const std::wstring exe = exe_del_relay_68();
  if (exe.empty()) {
    MESSAGE("sin ventrik_relay.exe al lado del servidor");
    return;
  }
  RelayConCanario r(exe, L"falsos", {L"--servidores", L"8"});
  std::vector<std::unique_ptr<prueba::CanalDeRelay>> canales;
  int anotados = 0;
  int de_la_misma = 0;
  int negados = 0;
  unsigned dificultad = 0;
  for (unsigned i = 0; i < 15; ++i) {
    const auto origen = i < 12 ? ip_atacante(170 + i, 1) : ip_atacante(200, 1);
    auto canal = std::make_unique<prueba::CanalDeRelay>(r.relay.puerto(), r.relay.huella(), &origen);
    const auto desafio = canal->esperar<RelayDesafio>(3s);
    if (!desafio) {
      ++negados;
      continue;
    }
    dificultad = std::max<unsigned>(dificultad, desafio->dificultad);
    if (desafio->dificultad > 22) {
      ++negados;
      continue;
    }
    canal->mandar(prueba::anotacion(prueba::identidad_nueva(), r.relay.huella(), *desafio));
    if (canal->esperar<RelayAnotado>(3s)) {
      ++anotados;
      if (i >= 12) ++de_la_misma;
      canales.push_back(std::move(canal));
    } else {
      ++negados;
    }
  }
  MESSAGE("servidores falsos: " << anotados << " anotados, " << de_la_misma << " desde la misma IP, " << negados
                                << " negados, dificultad mayor " << dificultad);
  CHECK(anotados <= 7);
  CHECK(de_la_misma <= 2);
  CHECK(dificultad > 18);
  CHECK(r.ping_ok());
  CHECK(r.canario.abrir_puente(3s).has_value());
}


TEST_CASE("La voz del relay solo toma el testigo desde la IP del servidor") {
  using ventrik::protocolo::TipoDeControlUdp;
  using namespace std::chrono_literals;
  const auto t0 = ventrik::relay::Reloj::now();
  const red68::Direccion servidor{0x0A000001u, 5000};
  const red68::Direccion mismo_nat{0x0A000001u, 6000};
  const red68::Direccion ladron{0x0A000002u, 5000};
  std::array<std::uint8_t, 32> testigo{};
  testigo.fill(7);
  const auto control = [](TipoDeControlUdp tipo, const std::array<std::uint8_t, 32>& valor) {
    ventrik::protocolo::ControlUdp c;
    c.tipo = tipo;
    c.valor = valor;
    return ventrik::protocolo::armar_control_udp(c);
  };
  const auto ida_de = [](const ventrik::relay::Reenvio& r) {
    std::array<std::uint8_t, 32> v{};
    REQUIRE(r.datos.size() == 41);
    std::copy(r.datos.begin() + 9, r.datos.end(), v.begin());
    return v;
  };
  ventrik::relay::VozDelRelay voz;
  voz.servidor_nuevo(1, testigo, servidor);
  CHECK_FALSE(voz.recibir(ladron, control(TipoDeControlUdp::testigo, testigo), t0).destino);
  const auto ida = voz.recibir(mismo_nat, control(TipoDeControlUdp::testigo, testigo), t0);
  REQUIRE(ida.destino);
  CHECK(*ida.destino == mismo_nat);
  const auto valor = ida_de(ida);
  voz.recibir(ladron, control(TipoDeControlUdp::eco, valor), t0);
  CHECK_FALSE(voz.camino_de(1));
  voz.recibir(mismo_nat, control(TipoDeControlUdp::eco, valor), t0);
  REQUIRE(voz.camino_de(1));
  CHECK(*voz.camino_de(1) == mismo_nat);
  CHECK_FALSE(voz.recibir(ladron, control(TipoDeControlUdp::testigo, testigo), t0 + 20s).destino);
  CHECK(*voz.camino_de(1) == mismo_nat);
  voz.servidor_nuevo(1, testigo, ladron);
  const auto ida_nueva = voz.recibir(ladron, control(TipoDeControlUdp::testigo, testigo), t0 + 21s);
  REQUIRE(ida_nueva.destino);
  voz.recibir(ladron, control(TipoDeControlUdp::eco, ida_de(ida_nueva)), t0 + 21s);
  REQUIRE(voz.camino_de(1));
  CHECK(*voz.camino_de(1) == ladron);
  ventrik::relay::VozDelRelay sin_ip;
  sin_ip.servidor_nuevo(2, testigo);
  CHECK(sin_ip.recibir(ladron, control(TipoDeControlUdp::testigo, testigo), t0).destino);
}

TEST_CASE("estres: relay un testigo robado desde otra IP no se lleva la voz" * doctest::skip()) {
  prueba::RelayDePrueba relay;
  ServidorDeRelay68 servidor(relay.puerto(), relay.huella());
  auto puente = servidor.abrir_puente();
  REQUIRE(puente);
  REQUIRE(servidor.alta_de_voz(*puente));
  const auto ladron = red68::abrir_udp(ip_atacante(40, 1));
  REQUIRE(ladron.valido());
  const bool robo = abrir_voz_con(ladron, relay.puerto(), servidor.testigo());
  MESSAGE("el ladron completo el ida y vuelta: " << (robo ? "si" : "no"));
  std::this_thread::sleep_for(300ms);
  int al_ladron = 0;
  int al_servidor = 0;
  for (int i = 0; i < 10; ++i) {
    REQUIRE(red68::enviar_a(servidor.programa_udp(), {prueba::kLocal, relay.puerto()},
                            prueba::voz_con_numero(kNumero68, static_cast<std::uint8_t>(0x40 + i))));
    if (const auto llego = prueba::recibir_udp(ladron, 100ms)) al_ladron += llego->size() == 61 ? 1 : 0;
    while (const auto llego = prueba::recibir_udp(servidor.udp(), 50ms)) al_servidor += llego->size() == 61 ? 1 : 0;
  }
  MESSAGE("voz al ladron: " << al_ladron << ", al servidor: " << al_servidor);
  CHECK(al_ladron == 0);
  CHECK(al_servidor >= 8);
}

TEST_CASE("estres: relay miles de busquedas de codigos inventados no encuentran nada ni frenan a quien busca bien" * doctest::skip()) {
  using ventrik::protocolo::MotivoRelay;
  auto opciones = prueba::opciones_de_relay_de_prueba();
  const ventrik::relay::OpcionesRelay por_defecto;
  opciones.busquedas_por_minuto_por_ip = por_defecto.busquedas_por_minuto_por_ip;
  prueba::RelayDePrueba relay(opciones);
  prueba::ServidorFalso servidor(relay.puerto(), relay.huella());
  REQUIRE(servidor.anotarse());
  ventrik::protocolo::RelayAnotarCodigo codigo;
  codigo.huella_lenta.fill(0x5C);
  REQUIRE(servidor.pedir(codigo));
  std::mt19937 azar(68);
  std::array<int, 256> por_motivo{};
  int hallados = 0;
  const auto atacar = [&](prueba::CanalDeRelay& canal, int veces) {
    std::array<int, 256> propio{};
    for (int hechas = 0; hechas < veces;) {
      for (int i = 0; i < 50 && hechas < veces; ++i, ++hechas) {
        ventrik::protocolo::RelayBuscarCodigo buscar;
        for (auto& b : buscar.huella_lenta) b = static_cast<std::uint8_t>(azar());
        canal.mandar(buscar);
      }
      while (const auto negado = canal.esperar<ventrik::protocolo::RelayNegado>(300ms))
        ++propio[static_cast<std::size_t>(negado->motivo)];
    }
    while (canal.esperar<ventrik::protocolo::RelayCodigo>(0ms)) ++hallados;
    for (std::size_t m = 0; m < propio.size(); ++m) por_motivo[m] += propio[m];
    return propio[static_cast<std::size_t>(MotivoRelay::no_esta)];
  };
  const auto origen = ip_atacante(50, 1);
  prueba::CanalDeRelay uno(relay.puerto(), relay.huella(), &origen);
  const int buscadas_uno = atacar(uno, 2000);
  int peor_ip = buscadas_uno;
  for (unsigned i = 0; i < 48; ++i) {
    const auto otra = ip_atacante(60 + i, 1);
    prueba::CanalDeRelay canal(relay.puerto(), relay.huella(), &otra);
    peor_ip = std::max(peor_ip, atacar(canal, 20));
  }
  int respuestas = hallados;
  for (const int v : por_motivo) respuestas += v;
  const int rapido = por_motivo[static_cast<std::size_t>(MotivoRelay::demasiado_rapido)];
  const int no_esta = por_motivo[static_cast<std::size_t>(MotivoRelay::no_esta)];
  MESSAGE("busquedas 2960, respuestas " << respuestas << ", no_esta " << no_esta << ", demasiado_rapido " << rapido
                                         << ", hallados " << hallados << ", una IP busco de verdad " << buscadas_uno
                                         << ", peor IP " << peor_ip);
  CHECK(hallados == 0);
  CHECK(respuestas <= 2960);
  CHECK(peor_ip <= static_cast<int>(por_defecto.busquedas_por_minuto_por_ip) + 2);
  CHECK(servidor.canal().sincronizar());
  prueba::CanalDeRelay programa(relay.puerto(), relay.huella());
  ventrik::protocolo::RelayBuscarCodigo buscar;
  buscar.huella_lenta = codigo.huella_lenta;
  const auto desde = std::chrono::steady_clock::now();
  programa.mandar(buscar);
  const auto hallado = programa.esperar<ventrik::protocolo::RelayCodigo>(2s);
  REQUIRE(hallado);
  CHECK(hallado->huella_servidor == servidor.huella().bytes());
  MESSAGE("quien busca bien tardo " << std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - desde).count() << " ms");
}

TEST_CASE("estres: relay pruebas de puerto en masa respetan los topes y no pegan a terceros" * doctest::skip()) {
  auto opciones = prueba::opciones_de_relay_de_prueba();
  const ventrik::relay::OpcionesRelay por_defecto;
  opciones.pruebas_a_la_vez = por_defecto.pruebas_a_la_vez;
  opciones.pruebas_por_hora_por_ip = por_defecto.pruebas_por_hora_por_ip;
  opciones.pruebas_por_hora_total = por_defecto.pruebas_por_hora_total;
  prueba::RelayDePrueba relay(opciones);
  const std::uint16_t puerto = prueba::puerto_libre();
  const auto victima = ip_atacante(232, 1);
  const auto sonda = ip_atacante(230, 1);
  auto escucha_sonda = red68::escuchar({sonda.ipv4, puerto});
  auto escucha_victima = red68::escuchar({victima.ipv4, puerto});
  auto udp_sonda = red68::abrir_udp({sonda.ipv4, puerto});
  auto udp_victima = red68::abrir_udp({victima.ipv4, puerto});
  REQUIRE((escucha_sonda.valido() && escucha_victima.valido() && udp_sonda.valido() && udp_victima.valido()));
  std::atomic<bool> seguir{true};
  std::atomic<int> tcp_sonda{0};
  std::atomic<int> udp_a_sonda{0};
  std::atomic<int> a_victima{0};
  std::thread contador([&] {
    std::array<std::uint8_t, 2048> buffer{};
    while (seguir) {
      bool fallo = false;
      if (red68::esperar(escucha_sonda, true, false, 0ms) == red68::Espera::lista && red68::aceptar(escucha_sonda, fallo)) ++tcp_sonda;
      if (red68::esperar(escucha_victima, true, false, 0ms) == red68::Espera::lista && red68::aceptar(escucha_victima, fallo)) ++a_victima;
      while (red68::recibir_de(udp_sonda, buffer)) ++udp_a_sonda;
      while (red68::recibir_de(udp_victima, buffer)) ++a_victima;
      std::this_thread::sleep_for(5ms);
    }
  });
  prueba::CanalDeRelay canal_sonda(relay.puerto(), relay.huella(), &sonda);
  RelayPedirPrueba pedido;
  pedido.puerto = puerto;
  canal_sonda.mandar(pedido);
  const bool numero_sonda = canal_sonda.esperar<RelayNumeroDePrueba>().has_value();
  if (numero_sonda) {
    canal_sonda.mandar(RelayProbar{});
    canal_sonda.esperar<RelayResultadoDePrueba>(8s);
  }
  std::vector<std::unique_ptr<prueba::CanalDeRelay>> canales;
  int total = 0;
  int peor_por_ip = 0;
  for (unsigned i = 0; i < 23; ++i) {
    const auto origen = ip_atacante(10 + i, 2);
    auto canal = std::make_unique<prueba::CanalDeRelay>(relay.puerto(), relay.huella(), &origen);
    for (int j = 0; j < 8; ++j) canal->mandar(pedido);
    canal->sincronizar();
    int numeros = 0;
    while (canal->esperar<RelayNumeroDePrueba>(200ms)) ++numeros;
    total += numeros;
    peor_por_ip = std::max(peor_por_ip, numeros);
    canales.push_back(std::move(canal));
  }
  std::this_thread::sleep_for(500ms);
  seguir = false;
  contador.join();
  const int tcp = tcp_sonda.load();
  const int udp = udp_a_sonda.load();
  const int victima_tocada = a_victima.load();
  MESSAGE("pruebas de puerto: sonda con numero " << (numero_sonda ? "si" : "no") << ", tcp " << tcp << ", udp " << udp
                                                 << "; numeros dados " << total << ", peor por IP " << peor_por_ip
                                                 << ", a la victima " << victima_tocada);
  CHECK(numero_sonda);
  CHECK(tcp <= 1);
  CHECK(udp <= 3);
  CHECK(peor_por_ip <= static_cast<int>(por_defecto.pruebas_por_hora_por_ip));
  CHECK(total <= static_cast<int>(por_defecto.pruebas_por_hora_total));
  CHECK(victima_tocada == 0);
}

namespace {

constexpr char kLetras68[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ234567";

struct AtaqueAlServidor {
  ServidorExterno servidor;
  Canario canario;
  prueba::Cliente hablante;
  prueba::Cliente oyente;
  std::shared_ptr<ventrik::cliente::PuenteVoz> puente_a = std::make_shared<ventrik::cliente::PuenteVoz>();
  std::shared_ptr<ventrik::cliente::PuenteVoz> puente_b = std::make_shared<ventrik::cliente::PuenteVoz>();

  explicit AtaqueAlServidor(const std::wstring& sufijo)
      : servidor(variable(L"VENTRIK_SERVIDOR"), armar_carpeta(sufijo)),
        canario(servidor),
        hablante(servidor.direccion(), servidor.huella(), "Hablante"),
        oyente(servidor.direccion(), servidor.huella(), "Oyente") {
    hablante.entrar();
    oyente.entrar();
    hablante.ordenar(EntrarACanal{ventrik::servidor::kCanalGeneral});
    oyente.ordenar(EntrarACanal{ventrik::servidor::kCanalGeneral});
    REQUIRE(hablante.esperar<UsuarioCambioCanal>(
        [](const UsuarioCambioCanal& c) { return c.canal == ventrik::servidor::kCanalGeneral; }));
    REQUIRE(oyente.esperar<UsuarioCambioCanal>(
        [](const UsuarioCambioCanal& c) { return c.canal == ventrik::servidor::kCanalGeneral; }));
    hablante.voz(puente_a);
    oyente.voz(puente_b);
    REQUIRE(prueba::esperar_que(
        [&] {
          return puente_a->estado == ventrik::cliente::EstadoVoz::lista &&
                 puente_b->estado == ventrik::cliente::EstadoVoz::lista;
        },
        10s));
  }

  Voz68 medir_voz(std::chrono::milliseconds ventana) {
    Voz68 voz;
    for (const auto hasta = prueba::Reloj::now() + ventana; prueba::Reloj::now() < hasta;) {
      const auto t0 = prueba::Reloj::now();
      ++voz.enviados;
      prueba::hablar(*puente_a);
      if (prueba::escuchar(*puente_b, 500ms)) {
        const long long demora = ms_desde(t0);
        ++voz.llegados;
        voz.suma += demora;
        voz.peor = std::max(voz.peor, demora);
      }
      std::this_thread::sleep_for(20ms);
    }
    return voz;
  }

  bool canario_ok() { return canario.ida_y_vuelta(5s).has_value() && servidor.proceso().vivo(); }
};

}

TEST_CASE("estres: servidor miles de codigos inventados no entran ni lo traban" * doctest::skip()) {
  AtaqueAlServidor a(L"codigos");
  std::mt19937_64 azar(0x6869);
  int conectados = 0;
  int invalidas = 0;
  int esperar = 0;
  int cortadas = 0;
  int otros = 0;
  std::array<int, 64> por_estado{};
  const auto t0 = prueba::Reloj::now();
  for (unsigned i = 0; i < 300; ++i) {
    auto invitacion = std::make_shared<UsarInvitacion>();
    invitacion->clase = ClaseDeInvitacion::codigo_corto;
    for (auto& letra : invitacion->codigo) letra = static_cast<std::uint8_t>(kLetras68[azar() % 32]);
    auto quien = prueba::presentacion("intruso" + std::to_string(i));
    quien.invitacion = invitacion;
    ventrik::cliente::OpcionesConexion opciones;
    opciones.origen = ip_atacante(10 + i % 230, 3 + i / 230);
    opciones.tiempo_para_conectar = 4s;
    opciones.tiempo_para_saludar = 4s;
    const auto resultado = ventrik::cliente::conectar(a.servidor.direccion(), a.servidor.huella(), quien, opciones);
    if (resultado.estado == EstadoConexion::conectado) {
      ++conectados;
    } else if (resultado.estado == EstadoConexion::invitacion_invalida) {
      ++invalidas;
    } else if (resultado.estado == EstadoConexion::cortada) {
      ++cortadas;
    } else if (resultado.estado == EstadoConexion::esperar) {
      ++esperar;
    } else {
      ++otros;
      ++por_estado[static_cast<std::size_t>(resultado.estado) % por_estado.size()];
    }
  }
  for (std::size_t e = 0; e < por_estado.size(); ++e)
    if (por_estado[e] != 0) MESSAGE("estado " << e << ": " << por_estado[e]);
  const long long demora = ms_desde(t0);
  const auto ping = a.canario.ida_y_vuelta(5s);
  const Voz68 voz = a.medir_voz(2s);
  MESSAGE("codigos inventados: 300 en " << demora << " ms; entraron " << conectados << ", invalidas " << invalidas
                                        << ", esperar " << esperar << ", cortadas " << cortadas << ", otros " << otros);
  MESSAGE("canario " << (ping ? *ping : -1) << " ms; voz " << voz.llegados << "/" << voz.enviados << ", " << voz.promedio()
                     << " ms prom");
  CHECK(conectados == 0);
  CHECK(invalidas <= 200);
  CHECK(otros == 0);
  CHECK(esperar + cortadas >= 100);
  CHECK(ping);
  CHECK(voz.llegados * 10 >= voz.enviados * 9);
  CHECK(a.servidor.proceso().vivo());
}

TEST_CASE("estres: servidor preguntas de red local en masa no amplifican" * doctest::skip()) {
  AtaqueAlServidor a(L"redlocal");
  const auto atacantes = sockets_udp(20, 40, 4);
  long long preguntas = 0;
  long long nuestras = 0;
  const auto armar = [&](std::mt19937_64& azar, unsigned i) {
    if (i % 2 == 0) {
      PreguntaRedLocal pregunta;
      for (auto& b : pregunta.numero) b = static_cast<std::uint8_t>(azar());
      ++preguntas;
      const auto armada = armar_pregunta(pregunta);
      return std::vector<std::uint8_t>(armada.begin(), armada.end());
    }
    return udp_de_mentira(azar, i);
  };
  const auto mirar = [&](gsl::span<const std::uint8_t> datos) {
    const auto respuesta = leer_respuesta(datos);
    if (respuesta && respuesta->huella == a.servidor.huella().bytes()) ++nuestras;
  };
  const Trafico trafico = inundar(atacantes, {prueba::kLocal, ventrik::red::kPuertoRedLocal}, 3s, 10ms, armar, mirar);
  MESSAGE("red local: " << trafico.enviados << " paquetes (" << preguntas << " preguntas, " << trafico.bytes_enviados
                        << " B), volvieron " << trafico.recibidos << " (" << trafico.bytes_recibidos << " B, el mayor "
                        << trafico.mayor << " B), de este servidor " << nuestras);
  CHECK(trafico.mayor <= static_cast<long long>(kBytesPreguntaRedLocal));
  CHECK(trafico.recibidos <= preguntas);
  CHECK(trafico.bytes_recibidos <= trafico.bytes_enviados);
  CHECK(a.canario_ok());
}

TEST_CASE("estres: servidor voz con numeros inventados no amplifica ni corta la voz" * doctest::skip()) {
  AtaqueAlServidor a(L"vozfalsa");
  const Voz68 antes = a.medir_voz(2s);
  const auto atacantes = sockets_udp(20, 70, 5);
  Trafico trafico;
  std::thread lluvia([&] { trafico = inundar(atacantes, a.servidor.direccion(), 4s, 1ms, udp_de_mentira); });
  const Voz68 durante = a.medir_voz(4s);
  lluvia.join();
  MESSAGE("voz directa antes: " << antes.llegados << "/" << antes.enviados << ", " << antes.promedio() << " ms prom, "
                                << antes.peor << " ms peor");
  MESSAGE("voz con la lluvia: " << durante.llegados << "/" << durante.enviados << ", " << durante.promedio() << " ms prom, "
                                << durante.peor << " ms peor");
  MESSAGE("lluvia: " << trafico.enviados << " paquetes (" << trafico.bytes_enviados << " B), volvieron " << trafico.recibidos
                     << " (" << trafico.bytes_recibidos << " B)");
  CHECK(trafico.bytes_recibidos <= trafico.bytes_enviados);
  CHECK(durante.llegados * 10 >= durante.enviados * 9);
  CHECK(a.canario_ok());
}

namespace {

struct Medida68 {
  int enviados = 0;
  int llegados = 0;
  long long suma_us = 0;
  long long peor_us = 0;
  std::uint32_t ping = 0;
};

std::string texto_68(const Medida68& m) {
  const long long prom = m.llegados > 0 ? m.suma_us / m.llegados : 0;
  return std::to_string(m.llegados) + "/" + std::to_string(m.enviados) + ", prom " + std::to_string(prom) +
         " us, peor " + std::to_string(m.peor_us) + " us, ping de voz " + std::to_string(m.ping) + " ms";
}

Medida68 medir_par_68(ventrik::cliente::PuenteVoz& habla, ventrik::cliente::PuenteVoz& oye,
                      std::chrono::milliseconds ventana) {
  Medida68 m;
  ventrik::cliente::PaqueteVoz paquete;
  while (oye.bajada.sacar(paquete)) {
  }
  for (const auto hasta = prueba::Reloj::now() + ventana; prueba::Reloj::now() < hasta;) {
    const auto t0 = prueba::Reloj::now();
    ++m.enviados;
    prueba::hablar(habla);
    bool llego = false;
    while (!(llego = oye.bajada.sacar(paquete)) && prueba::Reloj::now() < t0 + 500ms) {
      std::this_thread::yield();
    }
    if (llego) {
      const long long us = std::chrono::duration_cast<std::chrono::microseconds>(prueba::Reloj::now() - t0).count();
      ++m.llegados;
      m.suma_us += us;
      m.peor_us = std::max(m.peor_us, us);
    }
    std::this_thread::sleep_for(20ms);
  }
  m.ping = habla.ping_ms;
  return m;
}

std::uint64_t cpu_de_hijo_68(const wchar_t* nombre) {
  std::uint64_t total = 0;
  const HANDLE foto = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
  if (foto == INVALID_HANDLE_VALUE) return 0;
  PROCESSENTRY32W entrada{};
  entrada.dwSize = sizeof(entrada);
  for (BOOL hay = Process32FirstW(foto, &entrada); hay; hay = Process32NextW(foto, &entrada)) {
    if (entrada.th32ParentProcessID != GetCurrentProcessId() || lstrcmpiW(entrada.szExeFile, nombre) != 0) continue;
    const HANDLE proceso = OpenProcess(PROCESS_QUERY_INFORMATION, FALSE, entrada.th32ProcessID);
    if (proceso == nullptr) continue;
    FILETIME creado{}, salido{}, kernel{}, usuario{};
    if (GetProcessTimes(proceso, &creado, &salido, &kernel, &usuario)) {
      total += (static_cast<std::uint64_t>(kernel.dwHighDateTime) << 32 | kernel.dwLowDateTime) +
               (static_cast<std::uint64_t>(usuario.dwHighDateTime) << 32 | usuario.dwLowDateTime);
    }
    CloseHandle(proceso);
  }
  CloseHandle(foto);
  return total;
}

struct Persona68 {
  std::unique_ptr<prueba::Cliente> cliente;
  std::shared_ptr<ventrik::cliente::PuenteVoz> puente = std::make_shared<ventrik::cliente::PuenteVoz>();
};

}

TEST_CASE("medicion68: la voz directo y por el relay, y el relay con 16 personas" * doctest::skip()) {
  const std::wstring exe = exe_del_relay_68();
  if (exe.empty()) {
    MESSAGE("sin ventrik_relay.exe al lado del servidor");
    return;
  }
  RelayExterno relay(exe, armar_carpeta(L"medicion_relay"));
  ServidorExterno servidor(variable(L"VENTRIK_SERVIDOR"), armar_carpeta(L"medicion_servidor"));
  prueba::Cliente duenio(servidor.direccion(), servidor.huella(), "Duenio", servidor.codigo());
  duenio.entrar();
  ConfigDeRed config;
  config.usar_relay = true;
  config.aparecer_en_red_local = false;
  config.relays = {RelayConocido{"Relay", Camino{TipoDeCamino::ipv4, {prueba::kLocal, relay.puerto()}, ""},
                                 relay.huella().bytes()}};
  duenio.ordenar(CambiarConfigDeRed{config});
  REQUIRE(duenio.esperar<ConfigDeRedDelServidor>([](const ConfigDeRedDelServidor& c) { return c.config.usar_relay; }));
  ventrik::cliente::OpcionesSesion por_relay;
  por_relay.conexion.relay = config.relays[0].camino;
  por_relay.conexion.sin_directos = true;
  por_relay.conexion.tiempo_para_conectar = 2s;
  REQUIRE(prueba::esperar_que(
      [&] {
        return ventrik::cliente::conectar(servidor.direccion(), servidor.huella(), prueba::presentacion("Prueba"),
                                          por_relay.conexion)
                   .estado == ventrik::cliente::EstadoConexion::conectado;
      },
      20s));
  int numero = 0;
  const auto sumar = [&](bool con_relay) {
    Persona68 p;
    auto opciones = con_relay ? por_relay : ventrik::cliente::OpcionesSesion{};
    ++numero;
    if (con_relay) opciones.conexion.origen = ip_atacante(200, static_cast<unsigned>(numero));
    p.cliente = std::make_unique<prueba::Cliente>(servidor.direccion(), servidor.huella(),
                                                  "Persona" + std::to_string(numero), std::nullopt, opciones);
    p.cliente->entrar_con_voz();
    p.cliente->voz(p.puente);
    REQUIRE(prueba::esperar_que([&] { return p.puente->estado == ventrik::cliente::EstadoVoz::lista; }, 10s));
    return p;
  };
  {
    auto a = sumar(false);
    auto b = sumar(false);
    medir_par_68(*a.puente, *b.puente, 1s);
    MESSAGE("voz directo: " << texto_68(medir_par_68(*a.puente, *b.puente, 5s)));
  }
  {
    auto a = sumar(true);
    auto b = sumar(true);
    medir_par_68(*a.puente, *b.puente, 1s);
    MESSAGE("voz por el relay: " << texto_68(medir_par_68(*a.puente, *b.puente, 5s)));
  }
  std::this_thread::sleep_for(3s);
  std::vector<Persona68> gente;
  for (int i = 0; i < 16; ++i) gente.push_back(sumar(true));
  std::this_thread::sleep_for(2s);
  const std::size_t memoria_quietos = relay.proceso().memoria_kb();
  const std::uint64_t relay_antes = cpu_de_hijo_68(L"ventrik_relay.exe");
  const std::uint64_t servidor_antes = cpu_de_hijo_68(L"ventrik_servidor.exe");
  const auto t0 = prueba::Reloj::now();
  std::uint64_t repartidos = 0;
  ventrik::cliente::PaqueteVoz paquete;
  for (const auto hasta = t0 + 20s; prueba::Reloj::now() < hasta;) {
    prueba::hablar(*gente[0].puente);
    prueba::hablar(*gente[1].puente);
    std::this_thread::sleep_for(20ms);
    for (auto& persona : gente) {
      while (persona.puente->bajada.sacar(paquete)) ++repartidos;
    }
  }
  const long long ms = ms_desde(t0);
  const std::uint64_t relay_cpu = (cpu_de_hijo_68(L"ventrik_relay.exe") - relay_antes) / 10000;
  const std::uint64_t servidor_cpu = (cpu_de_hijo_68(L"ventrik_servidor.exe") - servidor_antes) / 10000;
  MESSAGE("16 personas por el relay, 2 hablando " << ms << " ms: repartidos " << repartidos << " paquetes ("
                                                  << repartidos * 1000 / static_cast<std::uint64_t>(ms) << " por s)");
  MESSAGE("relay: cpu " << relay_cpu << " ms en " << ms << " ms (" << relay_cpu * 1000 / static_cast<std::uint64_t>(ms)
                        << " por mil de un nucleo), memoria " << memoria_quietos / 1024 << " -> "
                        << relay.proceso().memoria_kb() / 1024 << " MB, manijas " << relay.proceso().manijas());
  MESSAGE("servidor: cpu " << servidor_cpu << " ms en " << ms << " ms ("
                           << servidor_cpu * 1000 / static_cast<std::uint64_t>(ms) << " por mil de un nucleo)");
  MESSAGE("voz con 16 en la sala: " << texto_68(medir_par_68(*gente[2].puente, *gente[15].puente, 5s)));
  CHECK(repartidos > 0);
}


TEST_CASE("La voz del relay toma el testigo del mismo /64 y olvida el camino viejo si el servidor cambia de IP") {
  using ventrik::protocolo::TipoDeControlUdp;
  using namespace std::chrono_literals;
  const auto t0 = ventrik::relay::Reloj::now();
  const auto seis = [](std::uint8_t medio, std::uint8_t ultimo) {
    red68::Direccion d;
    d.familia = ventrik::red::Familia::ipv6;
    d.ipv6 = {0x20, 0x01, 0x0d, 0xb8, 0, 0, 0, 1, 0, 0, 0, medio, 0, 0, 0, ultimo};
    d.puerto = 5000;
    return d;
  };
  const auto vecino = [](red68::Direccion d) {
    d.ipv6[7] = 2;
    return d;
  };
  std::array<std::uint8_t, 32> testigo{};
  testigo.fill(9);
  const auto control = [](TipoDeControlUdp tipo, const std::array<std::uint8_t, 32>& valor) {
    ventrik::protocolo::ControlUdp c;
    c.tipo = tipo;
    c.valor = valor;
    return ventrik::protocolo::armar_control_udp(c);
  };
  const auto confirmar = [&](ventrik::relay::VozDelRelay& voz, const red68::Direccion& desde, ventrik::relay::Instante t) {
    const auto ida = voz.recibir(desde, control(TipoDeControlUdp::testigo, testigo), t);
    if (!ida.destino) return false;
    REQUIRE(ida.datos.size() == 41);
    std::array<std::uint8_t, 32> v{};
    std::copy(ida.datos.begin() + 9, ida.datos.end(), v.begin());
    voz.recibir(desde, control(TipoDeControlUdp::eco, v), t);
    return voz.camino_de(1) && *voz.camino_de(1) == desde;
  };
  ventrik::relay::VozDelRelay voz;
  voz.servidor_nuevo(1, testigo, seis(1, 1));
  CHECK_FALSE(confirmar(voz, vecino(seis(1, 1)), t0));
  CHECK(confirmar(voz, seis(7, 9), t0));
  voz.servidor_nuevo(1, testigo, seis(8, 3));
  REQUIRE(voz.camino_de(1));
  CHECK(*voz.camino_de(1) == seis(7, 9));
  voz.servidor_nuevo(1, testigo, red68::Direccion{0x0A000005u, 5000});
  CHECK_FALSE(voz.camino_de(1));
  CHECK_FALSE(confirmar(voz, seis(7, 9), t0 + 20s));
  CHECK(confirmar(voz, red68::Direccion{0x0A000005u, 6000}, t0 + 20s));
}
