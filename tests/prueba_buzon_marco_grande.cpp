#include <winsock2.h>
#include <windows.h>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <utility>
#include <vector>

#include <gsl/gsl>

#include "common/cifrado/identidad.h"
#include "common/cifrado/tls.h"
#include "common/protocol/marcos.h"
#include "common/protocol/relay.h"
#include "common/red/red.h"
#include "relay/consulta.h"
#include <doctest/doctest.h>

namespace {

using namespace std::chrono_literals;
using ventrik::relay::ConexionDeConsulta;
using ventrik::relay::Reloj;

constexpr std::size_t kMarcoDelBuzon = 40960;

struct Par {
  ventrik::red::Socket cliente;
  ventrik::red::Socket servidor;
};

Par par_de_sockets() {
  const auto escucha = ventrik::red::escuchar(ventrik::red::Direccion{0x7F000001, 0});
  REQUIRE(escucha.valido());
  const auto local = ventrik::red::direccion_local(escucha);
  REQUIRE(local);
  Par par;
  par.cliente = ventrik::red::conectar(*local, 2s);
  REQUIRE(par.cliente.valido());
  REQUIRE(ventrik::red::esperar(escucha, true, false, 2s) == ventrik::red::Espera::lista);
  bool fallo = false;
  auto aceptado = ventrik::red::aceptar(escucha, fallo);
  REQUIRE(aceptado);
  par.servidor = std::move(aceptado->first);
  return par;
}

template <typename Hacer>
bool hasta_que(Hacer hacer) {
  for (int i = 0; i < 4000; ++i) {
    if (hacer()) {
      return true;
    }
    Sleep(1);
  }
  return false;
}

std::vector<ventrik::protocolo::Marco> mandar_tras_el_saludo(std::size_t maximo_nuevo, std::size_t largo, bool& cortada) {
  auto identidad = ventrik::cifrado::IdentidadServidor::crear_nueva();
  REQUIRE(identidad);
  auto config_relay = ventrik::cifrado::ConfigTls::para_servidor(*identidad);
  auto config_programa = ventrik::cifrado::ConfigTls::para_programa();
  REQUIRE(config_relay);
  REQUIRE(config_programa);
  Par par = par_de_sockets();
  const ventrik::red::Direccion origen{0x7F000001, 50000};
  ConexionDeConsulta consulta(std::move(par.servidor), origen, *config_relay, Reloj::now() + 20s);
  ventrik::cifrado::SesionTls programa(*config_programa, par.cliente.get());
  programa.exigir_huella(identidad->huella());
  std::vector<ventrik::protocolo::Marco> marcos;
  bool programa_listo = false;
  REQUIRE(hasta_que([&] {
    const auto avance = consulta.avanzar(Reloj::now(), marcos);
    REQUIRE(avance != ConexionDeConsulta::Avance::cortar);
    programa_listo = programa_listo || programa.apreton() == ventrik::cifrado::Paso::listo;
    return programa_listo && consulta.cifrada();
  }));
  if (maximo_nuevo != 0) {
    consulta.cambiar_maximo(maximo_nuevo);
  }
  std::vector<std::uint8_t> marco;
  REQUIRE(ventrik::protocolo::armar_marco(static_cast<std::uint16_t>(ventrik::protocolo::RelayPedirIp::kTipo),
                                          std::vector<std::uint8_t>(largo, 7), marco));
  std::size_t enviados = 0;
  REQUIRE(hasta_que([&] {
    std::size_t escritos = 0;
    const auto paso = programa.escribir(gsl::span<const std::uint8_t>(marco).subspan(enviados), escritos);
    REQUIRE((paso == ventrik::cifrado::Paso::listo || paso == ventrik::cifrado::Paso::esperar_escritura));
    enviados += escritos;
    consulta.avanzar(Reloj::now(), marcos);
    return enviados == marco.size() || consulta.cortada();
  }));
  hasta_que([&] {
    consulta.avanzar(Reloj::now(), marcos);
    return consulta.cortada() || !marcos.empty();
  });
  cortada = consulta.cortada();
  return marcos;
}

}

TEST_CASE("ReporteGrandeEntraTrasElSaludo") {
  bool sin_cambio_cortada = false;
  const auto sin_cambio = mandar_tras_el_saludo(0, 30000, sin_cambio_cortada);
  CHECK(sin_cambio.empty());
  CHECK(sin_cambio_cortada);

  bool grande_cortada = true;
  const auto grande = mandar_tras_el_saludo(kMarcoDelBuzon, 30000, grande_cortada);
  REQUIRE(grande.size() == 1);
  CHECK(grande[0].cuerpo.size() == 30000);
  CHECK_FALSE(grande_cortada);

  bool justo_cortada = true;
  const auto justo = mandar_tras_el_saludo(kMarcoDelBuzon, kMarcoDelBuzon, justo_cortada);
  REQUIRE(justo.size() == 1);
  CHECK(justo[0].cuerpo.size() == kMarcoDelBuzon);
  CHECK_FALSE(justo_cortada);

  bool pasado_cortada = false;
  const auto pasado = mandar_tras_el_saludo(kMarcoDelBuzon, kMarcoDelBuzon + 1, pasado_cortada);
  CHECK(pasado.empty());
  CHECK(pasado_cortada);
}
