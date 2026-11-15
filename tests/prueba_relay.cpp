#include <atomic>
#include <cstdint>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "servidor_falso_relay.h"

#include "common/cifrado/clave.h"
#include "common/cifrado/identidad.h"
#include "common/protocol/relay.h"
#include "common/textos.h"
#include "relay_de_prueba.h"
#include "server/prueba_de_puerto.h"
#include <doctest/doctest.h>

namespace protocolo = ventrik::protocolo;

TEST_CASE("relay arranca y su huella es la de su clave") {
  prueba::RelayDePrueba relay_de_prueba;
  CHECK(relay_de_prueba.puerto() != 0);
  CHECK(relay_de_prueba.huella() == relay_de_prueba.identidad().huella());
  prueba::ConsultaDePrueba consulta(relay_de_prueba.puerto(), relay_de_prueba.huella());
  CHECK(consulta.tls().huella_confirmada());
  REQUIRE(consulta.tls().huella_del_otro());
  CHECK(*consulta.tls().huella_del_otro() == relay_de_prueba.huella());
  CHECK(consulta.esperar<protocolo::RelayDesafio>());
  const std::string arranco(ventrik::texto(ventrik::idioma_de_windows(), ventrik::Clave::relay_evento_arranco));
  CHECK(prueba::esperar_que([&] { return relay_de_prueba.registro_tiene(arranco); }));
}

TEST_CASE("relay dice la IP publica desde la que lo ven") {
  prueba::RelayDePrueba relay_de_prueba;
  prueba::ConsultaDePrueba consulta(relay_de_prueba.puerto(), relay_de_prueba.huella());
  consulta.mandar(protocolo::RelayPedirIp{});
  const auto ip = consulta.esperar<protocolo::RelayIp>();
  REQUIRE(ip);
  CHECK(ventrik::red::misma_ip(ip->ip, ventrik::red::Direccion{prueba::kLocal, 0}));
}

TEST_CASE("relay un servidor se anota con desafio firmado") {
  prueba::RelayDePrueba relay_de_prueba;
  prueba::ConsultaDePrueba consulta(relay_de_prueba.puerto(), relay_de_prueba.huella());
  const auto desafio = consulta.esperar<protocolo::RelayDesafio>();
  REQUIRE(desafio);
  const auto anotado_como = prueba::identidad_nueva();
  protocolo::RelayAnotar anotar;
  anotar.clave = anotado_como.firmante().publica();
  const auto firma =
      anotado_como.firmante().firmar(protocolo::lo_que_firma_el_servidor(relay_de_prueba.huella().bytes(), desafio->desafio));
  REQUIRE(firma);
  anotar.firma = *firma;
  const auto huella_del_servidor = ventrik::cifrado::huella_de_publica(anotar.clave);
  REQUIRE(huella_del_servidor);
  while (anotar.prueba_de_trabajo < 10000000 &&
         !protocolo::prueba_de_trabajo_valida(desafio->desafio, huella_del_servidor->bytes(), anotar.prueba_de_trabajo,
                                              desafio->dificultad)) {
    ++anotar.prueba_de_trabajo;
  }
  REQUIRE(anotar.prueba_de_trabajo < 10000000);
  consulta.mandar(anotar);
  const auto anotado = consulta.esperar<protocolo::RelayAnotado>();
  REQUIRE(anotado);
  CHECK(anotado->tope_personas == prueba::opciones_de_relay_de_prueba().personas);
  CHECK(consulta.esperar<protocolo::RelayTestigo>());
  CHECK(prueba::esperar_que([&] { return relay_de_prueba.el_relay().servidores_anotados() == 1; }));
}

using namespace std::chrono_literals;

namespace {

using prueba::Reloj;
using ventrik::red::Direccion;
using ventrik::red::Socket;

const Direccion kOtraIp{0x7F000002, 0};

template <typename T>
int n(T valor) {
  return static_cast<int>(valor);
}

std::vector<std::uint8_t> datos_de_prueba(std::size_t largo) {
  std::vector<std::uint8_t> datos(largo);
  for (std::size_t i = 0; i < largo; ++i) datos[i] = static_cast<std::uint8_t>((i * 7 + 3) % 251);
  return datos;
}

void revisar_negado(prueba::CanalDeRelay& canal, protocolo::TipoMensaje pedido, protocolo::MotivoRelay motivo) {
  const auto negado = canal.esperar<protocolo::RelayNegado>();
  REQUIRE(negado);
  CHECK(n(negado->pedido) == n(pedido));
  CHECK(n(negado->motivo) == n(motivo));
}

struct PuenteFalso {
  protocolo::Pase32 pase{};
  std::unique_ptr<prueba::PuntaTls> programa;
  std::unique_ptr<prueba::PuntaTls> servidor;
};

std::optional<PuenteFalso> armar_puente(prueba::ServidorFalso& servidor, bool admitir = true, const Direccion* origen = nullptr) {
  auto socket = prueba::saludar_puente(servidor.puerto_del_relay(), servidor.huella(), origen);
  const auto persona = servidor.esperar_persona();
  if (!persona) return std::nullopt;
  PuenteFalso puente;
  puente.pase = persona->pase;
  puente.servidor = servidor.abrir_datos(puente.pase);
  puente.programa = prueba::punta_de_programa(std::move(socket), servidor.huella());
  if (!prueba::apretar_las_dos(*puente.programa, *puente.servidor)) return std::nullopt;
  protocolo::RelayAdmitida admitida;
  admitida.pase = puente.pase;
  if (admitir && !servidor.pedir(admitida)) return std::nullopt;
  return puente;
}

bool eco_anda(PuenteFalso& puente) {
  const std::vector<std::uint8_t> eco{'e', 'c', 'o'};
  return prueba::pasar(*puente.programa, *puente.servidor, eco, true) == eco;
}

std::optional<std::vector<std::uint8_t>> hasta_que_llegue(const Socket& desde, std::uint16_t puerto,
                                                          const std::vector<std::uint8_t>& datagrama, const Socket& hacia) {
  for (int vuelta = 0; vuelta < 30; ++vuelta) {
    REQUIRE(ventrik::red::enviar_a(desde, {prueba::kLocal, puerto}, datagrama));
    if (auto llego = prueba::recibir_udp(hacia, 100ms)) return llego;
  }
  return std::nullopt;
}

struct VozDePrueba {
  prueba::RelayDePrueba relay;
  prueba::ServidorFalso servidor{relay.puerto(), relay.huella()};
  std::optional<PuenteFalso> puente;
  protocolo::RelayAltaDeVoz alta;
  Socket programa = ventrik::red::abrir_udp({prueba::kLocal, 0});

