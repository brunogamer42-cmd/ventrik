#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <initializer_list>
#include <optional>
#include <string>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <iphlpapi.h>

#include <gsl/gsl>

#include "client/busqueda_red_local.h"
#include "client/red_local.h"
#include "common/protocol/caminos.h"
#include "common/protocol/relay.h"
#include "common/red/red.h"
#include "common/textos.h"
#include "server/red_local.h"
#include <doctest/doctest.h>

using ventrik::red::Direccion;
using ventrik::red::Familia;
using ventrik::red::Subred;
using namespace std::chrono_literals;

namespace {

constexpr std::uint32_t kLocal = 0x7F000001;

Direccion ipv6_de(std::initializer_list<std::uint8_t> bytes) {
  Direccion direccion;
  direccion.familia = Familia::ipv6;
  std::copy(bytes.begin(), bytes.end(), direccion.ipv6.begin());
  return direccion;
}

}

TEST_CASE("Red local: la cabecera de red") {
  static_assert(std::is_same_v<decltype(ventrik::red::es_de_red_local(std::declval<const Direccion&>())), bool>);
  static_assert(std::is_same_v<decltype(ventrik::red::difusion(std::declval<const Subred&>(), std::uint16_t{})),
                               std::optional<Direccion>>);
  static_assert(std::is_same_v<decltype(ventrik::red::abrir_udp_compartido(std::declval<const Direccion&>())),
                               ventrik::red::Socket>);
  CHECK(Direccion{kLocal, 1}.puerto == 1);
}

TEST_CASE("Red local: que direcciones son de la red local") {
  using ventrik::red::es_de_red_local;
  for (const std::uint32_t ip : {0x0A000001u, 0x0AFFFFFFu, 0xAC100001u, 0xAC1FFFFFu, 0xC0A80001u, 0xC0A8FFFEu,
                                 0xA9FE0101u, 0x7F000001u, 0x7F0000FFu}) {
    CHECK(es_de_red_local(Direccion{ip, 7701}));
  }
  for (const std::uint32_t ip : {0x08080808u, 0xAC0FFFFFu, 0xAC200000u, 0xC0A90001u, 0xC0A70001u, 0x64400001u,
                                 0x00000000u, 0xFFFFFFFFu, 0x0B000001u, 0x09FFFFFFu, 0xA9FF0001u, 0x80000001u}) {
    CHECK_FALSE(es_de_red_local(Direccion{ip, 7701}));
  }
  CHECK(es_de_red_local(ipv6_de({0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1})));
  CHECK(es_de_red_local(ipv6_de({0xFE, 0x80, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1})));
  CHECK(es_de_red_local(ipv6_de({0xFE, 0xBF, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1})));
  CHECK(es_de_red_local(ipv6_de({0xFD, 0x12, 0x34})));
  CHECK(es_de_red_local(ipv6_de({0xFC, 0x00, 0x01})));
  CHECK(es_de_red_local(ipv6_de({0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0xFF, 0xFF, 192, 168, 1, 10})));
  CHECK_FALSE(es_de_red_local(ipv6_de({0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0xFF, 0xFF, 8, 8, 8, 8})));
  CHECK_FALSE(es_de_red_local(ipv6_de({0xFE, 0xC0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1})));
  CHECK_FALSE(es_de_red_local(ipv6_de({0xFE, 0x00, 0, 1})));
  CHECK_FALSE(es_de_red_local(ipv6_de({0x20, 0x01, 0x0D, 0xB8, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1})));
  CHECK_FALSE(es_de_red_local(ipv6_de({0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0})));
  CHECK_FALSE(es_de_red_local(ipv6_de({0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2})));
}

TEST_CASE("Red local: la direccion de difusion de una subred") {
  using ventrik::red::difusion;
  CHECK(difusion(Subred{Direccion{0xC0A8012A, 0}, 24}, 7701) == Direccion{0xC0A801FF, 7701});
  CHECK(difusion(Subred{Direccion{0xC0A8012A, 9000}, 16}, 7701) == Direccion{0xC0A8FFFF, 7701});
  CHECK(difusion(Subred{Direccion{0x0A000005, 0}, 30}, 1234) == Direccion{0x0A000007, 1234});
  CHECK(difusion(Subred{Direccion{0x0A000005, 0}, 8}, 7701) == Direccion{0x0AFFFFFF, 7701});
  CHECK(difusion(Subred{ipv6_de({0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0xFF, 0xFF, 192, 168, 1, 10}), 24}, 7701) ==
        Direccion{0xC0A801FF, 7701});
  CHECK_FALSE(difusion(Subred{Direccion{0x0A000005, 0}, 31}, 7701));
  CHECK_FALSE(difusion(Subred{Direccion{0x0A000005, 0}, 32}, 7701));
  CHECK_FALSE(difusion(Subred{Direccion{0x0A000005, 0}, 7}, 7701));
  CHECK_FALSE(difusion(Subred{Direccion{0x0A000005, 0}, 0}, 7701));
  CHECK_FALSE(difusion(Subred{Direccion{0x0A000005, 0}, 200}, 7701));
  CHECK_FALSE(difusion(Subred{ipv6_de({0xFE, 0x80, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1}), 64}, 7701));
}

TEST_CASE("Red local: dos sockets UDP comparten el puerto y pueden difundir") {
  const auto primero = ventrik::red::abrir_udp_compartido(Direccion{kLocal, 0});
  REQUIRE(primero.valido());
  const auto local = ventrik::red::direccion_local(primero);
  REQUIRE(local);
  const auto segundo = ventrik::red::abrir_udp_compartido(*local);
  REQUIRE(segundo.valido());
  CHECK(ventrik::red::direccion_local(segundo) == local);
  CHECK_FALSE(ventrik::red::abrir_udp(*local).valido());
  for (const auto* socket : {&primero, &segundo}) {
    BOOL difunde = FALSE;
    int largo = sizeof(difunde);
    REQUIRE(getsockopt(socket->get(), SOL_SOCKET, SO_BROADCAST, reinterpret_cast<char*>(&difunde), &largo) == 0);
    CHECK(difunde == TRUE);
  }
  const auto envia = ventrik::red::abrir_udp(Direccion{kLocal, 0});
  REQUIRE(envia.valido());
  const std::array<std::uint8_t, 3> datos = {1, 2, 3};
  REQUIRE(ventrik::red::enviar_a(envia, *local, datos));
  std::array<std::uint8_t, 8> lectura{};
  bool llego = false;
  for (int vuelta = 0; vuelta < 100 && !llego; ++vuelta) {
    for (const auto* socket : {&primero, &segundo}) {
      if (const auto recibido = ventrik::red::recibir_de(*socket, lectura)) {
        llego = recibido->largo == 3 && lectura[2] == 3;
      }
    }
    Sleep(10);
  }
  CHECK(llego);
}

