#include <array>
#include <chrono>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <winsock2.h>
#include <windows.h>

#include <gsl/gsl>
#include <sqlite3.h>

#include "antivirus_falso.h"
#include "caminos_de_prueba.h"
#include "client/mis_servidores.h"
#include "common/cifrado/clave.h"
#include "common/cifrado/codigo_dueno.h"
#include "common/cifrado/tls.h"
#include "common/protocol/marcos.h"
#include "common/protocol/pedidos.h"
#include "common/protocol/relay.h"
#include "common/red/red.h"
#include "common/utf.h"
#include "common/version.h"
#include "identidad_de_prueba.h"
#include "modem_de_prueba.h"
#include "puerto_de_prueba.h"
#include "server/base.h"
#include "server/consulta.h"
#include "servidor_de_prueba.h"
#include <doctest/doctest.h>

using namespace prueba;
using namespace ventrik::protocolo;
using ventrik::servidor::Evento;

namespace {

ventrik::servidor::Opciones opciones_de_prueba() {
  ventrik::servidor::Opciones opciones;
  opciones.proteccion.fallas_para_bloquear = 1000;
  opciones.codigo_dueno = ventrik::cifrado::CodigoDueno::generar();
  return opciones;
}

class Manual {
 public:
  explicit Manual(const ServidorDePrueba& servidor) : Manual(servidor, servidor.direccion()) {}
  Manual(const ServidorDePrueba& servidor, const ventrik::red::Direccion& destino)
      : config_(ventrik::cifrado::ConfigTls::para_programa()), canal_(ventrik::red::conectar(destino, 2s)) {
    REQUIRE(config_);
    REQUIRE(canal_.valido());
    tls_ = std::make_unique<ventrik::cifrado::SesionTls>(*config_, canal_.get());
    tls_->exigir_huella(servidor.huella());
    const auto hasta = std::chrono::steady_clock::now() + 5s;
    for (auto paso = tls_->apreton(); paso != ventrik::cifrado::Paso::listo; paso = tls_->apreton()) {
      REQUIRE((paso == ventrik::cifrado::Paso::esperar_lectura || paso == ventrik::cifrado::Paso::esperar_escritura));
      REQUIRE(std::chrono::steady_clock::now() < hasta);
      ventrik::red::esperar(canal_, paso == ventrik::cifrado::Paso::esperar_lectura,
                            paso == ventrik::cifrado::Paso::esperar_escritura, 100ms);
    }
    Escritor hola;
    escribir(hola, Hola{ventrik::kProtocoloMinimo, ventrik::kProtocoloMaximo, ventrik::kVersionPrograma, 0});
    mandar_crudo(TipoMensaje::hola, hola.datos());
    const auto bienvenida = leer(5s);
    REQUIRE(bienvenida);
    REQUIRE(bienvenida->tipo == static_cast<std::uint16_t>(TipoMensaje::bienvenida));
    const auto leida = leer_bienvenida(bienvenida->cuerpo);
    REQUIRE(leida);
    protocolo_ = leida->protocolo;
    const auto cadena = leer(5s);
    REQUIRE(cadena);
    REQUIRE(cadena->tipo == static_cast<std::uint16_t>(TipoMensaje::cadena_de_claves));
    REQUIRE(tls_->valor_para_identidad(valor_));
    huella_ = servidor.huella().bytes();
  }

  template <typename Mensaje>
  void mandar(const Mensaje& mensaje) {
    std::vector<std::uint8_t> marco;
    REQUIRE(armar_mensaje(mensaje, marco));
    enviar(marco);
  }

  void mandar_crudo(TipoMensaje tipo, gsl::span<const std::uint8_t> cuerpo) {
    std::vector<std::uint8_t> marco;
    REQUIRE(armar_marco(static_cast<std::uint16_t>(tipo), cuerpo, marco));
    enviar(marco);
  }

  bool presentarse(const std::string& nombre, const std::optional<ventrik::cifrado::CodigoDueno>& codigo = std::nullopt) {
    const auto identidad = identidad_de(nombre);
    Presentarse presentarse{nombre, {}};
    if (codigo) {
      presentarse.codigo_dueno = codigo->bytes();
    }
    presentarse.clave = identidad->publica();
    const auto firma = identidad->firmar(lo_que_se_firma(presentarse, protocolo_, huella_, valor_));
    REQUIRE(firma);
    presentarse.firma = *firma;
    mandar(presentarse);
    for (auto marco = leer(5s); marco; marco = leer(5s)) {
      if (marco->tipo == static_cast<std::uint16_t>(TipoMensaje::presentado)) {
        return true;
      }
      if (marco->tipo == static_cast<std::uint16_t>(TipoMensaje::presentacion_rechazada)) {
        return false;
      }
    }
    return false;
  }

