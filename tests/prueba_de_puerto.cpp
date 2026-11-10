#include <array>
#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include <thread>
#include <type_traits>
#include <vector>

#include <winsock2.h>
#include <windows.h>

#include "antivirus_falso.h"
#include "common/protocol/hostear.h"
#include "common/protocol/relay.h"
#include "common/red/red.h"
#include "puerto_de_prueba.h"
#include "server/prueba_de_puerto.h"
#include <doctest/doctest.h>

using namespace prueba;

namespace {

using ventrik::protocolo::ClaseDeSaludo;
using ventrik::protocolo::ControlUdp;
using ventrik::protocolo::SaludoBinario;
using ventrik::protocolo::TipoDeControlUdp;
using ventrik::red::Direccion;
using ventrik::servidor::PruebaDePuerto;

Direccion ip(const char* texto) { return *ventrik::red::leer_direccion(texto); }

}

TEST_CASE("La prueba de puerto contesta solo al relay con el numero esperado") {
  static_assert(!std::is_copy_constructible_v<PruebaDePuerto>);
  CHECK(ventrik::servidor::kDuracionPruebaDePuerto.count() == 120);
  CHECK(ventrik::servidor::kMaximoRespuestasPrueba == 8);
  const auto ahora = std::chrono::steady_clock::now();
  const auto numero = numero_de_prueba(7);
  const Direccion relay = ip("198.51.100.4:7703");
  const Direccion relay_v6 = ip("[2001:db8::1]:7703");
  PruebaDePuerto prueba;
  CHECK_FALSE(prueba.esperando());
  CHECK_FALSE(prueba.atender_tcp(saludo_con(numero), relay, ahora).has_value());
  CHECK_FALSE(prueba.atender_udp(control_con(numero), relay, ahora).has_value());
  prueba.esperar(numero, {relay, relay_v6}, ahora);
  CHECK(prueba.esperando());
  const auto tcp = prueba.atender_tcp(saludo_con(numero), ip("198.51.100.4:51000"), ahora);
  REQUIRE(tcp.has_value());
  CHECK(*tcp == ventrik::protocolo::armar_saludo(saludo_con(numero)));
  const auto udp = prueba.atender_udp(control_con(numero), ip("[2001:db8::1]:52000"), ahora);
  REQUIRE(udp.has_value());
  CHECK(*udp == ventrik::protocolo::armar_control_udp(control_con(numero)));
  CHECK(prueba.respuestas() == 2);
  auto otro = numero;
  otro[31] ^= 1;
  CHECK_FALSE(prueba.atender_tcp(saludo_con(otro), relay, ahora).has_value());
  CHECK_FALSE(prueba.atender_udp(control_con(otro), relay, ahora).has_value());
  CHECK_FALSE(prueba.atender_tcp(saludo_con(numero), ip("198.51.100.5:7703"), ahora).has_value());
  CHECK_FALSE(prueba.atender_udp(control_con(numero), ip("203.0.113.7:7703"), ahora).has_value());
  SaludoBinario puente = saludo_con(numero);
  puente.clase = ClaseDeSaludo::puente;
  CHECK_FALSE(prueba.atender_tcp(puente, relay, ahora).has_value());
  ControlUdp eco = control_con(numero);
  eco.tipo = TipoDeControlUdp::eco;
  CHECK_FALSE(prueba.atender_udp(eco, relay, ahora).has_value());
  CHECK(prueba.respuestas() == 2);
}

TEST_CASE("La prueba de puerto contesta con tope y se olvida a los 120 segundos") {
  const auto ahora = std::chrono::steady_clock::now();
  const auto numero = numero_de_prueba(40);
  const Direccion relay = ip("198.51.100.4:7703");
  PruebaDePuerto prueba;
  prueba.esperar(numero, {relay}, ahora);
  for (std::size_t i = 0; i < ventrik::servidor::kMaximoRespuestasPrueba; ++i) {
    CHECK(prueba.atender_udp(control_con(numero), relay, ahora).has_value());
  }
  CHECK_FALSE(prueba.atender_udp(control_con(numero), relay, ahora).has_value());
  CHECK_FALSE(prueba.atender_tcp(saludo_con(numero), relay, ahora).has_value());
  prueba.esperar(numero, {relay}, ahora);
  CHECK(prueba.respuestas() == 0);
  const auto casi = ahora + std::chrono::seconds(119);
  CHECK(prueba.atender_tcp(saludo_con(numero), relay, casi).has_value());
  prueba.revisar(casi);
  CHECK(prueba.esperando());
  const auto tarde = ahora + std::chrono::seconds(120);
  CHECK_FALSE(prueba.atender_tcp(saludo_con(numero), relay, tarde).has_value());
  prueba.revisar(tarde);
  CHECK_FALSE(prueba.esperando());
  CHECK_FALSE(prueba.atender_tcp(saludo_con(numero), relay, ahora).has_value());
  prueba.esperar(numero, {}, ahora);
  CHECK_FALSE(prueba.esperando());
  CHECK_FALSE(prueba.atender_tcp(saludo_con(numero), relay, ahora).has_value());
}