namespace {

ventrik::servidor::DatosParaRedLocal datos_de_prueba(std::string nombre, std::uint16_t puerto) {
  ventrik::servidor::DatosParaRedLocal datos;
  datos.huella.fill(static_cast<std::uint8_t>(puerto & 0xFF));
  datos.puerto = puerto;
  datos.personas = 3;
  datos.tope = 10;
  datos.con_contrasena = true;
  datos.nombre = std::move(nombre);
  return datos;
}

ventrik::protocolo::PreguntaRedLocal pregunta_de_prueba(std::uint8_t primero) {
  ventrik::protocolo::PreguntaRedLocal pregunta;
  for (std::size_t i = 0; i < pregunta.numero.size(); ++i) {
    pregunta.numero[i] = static_cast<std::uint8_t>(primero + i);
  }
  return pregunta;
}

int respuestas_que_llegan(const ventrik::red::Socket& socket, std::chrono::milliseconds espera,
                          std::vector<ventrik::protocolo::RespuestaRedLocal>* leidas = nullptr) {
  int cuantas = 0;
  std::array<std::uint8_t, 512> lectura{};
  const auto fin = std::chrono::steady_clock::now() + espera;
  while (std::chrono::steady_clock::now() < fin) {
    const auto recibido = ventrik::red::recibir_de(socket, lectura);
    if (!recibido) {
      Sleep(5);
      continue;
    }
    CHECK(recibido->largo <= ventrik::protocolo::kBytesPreguntaRedLocal);
    const auto respuesta =
        ventrik::protocolo::leer_respuesta(gsl::span<const std::uint8_t>(lectura.data(), recibido->largo));
    REQUIRE(respuesta);
    if (leidas != nullptr) {
      leidas->push_back(*respuesta);
    }
    ++cuantas;
  }
  return cuantas;
}

}

TEST_CASE("Red local: el servidor contesta solo preguntas validas de la red local") {
  using ventrik::servidor::pregunta_de_red_local;
  const auto datos = datos_de_prueba("Sala de Bruno", 7700);
  const auto pregunta = pregunta_de_prueba(1);
  const auto armada = ventrik::protocolo::armar_pregunta(pregunta);
  const auto leida = pregunta_de_red_local(armada, Direccion{0xC0A8010A, 50000});
  REQUIRE(leida);
  CHECK(leida->numero == pregunta.numero);
  const auto respuesta = ventrik::servidor::respuesta_de_red_local(*leida, datos);
  REQUIRE_FALSE(respuesta.empty());
  CHECK(respuesta.size() <= armada.size());
  const auto vuelta = ventrik::protocolo::leer_respuesta(respuesta);
  REQUIRE(vuelta);
  CHECK(vuelta->numero == pregunta.numero);
  CHECK(vuelta->huella == datos.huella);
  CHECK(vuelta->puerto == 7700);
  CHECK(vuelta->personas == 3);
  CHECK(vuelta->tope == 10);
  CHECK(vuelta->con_contrasena);
  CHECK_FALSE(vuelta->solo_con_invitacion);
  CHECK(vuelta->nombre == "Sala de Bruno");
  CHECK(pregunta_de_red_local(armada, Direccion{kLocal, 50000}));
  CHECK_FALSE(pregunta_de_red_local(armada, Direccion{0x08080808, 50000}));
  CHECK_FALSE(pregunta_de_red_local(armada, Direccion{0xC8000001, 7701}));
  CHECK_FALSE(pregunta_de_red_local(armada, Direccion{0xC0A8010A, 0}));
  CHECK_FALSE(pregunta_de_red_local(gsl::span<const std::uint8_t>(armada).first(159), Direccion{0xC0A8010A, 50000}));
  std::vector<std::uint8_t> larga(armada.begin(), armada.end());
  larga.push_back(0);
  CHECK_FALSE(pregunta_de_red_local(larga, Direccion{0xC0A8010A, 50000}));
  CHECK_FALSE(pregunta_de_red_local(std::vector<std::uint8_t>(10000, 0), Direccion{0xC0A8010A, 50000}));
}

TEST_CASE("Red local: el servidor no contesta con un nombre invalido o un puerto bajo") {
  const auto pregunta = pregunta_de_prueba(9);
  CHECK(ventrik::servidor::respuesta_de_red_local(pregunta, datos_de_prueba(std::string(10000, 'a'), 7700)).empty());
  CHECK(ventrik::servidor::respuesta_de_red_local(pregunta, datos_de_prueba("Sala\xE2\x80\x8B" "falsa", 7700)).empty());
  CHECK(ventrik::servidor::respuesta_de_red_local(pregunta, datos_de_prueba("Sala", 80)).empty());
  const auto larga = ventrik::servidor::respuesta_de_red_local(pregunta, datos_de_prueba(std::string(32, 'x'), 7700));
  REQUIRE_FALSE(larga.empty());
  CHECK(larga.size() <= ventrik::protocolo::kBytesPreguntaRedLocal);
}

