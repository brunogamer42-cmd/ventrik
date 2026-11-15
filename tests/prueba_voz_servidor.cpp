#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <memory>
#include <thread>
#include <utility>
#include <vector>

#include "common/cifrado/tls.h"
#include "common/protocol/pedidos.h"
#include "common/protocol/relay.h"
#include "server/voz.h"
#include "voz_de_prueba.h"
#include <doctest/doctest.h>

using namespace std::chrono_literals;
using namespace ventrik::protocolo;
using ventrik::cifrado::ConfigTls;
using ventrik::cifrado::Paso;
using ventrik::cifrado::SesionTls;
using ventrik::red::Direccion;
using ventrik::servidor::Instante;
using ventrik::servidor::OpcionesVoz;
using ventrik::servidor::Voz;

namespace {
using Datagramas = std::vector<std::pair<Direccion, std::vector<std::uint8_t>>>;
const Direccion kServidor{0x0A000064, 7700};

std::array<std::uint8_t, 32> clave_de(gsl::span<const std::uint8_t> identidad) {
  std::array<std::uint8_t, 32> clave{};
  for (std::size_t i = 0; i < clave.size(); ++i) {
    clave[i] = static_cast<std::uint8_t>(identidad[i % identidad.size()] ^ 0x5A);
  }
  return clave;
}

bool derivar(gsl::span<const std::uint8_t> identidad, gsl::span<std::uint8_t> clave) {
  const auto calculada = clave_de(identidad);
  std::copy(calculada.begin(), calculada.end(), clave.begin());
  return true;
}

struct Banco {
  explicit Banco(OpcionesVoz opciones = {})
      : voz(opciones, [this](const Direccion& a, gsl::span<const std::uint8_t> d) {
          hacia_programas.emplace_back(a, std::vector<std::uint8_t>(d.begin(), d.end()));
        }) {}

  Instante ahora = Instante{} + 1000s;
  Datagramas hacia_programas;
  Datagramas hacia_servidor;
  std::vector<std::uint32_t> atadas;
  Voz voz;

  void al_servidor() {
    for (auto& [origen, datos] : std::exchange(hacia_servidor, {})) {
      if (const auto atada = voz.recibir(origen, datos, ahora)) {
        atadas.push_back(*atada);
      }
    }
  }
};

struct Programa : voz_de_prueba::ClienteDeVoz {
  Programa(Banco& banco, Direccion propia_nueva, const ClaveVoz& clave)
      : ClienteDeVoz(clave, clave_de(clave.identidad), kServidor,
                     [this, &banco](const Direccion&, gsl::span<const std::uint8_t> d) {
                       banco.hacia_servidor.emplace_back(propia, std::vector<std::uint8_t>(d.begin(), d.end()));
                     }),
        propia(propia_nueva) {}

  void llegar(gsl::span<const std::uint8_t> datos) { ClienteDeVoz::llegar(kServidor, datos); }

  Direccion propia;
};

void bombear(Banco& banco, std::vector<Programa*> programas, int vueltas = 20) {
  for (int vuelta = 0; vuelta < vueltas; ++vuelta) {
    for (auto* programa : programas) {
      programa->avanzar();
    }
    banco.al_servidor();
    for (auto& [destino, datos] : std::exchange(banco.hacia_programas, {})) {
      for (auto* programa : programas) {
        if (programa->propia == destino) {
          programa->llegar(datos);
        }
      }
    }
  }
}

ClaveVoz alta(Banco& banco, std::uint32_t id, std::uint32_t canal) {
  const auto clave = banco.voz.alta(id, canal, banco.ahora, derivar);
  REQUIRE(clave);
  return *clave;
}

void hasta_pendiente(Banco& banco, Programa& programa) {
  programa.avanzar();
  banco.al_servidor();
  for (auto& [destino, datos] : std::exchange(banco.hacia_programas, {})) {
    programa.llegar(datos);
  }
  banco.al_servidor();
  banco.hacia_programas.clear();
}

const std::vector<std::uint8_t> kOpus = {1, 2, 3};

MedioSubida voz(std::uint16_t numero) { return MedioSubida{{TipoFlujo::voz, 0, numero, kOpus}}; }

std::vector<std::uint8_t> con_numero(std::uint64_t numero, const std::vector<std::uint8_t>& resto) {
  std::vector<std::uint8_t> datagrama;
  REQUIRE(poner_numero(numero, resto, datagrama));
  return datagrama;
}
}