  template <typename Mensaje>
  std::optional<Mensaje> esperar(std::chrono::milliseconds limite = 5s) {
    const auto hasta = std::chrono::steady_clock::now() + limite;
    while (std::chrono::steady_clock::now() < hasta) {
      const auto marco =
          leer(std::chrono::duration_cast<std::chrono::milliseconds>(hasta - std::chrono::steady_clock::now()));
      if (!marco) {
        return std::nullopt;
      }
      if (marco->tipo == static_cast<std::uint16_t>(Mensaje::kTipo)) {
        return leer_mensaje<Mensaje>(marco->cuerpo);
      }
    }
    return std::nullopt;
  }

  std::optional<Negado> negado_de(TipoMensaje pedido) {
    const auto hasta = std::chrono::steady_clock::now() + 5s;
    while (std::chrono::steady_clock::now() < hasta) {
      const auto negado = esperar<Negado>(std::chrono::duration_cast<std::chrono::milliseconds>(
          hasta - std::chrono::steady_clock::now()));
      if (!negado || negado->pedido == pedido) {
        return negado;
      }
    }
    return std::nullopt;
  }

  bool cortada(std::chrono::milliseconds limite = 5s) {
    const auto hasta = std::chrono::steady_clock::now() + limite;
    while (!cortada_ && std::chrono::steady_clock::now() < hasta) {
      leer(std::chrono::duration_cast<std::chrono::milliseconds>(hasta - std::chrono::steady_clock::now()));
    }
    return cortada_;
  }

 private:
  void enviar(gsl::span<const std::uint8_t> datos) {
    const auto hasta = std::chrono::steady_clock::now() + 5s;
    while (!datos.empty()) {
      std::size_t escritos = 0;
      const auto paso = tls_->escribir(datos, escritos);
      REQUIRE(paso != ventrik::cifrado::Paso::cerrado);
      REQUIRE(std::chrono::steady_clock::now() < hasta);
      datos = datos.subspan(escritos);
      if (!datos.empty()) {
        ventrik::red::esperar(canal_, paso == ventrik::cifrado::Paso::esperar_lectura,
                              paso != ventrik::cifrado::Paso::esperar_lectura, 100ms);
      }
    }
  }

  std::optional<Marco> leer(std::chrono::milliseconds limite) {
    const auto hasta = std::chrono::steady_clock::now() + limite;
    while (!cortada_) {
      gsl::span<const std::uint8_t> pendientes(guardado_);
      if (auto marco = ensamblador_.siguiente(pendientes)) {
        guardado_.erase(guardado_.begin(), guardado_.end() - static_cast<std::ptrdiff_t>(pendientes.size()));
        return marco;
      }
      guardado_.clear();
      std::array<std::uint8_t, 4096> buffer{};
      std::size_t leidos = 0;
      const auto paso = tls_->leer(buffer, leidos);
      if (paso == ventrik::cifrado::Paso::listo) {
        guardado_.insert(guardado_.end(), buffer.begin(), buffer.begin() + static_cast<std::ptrdiff_t>(leidos));
        continue;
      }
      if (paso == ventrik::cifrado::Paso::cerrado || paso == ventrik::cifrado::Paso::error) {
        cortada_ = true;
        break;
      }
      if (std::chrono::steady_clock::now() >= hasta) {
        break;
      }
      ventrik::red::esperar(canal_, true, paso == ventrik::cifrado::Paso::esperar_escritura, 50ms);
    }
    return std::nullopt;
  }

  std::unique_ptr<ventrik::cifrado::ConfigTls> config_;
  ventrik::red::Socket canal_;
  std::unique_ptr<ventrik::cifrado::SesionTls> tls_;
  Ensamblador ensamblador_{kMaximoCuerpo};
  std::vector<std::uint8_t> guardado_;
  std::uint16_t protocolo_ = 0;
  std::array<std::uint8_t, kBytesValorDeConexion> valor_{};
  ventrik::cifrado::Huella::Bytes huella_{};
  bool cortada_ = false;
};

bool se_cierra(const ventrik::red::Socket& canal, std::chrono::milliseconds limite) {
  const auto hasta = std::chrono::steady_clock::now() + limite;
  while (std::chrono::steady_clock::now() < hasta) {
    const auto falta = std::chrono::duration_cast<std::chrono::milliseconds>(hasta - std::chrono::steady_clock::now());
    if (ventrik::red::esperar(canal, true, false, falta) != ventrik::red::Espera::lista) {
      continue;
    }
    std::array<char, 256> basura{};
    const int leidos = recv(static_cast<SOCKET>(canal.get()), basura.data(), static_cast<int>(basura.size()), 0);
    if (leidos == 0 || (leidos < 0 && WSAGetLastError() != WSAEWOULDBLOCK)) {
      return true;
    }
  }
  return false;
}

bool enviar_bytes(const ventrik::red::Socket& canal, gsl::span<const std::uint8_t> datos) {
  return send(static_cast<SOCKET>(canal.get()), reinterpret_cast<const char*>(datos.data()),
              static_cast<int>(datos.size()), 0) == static_cast<int>(datos.size());
}

std::array<std::uint8_t, kBytesSaludoBinario> saludo_de_prueba() {
  SaludoBinario saludo;
  saludo.clase = ClaseDeSaludo::prueba;
  saludo.valor.fill(9);
  return armar_saludo(saludo);
}

std::vector<std::uint8_t> bytes_de(const ConfigDeRed& config) {
  return caminos_de_prueba::escrito(escribir_config_de_red, config);
}

std::wstring base_de_prueba() {
  std::array<wchar_t, MAX_PATH> carpeta{};
  REQUIRE(GetTempPathW(static_cast<DWORD>(carpeta.size()), carpeta.data()) > 0);
  const std::wstring archivo =
      std::wstring(carpeta.data()) + L"ventrik_servidor_red_" + std::to_wstring(GetCurrentProcessId()) + L"_ñ.db";
  for (const auto* final : {L"", L"-wal", L"-shm"}) {
    DeleteFileW((archivo + final).c_str());
  }
  return archivo;
}

}