TEST_CASE("Red local: el anuncio no abre si el ajuste esta apagado") {
  ventrik::protocolo::ConfigDeRed config;
  config.aparecer_en_red_local = false;
  ventrik::servidor::AnuncioEnRedLocal anuncio;
  CHECK_FALSE(anuncio.abrir(config, Direccion{kLocal, 0}));
  CHECK(anuncio.socket() == nullptr);
  CHECK(anuncio.puerto() == 0);
  config.aparecer_en_red_local = true;
  REQUIRE(anuncio.abrir(config, Direccion{kLocal, 0}));
  CHECK(anuncio.socket() != nullptr);
  CHECK(anuncio.puerto() != 0);
  anuncio.cerrar();
  CHECK(anuncio.socket() == nullptr);
}

TEST_CASE("Red local: el anuncio contesta, ignora la basura y pide los datos solo si hace falta") {
  ventrik::protocolo::ConfigDeRed config;
  ventrik::servidor::AnuncioEnRedLocal anuncio;
  REQUIRE(anuncio.abrir(config, Direccion{kLocal, 0}));
  const Direccion destino{kLocal, anuncio.puerto()};
  const auto cliente = ventrik::red::abrir_udp(Direccion{kLocal, 0});
  REQUIRE(cliente.valido());
  int pedidos = 0;
  const auto datos = datos_de_prueba("Uno", 7700);
  const auto dar = [&] {
    ++pedidos;
    return datos;
  };
  anuncio.atender(dar, std::chrono::steady_clock::now());
  CHECK(pedidos == 0);
  const std::array<std::uint8_t, 4> basura = {'V', 'K', 'R', 'L'};
  for (int i = 0; i < 40; ++i) {
    REQUIRE(ventrik::red::enviar_a(cliente, destino, basura));
  }
  const auto pregunta = pregunta_de_prueba(5);
  REQUIRE(ventrik::red::enviar_a(cliente, destino, ventrik::protocolo::armar_pregunta(pregunta)));
  Sleep(50);
  const auto ahora = std::chrono::steady_clock::now();
  for (int i = 0; i < 3; ++i) {
    anuncio.atender(dar, ahora);
  }
  std::vector<ventrik::protocolo::RespuestaRedLocal> leidas;
  CHECK(respuestas_que_llegan(cliente, 300ms, &leidas) == 1);
  REQUIRE(leidas.size() == 1);
  CHECK(leidas[0].numero == pregunta.numero);
  CHECK(leidas[0].nombre == "Uno");
  CHECK(pedidos == 1);
}

TEST_CASE("Red local: el anuncio respeta el tope por segundo") {
  ventrik::protocolo::ConfigDeRed config;
  ventrik::servidor::AnuncioEnRedLocal anuncio;
  REQUIRE(anuncio.abrir(config, Direccion{kLocal, 0}));
  const Direccion destino{kLocal, anuncio.puerto()};
  const auto cliente = ventrik::red::abrir_udp(Direccion{kLocal, 0});
  REQUIRE(cliente.valido());
  const auto pregunta = ventrik::protocolo::armar_pregunta(pregunta_de_prueba(7));
  for (int i = 0; i < 40; ++i) {
    REQUIRE(ventrik::red::enviar_a(cliente, destino, pregunta));
  }
  Sleep(50);
  const auto ahora = std::chrono::steady_clock::now();
  for (int i = 0; i < 3; ++i) {
    anuncio.atender(datos_de_prueba("Dos", 7700), ahora);
  }
  CHECK(respuestas_que_llegan(cliente, 300ms) == 20);
  REQUIRE(ventrik::red::enviar_a(cliente, destino, pregunta));
  Sleep(50);
  anuncio.atender(datos_de_prueba("Dos", 7700), ahora + 1s);
  CHECK(respuestas_que_llegan(cliente, 300ms) == 1);
}

TEST_CASE("Red local: el anuncio comparte el puerto con otro anuncio") {
  ventrik::protocolo::ConfigDeRed config;
  ventrik::servidor::AnuncioEnRedLocal primero;
  ventrik::servidor::AnuncioEnRedLocal segundo;
  REQUIRE(primero.abrir(config, Direccion{kLocal, 0}));
  REQUIRE(segundo.abrir(config, Direccion{kLocal, primero.puerto()}));
  CHECK(segundo.puerto() == primero.puerto());
}

TEST_CASE("Red local: la cabecera del programa") {
  using namespace ventrik::cliente;
  static_assert(std::is_same_v<decltype(destinos_de_busqueda(std::declval<const std::vector<ventrik::red::Placa>&>(),
                                                             std::uint16_t{})),
                               std::vector<Direccion>>);
  static_assert(std::is_same_v<decltype(interpretar(std::declval<gsl::span<const std::uint8_t>>(),
                                                    std::declval<const Direccion&>(),
                                                    std::declval<const NumeroDeBusqueda&>(), std::uint32_t{})),
                               std::optional<Encontrado>>);
  static_assert(std::is_same_v<decltype(sumar(std::declval<std::vector<Encontrado>&>(), Encontrado{})), void>);
  static_assert(std::is_same_v<decltype(marcar(std::declval<std::vector<Encontrado>&>(),
                                               std::declval<const std::vector<ventrik::cliente::ServidorGuardado>&>())),
                               void>);
  static_assert(std::is_same_v<decltype(direcciones_por_puerto(std::declval<const std::vector<ventrik::red::Placa>&>())),
                               std::vector<Direccion>>);
  static_assert(std::is_same_v<decltype(Encontrado::huella_nueva), bool>);
  const Encontrado vacio;
  CHECK_FALSE(vacio.huella);
  CHECK_FALSE(vacio.huella_nueva);
  CHECK(kMaximoEncontrados == 64);
  CHECK(kUltimoPuertoDeBusqueda - kPrimerPuertoDeBusqueda == 10);
}

namespace {

ventrik::red::Placa placa_con(std::initializer_list<Subred> redes) {
  ventrik::red::Placa placa;
  for (const auto& red : redes) {
    placa.ips.push_back(ventrik::red::IpDePlaca{red, true});
  }
  return placa;
}

ventrik::cliente::Encontrado encontrado(std::uint32_t ip, std::optional<std::uint8_t> huella, std::string nombre) {
  ventrik::cliente::Encontrado nuevo;
  nuevo.direccion = Direccion{ip, 7700};
  if (huella) {
    ventrik::cifrado::Huella::Bytes bytes{};
    bytes.fill(*huella);
    nuevo.huella = bytes;
  }
  nuevo.nombre = std::move(nombre);
  return nuevo;
}

}

