#include <algorithm>
#include <chrono>
#include <cstdint>
#include <optional>
#include <thread>
#include <utility>
#include <vector>

#include "client/probar_desde_internet.h"
#include "cliente_manual.h"
#include "common/cifrado/codigo_dueno.h"
#include "common/protocol/caminos.h"
#include "common/protocol/directorio.h"
#include "common/protocol/directorio_mensajes.h"
#include "common/protocol/pedidos.h"
#include "common/protocol/relay.h"
#include "directorio_vuelta_de_prueba.h"
#include "escucha_de_directorio_falsa.h"
#include "servidor_de_prueba.h"
#include <doctest/doctest.h>

using namespace ventrik::cliente;
using ventrik::protocolo::EstadoUpnp;
using ventrik::protocolo::MotivoDirectorio;
using ventrik::protocolo::TipoMensaje;

namespace {
using Tipos = std::vector<std::uint16_t>;

constexpr std::chrono::milliseconds kPlazo{20000};

constexpr std::uint16_t tipo_de(TipoMensaje tipo) { return static_cast<std::uint16_t>(tipo); }

struct Llamadas {
  int cuantas = 0;
  AbrirPuerto abrir(std::optional<EstadoUpnp> estado) {
    return [this, estado](const ventrik::protocolo::NumeroDePrueba&, const ventrik::red::Direccion&) {
      ++cuantas;
      return estado;
    };
  }
};

prueba::GuionDelDirectorio negando(MotivoDirectorio motivo, std::uint32_t segundos) {
  ventrik::protocolo::DirectorioNegado negado;
  negado.pedido = TipoMensaje::relay_pedir_prueba;
  negado.motivo = motivo;
  negado.segundos_de_espera = segundos;
  prueba::GuionDelDirectorio guion;
  guion.negar_el_pedido = negado;
  return guion;
}

PruebaDesdeInternet con_directorio(const prueba::EscuchaDeDirectorioFalsa& directorio, std::uint16_t puerto,
                                   const AbrirPuerto& abrir) {
  return probar_desde_internet(directorio.conocido(), puerto, abrir, kPlazo, nullptr, true);
}

ventrik::protocolo::RelayConocido conocido_del_real(vuelta_de_prueba::Montaje& montaje) {
  ventrik::protocolo::RelayConocido conocido;
  conocido.nombre = "Real";
  conocido.camino.tipo = ventrik::protocolo::TipoDeCamino::ipv4;
  conocido.camino.direccion = {prueba::kLocal, montaje.directorio.puerto()};
  conocido.huella = montaje.directorio.huella().bytes();
  return conocido;
}
}

TEST_CASE("PorDirectorioMandaElHolaAntesDelPedido") {
  prueba::EscuchaDeDirectorioFalsa directorio;
  Llamadas llamadas;
  const auto resultado = con_directorio(directorio, 40184, llamadas.abrir(EstadoUpnp::apagado));
  CHECK(resultado.alcance == Alcance::responde);
  CHECK(llamadas.cuantas == 1);
  const Tipos esperados{tipo_de(TipoMensaje::hola), tipo_de(TipoMensaje::relay_pedir_prueba),
                        tipo_de(TipoMensaje::relay_probar)};
  CHECK(directorio.tipos() == esperados);
  REQUIRE(directorio.puerto_pedido());
  CHECK(*directorio.puerto_pedido() == 40184);
}

TEST_CASE("PorDirectorioNoPideLaIp") {
  prueba::EscuchaDeDirectorioFalsa directorio;
  Llamadas llamadas;
  const auto resultado = con_directorio(directorio, 40184, llamadas.abrir(EstadoUpnp::apagado));
  const auto tipos = directorio.tipos();
  CHECK(std::find(tipos.begin(), tipos.end(), tipo_de(TipoMensaje::relay_pedir_ip)) == tipos.end());
  CHECK_FALSE(resultado.ip_publica.has_value());
}

TEST_CASE("PorDirectorioConPuertoCeroNoContacta") {
  prueba::EscuchaDeDirectorioFalsa directorio;
  Llamadas llamadas;
  const auto resultado = con_directorio(directorio, 0, llamadas.abrir(EstadoUpnp::apagado));
  CHECK(resultado.alcance == Alcance::sin_probar);
  CHECK(llamadas.cuantas == 0);
  CHECK(directorio.conexiones() == 0);
  CHECK(directorio.tipos().empty());
}

