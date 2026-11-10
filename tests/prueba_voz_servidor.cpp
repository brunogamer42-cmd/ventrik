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
#include "server/voz.h"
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

struct Programa {
  Programa(Banco& banco, Direccion propia, const ClaveVoz& clave)
      : banco_(banco),
        propia(propia),
        config_(ConfigTls::para_voz_programa(clave.identidad, clave_de(clave.identidad))),
        enviar_([this](const Direccion&, gsl::span<const std::uint8_t> d) {
          banco_.hacia_servidor.emplace_back(this->propia, std::vector<std::uint8_t>(d.begin(), d.end()));
        }),
        sesion_(std::make_unique<SesionTls>(*config_, enviar_, kServidor)) {}

  void avanzar() {
    if (!listo) {
      listo = sesion_->apreton() == Paso::listo;
    }
  }

  void llegar(gsl::span<const std::uint8_t> datos) {
    sesion_->entregar(datos);
    if (!listo) {
      avanzar();
      return;
    }
    std::array<std::uint8_t, kMaximoDatagrama> leido{};
    std::size_t largo = 0;
    while (sesion_->leer(leido, largo) == Paso::listo) {
      const auto marco = separar_datagrama(gsl::span<const std::uint8_t>(leido).first(largo));
      REQUIRE(marco);
      if (const auto bajada = leer_mensaje<MedioBajada>(marco->cuerpo)) {
        recibidas.push_back(*bajada);
      } else if (const auto pong = leer_mensaje<Pong>(marco->cuerpo)) {
        pongs.push_back(pong->marca);
      }
    }
  }

  template <typename Mensaje>
  void mandar(const Mensaje& mensaje) {
    std::vector<std::uint8_t> datagrama;
    REQUIRE(armar_datagrama(mensaje, datagrama));
    mandar_crudo(datagrama);
  }

  void mandar_crudo(const std::vector<std::uint8_t>& datagrama) {
    std::size_t escritos = 0;
    REQUIRE(sesion_->escribir(datagrama, escritos) == Paso::listo);
  }

