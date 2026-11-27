#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include <thread>
#include <type_traits>
#include <vector>

#include <doctest/doctest.h>

#include "common/proceso.h"
#include "common/red/red.h"
#include "server/firewall.h"

TEST_CASE("Tipo de red: las funciones tienen la firma del contrato") {
  using ventrik::servidor::TipoDeRed;
  static_assert(std::is_same<decltype(ventrik::servidor::tipo_de_red_de(0L)), TipoDeRed>::value, "tipo_de_red_de");
  static_assert(std::is_same<decltype(ventrik::servidor::tipo_de_red()), TipoDeRed>::value, "tipo_de_red");
  static_assert(sizeof(TipoDeRed) == 1, "TipoDeRed");
  CHECK(static_cast<int>(TipoDeRed::no_se_sabe) == 0);
  CHECK(static_cast<int>(TipoDeRed::privada) == 1);
  CHECK(static_cast<int>(TipoDeRed::publica) == 2);
}

#include "client/mis_servidores.h"

TEST_CASE("Lanzar el servidor: las funciones nuevas tienen la firma del contrato") {
  using ventrik::cliente::ProcesoDelServidor;
  using ventrik::protocolo::SalidaServidor;
  static_assert(std::is_same<decltype(ProcesoDelServidor::lanzar_con_salida(std::wstring(), std::vector<std::wstring>(),
                                                                             gsl::span<const std::uint8_t>())),
                             std::optional<ProcesoDelServidor>>::value,
                "lanzar_con_salida");
  static_assert(std::is_same<decltype(std::declval<const ProcesoDelServidor&>().esperar(std::chrono::milliseconds(1))),
                             std::optional<SalidaServidor>>::value,
                "esperar");
  static_assert(std::is_same<decltype(std::declval<const ProcesoDelServidor&>().leer_byte()),
                             std::optional<std::uint8_t>>::value,
                "leer_byte");
  static_assert(std::is_same<decltype(std::declval<const ProcesoDelServidor&>().hay_byte()), bool>::value, "hay_byte");
  static_assert(std::is_same<decltype(std::declval<const ProcesoDelServidor&>().terminar()), void>::value, "terminar");
  static_assert(std::is_same<decltype(ventrik::cliente::firewall_del_servidor(std::uint16_t{}, false)),
                             ventrik::servidor::EstadoDelFirewall>::value,
                "firewall_del_servidor");
  static_assert(std::is_same<decltype(ventrik::cliente::pedir_firewall(std::uint16_t{}, false)),
                             std::optional<ProcesoDelServidor>>::value,
                "pedir_firewall");
  static_assert(std::is_same<decltype(ventrik::cliente::puerto_libre(std::uint16_t{})), bool>::value, "puerto_libre");
  CHECK(true);
}

TEST_CASE("Tipo de red: pública gana, privada o dominio es privada y sin perfiles no se sabe") {
  using ventrik::servidor::TipoDeRed;
  using ventrik::servidor::tipo_de_red_de;
  CHECK(tipo_de_red_de(0) == TipoDeRed::no_se_sabe);
  CHECK(tipo_de_red_de(1) == TipoDeRed::privada);
  CHECK(tipo_de_red_de(2) == TipoDeRed::privada);
  CHECK(tipo_de_red_de(3) == TipoDeRed::privada);
  CHECK(tipo_de_red_de(4) == TipoDeRed::publica);
  CHECK(tipo_de_red_de(1 | 4) == TipoDeRed::publica);
  CHECK(tipo_de_red_de(2 | 4) == TipoDeRed::publica);
  CHECK(tipo_de_red_de(8) == TipoDeRed::no_se_sabe);
  CHECK(tipo_de_red_de(0x7FFFFFFF) == TipoDeRed::publica);
}

TEST_CASE("Tipo de red: se lee sin pedir permiso, en cualquier hilo y las veces que haga falta") {
  using ventrik::servidor::TipoDeRed;
  const TipoDeRed aca = ventrik::servidor::tipo_de_red();
  if (!ventrik::es_windows_xp()) {
    CHECK(aca != TipoDeRed::no_se_sabe);
  }
  CHECK(ventrik::servidor::tipo_de_red() == aca);
  TipoDeRed en_hilo = TipoDeRed::no_se_sabe;
  std::thread hilo([&] { en_hilo = ventrik::servidor::tipo_de_red(); });
  hilo.join();
  CHECK(en_hilo == aca);
}

