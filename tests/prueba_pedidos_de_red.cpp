#include <array>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <optional>
#include <string>
#include <type_traits>
#include <vector>

#include <gsl/gsl>

#include "common/cifrado/boveda.h"
#include "common/protocol/caminos.h"
#include "common/protocol/pedidos.h"
#include "caminos_de_prueba.h"
#include <doctest/doctest.h>

using namespace ventrik::protocolo;

TEST_CASE("Los motivos, los avisos y las tablas de invitaciones de la etapa 6 tienen sus números") {
  CHECK(static_cast<int>(MotivoNegado::invitacion_invalida) == 22);
  CHECK(static_cast<int>(MotivoNegado::invitacion_vencida) == 23);
  CHECK(static_cast<int>(MotivoNegado::invitacion_gastada) == 24);
  CHECK(static_cast<int>(MotivoNegado::solo_con_invitacion) == 25);
  CHECK(static_cast<int>(MotivoNegado::demasiadas_invitaciones) == 26);
  CHECK(static_cast<int>(MotivoNegado::relay_lleno) == 27);

  CHECK(static_cast<int>(MotivoPresentacion::codigo_usado) == 16);
  CHECK(static_cast<int>(MotivoPresentacion::invitacion_invalida) == 17);
  CHECK(static_cast<int>(MotivoPresentacion::invitacion_vencida) == 18);
  CHECK(static_cast<int>(MotivoPresentacion::invitacion_gastada) == 19);
  CHECK(static_cast<int>(MotivoPresentacion::solo_con_invitacion) == 20);
  CHECK(kUltimoMotivoPresentacion == MotivoPresentacion::solo_con_invitacion);

  CHECK(static_cast<int>(ventrik::protocolo::Seguridad::invitacion_creada) == 15);
  CHECK(static_cast<int>(ventrik::protocolo::Seguridad::invitacion_anulada) == 16);
  CHECK(static_cast<int>(ventrik::protocolo::Seguridad::codigos_invalidos) == 17);
  CHECK(kUltimaSeguridad == ventrik::protocolo::Seguridad::codigos_invalidos);

  CHECK(kMaximoInvitaciones == 100);
  CHECK(kBytesSecretoInvitacion == 16);
  CHECK(kLetrasCodigoCorto == 8);
  CHECK(kBytesNumeroDePrueba == 32);
  CHECK(kVencimientosDeInvitacion == std::array<std::uint32_t, 7>{1800, 3600, 21600, 43200, 86400, 604800, 0});
  CHECK(kUsosDeInvitacion == std::array<std::uint16_t, 7>{0, 1, 5, 10, 25, 50, 100});
  CHECK(static_cast<int>(ClaseDeInvitacion::enlace) == 1);
  CHECK(static_cast<int>(ClaseDeInvitacion::codigo_corto) == 2);

  const OpcionesDeInvitacion opciones;
  CHECK(opciones.vence == 5);
  CHECK(opciones.usos == 0);
  CHECK_FALSE(opciones.sin_contrasena);
  CHECK_FALSE(opciones.temporal);
  CHECK_FALSE(opciones.un_solo_uso);

  CHECK(static_cast<int>(EstadoUpnp::fallo) == 5);
  CHECK(kUltimoEstadoUpnp == EstadoUpnp::fallo);
  CHECK(static_cast<int>(EstadoRelay::rechazado) == 5);
  CHECK(kUltimoEstadoRelay == EstadoRelay::rechazado);
  const EstadoDeRed estado;
  CHECK(estado.upnp == EstadoUpnp::apagado);
  CHECK(estado.relay == EstadoRelay::apagado);
  CHECK_FALSE(estado.ip_del_relay);
  CHECK_FALSE(estado.ip_del_modem);

  CHECK(UsarInvitacion::kTipo == TipoMensaje::usar_invitacion);
  CHECK(CrearInvitacion::kTipo == TipoMensaje::crear_invitacion);
  CHECK(PedirInvitaciones::kTipo == TipoMensaje::pedir_invitaciones);
  CHECK(AnularInvitacion::kTipo == TipoMensaje::anular_invitacion);
  CHECK(InvitacionCreada::kTipo == TipoMensaje::invitacion_creada);
  CHECK(ListaDeInvitaciones::kTipo == TipoMensaje::lista_de_invitaciones);
  CHECK(PedirConfigDeRed::kTipo == TipoMensaje::pedir_config_de_red);
  CHECK(CambiarConfigDeRed::kTipo == TipoMensaje::cambiar_config_de_red);
  CHECK(ConfigDeRedDelServidor::kTipo == TipoMensaje::config_de_red);
  CHECK(EsperarPruebaDePuerto::kTipo == TipoMensaje::esperar_prueba_de_puerto);

  const ClaveVoz clave;
  CHECK(clave.numero == 0);
  static_assert(std::is_same<decltype(ClaveVoz::numero), std::uint64_t>::value, "");
  const InvitacionInfo info;
  CHECK(info.creador.empty());
  CHECK(info.usos_maximos == 0);
  CHECK_FALSE(info.anulada);
}