TEST_CASE("Voz servidor: El servidor ata la voz a la conexión y la reenvía solo a los demás del canal") {
  Banco banco;
  REQUIRE(banco.voz.ok());
  Programa a(banco, {0x0A000001, 5000}, alta(banco, 1, 1));
  const ClaveVoz primera = alta(banco, 2, 1);
  Programa b(banco, {0x0A000002, 5000}, primera);
  Programa c(banco, {0x0A000003, 5000}, alta(banco, 3, 2));
  bombear(banco, {&a, &b, &c});
  std::sort(banco.atadas.begin(), banco.atadas.end());
  REQUIRE(banco.atadas == std::vector<std::uint32_t>{1, 2, 3});
  a.mandar(voz(7));
  a.mandar(Ping{55});
  bombear(banco, {&a, &b, &c});
  REQUIRE(b.recibidas.size() == 1);
  CHECK(b.recibidas[0].origen == 1);
  CHECK(b.recibidas[0].medio.numero == 7);
  CHECK(b.recibidas[0].medio.datos == kOpus);
  CHECK(a.recibidas.empty());
  CHECK(c.recibidas.empty());
  CHECK(a.pongs == std::vector<std::uint64_t>{55});
  banco.voz.mover(3, 1);
  banco.voz.baja(2);
  CHECK_FALSE(banco.voz.tiene_voz(2));
  a.mandar(voz(8));
  bombear(banco, {&a, &b, &c});
  CHECK(b.recibidas.size() == 1);
  REQUIRE(c.recibidas.size() == 1);
  CHECK(c.recibidas[0].origen == 1);

  const ClaveVoz vuelta = alta(banco, 2, 1);
  CHECK(vuelta.identidad != primera.identidad);
  Programa otra_vez(banco, {0x0A000002, 5001}, vuelta);
  bombear(banco, {&a, &otra_vez});
  a.mandar(voz(9));
  bombear(banco, {&a, &b, &c, &otra_vez});
  REQUIRE(otra_vez.recibidas.size() == 1);
  CHECK(otra_vez.recibidas[0].medio.numero == 9);
  CHECK(b.recibidas.size() == 1);
}

TEST_CASE("Voz servidor: El servidor no reenvía la voz de quien tiene el micrófono silenciado ni a quien está sin audio") {
  Banco banco;
  REQUIRE(banco.voz.ok());
  Programa a(banco, {0x0A000001, 5000}, alta(banco, 1, 1));
  Programa b(banco, {0x0A000002, 5000}, alta(banco, 2, 1));
  bombear(banco, {&a, &b});
  banco.voz.silencio(1, kSilencioMicrofono);
  a.mandar(voz(1));
  bombear(banco, {&a, &b});
  CHECK(b.recibidas.empty());
  banco.voz.silencio(1, 0);
  banco.voz.silencio(2, kSilencioMicrofono | kSilencioAudio);
  a.mandar(voz(2));
  bombear(banco, {&a, &b});
  CHECK(b.recibidas.empty());
  banco.voz.silencio(2, 0);
  a.mandar(voz(3));
  bombear(banco, {&a, &b});
  REQUIRE(b.recibidas.size() == 1);
  CHECK(b.recibidas[0].medio.numero == 3);
}

