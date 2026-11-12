#include <array>
#include <atomic>
#include <chrono>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <utility>

#include <winsock2.h>
#include <windows.h>

#include "client/conexion.h"
#include "client/invitacion.h"
#include "common/protocol/pedidos.h"
#include "server/base.h"
#include "server/consulta.h"
#include "server/invitaciones.h"
#include "cliente_de_prueba.h"
#include "identidad_de_prueba.h"
#include "servidor_de_prueba.h"
#include <doctest/doctest.h>

using namespace std::chrono_literals;
using namespace prueba;
using ventrik::cliente::EstadoConexion;
using ventrik::protocolo::ClaseDeInvitacion;
using ventrik::protocolo::UsarInvitacion;

namespace {

class Archivo {
 public:
  explicit Archivo(const std::wstring& nombre) {
    std::array<wchar_t, MAX_PATH> carpeta{};
    REQUIRE(GetTempPathW(static_cast<DWORD>(carpeta.size()), carpeta.data()) > 0);
    ruta_ = std::wstring(carpeta.data()) + L"ventrik_conexion_invitacion_" + nombre + L"_" +
            std::to_wstring(GetCurrentProcessId()) + L".db";
    borrar();
  }
  ~Archivo() { borrar(); }
  Archivo(const Archivo&) = delete;
  Archivo& operator=(const Archivo&) = delete;
  const std::wstring& ruta() const { return ruta_; }

 private:
  void borrar() const {
    for (const auto* final : {L"", L"-wal", L"-shm"}) {
      DeleteFileW((ruta_ + final).c_str());
    }
  }
  std::wstring ruta_;
};

ventrik::protocolo::SecretoInvitacion secreto_numero(std::uint8_t byte) {
  ventrik::protocolo::SecretoInvitacion secreto{};
  secreto.fill(byte);
  return secreto;
}

const ventrik::protocolo::CodigoCorto kCodigo{'K', '7', 'Q', '2', 'X', 'P', 'L', 'M'};

void preparar(const Archivo& archivo) {
  auto base = ventrik::servidor::Base::abrir(archivo.ruta(), "General");
  REQUIRE(base);
  ventrik::protocolo::ConfigDeRed config;
  config.solo_con_invitacion = true;
  REQUIRE(base->guardar_config_de_red(config));
  ventrik::protocolo::OpcionesDeInvitacion opciones;
  opciones.un_solo_uso = true;
  opciones.usos = 1;
  const auto ahora = ventrik::servidor::ahora_ms();
  const auto nueva = ventrik::servidor::invitacion_nueva(clave_de_segundo_paso(), secreto_numero(7), kCodigo, opciones,
                                                         identidad_de("Ana")->publica(), ahora);
  REQUIRE(nueva);
  REQUIRE(base->crear_invitacion(*nueva, ahora));
}

ventrik::servidor::Opciones opciones_con(const Archivo& archivo) {
  ventrik::servidor::Opciones opciones;
  opciones.proteccion.fallas_para_bloquear = 1000;
  opciones.identidades_nuevas_por_ip = 100;
  opciones.proteccion.rafaga_por_ip = 1000;
  opciones.codigo_dueno = ventrik::cifrado::CodigoDueno::generar();
  opciones.archivo_base = archivo.ruta();
  return opciones;
}

std::shared_ptr<const UsarInvitacion> por_enlace(std::uint8_t byte) {
  auto invitacion = std::make_shared<UsarInvitacion>();
  invitacion->secreto = secreto_numero(byte);
  return invitacion;
}

std::shared_ptr<const UsarInvitacion> por_codigo() {
  auto invitacion = std::make_shared<UsarInvitacion>();
  invitacion->clase = ClaseDeInvitacion::codigo_corto;
  invitacion->codigo = kCodigo;
  return invitacion;
}

EstadoConexion entrar(const ServidorDePrueba& servidor, const std::string& nombre,
                      std::shared_ptr<const UsarInvitacion> invitacion) {
  auto quien = presentacion(nombre);
  quien.invitacion = std::move(invitacion);
  return ventrik::cliente::conectar(servidor.direccion(), servidor.huella(), quien).estado;
}

class Intermediario {
 public:
  explicit Intermediario(ventrik::red::Direccion destino) : destino_(destino) {
    escucha_ = ventrik::red::escuchar(ventrik::red::Direccion{kLocal, 0});
    REQUIRE(escucha_.valido());
    puerto_ = ventrik::red::direccion_local(escucha_)->puerto;
    hilo_ = std::thread([this] { atender(); });
  }
  ~Intermediario() {
    seguir_ = false;
    hilo_.join();
  }
  Intermediario(const Intermediario&) = delete;
  Intermediario& operator=(const Intermediario&) = delete;

  ventrik::red::Direccion direccion() const { return {kLocal, puerto_}; }
  bool termino() const { return termino_.load(); }
  std::size_t del_programa() const { return del_programa_.load(); }

 private:
  static bool pasar(const ventrik::red::Socket& desde, const ventrik::red::Socket& hacia, std::size_t& contados) {
    if (ventrik::red::esperar(desde, true, false, 5ms) != ventrik::red::Espera::lista) {
      return true;
    }
    std::array<char, 4096> datos{};
    const int leidos = recv(static_cast<SOCKET>(desde.get()), datos.data(), static_cast<int>(datos.size()), 0);
    if (leidos <= 0) {
      return leidos < 0 && WSAGetLastError() == WSAEWOULDBLOCK;
    }
    contados += static_cast<std::size_t>(leidos);
    return send(static_cast<SOCKET>(hacia.get()), datos.data(), leidos, 0) == leidos;
  }