#include "antivirus_falso.h"
#include "common/protocol/hostear.h"
#include "puerto_de_prueba.h"

namespace {
std::vector<std::uint8_t> pedido_de_prueba(std::uint16_t puerto) {
  ventrik::protocolo::PedidoProbarPuerto pedido;
  pedido.puerto = puerto;
  pedido.numero = prueba::numero_de_prueba(5);
  pedido.relays = {*ventrik::red::leer_direccion("127.0.0.1:7703")};
  return ventrik::protocolo::armar_probar_puerto(pedido);
}
}

TEST_CASE("Lanzar el servidor: lee el byte de listo, lo termina y sabe si el puerto está ocupado") {
  using ventrik::cliente::ProcesoDelServidor;
  using ventrik::protocolo::SalidaServidor;
  const std::wstring exe = ventrik::cliente::exe_del_servidor();
  REQUIRE_FALSE(exe.empty());
  ventrik::antivirus::falso::CarpetaTemporal carpeta(L"lanzar_con_salida");
  const std::uint16_t libre = 40171;
  CHECK(ventrik::cliente::puerto_libre(libre));
  CHECK_FALSE(ventrik::cliente::puerto_libre(0));
  CHECK_FALSE(ventrik::cliente::puerto_libre(ventrik::red::kPuertoRedLocal));
  {
    const auto datos = pedido_de_prueba(libre);
    const auto proceso = ProcesoDelServidor::lanzar_con_salida(exe, {L"--probar-puerto", carpeta.ruta}, datos);
    REQUIRE(proceso);
    bool listo = false;
    for (int vuelta = 0; vuelta < 100 && !(listo = proceso->hay_byte()); ++vuelta) {
      proceso->esperar(std::chrono::milliseconds(100));
    }
    CHECK(listo);
    CHECK(proceso->leer_byte() == std::optional<std::uint8_t>(0));
    CHECK_FALSE(proceso->hay_byte());
    CHECK_FALSE(ventrik::cliente::puerto_libre(libre));
    CHECK_FALSE(proceso->salida());
    proceso->terminar();
    CHECK(proceso->esperar(std::chrono::milliseconds(5000)));
  }
  CHECK(ventrik::cliente::puerto_libre(libre));
  ventrik::red::Direccion donde;
  donde.puerto = 40172;
  const auto ocupado = ventrik::red::escuchar(donde);
  REQUIRE(ocupado.valido());
  CHECK_FALSE(ventrik::cliente::puerto_libre(40172));
  const auto datos = pedido_de_prueba(40172);
  const auto proceso = ProcesoDelServidor::lanzar_con_salida(exe, {L"--probar-puerto", carpeta.ruta}, datos);
  REQUIRE(proceso);
  CHECK_FALSE(proceso->leer_byte());
  CHECK(proceso->esperar(std::chrono::milliseconds(10000)) == std::optional<SalidaServidor>(SalidaServidor::arranque));
  const auto sin_salida = ProcesoDelServidor::lanzar(exe, {L"--probar-puerto", carpeta.ruta}, datos);
  REQUIRE(sin_salida);
  CHECK_FALSE(sin_salida->hay_byte());
  CHECK_FALSE(sin_salida->leer_byte());
  CHECK(sin_salida->esperar(std::chrono::milliseconds(10000)) == std::optional<SalidaServidor>(SalidaServidor::arranque));
  const auto mudo = ProcesoDelServidor::lanzar_con_salida(L"C:\\Windows\\System32\\waitfor.exe", {L"/t", L"30", L"VentrikMudo"}, {});
  REQUIRE(mudo);
  const auto antes = std::chrono::steady_clock::now();
  CHECK_FALSE(mudo->hay_byte());
  CHECK(std::chrono::steady_clock::now() - antes < std::chrono::seconds(1));
  mudo->terminar();
}