TEST_CASE("El dueño pide la configuración de red y recibe la guardada con el relay apagado, y los demás no") {
  ConfigDeRed guardada;
  guardada.puerto = 7810;
  guardada.upnp = true;
  guardada.solo_con_invitacion = true;
  guardada.relays = {caminos_de_prueba::relay_de_prueba()};
  const std::wstring archivo = base_de_prueba();
  {
    auto base = ventrik::servidor::Base::abrir(archivo, "General");
    REQUIRE(base);
    REQUIRE(base->guardar_config_de_red(guardada));
  }
  {
    auto opciones = opciones_de_prueba();
    opciones.archivo_base = archivo;
    ServidorDePrueba servidor(opciones);
    Manual duena(servidor);
    REQUIRE(duena.presentarse("Ana", opciones.codigo_dueno));
    duena.mandar(PedirConfigDeRed{});
    const auto config = duena.esperar<ConfigDeRedDelServidor>();
    REQUIRE(config);
    CHECK(bytes_de(config->config) == bytes_de(guardada));
    CHECK(config->estado.relay == EstadoRelay::apagado);
    CHECK(config->estado.upnp == EstadoUpnp::apagado);
    Manual beto(servidor);
    REQUIRE(beto.presentarse("Beto"));
    beto.mandar(PedirConfigDeRed{});
    const auto negado = beto.negado_de(TipoMensaje::pedir_config_de_red);
    REQUIRE(negado);
    CHECK(negado->motivo == MotivoNegado::sin_permiso);
    CHECK_FALSE(beto.cortada(300ms));
  }
  for (const auto* final : {L"", L"-wal", L"-shm"}) {
    DeleteFileW((archivo + final).c_str());
  }
}

TEST_CASE("Sin nada guardado, el dueño recibe la configuración de red de fábrica") {
  const auto opciones = opciones_de_prueba();
  ServidorDePrueba servidor(opciones);
  Manual duena(servidor);
  REQUIRE(duena.presentarse("Ana", opciones.codigo_dueno));
  duena.mandar(PedirConfigDeRed{});
  const auto config = duena.esperar<ConfigDeRedDelServidor>();
  REQUIRE(config);
  CHECK(bytes_de(config->config) == bytes_de(ConfigDeRed{}));
  CHECK(config->estado.relay == EstadoRelay::apagado);
}

TEST_CASE("Los pedidos de invitaciones y de cambiar la red se niegan a todos por ahora, y con el cuerpo roto cortan") {
  const auto opciones = opciones_de_prueba();
  ServidorDePrueba servidor(opciones);
  Manual duena(servidor);
  REQUIRE(duena.presentarse("Ana", opciones.codigo_dueno));
  duena.mandar(CrearInvitacion{});
  duena.mandar(PedirInvitaciones{});
  duena.mandar(AnularInvitacion{7});
  duena.mandar(CambiarConfigDeRed{ConfigDeRed{}});
  for (const auto tipo : {TipoMensaje::crear_invitacion, TipoMensaje::pedir_invitaciones, TipoMensaje::anular_invitacion,
                          TipoMensaje::cambiar_config_de_red}) {
    const auto negado = duena.negado_de(tipo);
    REQUIRE(negado);
    CHECK(negado->motivo == MotivoNegado::sin_permiso);
  }
  CHECK_FALSE(duena.cortada(200ms));
  Manual beto(servidor);
  REQUIRE(beto.presentarse("Beto"));
  beto.mandar(CrearInvitacion{});
  const auto negado = beto.negado_de(TipoMensaje::crear_invitacion);
  REQUIRE(negado);
  CHECK(negado->motivo == MotivoNegado::sin_permiso);
  const std::vector<std::uint8_t> roto{0xFF, 0xFF, 0xFF};
  for (const auto tipo : {TipoMensaje::crear_invitacion, TipoMensaje::pedir_invitaciones, TipoMensaje::anular_invitacion,
                          TipoMensaje::cambiar_config_de_red, TipoMensaje::pedir_config_de_red,
                          TipoMensaje::esperar_prueba_de_puerto}) {
    CAPTURE(static_cast<int>(tipo));
    Manual otra(servidor);
    REQUIRE(otra.presentarse("Carla"));
    otra.mandar_crudo(tipo, roto);
    CHECK(otra.cortada());
  }
}