TEST_CASE("Los pedidos de invitaciones y de red son pedidos, y sus respuestas no") {
  for (const std::uint16_t tipo : std::initializer_list<std::uint16_t>{57, 58, 66, 67, 68, 69}) {
    CHECK(es_pedido(tipo));
  }
  for (const std::uint16_t tipo : std::initializer_list<std::uint16_t>{10, 29, 55, 60, 61, 62, 64}) {
    CHECK(es_pedido(tipo));
  }
  for (const std::uint16_t tipo :
       std::initializer_list<std::uint16_t>{1, 30, 56, 59, 65, 70, 74, 75, 76, 80, 92, 111}) {
    CHECK_FALSE(es_pedido(tipo));
  }
  const auto negado = leer_mensaje<Negado>(std::vector<std::uint8_t>{66, 0, 1});
  REQUIRE(negado);
  CHECK(negado->pedido == TipoMensaje::crear_invitacion);
  CHECK(negado->motivo == MotivoNegado::sin_permiso);
  CHECK(leer_mensaje<Negado>(std::vector<std::uint8_t>{57, 0, 4}));
  CHECK(leer_mensaje<Negado>(std::vector<std::uint8_t>{69, 0, 3}));
  CHECK(leer_mensaje<Negado>(std::vector<std::uint8_t>{58, 0, 2}));
  CHECK_FALSE(leer_mensaje<Negado>(std::vector<std::uint8_t>{65, 0, 1}));
  CHECK_FALSE(leer_mensaje<Negado>(std::vector<std::uint8_t>{70, 0, 1}));
}

TEST_CASE("El rechazo de la presentación acepta los motivos de invitación y nada después") {
  for (std::uint8_t motivo = 1; motivo <= 20; ++motivo) {
    const auto leido = leer_mensaje<PresentacionRechazada>(std::vector<std::uint8_t>{motivo, 3, 0});
    REQUIRE(leido);
    CHECK(static_cast<int>(leido->motivo) == motivo);
    CHECK(leido->espera == 3);
  }
  CHECK_FALSE(leer_mensaje<PresentacionRechazada>(std::vector<std::uint8_t>{21, 0, 0}));
  CHECK_FALSE(leer_mensaje<PresentacionRechazada>(std::vector<std::uint8_t>{0, 0, 0}));
  Escritor escritor;
  escribir(escritor, PresentacionRechazada{MotivoPresentacion::solo_con_invitacion, 0});
  CHECK(escritor.datos() == std::vector<std::uint8_t>{20, 0, 0});
}

TEST_CASE("La clave de la voz lleva al final el número de 8 bytes") {
  ClaveVoz clave;
  clave.identidad.fill(1);
  clave.voz_fija = true;
  clave.numero = 0x0807060504030201ull;
  Escritor escritor;
  escribir(escritor, clave);
  REQUIRE(escritor.ok());
  std::vector<std::uint8_t> esperado(16, 1);
  esperado.insert(esperado.end(), {1, 1, 2, 3, 4, 5, 6, 7, 8});
  CHECK(escritor.datos() == esperado);
  const auto leida = leer_mensaje<ClaveVoz>(esperado);
  REQUIRE(leida);
  CHECK(leida->identidad == clave.identidad);
  CHECK(leida->voz_fija);
  CHECK(leida->numero == 0x0807060504030201ull);
  CHECK_FALSE(leer_mensaje<ClaveVoz>(gsl::span<const std::uint8_t>(esperado).first(esperado.size() - 1)));
  esperado.push_back(0);
  CHECK_FALSE(leer_mensaje<ClaveVoz>(esperado));
}