TEST_CASE("Lanzar el servidor: el firewall se mira sin permiso y un puerto inválido no pide nada") {
  using ventrik::protocolo::SalidaServidor;
  using ventrik::servidor::EstadoDelFirewall;
  CHECK(ventrik::cliente::firewall_del_servidor(0, false) == EstadoDelFirewall::no_se_sabe);
  CHECK(ventrik::cliente::firewall_del_servidor(ventrik::red::kPuertoRedLocal, true) == EstadoDelFirewall::no_se_sabe);
  const EstadoDelFirewall estado = ventrik::cliente::firewall_del_servidor(40173, false);
  CHECK(ventrik::cliente::firewall_del_servidor(40173, false) == estado);
  for (const std::uint16_t puerto : {std::uint16_t{0}, std::uint16_t{80}, ventrik::red::kPuertoRedLocal}) {
    CAPTURE(puerto);
    for (const bool publicas : {false, true}) {
      const auto proceso = ventrik::cliente::pedir_firewall(puerto, publicas);
      REQUIRE(proceso);
      CHECK(proceso->esperar(std::chrono::milliseconds(10000)) == std::optional<SalidaServidor>(SalidaServidor::uso));
    }
  }
}

#include "client/probar_desde_internet.h"

TEST_CASE("Probar desde internet: los tipos y las funciones tienen la firma del contrato") {
  using namespace ventrik::cliente;
  using ventrik::protocolo::EstadoUpnp;
  static_assert(sizeof(Alcance) == 1, "Alcance");
  static_assert(static_cast<int>(Alcance::sin_probar) == 0 && static_cast<int>(Alcance::responde) == 1 &&
                    static_cast<int>(Alcance::no_responde) == 2 && static_cast<int>(Alcance::misma_red) == 3 &&
                    static_cast<int>(Alcance::demasiadas) == 4 && static_cast<int>(Alcance::sin_relay) == 5 &&
                    static_cast<int>(Alcance::no_se_abrio) == 6,
                "valores de Alcance");
  const PruebaDesdeInternet vacia;
  CHECK(vacia.alcance == Alcance::sin_probar);
  CHECK_FALSE(vacia.ip_publica);
  CHECK(vacia.upnp == EstadoUpnp::apagado);
  static_assert(std::is_same<decltype(probar_desde_internet(std::declval<const ventrik::protocolo::RelayConocido&>(),
                                                            std::uint16_t{}, std::declval<const AbrirPuerto&>(),
                                                            std::chrono::milliseconds(1),
                                                            static_cast<const ventrik::red::Socket*>(nullptr))),
                             PruebaDesdeInternet>::value,
                "probar_desde_internet");
  static_assert(std::is_same<AbrirPuerto::result_type, std::optional<EstadoUpnp>>::value, "AbrirPuerto");
  const PedidoDePrueba pedido;
  CHECK(pedido.puerto == 0);
  CHECK_FALSE(pedido.upnp);
  CHECK_FALSE(pedido.publicas);
  CHECK_FALSE(pedido.pedir_firewall);
  CHECK(pedido.carpeta.empty());
  CHECK_FALSE(pedido.abrir);
  static_assert(!std::is_copy_constructible<PruebaEnCurso>::value, "sin copia");
  static_assert(std::is_same<decltype(std::declval<PruebaEnCurso&>().empezar(PedidoDePrueba{})), bool>::value, "empezar");
  static_assert(std::is_same<decltype(std::declval<const PruebaEnCurso&>().probando()), bool>::value, "probando");
  static_assert(std::is_same<decltype(std::declval<PruebaEnCurso&>().cancelar()), void>::value, "cancelar");
  static_assert(std::is_same<decltype(std::declval<PruebaEnCurso&>().parar()), void>::value, "parar");
  static_assert(std::is_same<decltype(std::declval<PruebaEnCurso&>().resultado()),
                             std::optional<PruebaDesdeInternet>>::value,
                "resultado");
  CHECK(kPlazoDeLaPrueba >= std::chrono::milliseconds(15000));
}

#include "relay_de_prueba.h"