TEST_CASE("SinPorDirectorioNoCambia") {
  prueba::EscuchaDeDirectorioFalsa relay;
  Llamadas llamadas;
  const auto resultado =
      probar_desde_internet(relay.conocido(), 40184, llamadas.abrir(EstadoUpnp::apagado), kPlazo, nullptr, false);
  CHECK(resultado.alcance == Alcance::responde);
  REQUIRE(resultado.ip_publica);
  CHECK(ventrik::red::misma_ip(*resultado.ip_publica, {prueba::kLocal, 0}));
  const Tipos esperados{tipo_de(TipoMensaje::relay_pedir_ip), tipo_de(TipoMensaje::relay_pedir_prueba),
                        tipo_de(TipoMensaje::relay_probar)};
  CHECK(relay.tipos() == esperados);
  Llamadas sin_puerto;
  prueba::EscuchaDeDirectorioFalsa otro;
  const auto solo_ip =
      probar_desde_internet(otro.conocido(), 0, sin_puerto.abrir(EstadoUpnp::apagado), kPlazo, nullptr, false);
  CHECK(solo_ip.alcance == Alcance::sin_probar);
  CHECK(solo_ip.ip_publica.has_value());
  CHECK(sin_puerto.cuantas == 0);
}

TEST_CASE("PorDirectorioNegadoNoEsperaYDiceMismaCasa") {
  prueba::EscuchaDeDirectorioFalsa directorio(negando(MotivoDirectorio::no_permitido, 600));
  Llamadas llamadas;
  const auto desde = std::chrono::steady_clock::now();
  const auto resultado = con_directorio(directorio, 40184, llamadas.abrir(EstadoUpnp::apagado));
  CHECK(resultado.alcance == Alcance::misma_red);
  CHECK(llamadas.cuantas == 0);
  CHECK(std::chrono::steady_clock::now() - desde < std::chrono::seconds(5));
}

TEST_CASE("PorDirectorioOcupadoDaDemasiadas") {
  Llamadas llamadas;
  for (const auto motivo :
       {MotivoDirectorio::demasiado_rapido, MotivoDirectorio::demasiados_desde_tu_red, MotivoDirectorio::bloqueada}) {
    prueba::EscuchaDeDirectorioFalsa directorio(negando(motivo, 30));
    const auto desde = std::chrono::steady_clock::now();
    const auto resultado = con_directorio(directorio, 40184, llamadas.abrir(EstadoUpnp::apagado));
    CHECK(resultado.alcance == Alcance::demasiadas);
    CHECK(std::chrono::steady_clock::now() - desde < std::chrono::seconds(5));
  }
  CHECK(llamadas.cuantas == 0);
}

TEST_CASE("PorDirectorioNegadoPorOtroMotivoDaSinRelay") {
  Llamadas llamadas;
  for (const auto motivo : {MotivoDirectorio::lleno, MotivoDirectorio::no_esta, MotivoDirectorio::buzon_lleno}) {
    prueba::EscuchaDeDirectorioFalsa directorio(negando(motivo, 0));
    const auto resultado = con_directorio(directorio, 40184, llamadas.abrir(EstadoUpnp::apagado));
    CHECK(resultado.alcance == Alcance::sin_relay);
  }
  CHECK(llamadas.cuantas == 0);
}

TEST_CASE("PorDirectorioIgnoraRelayIp") {
  prueba::GuionDelDirectorio guion;
  guion.contestar_ip_al_pedir_prueba = true;
  prueba::EscuchaDeDirectorioFalsa directorio(guion);
  Llamadas llamadas;
  const auto resultado = con_directorio(directorio, 40184, llamadas.abrir(EstadoUpnp::apagado));
  CHECK(resultado.alcance == Alcance::sin_relay);
  CHECK(llamadas.cuantas == 0);
  CHECK_FALSE(resultado.ip_publica.has_value());
}

TEST_CASE("PorDirectorioQueNoNiegaNiContestaTerminaPorElPlazo") {
  prueba::GuionDelDirectorio guion;
  guion.callar = true;
  prueba::EscuchaDeDirectorioFalsa directorio(guion);
  Llamadas llamadas;
  const auto resultado = probar_desde_internet(directorio.conocido(), 40184, llamadas.abrir(EstadoUpnp::apagado),
                                               std::chrono::milliseconds(1500), nullptr, true);
  CHECK(resultado.alcance == Alcance::sin_relay);
  CHECK(llamadas.cuantas == 0);
}