  explicit VozDePrueba(ventrik::relay::OpcionesRelay opciones = prueba::opciones_de_relay_de_prueba())
      : relay(std::move(opciones)) {
    REQUIRE(servidor.anotarse());
    REQUIRE(servidor.abrir_voz());
    puente = armar_puente(servidor);
    REQUIRE(puente);
    alta.pase = puente->pase;
    alta.numero = 0x1122334455667788ull;
    REQUIRE(servidor.pedir(alta));
    const auto ida = prueba::voz_con_numero(alta.numero, 0x11);
    REQUIRE(hasta_que_llegue(programa, relay.puerto(), ida, servidor.udp()) == ida);
  }
};

enum class Respuesta { bien, cambiada, callada };

class RespondedorDePuerto {
 public:
  RespondedorDePuerto()
      : escucha_(ventrik::red::escuchar({prueba::kLocal, 0})),
        puerto_(ventrik::red::direccion_local(escucha_).value_or(Direccion{0, 0}).puerto),
        udp_(ventrik::red::abrir_udp({prueba::kLocal, puerto_})) {
    REQUIRE((escucha_.valido() && udp_.valido()));
  }
  ~RespondedorDePuerto() {
    seguir_ = false;
    if (hilo_.joinable()) hilo_.join();
  }
  RespondedorDePuerto(const RespondedorDePuerto&) = delete;
  RespondedorDePuerto& operator=(const RespondedorDePuerto&) = delete;

  std::uint16_t puerto() const { return puerto_; }
  void arrancar(const protocolo::NumeroDePrueba& numero, Respuesta respuesta) {
    prueba_.esperar(numero, {Direccion{prueba::kLocal, 0}}, Reloj::now());
    hilo_ = std::thread([this, respuesta] { atender(respuesta); });
  }

 private:
  void atender(Respuesta respuesta) {
    while (seguir_) {
      bool fallo = false;
      if (auto entrante = ventrik::red::aceptar(escucha_, fallo)) {
        std::array<std::uint8_t, protocolo::kBytesSaludoBinario> saludo{};
        int juntados = 0;
        for (const auto hasta = Reloj::now() + 2s; respuesta != Respuesta::callada && juntados < 34 && Reloj::now() < hasta;) {
          ventrik::red::esperar(entrante->first, true, false, 20ms);
          const int leido = recv(static_cast<SOCKET>(entrante->first.get()), reinterpret_cast<char*>(saludo.data() + juntados), 34 - juntados, 0);
          if (leido == 0) break;
          if (leido > 0) juntados += leido;
        }
        const auto leido = protocolo::leer_saludo(saludo);
        auto eco = juntados == 34 && leido ? prueba_.atender_tcp(*leido, entrante->second, Reloj::now()) : std::nullopt;
        if (eco && respuesta == Respuesta::cambiada) (*eco)[5] ^= 1;
        if (eco) prueba::mandar_crudo(entrante->first, *eco);
      }
      std::array<std::uint8_t, 512> datagrama{};
      if (const auto llego = ventrik::red::recibir_de(udp_, datagrama)) {
        const auto control = protocolo::leer_control_udp(gsl::span<const std::uint8_t>(datagrama.data(), llego->largo));
        auto eco = control && respuesta != Respuesta::callada ? prueba_.atender_udp(*control, llego->origen, Reloj::now()) : std::nullopt;
        if (eco && respuesta == Respuesta::cambiada) (*eco)[12] ^= 1;
        if (eco) ventrik::red::enviar_a(udp_, llego->origen, *eco);
      }
      std::this_thread::sleep_for(2ms);
    }
  }