TEST_CASE("Red local: los destinos de la busqueda") {
  using ventrik::cliente::destinos_de_busqueda;
  const std::vector<ventrik::red::Placa> placas = {
      placa_con({Subred{Direccion{0xC0A8010A, 0}, 24},
                 Subred{ipv6_de({0xFE, 0x80, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1}), 64}}),
      placa_con({Subred{Direccion{0xC0A80114, 0}, 24}, Subred{Direccion{0x0A000005, 0}, 8},
                 Subred{Direccion{0x0A000006, 0}, 32}})};
  const auto destinos = destinos_de_busqueda(placas, 7701);
  REQUIRE(destinos.size() == 3);
  CHECK(destinos[0] == Direccion{0xFFFFFFFF, 7701});
  CHECK(destinos[1] == Direccion{0xC0A801FF, 7701});
  CHECK(destinos[2] == Direccion{0x0AFFFFFF, 7701});
  CHECK(destinos_de_busqueda({}, 9000) == std::vector<Direccion>{Direccion{0xFFFFFFFF, 9000}});
  std::vector<ventrik::red::Placa> muchas;
  for (std::uint32_t i = 0; i < 40; ++i) {
    muchas.push_back(placa_con({Subred{Direccion{0x0A000001 + (i << 8), 0}, 24}}));
  }
  const auto topadas = destinos_de_busqueda(muchas, 7701);
  CHECK(topadas.size() == ventrik::cliente::kMaximoDestinosDeBusqueda);
  CHECK(topadas[1] == Direccion{0x0A0000FF, 7701});
}

TEST_CASE("Red local: el programa interpreta solo respuestas de su pregunta y de la red local") {
  using ventrik::cliente::interpretar;
  ventrik::protocolo::RespuestaRedLocal respuesta;
  for (std::size_t i = 0; i < respuesta.numero.size(); ++i) {
    respuesta.numero[i] = static_cast<std::uint8_t>(i + 1);
  }
  respuesta.huella.fill(0x42);
  respuesta.puerto = 7705;
  respuesta.personas = 2;
  respuesta.tope = 50;
  respuesta.solo_con_invitacion = true;
  respuesta.nombre = "Sala";
  const auto datos = ventrik::protocolo::armar_respuesta(respuesta);
  REQUIRE_FALSE(datos.empty());
  const auto numero = respuesta.numero;
  const auto leido = interpretar(datos, Direccion{0xC0A8010A, 7701}, numero, 12);
  REQUIRE(leido);
  CHECK(leido->direccion == Direccion{0xC0A8010A, 7705});
  REQUIRE(leido->huella);
  CHECK(*leido->huella == respuesta.huella);
  CHECK(leido->nombre == "Sala");
  CHECK(leido->personas == 2);
  CHECK(leido->tope == 50);
  CHECK_FALSE(leido->con_contrasena);
  CHECK(leido->solo_con_invitacion);
  CHECK(leido->ping_ms == 12);
  CHECK_FALSE(leido->parece_falso);
  CHECK_FALSE(leido->nombre_repetido);
  const auto mapeado =
      interpretar(datos, ipv6_de({0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0xFF, 0xFF, 192, 168, 1, 10}), numero, 1);
  REQUIRE(mapeado);
  CHECK(mapeado->direccion == Direccion{0xC0A8010A, 7705});
  auto otro = numero;
  otro[0] ^= 1;
  CHECK_FALSE(interpretar(datos, Direccion{0xC0A8010A, 7701}, otro, 12));
  CHECK_FALSE(interpretar(datos, Direccion{0x08080808, 7701}, numero, 12));
  CHECK_FALSE(interpretar(gsl::span<const std::uint8_t>(datos).first(datos.size() - 1), Direccion{0xC0A8010A, 7701},
                          numero, 12));
  std::vector<std::uint8_t> enorme(datos.begin(), datos.end());
  enorme.resize(10000, 'a');
  CHECK_FALSE(interpretar(enorme, Direccion{0xC0A8010A, 7701}, numero, 12));
  CHECK_FALSE(interpretar({}, Direccion{0xC0A8010A, 7701}, numero, 12));
}

TEST_CASE("Red local: sumar no repite servidores y tiene tope") {
  using ventrik::cliente::sumar;
  std::vector<ventrik::cliente::Encontrado> lista;
  sumar(lista, encontrado(0xC0A8010A, 1, "A"));
  sumar(lista, encontrado(0xC0A8010A, 1, "A"));
  CHECK(lista.size() == 1);
  sumar(lista, encontrado(0xC0A8010A, std::nullopt, ""));
  CHECK(lista.size() == 1);
  CHECK(lista[0].huella);
  sumar(lista, encontrado(0xC0A8010B, std::nullopt, ""));
  CHECK(lista.size() == 2);
  sumar(lista, encontrado(0xC0A8010B, 2, "B"));
  REQUIRE(lista.size() == 2);
  REQUIRE(lista[1].huella);
  CHECK(lista[1].nombre == "B");
  sumar(lista, encontrado(0xC0A8010A, 3, "C"));
  CHECK(lista.size() == 3);
  for (std::uint32_t i = 0; i < 100; ++i) {
    sumar(lista, encontrado(0x0A000000 + i, static_cast<std::uint8_t>(i), "X"));
  }
  CHECK(lista.size() == ventrik::cliente::kMaximoEncontrados);
}

