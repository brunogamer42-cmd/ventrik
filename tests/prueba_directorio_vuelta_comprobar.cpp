#include <winsock2.h>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <thread>
#include <vector>

#include "common/cifrado/tls.h"
#include "directorio_vuelta_de_prueba.h"
#include <doctest/doctest.h>

using namespace ventrik;
using namespace ventrik::directorio;
using vuelta_de_prueba::Bombeo;
using vuelta_de_prueba::Montaje;
using vuelta_de_prueba::anotar_en;
using vuelta_de_prueba::bombear_hasta;
using vuelta_de_prueba::ficha_grande_por_relay;
using vuelta_de_prueba::ficha_por_relay;
using vuelta_de_prueba::hola_del_programa;
using vuelta_de_prueba::nombre_numero;
using vuelta_de_prueba::opciones_con_relay_falso;
using vuelta_de_prueba::saludar;
using vuelta_de_prueba::servidor_nuevo;
using std::chrono::milliseconds;
using std::chrono::seconds;

namespace {
class ClienteLento {
 public:
  ClienteLento(std::uint16_t puerto, const cifrado::Huella& huella)
      : socket_(::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP)), config_(cifrado::ConfigTls::para_programa()) {
    REQUIRE(socket_.valido());
    REQUIRE(config_);
    const int chico = 1024;
    REQUIRE(setsockopt(static_cast<SOCKET>(socket_.get()), SOL_SOCKET, SO_RCVBUF, reinterpret_cast<const char*>(&chico),
                       sizeof(chico)) == 0);
    sockaddr_in destino = {};
    destino.sin_family = AF_INET;
    destino.sin_port = htons(puerto);
    destino.sin_addr.s_addr = htonl(prueba::kLocal);
    REQUIRE(connect(static_cast<SOCKET>(socket_.get()), reinterpret_cast<const sockaddr*>(&destino), sizeof(destino)) == 0);
    u_long sin_trabarse = 1;
    REQUIRE(ioctlsocket(static_cast<SOCKET>(socket_.get()), FIONBIO, &sin_trabarse) == 0);
    tls_ = std::make_unique<cifrado::SesionTls>(*config_, socket_.get());
    tls_->exigir_huella(huella);
    const auto hasta = std::chrono::steady_clock::now() + seconds(5);
    for (auto paso = tls_->apreton(); paso != cifrado::Paso::listo; paso = tls_->apreton()) {
      REQUIRE(((paso == cifrado::Paso::esperar_lectura || paso == cifrado::Paso::esperar_escritura) &&
               std::chrono::steady_clock::now() < hasta));
      red::esperar(socket_, paso == cifrado::Paso::esperar_lectura, paso == cifrado::Paso::esperar_escritura,
                   milliseconds(100));
    }
  }

  template <typename Mensaje>
  void mandar(const Mensaje& mensaje) {
    std::vector<std::uint8_t> marco;
    REQUIRE(protocolo::armar_mensaje(mensaje, marco));
    gsl::span<const std::uint8_t> datos(marco);
    const auto hasta = std::chrono::steady_clock::now() + seconds(5);
    while (!datos.empty() && std::chrono::steady_clock::now() < hasta) {
      std::size_t escritos = 0;
      const auto paso = tls_->escribir(datos, escritos);
      REQUIRE((paso != cifrado::Paso::cerrado && paso != cifrado::Paso::error));
      datos = datos.subspan(escritos);
      if (!datos.empty()) {
        red::esperar(socket_, paso == cifrado::Paso::esperar_lectura, paso != cifrado::Paso::esperar_lectura,
                     milliseconds(50));
      }
    }
    REQUIRE(datos.empty());
  }

 private:
  red::Socket socket_;
  std::unique_ptr<cifrado::ConfigTls> config_;
  std::unique_ptr<cifrado::SesionTls> tls_;
};

protocolo::DirectorioPedirLista pedido_de_lista() {
  protocolo::DirectorioPedirLista pedido;
  pedido.version = 0;
  pedido.prueba_de_trabajo = 0;
  return pedido;
}
}

TEST_CASE("ComprobacionPorLaVueltaListaAlServidor") {
  relay_falso::RelayFalsoDeComprobacion relay;
  Montaje montaje(opciones_con_relay_falso(relay));
  const auto puerto = montaje.directorio.puerto();
  const auto huella = montaje.directorio.huella();
  const auto servidor = servidor_nuevo();
  relay.conocer(servidor.huella.bytes(), servidor.clave);
  Bombeo<true> bombeo(montaje.directorio);
  const auto anotado = anotar_en(puerto, huella, servidor, ficha_por_relay(relay, nombre_numero(0)));
  CHECK(anotado.estado == protocolo::EstadoDeAnotacion::pendiente);
  CHECK(prueba::esperar_que([&] { return montaje.registro.veces(EventoDirectorio::listado) == 1; }, seconds(10)));
  CHECK(prueba::esperar_que([&] { return relay.comprobaciones() == 1; }));
  CHECK(montaje.registro.veces(EventoDirectorio::no_responde) == 0);

  prueba::ConsultaDePrueba consulta(puerto, huella);
  saludar(consulta);
  consulta.mandar(pedido_de_lista());
  const auto parte = consulta.esperar<protocolo::DirectorioParteDeLista>();
  REQUIRE(parte.has_value());
  CHECK(parte->parte == 0);
  CHECK(parte->total == 1);
  REQUIRE(parte->fichas.size() == 1);
  CHECK(parte->fichas[0].huella == servidor.huella.bytes());
  CHECK(parte->fichas[0].relay.has_value());
  CHECK_FALSE(parte->fichas[0].directo.has_value());
}