TEST_CASE("Voz servidor: El servidor no le manda a nadie la voz de quien silenció para sí") {
  Banco banco;
  REQUIRE(banco.voz.ok());
  Programa a(banco, {0x0A000001, 5000}, alta(banco, 1, 1));
  Programa b(banco, {0x0A000002, 5000}, alta(banco, 2, 1));
  Programa c(banco, {0x0A000003, 5000}, alta(banco, 3, 1));
  bombear(banco, {&a, &b, &c});
  banco.voz.silenciados(2, {1, 4});
  a.mandar(voz(1));
  c.mandar(voz(1));
  bombear(banco, {&a, &b, &c});
  REQUIRE(b.recibidas.size() == 1);
  CHECK(b.recibidas[0].origen == 3);
  CHECK(c.recibidas.size() == 1);
  banco.voz.silenciados(2, {});
  a.mandar(voz(2));
  bombear(banco, {&a, &b, &c});
  REQUIRE(b.recibidas.size() == 2);
  CHECK(b.recibidas[1].origen == 1);
}

TEST_CASE("Voz servidor: Un susurro llega solo a sus destinos: personas de cualquier canal o todo un canal, respetando silencios") {
  Banco banco;
  REQUIRE(banco.voz.ok());
  Programa a(banco, {0x0A000001, 5000}, alta(banco, 1, 1));
  Programa b(banco, {0x0A000002, 5000}, alta(banco, 2, 1));
  Programa c(banco, {0x0A000003, 5000}, alta(banco, 3, 2));
  Programa d(banco, {0x0A000004, 5000}, alta(banco, 4, 3));
  bombear(banco, {&a, &b, &c, &d});
  ventrik::servidor::Susurros susurros{};
  susurros[0] = {1, 0, {3}};
  susurros[1] = {2, 3, {}};
  banco.voz.susurros(1, susurros);
  const auto susurrar = [&](std::uint8_t flujo, std::uint16_t numero) {
    a.mandar(MedioSubida{{TipoFlujo::voz, flujo, numero, kOpus}});
    bombear(banco, {&a, &b, &c, &d});
  };
  susurrar(1, 1);
  CHECK(b.recibidas.empty());
  REQUIRE(c.recibidas.size() == 1);
  CHECK(c.recibidas[0].origen == 1);
  CHECK(c.recibidas[0].medio.flujo == 1);
  CHECK(d.recibidas.empty());
  susurrar(2, 1);
  REQUIRE(d.recibidas.size() == 1);
  CHECK(d.recibidas[0].medio.flujo == 2);
  CHECK(c.recibidas.size() == 1);
  CHECK(b.recibidas.empty());
  susurrar(3, 1);
  CHECK(b.recibidas.empty());
  CHECK(c.recibidas.size() == 1);
  CHECK(d.recibidas.size() == 1);
  banco.voz.silenciados(3, {1});
  banco.voz.silencio(4, kSilencioMicrofono | kSilencioAudio);
  susurrar(1, 2);
  susurrar(2, 2);
  CHECK(c.recibidas.size() == 1);
  CHECK(d.recibidas.size() == 1);
  a.mandar(voz(5));
  bombear(banco, {&a, &b, &c, &d});
  REQUIRE(b.recibidas.size() == 1);
  CHECK(b.recibidas[0].medio.flujo == 0);
  banco.voz.silencio(1, kSilencioMicrofono);
  banco.voz.silenciados(3, {});
  susurrar(1, 3);
  CHECK(c.recibidas.size() == 1);
}

TEST_CASE("Voz numero desconocido no contesta ni guarda nada") {
  Banco banco;
  const auto clave = alta(banco, 1, 1);
  ClaveVoz ajena = clave;
  ajena.numero = clave.numero ^ 0x0100;
  const Direccion extrana{0x09090909, 5000};
  Programa extrano(banco, extrana, ajena);
  extrano.avanzar();
  banco.al_servidor();
  const std::vector<std::uint8_t> saludo = {0x16, 0xFE, 0xFD, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1};
  std::vector<std::uint8_t> cero(8, 0);
  cero.insert(cero.end(), saludo.begin(), saludo.end());
  auto solo_numero = con_numero(clave.numero, saludo);
  solo_numero.resize(8);
  CHECK_FALSE(banco.voz.recibir(extrana, cero, banco.ahora));
  CHECK_FALSE(banco.voz.recibir(extrana, solo_numero, banco.ahora));
  CHECK_FALSE(banco.voz.recibir(extrana, std::vector<std::uint8_t>{1, 2, 3}, banco.ahora));
  CHECK_FALSE(banco.voz.recibir(extrana, con_numero(clave.numero, {0, 1, 2}), banco.ahora));
  CHECK(banco.hacia_programas.empty());
  CHECK(banco.voz.pendientes() == 0);
  CHECK_FALSE(banco.voz.tiene_voz(1));
}