TEST_CASE("Red local: un servidor que se hace pasar por uno guardado queda marcado") {
  std::vector<ventrik::cliente::ServidorGuardado> guardados(1);
  guardados[0].direccion = Direccion{0xC0A8010A, 7700};
  guardados[0].huella.fill(1);
  guardados[0].nombre = "Tano";
  guardados[0].nombre_servidor = "Sala de Bruno";
  ventrik::cifrado::Huella::Bytes vieja{};
  vieja.fill(9);
  guardados[0].atras.push_back(vieja);
  std::vector<ventrik::cliente::Encontrado> lista = {
      encontrado(0xC0A8010A, 1, "Sala de Bruno"), encontrado(0xC0A80114, 2, "SALA DE BRUNO"),
      encontrado(0xC0A8010A, 3, "Otra"),          encontrado(0xC0A8011E, 4, "Libre"),
      encontrado(0xC0A8011F, 5, "Libre"),         encontrado(0xC0A80128, std::nullopt, ""),
      encontrado(0xC0A80129, std::nullopt, ""),   encontrado(0xC0A8012A, 9, "Sala de Bruno")};
  lista[3].parece_falso = true;
  lista[5].nombre_repetido = true;
  ventrik::cliente::marcar(lista, guardados);
  CHECK_FALSE(lista[0].parece_falso);
  CHECK(lista[1].parece_falso);
  CHECK(lista[2].parece_falso);
  CHECK_FALSE(lista[3].parece_falso);
  CHECK_FALSE(lista[4].parece_falso);
  CHECK_FALSE(lista[5].parece_falso);
  CHECK_FALSE(lista[6].parece_falso);
  CHECK_FALSE(lista[7].parece_falso);
  CHECK(lista[0].nombre_repetido);
  CHECK(lista[1].nombre_repetido);
  CHECK_FALSE(lista[2].nombre_repetido);
  CHECK(lista[3].nombre_repetido);
  CHECK(lista[4].nombre_repetido);
  CHECK_FALSE(lista[5].nombre_repetido);
  CHECK_FALSE(lista[6].nombre_repetido);
  CHECK(lista[7].nombre_repetido);
  CHECK_FALSE(lista[0].huella_nueva);
  CHECK(lista[1].huella_nueva);
  CHECK_FALSE(lista[5].huella_nueva);
  ventrik::cliente::marcar(lista, {});
  for (const auto& uno : lista) {
    CHECK_FALSE(uno.parece_falso);
    CHECK(uno.huella_nueva == uno.huella.has_value());
  }
}

TEST_CASE("Red local: el nombre se compara con el que dijo el servidor, no con el apodo, y sin espacios ni signos") {
  std::vector<ventrik::cliente::ServidorGuardado> guardados(1);
  guardados[0].direccion = Direccion{0xC0A8010A, 7700};
  guardados[0].huella.fill(1);
  guardados[0].nombre = "Sala de Bruno";
  guardados[0].nombre_servidor = "Otro";
  std::vector<ventrik::cliente::Encontrado> lista = {encontrado(0xC0A80114, 2, "Sala de Bruno")};
  ventrik::cliente::marcar(lista, guardados);
  CHECK_FALSE(lista[0].parece_falso);
  CHECK(lista[0].huella_nueva);
  guardados[0].nombre_servidor.clear();
  ventrik::cliente::marcar(lista, guardados);
  CHECK_FALSE(lista[0].parece_falso);
  guardados[0].nombre_servidor = "Sala de Bruno";
  lista = {encontrado(0xC0A80114, 2, "Sala de Bruno."), encontrado(0xC0A80115, 3, "SaladeBruno"),
           encontrado(0xC0A80116, 4, " sala-de_BRUNO! "), encontrado(0xC0A80117, 5, "Sala de Brunos"),
           encontrado(0xC0A80118, 6, "..."), encontrado(0xC0A80119, 7, "!!!")};
  ventrik::cliente::marcar(lista, guardados);
  CHECK(lista[0].parece_falso);
  CHECK(lista[1].parece_falso);
  CHECK(lista[2].parece_falso);
  CHECK_FALSE(lista[3].parece_falso);
  CHECK_FALSE(lista[4].parece_falso);
  CHECK_FALSE(lista[5].parece_falso);
  CHECK(lista[0].nombre_repetido);
  CHECK(lista[1].nombre_repetido);
  CHECK(lista[2].nombre_repetido);
  CHECK_FALSE(lista[3].nombre_repetido);
  CHECK_FALSE(lista[4].nombre_repetido);
  CHECK_FALSE(lista[5].nombre_repetido);
}

TEST_CASE("Red local: el nombre de fabrica de cualquier idioma no marca como falso, la direccion si") {
  REQUIRE(ventrik::cantidad_idiomas() >= 2);
  for (std::size_t i = 0; i < ventrik::cantidad_idiomas(); ++i) {
    const std::string de_fabrica(
        ventrik::texto(ventrik::Idioma{i}, ventrik::Clave::servidor_nombre_de_fabrica));
    std::vector<ventrik::cliente::ServidorGuardado> guardados(1);
    guardados[0].direccion = Direccion{0xC0A8010A, 7700};
    guardados[0].huella.fill(1);
    guardados[0].nombre_servidor = de_fabrica;
    std::vector<ventrik::cliente::Encontrado> lista = {
        encontrado(0xC0A80114, 2, de_fabrica), encontrado(0xC0A80115, 3, de_fabrica + "."),
        encontrado(0xC0A8010A, 4, "Otro"), encontrado(0xC0A80116, 5, "Sala de Bruno")};
    ventrik::cliente::marcar(lista, guardados);
    CHECK_FALSE(lista[0].parece_falso);
    CHECK_FALSE(lista[1].parece_falso);
    CHECK(lista[2].parece_falso);
    CHECK_FALSE(lista[3].parece_falso);
    CHECK(lista[0].huella_nueva);
    CHECK(lista[0].nombre_repetido);
    guardados[0].nombre_servidor = "Sala de Bruno";
    ventrik::cliente::marcar(lista, guardados);
    CHECK(lista[3].parece_falso);
  }
  std::vector<ventrik::cliente::ServidorGuardado> guardados(1);
  guardados[0].huella.fill(1);
  guardados[0].nombre_servidor = "Mi servidor";
  std::vector<ventrik::cliente::Encontrado> lista = {encontrado(0xC0A80114, 2, "My server"),
                                                     encontrado(0xC0A80115, 3, "Mi servidor")};
  ventrik::cliente::marcar(lista, guardados);
  CHECK_FALSE(lista[0].parece_falso);
  CHECK_FALSE(lista[1].parece_falso);
}