TEST_CASE("Esperar una prueba de puerto no le contesta nada al dueño ni lo corta, y a los demás se les niega") {
  const auto opciones = opciones_de_prueba();
  ServidorDePrueba servidor(opciones);
  Manual duena(servidor);
  REQUIRE(duena.presentarse("Ana", opciones.codigo_dueno));
  EsperarPruebaDePuerto pedido;
  pedido.numero.fill(3);
  duena.mandar(pedido);
  CHECK_FALSE(duena.esperar<Negado>(300ms));
  duena.mandar(PedirConfigDeRed{});
  CHECK(duena.esperar<ConfigDeRedDelServidor>());
  Manual beto(servidor);
  REQUIRE(beto.presentarse("Beto"));
  beto.mandar(pedido);
  const auto negado = beto.negado_de(TipoMensaje::esperar_prueba_de_puerto);
  REQUIRE(negado);
  CHECK(negado->motivo == MotivoNegado::sin_permiso);
}

TEST_CASE("Usar una invitación antes de presentarse se guarda sin contestar, y dos o una rota cortan") {
  ServidorDePrueba servidor(opciones_de_prueba());
  UsarInvitacion invitacion;
  invitacion.secreto.fill(0x42);
  {
    Manual ana(servidor);
    ana.mandar(invitacion);
    CHECK(ana.presentarse("Ana"));
  }
  {
    UsarInvitacion por_codigo;
    por_codigo.clase = ClaseDeInvitacion::codigo_corto;
    por_codigo.codigo = {'K', 'X', '7', 'M', 'P', '2', 'Q', 'R'};
    Manual beto(servidor);
    beto.mandar(por_codigo);
    CHECK(beto.presentarse("Beto"));
  }
  {
    Manual dos_veces(servidor);
    dos_veces.mandar(invitacion);
    dos_veces.mandar(invitacion);
    CHECK(dos_veces.cortada());
  }
  {
    Manual rota(servidor);
    const std::vector<std::uint8_t> cuerpo{9, 1, 2};
    rota.mandar_crudo(TipoMensaje::usar_invitacion, cuerpo);
    CHECK(rota.cortada());
  }
  Manual despues(servidor);
  CHECK(despues.presentarse("Carla"));
}

TEST_CASE("Una conexión con el byte de la prueba de puerto junta sus 34 bytes: la bien formada se cierra sin ser un saludo roto y la de otra versión sí lo es") {
  ServidorDePrueba servidor(opciones_de_prueba());
  const auto saludo = saludo_de_prueba();
  {
    const auto canal = ventrik::red::conectar(servidor.direccion(), 2s);
    REQUIRE(canal.valido());
    REQUIRE(enviar_bytes(canal, gsl::make_span(saludo).first(10)));
    CHECK_FALSE(se_cierra(canal, 300ms));
    REQUIRE(enviar_bytes(canal, gsl::make_span(saludo).subspan(10)));
    CHECK(se_cierra(canal, 5s));
  }
  CHECK(servidor.cuantos(Evento::rechazo_saludo) == 0);
  {
    auto otra_version = saludo;
    otra_version[1] = 2;
    const auto canal = ventrik::red::conectar(servidor.direccion(), 2s);
    REQUIRE(canal.valido());
    REQUIRE(enviar_bytes(canal, otra_version));
    CHECK(se_cierra(canal, 5s));
  }
  CHECK(esperar_que([&] { return servidor.cuantos(Evento::rechazo_saludo) == 1; }));
  CHECK(servidor.cuantos(Evento::rechazo_cifrado) == 0);
  Manual normal(servidor);
  CHECK(normal.presentarse("Ana"));
}