TEST_CASE("Voz numero de otro desde otra direccion: el atacante no recibe nada y la voz sigue en su lugar") {
  Banco banco;
  Programa a(banco, {0x0A000001, 5000}, alta(banco, 1, 1));
  Programa b(banco, {0x0A000002, 5000}, alta(banco, 2, 1));
  bombear(banco, {&a, &b});
  REQUIRE(banco.voz.tiene_voz(1));
  const Direccion atacante{0x09090909, 5000};
  const auto al_atacante = [&] {
    return std::any_of(banco.hacia_programas.begin(), banco.hacia_programas.end(),
                       [&](const auto& salida) { return salida.first == atacante; });
  };
  const std::vector<std::uint8_t> falso = {23, 0xFE, 0xFD, 0, 1, 0, 0, 0, 0, 0, 9, 0, 8, 1, 2, 3, 4, 5, 6, 7, 8};
  banco.voz.recibir(atacante, con_numero(a.numero, falso), banco.ahora);
  CHECK_FALSE(al_atacante());
  a.mandar(voz(1));
  REQUIRE(banco.hacia_servidor.size() == 1);
  const auto grabado = banco.hacia_servidor.front().second;
  banco.al_servidor();
  banco.voz.recibir(atacante, grabado, banco.ahora);
  banco.voz.recibir(atacante, grabado, banco.ahora);
  CHECK_FALSE(al_atacante());
  bombear(banco, {&a, &b});
  CHECK(b.recibidas.size() == 1);
  b.mandar(voz(2));
  banco.al_servidor();
  CHECK_FALSE(al_atacante());
  bombear(banco, {&a, &b});
  REQUIRE(a.recibidas.size() == 1);
  CHECK(a.recibidas[0].medio.numero == 2);
  CHECK(banco.voz.tiene_voz(1));
}

TEST_CASE("Voz cambia de direccion: la voz va a la direccion nueva recien despues de un registro bueno desde ahi") {
  Banco banco;
  Programa a(banco, {0x0A000001, 5000}, alta(banco, 1, 1));
  Programa b(banco, {0x0A000002, 5000}, alta(banco, 2, 1));
  bombear(banco, {&a, &b});
  const Direccion vieja = a.propia;
  a.propia = Direccion{0x0A000011, 6000};
  b.mandar(voz(1));
  banco.al_servidor();
  REQUIRE(banco.hacia_programas.size() == 1);
  CHECK(banco.hacia_programas.front().first == vieja);
  banco.hacia_programas.clear();
  a.mandar(voz(2));
  bombear(banco, {&a, &b});
  REQUIRE(b.recibidas.size() == 1);
  CHECK(b.recibidas[0].medio.numero == 2);
  b.mandar(voz(3));
  a.mandar(Ping{9});
  bombear(banco, {&a, &b});
  REQUIRE(a.recibidas.size() == 1);
  CHECK(a.recibidas[0].medio.numero == 3);
  CHECK(a.pongs == std::vector<std::uint64_t>{9});
  CHECK(a.ajenos == 0);
}

TEST_CASE("Voz numero se conserva al renovar la clave") {
  Banco banco;
  const auto primera = alta(banco, 1, 1);
  const auto renovada = banco.voz.renovar(1, banco.ahora, derivar);
  REQUIRE(renovada);
  CHECK(renovada->numero == primera.numero);
  CHECK(banco.voz.numero_de(1) == primera.numero);
  Programa a(banco, {0x0A000001, 5000}, *renovada);
  bombear(banco, {&a});
  CHECK(banco.atadas == std::vector<std::uint32_t>{1});
}