namespace {
using Bytes = std::vector<std::uint8_t>;

template <typename Mensaje>
Bytes en_bytes(const Mensaje& mensaje) {
  Escritor escritor;
  escribir(escritor, mensaje);
  REQUIRE(escritor.ok());
  return escritor.datos();
}

template <typename Mensaje>
bool se_escribe(const Mensaje& mensaje) {
  Escritor escritor;
  escribir(escritor, mensaje);
  return escritor.ok();
}

template <typename Mensaje>
Bytes ida_y_vuelta(const Mensaje& mensaje) {
  const Bytes bytes = en_bytes(mensaje);
  const auto leido = leer_mensaje<Mensaje>(bytes);
  REQUIRE(leido);
  CHECK(en_bytes(*leido) == bytes);
  for (std::size_t largo = 0; largo < bytes.size(); ++largo) {
    CHECK_FALSE(leer_mensaje<Mensaje>(gsl::span<const std::uint8_t>(bytes).first(largo)));
  }
  Bytes de_mas = bytes;
  de_mas.push_back(0);
  CHECK_FALSE(leer_mensaje<Mensaje>(de_mas));
  return bytes;
}

CodigoCorto codigo_de(const char* letras) {
  CodigoCorto codigo{};
  for (std::size_t i = 0; i < codigo.size(); ++i) {
    codigo[i] = static_cast<std::uint8_t>(letras[i]);
  }
  return codigo;
}

SecretoInvitacion secreto_de_prueba() {
  SecretoInvitacion secreto{};
  for (std::size_t i = 0; i < secreto.size(); ++i) {
    secreto[i] = static_cast<std::uint8_t>(i + 1);
  }
  return secreto;
}

Bytes junto(Bytes primero, const Bytes& segundo) {
  primero.insert(primero.end(), segundo.begin(), segundo.end());
  return primero;
}
}

TEST_CASE("Usar una invitación lleva la clase y el secreto o las 8 letras, y nada más") {
  UsarInvitacion por_enlace;
  por_enlace.secreto = secreto_de_prueba();
  const Bytes enlace = ida_y_vuelta(por_enlace);
  const SecretoInvitacion secreto = secreto_de_prueba();
  CHECK(enlace == junto(Bytes{1}, Bytes(secreto.begin(), secreto.end())));
  const auto leido_enlace = leer_mensaje<UsarInvitacion>(enlace);
  REQUIRE(leido_enlace);
  CHECK(leido_enlace->clase == ClaseDeInvitacion::enlace);
  CHECK(leido_enlace->secreto == secreto_de_prueba());
  CHECK(leido_enlace->codigo == CodigoCorto{});

  UsarInvitacion por_codigo;
  por_codigo.clase = ClaseDeInvitacion::codigo_corto;
  por_codigo.codigo = codigo_de("ABCD2345");
  por_codigo.secreto = secreto_de_prueba();
  const Bytes codigo = ida_y_vuelta(por_codigo);
  CHECK(codigo == Bytes{2, 'A', 'B', 'C', 'D', '2', '3', '4', '5'});
  const auto leido_codigo = leer_mensaje<UsarInvitacion>(codigo);
  REQUIRE(leido_codigo);
  CHECK(leido_codigo->clase == ClaseDeInvitacion::codigo_corto);
  CHECK(leido_codigo->codigo == codigo_de("ABCD2345"));
  CHECK(leido_codigo->secreto == SecretoInvitacion{});
  CHECK(ida_y_vuelta(UsarInvitacion{ClaseDeInvitacion::codigo_corto, {}, codigo_de("ZZZZ7777")}).size() == 9);

  for (const char mala : {'a', 'z', '0', '1', '8', '9', '-', ' ', '\0', '@', '['}) {
    Bytes rota = codigo;
    rota[4] = static_cast<std::uint8_t>(mala);
    CHECK_FALSE(leer_mensaje<UsarInvitacion>(rota));
    UsarInvitacion mal = por_codigo;
    mal.codigo[3] = static_cast<std::uint8_t>(mala);
    CHECK_FALSE(se_escribe(mal));
  }
  Bytes otra_clase = enlace;
  for (const std::uint8_t clase : std::initializer_list<std::uint8_t>{0, 3, 255}) {
    otra_clase[0] = clase;
    CHECK_FALSE(leer_mensaje<UsarInvitacion>(otra_clase));
  }
  CHECK_FALSE(se_escribe(UsarInvitacion{static_cast<ClaseDeInvitacion>(3), {}, {}}));
  CHECK_FALSE(leer_mensaje<UsarInvitacion>(junto(Bytes{2}, Bytes(16, 'A'))));
  CHECK_FALSE(leer_mensaje<UsarInvitacion>(Bytes{1, 1, 2, 3}));
}

