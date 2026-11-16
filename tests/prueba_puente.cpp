#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

#include "server/puente_consulta.h"
#include "server/puente_partes.h"
#include "server/puente_relay.h"
#include "common/cifrado/clave.h"
#include "common/protocol/marcos.h"
#include "common/protocol/relay.h"
#include "programa_falso_relay.h"
#include "relay_de_prueba.h"
#include "servidor_de_prueba.h"
#include "relay/servidores.h"
#include <doctest/doctest.h>

using namespace ventrik::servidor;

TEST_CASE("Puente partes: constantes y tipos") {
  CHECK(kPuentesAMedioAbrir == 4);
  CHECK(kSocketsDelPuente == 5);
  CHECK(kCodigosPorRelay == 100);
  CHECK(kPersonasEnEspera == 64);
  CHECK(kIntentosPorVuelta == 8192);
  CHECK(kPingDelPuente == std::chrono::seconds{60});
  CHECK(kAvisoDelPuente == std::chrono::seconds{25});
  CHECK(kPlazoDelPuente == std::chrono::seconds{10});
  CHECK(kEsperaMinimaDelPuente == std::chrono::seconds{2});
  CHECK(kEsperaMaximaDelPuente == std::chrono::seconds{300});
  NuevaPorRelay nueva;
  CHECK_FALSE(nueva.socket.valido());
  CHECK(nueva.pase == ventrik::protocolo::Pase32{});
  CHECK(std::is_move_constructible<NuevaPorRelay>::value);
  CHECK_FALSE(std::is_copy_constructible<NuevaPorRelay>::value);
  EnviarUdp enviar = [](const ventrik::red::Direccion&, gsl::span<const std::uint8_t> bytes) { return bytes.empty(); };
  PuedeEntrar puede = [](const ventrik::red::Direccion& ip) { return ip.puerto == 7; };
  CHECK(enviar({}, {}));
  CHECK(puede({0, 7}));
  CHECK_FALSE(puede({0, 8}));
  CHECK(std::is_class<EleccionDeRelay>::value);
}

TEST_CASE("Puente anotar: espera entre vueltas") {
  CHECK(espera_del_puente(0, 0) == std::chrono::seconds{2});
  CHECK(espera_del_puente(1, 0) == std::chrono::seconds{4});
  CHECK(espera_del_puente(7, 0) == std::chrono::seconds{256});
  CHECK(espera_del_puente(8, 0) == kEsperaMaximaDelPuente);
  CHECK(espera_del_puente(4000000000u, 0) == kEsperaMaximaDelPuente);
  auto anterior = std::chrono::seconds{0};
  for (std::uint32_t fallos = 0; fallos < 40; ++fallos) {
    const auto completa = espera_del_puente(fallos, 0);
    CHECK(completa >= anterior);
    anterior = completa;
    for (const std::uint32_t azar : {1u, 500u, 1000u, 0xFFFFFFFFu, 12345u}) {
      const auto espera = espera_del_puente(fallos, azar);
      CHECK(espera <= completa);
      CHECK(espera.count() * 4 >= completa.count() * 3);
      CHECK(espera <= kEsperaMaximaDelPuente);
    }
  }
}

TEST_CASE("Puente anotar: la prueba de trabajo por tandas y la anotacion que acepta el relay") {
  const auto servidor = prueba::identidad_nueva();
  const auto relay = prueba::identidad_nueva();
  const auto huella_publica = ventrik::cifrado::huella_de_publica(servidor.firmante().publica());
  REQUIRE(huella_publica);
  CHECK(huella_publica->bytes() == servidor.huella().bytes());
  ventrik::protocolo::RelayDesafio desafio;
  desafio.desafio.fill(0x5A);
  desafio.desafio[3] = 0x11;
  desafio.dificultad = 9;
  std::uint64_t esperada = 0;
  while (!ventrik::protocolo::prueba_de_trabajo_valida(desafio.desafio, huella_publica->bytes(), esperada,
                                                       desafio.dificultad)) {
    ++esperada;
  }
  std::uint64_t siguiente = 0;
  CHECK_FALSE(probar_tanda(desafio, huella_publica->bytes(), siguiente, 0));
  CHECK(siguiente == 0);
  std::optional<std::uint64_t> hallada;
  int tandas = 0;
  while (!hallada && tandas < 100000) {
    hallada = probar_tanda(desafio, huella_publica->bytes(), siguiente, 3);
    ++tandas;
  }
  REQUIRE(hallada);
  CHECK(*hallada == esperada);
  CHECK(siguiente == esperada);
  if (esperada >= 3) {
    CHECK(tandas > 1);
  }
  auto dificil = desafio;
  dificil.dificultad = ventrik::protocolo::kDificultadMaxima + 1;
  std::uint64_t otra = 7;
  CHECK_FALSE(probar_tanda(dificil, huella_publica->bytes(), otra, 100));
  CHECK(otra == 7);

  const auto anotar = armar_anotar(servidor, relay.huella().bytes(), desafio, *hallada);
  REQUIRE(anotar);
  CHECK(anotar->clave == servidor.firmante().publica());
  CHECK(anotar->prueba_de_trabajo == esperada);
  ventrik::relay::Desafio del_relay;
  del_relay.bytes = desafio.desafio;
  del_relay.dificultad = desafio.dificultad;
  del_relay.vence = std::chrono::steady_clock::now() + std::chrono::minutes(1);
  ventrik::cifrado::Huella::Bytes anotada{};
  CHECK_FALSE(ventrik::relay::revisar_anotar(*anotar, del_relay, relay.huella().bytes(),
                                             std::chrono::steady_clock::now(), anotada));
  CHECK(anotada == servidor.huella().bytes());
  const auto otro_relay = prueba::identidad_nueva();
  CHECK(ventrik::relay::revisar_anotar(*anotar, del_relay, otro_relay.huella().bytes(), std::chrono::steady_clock::now(),
                                       anotada) == ventrik::protocolo::MotivoRelay::firma_invalida);
}