TEST_CASE("Voz pendientes por numero: uno por numero, 64 en total, vencen, y diez de la misma IP se atan todos") {
  {
    Banco banco;
    const auto clave = alta(banco, 1, 1);
    std::vector<std::unique_ptr<Programa>> programas;
    for (std::uint16_t puerto = 1; puerto <= 6; ++puerto) {
      programas.push_back(std::make_unique<Programa>(banco, Direccion{0x0A000001, puerto}, clave));
      hasta_pendiente(banco, *programas.back());
    }
    CHECK(banco.voz.pendientes() == 1);
  }
  {
    Banco banco;
    std::vector<std::unique_ptr<Programa>> programas;
    for (std::uint32_t id = 1; id <= 70; ++id) {
      programas.push_back(std::make_unique<Programa>(banco, Direccion{0x0A000000 + id, 5000}, alta(banco, id, 1)));
      hasta_pendiente(banco, *programas.back());
    }
    CHECK(banco.voz.pendientes() == 64);
    banco.ahora += 11s;
    banco.voz.revisar(banco.ahora);
    CHECK(banco.voz.pendientes() == 0);
  }
  Banco banco;
  std::vector<std::unique_ptr<Programa>> programas;
  std::vector<Programa*> todos;
  for (std::uint32_t id = 1; id <= 10; ++id) {
    programas.push_back(std::make_unique<Programa>(
        banco, Direccion{0x0A000001, static_cast<std::uint16_t>(5000 + id)}, alta(banco, id, 1)));
    todos.push_back(programas.back().get());
  }
  bombear(banco, todos);
  CHECK(banco.atadas.size() == 10);
}

TEST_CASE("Voz servidor: Hay tope de paquetes de voz por persona") {
  Banco banco;
  Programa a(banco, {0x0A000001, 5000}, alta(banco, 1, 1));
  Programa b(banco, {0x0A000002, 5000}, alta(banco, 2, 1));
  bombear(banco, {&a, &b});
  for (std::uint16_t numero = 0; numero < 100; ++numero) {
    a.mandar(voz(numero));
  }
  bombear(banco, {&a, &b});
  CHECK(b.recibidas.size() == 25);
}

TEST_CASE("Voz servidor: La clave rota, la vieja deja de servir y la sesión quieta se cierra") {
  OpcionesVoz opciones;
  opciones.rotacion = 10s;
  Banco banco(opciones);
  const auto vieja = alta(banco, 1, 1);
  Programa a(banco, {0x0A000001, 5000}, vieja);
  bombear(banco, {&a});
  REQUIRE(banco.voz.tiene_voz(1));
  banco.ahora += 12s;
  REQUIRE(banco.voz.revisar(banco.ahora) == std::vector<std::uint32_t>{1});
  const auto nueva = banco.voz.renovar(1, banco.ahora, derivar);
  REQUIRE(nueva);
  CHECK(nueva->identidad != vieja.identidad);
  CHECK(banco.voz.tiene_voz(1));
  banco.atadas.clear();
  Programa con_la_vieja(banco, {0x0A000001, 5001}, vieja);
  bombear(banco, {&con_la_vieja});
  CHECK(banco.atadas.empty());
  Programa con_la_nueva(banco, {0x0A000001, 5002}, *nueva);
  bombear(banco, {&con_la_nueva});
  CHECK(banco.atadas == std::vector<std::uint32_t>{1});
  banco.ahora += 61s;
  banco.voz.revisar(banco.ahora);
  CHECK_FALSE(banco.voz.tiene_voz(1));
}