  Socket escucha_;
  std::uint16_t puerto_;
  Socket udp_;
  ventrik::servidor::PruebaDePuerto prueba_;
  std::atomic<bool> seguir_{true};
  std::thread hilo_;
};

std::optional<protocolo::RelayResultadoDePrueba> probar_puerto(prueba::CanalDeRelay& canal, RespondedorDePuerto& respondedor,
                                                               Respuesta respuesta, bool udp) {
  protocolo::RelayPedirPrueba pedido;
  pedido.puerto = respondedor.puerto();
  pedido.udp = udp;
  canal.mandar(pedido);
  const auto numero = canal.esperar<protocolo::RelayNumeroDePrueba>();
  if (!numero) return std::nullopt;
  respondedor.arrancar(numero->numero, respuesta);
  canal.mandar(protocolo::RelayProbar{});
  return canal.esperar<protocolo::RelayResultadoDePrueba>(8s);
}

std::wstring carpeta_nueva() {
  static std::atomic<int> cuenta{0};
  wchar_t base[MAX_PATH] = {};
  REQUIRE(GetTempPathW(MAX_PATH, base) > 0);
  const std::wstring carpeta = std::wstring(base) + L"ventrik_relay_" + std::to_wstring(GetCurrentProcessId()) + L"_" + std::to_wstring(++cuenta);
  CreateDirectoryW(carpeta.c_str(), nullptr);
  return carpeta;
}

void borrar_carpeta(const std::wstring& carpeta) {
  WIN32_FIND_DATAW dato{};
  const HANDLE busqueda = FindFirstFileW((carpeta + L"\\*").c_str(), &dato);
  if (busqueda != INVALID_HANDLE_VALUE) {
    do {
      DeleteFileW((carpeta + L"\\" + dato.cFileName).c_str());
    } while (FindNextFileW(busqueda, &dato));
    FindClose(busqueda);
  }
  RemoveDirectoryW(carpeta.c_str());
}

ventrik::cifrado::IdentidadServidor identidad_de(const std::wstring& carpeta) {
  auto cargada = ventrik::cifrado::cargar_o_crear_identidad(carpeta, std::nullopt, false);
  REQUIRE(cargada.identidad);
  return std::move(*cargada.identidad);
}

class RelayConCarpeta {
 public:
  RelayConCarpeta(const std::wstring& carpeta, std::uint16_t puerto)
      : identidad_(identidad_de(carpeta)), registro_(ventrik::idioma_de_windows(), [](const std::string&) {}) {
    auto opciones = prueba::opciones_de_relay_de_prueba();
    opciones.escuchar.puerto = puerto;
    relay_ = std::make_unique<ventrik::relay::Relay>(identidad_, opciones, registro_);
    REQUIRE(relay_->escuchar());
    hilo_ = std::thread([this] { relay_->correr(seguir_); });
  }
  ~RelayConCarpeta() {
    seguir_ = false;
    relay_->despertar();
    hilo_.join();
  }
  RelayConCarpeta(const RelayConCarpeta&) = delete;
  RelayConCarpeta& operator=(const RelayConCarpeta&) = delete;

  std::uint16_t puerto() const { return relay_->puerto(); }
  const ventrik::cifrado::Huella& huella() const { return relay_->huella(); }

 private:
  ventrik::cifrado::IdentidadServidor identidad_;
  ventrik::relay::RegistroDelRelay registro_;
  std::atomic<bool> seguir_{true};
  std::unique_ptr<ventrik::relay::Relay> relay_;
  std::thread hilo_;
};

}

TEST_CASE("relay anotarse con la huella de un servidor ajeno no se puede") {
  prueba::RelayDePrueba relay_de_prueba;
  const auto puerto = relay_de_prueba.puerto();
  const auto& huella = relay_de_prueba.huella();
  const auto propia = prueba::identidad_nueva();
  const auto ajena = prueba::identidad_nueva();
  const auto otro_relay = prueba::identidad_nueva();
  {
    prueba::CanalDeRelay canal(puerto, huella);
    const auto desafio = canal.esperar<protocolo::RelayDesafio>();
    REQUIRE(desafio);
    auto anotar = prueba::anotacion(ajena, huella, *desafio);
    anotar.firma = *propia.firmante().firmar(protocolo::lo_que_firma_el_servidor(huella.bytes(), desafio->desafio));
    canal.mandar(anotar);
    revisar_negado(canal, protocolo::RelayAnotar::kTipo, protocolo::MotivoRelay::firma_invalida);
    CHECK(canal.esperar_corte());
  }
  {
    prueba::CanalDeRelay canal(puerto, huella);
    const auto desafio = canal.esperar<protocolo::RelayDesafio>();
    REQUIRE(desafio);
    canal.mandar(prueba::anotacion(propia, otro_relay.huella(), *desafio));
    revisar_negado(canal, protocolo::RelayAnotar::kTipo, protocolo::MotivoRelay::firma_invalida);
  }
  {
    prueba::CanalDeRelay viejo(puerto, huella);
    const auto desafio_viejo = viejo.esperar<protocolo::RelayDesafio>();
    REQUIRE(desafio_viejo);
    prueba::CanalDeRelay canal(puerto, huella);
    REQUIRE(canal.esperar<protocolo::RelayDesafio>());
    canal.mandar(prueba::anotacion(propia, huella, *desafio_viejo));
    revisar_negado(canal, protocolo::RelayAnotar::kTipo, protocolo::MotivoRelay::firma_invalida);
  }
  CHECK(relay_de_prueba.el_relay().servidores_anotados() == 0);
  prueba::ServidorFalso bueno(puerto, huella);
  CHECK(bueno.anotarse());
  auto opciones = prueba::opciones_de_relay_de_prueba();
  opciones.plazo_para_anotarse = std::chrono::seconds(1);
  prueba::RelayDePrueba con_plazo_corto(opciones);
  prueba::CanalDeRelay canal(con_plazo_corto.puerto(), con_plazo_corto.huella());
  const auto desafio = canal.esperar<protocolo::RelayDesafio>();
  REQUIRE(desafio);
  std::this_thread::sleep_for(1100ms);
  canal.mandar(prueba::anotacion(propia, con_plazo_corto.huella(), *desafio));
  revisar_negado(canal, protocolo::RelayAnotar::kTipo, protocolo::MotivoRelay::firma_invalida);
  CHECK(con_plazo_corto.el_relay().servidores_anotados() == 0);
}