TEST_CASE("PorDirectorioCaidoOConHuellaAjenaDaSinRelay") {
  Llamadas llamadas;
  ventrik::protocolo::RelayConocido caido;
  {
    prueba::EscuchaDeDirectorioFalsa directorio;
    caido = directorio.conocido();
  }
  const auto sin_nadie = probar_desde_internet(caido, 40184, llamadas.abrir(EstadoUpnp::apagado),
                                               std::chrono::milliseconds(3000), nullptr, true);
  CHECK(sin_nadie.alcance == Alcance::sin_relay);

  prueba::EscuchaDeDirectorioFalsa vivo;
  auto ajeno = vivo.conocido();
  ajeno.huella[0] = static_cast<std::uint8_t>(ajeno.huella[0] ^ 0xFF);
  const auto con_huella_ajena = probar_desde_internet(ajeno, 40184, llamadas.abrir(EstadoUpnp::apagado),
                                                      std::chrono::milliseconds(3000), nullptr, true);
  CHECK(con_huella_ajena.alcance == Alcance::sin_relay);
  CHECK(vivo.tipos().empty());
  CHECK(llamadas.cuantas == 0);
}

TEST_CASE("PorDirectorioRealDesdeLaMismaCasaDaMismaRed") {
  auto opciones = vuelta_de_prueba::opciones_de_prueba();
  opciones.pruebas.probar_esta_pc = false;
  vuelta_de_prueba::Montaje montaje(std::move(opciones));
  vuelta_de_prueba::Bombeo<false> bombeo(montaje.directorio);
  Llamadas llamadas;
  const auto desde = std::chrono::steady_clock::now();
  const auto resultado = probar_desde_internet(conocido_del_real(montaje), 40184, llamadas.abrir(EstadoUpnp::apagado),
                                               kPlazo, nullptr, true);
  CHECK(resultado.alcance == Alcance::misma_red);
  CHECK(llamadas.cuantas == 0);
  CHECK(std::chrono::steady_clock::now() - desde < std::chrono::seconds(5));
}

TEST_CASE("PorDirectorioRealEntregaElNumeroYNoAbreUpnp") {
  auto opciones = vuelta_de_prueba::opciones_de_prueba();
  opciones.pruebas.probar_esta_pc = true;
  vuelta_de_prueba::Montaje montaje(std::move(opciones));
  vuelta_de_prueba::Bombeo<false> bombeo(montaje.directorio);
  Llamadas llamadas;
  const auto resultado = probar_desde_internet(conocido_del_real(montaje), 40184, llamadas.abrir(std::nullopt), kPlazo,
                                               nullptr, true);
  CHECK(resultado.alcance == Alcance::no_se_abrio);
  CHECK(llamadas.cuantas == 1);
  CHECK_FALSE(resultado.ip_publica.has_value());
}

TEST_CASE("PorDirectorioResponde") {
  auto opciones_del_directorio = vuelta_de_prueba::opciones_de_prueba();
  opciones_del_directorio.pruebas.probar_esta_pc = true;
  vuelta_de_prueba::Montaje montaje(std::move(opciones_del_directorio));
  vuelta_de_prueba::Bombeo<false> bombeo(montaje.directorio);
  ventrik::servidor::Opciones opciones;
  opciones.proteccion.fallas_para_bloquear = 1000;
  opciones.codigo_dueno = ventrik::cifrado::CodigoDueno::generar();
  prueba::ServidorDePrueba servidor(opciones);
  prueba::ClienteManual duena(servidor);
  REQUIRE(duena.presentarse("Ana", opciones.codigo_dueno));
  int llamadas = 0;
  const AbrirPuerto avisar_al_servidor = [&](const ventrik::protocolo::NumeroDePrueba& numero,
                                             const ventrik::red::Direccion&) {
    ++llamadas;
    ventrik::protocolo::EsperarPruebaDePuerto pedido;
    pedido.numero = numero;
    pedido.origen = ventrik::red::Direccion{prueba::kLocal, 0};
    duena.mandar(pedido);
    std::this_thread::sleep_for(std::chrono::milliseconds(300));
    return std::optional<EstadoUpnp>(EstadoUpnp::apagado);
  };
  const auto resultado = probar_desde_internet(conocido_del_real(montaje), servidor.direccion().puerto,
                                               avisar_al_servidor, kPlazo, nullptr, true);
  CHECK(resultado.alcance == Alcance::responde);
  CHECK(llamadas == 1);
  CHECK(resultado.upnp == EstadoUpnp::apagado);
}