TEST_CASE("Cortar sin mandar nada, o con un saludo de prueba roto, a medias o que nadie espera, cuenta una falla y lleva al bloqueo de la IP") {
  auto opciones = opciones_de_prueba();
  opciones.proteccion.fallas_para_bloquear = 2;
  {
    ServidorDePrueba servidor(opciones);
    for (int i = 0; i < 2; ++i) {
      const auto canal = ventrik::red::conectar(servidor.direccion(), 2s);
      REQUIRE(canal.valido());
      REQUIRE(enviar_bytes(canal, saludo_de_prueba()));
      CHECK(se_cierra(canal, 5s));
    }
    CHECK(esperar_que([&] { return servidor.cuantos(Evento::bloqueada) == 1; }));
    CHECK(servidor.cuantos(Evento::rechazo_saludo) == 0);
  }
  {
    ServidorDePrueba servidor(opciones);
    for (int i = 0; i < 2; ++i) {
      auto canal = ventrik::red::conectar(servidor.direccion(), 2s);
      REQUIRE(canal.valido());
      canal = ventrik::red::Socket();
      CHECK(esperar_que([&] { return servidor.cuantos(Evento::rechazo_cifrado) == i + 1; }));
    }
    CHECK(esperar_que([&] { return servidor.cuantos(Evento::bloqueada) == 1; }));
  }
  {
    ServidorDePrueba servidor(opciones);
    auto otra_version = saludo_de_prueba();
    otra_version[1] = 2;
    {
      const auto canal = ventrik::red::conectar(servidor.direccion(), 2s);
      REQUIRE(canal.valido());
      REQUIRE(enviar_bytes(canal, otra_version));
      CHECK(se_cierra(canal, 5s));
    }
    {
      auto canal = ventrik::red::conectar(servidor.direccion(), 2s);
      REQUIRE(canal.valido());
      REQUIRE(enviar_bytes(canal, gsl::make_span(saludo_de_prueba()).first(10)));
      CHECK_FALSE(se_cierra(canal, 300ms));
      canal = ventrik::red::Socket();
    }
    CHECK(esperar_que([&] { return servidor.cuantos(Evento::rechazo_saludo) == 2; }));
    CHECK(esperar_que([&] { return servidor.cuantos(Evento::bloqueada) == 1; }));
    CHECK(servidor.cuantos(Evento::rechazo_cifrado) == 0);
  }
}

TEST_CASE("Una conexión que no manda el primer byte a tiempo se vence y cuenta una falla") {
  auto opciones = opciones_de_prueba();
  opciones.proteccion.fallas_para_bloquear = 2;
  opciones.tiempo_para_saludar = 300ms;
  ServidorDePrueba servidor(opciones);
  const auto una = ventrik::red::conectar(servidor.direccion(), 2s);
  const auto otra = ventrik::red::conectar(servidor.direccion(), 2s);
  REQUIRE(una.valido());
  REQUIRE(otra.valido());
  CHECK(se_cierra(una, 5s));
  CHECK(se_cierra(otra, 5s));
  CHECK(esperar_que([&] { return servidor.cuantos(Evento::tiempo_vencido) == 2; }));
  CHECK(esperar_que([&] { return servidor.cuantos(Evento::bloqueada) == 1; }));
}

TEST_CASE("Con la configuración de red rota en la base el servidor no arranca, y arreglada sí") {
  ConfigDeRed guardada;
  guardada.solo_con_invitacion = true;
  guardada.relays = {caminos_de_prueba::relay_de_prueba()};
  const std::wstring archivo = base_de_prueba();
  const auto guardar = [&] {
    auto base = ventrik::servidor::Base::abrir(archivo, "General");
    REQUIRE(base);
    REQUIRE(base->guardar_config_de_red(guardada));
  };
  auto opciones = opciones_de_prueba();
  opciones.archivo_base = archivo;
  guardar();
  { ServidorDePrueba bien(opciones); }
  {
    sqlite3* crudo = nullptr;
    REQUIRE(sqlite3_open_v2(ventrik::a_utf8(archivo).c_str(), &crudo, SQLITE_OPEN_READWRITE, nullptr) == SQLITE_OK);
    const auto cerrar = gsl::finally([crudo] { sqlite3_close(crudo); });
    REQUIRE(ventrik::servidor::ejecutar(crudo, "UPDATE relays SET relay = X'0102030405';"));
  }
  {
    auto identidad = identidad_nueva();
    opciones.escuchar = ventrik::red::Direccion{kLocal, 0};
    opciones.nombre_general = "General";
    ventrik::servidor::Servidor roto(identidad, opciones, [](Evento, const ventrik::red::Direccion&, const std::string&) {});
    roto.clave_del_historial(ventrik::cifrado::copiar(clave_de_segundo_paso().bytes()));
    roto.clave_del_segundo_paso(ventrik::cifrado::copiar(clave_de_segundo_paso().bytes()));
    roto.clave_de_archivos(ventrik::cifrado::copiar(clave_de_segundo_paso().bytes()));
    CHECK_FALSE(roto.escuchar());
    CHECK_FALSE(roto.base_abierta());
  }
  guardar();
  {
    ServidorDePrueba bien(opciones);
    Manual duena(bien);
    REQUIRE(duena.presentarse("Ana", opciones.codigo_dueno));
    duena.mandar(PedirConfigDeRed{});
    const auto config = duena.esperar<ConfigDeRedDelServidor>();
    REQUIRE(config);
    CHECK(bytes_de(config->config) == bytes_de(guardada));
  }
  for (const auto* final : {L"", L"-wal", L"-shm"}) {
    DeleteFileW((archivo + final).c_str());
  }
}