TEST_CASE("relay programa y servidor de mentira se hablan por el puente con TLS de punta a punta") {
  auto opciones = prueba::opciones_de_relay_de_prueba();
  opciones.bytes_por_segundo_servidor = 50000000;
  opciones.bytes_por_segundo_total = 50000000;
  prueba::RelayDePrueba relay_de_prueba(opciones);
  prueba::ServidorFalso servidor(relay_de_prueba.puerto(), relay_de_prueba.huella());
  REQUIRE(servidor.anotarse());
  auto puente = armar_puente(servidor);
  REQUIRE(puente);
  CHECK(puente->programa->tls().huella_confirmada());
  REQUIRE(puente->programa->tls().huella_del_otro());
  CHECK(*puente->programa->tls().huella_del_otro() == servidor.huella());
  CHECK(eco_anda(*puente));
  const auto grande = datos_de_prueba(1 << 20);
  const auto vuelta = prueba::pasar(*puente->programa, *puente->servidor, grande, true);
  CHECK(vuelta.size() == grande.size());
  CHECK(vuelta == grande);
}

TEST_CASE("relay un pase repetido o vencido no abre nada") {
  auto opciones = prueba::opciones_de_relay_de_prueba();
  opciones.vence_pase = 400ms;
  prueba::RelayDePrueba relay_de_prueba(opciones);
  const auto puerto = relay_de_prueba.puerto();
  prueba::ServidorFalso servidor(puerto, relay_de_prueba.huella());
  REQUIRE(servidor.anotarse());
  auto puente = armar_puente(servidor, false);
  REQUIRE(puente);
  CHECK(prueba::cerrado_por_el_otro(servidor.abrir_datos(puente->pase)->socket()));
  CHECK(eco_anda(*puente));
  protocolo::Pase32 inventado{};
  inventado.fill(0x42);
  CHECK(prueba::cerrado_por_el_otro(servidor.abrir_datos(inventado)->socket()));
  {
    auto programa = prueba::saludar_puente(puerto, servidor.huella());
    const auto persona = servidor.esperar_persona();
    REQUIRE(persona);
    CHECK(prueba::cerrado_por_el_otro(servidor.abrir_datos(persona->pase, &kOtraIp)->socket()));
  }
  auto programa = prueba::saludar_puente(puerto, servidor.huella());
  const auto persona = servidor.esperar_persona();
  REQUIRE(persona);
  std::this_thread::sleep_for(600ms);
  CHECK(prueba::cerrado_por_el_otro(servidor.abrir_datos(persona->pase)->socket()));
  CHECK(prueba::cerrado_por_el_otro(programa));
  CHECK(eco_anda(*puente));
}

TEST_CASE("relay puentes que nunca saludan no ocupan lugares y vencen") {
  auto opciones = prueba::opciones_de_relay_de_prueba();
  opciones.plazo_puente = 1000ms;
  opciones.medias_por_ip = 3;
  opciones.personas = 1;
  prueba::RelayDePrueba relay_de_prueba(opciones);
  const auto puerto = relay_de_prueba.puerto();
  prueba::ServidorFalso servidor(puerto, relay_de_prueba.huella());
  REQUIRE(servidor.anotarse());
  const std::array<std::uint8_t, 1> medio{protocolo::kSaludoPuente};
  std::vector<Socket> colgados;
  const auto colgar = [&](bool con_medio) {
    colgados.push_back(ventrik::red::conectar({prueba::kLocal, puerto}, 2000ms));
    REQUIRE(colgados.back().valido());
    if (con_medio) REQUIRE(prueba::mandar_crudo(colgados.back(), medio));
  };
  for (int i = 0; i < 5; ++i) colgar(i >= 3);
  auto puente = armar_puente(servidor);
  REQUIRE(puente);
  colgar(true);
  std::this_thread::sleep_for(100ms);
  auto de_mas = ventrik::red::conectar({prueba::kLocal, puerto}, 2000ms);
  REQUIRE(prueba::mandar_crudo(de_mas, medio));
  const auto inicio = Reloj::now();
  CHECK(prueba::cerrado_por_el_otro(de_mas, 500ms));
  CHECK(Reloj::now() - inicio < 500ms);
  for (const auto& colgado : colgados) CHECK(prueba::cerrado_por_el_otro(colgado));
  CHECK(eco_anda(*puente));
  CHECK(servidor.canal().sincronizar());
}