TEST_CASE("Las opciones de invitación tienen sus topes y sus bytes fijos") {
  CHECK(ida_y_vuelta(CrearInvitacion{{6, 6, true, false, true}}) == Bytes{6, 6, 1, 0, 1});
  CHECK(ida_y_vuelta(CrearInvitacion{}) == Bytes{5, 0, 0, 0, 0});
  const auto leida = leer_mensaje<CrearInvitacion>(Bytes{0, 3, 0, 1, 0});
  REQUIRE(leida);
  CHECK(leida->opciones.vence == 0);
  CHECK(leida->opciones.usos == 3);
  CHECK(leida->opciones.temporal);
  CHECK_FALSE(leida->opciones.sin_contrasena);
  CHECK_FALSE(leer_mensaje<CrearInvitacion>(Bytes{7, 0, 0, 0, 0}));
  CHECK_FALSE(leer_mensaje<CrearInvitacion>(Bytes{0, 7, 0, 0, 0}));
  CHECK_FALSE(leer_mensaje<CrearInvitacion>(Bytes{0, 0, 2, 0, 0}));
  CHECK_FALSE(leer_mensaje<CrearInvitacion>(Bytes{0, 0, 0, 0, 2}));
  CHECK_FALSE(se_escribe(CrearInvitacion{{7, 0, false, false, false}}));
  CHECK_FALSE(se_escribe(CrearInvitacion{{0, 7, false, false, false}}));
  CHECK(es_opciones_de_invitacion_validas({6, 6, false, false, false}));
  CHECK_FALSE(es_opciones_de_invitacion_validas({7, 0, false, false, false}));
  CHECK_FALSE(es_opciones_de_invitacion_validas({0, 7, false, false, false}));
  Escritor escritor;
  escribir_opciones_de_invitacion(escritor, {1, 2, true, true, true});
  CHECK(escritor.datos() == Bytes{1, 2, 1, 1, 1});
  Lector lector(escritor.datos());
  OpcionesDeInvitacion opciones;
  leer_opciones_de_invitacion(lector, opciones);
  CHECK(lector.terminado());
  CHECK(opciones.un_solo_uso);
  Escritor letras;
  escribir_letras_de_codigo(letras, codigo_de("QRST6543"));
  CHECK(letras.datos() == Bytes{'Q', 'R', 'S', 'T', '6', '5', '4', '3'});
  Lector lector_letras(letras.datos());
  CodigoCorto leido{};
  leer_letras_de_codigo(lector_letras, leido);
  CHECK(lector_letras.terminado());
  CHECK(leido == codigo_de("QRST6543"));

  CHECK(en_bytes(PedirInvitaciones{}).empty());
  CHECK(leer_mensaje<PedirInvitaciones>(Bytes{}));
  CHECK_FALSE(leer_mensaje<PedirInvitaciones>(Bytes{0}));
  CHECK(ida_y_vuelta(AnularInvitacion{0x01020304}) == Bytes{4, 3, 2, 1});
}

TEST_CASE("La invitación creada lleva el número, el secreto, las letras, el vencimiento y los caminos") {
  InvitacionCreada creada;
  creada.id = 7;
  creada.secreto = secreto_de_prueba();
  creada.codigo = codigo_de("WXYZ7777");
  creada.vence_ms = 0x1122334455667788ull;
  creada.caminos.directos = {caminos_de_prueba::camino_ip("1.2.3.4:7700")};
  creada.caminos.relay = caminos_de_prueba::relay_de_prueba();
  const Bytes bytes = ida_y_vuelta(creada);
  Bytes esperado{7, 0, 0, 0};
  esperado = junto(esperado, Bytes(creada.secreto.begin(), creada.secreto.end()));
  esperado = junto(esperado, Bytes{'W', 'X', 'Y', 'Z', '7', '7', '7', '7', 0x88, 0x77, 0x66, 0x55, 0x44, 0x33, 0x22, 0x11});
  esperado = junto(esperado, caminos_de_prueba::escrito(escribir_caminos, creada.caminos));
  CHECK(bytes == esperado);
  const auto leida = leer_mensaje<InvitacionCreada>(bytes);
  REQUIRE(leida);
  CHECK(leida->id == 7);
  CHECK(leida->secreto == creada.secreto);
  CHECK(leida->codigo == creada.codigo);
  CHECK(leida->vence_ms == creada.vence_ms);
  REQUIRE(leida->caminos.directos.size() == 1);
  CHECK(leida->caminos.directos[0].direccion == creada.caminos.directos[0].direccion);
  REQUIRE(leida->caminos.relay);
  CHECK(leida->caminos.relay->huella == creada.caminos.relay->huella);

  Bytes rota = bytes;
  rota[4 + 16] = '1';
  CHECK_FALSE(leer_mensaje<InvitacionCreada>(rota));
  InvitacionCreada mala = creada;
  mala.codigo[0] = 'a';
  CHECK_FALSE(se_escribe(mala));
  InvitacionCreada sin_caminos;
  sin_caminos.codigo = codigo_de("AAAAAAAA");
  CHECK(ida_y_vuelta(sin_caminos).size() == 4 + 16 + 8 + 8 + 2);
  InvitacionCreada sin_letras;
  CHECK_FALSE(se_escribe(sin_letras));
}