TEST_CASE("RedLocalMarcaNombreConLetraCirilica") {
  std::vector<ventrik::cliente::ServidorGuardado> guardados(1);
  guardados[0].direccion = Direccion{0xC0A8010A, 7700};
  guardados[0].huella.fill(1);
  guardados[0].nombre_servidor = "Escuadr\xC3\xB3n";
  std::vector<ventrik::cliente::Encontrado> lista = {
      encontrado(0xC0A80114, 2, "\xD0\x95" "scuadr\xC3\xB3n"), encontrado(0xC0A80115, 3, "Otro nombre")};
  ventrik::cliente::marcar(lista, guardados);
  CHECK(lista[0].parece_falso);
  CHECK_FALSE(lista[1].parece_falso);
}

TEST_CASE("RedLocalMarcaNombreConCeroPorO") {
  std::vector<ventrik::cliente::ServidorGuardado> guardados(1);
  guardados[0].direccion = Direccion{0xC0A8010A, 7700};
  guardados[0].huella.fill(1);
  guardados[0].nombre_servidor = "Sala de Bruno";
  std::vector<ventrik::cliente::Encontrado> lista = {encontrado(0xC0A80114, 2, "Sala de Brun0"),
                                                     encontrado(0xC0A80115, 3, "Sala de Bruna")};
  ventrik::cliente::marcar(lista, guardados);
  CHECK(lista[0].parece_falso);
  CHECK_FALSE(lista[1].parece_falso);
}

TEST_CASE("Red local: la difusion se pregunta solo en placas de la red local") {
  const std::vector<ventrik::red::Placa> placas = {
      placa_con({Subred{Direccion{0x08080808, 0}, 24}, Subred{Direccion{0xC0A8010A, 0}, 24}})};
  const auto destinos = ventrik::cliente::destinos_de_busqueda(placas, 7701);
  REQUIRE(destinos.size() == 2);
  CHECK(destinos[0] == Direccion{0xFFFFFFFF, 7701});
  CHECK(destinos[1] == Direccion{0xC0A801FF, 7701});
}

TEST_CASE("Red local: buscar por puerto empieza por la placa de salida y deja zerotier y tailscale al final") {
  using ventrik::cliente::direcciones_por_puerto;
  auto virtual_ = placa_con({Subred{Direccion{0xC0A83801, 0}, 24}});
  auto zerotier = placa_con({Subred{Direccion{0x0A930001, 0}, 24}});
  zerotier.tipo = ventrik::red::TipoDePlaca::zerotier;
  auto tailscale = placa_con({Subred{Direccion{0x0A940001, 0}, 24}});
  tailscale.tipo = ventrik::red::TipoDePlaca::tailscale;
  auto salida = placa_con({Subred{Direccion{0xC0A8010A, 0}, 24}});
  salida.de_salida = true;
  const auto primero = direcciones_por_puerto({virtual_, zerotier, salida});
  REQUIRE(primero.size() == ventrik::cliente::kMaximoIpsPorPuerto);
  CHECK(std::all_of(primero.begin(), primero.end(), [](const Direccion& ip) { return (ip.ipv4 >> 8) == 0xC0A801; }));
  const auto chicas = [](std::uint32_t ip) { return placa_con({Subred{Direccion{ip, 0}, 28}}); };
  auto comun = chicas(0xC0A83811);
  auto zt = chicas(0x0A930011);
  zt.tipo = ventrik::red::TipoDePlaca::zerotier;
  auto ts = chicas(0x0A940011);
  ts.tipo = ventrik::red::TipoDePlaca::tailscale;
  auto sal = chicas(0xC0A80111);
  sal.de_salida = true;
  const auto orden = direcciones_por_puerto({zt, ts, comun, sal});
  REQUIRE(orden.size() == 4 * 14);
  CHECK(orden[0] == Direccion{0xC0A80111, 0});
  CHECK(orden[14] == Direccion{0xC0A83811, 0});
  CHECK(orden[28] == Direccion{0x0A930011, 0});
  CHECK(orden[42] == Direccion{0x0A940011, 0});
}

TEST_CASE("Red local: buscar por puerto no sale de la red propia") {
  using ventrik::cliente::direcciones_por_puerto;
  const auto casa = direcciones_por_puerto({placa_con({Subred{Direccion{0xC0A8010A, 0}, 24}})});
  REQUIRE(casa.size() == 254);
  CHECK(casa.front() == Direccion{0xC0A80101, 0});
  CHECK(casa.back() == Direccion{0xC0A801FE, 0});
  for (const auto& ip : casa) {
    CHECK(ventrik::red::en_la_subred(ip, Subred{Direccion{0xC0A80100, 0}, 24}));
  }
  const auto grande = direcciones_por_puerto({placa_con({Subred{Direccion{0xAC100509, 0}, 16}})});
  REQUIRE(grande.size() == 254);
  CHECK(grande.front() == Direccion{0xAC100501, 0});
  CHECK(grande.back() == Direccion{0xAC1005FE, 0});
  const auto chica = direcciones_por_puerto({placa_con({Subred{Direccion{0xC0A80114, 0}, 28}})});
  REQUIRE(chica.size() == 14);
  CHECK(chica.front() == Direccion{0xC0A80111, 0});
  CHECK(chica.back() == Direccion{0xC0A8011E, 0});
  CHECK(direcciones_por_puerto({placa_con({Subred{Direccion{0x08080808, 0}, 24}})}).empty());
  CHECK(direcciones_por_puerto({placa_con({Subred{Direccion{0xC0A80114, 0}, 31}})}).empty());
  CHECK(direcciones_por_puerto({placa_con({Subred{Direccion{0xC0A80114, 0}, 32}})}).empty());
  CHECK(direcciones_por_puerto(
            {placa_con({Subred{ipv6_de({0xFE, 0x80, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1}), 64}})})
            .empty());
  const auto repetidas = direcciones_por_puerto({placa_con({Subred{Direccion{0xC0A8010A, 0}, 24}}),
                                                 placa_con({Subred{Direccion{0xC0A80114, 0}, 24}}),
                                                 placa_con({Subred{Direccion{0x0A000001, 0}, 24}})});
  CHECK(repetidas.size() == ventrik::cliente::kMaximoIpsPorPuerto);
  CHECK(std::all_of(repetidas.begin(), repetidas.end(),
                    [](const Direccion& ip) { return (ip.ipv4 >> 8) == 0xC0A801; }));
}