TEST_CASE("relay mas de 16 personas contando solo las admitidas") {
  prueba::RelayDePrueba relay_de_prueba;
  prueba::ServidorFalso servidor(relay_de_prueba.puerto(), relay_de_prueba.huella());
  const auto anotado = servidor.anotarse();
  REQUIRE(anotado);
  CHECK(anotado->tope_personas == 16);
  auto sin_admitir = armar_puente(servidor, false);
  REQUIRE(sin_admitir);
  std::vector<PuenteFalso> admitidos;
  for (int i = 0; i < 16; ++i) {
    auto puente = armar_puente(servidor);
    REQUIRE(puente);
    admitidos.push_back(std::move(*puente));
  }
  auto de_mas = armar_puente(servidor, false);
  REQUIRE(de_mas);
  protocolo::RelayAdmitida admitida;
  admitida.pase = de_mas->pase;
  servidor.canal().mandar(admitida);
  revisar_negado(servidor.canal(), protocolo::RelayAdmitida::kTipo, protocolo::MotivoRelay::lleno);
  CHECK(prueba::cerrado_por_el_otro(de_mas->programa->socket()));
  admitidos.pop_back();
  std::this_thread::sleep_for(300ms);
  CHECK(armar_puente(servidor).has_value());
  CHECK(eco_anda(*sin_admitir));
  CHECK(eco_anda(admitidos.front()));
}

TEST_CASE("relay el puente corta lo que no empieza como TLS") {
  prueba::RelayDePrueba relay_de_prueba;
  const auto puerto = relay_de_prueba.puerto();
  prueba::ServidorFalso servidor(puerto, relay_de_prueba.huella());
  REQUIRE(servidor.anotarse());
  auto web = ventrik::red::conectar({prueba::kLocal, puerto}, 2000ms);
  const std::vector<std::uint8_t> pedido_web{'G', 'E', 'T', ' ', '/', ' ', 'H', 'T', 'T', 'P', '/', '1', '.', '0', 10, 10};
  REQUIRE(prueba::mandar_crudo(web, pedido_web));
  CHECK(prueba::cerrado_por_el_otro(web, 1000ms));
  auto programa = prueba::saludar_puente(puerto, servidor.huella());
  const auto persona = servidor.esperar_persona();
  REQUIRE(persona);
  auto datos = servidor.abrir_datos(persona->pase);
  const std::vector<std::uint8_t> en_claro{'h', 'o', 'l', 'a', ' ', 'e', 'n', ' ', 'c', 'l', 'a', 'r', 'o'};
  REQUIRE(prueba::mandar_crudo(programa, en_claro));
  CHECK(prueba::cerrado_por_el_otro(programa));
  CHECK(prueba::cerrado_por_el_otro(datos->socket()));
  CHECK(servidor.canal().sincronizar());
}

TEST_CASE("relay cortar y bloquear frena esa IP solo para ese servidor") {
  prueba::RelayDePrueba relay_de_prueba;
  const auto puerto = relay_de_prueba.puerto();
  prueba::ServidorFalso a(puerto, relay_de_prueba.huella());
  prueba::ServidorFalso b(puerto, relay_de_prueba.huella());
  REQUIRE(a.anotarse());
  REQUIRE(b.anotarse());
  auto puente = armar_puente(a, true, &kOtraIp);
  REQUIRE(puente);
  protocolo::RelayCortar cortar;
  cortar.ip = kOtraIp;
  cortar.segundos = 60;
  CHECK(a.pedir(cortar));
  CHECK(prueba::cerrado_por_el_otro(puente->programa->socket()));
  CHECK(prueba::cerrado_por_el_otro(puente->servidor->socket()));
  auto bloqueado = prueba::saludar_puente(puerto, a.huella(), &kOtraIp);
  CHECK_FALSE(a.esperar_persona(500ms).has_value());
  CHECK(prueba::cerrado_por_el_otro(bloqueado));
  CHECK(armar_puente(b, true, &kOtraIp).has_value());
  CHECK(armar_puente(a).has_value());
}

TEST_CASE("relay voz pasa con testigo ida y vuelta y numero") {
  VozDePrueba voz;
  const auto vuelta = prueba::voz_con_numero(voz.alta.numero, 0x22);
  REQUIRE(ventrik::red::enviar_a(voz.servidor.udp(), {prueba::kLocal, voz.relay.puerto()}, vuelta));
  CHECK(prueba::recibir_udp(voz.programa) == vuelta);
  const auto otra = prueba::voz_con_numero(voz.alta.numero, 0x23);
  REQUIRE(ventrik::red::enviar_a(voz.programa, {prueba::kLocal, voz.relay.puerto()}, otra));
  CHECK(prueba::recibir_udp(voz.servidor.udp()) == otra);
}