TEST_CASE("Una conexión que empieza con otro byte binario se corta como un saludo roto") {
  ServidorDePrueba servidor(opciones_de_prueba());
  int vez = 0;
  for (const std::uint8_t primero : {kSaludoPuente, kSaludoDatos, std::uint8_t{0x00}, std::uint8_t{0xFF}}) {
    CAPTURE(static_cast<int>(primero));
    auto bytes = saludo_de_prueba();
    bytes[0] = primero;
    const auto canal = ventrik::red::conectar(servidor.direccion(), 2s);
    REQUIRE(canal.valido());
    REQUIRE(enviar_bytes(canal, bytes));
    CHECK(se_cierra(canal, 5s));
    ++vez;
    CHECK(esperar_que([&] { return servidor.cuantos(Evento::rechazo_cifrado) == vez; }));
  }
  Manual normal(servidor);
  CHECK(normal.presentarse("Ana"));
}

TEST_CASE("Una prueba de puerto que no completa sus 34 bytes a tiempo se vence") {
  auto opciones = opciones_de_prueba();
  opciones.tiempo_para_saludar = 300ms;
  ServidorDePrueba servidor(opciones);
  const auto canal = ventrik::red::conectar(servidor.direccion(), 2s);
  REQUIRE(canal.valido());
  REQUIRE(enviar_bytes(canal, gsl::make_span(saludo_de_prueba()).first(1)));
  CHECK(se_cierra(canal, 5s));
  CHECK(esperar_que([&] { return servidor.cuantos(Evento::tiempo_vencido) == 1; }));
  CHECK(servidor.cuantos(Evento::rechazo_cifrado) == 0);
}

TEST_CASE("Los datagramas que empiezan con 8 ceros no llegan a la voz ni rompen el servidor") {
  ServidorDePrueba servidor(opciones_de_prueba());
  const auto udp = ventrik::red::abrir_udp({kLocal, 0});
  REQUIRE(udp.valido());
  ControlUdp prueba_udp;
  prueba_udp.tipo = TipoDeControlUdp::prueba;
  prueba_udp.valor.fill(5);
  ControlUdp aviso;
  aviso.tipo = TipoDeControlUdp::aviso;
  ControlUdp testigo;
  testigo.tipo = TipoDeControlUdp::testigo;
  const std::vector<std::vector<std::uint8_t>> datagramas{
      armar_control_udp(prueba_udp), armar_control_udp(aviso), armar_control_udp(testigo),
      std::vector<std::uint8_t>(8, 0), std::vector<std::uint8_t>(41, 0), std::vector<std::uint8_t>{0, 0, 0, 0, 0, 0, 0, 0, 9}};
  for (const auto& datagrama : datagramas) {
    REQUIRE(ventrik::red::enviar_a(udp, servidor.direccion(), datagrama));
  }
  CHECK(ventrik::red::esperar(udp, true, false, 300ms) == ventrik::red::Espera::tiempo_vencido);
  Manual ana(servidor);
  CHECK(ana.presentarse("Ana"));
  ana.mandar(PedirConfigDeRed{});
  CHECK(ana.negado_de(TipoMensaje::pedir_config_de_red));
  CHECK(servidor.cuantos(Evento::voz_conectada) == 0);
}

TEST_CASE("Un corte abrupto antes del primer byte no cuenta como falla") {
  auto opciones = opciones_de_prueba();
  opciones.proteccion.fallas_para_bloquear = 2;
  ServidorDePrueba servidor(opciones);
  for (int i = 0; i < 4; ++i) {
    auto canal = ventrik::red::conectar(servidor.direccion(), 2s);
    REQUIRE(canal.valido());
    const linger corte{1, 0};
    REQUIRE(setsockopt(static_cast<SOCKET>(canal.get()), SOL_SOCKET, SO_LINGER, reinterpret_cast<const char*>(&corte),
                       sizeof(corte)) == 0);
    canal = ventrik::red::Socket();
  }
  CHECK_FALSE(esperar_que([&] {
    return servidor.cuantos(Evento::bloqueada) != 0 || servidor.cuantos(Evento::rechazo_cifrado) != 0;
  }, 500ms));
  Manual normal(servidor);
  CHECK(normal.presentarse("Ana"));
}

TEST_CASE("En modo local el servidor atiende por 127.0.0.1 y por ::1 en el mismo puerto") {
  for (const auto& donde : {ventrik::red::Direccion{kLocal, 0}, local_ipv6(0)}) {
    CAPTURE(static_cast<int>(donde.familia));
    ServidorDePrueba servidor(opciones_de_prueba(), nullptr, donde);
    const std::uint16_t puerto = servidor.direccion().puerto;
    Manual por_ipv4(servidor, ventrik::red::Direccion{kLocal, puerto});
    CHECK(por_ipv4.presentarse("Ana"));
    Manual por_ipv6(servidor, local_ipv6(puerto));
    CHECK(por_ipv6.presentarse("Beto"));
  }
}