TEST_CASE("Red local: la cabecera de la busqueda") {
  using ventrik::cliente::BusquedaRedLocal;
  static_assert(!std::is_copy_constructible_v<BusquedaRedLocal>);
  static_assert(std::is_constructible_v<BusquedaRedLocal, std::function<void()>, std::chrono::milliseconds>);
  static_assert(std::is_same_v<decltype(std::declval<BusquedaRedLocal&>().buscar(BusquedaRedLocal::Destinos{})), bool>);
  static_assert(
      std::is_same_v<decltype(std::declval<BusquedaRedLocal&>().buscar_por_puerto(BusquedaRedLocal::Destinos{})), bool>);
  static_assert(std::is_same_v<decltype(std::declval<BusquedaRedLocal&>().novedades()),
                               std::optional<std::vector<ventrik::cliente::Encontrado>>>);
  static_assert(std::is_same_v<decltype(std::declval<const BusquedaRedLocal&>().buscando()), bool>);
  CHECK(ventrik::cliente::kEsperaPorPuerto.count() == 300);
}

namespace {

class AnunciosDePrueba {
 public:
  AnunciosDePrueba() {
    ventrik::protocolo::ConfigDeRed config;
    REQUIRE(uno_.abrir(config, Direccion{kLocal, 0}));
    REQUIRE(dos_.abrir(config, Direccion{kLocal, 0}));
    hilo_ = std::thread([this] {
      const auto datos_uno = datos_de_prueba("Uno", 7700);
      const auto datos_dos = datos_de_prueba("Dos", 7705);
      while (!fin_) {
        uno_.atender(datos_uno, std::chrono::steady_clock::now());
        dos_.atender(datos_dos, std::chrono::steady_clock::now());
        Sleep(5);
      }
    });
  }
  ~AnunciosDePrueba() {
    fin_ = true;
    hilo_.join();
  }
  AnunciosDePrueba(const AnunciosDePrueba&) = delete;
  AnunciosDePrueba& operator=(const AnunciosDePrueba&) = delete;

  std::vector<Direccion> destinos() const {
    return {Direccion{kLocal, uno_.puerto()}, Direccion{kLocal, dos_.puerto()}};
  }

 private:
  ventrik::servidor::AnuncioEnRedLocal uno_;
  ventrik::servidor::AnuncioEnRedLocal dos_;
  std::atomic<bool> fin_{false};
  std::thread hilo_;
};

bool esperar_que_termine(const ventrik::cliente::BusquedaRedLocal& busqueda, std::chrono::milliseconds tope) {
  const auto fin = std::chrono::steady_clock::now() + tope;
  while (busqueda.buscando() && std::chrono::steady_clock::now() < fin) {
    Sleep(10);
  }
  return !busqueda.buscando();
}

}

TEST_CASE("Red local: la busqueda encuentra dos servidores en la misma PC y avisa una vez") {
  AnunciosDePrueba anuncios;
  std::atomic<int> avisos{0};
  ventrik::cliente::BusquedaRedLocal busqueda([&avisos] { ++avisos; }, 400ms);
  CHECK_FALSE(busqueda.novedades());
  REQUIRE(busqueda.buscar([&anuncios] { return anuncios.destinos(); }));
  CHECK(busqueda.buscando());
  CHECK_FALSE(busqueda.buscar([&anuncios] { return anuncios.destinos(); }));
  CHECK_FALSE(busqueda.buscar_por_puerto([] { return std::vector<Direccion>{}; }));
  REQUIRE(esperar_que_termine(busqueda, 3s));
  for (int vuelta = 0; vuelta < 100 && avisos != 1; ++vuelta) {
    Sleep(10);
  }
  CHECK(avisos == 1);
  const auto encontrados = busqueda.novedades();
  REQUIRE(encontrados);
  REQUIRE(encontrados->size() == 2);
  std::vector<std::string> nombres = {(*encontrados)[0].nombre, (*encontrados)[1].nombre};
  std::sort(nombres.begin(), nombres.end());
  CHECK(nombres == std::vector<std::string>{"Dos", "Uno"});
  for (const auto& uno : *encontrados) {
    REQUIRE(uno.huella);
    CHECK(uno.direccion == Direccion{kLocal, uno.nombre == "Uno" ? std::uint16_t{7700} : std::uint16_t{7705}});
    CHECK(uno.ping_ms < 400);
  }
  CHECK_FALSE(busqueda.novedades());
  REQUIRE(busqueda.buscar([&anuncios] { return anuncios.destinos(); }));
  REQUIRE(esperar_que_termine(busqueda, 3s));
  const auto otra_vez = busqueda.novedades();
  REQUIRE(otra_vez);
  CHECK(otra_vez->size() == 2);
  for (int vuelta = 0; vuelta < 100 && avisos != 2; ++vuelta) {
    Sleep(10);
  }
  CHECK(avisos == 2);
}

TEST_CASE("Red local: cancelar corta la busqueda enseguida y la siguiente anda") {
  AnunciosDePrueba anuncios;
  std::atomic<int> avisos{0};
  ventrik::cliente::BusquedaRedLocal busqueda([&avisos] { ++avisos; }, 5s);
  static_assert(std::is_same_v<decltype(busqueda.cancelar()), void>);
  busqueda.cancelar();
  const auto antes = std::chrono::steady_clock::now();
  REQUIRE(busqueda.buscar([&anuncios] { return anuncios.destinos(); }));
  Sleep(300);
  CHECK(busqueda.buscando());
  busqueda.cancelar();
  REQUIRE(esperar_que_termine(busqueda, 2s));
  CHECK(std::chrono::steady_clock::now() - antes < 1500ms);
  for (int vuelta = 0; vuelta < 100 && avisos != 1; ++vuelta) {
    Sleep(10);
  }
  CHECK(avisos == 1);
  const auto primera = busqueda.novedades();
  REQUIRE(primera);
  CHECK(primera->size() == 2);
}

