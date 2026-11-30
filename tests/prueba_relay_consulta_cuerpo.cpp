#include <winsock2.h>
#include <windows.h>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <type_traits>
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
  for (int i = 0; i < 2000; ++i) {
    if (hacer()) {
      return true;
    }
    Sleep(1);
  }
  return false;
}

std::vector<ventrik::protocolo::Marco> recibir_cuerpo(std::size_t maximo, bool con_maximo, std::size_t largo, bool& cortada) {
  auto identidad = ventrik::cifrado::IdentidadServidor::crear_nueva();
  REQUIRE(identidad);
  auto config_relay = ventrik::cifrado::ConfigTls::para_servidor(*identidad);
  auto config_programa = ventrik::cifrado::ConfigTls::para_programa();
  REQUIRE(config_relay);
  REQUIRE(config_programa);
  Par par = par_de_sockets();
  const ventrik::red::Direccion origen{0x7F000001, 50000};
  const auto limite = Reloj::now() + 10s;
  const auto consulta_propia =
      con_maximo ? std::make_unique<ConexionDeConsulta>(std::move(par.servidor), origen, *config_relay, limite, maximo)
                 : std::make_unique<ConexionDeConsulta>(std::move(par.servidor), origen, *config_relay, limite);
  ConexionDeConsulta& consulta = *consulta_propia;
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
  std::vector<std::uint8_t> marco;
  REQUIRE(ventrik::protocolo::armar_marco(static_cast<std::uint16_t>(ventrik::protocolo::RelayPedirIp::kTipo),
                                          std::vector<std::uint8_t>(largo, 7), marco));
  std::size_t enviados = 0;
  REQUIRE(hasta_que([&] {
    std::size_t escritos = 0;
    const auto paso = programa.escribir(gsl::span<const std::uint8_t>(marco).subspan(enviados), escritos);
    REQUIRE((paso == ventrik::cifrado::Paso::listo || paso == ventrik::cifrado::Paso::esperar_escritura));
    enviados += escritos;
    return enviados == marco.size();
  }));
  hasta_que([&] {
    consulta.avanzar(Reloj::now(), marcos);
    return consulta.cortada() || !marcos.empty();
  });
  cortada = consulta.cortada();
  return marcos;
}

}

TEST_CASE("ConsultaConCuerpoGrandeLeeEntero") {
  static_assert(std::is_same_v<decltype(ventrik::relay::kMaximoCuerpoConsulta), const std::size_t>);
  bool cortada = true;
  const auto marcos = recibir_cuerpo(8 * 1024, true, 3000, cortada);
  REQUIRE(marcos.size() == 1);
  CHECK(marcos[0].cuerpo.size() == 3000);
  CHECK_FALSE(cortada);

  bool cortada_por_defecto = false;
  const auto por_defecto = recibir_cuerpo(0, false, 3000, cortada_por_defecto);
  CHECK(por_defecto.empty());
  CHECK(cortada_por_defecto);

  bool cortada_justo = true;
  const auto justo = recibir_cuerpo(8 * 1024, true, 8 * 1024, cortada_justo);
  REQUIRE(justo.size() == 1);
  CHECK(justo[0].cuerpo.size() == 8 * 1024);
  CHECK_FALSE(cortada_justo);

  bool cortada_pasado = false;
  const auto pasado = recibir_cuerpo(8 * 1024, true, 8 * 1024 + 1, cortada_pasado);
  CHECK(pasado.empty());
  CHECK(cortada_pasado);
}

TEST_CASE("MandarArmadoCortaSobreElTope") {
  const ventrik::red::Direccion origen{0xC0000201, 50000};
  std::vector<std::uint8_t> marco;
  REQUIRE(ventrik::protocolo::armar_marco(std::uint16_t{1}, std::vector<std::uint8_t>(40, 3), marco));

  ConexionDeConsulta una(origen);
  una.mandar_armado(marco);
  CHECK_FALSE(una.cortada());
  CHECK(std::vector<std::uint8_t>(una.por_enviar().begin(), una.por_enviar().end()) == marco);

  ConexionDeConsulta llena(origen, 1024);
  for (std::size_t i = 0; i < ventrik::relay::kMaximoSalidaConsulta / marco.size() + 2; ++i) {
    llena.mandar_armado(marco);
  }
  CHECK(llena.cortada());
  const std::size_t tamano = llena.por_enviar().size();
  CHECK(tamano > ventrik::relay::kMaximoSalidaConsulta);
  CHECK(tamano <= ventrik::relay::kMaximoSalidaConsulta + marco.size());
  llena.mandar_armado(marco);
  CHECK(llena.por_enviar().size() == tamano);
}