TEST_CASE("Con la otra familia ocupada, como en una XP sin IPv6, el servidor arranca solo con la suya") {
  const auto en = [](std::uint16_t puerto, bool ipv6) {
    return ipv6 ? local_ipv6(puerto) : ventrik::red::Direccion{kLocal, puerto};
  };
  for (const bool principal_ipv6 : {false, true}) {
    CAPTURE(principal_ipv6);
    std::uint16_t puerto = 0;
    ventrik::red::Socket ocupado;
    for (int intento = 0; intento < 8 && !ocupado.valido(); ++intento) {
      const auto libre = ventrik::red::escuchar(en(0, principal_ipv6));
      REQUIRE(libre.valido());
      const auto local = ventrik::red::direccion_local(libre);
      REQUIRE(local);
      puerto = local->puerto;
      ocupado = ventrik::red::escuchar(en(puerto, !principal_ipv6));
    }
    REQUIRE(ocupado.valido());
    ServidorDePrueba servidor(opciones_de_prueba(), nullptr, en(puerto, principal_ipv6));
    CHECK(servidor.direccion().puerto == puerto);
    Manual propia(servidor);
    CHECK(propia.presentarse("Ana"));
  }
}

TEST_CASE("Una placa que no existe da un error claro y el servidor no abre nada") {
  ConfigDeRed guardada;
  guardada.placa = "{00000000-0000-0000-0000-000000000000}";
  const std::wstring archivo = base_de_prueba();
  {
    auto base = ventrik::servidor::Base::abrir(archivo, "General");
    REQUIRE(base);
    REQUIRE(base->guardar_config_de_red(guardada));
  }
  auto opciones = opciones_de_prueba();
  opciones.archivo_base = archivo;
  opciones.escuchar = ventrik::red::Direccion{0, 0};
  opciones.nombre_general = "General";
  {
    auto identidad = identidad_nueva();
    ventrik::servidor::Servidor servidor(identidad, opciones, [](Evento, const ventrik::red::Direccion&, const std::string&) {});
    servidor.clave_del_historial(ventrik::cifrado::copiar(clave_de_segundo_paso().bytes()));
    servidor.clave_del_segundo_paso(ventrik::cifrado::copiar(clave_de_segundo_paso().bytes()));
    servidor.clave_de_archivos(ventrik::cifrado::copiar(clave_de_segundo_paso().bytes()));
    CHECK_FALSE(servidor.escuchar());
    CHECK(servidor.falta_la_placa());
    CHECK(servidor.base_abierta());
    CHECK(servidor.tipo_de_placa() == ventrik::red::TipoDePlaca::comun);
  }
  for (const auto* final : {L"", L"-wal", L"-shm"}) {
    DeleteFileW((archivo + final).c_str());
  }
}

TEST_CASE("Una prueba de puerto que el dueño espera, desde un relay, se contesta con los mismos bytes por TCP y por UDP sin contar falla") {
  ConfigDeRed config;
  ventrik::protocolo::RelayConocido relay;
  relay.nombre = "Relay local";
  relay.camino = caminos_de_prueba::camino_ip("127.0.0.1:7703");
  relay.huella = caminos_de_prueba::huella_de(7);
  config.relays = {relay};
  const std::wstring archivo = base_de_prueba();
  {
    auto base = ventrik::servidor::Base::abrir(archivo, "General");
    REQUIRE(base);
    REQUIRE(base->guardar_config_de_red(config));
  }
  {
    auto opciones = opciones_de_prueba();
    opciones.archivo_base = archivo;
    opciones.proteccion.fallas_para_bloquear = 2;
    ServidorDePrueba servidor(opciones);
    Manual duena(servidor);
    REQUIRE(duena.presentarse("Ana", opciones.codigo_dueno));
    const auto numero = numero_de_prueba(40);
    EsperarPruebaDePuerto pedido;
    pedido.numero = numero;
    duena.mandar(pedido);
    CHECK_FALSE(duena.esperar<Negado>(300ms));
    const auto origen = caminos_de_prueba::ip("127.0.0.1:1");
    auto desde = origen;
    desde.puerto = 0;
    const auto saludo = bytes_de_saludo(saludo_con(numero));
    CHECK(pedir_tcp(servidor.direccion(), desde, saludo) == saludo);
    const auto control = armar_control_udp(control_con(numero));
    CHECK(pedir_udp(servidor.direccion(), desde, control, 3s) == control);
    CHECK(servidor.cuantos(Evento::rechazo_saludo) == 0);
    CHECK(servidor.cuantos(Evento::bloqueada) == 0);
    Manual despues(servidor);
    CHECK(despues.presentarse("Beto"));
  }
  for (const auto* final : {L"", L"-wal", L"-shm"}) {
    DeleteFileW((archivo + final).c_str());
  }
}