namespace {
ventrik::protocolo::RelayConocido conocido_de(prueba::RelayDePrueba& relay) {
  ventrik::protocolo::RelayConocido conocido;
  conocido.camino.direccion = {prueba::kLocal, relay.puerto()};
  conocido.huella = relay.huella().bytes();
  return conocido;
}

struct ServidorQueResponde {
  std::optional<ventrik::cliente::ProcesoDelServidor> proceso;
  ventrik::antivirus::falso::CarpetaTemporal carpeta{L"probar_desde_internet"};
  std::optional<ventrik::protocolo::EstadoUpnp> abrir(std::uint16_t puerto, const ventrik::protocolo::NumeroDePrueba& numero,
                                                      const ventrik::red::Direccion& relay) {
    ventrik::protocolo::PedidoProbarPuerto pedido;
    pedido.puerto = puerto;
    pedido.numero = numero;
    pedido.relays = {relay};
    const auto datos = ventrik::protocolo::armar_probar_puerto(pedido);
    proceso = ventrik::cliente::ProcesoDelServidor::lanzar_con_salida(ventrik::cliente::exe_del_servidor(),
                                                                       {L"--probar-puerto", carpeta.ruta}, datos);
    if (!proceso) return std::nullopt;
    const auto byte = proceso->leer_byte();
    if (!byte) return std::nullopt;
    return static_cast<ventrik::protocolo::EstadoUpnp>(*byte);
  }
  ~ServidorQueResponde() {
    if (proceso) proceso->terminar();
  }
};
}

TEST_CASE("Probar desde internet: el relay de prueba da la IP, responde, no responde y no se abrió") {
  using namespace ventrik::cliente;
  using ventrik::protocolo::EstadoUpnp;
  prueba::RelayDePrueba relay;
  const auto conocido = conocido_de(relay);
  const auto plazo = std::chrono::milliseconds(20000);
  int llamadas = 0;
  const AbrirPuerto no_llamar = [&](const ventrik::protocolo::NumeroDePrueba&, const ventrik::red::Direccion&) {
    ++llamadas;
    return std::optional<EstadoUpnp>();
  };
  const auto solo_ip = probar_desde_internet(conocido, 0, no_llamar, plazo, nullptr);
  CHECK(solo_ip.alcance == Alcance::sin_probar);
  REQUIRE(solo_ip.ip_publica);
  CHECK(ventrik::red::misma_ip(*solo_ip.ip_publica, {prueba::kLocal, 0}));
  CHECK(llamadas == 0);

  {
    ServidorQueResponde servidor;
    const std::uint16_t puerto = 40181;
    const auto abierto = probar_desde_internet(
        conocido, puerto,
        [&](const ventrik::protocolo::NumeroDePrueba& numero, const ventrik::red::Direccion& desde) {
          CHECK(ventrik::red::misma_ip(desde, {prueba::kLocal, 0}));
          return servidor.abrir(puerto, numero, desde);
        },
        plazo, nullptr);
    CHECK(abierto.alcance == Alcance::responde);
    CHECK(abierto.upnp == EstadoUpnp::apagado);
    CHECK(abierto.ip_publica);
  }

  const auto cerrado = probar_desde_internet(
      conocido, 40182,
      [](const ventrik::protocolo::NumeroDePrueba&, const ventrik::red::Direccion&) {
        return std::optional<EstadoUpnp>(EstadoUpnp::sin_modem);
      },
      plazo, nullptr);
  CHECK(cerrado.alcance == Alcance::no_responde);
  CHECK(cerrado.upnp == EstadoUpnp::sin_modem);
  CHECK(cerrado.ip_publica);

  const auto sin_abrir = probar_desde_internet(conocido, 40183, no_llamar, plazo, nullptr);
  CHECK(sin_abrir.alcance == Alcance::no_se_abrio);
  CHECK(llamadas == 1);
}

TEST_CASE("Probar desde internet: misma red, huella ajena, relay caído y cancelado no se confunden con «responde»") {
  using namespace ventrik::cliente;
  using ventrik::protocolo::EstadoUpnp;
  const auto plazo = std::chrono::milliseconds(20000);
  int llamadas = 0;
  const AbrirPuerto contar = [&](const ventrik::protocolo::NumeroDePrueba&, const ventrik::red::Direccion&) {
    ++llamadas;
    return std::optional<EstadoUpnp>(EstadoUpnp::apagado);
  };
  {
    auto opciones = prueba::opciones_de_relay_de_prueba();
    opciones.probar_esta_pc = false;
    prueba::RelayDePrueba relay(opciones);
    const auto misma = probar_desde_internet(conocido_de(relay), 40184, contar, plazo, nullptr);
    CHECK(misma.alcance == Alcance::misma_red);
    CHECK(llamadas == 0);
  }
  prueba::RelayDePrueba relay;
  auto ajeno = conocido_de(relay);
  ajeno.huella[0] ^= 1;
  CHECK(probar_desde_internet(ajeno, 40185, contar, plazo, nullptr).alcance == Alcance::sin_relay);
  auto caido = conocido_de(relay);
  caido.camino.direccion.puerto = 40186;
  CHECK(probar_desde_internet(caido, 40185, contar, std::chrono::milliseconds(3000), nullptr).alcance ==
        Alcance::sin_relay);
  ventrik::red::Despertador cancelar;
  REQUIRE(cancelar.ok());
  cancelar.despertar();
  const auto desde = std::chrono::steady_clock::now();
  CHECK(probar_desde_internet(conocido_de(relay), 40187, contar, plazo, &cancelar.socket()).alcance ==
        Alcance::sin_relay);
  CHECK(std::chrono::steady_clock::now() - desde < std::chrono::milliseconds(5000));
  CHECK(llamadas == 0);
}
#include <atomic>