TEST_CASE("relay UDP desde otra IP sin numero valido se descarta") {
  VozDePrueba voz;
  const Direccion relay{prueba::kLocal, voz.relay.puerto()};
  auto ajeno = ventrik::red::abrir_udp(kOtraIp);
  REQUIRE(ajeno.valido());
  REQUIRE(ventrik::red::enviar_a(ajeno, relay, prueba::voz_con_numero(voz.alta.numero + 1, 0x33)));
  REQUIRE(ventrik::red::enviar_a(voz.programa, relay, prueba::voz_con_numero(voz.alta.numero + 1, 0x34)));
  REQUIRE(ventrik::red::enviar_a(voz.programa, relay, prueba::voz_con_numero(voz.alta.numero, 0x35, false)));
  CHECK_FALSE(prueba::recibir_udp(voz.servidor.udp(), 400ms).has_value());
  const auto desde_otra = prueba::voz_con_numero(voz.alta.numero, 0x36);
  REQUIRE(ventrik::red::enviar_a(ajeno, relay, desde_otra));
  const auto control = prueba::recibir_udp(ajeno);
  REQUIRE(control.has_value());
  CHECK(control->size() == ventrik::protocolo::kBytesControlDeVoz);
  CHECK_FALSE(prueba::recibir_udp(voz.servidor.udp(), 400ms).has_value());
  REQUIRE(ventrik::red::enviar_a(ajeno, relay, desde_otra));
  CHECK(prueba::recibir_udp(voz.servidor.udp()) == desde_otra);
  const auto respuesta = prueba::voz_con_numero(voz.alta.numero, 0x37);
  for (int vez = 0; vez < 2; ++vez) {
    REQUIRE(ventrik::red::enviar_a(voz.servidor.udp(), relay, respuesta));
    CHECK(prueba::recibir_udp(ajeno) == respuesta);
  }
  REQUIRE(ventrik::red::enviar_a(voz.servidor.udp(), relay, respuesta));
  CHECK_FALSE(prueba::recibir_udp(ajeno, 400ms).has_value());
  CHECK_FALSE(prueba::recibir_udp(voz.programa, 50ms).has_value());
}

TEST_CASE("relay no prueba el puerto de otra IP ni de su propia red") {
  {
    auto opciones = prueba::opciones_de_relay_de_prueba();
    opciones.probar_esta_pc = false;
    prueba::RelayDePrueba relay_de_prueba(opciones);
    prueba::CanalDeRelay canal(relay_de_prueba.puerto(), relay_de_prueba.huella());
    protocolo::RelayPedirPrueba pedido;
    pedido.puerto = 7700;
    canal.mandar(pedido);
    const auto resultado = canal.esperar<protocolo::RelayResultadoDePrueba>();
    REQUIRE(resultado);
    CHECK(n(resultado->tcp) == n(protocolo::ResultadoDePrueba::misma_red));
    CHECK(n(resultado->udp) == n(protocolo::ResultadoDePrueba::misma_red));
  }
  prueba::RelayDePrueba relay_de_prueba;
  prueba::CanalDeRelay canal(relay_de_prueba.puerto(), relay_de_prueba.huella(), &kOtraIp);
  RespondedorDePuerto respondedor;
  const auto resultado = probar_puerto(canal, respondedor, Respuesta::bien, false);
  REQUIRE(resultado);
  CHECK(n(resultado->tcp) == n(protocolo::ResultadoDePrueba::no_responde));
  CHECK(n(resultado->udp) == n(protocolo::ResultadoDePrueba::no_probado));
}

TEST_CASE("relay prueba de puerto da anda no responde y numero malo") {
  prueba::RelayDePrueba relay_de_prueba;
  prueba::CanalDeRelay canal(relay_de_prueba.puerto(), relay_de_prueba.huella());
  {
    RespondedorDePuerto respondedor;
    const auto resultado = probar_puerto(canal, respondedor, Respuesta::bien, true);
    REQUIRE(resultado);
    CHECK(n(resultado->tcp) == n(protocolo::ResultadoDePrueba::anda));
    CHECK(n(resultado->udp) == n(protocolo::ResultadoDePrueba::anda));
  }
  {
    RespondedorDePuerto respondedor;
    const auto resultado = probar_puerto(canal, respondedor, Respuesta::cambiada, true);
    REQUIRE(resultado);
    CHECK(n(resultado->tcp) == n(protocolo::ResultadoDePrueba::numero_malo));
    CHECK(n(resultado->udp) == n(protocolo::ResultadoDePrueba::numero_malo));
  }
  RespondedorDePuerto respondedor;
  const auto resultado = probar_puerto(canal, respondedor, Respuesta::callada, false);
  REQUIRE(resultado);
  CHECK(n(resultado->tcp) == n(protocolo::ResultadoDePrueba::no_responde));
}

TEST_CASE("relay techo de velocidad por servidor") {
  auto opciones = prueba::opciones_de_relay_de_prueba();
  opciones.bytes_por_segundo_servidor = 60000;
  prueba::RelayDePrueba relay_de_prueba(opciones);
  prueba::ServidorFalso servidor(relay_de_prueba.puerto(), relay_de_prueba.huella());
  const auto anotado = servidor.anotarse();
  REQUIRE(anotado);
  CHECK(anotado->tope_bytes_por_segundo == 60000);
  auto puente = armar_puente(servidor);
  REQUIRE(puente);
  const auto datos = datos_de_prueba(120000);
  const auto inicio = Reloj::now();
  const auto llego = prueba::pasar(*puente->programa, *puente->servidor, datos, false, 8s);
  const auto tardo = std::chrono::duration_cast<std::chrono::milliseconds>(Reloj::now() - inicio).count();
  CHECK(llego == datos);
  CHECK(tardo >= 800);
  CHECK(tardo < 4000);
}