  Banco& banco_;
  Direccion propia;
  std::unique_ptr<ConfigTls> config_;
  ventrik::cifrado::EnviarDatagrama enviar_;
  std::unique_ptr<SesionTls> sesion_;
  bool listo = false;
  std::vector<MedioBajada> recibidas;
  std::vector<std::uint64_t> pongs;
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

ClaveVoz alta(Banco& banco, std::uint32_t id, std::uint32_t ip, std::uint32_t canal) {
  const auto clave = banco.voz.alta(id, ventrik::servidor::ip_de_tope(Direccion{ip, 0}), canal, banco.ahora, derivar);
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
}

TEST_CASE("El servidor ata la voz a la conexión y la reenvía solo a los demás del canal") {
  Banco banco;
  REQUIRE(banco.voz.ok());
  Programa a(banco, {0x0A000001, 5000}, alta(banco, 1, 0x0A000001, 1));
  const ClaveVoz primera = alta(banco, 2, 0x0A000002, 1);
  Programa b(banco, {0x0A000002, 5000}, primera);
  Programa c(banco, {0x0A000003, 5000}, alta(banco, 3, 0x0A000003, 2));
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

  const ClaveVoz vuelta = alta(banco, 2, 0x0A000002, 1);
  CHECK(vuelta.identidad != primera.identidad);
  Programa otra_vez(banco, {0x0A000002, 5001}, vuelta);
  bombear(banco, {&a, &otra_vez});
  a.mandar(voz(9));
  bombear(banco, {&a, &b, &c, &otra_vez});
  REQUIRE(otra_vez.recibidas.size() == 1);
  CHECK(otra_vez.recibidas[0].medio.numero == 9);
  CHECK(b.recibidas.size() == 1);
}

TEST_CASE("El servidor no reenvía la voz de quien tiene el micrófono silenciado ni a quien está sin audio") {
  Banco banco;
  REQUIRE(banco.voz.ok());
  Programa a(banco, {0x0A000001, 5000}, alta(banco, 1, 0x0A000001, 1));
  Programa b(banco, {0x0A000002, 5000}, alta(banco, 2, 0x0A000002, 1));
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

TEST_CASE("El servidor no le manda a nadie la voz de quien silenció para sí") {
  Banco banco;
  REQUIRE(banco.voz.ok());
  Programa a(banco, {0x0A000001, 5000}, alta(banco, 1, 0x0A000001, 1));
  Programa b(banco, {0x0A000002, 5000}, alta(banco, 2, 0x0A000002, 1));
  Programa c(banco, {0x0A000003, 5000}, alta(banco, 3, 0x0A000003, 1));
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

TEST_CASE("Un susurro llega solo a sus destinos: personas de cualquier canal o todo un canal, respetando silencios") {
  Banco banco;
  REQUIRE(banco.voz.ok());
  Programa a(banco, {0x0A000001, 5000}, alta(banco, 1, 0x0A000001, 1));
  Programa b(banco, {0x0A000002, 5000}, alta(banco, 2, 0x0A000002, 1));
  Programa c(banco, {0x0A000003, 5000}, alta(banco, 3, 0x0A000003, 2));
  Programa d(banco, {0x0A000004, 5000}, alta(banco, 4, 0x0A000004, 3));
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

TEST_CASE("Una IP sin conexión no recibe respuesta y otra IP no puede usar una clave ajena") {
  Banco banco;
  const auto clave_a = alta(banco, 1, 0x0A000001, 1);
  alta(banco, 4, 0x0A000004, 1);
  Programa extrano(banco, {0x09090909, 5000}, clave_a);
  extrano.avanzar();
  banco.al_servidor();
  CHECK(banco.hacia_programas.empty());
  Programa vecino(banco, {0x0A000004, 5000}, clave_a);
  bombear(banco, {&vecino});
  CHECK(banco.atadas.empty());
  CHECK_FALSE(banco.voz.tiene_voz(1));
  CHECK_FALSE(banco.voz.tiene_voz(4));
}

TEST_CASE("Hay tope de saludos a medio hacer por IP, y vencen") {
  Banco banco;
  const auto clave = alta(banco, 1, 0x0A000001, 1);
  std::vector<std::unique_ptr<Programa>> programas;
  for (std::uint16_t puerto = 1; puerto <= 6; ++puerto) {
    programas.push_back(std::make_unique<Programa>(banco, Direccion{0x0A000001, puerto}, clave));
    hasta_pendiente(banco, *programas.back());
  }
  CHECK(banco.voz.pendientes() == 4);
  banco.ahora += 11s;
  banco.voz.revisar(banco.ahora);
  CHECK(banco.voz.pendientes() == 0);
}

TEST_CASE("Hay tope de paquetes de voz por persona") {
  Banco banco;
  Programa a(banco, {0x0A000001, 5000}, alta(banco, 1, 0x0A000001, 1));
  Programa b(banco, {0x0A000002, 5000}, alta(banco, 2, 0x0A000002, 1));
  bombear(banco, {&a, &b});
  for (std::uint16_t numero = 0; numero < 100; ++numero) {
    a.mandar(voz(numero));
  }
  bombear(banco, {&a, &b});
  CHECK(b.recibidas.size() == 25);
}

TEST_CASE("La clave rota, la vieja deja de servir y la sesión quieta se cierra") {
  OpcionesVoz opciones;
  opciones.rotacion = 10s;
  Banco banco(opciones);
  const auto vieja = alta(banco, 1, 0x0A000001, 1);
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

TEST_CASE("Un saludo nuevo desde la misma dirección reemplaza la sesión vieja") {
  Banco banco;
  const auto clave = alta(banco, 1, 0x0A000001, 1);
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

TEST_CASE("Un saludo falso desde la dirección de alguien no le corta la voz") {
  Banco banco;
  Programa a(banco, {0x0A000001, 5000}, alta(banco, 1, 0x0A000001, 1));
  Programa b(banco, {0x0A000002, 5000}, alta(banco, 2, 0x0A000002, 1));
  bombear(banco, {&a, &b});
  REQUIRE(banco.voz.tiene_voz(1));
  const std::vector<std::vector<std::uint8_t>> falsos = {
      {0x16, 0xFE, 0xFD, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1},
      {0x16, 0xFF, 0xFF, 0, 0, 0x13, 0, 0, 5, 0xFF, 0, 0, 0x12, 0xFF, 0xFF, 0xFF, 0xFF, 0xF7,
       0x0A, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0x32},
      {0x16, 0xFF, 0xFF, 0, 0, 0, 0, 0, 3, 0x5D, 0, 0, 0, 0, 0, 0, 0x5D, 0, 0, 0, 0, 1, 0, 0, 0x5D,
       0, 0, 0, 0, 0, 0, 0}};
  for (const auto& falso : falsos) {
    banco.voz.recibir(a.propia, falso, banco.ahora);
    CHECK(banco.voz.tiene_voz(1));
  }
  a.mandar(voz(1));
  bombear(banco, {&a, &b});
  CHECK(b.recibidas.size() == 1);
}

TEST_CASE("Un medio de un tipo o flujo que el servidor no conoce se descarta sin cortar la voz") {
  Banco banco;
  Programa a(banco, {0x0A000001, 5000}, alta(banco, 1, 0x0A000001, 1));
  Programa b(banco, {0x0A000002, 5000}, alta(banco, 2, 0x0A000002, 1));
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

TEST_CASE("Ajustar la voz acerca la próxima renovación, marca el tamaño fijo en la clave y cambia el algoritmo de las sesiones nuevas") {
  Banco banco;
  const ClaveVoz primera = alta(banco, 1, 0x0A000001, 1);
  CHECK_FALSE(primera.voz_fija);
  CHECK(banco.voz.revisar(banco.ahora + std::chrono::minutes(20)).empty());
  banco.voz.ajustar(std::chrono::minutes(15), ventrik::Algoritmo::solo_chacha20, true, banco.ahora);
  const auto vencidas = banco.voz.revisar(banco.ahora + std::chrono::minutes(17));
  REQUIRE(vencidas.size() == 1);
  CHECK(vencidas[0] == 1);
  const auto renovada = banco.voz.renovar(1, banco.ahora, derivar);
  REQUIRE(renovada);
  CHECK(renovada->voz_fija);
  CHECK(alta(banco, 2, 0x0A000002, 1).voz_fija);
  CHECK(banco.voz.ok());
}