TEST_CASE("Voz servidor: Un saludo nuevo desde la misma dirección reemplaza la sesión vieja") {
  Banco banco;
  const auto clave = alta(banco, 1, 1);
  Programa a(banco, {0x0A000001, 5000}, clave);
  bombear(banco, {&a});
  REQUIRE(banco.atadas == std::vector<std::uint32_t>{1});
  Programa reiniciado(banco, {0x0A000001, 5000}, clave);
  const auto hasta = std::chrono::steady_clock::now() + 5s;
  while (banco.atadas.size() < 2 && std::chrono::steady_clock::now() < hasta) {
    bombear(banco, {&reiniciado}, 1);
    std::this_thread::sleep_for(20ms);
  }
  CHECK(banco.atadas == std::vector<std::uint32_t>{1, 1});
  CHECK(banco.voz.tiene_voz(1));
}

TEST_CASE("Voz servidor: Un saludo falso desde la dirección de alguien no le corta la voz") {
  Banco banco;
  Programa a(banco, {0x0A000001, 5000}, alta(banco, 1, 1));
  Programa b(banco, {0x0A000002, 5000}, alta(banco, 2, 1));
  bombear(banco, {&a, &b});
  REQUIRE(banco.voz.tiene_voz(1));
  const std::vector<std::vector<std::uint8_t>> falsos = {
      {0x16, 0xFE, 0xFD, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1},
      {0x16, 0xFF, 0xFF, 0, 0, 0x13, 0, 0, 5, 0xFF, 0, 0, 0x12, 0xFF, 0xFF, 0xFF, 0xFF, 0xF7,
       0x0A, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0x32},
      {0x16, 0xFF, 0xFF, 0, 0, 0, 0, 0, 3, 0x5D, 0, 0, 0, 0, 0, 0, 0x5D, 0, 0, 0, 0, 1, 0, 0, 0x5D,
       0, 0, 0, 0, 0, 0, 0}};
  for (const auto& falso : falsos) {
    banco.voz.recibir(a.propia, con_numero(a.numero, falso), banco.ahora);
    CHECK(banco.voz.tiene_voz(1));
  }
  a.mandar(voz(1));
  bombear(banco, {&a, &b});
  CHECK(b.recibidas.size() == 1);
}

TEST_CASE("Voz servidor: Un medio de un tipo o flujo que el servidor no conoce se descarta sin cortar la voz") {
  Banco banco;
  Programa a(banco, {0x0A000001, 5000}, alta(banco, 1, 1));
  Programa b(banco, {0x0A000002, 5000}, alta(banco, 2, 1));
  bombear(banco, {&a, &b});
  REQUIRE(banco.voz.tiene_voz(1));
  a.mandar_crudo({50, 0, 2, 0, 1, 0, 1, 0, 5});
  a.mandar_crudo({50, 0, 1, 7, 1, 0, 1, 0, 5});
  bombear(banco, {&a, &b});
  CHECK(b.recibidas.empty());
  CHECK(banco.voz.tiene_voz(1));
  a.mandar(voz(2));
  bombear(banco, {&a, &b});
  REQUIRE(b.recibidas.size() == 1);
  CHECK(b.recibidas[0].medio.numero == 2);
}

TEST_CASE("Voz servidor: Ajustar la voz acerca la próxima renovación, marca el tamaño fijo en la clave y cambia el algoritmo de las sesiones nuevas") {
  Banco banco;
  const ClaveVoz primera = alta(banco, 1, 1);
  CHECK_FALSE(primera.voz_fija);
  CHECK(banco.voz.revisar(banco.ahora + std::chrono::minutes(20)).empty());
  banco.voz.ajustar(std::chrono::minutes(15), ventrik::Algoritmo::solo_chacha20, true, banco.ahora);
  const auto vencidas = banco.voz.revisar(banco.ahora + std::chrono::minutes(17));
  REQUIRE(vencidas.size() == 1);
  CHECK(vencidas[0] == 1);
  const auto renovada = banco.voz.renovar(1, banco.ahora, derivar);
  REQUIRE(renovada);
  CHECK(renovada->voz_fija);
  CHECK(alta(banco, 2, 1).voz_fija);
  CHECK(banco.voz.ok());
}

