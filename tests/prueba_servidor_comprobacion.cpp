#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include <winsock2.h>
#include <windows.h>

#include <gsl/gsl>

#include "caminos_de_prueba.h"
#include "common/cifrado/codigo_dueno.h"
#include "common/protocol/lista_del_servidor.h"
#include "common/protocol/ping_publico.h"
#include "common/protocol/relay.h"
#include "common/red/red.h"
#include "directorio_vuelta_de_prueba.h"
#include "programa_falso_relay.h"
#include "relay_de_prueba.h"
#include "server/base.h"
#include "servidor_con_relay.h"
#include "servidor_de_prueba.h"
#include <doctest/doctest.h>

using namespace prueba;
using namespace ventrik::protocolo;
using namespace std::chrono_literals;
using ventrik::servidor::Evento;
using vuelta_de_prueba::Montaje;

namespace {

ventrik::servidor::Opciones opciones_del_servidor(int fallas = 1000) {
  ventrik::servidor::Opciones opciones;
  opciones.proteccion.fallas_para_bloquear = fallas;
  opciones.codigo_dueno = ventrik::cifrado::CodigoDueno::generar();
  opciones.nombre_de_fabrica = "Casa de Ana";
  return opciones;
}

ventrik::directorio::OpcionesDirectorio opciones_del_directorio() {
  auto opciones = vuelta_de_prueba::opciones_de_prueba();
  opciones.pruebas.probar_esta_pc = true;
  opciones.direccion_publica = "casa.ventrik.example";
  return opciones;
}

ConfigDeLista lista_hacia(const Montaje& montaje, bool aparecer) {
  RelayConocido directorio;
  directorio.nombre = "Directorio de prueba";
  const std::string texto = "127.0.0.1:" + std::to_string(montaje.directorio.puerto());
  directorio.camino = caminos_de_prueba::camino_ip(texto.c_str());
  directorio.huella = montaje.identidad.huella().bytes();
  ConfigDeLista lista;
  lista.aparecer = aparecer;
  lista.oficial = false;
  lista.directorios = {directorio};
  lista.descripcion = "Sala de prueba";
  lista.pais = "AR";
  lista.ciudad = "Rosario";
  return lista;
}

std::wstring base_de_prueba() {
  std::array<wchar_t, MAX_PATH> carpeta{};
  REQUIRE(GetTempPathW(static_cast<DWORD>(carpeta.size()), carpeta.data()) > 0);
  const std::wstring archivo =
      std::wstring(carpeta.data()) + L"ventrik_servidor_comprobacion_" + std::to_wstring(GetCurrentProcessId()) + L".db";
  for (const auto* final : {L"", L"-wal", L"-shm"}) {
    DeleteFileW((archivo + final).c_str());
  }
  return archivo;
}

void borrar_base(const std::wstring& archivo) {
  for (const auto* final : {L"", L"-wal", L"-shm"}) {
    DeleteFileW((archivo + final).c_str());
  }
}

void guardar_lista(const std::wstring& archivo, const ConfigDeLista& lista) {
  auto base = ventrik::servidor::Base::abrir(archivo, "General");
  REQUIRE(base);
  REQUIRE(base->guardar_config_de_lista(lista));
}

bool bombear(Montaje& montaje, const std::function<bool()>& listo, std::chrono::milliseconds limite) {
  return vuelta_de_prueba::bombear_hasta<true>(montaje.directorio, listo, limite);
}

std::array<std::uint8_t, kBytesPedidoDeComprobacion> pedido_con(const ventrik::cifrado::Huella::Bytes& huella) {
  PedidoDeComprobacion pedido;
  pedido.desafio.fill(9);
  pedido.huella = huella;
  return armar_pedido_de_comprobacion(pedido);
}

bool enviar_bytes(const ventrik::red::Socket& canal, gsl::span<const std::uint8_t> datos) {
  return send(static_cast<SOCKET>(canal.get()), reinterpret_cast<const char*>(datos.data()),
              static_cast<int>(datos.size()), 0) == static_cast<int>(datos.size());
}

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

std::vector<std::uint8_t> leer_hasta_cerrar(const ventrik::red::Socket& canal, std::chrono::milliseconds limite) {
  std::vector<std::uint8_t> juntado;
  const auto hasta = std::chrono::steady_clock::now() + limite;
  while (std::chrono::steady_clock::now() < hasta) {
    const auto falta = std::chrono::duration_cast<std::chrono::milliseconds>(hasta - std::chrono::steady_clock::now());
    if (ventrik::red::esperar(canal, true, false, falta) != ventrik::red::Espera::lista) {
      continue;
    }
    std::array<char, 256> parte{};
    const int leidos = recv(static_cast<SOCKET>(canal.get()), parte.data(), static_cast<int>(parte.size()), 0);
    if (leidos > 0) {
      juntado.insert(juntado.end(), parte.begin(), parte.begin() + leidos);
      continue;
    }
    if (leidos == 0 || WSAGetLastError() != WSAEWOULDBLOCK) {
      break;
    }
  }
  return juntado;
}

bool contesta_con_firma(const std::vector<std::uint8_t>& recibido) {
  return leer_respuesta_de_comprobacion(recibido).has_value();
}

bool comprobar_directo(const ventrik::red::Direccion& servidor, const ventrik::cifrado::Huella::Bytes& huella) {
  const auto canal = ventrik::red::conectar(servidor, 2s);
  REQUIRE(canal.valido());
  const auto pedido = pedido_con(huella);
  REQUIRE(enviar_bytes(canal, pedido));
  return contesta_con_firma(leer_hasta_cerrar(canal, 3s));
}

}