TEST_CASE("La lista de invitaciones lleva hasta 100, con nombres válidos o vacíos") {
  InvitacionInfo info;
  info.id = 3;
  info.creador = "Ana";
  info.creada_ms = 10;
  info.vence_ms = 20;
  info.usos_maximos = 5;
  info.usos = 2;
  info.sin_contrasena = true;
  info.anulada = true;
  ListaDeInvitaciones lista;
  lista.lista = {info};
  const Bytes bytes = ida_y_vuelta(lista);
  CHECK(bytes == Bytes{1, 0, 3, 0, 0, 0, 3, 0, 'A', 'n', 'a', 0, 0, 10, 0, 0, 0, 0, 0, 0, 0,
                       20, 0, 0, 0, 0, 0, 0, 0, 5, 0, 2, 0, 1, 0, 0, 1});
  const auto leida = leer_mensaje<ListaDeInvitaciones>(bytes);
  REQUIRE(leida);
  REQUIRE(leida->lista.size() == 1);
  CHECK(leida->lista[0].creador == "Ana");
  CHECK(leida->lista[0].usada_por.empty());
  CHECK(leida->lista[0].usos_maximos == 5);
  CHECK(leida->lista[0].anulada);
  CHECK_FALSE(leida->lista[0].temporal);

  info.usada_por = "Beto";
  info.temporal = true;
  info.un_solo_uso = true;
  ListaDeInvitaciones llena;
  llena.lista.assign(kMaximoInvitaciones, info);
  ida_y_vuelta(llena);
  llena.lista.push_back(info);
  CHECK_FALSE(se_escribe(llena));
  CHECK_FALSE(leer_mensaje<ListaDeInvitaciones>(Bytes{101, 0}));
  CHECK(ida_y_vuelta(ListaDeInvitaciones{}) == Bytes{0, 0});

  ListaDeInvitaciones rara;
  rara.lista = {info};
  rara.lista[0].creador = " Ana";
  CHECK_FALSE(se_escribe(rara));
  rara.lista[0].creador = "Ana";
  rara.lista[0].usada_por = std::string(65, 'b');
  CHECK_FALSE(se_escribe(rara));
  Bytes con_espacio = bytes;
  con_espacio[8] = ' ';
  CHECK_FALSE(leer_mensaje<ListaDeInvitaciones>(con_espacio));
  Bytes booleano_raro = bytes;
  booleano_raro.back() = 2;
  CHECK_FALSE(leer_mensaje<ListaDeInvitaciones>(booleano_raro));
}