namespace {

ventrik::protocolo::RelayConocido relay_por_ip(std::uint16_t puerto, std::uint8_t marca) {
  ventrik::protocolo::RelayConocido relay;
  relay.nombre = "R" + std::to_string(marca);
  relay.camino.tipo = ventrik::protocolo::TipoDeCamino::ipv4;
  relay.camino.direccion = {prueba::kLocal, puerto};
  relay.huella.fill(marca);
  return relay;
}

ventrik::protocolo::RelayConocido relay_por_nombre(const std::string& nombre, std::uint16_t puerto) {
  ventrik::protocolo::RelayConocido relay;
  relay.camino.tipo = ventrik::protocolo::TipoDeCamino::nombre;
  relay.camino.nombre = nombre;
  relay.camino.direccion.puerto = puerto;
  relay.huella.fill(0x33);
  return relay;
}

}

TEST_CASE("Puente eleccion: orden de la lista y espera entre vueltas") {
  const auto ahora = std::chrono::steady_clock::now();
  EleccionDeRelay eleccion;
  CHECK_FALSE(eleccion.siguiente(ahora));
  eleccion.empezar({relay_por_ip(1001, 1), relay_por_ip(1002, 2)}, ahora);
  auto primero = eleccion.siguiente(ahora);
  REQUIRE(primero);
  REQUIRE(primero->first.size() == 1);
  CHECK(primero->first[0].puerto == 1001);
  CHECK(primero->second.huella[0] == 1);
  eleccion.fallo(ahora);
  auto segundo = eleccion.siguiente(ahora);
  REQUIRE(segundo);
  CHECK(segundo->first[0].puerto == 1002);
  CHECK(segundo->second.nombre == "R2");
  eleccion.fallo(ahora);
  CHECK(eleccion.cuando() >= ahora + std::chrono::seconds(3));
  CHECK(eleccion.cuando() <= ahora + std::chrono::seconds(4));
  CHECK_FALSE(eleccion.siguiente(ahora + std::chrono::seconds(2)));
  auto otra_vuelta = eleccion.siguiente(eleccion.cuando());
  REQUIRE(otra_vuelta);
  CHECK(otra_vuelta->first[0].puerto == 1001);
  const auto despues = eleccion.cuando();
  eleccion.fallo(despues);
  eleccion.fallo(despues);
  CHECK(eleccion.cuando() >= despues + std::chrono::seconds(6));
  CHECK(eleccion.cuando() <= despues + std::chrono::seconds(8));
  eleccion.anda();
  const auto luego = eleccion.cuando();
  eleccion.fallo(luego);
  eleccion.fallo(luego);
  CHECK(eleccion.cuando() <= luego + std::chrono::seconds(4));
  eleccion.cerrar();
  CHECK_FALSE(eleccion.siguiente(luego + std::chrono::hours(1)));
}

TEST_CASE("Puente eleccion: un nombre se resuelve sin frenar y cerrar a mitad no rompe nada") {
  const auto ahora = std::chrono::steady_clock::now();
  {
    EleccionDeRelay eleccion;
    eleccion.empezar({relay_por_nombre("localhost", 4321)}, ahora);
    std::optional<std::pair<std::vector<ventrik::red::Direccion>, ventrik::protocolo::RelayConocido>> hallado;
    const auto limite = std::chrono::steady_clock::now() + std::chrono::seconds(10);
    while (!hallado && std::chrono::steady_clock::now() < limite) {
      const auto antes = std::chrono::steady_clock::now();
      hallado = eleccion.siguiente(std::chrono::steady_clock::now());
      CHECK(std::chrono::steady_clock::now() - antes < std::chrono::milliseconds(50));
      if (!hallado) {
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
      }
    }
    REQUIRE(hallado);
    REQUIRE_FALSE(hallado->first.empty());
    for (const auto& direccion : hallado->first) {
      CHECK(direccion.puerto == 4321);
    }
    CHECK(hallado->second.camino.nombre == "localhost");
  }
  for (int vez = 0; vez < 20; ++vez) {
    EleccionDeRelay eleccion;
    eleccion.empezar({relay_por_nombre("localhost", 4321)}, ahora);
    CHECK_FALSE(eleccion.siguiente(ahora));
    if (vez % 2 == 0) {
      eleccion.cerrar();
    }
  }
  std::this_thread::sleep_for(std::chrono::milliseconds(300));
}