TEST_CASE("ComprobacionDentroDelTopeNoCuenta") {
  Montaje montaje(opciones_del_directorio(), vuelta_de_prueba::casa_publica);
  const std::wstring archivo = base_de_prueba();
  guardar_lista(archivo, lista_hacia(montaje, true));
  {
    auto opciones = opciones_del_servidor(2);
    opciones.archivo_base = archivo;
    ServidorDePrueba servidor(opciones);
    REQUIRE(bombear(montaje, [&] { return servidor.cuantos(Evento::lista_anotada) >= 1; }, 20s));
    for (int i = 0; i < 3; ++i) {
      CHECK(comprobar_directo(servidor.direccion(), montaje.identidad.huella().bytes()));
    }
    CHECK(servidor.cuantos(Evento::comprobacion_respondida) >= 3);
    CHECK(servidor.cuantos(Evento::bloqueada) == 0);
    CHECK(servidor.cuantos(Evento::rechazo_saludo) == 0);
  }
  borrar_base(archivo);
}

TEST_CASE("ComprobacionDeMasCuentaComoFalla") {
  Montaje montaje(opciones_del_directorio(), vuelta_de_prueba::casa_publica);
  const std::wstring archivo = base_de_prueba();
  guardar_lista(archivo, lista_hacia(montaje, true));
  {
    auto opciones = opciones_del_servidor(2);
    opciones.archivo_base = archivo;
    ServidorDePrueba servidor(opciones);
    REQUIRE(bombear(montaje, [&] { return servidor.cuantos(Evento::lista_anotada) >= 1; }, 20s));
    int contestadas = 0;
    bool ultima = true;
    for (int i = 0; i < 10; ++i) {
      ultima = comprobar_directo(servidor.direccion(), montaje.identidad.huella().bytes());
      contestadas += ultima ? 1 : 0;
    }
    CHECK(contestadas >= 1);
    CHECK(contestadas <= 6);
    CHECK_FALSE(ultima);
    CHECK(esperar_que([&] { return servidor.cuantos(Evento::bloqueada) == 1; }));
  }
  borrar_base(archivo);
}

TEST_CASE("ComprobacionConHuellaAjenaCuentaComoFalla") {
  ServidorDePrueba servidor(opciones_del_servidor(2));
  for (int i = 0; i < 2; ++i) {
    CHECK_FALSE(comprobar_directo(servidor.direccion(), caminos_de_prueba::huella_de(99)));
  }
  CHECK(esperar_que([&] { return servidor.cuantos(Evento::bloqueada) == 1; }));
  CHECK(servidor.cuantos(Evento::rechazo_saludo) == 2);
  CHECK(servidor.cuantos(Evento::comprobacion_respondida) == 0);
}

TEST_CASE("ComprobacionSinAnotacionCuentaComoFalla") {
  Montaje montaje(opciones_del_directorio(), vuelta_de_prueba::casa_publica);
  const std::wstring archivo = base_de_prueba();
  guardar_lista(archivo, lista_hacia(montaje, false));
  {
    auto opciones = opciones_del_servidor(2);
    opciones.archivo_base = archivo;
    ServidorDePrueba servidor(opciones);
    for (int i = 0; i < 2; ++i) {
      CHECK_FALSE(comprobar_directo(servidor.direccion(), montaje.identidad.huella().bytes()));
    }
    CHECK(esperar_que([&] { return servidor.cuantos(Evento::bloqueada) == 1; }));
    CHECK(servidor.cuantos(Evento::comprobacion_respondida) == 0);
  }
  borrar_base(archivo);
}

TEST_CASE("SaludoDePruebaSigueIgual") {
  ServidorDePrueba servidor(opciones_del_servidor());
  SaludoBinario saludo;
  saludo.clase = ClaseDeSaludo::prueba;
  saludo.valor.fill(9);
  const auto bytes = armar_saludo(saludo);
  for (int i = 0; i < 3; ++i) {
    const auto canal = ventrik::red::conectar(servidor.direccion(), 2s);
    REQUIRE(canal.valido());
    REQUIRE(enviar_bytes(canal, gsl::make_span(bytes).first(10)));
    CHECK_FALSE(se_cierra(canal, 200ms));
    REQUIRE(enviar_bytes(canal, gsl::make_span(bytes).subspan(10)));
    CHECK(se_cierra(canal, 5s));
  }
  CHECK(servidor.cuantos(Evento::rechazo_saludo) == 0);
  CHECK(servidor.cuantos(Evento::comprobacion_respondida) == 0);
}