TEST_CASE("Con UPnP marcado el servidor abre su puerto en el modem al arrancar, lo anota y lo quita al detenerse") {
  ModemDePrueba modem;
  REQUIRE(modem.ok());
  ventrik::antivirus::falso::CarpetaTemporal carpeta(L"servidor_upnp");
  ConfigDeRed config;
  config.upnp = true;
  const std::wstring archivo = base_de_prueba();
  {
    auto base = ventrik::servidor::Base::abrir(archivo, "General");
    REQUIRE(base);
    REQUIRE(base->guardar_config_de_red(config));
  }
  std::uint16_t puerto = 0;
  {
    auto opciones = opciones_de_prueba();
    opciones.archivo_base = archivo;
    opciones.programa_upnp = ventrik::cliente::exe_del_servidor();
    REQUIRE_FALSE(opciones.programa_upnp.empty());
    opciones.carpeta_upnp = carpeta.ruta;
    opciones.upnp_descripcion_url = modem.url_de_descripcion();
    ServidorDePrueba servidor(opciones);
    puerto = servidor.direccion().puerto;
    CHECK(esperar_que([&] { return modem.reenvio(puerto, "TCP").has_value() && modem.reenvio(puerto, "UDP").has_value(); },
                      20s));
    Manual duena(servidor);
    REQUIRE(duena.presentarse("Ana", opciones.codigo_dueno));
    std::optional<ConfigDeRedDelServidor> leida;
    CHECK(esperar_que(
        [&] {
          duena.mandar(PedirConfigDeRed{});
          leida = duena.esperar<ConfigDeRedDelServidor>();
          return leida && leida->estado.upnp == EstadoUpnp::abierto;
        },
        20s));
    REQUIRE(leida);
    REQUIRE(leida->estado.ip_del_modem.has_value());
    CHECK(ventrik::red::a_texto(*leida->estado.ip_del_modem) == "203.0.113.7:" + std::to_string(puerto));
  }
  CHECK(modem.cantidad_de_reenvios() == 0);
  {
    auto base = ventrik::servidor::Base::abrir(archivo, "General");
    REQUIRE(base);
    CHECK(base->reenvios_upnp().empty());
  }
  for (const auto* final : {L"", L"-wal", L"-shm"}) {
    DeleteFileW((archivo + final).c_str());
  }
}

TEST_CASE("Sin UPnP marcado el servidor quita al arrancar lo que dejó abierto una caída y lo borra de la base") {
  ModemDePrueba modem;
  REQUIRE(modem.ok());
  ventrik::antivirus::falso::CarpetaTemporal carpeta(L"servidor_upnp_caida");
  ventrik::protocolo::PedidoUpnp abrir;
  abrir.puerto = 40150;
  abrir.descripcion_url = modem.url_de_descripcion();
  REQUIRE(ventrik::servidor::trabajar_upnp(abrir).estado == EstadoUpnp::abierto);
  REQUIRE(modem.cantidad_de_reenvios() == 2);
  const std::wstring archivo = base_de_prueba();
  {
    auto base = ventrik::servidor::Base::abrir(archivo, "General");
    REQUIRE(base);
    REQUIRE(base->anotar_reenvio_upnp({40150, false, "127.0.0.1", 40150, 0}));
    REQUIRE(base->anotar_reenvio_upnp({40150, true, "127.0.0.1", 40150, 0}));
  }
  {
    auto opciones = opciones_de_prueba();
    opciones.archivo_base = archivo;
    opciones.programa_upnp = ventrik::cliente::exe_del_servidor();
    REQUIRE_FALSE(opciones.programa_upnp.empty());
    opciones.carpeta_upnp = carpeta.ruta;
    opciones.upnp_descripcion_url = modem.url_de_descripcion();
    ServidorDePrueba servidor(opciones);
    CHECK(esperar_que([&] { return modem.cantidad_de_reenvios() == 0; }, 20s));
    Manual duena(servidor);
    REQUIRE(duena.presentarse("Ana", opciones.codigo_dueno));
    duena.mandar(PedirConfigDeRed{});
    const auto leida = duena.esperar<ConfigDeRedDelServidor>();
    REQUIRE(leida);
    CHECK(leida->estado.upnp == EstadoUpnp::apagado);
  }
  CHECK(modem.cantidad_de_reenvios() == 0);
  {
    auto base = ventrik::servidor::Base::abrir(archivo, "General");
    REQUIRE(base);
    CHECK(base->reenvios_upnp().empty());
  }
  for (const auto* final : {L"", L"-wal", L"-shm"}) {
    DeleteFileW((archivo + final).c_str());
  }
}