TEST_CASE("La configuración de red del servidor lleva la config y el estado, con direcciones opcionales") {
  ConfigDeRed config;
  config.puerto = 7800;
  config.upnp = true;
  config.relays = {caminos_de_prueba::relay_de_prueba()};
  const Bytes de_la_config = caminos_de_prueba::escrito(escribir_config_de_red, config);
  CHECK(ida_y_vuelta(CambiarConfigDeRed{config}) == de_la_config);
  const auto cambiada = leer_mensaje<CambiarConfigDeRed>(de_la_config);
  REQUIRE(cambiada);
  CHECK(cambiada->config.puerto == 7800);
  CHECK(cambiada->config.upnp);
  ConfigDeRed mala = config;
  mala.puerto = 80;
  CHECK_FALSE(se_escribe(CambiarConfigDeRed{mala}));
  CHECK(en_bytes(PedirConfigDeRed{}).empty());
  CHECK(leer_mensaje<PedirConfigDeRed>(Bytes{}));
  CHECK_FALSE(leer_mensaje<PedirConfigDeRed>(Bytes{1}));

  const Bytes sin_estado = ida_y_vuelta(ConfigDeRedDelServidor{config, {}});
  CHECK(sin_estado == junto(de_la_config, Bytes{0, 0, 0, 0}));

  ConfigDeRedDelServidor del_servidor;
  del_servidor.config = config;
  del_servidor.estado.upnp = EstadoUpnp::abierto;
  del_servidor.estado.relay = EstadoRelay::anotado;
  del_servidor.estado.ip_del_relay = caminos_de_prueba::ip("1.2.3.4:7703");
  del_servidor.estado.ip_del_modem = caminos_de_prueba::ip("[2001:db8::1]:7700");
  const Bytes bytes = ida_y_vuelta(del_servidor);
  Bytes esperado = junto(de_la_config, Bytes{2, 2, 1});
  esperado = junto(esperado, caminos_de_prueba::escrito(escribir_direccion, *del_servidor.estado.ip_del_relay));
  esperado.push_back(1);
  esperado = junto(esperado, caminos_de_prueba::escrito(escribir_direccion, *del_servidor.estado.ip_del_modem));
  CHECK(bytes == esperado);
  const auto leido = leer_mensaje<ConfigDeRedDelServidor>(bytes);
  REQUIRE(leido);
  CHECK(leido->estado.upnp == EstadoUpnp::abierto);
  CHECK(leido->estado.relay == EstadoRelay::anotado);
  REQUIRE(leido->estado.ip_del_relay);
  CHECK(*leido->estado.ip_del_relay == *del_servidor.estado.ip_del_relay);
  REQUIRE(leido->estado.ip_del_modem);
  CHECK(*leido->estado.ip_del_modem == *del_servidor.estado.ip_del_modem);

  ConfigDeRedDelServidor solo_modem;
  solo_modem.estado.ip_del_modem = caminos_de_prueba::ip("1.2.3.4:7700");
  const auto modem = leer_mensaje<ConfigDeRedDelServidor>(ida_y_vuelta(solo_modem));
  REQUIRE(modem);
  CHECK_FALSE(modem->estado.ip_del_relay);
  CHECK(modem->estado.ip_del_modem);

  for (const std::size_t lugar : {de_la_config.size(), de_la_config.size() + 1}) {
    Bytes fuera = sin_estado;
    fuera[lugar] = 6;
    CHECK_FALSE(leer_mensaje<ConfigDeRedDelServidor>(fuera));
  }
  ConfigDeRedDelServidor upnp_raro;
  upnp_raro.estado.upnp = static_cast<EstadoUpnp>(6);
  CHECK_FALSE(se_escribe(upnp_raro));
  ConfigDeRedDelServidor relay_raro;
  relay_raro.estado.relay = static_cast<EstadoRelay>(6);
  CHECK_FALSE(se_escribe(relay_raro));
}

TEST_CASE("Esperar la prueba de puerto lleva los 32 bytes del número") {
  EsperarPruebaDePuerto esperar;
  esperar.numero.fill(9);
  Bytes esperado(32, 9);
  esperado.resize(53, 0);
  CHECK(ida_y_vuelta(esperar) == esperado);
  std::vector<std::uint8_t> marco;
  REQUIRE(armar_mensaje(esperar, marco));
  CHECK(marco.size() > 32);
}

TEST_CASE("La etiqueta de las invitaciones deriva de la bóveda una clave propia de 32 bytes") {
  CHECK(std::string(ventrik::cifrado::kEtiquetaInvitaciones) == "ventrik invitaciones v1");
  const auto boveda = ventrik::cifrado::Boveda::crear_nueva();
  REQUIRE(boveda);
  const auto invitaciones = boveda->derivar(ventrik::cifrado::kEtiquetaInvitaciones);
  const auto historial = boveda->derivar(ventrik::cifrado::kEtiquetaHistorial);
  const auto archivos = boveda->derivar(ventrik::cifrado::kEtiquetaArchivos);
  REQUIRE(invitaciones);
  REQUIRE(historial);
  REQUIRE(archivos);
  CHECK(invitaciones->size() == 32);
  const Bytes propia(invitaciones->bytes().begin(), invitaciones->bytes().end());
  CHECK(propia != Bytes(historial->bytes().begin(), historial->bytes().end()));
  CHECK(propia != Bytes(archivos->bytes().begin(), archivos->bytes().end()));
}