TEST_CASE("Red local: buscar de nuevo enseguida de cancelar arranca otra busqueda") {
  AnunciosDePrueba anuncios;
  ventrik::cliente::BusquedaRedLocal busqueda({}, 5s);
  REQUIRE(busqueda.buscar([&anuncios] { return anuncios.destinos(); }));
  Sleep(300);
  busqueda.cancelar();
  const auto antes = std::chrono::steady_clock::now();
  REQUIRE(busqueda.buscar([&anuncios] { return anuncios.destinos(); }));
  CHECK(std::chrono::steady_clock::now() - antes < 1500ms);
  Sleep(300);
  CHECK(busqueda.buscando());
  busqueda.cancelar();
  REQUIRE(esperar_que_termine(busqueda, 2s));
  const auto encontrados = busqueda.novedades();
  REQUIRE(encontrados);
  CHECK(encontrados->size() == 2);
}

TEST_CASE("Red local: buscar por puerto suma los puertos abiertos y buscar de nuevo los borra") {
  AnunciosDePrueba anuncios;
  const auto escucha = ventrik::red::escuchar(Direccion{kLocal, 0});
  REQUIRE(escucha.valido());
  const auto abierto = ventrik::red::direccion_local(escucha);
  REQUIRE(abierto);
  Direccion cerrado;
  {
    const auto otra = ventrik::red::escuchar(Direccion{kLocal, 0});
    REQUIRE(otra.valido());
    cerrado = *ventrik::red::direccion_local(otra);
  }
  ventrik::cliente::BusquedaRedLocal busqueda({}, 300ms);
  REQUIRE(busqueda.buscar([&anuncios] { return std::vector<Direccion>{anuncios.destinos()[0]}; }));
  REQUIRE(esperar_que_termine(busqueda, 3s));
  REQUIRE(busqueda.novedades());
  const auto antes = std::chrono::steady_clock::now();
  REQUIRE(busqueda.buscar_por_puerto([&] { return std::vector<Direccion>{*abierto, cerrado}; }));
  REQUIRE(esperar_que_termine(busqueda, 3s));
  CHECK(std::chrono::steady_clock::now() - antes < 2s);
  const auto encontrados = busqueda.novedades();
  REQUIRE(encontrados);
  REQUIRE(encontrados->size() == 2);
  CHECK((*encontrados)[0].nombre == "Uno");
  CHECK((*encontrados)[1].direccion == *abierto);
  CHECK_FALSE((*encontrados)[1].huella);
  REQUIRE(busqueda.buscar([] { return std::vector<Direccion>{}; }));
  REQUIRE(esperar_que_termine(busqueda, 3s));
  const auto vacia = busqueda.novedades();
  REQUIRE(vacia);
  CHECK(vacia->empty());
}

TEST_CASE("Red local: la busqueda por puerto prueba muchas direcciones de a tandas y corta rapido") {
  const auto escucha = ventrik::red::escuchar(Direccion{kLocal, 0});
  REQUIRE(escucha.valido());
  const auto abierto = ventrik::red::direccion_local(escucha);
  REQUIRE(abierto);
  std::vector<Direccion> destinos;
  for (std::uint32_t i = 2; i < 72; ++i) {
    destinos.push_back(Direccion{0x7F000000 + i, abierto->puerto});
  }
  destinos.push_back(*abierto);
  ventrik::cliente::BusquedaRedLocal busqueda({}, 300ms);
  const auto antes = std::chrono::steady_clock::now();
  REQUIRE(busqueda.buscar_por_puerto([&destinos] { return destinos; }));
  REQUIRE(esperar_que_termine(busqueda, 10s));
  const auto tandas = (destinos.size() + ventrik::cliente::kConexionesPorPuertoALaVez - 1) /
                      ventrik::cliente::kConexionesPorPuertoALaVez;
  CHECK(std::chrono::steady_clock::now() - antes < ventrik::cliente::kEsperaPorPuerto * tandas + 1500ms);
  const auto encontrados = busqueda.novedades();
  REQUIRE(encontrados);
  CHECK(std::any_of(encontrados->begin(), encontrados->end(),
                    [&](const ventrik::cliente::Encontrado& uno) { return uno.direccion == *abierto; }));
}

TEST_CASE("Red local: cerrar la busqueda mientras espera no tarda") {
  const auto mudo = ventrik::red::abrir_udp(Direccion{kLocal, 0});
  REQUIRE(mudo.valido());
  const auto destino = *ventrik::red::direccion_local(mudo);
  const auto antes = std::chrono::steady_clock::now();
  {
    ventrik::cliente::BusquedaRedLocal busqueda({}, 10s);
    REQUIRE(busqueda.buscar([destino] { return std::vector<Direccion>{destino}; }));
    Sleep(50);
  }
  CHECK(std::chrono::steady_clock::now() - antes < 1s);
}

TEST_CASE("Red local: la placa de salida es una sola") {
  static_assert(std::is_same_v<decltype(ventrik::red::Placa::de_salida), bool>);
  CHECK_FALSE(ventrik::red::Placa{}.de_salida);
  const auto placas = ventrik::red::placas();
  const auto de_salida =
      std::count_if(placas.begin(), placas.end(), [](const ventrik::red::Placa& placa) { return placa.de_salida; });
  CHECK(de_salida <= 1);
  DWORD indice = 0;
  if (GetBestInterface(htonl(0x08080808u), &indice) == NO_ERROR && !placas.empty()) {
    CHECK(de_salida == 1);
  }
}

TEST_CASE("Red local: la busqueda por puerto abre 8 conexiones a la vez en la version clasica y 32 en la moderna") {
#if defined(VENTRIK_CLASICA)
  CHECK(ventrik::cliente::kConexionesPorPuertoALaVez == 8);
#else
  CHECK(ventrik::cliente::kConexionesPorPuertoALaVez == 32);
#endif
}