TEST_CASE("relay cuota diaria corta y niega puentes nuevos") {
  auto opciones = prueba::opciones_de_relay_de_prueba();
  opciones.cuota_diaria_servidor = 65536;
  prueba::RelayDePrueba relay_de_prueba(opciones);
  prueba::ServidorFalso servidor(relay_de_prueba.puerto(), relay_de_prueba.huella());
  const auto anotado = servidor.anotarse();
  REQUIRE(anotado);
  CHECK(anotado->cuota_diaria == 65536);
  auto puente = armar_puente(servidor);
  REQUIRE(puente);
  const auto datos = datos_de_prueba(256 * 1024);
  const auto llego = prueba::pasar(*puente->programa, *puente->servidor, datos, false, 3s);
  CHECK(llego.size() < datos.size());
  CHECK(prueba::cerrado_por_el_otro(puente->programa->socket()));
  auto nuevo = prueba::saludar_puente(relay_de_prueba.puerto(), servidor.huella());
  CHECK_FALSE(servidor.esperar_persona(500ms).has_value());
  CHECK(prueba::cerrado_por_el_otro(nuevo));
}

TEST_CASE("relay 32 servidores de mentira no dejan afuera a uno con gente") {
  auto opciones = prueba::opciones_de_relay_de_prueba();
  opciones.cesion_tras = std::chrono::seconds(0);
  prueba::RelayDePrueba relay_de_prueba(opciones);
  const auto puerto = relay_de_prueba.puerto();
  prueba::ServidorFalso real(puerto, relay_de_prueba.huella());
  REQUIRE(real.anotarse());
  auto puente = armar_puente(real);
  REQUIRE(puente);
  std::vector<std::unique_ptr<prueba::ServidorFalso>> falsos;
  for (int i = 0; i < 39; ++i) {
    falsos.push_back(std::make_unique<prueba::ServidorFalso>(puerto, relay_de_prueba.huella()));
    REQUIRE(falsos.back()->anotarse());
  }
  CHECK(prueba::esperar_que([&] { return relay_de_prueba.el_relay().servidores_anotados() == 32; }));
  CHECK(falsos.front()->canal().esperar_corte());
  CHECK(real.canal().sincronizar());
  CHECK(eco_anda(*puente));
  CHECK(armar_puente(real).has_value());
}

TEST_CASE("relay reiniciado conserva su huella y el servidor puede volver a anotarse") {
  const std::wstring carpeta_relay = carpeta_nueva();
  const std::wstring carpeta_servidor = carpeta_nueva();
  std::optional<ventrik::cifrado::Huella> huella_antes;
  std::uint16_t puerto_antes = 0;
  {
    RelayConCarpeta relay(carpeta_relay, 0);
    huella_antes = relay.huella();
    puerto_antes = relay.puerto();
    prueba::ServidorFalso servidor(relay.puerto(), relay.huella(), identidad_de(carpeta_servidor));
    REQUIRE(servidor.anotarse());
  }
  {
    RelayConCarpeta relay(carpeta_relay, puerto_antes);
    CHECK(relay.huella() == *huella_antes);
    CHECK(relay.puerto() == puerto_antes);
    prueba::ServidorFalso servidor(relay.puerto(), *huella_antes, identidad_de(carpeta_servidor));
    CHECK(servidor.anotarse());
    CHECK(armar_puente(servidor).has_value());
  }
  borrar_carpeta(carpeta_relay);
  borrar_carpeta(carpeta_servidor);
}

TEST_CASE("relay codigos cortos se anotan se buscan y se quitan") {
  prueba::RelayDePrueba relay_de_prueba;
  const auto puerto = relay_de_prueba.puerto();
  prueba::ServidorFalso a(puerto, relay_de_prueba.huella());
  auto b = std::make_unique<prueba::ServidorFalso>(puerto, relay_de_prueba.huella());
  REQUIRE(a.anotarse());
  REQUIRE(b->anotarse());
  protocolo::RelayAnotarCodigo codigo;
  codigo.huella_lenta.fill(0x5C);
  CHECK(a.pedir(codigo));
  prueba::CanalDeRelay programa(puerto, relay_de_prueba.huella());
  protocolo::RelayBuscarCodigo buscar;
  buscar.huella_lenta = codigo.huella_lenta;
  programa.mandar(buscar);
  auto hallado = programa.esperar<protocolo::RelayCodigo>();
  REQUIRE(hallado);
  CHECK(hallado->huella_servidor == a.huella().bytes());
  b->canal().mandar(codigo);
  revisar_negado(b->canal(), protocolo::RelayAnotarCodigo::kTipo, protocolo::MotivoRelay::no_permitido);
  protocolo::RelayAnotarCodigo vencido;
  vencido.huella_lenta.fill(0x77);
  vencido.vence_ms = 1;
  b->canal().mandar(vencido);
  revisar_negado(b->canal(), protocolo::RelayAnotarCodigo::kTipo, protocolo::MotivoRelay::no_permitido);
  protocolo::RelayQuitarCodigo quitar;
  quitar.huella_lenta = codigo.huella_lenta;
  CHECK(a.pedir(quitar));
  programa.mandar(buscar);
  revisar_negado(programa, protocolo::RelayBuscarCodigo::kTipo, protocolo::MotivoRelay::no_esta);
  CHECK(b->pedir(codigo));
  programa.mandar(buscar);
  hallado = programa.esperar<protocolo::RelayCodigo>();
  REQUIRE(hallado);
  CHECK(hallado->huella_servidor == b->huella().bytes());
  b.reset();
  CHECK(prueba::esperar_que([&] { return relay_de_prueba.el_relay().servidores_anotados() == 1; }));
  programa.mandar(buscar);
  revisar_negado(programa, protocolo::RelayBuscarCodigo::kTipo, protocolo::MotivoRelay::no_esta);
}