TEST_CASE("Prueba en curso: corre en su hilo, avisa al terminar y se puede cancelar") {
  using namespace ventrik::cliente;
  using ventrik::protocolo::EstadoUpnp;
  prueba::RelayDePrueba relay;
  std::atomic<int> avisos{0};
  PruebaEnCurso prueba_en_curso([&] { ++avisos; });
  const auto esperar_avisos = [&](int cuantos) {
    const auto tope = std::chrono::steady_clock::now() + std::chrono::seconds(2);
    while (avisos < cuantos && std::chrono::steady_clock::now() < tope) {
      std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    return avisos.load();
  };
  CHECK_FALSE(prueba_en_curso.probando());
  CHECK_FALSE(prueba_en_curso.resultado());
  ventrik::antivirus::falso::CarpetaTemporal carpeta(L"prueba_en_curso");
  PedidoDePrueba pedido;
  pedido.relay = conocido_de(relay);
  pedido.puerto = 40191;
  pedido.carpeta = carpeta.ruta;
  REQUIRE(prueba_en_curso.empezar(pedido));
  CHECK(prueba_en_curso.probando());
  CHECK_FALSE(prueba_en_curso.empezar(pedido));
  const auto hasta = std::chrono::steady_clock::now() + std::chrono::seconds(40);
  while (prueba_en_curso.probando() && std::chrono::steady_clock::now() < hasta) {
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
  }
  REQUIRE_FALSE(prueba_en_curso.probando());
  CHECK(esperar_avisos(1) == 1);
  const auto hecho = prueba_en_curso.resultado();
  REQUIRE(hecho);
  CHECK(hecho->alcance == Alcance::responde);
  CHECK(hecho->upnp == EstadoUpnp::apagado);
  CHECK(hecho->ip_publica);
  CHECK_FALSE(prueba_en_curso.resultado());
  CHECK(puerto_libre(40191));

  pedido.puerto = 0;
  REQUIRE(prueba_en_curso.empezar(pedido));
  while (prueba_en_curso.probando() && std::chrono::steady_clock::now() < hasta + std::chrono::seconds(60)) {
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
  }
  const auto solo_ip = prueba_en_curso.resultado();
  REQUIRE(solo_ip);
  CHECK(solo_ip->alcance == Alcance::sin_probar);
  CHECK(solo_ip->ip_publica);

  auto caido = conocido_de(relay);
  caido.camino.direccion.puerto = 40192;
  pedido.relay = caido;
  pedido.puerto = 40193;
  REQUIRE(prueba_en_curso.empezar(pedido));
  prueba_en_curso.cancelar();
  const auto desde = std::chrono::steady_clock::now();
  while (prueba_en_curso.probando() && std::chrono::steady_clock::now() < hasta + std::chrono::seconds(60)) {
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
  }
  CHECK(std::chrono::steady_clock::now() - desde < std::chrono::seconds(5));
  const auto cortado = prueba_en_curso.resultado();
  REQUIRE(cortado);
  CHECK(cortado->alcance == Alcance::sin_relay);
  CHECK(esperar_avisos(3) == 3);
  CHECK(puerto_libre(40193));
}

TEST_CASE("Prueba en curso: se destruye en medio de una prueba sin colgarse") {
  using namespace ventrik::cliente;
  prueba::RelayDePrueba relay;
  ventrik::antivirus::falso::CarpetaTemporal carpeta(L"prueba_en_curso_corta");
  const auto desde = std::chrono::steady_clock::now();
  {
    PruebaEnCurso prueba_en_curso;
    PedidoDePrueba pedido;
    pedido.relay = conocido_de(relay);
    pedido.puerto = 40194;
    pedido.carpeta = carpeta.ruta;
    REQUIRE(prueba_en_curso.empezar(pedido));
    std::this_thread::sleep_for(std::chrono::milliseconds(300));
  }
  CHECK(std::chrono::steady_clock::now() - desde < std::chrono::seconds(15));
  CHECK(puerto_libre(40194));
}

TEST_CASE("Prueba en curso: con el servidor andando usa su abrir y no lanza otro") {
  using namespace ventrik::cliente;
  using ventrik::protocolo::EstadoUpnp;
  prueba::RelayDePrueba relay;
  std::atomic<int> llamadas{0};
  PruebaEnCurso prueba_en_curso;
  PedidoDePrueba pedido;
  pedido.relay = conocido_de(relay);
  pedido.puerto = 40195;
  pedido.abrir = [&](const ventrik::protocolo::NumeroDePrueba&, const ventrik::red::Direccion&) {
    ++llamadas;
    return std::optional<EstadoUpnp>(EstadoUpnp::abierto);
  };
  REQUIRE(prueba_en_curso.empezar(pedido));
  const auto hasta = std::chrono::steady_clock::now() + std::chrono::seconds(60);
  while (prueba_en_curso.probando() && std::chrono::steady_clock::now() < hasta) {
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
  }
  const auto hecho = prueba_en_curso.resultado();
  REQUIRE(hecho);
  CHECK(hecho->alcance == Alcance::no_responde);
  CHECK(hecho->upnp == EstadoUpnp::abierto);
  CHECK(llamadas == 1);
  CHECK(puerto_libre(40195));
}

TEST_CASE("Prueba en curso: parar corta y espera al hilo") {
  using namespace ventrik::cliente;
  prueba::RelayDePrueba relay;
  ventrik::antivirus::falso::CarpetaTemporal carpeta(L"prueba_en_curso_parar");
  PruebaEnCurso prueba_en_curso;
  PedidoDePrueba pedido;
  pedido.relay = conocido_de(relay);
  pedido.puerto = 40195;
  pedido.carpeta = carpeta.ruta;
  REQUIRE(prueba_en_curso.empezar(pedido));
  const auto desde = std::chrono::steady_clock::now();
  prueba_en_curso.parar();
  CHECK(std::chrono::steady_clock::now() - desde < std::chrono::seconds(5));
  CHECK_FALSE(prueba_en_curso.probando());
  CHECK(prueba_en_curso.resultado());
  CHECK(puerto_libre(40195));
}

TEST_CASE("Prueba en curso: enseguida de cancelar se puede empezar otra") {
  using namespace ventrik::cliente;
  prueba::RelayDePrueba relay;
  ventrik::antivirus::falso::CarpetaTemporal carpeta(L"prueba_en_curso_otra");
  PruebaEnCurso prueba_en_curso;
  PedidoDePrueba pedido;
  pedido.relay = conocido_de(relay);
  pedido.puerto = 40196;
  pedido.carpeta = carpeta.ruta;
  REQUIRE(prueba_en_curso.empezar(pedido));
  std::this_thread::sleep_for(std::chrono::milliseconds(300));
  prueba_en_curso.cancelar();
  const auto desde = std::chrono::steady_clock::now();
  REQUIRE(prueba_en_curso.empezar(pedido));
  CHECK(std::chrono::steady_clock::now() - desde < std::chrono::seconds(5));
  CHECK(prueba_en_curso.probando());
  CHECK_FALSE(prueba_en_curso.resultado());
  prueba_en_curso.parar();
  CHECK_FALSE(prueba_en_curso.probando());
  CHECK(puerto_libre(40196));
}

#include "client/ui/hostear.h"

TEST_CASE("PruebaAfueraSinUpnpConRelay69: con el relay prendido la prueba de afuera no pide UPnP") {
  ventrik::protocolo::ConfigDeRed config;
  config.upnp = true;
  config.usar_relay = true;
  CHECK_FALSE(ventrik::ui::upnp_en_la_prueba(config, false));
  config.usar_relay = false;
  CHECK(ventrik::ui::upnp_en_la_prueba(config, false));
  CHECK_FALSE(ventrik::ui::upnp_en_la_prueba(config, true));
  config.upnp = false;
  CHECK_FALSE(ventrik::ui::upnp_en_la_prueba(config, false));
}