TEST_CASE("Cookie de voz atado al numero: el cookie que se le dio a una direccion y un numero no abre otro numero") {
  std::array<std::uint8_t, 16> identidad{};
  identidad.fill(0x21);
  static const auto clave = clave_de(identidad);
  auto config_servidor = ConfigTls::para_voz_servidor(
      [](SesionTls&, gsl::span<const std::uint8_t>) { return gsl::span<const std::uint8_t>(clave); });
  auto config_programa = ConfigTls::para_voz_programa(identidad, clave);
  REQUIRE(config_servidor);
  REQUIRE(config_programa);
  const Direccion origen{0x0A000005, 40000};
  Datagramas al_servidor;
  Datagramas al_programa;
  const ventrik::cifrado::EnviarDatagrama hacia_servidor = [&al_servidor](const Direccion& a, gsl::span<const std::uint8_t> d) {
    al_servidor.emplace_back(a, std::vector<std::uint8_t>(d.begin(), d.end()));
  };
  const ventrik::cifrado::EnviarDatagrama hacia_programa = [&al_programa](const Direccion& a, gsl::span<const std::uint8_t> d) {
    al_programa.emplace_back(a, std::vector<std::uint8_t>(d.begin(), d.end()));
  };
  SesionTls programa(*config_programa, hacia_servidor, kServidor);
  SesionTls servidor(*config_servidor, hacia_programa, origen);

  CHECK(programa.apreton() == Paso::esperar_lectura);
  REQUIRE(al_servidor.size() == 1);
  const auto primero = std::exchange(al_servidor, {})[0].second;
  REQUIRE(servidor.reiniciar(origen, 111));
  servidor.entregar(primero);
  CHECK(servidor.apreton() != Paso::esperar_lectura);
  REQUIRE(al_programa.size() == 1);
  const auto verificacion = std::exchange(al_programa, {})[0].second;
  REQUIRE(verificacion.size() > 13);
  CHECK(verificacion[13] == 3);

  programa.entregar(verificacion);
  CHECK(programa.apreton() == Paso::esperar_lectura);
  REQUIRE(al_servidor.size() == 1);
  const auto con_cookie = std::exchange(al_servidor, {})[0].second;

  REQUIRE(servidor.reiniciar(origen, 222));
  servidor.entregar(con_cookie);
  CHECK(servidor.apreton() != Paso::esperar_lectura);
  REQUIRE_FALSE(al_programa.empty());
  const auto otra = std::exchange(al_programa, {})[0].second;
  REQUIRE(otra.size() > 13);
  CHECK(otra[13] == 3);

  REQUIRE(servidor.reiniciar(origen, 111));
  servidor.entregar(con_cookie);
  CHECK(servidor.apreton() == Paso::esperar_lectura);
  REQUIRE_FALSE(al_programa.empty());
  const auto hola = al_programa[0].second;
  REQUIRE(hola.size() > 13);
  CHECK(hola[13] == 2);
}

TEST_CASE("Voz numero distinto de cero y unico: 200 altas dan 200 numeros y el id repetido no entra") {
  Banco banco;
  std::vector<std::uint64_t> numeros;
  for (std::uint32_t id = 1; id <= 200; ++id) {
    const auto clave = banco.voz.alta(id, 1, banco.ahora, derivar);
    REQUIRE(clave);
    CHECK(clave->numero != 0);
    CHECK(clave->numero == banco.voz.numero_de(id));
    numeros.push_back(clave->numero);
  }
  std::sort(numeros.begin(), numeros.end());
  CHECK(std::adjacent_find(numeros.begin(), numeros.end()) == numeros.end());
  const auto de_siete = banco.voz.numero_de(7);
  CHECK_FALSE(banco.voz.alta(7, 1, banco.ahora, derivar));
  CHECK(banco.voz.numero_de(7) == de_siete);
  CHECK(banco.voz.numero_de(999) == 0);
  CHECK_FALSE(banco.voz.alta(201, 1, banco.ahora,
                             [](gsl::span<const std::uint8_t>, gsl::span<std::uint8_t>) { return false; }));
  CHECK(banco.voz.numero_de(201) == 0);
  CHECK_FALSE(banco.voz.tiene_voz(1));
}