TEST_CASE("ListaDeVariasPartesLlegaEntera") {
  constexpr std::size_t kFichas = 24;
  relay_falso::RelayFalsoDeComprobacion relay;
  Montaje montaje(opciones_con_relay_falso(relay));
  const auto puerto = montaje.directorio.puerto();
  const auto huella = montaje.directorio.huella();
  Bombeo<true> bombeo(montaje.directorio);
  for (std::size_t i = 0; i < kFichas; ++i) {
    const auto servidor = servidor_nuevo();
    relay.conocer(servidor.huella.bytes(), servidor.clave);
    const auto anotado = anotar_en(puerto, huella, servidor, ficha_grande_por_relay(relay, nombre_numero(i)));
    REQUIRE(anotado.estado == protocolo::EstadoDeAnotacion::pendiente);
  }
  REQUIRE(prueba::esperar_que([&] { return montaje.registro.veces(EventoDirectorio::listado) == kFichas; }, seconds(30)));

  prueba::ConsultaDePrueba consulta(puerto, huella);
  saludar(consulta);
  consulta.mandar(pedido_de_lista());
  std::size_t fichas = 0;
  std::size_t partes = 0;
  std::size_t total = 0;
  do {
    const auto parte = consulta.esperar<protocolo::DirectorioParteDeLista>();
    REQUIRE(parte.has_value());
    CHECK(parte->parte == partes);
    total = parte->total;
    fichas += parte->fichas.size();
    ++partes;
  } while (partes < total);
  CHECK(total >= 2);
  CHECK(fichas == kFichas);
}

TEST_CASE("ListaQueNoAvanzaSeCorta") {
  constexpr std::size_t kFichas = 80;
  relay_falso::RelayFalsoDeComprobacion relay;
  auto opciones = opciones_con_relay_falso(relay);
  opciones.sin_avance_en_lista = seconds(1);
  Montaje montaje(opciones);
  const auto puerto = montaje.directorio.puerto();
  const auto huella = montaje.directorio.huella();
  {
    Bombeo<true> bombeo(montaje.directorio);
    for (std::size_t i = 0; i < kFichas; ++i) {
      const auto servidor = servidor_nuevo();
      relay.conocer(servidor.huella.bytes(), servidor.clave);
      const auto anotado = anotar_en(puerto, huella, servidor, ficha_grande_por_relay(relay, nombre_numero(i)));
      REQUIRE(anotado.estado == protocolo::EstadoDeAnotacion::pendiente);
    }
    REQUIRE(prueba::esperar_que([&] { return montaje.registro.veces(EventoDirectorio::listado) == kFichas; },
                                seconds(40)));
    ClienteLento lento(puerto, huella);
    lento.mandar(hola_del_programa());
    lento.mandar(pedido_de_lista());
    std::this_thread::sleep_for(milliseconds(500));
    bombeo.parar();
    CHECK(bombear_hasta<true>(montaje.directorio, [&] { return montaje.directorio.consultas() == 0; }, seconds(3)));
  }
}

TEST_CASE("NombreQueDaLaIpDeLaCasaNoSeComprueba") {
  auto opciones = vuelta_de_prueba::opciones_de_prueba();
  opciones.direccion_publica = "casa.ventrik.example";
  opciones.plazo_de_comprobacion = seconds(30);
  auto identidad = prueba::identidad_nueva();
  RegistroDelDirectorio registro{elegir_idioma("es"), [](const std::string&) {}};
  const auto resolver = [](std::string_view, std::uint16_t puerto) {
    auto direccion = caminos_de_prueba::camino_ip("203.0.113.7:7702").direccion;
    direccion.puerto = puerto;
    return std::vector<red::Direccion>{direccion};
  };
  Directorio directorio(identidad, std::move(opciones), nullptr, registro, resolver, vuelta_de_prueba::sin_redes);
  REQUIRE(directorio.escuchar());
  const auto puerto = directorio.puerto();
  const auto huella = directorio.huella();
  Bombeo<true> bombeo(directorio);
  const auto anotado = anotar_en(puerto, huella, servidor_nuevo(), directorio_de_prueba::anotada_por_relay());
  REQUIRE(anotado.estado == protocolo::EstadoDeAnotacion::pendiente);
  CHECK(prueba::esperar_que([&] { return registro.veces(EventoDirectorio::no_responde) == 1; }, seconds(20)));
  CHECK(registro.veces(EventoDirectorio::listado) == 0);
}