namespace {

const wchar_t* const kSinPrograma = L"C:\\no\\existe\\ventrik_servidor.exe";

class SalidaCapturada {
 public:
  SalidaCapturada() : antes_(GetStdHandle(STD_OUTPUT_HANDLE)) {
    if (CreatePipe(&leer_, &escribir_, nullptr, 0) != 0) {
      SetStdHandle(STD_OUTPUT_HANDLE, escribir_);
    }
  }
  ~SalidaCapturada() {
    SetStdHandle(STD_OUTPUT_HANDLE, antes_);
    if (leer_ != nullptr) {
      CloseHandle(leer_);
      CloseHandle(escribir_);
    }
  }
  SalidaCapturada(const SalidaCapturada&) = delete;
  SalidaCapturada& operator=(const SalidaCapturada&) = delete;

  std::optional<std::uint8_t> byte(std::chrono::milliseconds tiempo) const {
    for (auto falta = tiempo.count(); leer_ != nullptr && falta > 0; falta -= 10) {
      DWORD hay = 0;
      if (PeekNamedPipe(leer_, nullptr, 0, nullptr, &hay, nullptr) != 0 && hay > 0) {
        std::uint8_t valor = 0;
        DWORD leidos = 0;
        if (ReadFile(leer_, &valor, 1, &leidos, nullptr) != 0 && leidos == 1) {
          return valor;
        }
        return std::nullopt;
      }
      Sleep(10);
    }
    return std::nullopt;
  }

 private:
  HANDLE antes_;
  HANDLE leer_ = nullptr;
  HANDLE escribir_ = nullptr;
};

}

TEST_CASE("probar_puerto no arranca con un pedido roto ni con el puerto ocupado") {
  using ventrik::protocolo::SalidaServidor;
  ventrik::antivirus::falso::CarpetaTemporal carpeta(L"probar_puerto_roto");
  ventrik::protocolo::PedidoProbarPuerto pedido;
  pedido.numero = numero_de_prueba(3);
  pedido.relays = {ip("127.0.0.1:7703")};
  for (const std::uint16_t puerto : {std::uint16_t{0}, ventrik::red::kPuertoRedLocal}) {
    CAPTURE(puerto);
    pedido.puerto = puerto;
    CHECK(ventrik::servidor::probar_puerto(pedido, kSinPrograma, carpeta.ruta) ==
          static_cast<int>(SalidaServidor::uso));
  }
  pedido.puerto = 40150;
  auto sin_relays = pedido;
  sin_relays.relays.clear();
  CHECK(ventrik::servidor::probar_puerto(sin_relays, kSinPrograma, carpeta.ruta) ==
        static_cast<int>(SalidaServidor::uso));
  Direccion donde;
  donde.puerto = 40151;
  const auto ocupado = ventrik::red::escuchar(donde);
  REQUIRE(ocupado.valido());
  pedido.puerto = 40151;
  CHECK(ventrik::servidor::probar_puerto(pedido, kSinPrograma, carpeta.ruta) ==
        static_cast<int>(SalidaServidor::arranque));
}

TEST_CASE("probar_puerto contesta solo al relay por TCP y UDP y termina") {
  using ventrik::protocolo::SalidaServidor;
  ventrik::antivirus::falso::CarpetaTemporal carpeta(L"probar_puerto");
  ventrik::protocolo::PedidoProbarPuerto pedido;
  pedido.puerto = 40152;
  pedido.numero = numero_de_prueba(9);
  pedido.relays = {ip("127.0.0.1:7703")};
  const Direccion destino = ip("127.0.0.1:40152");
  Direccion relay = ip("127.0.0.1:1");
  relay.puerto = 0;
  Direccion extrano = ip("127.0.0.2:1");
  extrano.puerto = 0;
  auto otro = pedido.numero;
  otro[0] ^= 0x80;
  int codigo = -1;
  {
    SalidaCapturada salida;
    std::thread hilo([&] { codigo = ventrik::servidor::probar_puerto(pedido, kSinPrograma, carpeta.ruta); });
    const auto listo = salida.byte(std::chrono::milliseconds(5000));
    CHECK(listo == std::optional<std::uint8_t>(0));
    CHECK(pedir_tcp(destino, extrano, bytes_de_saludo(saludo_con(pedido.numero))).empty());
    CHECK(pedir_tcp(destino, relay, bytes_de_saludo(saludo_con(otro))).empty());
    CHECK(pedir_udp(destino, extrano, ventrik::protocolo::armar_control_udp(control_con(pedido.numero)),
                    std::chrono::milliseconds(300))
              .empty());
    CHECK(pedir_udp(destino, relay, ventrik::protocolo::armar_control_udp(control_con(otro)),
                    std::chrono::milliseconds(300))
              .empty());
    CHECK(pedir_tcp(destino, relay, bytes_de_saludo(saludo_con(pedido.numero))) ==
          bytes_de_saludo(saludo_con(pedido.numero)));
    CHECK(pedir_udp(destino, relay, ventrik::protocolo::armar_control_udp(control_con(pedido.numero)),
                    std::chrono::milliseconds(3000)) ==
          ventrik::protocolo::armar_control_udp(control_con(pedido.numero)));
    hilo.join();
  }
  CHECK(codigo == static_cast<int>(SalidaServidor::bien));
}
