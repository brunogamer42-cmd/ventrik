#include <chrono>
#include <optional>
#include <thread>

#include "client/codigo_por_relay.h"
#include "cliente_de_prueba.h"
#include "common/protocol/huella_lenta.h"
#include "common/protocol/pedidos.h"
#include "common/textos.h"
#include "relay_de_prueba.h"
#include "servidor_con_relay.h"
#include "servidor_de_prueba.h"
#include "servidor_falso_relay.h"
#include <doctest/doctest.h>

namespace {
using namespace prueba;
using namespace std::chrono_literals;
namespace cliente = ventrik::cliente;
namespace protocolo = ventrik::protocolo;
using Reloj = std::chrono::steady_clock;

struct ConCodigo {
  RelayDePrueba relay{opciones_del_relay()};
  std::wstring archivo = base_con_relay(relay, false, L"ventrik_codigo_relay_");
  ventrik::servidor::Opciones opciones = opciones_con_base(archivo);
  ServidorDePrueba servidor{opciones};
  protocolo::CodigoCorto codigo{};

  ConCodigo() {
    REQUIRE(esperar_que([&] { return relay.el_relay().servidores_anotados() == 1; }, 15s));
    Cliente ana(servidor, "Ana", opciones.codigo_dueno);
    ana.entrar();
    ana.ordenar(protocolo::CrearInvitacion{});
    const auto creada = ana.esperar<protocolo::InvitacionCreada>({}, 15s);
    REQUIRE(creada);
    codigo = creada->codigo;
  }

  cliente::CodigoEncontrado buscar_hasta_que_este(const protocolo::RelayConocido& conocido) {
    cliente::CodigoEncontrado hallado;
    for (const auto hasta = Reloj::now() + 15s; Reloj::now() < hasta;) {
      hallado = cliente::buscar_codigo(conocido, codigo, 3s, nullptr);
      if (hallado.busqueda == cliente::Busqueda::encontrado) {
        break;
      }
      std::this_thread::sleep_for(200ms);
    }
    return hallado;
  }
};

protocolo::CodigoCorto otro_codigo(protocolo::CodigoCorto codigo) {
  codigo[0] = static_cast<std::uint8_t>(codigo[0] == codigo[1] ? codigo[2] : codigo[1]);
  return codigo;
}

}

TEST_CASE("Codigo por relay: el relay da la huella del servidor") {
  ConCodigo m;
  const auto hallado = m.buscar_hasta_que_este(relay_conocido(m.relay));
  REQUIRE(hallado.busqueda == cliente::Busqueda::encontrado);
  CHECK(hallado.huella_servidor == m.servidor.huella().bytes());
}

TEST_CASE("Codigo por relay: un codigo que no anoto nadie da no_esta") {
  ConCodigo m;
  REQUIRE(m.buscar_hasta_que_este(relay_conocido(m.relay)).busqueda == cliente::Busqueda::encontrado);
  const auto otro = otro_codigo(m.codigo);
  REQUIRE(otro != m.codigo);
  const auto hallado = cliente::buscar_codigo(relay_conocido(m.relay), otro, 5s, nullptr);
  CHECK(hallado.busqueda == cliente::Busqueda::no_esta);
}

TEST_CASE("Codigo por relay: un relay con otra huella no sirve") {
  ConCodigo m;
  auto falso = relay_conocido(m.relay);
  falso.huella.fill(0x5A);
  const auto hallado = cliente::buscar_codigo(falso, m.codigo, 5s, nullptr);
  CHECK(hallado.busqueda == cliente::Busqueda::sin_relay);
}

TEST_CASE("Codigo por relay: sin relay que conteste da sin_relay a tiempo") {
  protocolo::RelayConocido muerto;
  {
    const auto escucha = ventrik::red::escuchar({kLocal, 0});
    REQUIRE(escucha.valido());
    const auto local = ventrik::red::direccion_local(escucha);
    REQUIRE(local);
    muerto.camino = protocolo::Camino{protocolo::TipoDeCamino::ipv4, {kLocal, local->puerto}, ""};
  }
  muerto.huella.fill(0x11);
  protocolo::CodigoCorto codigo{};
  codigo.fill('A');
  const auto antes = Reloj::now();
  const auto hallado = cliente::buscar_codigo(muerto, codigo, 2s, nullptr);
  CHECK(hallado.busqueda == cliente::Busqueda::sin_relay);
  CHECK(Reloj::now() - antes < 10s);
}