namespace {

ventrik::protocolo::RelayConocido relay_de_prueba(const prueba::RelayDePrueba& relay) {
  auto conocido = relay_por_ip(relay.puerto(), 1);
  conocido.huella = relay.huella().bytes();
  return conocido;
}

using Fase = ConsultaAlRelay::Fase;

std::vector<Fase> llevar(ConsultaAlRelay& consulta, const std::function<bool()>& listo,
                         const std::function<void()>& del_otro_lado = {}) {
  std::vector<Fase> vistas{consulta.fase()};
  const auto limite = std::chrono::steady_clock::now() + std::chrono::seconds(15);
  while (!listo() && consulta.fase() != Fase::caida && std::chrono::steady_clock::now() < limite) {
    const auto antes = std::chrono::steady_clock::now();
    consulta.atender(antes);
    CHECK(std::chrono::steady_clock::now() - antes < std::chrono::milliseconds(50));
    if (vistas.back() != consulta.fase()) {
      vistas.push_back(consulta.fase());
    }
    if (del_otro_lado) {
      del_otro_lado();
    }
    if (consulta.espera(std::chrono::steady_clock::now()) > std::chrono::steady_clock::now()) {
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
  }
  return vistas;
}

bool vio(const std::vector<Fase>& vistas, Fase fase) {
  return std::find(vistas.begin(), vistas.end(), fase) != vistas.end();
}

template <typename Mensaje>
Fase contra_relay_falso(const Mensaje& mensaje) {
  auto identidad_relay = prueba::identidad_nueva();
  const auto servidor = prueba::identidad_nueva();
  const auto escucha = ventrik::red::escuchar({prueba::kLocal, 0});
  REQUIRE(escucha.valido());
  const auto donde = ventrik::red::direccion_local(escucha);
  REQUIRE(donde);
  auto conocido = relay_por_ip(donde->puerto, 1);
  conocido.huella = identidad_relay.huella().bytes();
  const auto config = ventrik::cifrado::ConfigTls::para_programa();
  ConsultaAlRelay consulta(conocido, {*donde}, *config, servidor, std::chrono::steady_clock::now());
  std::unique_ptr<prueba::PuntaTls> punta;
  bool mandado = false;
  llevar(consulta, [] { return false; }, [&] {
    if (!punta) {
      bool fallo = false;
      if (auto aceptado = ventrik::red::aceptar(escucha, fallo)) {
        punta = std::make_unique<prueba::PuntaTls>(std::move(aceptado->first),
                                                   ventrik::cifrado::ConfigTls::para_servidor(identidad_relay));
      }
      return;
    }
    if (!mandado && punta->apretar()) {
      std::vector<std::uint8_t> bytes;
      REQUIRE(ventrik::protocolo::armar_mensaje(mensaje, bytes));
      std::size_t hecho = 0;
      CHECK(punta->mandar(bytes, hecho));
      mandado = true;
    }
  });
  CHECK(mandado);
  return consulta.fase();
}

}

TEST_CASE("Puente consulta: se anota en el relay de prueba y recibe el testigo") {
  prueba::RelayDePrueba relay;
  const auto servidor = prueba::identidad_nueva();
  const auto config = ventrik::cifrado::ConfigTls::para_programa();
  ConsultaAlRelay consulta(relay_de_prueba(relay), {{prueba::kLocal, relay.puerto()}}, *config, servidor,
                           std::chrono::steady_clock::now());
  CHECK(consulta.fase() == Fase::conectando);
  REQUIRE(consulta.socket() != nullptr);
  const auto vistas = llevar(consulta, [&] { return consulta.fase() == Fase::anotada && consulta.testigo().has_value(); });
  REQUIRE(consulta.fase() == Fase::anotada);
  CHECK(vio(vistas, Fase::trabajando));
  REQUIRE(consulta.anotado());
  CHECK(consulta.anotado()->tope_personas > 0);
  CHECK(consulta.testigo());
  CHECK_FALSE(consulta.negada());
  CHECK(consulta.relay().huella == relay.huella().bytes());
  CHECK(consulta.tomar_personas().empty());
  const auto ahora = std::chrono::steady_clock::now();
  CHECK(consulta.espera(ahora) > ahora + std::chrono::seconds(50));
  CHECK(consulta.espera(ahora) <= ahora + kPingDelPuente);
}

TEST_CASE("Puente consulta: con otra huella se cae sin mostrarse") {
  prueba::RelayDePrueba relay;
  const auto servidor = prueba::identidad_nueva();
  const auto config = ventrik::cifrado::ConfigTls::para_programa();
  auto conocido = relay_de_prueba(relay);
  conocido.huella[5] ^= 0x40;
  ConsultaAlRelay consulta(conocido, {{prueba::kLocal, relay.puerto()}}, *config, servidor,
                           std::chrono::steady_clock::now());
  const auto vistas = llevar(consulta, [] { return false; });
  CHECK(consulta.fase() == Fase::caida);
  CHECK_FALSE(vio(vistas, Fase::esperando_desafio));
  CHECK_FALSE(vio(vistas, Fase::trabajando));
  CHECK_FALSE(vio(vistas, Fase::esperando_anotado));
  CHECK(consulta.socket() == nullptr);
}

TEST_CASE("Puente consulta: sin nadie escuchando o con mensajes fuera de lugar se cae") {
  const auto servidor = prueba::identidad_nueva();
  const auto config = ventrik::cifrado::ConfigTls::para_programa();
  auto escucha = ventrik::red::escuchar({prueba::kLocal, 0});
  const auto donde = ventrik::red::direccion_local(escucha);
  REQUIRE(donde);
  escucha = ventrik::red::Socket{};
  ConsultaAlRelay sin_nadie(relay_por_ip(donde->puerto, 1), {*donde}, *config, servidor, std::chrono::steady_clock::now());
  llevar(sin_nadie, [] { return false; });
  CHECK(sin_nadie.fase() == Fase::caida);

  ventrik::protocolo::RelayPersonaNueva persona;
  persona.pase.fill(0x21);
  CHECK(contra_relay_falso(persona) == Fase::caida);
  ventrik::protocolo::RelayNegado negado;
  negado.pedido = ventrik::protocolo::TipoMensaje::relay_anotar;
  negado.motivo = ventrik::protocolo::MotivoRelay::lleno;
  CHECK(contra_relay_falso(negado) == Fase::caida);
}

TEST_CASE("Puente datos: abre, manda el saludo con el pase y respeta el tope y el plazo") {
  auto escucha = ventrik::red::escuchar({prueba::kLocal, 0});
  REQUIRE(escucha.valido());
  const auto donde = ventrik::red::direccion_local(escucha);
  REQUIRE(donde);
  const std::vector<ventrik::red::Direccion> relay{*donde};
  const ventrik::red::Direccion ip{prueba::kLocal, 5555};
  ventrik::protocolo::Pase32 pase{};
  pase.fill(0x42);
  const auto ahora = std::chrono::steady_clock::now();
  DatosDelRelay datos;
  CHECK_FALSE(datos.abrir({}, pase, ip, ahora));
  REQUIRE(datos.abrir(relay, pase, ip, ahora));
  CHECK(datos.a_medio_abrir() == 1);
  CHECK(datos.sockets().size() == 1);
  std::vector<NuevaPorRelay> nuevas;
  for (const auto limite = std::chrono::steady_clock::now() + std::chrono::seconds(5);
       nuevas.empty() && std::chrono::steady_clock::now() < limite;) {
    datos.atender(std::chrono::steady_clock::now());
    nuevas = datos.tomar();
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
  REQUIRE(nuevas.size() == 1);
  CHECK(nuevas[0].socket.valido());
  CHECK(nuevas[0].pase == pase);
  CHECK(nuevas[0].ip.puerto == 5555);
  CHECK(datos.a_medio_abrir() == 0);
  CHECK(datos.tomar_fallidas().empty());
  std::optional<std::pair<ventrik::red::Socket, ventrik::red::Direccion>> aceptado;
  for (const auto limite = std::chrono::steady_clock::now() + std::chrono::seconds(5);
       !aceptado && std::chrono::steady_clock::now() < limite;) {
    bool fallo = false;
    aceptado = ventrik::red::aceptar(escucha, fallo);
  }
  REQUIRE(aceptado);
  std::vector<std::uint8_t> llego;
  for (const auto limite = std::chrono::steady_clock::now() + std::chrono::seconds(5);
       llego.size() < ventrik::protocolo::kBytesSaludoBinario && std::chrono::steady_clock::now() < limite;) {
    std::array<char, 64> parte{};
    const int leido = recv(static_cast<SOCKET>(aceptado->first.get()), parte.data(), static_cast<int>(parte.size()), 0);
    if (leido > 0) {
      llego.insert(llego.end(), parte.begin(), parte.begin() + leido);
    }
  }
  const auto esperado = ventrik::protocolo::armar_saludo({ventrik::protocolo::ClaseDeSaludo::datos, pase});
  CHECK(llego == std::vector<std::uint8_t>(esperado.begin(), esperado.end()));

  for (std::size_t vez = 0; vez < kPuentesAMedioAbrir; ++vez) {
    CHECK(datos.abrir(relay, pase, ip, ahora));
  }
  CHECK(datos.a_medio_abrir() == kPuentesAMedioAbrir);
  CHECK_FALSE(datos.abrir(relay, pase, ip, ahora));
  datos.atender(ahora + kPlazoDelPuente);
  CHECK(datos.a_medio_abrir() == 0);
  CHECK(datos.tomar().empty());
  const auto fallidas = datos.tomar_fallidas();
  CHECK(fallidas.size() == kPuentesAMedioAbrir);
  CHECK(std::all_of(fallidas.begin(), fallidas.end(), [&](const ventrik::protocolo::Pase32& una) { return una == pase; }));
  CHECK(datos.tomar_fallidas().empty());
  CHECK(datos.abrir(relay, pase, ip, ahora));
  datos.cerrar();
  CHECK(datos.a_medio_abrir() == 0);
  CHECK(datos.sockets().empty());
}

namespace {

class RelayFalso {
 public:
  explicit RelayFalso(std::uint16_t tope, std::optional<ventrik::protocolo::MotivoRelay> negar = std::nullopt,
                      std::uint16_t personas = 4)
      : identidad_(prueba::identidad_nueva()), escucha_(ventrik::red::escuchar({prueba::kLocal, 0})), tope_(tope),
        negar_(negar), personas_(personas) {
    REQUIRE(escucha_.valido());
    const auto donde = ventrik::red::direccion_local(escucha_);
    REQUIRE(donde);
    donde_ = *donde;
  }
  ventrik::protocolo::RelayConocido conocido() const {
    auto relay = relay_por_ip(donde_.puerto, 1);
    relay.huella = identidad_.huella().bytes();
    return relay;
  }
  const ventrik::red::Direccion& donde() const { return donde_; }
  const std::vector<std::vector<std::uint8_t>>& saludos() const { return saludos_; }
  ventrik::protocolo::Pase32 pase_de(std::uint16_t puerto) const {
    ventrik::protocolo::Pase32 pase{};
    pase.fill(static_cast<std::uint8_t>(puerto & 0xFF));
    return pase;
  }
  void soltar() { punta_.reset(); }
  std::vector<ventrik::protocolo::Marco> tomar_recibidos() { return std::exchange(recibidos_, {}); }
  void paso() {
    bool fallo = false;
    if (auto aceptado = ventrik::red::aceptar(escucha_, fallo)) {
      if (!punta_) {
        punta_ = std::make_unique<prueba::PuntaTls>(std::move(aceptado->first),
                                                    ventrik::cifrado::ConfigTls::para_servidor(identidad_));
      } else {
        datos_.push_back(std::move(aceptado->first));
        saludos_.emplace_back();
      }
    }
    if (punta_ && !saludado_ && punta_->apretar()) {
      saludado_ = true;
      if (negar_) {
        ventrik::protocolo::RelayNegado negado;
        negado.pedido = ventrik::protocolo::TipoMensaje::relay_anotar;
        negado.motivo = *negar_;
        mandar(negado);
      } else {
        ventrik::protocolo::RelayDesafio desafio;
        desafio.desafio.fill(7);
        mandar(desafio);
      }
    }
    if (punta_ && saludado_) {
      std::vector<std::uint8_t> llego;
      punta_->recibir(llego);
      gsl::span<const std::uint8_t> resto(llego);
      while (auto marco = ensamblador_.siguiente(resto)) {
        if (marco->tipo == static_cast<std::uint16_t>(ventrik::protocolo::TipoMensaje::relay_anotar)) {
          contestar();
        } else {
          recibidos_.push_back(std::move(*marco));
        }
      }
    }
    for (std::size_t i = 0; i < datos_.size(); ++i) {
      std::array<char, 64> parte{};
      const int leido = recv(static_cast<SOCKET>(datos_[i].get()), parte.data(), static_cast<int>(parte.size()), 0);
      if (leido > 0) {
        saludos_[i].insert(saludos_[i].end(), parte.begin(), parte.begin() + leido);
      }
    }
  }

 private:
  template <typename Mensaje>
  void mandar(const Mensaje& mensaje) {
    std::vector<std::uint8_t> bytes;
    REQUIRE(ventrik::protocolo::armar_mensaje(mensaje, bytes));
    std::size_t hecho = 0;
    CHECK(punta_->mandar(bytes, hecho));
  }
  void contestar() {
    ventrik::protocolo::RelayAnotado anotado;
    anotado.tope_personas = tope_;
    mandar(anotado);
    ventrik::protocolo::RelayTestigo testigo;
    testigo.testigo.fill(0x33);
    mandar(testigo);
    for (std::uint16_t puerto = 1000; puerto < 1000 + personas_; ++puerto) {
      ventrik::protocolo::RelayPersonaNueva persona;
      persona.pase = pase_de(puerto);
      persona.ip = {prueba::kLocal, puerto};
      mandar(persona);
    }
  }

  ventrik::cifrado::IdentidadServidor identidad_;
  ventrik::red::Socket escucha_;
  ventrik::red::Direccion donde_;
  std::uint16_t tope_;
  std::optional<ventrik::protocolo::MotivoRelay> negar_;
  std::uint16_t personas_;
  std::unique_ptr<prueba::PuntaTls> punta_;
  bool saludado_ = false;
  ventrik::protocolo::Ensamblador ensamblador_;
  std::vector<ventrik::red::Socket> datos_;
  std::vector<std::vector<std::uint8_t>> saludos_;
  std::vector<ventrik::protocolo::Marco> recibidos_;
};

struct Enviado {
  ventrik::red::Direccion destino;
  std::vector<std::uint8_t> bytes;
};

void llevar_puente(PuenteRelay& puente, RelayFalso& falso, std::vector<NuevaPorRelay>& nuevas,
                   const std::function<bool()>& listo) {
  const PuedeEntrar puede = [](const ventrik::red::Direccion& ip) { return ip.puerto != 1000; };
  const auto limite = std::chrono::steady_clock::now() + std::chrono::seconds(15);
  while (!listo() && std::chrono::steady_clock::now() < limite) {
    const auto antes = std::chrono::steady_clock::now();
    puente.atender(antes, puede);
    CHECK(std::chrono::steady_clock::now() - antes < std::chrono::milliseconds(50));
    for (auto& nueva : puente.tomar_nuevas()) {
      nuevas.push_back(std::move(nueva));
    }
    falso.paso();
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
}

}

TEST_CASE("Puente relay: se anota, avisa por UDP y deja pasar solo a quien puede entrar") {
  RelayFalso falso(2);
  const auto servidor = prueba::identidad_nueva();
  std::vector<Enviado> udp;
  const EnviarUdp enviar = [&udp](const ventrik::red::Direccion& destino, gsl::span<const std::uint8_t> bytes) {
    udp.push_back({destino, std::vector<std::uint8_t>(bytes.begin(), bytes.end())});
    return true;
  };
  PuenteRelay puente;
  puente.tope_de_conexiones(64);
  const auto ahora = std::chrono::steady_clock::now();
  ventrik::protocolo::ConfigDeRed config;
  config.relays = {falso.conocido()};
  CHECK_FALSE(puente.iniciar(config, servidor, enviar, ahora));
  CHECK(puente.estado() == ventrik::protocolo::EstadoRelay::apagado);
  CHECK(puente.espera(ahora) > ahora + std::chrono::seconds(60));
  config.usar_relay = true;
  REQUIRE(puente.iniciar(config, servidor, enviar, ahora));
  CHECK(puente.estado() == ventrik::protocolo::EstadoRelay::conectando);

  std::vector<NuevaPorRelay> nuevas;
  llevar_puente(puente, falso, nuevas, [&] {
    return nuevas.size() == 2 && falso.saludos().size() == 2 &&
           falso.saludos()[0].size() == ventrik::protocolo::kBytesSaludoBinario &&
           falso.saludos()[1].size() == ventrik::protocolo::kBytesSaludoBinario;
  });
  CHECK(puente.estado() == ventrik::protocolo::EstadoRelay::anotado);
  REQUIRE(nuevas.size() == 2);
  std::sort(nuevas.begin(), nuevas.end(),
            [](const NuevaPorRelay& a, const NuevaPorRelay& b) { return a.ip.puerto < b.ip.puerto; });
  CHECK(nuevas[0].ip.puerto == 1001);
  CHECK(nuevas[1].ip.puerto == 1002);
  CHECK(nuevas[0].pase == falso.pase_de(1001));
  CHECK(nuevas[1].pase == falso.pase_de(1002));
  REQUIRE(falso.saludos().size() == 2);
  for (const auto puerto : {std::uint16_t{1001}, std::uint16_t{1002}}) {
    const auto saludo = ventrik::protocolo::armar_saludo({ventrik::protocolo::ClaseDeSaludo::datos, falso.pase_de(puerto)});
    CHECK(std::count(falso.saludos().begin(), falso.saludos().end(), std::vector<std::uint8_t>(saludo.begin(), saludo.end())) == 1);
  }

  REQUIRE(udp.size() >= 2);
  CHECK(udp[0].destino == falso.donde());
  const auto testigo = ventrik::protocolo::leer_control_udp(udp[0].bytes);
  REQUIRE(testigo);
  CHECK(testigo->tipo == ventrik::protocolo::TipoDeControlUdp::testigo);
  std::array<std::uint8_t, ventrik::protocolo::kBytesValorDeSaludo> esperado{};
  esperado.fill(0x33);
  CHECK(testigo->valor == esperado);
  const auto mandados = udp.size();
  const auto despues = std::chrono::steady_clock::now();
  puente.atender(despues + std::chrono::seconds(30), [](const ventrik::red::Direccion&) { return true; });
  CHECK(udp.size() == mandados);
  CHECK(puente.para_leer().size() == 1);
  CHECK(puente.espera(despues) > despues + std::chrono::seconds(20));

  falso.soltar();
  llevar_puente(puente, falso, nuevas, [&] { return puente.estado() != ventrik::protocolo::EstadoRelay::anotado; });
  CHECK(puente.estado() == ventrik::protocolo::EstadoRelay::sin_respuesta);
  CHECK(puente.para_leer().empty());
  const auto luego = std::chrono::steady_clock::now();
  CHECK(puente.espera(luego) >= luego + std::chrono::seconds(1));
  puente.cerrar();
  CHECK(puente.estado() == ventrik::protocolo::EstadoRelay::apagado);
}

TEST_CASE("Puente relay: lleno y rechazado se muestran") {
  const auto servidor = prueba::identidad_nueva();
  const EnviarUdp enviar = [](const ventrik::red::Direccion&, gsl::span<const std::uint8_t>) { return true; };
  for (const auto motivo : {ventrik::protocolo::MotivoRelay::lleno, ventrik::protocolo::MotivoRelay::firma_invalida}) {
    RelayFalso falso(2, motivo);
    ventrik::protocolo::ConfigDeRed config;
    config.usar_relay = true;
    config.relays = {falso.conocido()};
    PuenteRelay puente;
    puente.tope_de_conexiones(64);
    REQUIRE(puente.iniciar(config, servidor, enviar, std::chrono::steady_clock::now()));
    std::vector<NuevaPorRelay> nuevas;
    llevar_puente(puente, falso, nuevas, [&] { return puente.estado() != ventrik::protocolo::EstadoRelay::conectando; });
    CHECK(puente.estado() == (motivo == ventrik::protocolo::MotivoRelay::lleno ? ventrik::protocolo::EstadoRelay::lleno
                                                                               : ventrik::protocolo::EstadoRelay::rechazado));
    CHECK(nuevas.empty());
  }
}

namespace {

template <typename Mensaje>
std::vector<Mensaje> de_tipo(const std::vector<ventrik::protocolo::Marco>& marcos) {
  std::vector<Mensaje> salida;
  for (const auto& marco : marcos) {
    if (marco.tipo == static_cast<std::uint16_t>(Mensaje::kTipo)) {
      const auto leido = ventrik::protocolo::leer_mensaje<Mensaje>(marco.cuerpo);
      REQUIRE(leido);
      salida.push_back(*leido);
    }
  }
  return salida;
}

std::vector<ventrik::protocolo::Marco> esperar_marcos(PuenteRelay& puente, RelayFalso& falso, std::size_t cuantos) {
  std::vector<ventrik::protocolo::Marco> marcos;
  std::vector<NuevaPorRelay> nuevas;
  llevar_puente(puente, falso, nuevas, [&] {
    for (auto& marco : falso.tomar_recibidos()) {
      marcos.push_back(std::move(marco));
    }
    return marcos.size() >= cuantos;
  });
  CHECK(nuevas.empty());
  return marcos;
}

HuellaLentaGuardada codigo(std::uint8_t marca, std::uint8_t otra = 0, std::uint64_t vence_ms = 0) {
  HuellaLentaGuardada guardada;
  guardada.huella_lenta.fill(marca);
  guardada.huella_lenta[1] = otra;
  guardada.vence_ms = vence_ms;
  return guardada;
}

}

TEST_CASE("Puente relay avisos: eco solo al relay, personas, voz y codigos por diferencia") {
  RelayFalso falso(2);
  const auto servidor = prueba::identidad_nueva();
  std::vector<Enviado> udp;
  const EnviarUdp enviar = [&udp](const ventrik::red::Direccion& destino, gsl::span<const std::uint8_t> bytes) {
    udp.push_back({destino, std::vector<std::uint8_t>(bytes.begin(), bytes.end())});
    return true;
  };
  ventrik::protocolo::ConfigDeRed config;
  config.usar_relay = true;
  config.relays = {falso.conocido()};
  PuenteRelay puente;
  puente.tope_de_conexiones(64);
  CHECK_FALSE(puente.anotado_en());
  CHECK_FALSE(puente.pide_codigos());
  REQUIRE(puente.iniciar(config, servidor, enviar, std::chrono::steady_clock::now()));
  std::vector<NuevaPorRelay> nuevas;
  llevar_puente(puente, falso, nuevas, [&] { return nuevas.size() == 2; });
  REQUIRE(nuevas.size() == 2);
  REQUIRE(puente.anotado_en());
  CHECK(*puente.anotado_en() == falso.conocido().huella);
  CHECK(puente.pide_codigos());
  CHECK_FALSE(puente.pide_codigos());

  udp.clear();
  const auto ahora = std::chrono::steady_clock::now();
  ventrik::protocolo::ControlUdp ida;
  ida.tipo = ventrik::protocolo::TipoDeControlUdp::ida_y_vuelta;
  ida.valor.fill(0x5A);
  auto otro = falso.donde();
  otro.puerto = static_cast<std::uint16_t>(otro.puerto + 1);
  puente.atender_control(ida, otro, ahora);
  ventrik::protocolo::ControlUdp aviso;
  puente.atender_control(aviso, falso.donde(), ahora);
  CHECK(udp.empty());
  puente.atender_control(ida, falso.donde(), ahora);
  REQUIRE(udp.size() == 1);
  CHECK(udp[0].destino == falso.donde());
  const auto eco = ventrik::protocolo::leer_control_udp(udp[0].bytes);
  REQUIRE(eco);
  CHECK(eco->tipo == ventrik::protocolo::TipoDeControlUdp::eco);
  CHECK(eco->valor == ida.valor);

  ventrik::protocolo::Pase32 ajeno{};
  ajeno.fill(0x99);
  udp.clear();
  puente.admitida(nuevas[0].pase);
  puente.admitida(ajeno);
  puente.cortar(nuevas[1].ip, 60);
  puente.cortar({prueba::kLocal, 1000}, 60);
  puente.alta_de_voz(nuevas[0].pase, 77);
  puente.alta_de_voz(ajeno, 78);
  puente.baja_de_voz(79);
  const std::vector<HuellaLentaGuardada> activos{codigo(1, 0, 5), codigo(2)};
  puente.codigos(activos);
  puente.codigos(activos);
  auto marcos = esperar_marcos(puente, falso, 5);
  CHECK(marcos.size() == 5);
  const auto admitidas = de_tipo<ventrik::protocolo::RelayAdmitida>(marcos);
  REQUIRE(admitidas.size() == 1);
  CHECK(admitidas[0].pase == nuevas[0].pase);
  const auto cortes = de_tipo<ventrik::protocolo::RelayCortar>(marcos);
  REQUIRE(cortes.size() == 1);
  CHECK(cortes[0].ip == nuevas[1].ip);
  CHECK(cortes[0].segundos == 60);
  const auto altas = de_tipo<ventrik::protocolo::RelayAltaDeVoz>(marcos);
  REQUIRE(altas.size() == 1);
  CHECK(altas[0].pase == nuevas[0].pase);
  CHECK(altas[0].numero == 77);
  const auto anotados = de_tipo<ventrik::protocolo::RelayAnotarCodigo>(marcos);
  REQUIRE(anotados.size() == 2);
  CHECK(anotados[0].huella_lenta == activos[0].huella_lenta);
  CHECK(anotados[0].vence_ms == 5);
  CHECK(anotados[1].huella_lenta == activos[1].huella_lenta);

  REQUIRE(udp.size() == 2);
  CHECK(ventrik::protocolo::leer_control_udp(udp[0].bytes)->tipo == ventrik::protocolo::TipoDeControlUdp::testigo);
  CHECK(ventrik::protocolo::leer_control_udp(udp[1].bytes)->tipo == ventrik::protocolo::TipoDeControlUdp::aviso);
  udp.clear();
  const PuedeEntrar todos = [](const ventrik::red::Direccion&) { return true; };
  const auto luego = std::chrono::steady_clock::now();
  CHECK(puente.espera(luego) <= luego + kAvisoDelPuente);
  puente.atender(luego + std::chrono::seconds(26), todos);
  CHECK(udp.size() == 2);
  udp.clear();

  puente.baja_de_voz(77);
  puente.salio(nuevas[0].pase);
  puente.admitida(nuevas[0].pase);
  puente.admitida(nuevas[1].pase);
  puente.codigos({codigo(2), codigo(3)});
  marcos = esperar_marcos(puente, falso, 4);
  CHECK(marcos.size() == 4);
  const auto bajas = de_tipo<ventrik::protocolo::RelayBajaDeVoz>(marcos);
  REQUIRE(bajas.size() == 1);
  CHECK(bajas[0].numero == 77);
  const auto otra_admitida = de_tipo<ventrik::protocolo::RelayAdmitida>(marcos);
  REQUIRE(otra_admitida.size() == 1);
  CHECK(otra_admitida[0].pase == nuevas[1].pase);
  const auto quitados = de_tipo<ventrik::protocolo::RelayQuitarCodigo>(marcos);
  REQUIRE(quitados.size() == 1);
  CHECK(quitados[0].huella_lenta == activos[0].huella_lenta);
  CHECK(de_tipo<ventrik::protocolo::RelayAnotarCodigo>(marcos).size() == 1);
  puente.atender(luego + std::chrono::seconds(52), todos);
  CHECK(udp.empty());

  std::vector<HuellaLentaGuardada> muchos;
  for (std::uint8_t i = 0; i < 150; ++i) {
    muchos.push_back(codigo(0xEE, i));
  }
  puente.codigos(muchos);
  marcos = esperar_marcos(puente, falso, kCodigosPorRelay + 2);
  CHECK(de_tipo<ventrik::protocolo::RelayQuitarCodigo>(marcos).size() == 2);
  CHECK(de_tipo<ventrik::protocolo::RelayAnotarCodigo>(marcos).size() == kCodigosPorRelay);
  puente.cerrar();
  CHECK_FALSE(puente.anotado_en());
}

TEST_CASE("Filtro6677 puente relay: nunca entrega mas personas que conexiones tiene el servidor") {
  const auto servidor = prueba::identidad_nueva();
  const EnviarUdp enviar = [](const ventrik::red::Direccion&, gsl::span<const std::uint8_t>) { return true; };
  for (const std::size_t tope : {std::size_t{0}, std::size_t{1}}) {
    RelayFalso falso(4);
    ventrik::protocolo::ConfigDeRed config;
    config.usar_relay = true;
    config.relays = {falso.conocido()};
    PuenteRelay puente;
    puente.tope_de_conexiones(tope);
    REQUIRE(puente.iniciar(config, servidor, enviar, std::chrono::steady_clock::now()));
    std::vector<NuevaPorRelay> nuevas;
    llevar_puente(puente, falso, nuevas, [&] {
      return puente.estado() == ventrik::protocolo::EstadoRelay::anotado && nuevas.size() >= tope;
    });
    CHECK(puente.estado() == ventrik::protocolo::EstadoRelay::anotado);
    const auto hasta = std::chrono::steady_clock::now() + std::chrono::milliseconds(500);
    llevar_puente(puente, falso, nuevas, [&] { return std::chrono::steady_clock::now() > hasta; });
    CHECK(nuevas.size() == tope);
    puente.cerrar();
  }
}

TEST_CASE("Filtro6682 puente relay: la prueba viaja al anotar y la voz no pasa del tope de numeros") {
  RelayFalso falso(2);
  const auto servidor = prueba::identidad_nueva();
  const EnviarUdp enviar = [](const ventrik::red::Direccion&, gsl::span<const std::uint8_t>) { return true; };
  ventrik::protocolo::ConfigDeRed config;
  config.usar_relay = true;
  config.relays = {falso.conocido()};
  PuenteRelay puente;
  puente.tope_de_conexiones(64);
  REQUIRE(puente.iniciar(config, servidor, enviar, std::chrono::steady_clock::now()));
  std::vector<NuevaPorRelay> nuevas;
  llevar_puente(puente, falso, nuevas, [&] { return nuevas.size() == 2; });
  REQUIRE(nuevas.size() == 2);
  const auto pase = nuevas[0].pase;
  for (std::uint64_t numero = 1; numero <= 1024; ++numero) {
    puente.alta_de_voz(pase, numero);
  }
  puente.alta_de_voz(pase, 1025);
  puente.alta_de_voz(pase, 5);
  puente.baja_de_voz(1025);
  puente.baja_de_voz(1);
  puente.alta_de_voz(pase, 1026);
  auto con_prueba = codigo(0x61, 0, 9);
  con_prueba.prueba.fill(0x42);
  puente.codigos({con_prueba});
  const auto marcos = esperar_marcos(puente, falso, 1028);
  CHECK(marcos.size() == 1028);
  const auto altas = de_tipo<ventrik::protocolo::RelayAltaDeVoz>(marcos);
  CHECK(altas.size() == 1026);
  CHECK(std::none_of(altas.begin(), altas.end(), [](const auto& alta) { return alta.numero == 1025; }));
  CHECK(std::count_if(altas.begin(), altas.end(), [](const auto& alta) { return alta.numero == 5; }) == 2);
  CHECK(std::count_if(altas.begin(), altas.end(), [](const auto& alta) { return alta.numero == 1026; }) == 1);
  const auto bajas = de_tipo<ventrik::protocolo::RelayBajaDeVoz>(marcos);
  REQUIRE(bajas.size() == 1);
  CHECK(bajas[0].numero == 1);
  const auto anotados = de_tipo<ventrik::protocolo::RelayAnotarCodigo>(marcos);
  REQUIRE(anotados.size() == 1);
  CHECK(anotados[0].huella_lenta == con_prueba.huella_lenta);
  CHECK(anotados[0].vence_ms == 9);
  CHECK(anotados[0].prueba == con_prueba.prueba);
  puente.cerrar();
}

TEST_CASE("Filtro69S01 puente relay: si llegan mas personas que puentes a medio abrir, las demas esperan su turno") {
  const auto servidor = prueba::identidad_nueva();
  const EnviarUdp enviar = [](const ventrik::red::Direccion&, gsl::span<const std::uint8_t>) { return true; };
  RelayFalso falso(64, std::nullopt, 12);
  ventrik::protocolo::ConfigDeRed config;
  config.usar_relay = true;
  config.relays = {falso.conocido()};
  PuenteRelay puente;
  puente.tope_de_conexiones(64);
  REQUIRE(puente.iniciar(config, servidor, enviar, std::chrono::steady_clock::now()));
  std::vector<NuevaPorRelay> nuevas;
  llevar_puente(puente, falso, nuevas, [&] { return nuevas.size() >= 11; });
  const auto hasta = std::chrono::steady_clock::now() + std::chrono::milliseconds(300);
  llevar_puente(puente, falso, nuevas, [&] { return std::chrono::steady_clock::now() > hasta; });
  REQUIRE(nuevas.size() == 11);
  std::sort(nuevas.begin(), nuevas.end(),
            [](const NuevaPorRelay& a, const NuevaPorRelay& b) { return a.ip.puerto < b.ip.puerto; });
  for (std::size_t i = 0; i < nuevas.size(); ++i) {
    CHECK(static_cast<std::size_t>(nuevas[i].ip.puerto) == 1001 + i);
    CHECK(nuevas[i].pase == falso.pase_de(static_cast<std::uint16_t>(1001 + i)));
  }
  puente.cerrar();
}
