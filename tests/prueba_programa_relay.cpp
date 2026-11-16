#include <array>
#include <chrono>
#include <cstdint>
#include <string>

#include <windows.h>

#include "antivirus_falso.h"
#include "client/guardados.h"
#include "client/ui/ventana.h"
#include "common/archivos.h"
#include "common/protocol/relay.h"
#include "common/red/red.h"
#include "proceso_de_prueba.h"
#include "relay_de_prueba.h"
#include "servidor_con_relay.h"
#include "servidor_de_prueba.h"
#include <doctest/doctest.h>

namespace {
using namespace prueba;
using namespace std::chrono_literals;
namespace cliente = ventrik::cliente;
namespace falso = ventrik::antivirus::falso;

std::uint16_t puerto_sin_nadie() {
  const auto escucha = ventrik::red::escuchar({kLocal, 0});
  REQUIRE(escucha.valido());
  const auto local = ventrik::red::direccion_local(escucha);
  REQUIRE(local);
  return local->puerto;
}

struct ProgramaConRelay {
  RelayDePrueba relay{opciones_del_relay()};
  std::wstring archivo = base_con_relay(relay, false, L"ventrik_programa_relay_");
  ventrik::servidor::Opciones opciones = opciones_con_base(archivo);
  ServidorDePrueba servidor{opciones};
  falso::CarpetaTemporal carpeta{L"programa_relay"};
  std::wstring datos = carpeta.ruta + L"\\programa";

  cliente::Guardados guardados_con_el_directo_cortado(bool usar_relay) {
    REQUIRE(esperar_que([&] { return relay.el_relay().servidores_anotados() == 1; }, 15s));
    REQUIRE(ventrik::crear_carpetas(datos));
    cliente::ServidorGuardado guardado;
    guardado.direccion = ventrik::red::Direccion{kLocal, puerto_sin_nadie()};
    guardado.huella = servidor.huella().bytes();
    guardado.nombre = "Ventana";
    guardado.ultima_vez_ms = 1;
    guardado.caminos.relay = relay_conocido(relay);
    cliente::Guardados guardados;
    guardados.nombre = "Ventana";
    guardados.servidores = {guardado};
    if (!usar_relay) {
      cliente::poner_ajuste(guardados, cliente::Ajuste::usar_relay, 0);
    }
    return guardados;
  }

  cliente::Guardados leidos() const {
    cliente::Guardados leidos;
    if (cliente::cargar_guardados(leidos, datos) != cliente::LecturaGuardados::leidos) {
      return {};
    }
    return leidos;
  }
};

bool se_puede_lanzar(const std::wstring& programa) {
  REQUIRE(falso::existe(programa));
  if (ventrik::ui::ser_el_unico() == nullptr) {
    MESSAGE("Hay otro Ventrik abierto: se saltea");
    return false;
  }
  return true;
}
}

TEST_CASE("Programa por relay: ventrik.exe con el directo cortado entra por el relay y lo recuerda" *
          doctest::timeout(120)) {
  const std::wstring programa = falso::carpeta_del_exe() + L"\\ventrik.exe";
  if (!se_puede_lanzar(programa)) {
    return;
  }
  ProgramaConRelay m;
  REQUIRE(cliente::guardar_guardados(m.guardados_con_el_directo_cortado(true), m.datos));
  const Proceso abierto(programa, {L"--carpeta", m.datos});
  cliente::Guardados leidos;
  REQUIRE(esperar_que(
      [&] {
        leidos = m.leidos();
        return leidos.servidores.size() == 1 && leidos.servidores[0].ultima_vez_ms > 1;
      },
      40s));
  CHECK(m.servidor.cuantos(ventrik::servidor::Evento::presentada) >= 1);
  CHECK(leidos.relays.empty());
  REQUIRE(leidos.servidores[0].caminos.relay);
  CHECK(leidos.servidores[0].caminos.relay->huella == m.relay.huella().bytes());
  CHECK(abierto.vivo());
}

TEST_CASE("Programa por relay: con usar_relay apagado ventrik.exe no usa el relay" * doctest::timeout(120)) {
  const std::wstring programa = falso::carpeta_del_exe() + L"\\ventrik.exe";
  if (!se_puede_lanzar(programa)) {
    return;
  }
  ProgramaConRelay m;
  REQUIRE(cliente::guardar_guardados(m.guardados_con_el_directo_cortado(false), m.datos));
  const Proceso abierto(programa, {L"--carpeta", m.datos});
  CHECK_FALSE(esperar_que(
      [&] {
        const auto leidos = m.leidos();
        return !leidos.relays.empty() || (leidos.servidores.size() == 1 && leidos.servidores[0].ultima_vez_ms > 1);
      },
      15s));
  CHECK(m.servidor.cuantos(ventrik::servidor::Evento::presentada) == 0);
  CHECK(abierto.vivo());
}

TEST_CASE("Programa por relay: un servidor que solo se alcanza por el relay entra con usar_relay apagado" *
          doctest::timeout(120)) {
  const std::wstring programa = falso::carpeta_del_exe() + L"\\ventrik.exe";
  if (!se_puede_lanzar(programa)) {
    return;
  }
  ProgramaConRelay m;
  auto guardados = m.guardados_con_el_directo_cortado(false);
  guardados.servidores[0].direccion = ventrik::red::Direccion{kLocal, m.relay.puerto()};
  REQUIRE(cliente::guardar_guardados(guardados, m.datos));
  const Proceso abierto(programa, {L"--carpeta", m.datos});
  CHECK(esperar_que(
      [&] {
        const auto leidos = m.leidos();
        return leidos.servidores.size() == 1 && leidos.servidores[0].ultima_vez_ms > 1;
      },
      40s));
  CHECK(m.servidor.cuantos(ventrik::servidor::Evento::presentada) >= 1);
  CHECK(abierto.vivo());
}

TEST_CASE("Programa al abrir: con buscar en la red local al abrir pregunta en la red local sin abrir Explorar" *
          doctest::timeout(60)) {
  const std::wstring programa = falso::carpeta_del_exe() + L"\\ventrik.exe";
  if (!se_puede_lanzar(programa)) {
    return;
  }
  const auto escucha = ventrik::red::abrir_udp_compartido(ventrik::red::Direccion{0, ventrik::red::kPuertoRedLocal});
  REQUIRE(escucha.valido());
  falso::CarpetaTemporal carpeta{L"programa_al_abrir"};
  const std::wstring datos = carpeta.ruta + L"\\programa";
  REQUIRE(ventrik::crear_carpetas(datos));
  cliente::Guardados guardados;
  guardados.nombre = "Ventana";
  cliente::poner_ajuste(guardados, cliente::Ajuste::buscar_red_local_al_abrir, 1);
  REQUIRE(cliente::guardar_guardados(guardados, datos));
  const Proceso abierto(programa, {L"--carpeta", datos});
  std::array<std::uint8_t, ventrik::protocolo::kBytesPreguntaRedLocal + 1> lectura{};
  CHECK(esperar_que(
      [&] {
        if (ventrik::red::esperar(escucha, true, false, 200ms) != ventrik::red::Espera::lista) {
          return false;
        }
        const auto recibido = ventrik::red::recibir_de(escucha, lectura);
        return recibido && recibido->largo == ventrik::protocolo::kBytesPreguntaRedLocal;
      },
      20s));
  CHECK(abierto.vivo());
}