TEST_CASE("Codigo por relay: la sala entra con el codigo, sin direccion ni huella") {
  ConCodigo m;
  REQUIRE(m.buscar_hasta_que_este(relay_conocido(m.relay)).busqueda == cliente::Busqueda::encontrado);
  cliente::OpcionesSesion opciones;
  opciones.buscar_codigo = m.codigo;
  opciones.relay_del_codigo = relay_conocido(m.relay);
  ventrik::cifrado::Huella::Bytes nada{};
  Cliente beto(ventrik::red::Direccion{}, ventrik::cifrado::Huella(nada), "Beto", {}, opciones);
  const auto intento = beto.esperar<cliente::IntentoDeConexion>({}, 20s);
  REQUIRE(intento);
  CHECK(intento->estado == cliente::EstadoConexion::conectado);
  CHECK(intento->por_relay);
  CHECK(intento->destino == ventrik::red::Direccion{kLocal, m.relay.puerto()});
  REQUIRE(intento->huella_del_codigo);
  CHECK(*intento->huella_del_codigo == m.servidor.huella().bytes());
  REQUIRE(intento->presentado);
  const auto beto_id = intento->presentado->tu_id;
  beto.ordenar(protocolo::EntrarACanal{ventrik::servidor::kCanalGeneral});
  REQUIRE(beto.esperar<protocolo::UsuarioCambioCanal>(
      [&](const protocolo::UsuarioCambioCanal& c) { return c.id == beto_id; }));
  Cliente ana(m.servidor, "Ana", m.opciones.codigo_dueno);
  ana.entrar_con_voz();
  ana.ordenar(protocolo::EnviarChat{protocolo::kCanalGeneral, "por codigo"});
  CHECK(beto.esperar<protocolo::MensajeChat>([](const protocolo::MensajeChat& c) { return c.texto == "por codigo"; }));
}

TEST_CASE("Codigo por relay: la sala con un codigo inventado da codigo_no_esta") {
  ConCodigo m;
  REQUIRE(m.buscar_hasta_que_este(relay_conocido(m.relay)).busqueda == cliente::Busqueda::encontrado);
  cliente::OpcionesSesion opciones;
  opciones.buscar_codigo = otro_codigo(m.codigo);
  opciones.relay_del_codigo = relay_conocido(m.relay);
  ventrik::cifrado::Huella::Bytes nada{};
  Cliente beto(ventrik::red::Direccion{}, ventrik::cifrado::Huella(nada), "Beto", {}, opciones);
  const auto intento = beto.esperar<cliente::IntentoDeConexion>({}, 20s);
  REQUIRE(intento);
  CHECK(intento->estado == cliente::EstadoConexion::codigo_no_esta);
  CHECK_FALSE(cliente::explicar(ventrik::idioma_de_windows(), *intento).empty());
  CHECK(m.servidor.cuantos(ventrik::servidor::Evento::presentada) == 1);
}

TEST_CASE("Codigo por relay: la sala sin relay guardado da sin_relay") {
  cliente::OpcionesSesion opciones;
  protocolo::CodigoCorto codigo{};
  codigo.fill('A');
  opciones.buscar_codigo = codigo;
  ventrik::cifrado::Huella::Bytes nada{};
  Cliente beto(ventrik::red::Direccion{}, ventrik::cifrado::Huella(nada), "Beto", {}, opciones);
  const auto intento = beto.esperar<cliente::IntentoDeConexion>({}, 10s);
  REQUIRE(intento);
  CHECK(intento->estado == cliente::EstadoConexion::sin_relay);
  CHECK_FALSE(intento->por_relay);
  CHECK_FALSE(intento->huella_del_codigo);
}

TEST_CASE("Filtro6684 un relay que da otra huella para un código no logra que el programa se conecte") {
  RelayDePrueba relay{opciones_del_relay()};
  ServidorFalso a(relay.puerto(), relay.huella());
  ServidorFalso b(relay.puerto(), relay.huella());
  REQUIRE(a.anotarse());
  REQUIRE(b.anotarse());
  const protocolo::CodigoCorto robado{'K', '7', 'Q', '2', 'X', 'P', 'L', 'M'};
  const protocolo::CodigoCorto propio{'K', '7', 'Q', '2', 'X', 'P', 'L', 'N'};
  const auto lento_robado = protocolo::huella_lenta(robado);
  const auto lento_propio = protocolo::huella_lenta(propio);
  REQUIRE(lento_robado);
  REQUIRE(lento_propio);
  const auto prueba_de_a = protocolo::prueba_lenta(lento_robado->clave, a.huella().bytes());
  const auto prueba_de_b = protocolo::prueba_lenta(lento_propio->clave, b.huella().bytes());
  REQUIRE(prueba_de_a);
  REQUIRE(prueba_de_b);
  protocolo::RelayAnotarCodigo falso;
  falso.huella_lenta = lento_robado->busqueda;
  falso.prueba = *prueba_de_a;
  REQUIRE(b.pedir(falso));
  protocolo::RelayAnotarCodigo bueno;
  bueno.huella_lenta = lento_propio->busqueda;
  bueno.prueba = *prueba_de_b;
  REQUIRE(b.pedir(bueno));
  const auto hallado = cliente::buscar_codigo(relay_conocido(relay), propio, 5s, nullptr);
  REQUIRE(hallado.busqueda == cliente::Busqueda::encontrado);
  CHECK(hallado.huella_servidor == b.huella().bytes());
  const auto robo = cliente::buscar_codigo(relay_conocido(relay), robado, 5s, nullptr);
  CHECK(robo.busqueda == cliente::Busqueda::no_esta);
  CHECK(robo.huella_servidor == ventrik::cifrado::Huella::Bytes{});
}