TEST_CASE("relay la voz por UDP no pasa del techo de velocidad del servidor") {
  auto opciones = prueba::opciones_de_relay_de_prueba();
  opciones.bytes_por_segundo_servidor = 6000;
  VozDePrueba voz(opciones);
  std::this_thread::sleep_for(1100ms);
  const auto ida = prueba::voz_con_numero(voz.alta.numero, 0x33);
  int llegaron = 0;
  for (int tanda = 0; tanda < 30; ++tanda) {
    for (int i = 0; i < 20; ++i) {
      REQUIRE(ventrik::red::enviar_a(voz.programa, {prueba::kLocal, voz.relay.puerto()}, ida));
    }
    while (prueba::recibir_udp(voz.servidor.udp(), 10ms)) ++llegaron;
  }
  while (prueba::recibir_udp(voz.servidor.udp(), 300ms)) ++llegaron;
  CHECK(llegaron > 0);
  CHECK(llegaron < 300);
  std::this_thread::sleep_for(1100ms);
  CHECK(hasta_que_llegue(voz.programa, voz.relay.puerto(), ida, voz.servidor.udp()) == ida);
}

TEST_CASE("relay una consulta de programa no vive mas que su tope aunque mande pings") {
  auto opciones = prueba::opciones_de_relay_de_prueba();
  opciones.inactividad_programa = 1s;
  prueba::RelayDePrueba relay_de_prueba(opciones);
  prueba::ConsultaDePrueba consulta(relay_de_prueba.puerto(), relay_de_prueba.huella());
  const auto inicio = Reloj::now();
  while (Reloj::now() - inicio < 6s) {
    if (!consulta.intentar(protocolo::RelayPedirIp{}) || !consulta.esperar<protocolo::RelayIp>(500ms)) break;
    std::this_thread::sleep_for(300ms);
  }
  const auto vivio = Reloj::now() - inicio;
  CHECK(vivio >= 1500ms);
  CHECK(vivio < 4s);
}

TEST_CASE("relay puentes que no terminan de saludar cuentan como fallas") {
  auto opciones = prueba::opciones_de_relay_de_prueba();
  opciones.plazo_puente = 1000ms;
  opciones.proteccion.fallas_para_bloquear = 3;
  prueba::RelayDePrueba relay_de_prueba(opciones);
  const auto puerto = relay_de_prueba.puerto();
  const std::array<std::uint8_t, 1> medio{protocolo::kSaludoPuente};
  std::vector<Socket> colgados;
  for (int i = 0; i < 3; ++i) {
    colgados.push_back(ventrik::red::conectar({prueba::kLocal, puerto}, 2000ms));
    REQUIRE(colgados.back().valido());
    REQUIRE(prueba::mandar_crudo(colgados.back(), medio));
  }
  for (const auto& colgado : colgados) CHECK(prueba::cerrado_por_el_otro(colgado));
  std::this_thread::sleep_for(100ms);
  auto otra = ventrik::red::conectar({prueba::kLocal, puerto}, 2000ms);
  REQUIRE(otra.valido());
  CHECK(prueba::cerrado_por_el_otro(otra, 500ms));
}

TEST_CASE("Filtro6664 el relay devuelve la prueba lenta del código encontrado") {
  prueba::RelayDePrueba relay_de_prueba;
  const auto puerto = relay_de_prueba.puerto();
  prueba::ServidorFalso a(puerto, relay_de_prueba.huella());
  REQUIRE(a.anotarse());
  protocolo::RelayAnotarCodigo codigo;
  codigo.huella_lenta.fill(0x5D);
  codigo.prueba.fill(0xA1);
  CHECK(a.pedir(codigo));
  prueba::CanalDeRelay programa(puerto, relay_de_prueba.huella());
  protocolo::RelayBuscarCodigo buscar;
  buscar.huella_lenta = codigo.huella_lenta;
  programa.mandar(buscar);
  auto hallado = programa.esperar<protocolo::RelayCodigo>();
  REQUIRE(hallado);
  CHECK(hallado->huella_servidor == a.huella().bytes());
  CHECK(hallado->prueba == codigo.prueba);
  codigo.prueba.fill(0xC3);
  CHECK(a.pedir(codigo));
  programa.mandar(buscar);
  hallado = programa.esperar<protocolo::RelayCodigo>();
  REQUIRE(hallado);
  CHECK(hallado->prueba == codigo.prueba);
}