  void atender() {
    std::optional<std::pair<ventrik::red::Socket, ventrik::red::Direccion>> aceptada;
    while (seguir_ && !aceptada) {
      bool fallo = false;
      ventrik::red::esperar(escucha_, true, false, 50ms);
      aceptada = ventrik::red::aceptar(escucha_, fallo);
    }
    if (!aceptada) {
      return;
    }
    const auto servidor = ventrik::red::conectar(destino_, 2s);
    std::size_t del_programa = 0;
    std::size_t del_servidor = 0;
    while (seguir_ && servidor.valido() && pasar(aceptada->first, servidor, del_programa) &&
           pasar(servidor, aceptada->first, del_servidor)) {
      del_programa_ = del_programa;
    }
    del_programa_ = del_programa;
    termino_ = true;
  }

  ventrik::red::Direccion destino_;
  ventrik::red::Socket escucha_;
  std::uint16_t puerto_ = 0;
  std::atomic<bool> seguir_{true};
  std::atomic<bool> termino_{false};
  std::atomic<std::size_t> del_programa_{0};
  std::thread hilo_;
};

std::size_t mandado_con_otra_huella(const ServidorDePrueba& servidor, std::shared_ptr<const UsarInvitacion> invitacion) {
  Intermediario medio(servidor.direccion());
  auto quien = presentacion("Prueba con otra huella");
  quien.invitacion = std::move(invitacion);
  ventrik::cliente::OpcionesConexion opciones;
  opciones.tiempo_para_saludar = 2s;
  CHECK(ventrik::cliente::conectar(medio.direccion(), identidad_nueva().huella(), quien, opciones).estado ==
        EstadoConexion::huella_distinta);
  CHECK(esperar_que([&] { return medio.termino(); }));
  return medio.del_programa();
}

}

TEST_CASE("Invitación al conectar: con la invitación entra a un servidor que pide invitación, sin ella no, y la de un solo uso no sirve dos veces") {
  Archivo archivo(L"entrar");
  preparar(archivo);
  ServidorDePrueba servidor(opciones_con(archivo));
  CHECK(entrar(servidor, "Carla", nullptr) == EstadoConexion::solo_con_invitacion);
  CHECK(entrar(servidor, "Carla", por_enlace(9)) == EstadoConexion::invitacion_invalida);
  CHECK(entrar(servidor, "Carla", por_enlace(7)) == EstadoConexion::conectado);
  CHECK(entrar(servidor, "Dora", por_enlace(7)) == EstadoConexion::invitacion_gastada);
  CHECK(entrar(servidor, "Carla", nullptr) == EstadoConexion::conectado);
}

TEST_CASE("Invitación al conectar: el código corto también deja entrar") {
  Archivo archivo(L"codigo");
  preparar(archivo);
  ServidorDePrueba servidor(opciones_con(archivo));
  CHECK(entrar(servidor, "Carla", por_codigo()) == EstadoConexion::conectado);
}

TEST_CASE("Invitación al conectar: con la huella distinta, el servidor falso nunca recibe la invitación") {
  ServidorDePrueba servidor;
  const auto sin = mandado_con_otra_huella(servidor, nullptr);
  const auto con = mandado_con_otra_huella(servidor, por_enlace(7));
  CHECK(sin > 0);
  CHECK(con == sin);
}

TEST_CASE("Invitación en la sesión: el dueño crea, ve la lista y anula, y alguien común no puede") {
  const auto codigo = *ventrik::cifrado::CodigoDueno::generar();
  ventrik::servidor::Opciones opciones;
  opciones.codigo_dueno = codigo;
  ServidorDePrueba servidor(opciones);
  Cliente ana(servidor, "Ana", codigo);
  ana.entrar();
  ventrik::protocolo::CrearInvitacion crear;
  crear.opciones.un_solo_uso = true;
  crear.opciones.usos = 1;
  ana.ordenar(crear);
  const auto creada = ana.esperar<ventrik::protocolo::InvitacionCreada>();
  REQUIRE(creada);
  ana.ordenar(ventrik::protocolo::PedirInvitaciones{});
  const auto lista = ana.esperar<ventrik::protocolo::ListaDeInvitaciones>();
  REQUIRE(lista);
  REQUIRE(lista->lista.size() == 1);
  CHECK(lista->lista[0].id == creada->id);
  CHECK(lista->lista[0].creador == "Ana");
  ana.ordenar(ventrik::protocolo::AnularInvitacion{creada->id});
  ana.ordenar(ventrik::protocolo::PedirInvitaciones{});
  CHECK(ana.esperar<ventrik::protocolo::ListaDeInvitaciones>(
      [](const ventrik::protocolo::ListaDeInvitaciones& otra) { return otra.lista.empty() || otra.lista[0].anulada; }));
  Cliente beto(servidor, "Beto");
  beto.entrar();
  beto.ordenar(ventrik::protocolo::PedirInvitaciones{});
  CHECK(beto.esperar<ventrik::protocolo::Negado>());
  CHECK(beto.no_llega<ventrik::protocolo::ListaDeInvitaciones>());
}

TEST_CASE("Una invitación leída empieza vacía, sin direcciones, sin huella y sin uso") {
  const ventrik::cliente::InvitacionLeida leida;
  CHECK(leida.lectura == ventrik::cliente::LecturaDeInvitacion::vacia);
  CHECK(leida.direcciones.empty());
  CHECK_FALSE(leida.huella.has_value());
  CHECK(!leida.uso);
}
