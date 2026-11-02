#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include <windows.h>

#include "client/conexion.h"
#include "cliente_de_prueba.h"
#include "client/puente_voz.h"
#include "common/protocol/pedidos.h"
#include "common/protocol/transferencias.h"
#include "common/red/red.h"
#include "conexion_de_archivos.h"
#include "proceso_de_prueba.h"
#include "server/base.h"
#include "server/contrasena.h"
#include "servidor_externo.h"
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
    const auto durante = canario.ida_y_vuelta(5s);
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
