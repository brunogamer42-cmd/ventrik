#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <limits>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <type_traits>
#include <vector>

#include <windows.h>

#include <gsl/gsl>
#include <sqlite3.h>

#include "caminos_de_prueba.h"
#include "common/utf.h"
#include "server/base.h"
#include "server/consulta.h"
#include <doctest/doctest.h>

using namespace ventrik::servidor;
using Hmac = std::array<std::uint8_t, 32>;
using ventrik::protocolo::ConfigDeRed;

static_assert(std::is_same_v<decltype(&Base::crear_invitacion),
                             std::optional<std::uint32_t> (Base::*)(const InvitacionNueva&, std::uint64_t)>);
static_assert(std::is_same_v<decltype(&Base::invitaciones), std::vector<InvitacionGuardada> (Base::*)(std::uint64_t)>);
static_assert(std::is_same_v<decltype(&Base::invitaciones_activas), std::optional<std::size_t> (Base::*)(std::uint64_t)>);
static_assert(std::is_same_v<decltype(&Base::anular_invitacion), bool (Base::*)(std::uint32_t, std::uint64_t)>);
static_assert(std::is_same_v<decltype(&Base::buscar_invitacion),
                             std::optional<InvitacionGuardada> (Base::*)(const Hmac&, bool, std::uint64_t)>);
static_assert(std::is_same_v<decltype(&Base::usar_invitacion),
                             ResultadoDeUso (Base::*)(const Hmac&, bool, const ClaveDeUsuario&, std::uint64_t)>);
static_assert(std::is_same_v<decltype(&Base::borrar_invitaciones_vencidas), std::size_t (Base::*)(std::uint64_t)>);
static_assert(std::is_same_v<decltype(&Base::huellas_lentas), std::vector<HuellaLentaGuardada> (Base::*)(std::uint64_t)>);
static_assert(std::is_same_v<decltype(&Base::leer_config_de_red), std::optional<ConfigDeRed> (Base::*)()>);
static_assert(std::is_same_v<decltype(&Base::guardar_config_de_red), bool (Base::*)(const ConfigDeRed&)>);
static_assert(std::is_same_v<decltype(&Base::reenvios_upnp), std::vector<ReenvioUpnp> (Base::*)()>);
static_assert(std::is_same_v<decltype(&Base::anotar_reenvio_upnp), bool (Base::*)(const ReenvioUpnp&)>);
static_assert(std::is_same_v<decltype(&Base::quitar_reenvio_upnp), bool (Base::*)(std::uint16_t, bool)>);
static_assert(std::is_same_v<decltype(InvitacionNueva::secreto), Hmac> &&
              std::is_same_v<decltype(InvitacionNueva::codigo), std::optional<Hmac>> &&
              std::is_same_v<decltype(InvitacionGuardada::usada_por), std::optional<ClaveDeUsuario>> &&
              std::is_same_v<decltype(ReenvioUpnp::ip_interna), std::string>);

TEST_CASE("Las estructuras de las invitaciones y de UPnP de la base 9 arrancan en cero") {
  const InvitacionNueva nueva;
  CHECK(nueva.secreto == Hmac{});
  CHECK_FALSE(nueva.codigo);
  CHECK(nueva.creador == ClaveDeUsuario{});
  CHECK((nueva.creada_ms == 0 && nueva.vence_ms == 0 && nueva.usos_maximos == 0));
  CHECK_FALSE((nueva.sin_contrasena || nueva.temporal || nueva.un_solo_uso));
  CHECK_FALSE(nueva.huella_lenta);
  const HuellaLentaGuardada lenta;
  CHECK(lenta.huella_lenta == std::array<std::uint8_t, ventrik::protocolo::kBytesHuellaLenta>{});
  CHECK(lenta.vence_ms == 0);
  const InvitacionGuardada guardada;
  CHECK((guardada.id == 0 && guardada.usos == 0 && guardada.usos_maximos == 0));
  CHECK_FALSE(guardada.usada_por);
  CHECK_FALSE((guardada.sin_contrasena || guardada.temporal || guardada.un_solo_uso || guardada.anulada));
  const ResultadoDeUso uso;
  CHECK(uso.uso == UsoDeInvitacion::error);
  CHECK(uso.id == 0);
  CHECK(static_cast<int>(UsoDeInvitacion::usada) == 0);
  CHECK(static_cast<int>(UsoDeInvitacion::error) == 4);
  const ReenvioUpnp reenvio;
  CHECK((reenvio.puerto_externo == 0 && reenvio.puerto_interno == 0 && reenvio.vence_ms == 0 && !reenvio.udp));
  CHECK(reenvio.ip_interna.empty());
}

TEST_CASE("La consulta compartida de la base guarda y lee enteros, textos y bytes") {
  sqlite3* base = nullptr;
  REQUIRE(sqlite3_open_v2(":memory:", &base, SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, nullptr) == SQLITE_OK);
  const auto cerrar = gsl::finally([base] { sqlite3_close(base); });
  CHECK(ejecutar(base, "CREATE TABLE t(a INTEGER, b TEXT, c BLOB)"));
  CHECK_FALSE(ejecutar(base, "CREATE TABLE"));
  const std::array<std::uint8_t, 3> bytes{1, 2, 3};
  {
    Consulta insertar(base, "INSERT INTO t VALUES (?1, ?2, ?3)");
    insertar.entero(1, 42).texto(2, "hola").bytes(3, bytes);
    CHECK(insertar.paso() == SQLITE_DONE);
  }
  {
    Consulta leer(base, "SELECT a, b, c FROM t");
    REQUIRE(leer.paso() == SQLITE_ROW);
    CHECK(leer.columna_entero(0) == 42);
    CHECK(leer.columna_texto(1) == "hola");
    std::array<std::uint8_t, 3> leidos{};
    CHECK(leer.columna_bytes(2, leidos));
    CHECK(leidos == bytes);
    std::array<std::uint8_t, 2> cortos{};
    CHECK_FALSE(leer.columna_bytes(2, cortos));
    CHECK(leer.columna_blob(2).size() == 3);
    CHECK(leer.paso() == SQLITE_DONE);
  }
  Consulta rota(base, "SELECT nada FROM ninguna");
  CHECK(rota.paso() == SQLITE_ERROR);
  CHECK(ahora_ms() > 1700000000000ull);
  CHECK(kMaximoMs == static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max()));
}

namespace {
const char kTablasDeRed[] =
    "SELECT COUNT(*) FROM sqlite_master WHERE name IN ('invitaciones', 'usos_de_invitaciones', 'usos_por_invitacion',"
    " 'reenvios_upnp', 'relays')";

std::wstring archivo_de_prueba(const wchar_t* nombre) {
  std::array<wchar_t, MAX_PATH> carpeta{};
  REQUIRE(GetTempPathW(static_cast<DWORD>(carpeta.size()), carpeta.data()) > 0);
  return std::wstring(carpeta.data()) + L"ventrik_base_red_" + std::to_wstring(GetCurrentProcessId()) + L"_" + nombre +
         L"_ñ.db";
}

void borrar_base_de_prueba(const std::wstring& archivo) {
  for (const auto* final : {L"", L"-wal", L"-shm", L"-journal"}) {
    DeleteFileW((archivo + final).c_str());
  }
}

void correr_sql(const std::wstring& archivo, const char* sql) {
  sqlite3* base = nullptr;
  REQUIRE(sqlite3_open_v2(ventrik::a_utf8(archivo).c_str(), &base, SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE,
                          nullptr) == SQLITE_OK);
  const auto cerrar = gsl::finally([base] { sqlite3_close(base); });
  REQUIRE(ejecutar(base, sql));
}

std::int64_t numero(const std::wstring& archivo, const char* sql) {
  sqlite3* base = nullptr;
  REQUIRE(sqlite3_open_v2(ventrik::a_utf8(archivo).c_str(), &base, SQLITE_OPEN_READWRITE, nullptr) == SQLITE_OK);
  const auto cerrar = gsl::finally([base] { sqlite3_close(base); });
  Consulta consulta(base, sql);
  REQUIRE(consulta.paso() == SQLITE_ROW);
  return consulta.columna_entero(0);
}

ClaveDeUsuario clave_de(std::uint8_t semilla) {
  ClaveDeUsuario clave{};
  clave.fill(semilla);
  clave[0] = 4;
  return clave;
}

UsuarioGuardado usuario_de(std::uint8_t semilla, const std::string& nombre) {
  UsuarioGuardado usuario;
  usuario.clave = clave_de(semilla);
  usuario.nombre = nombre;
  usuario.creado_ms = 5;
  usuario.visto_ms = ahora_ms();
  return usuario;
}
}

TEST_CASE("Una base 8 de verdad pasa a la 9 con las tablas de red y conserva todo lo que tenía") {
  const std::wstring archivo = archivo_de_prueba(L"ocho");
  borrar_base_de_prueba(archivo);
  {
    auto base = Base::abrir(archivo, "General");
    REQUIRE(base);
    REQUIRE(base->guardar_mensaje(kCanalGeneral, 1, "Ana", 1000, "de la ocho"));
    REQUIRE(base->crear_canal("Charla"));
    auto duena = usuario_de(1, "Ana");
    duena.dueno = true;
    REQUIRE(base->guardar_usuario(duena));
    REQUIRE(base->guardar_texto("nombre", "Casa de Ana"));
    REQUIRE(base->cambiar_retencion(Retencion::dias_30));
  }
  correr_sql(archivo,
             "DROP TABLE IF EXISTS invitaciones; DROP TABLE IF EXISTS usos_de_invitaciones;"
             " DROP TABLE IF EXISTS reenvios_upnp; DROP TABLE IF EXISTS relays; PRAGMA user_version=8;");
  CHECK(numero(archivo, kTablasDeRed) == 0);
  CHECK(numero(archivo, "PRAGMA user_version") == 8);
  {
    auto base = Base::abrir(archivo, "General");
    REQUIRE(base);
    const auto historial = base->historial({kCanalGeneral, 0}, 65536);
    REQUIRE(historial.mensajes.size() == 1);
    CHECK(historial.mensajes[0].texto == "de la ocho");
    CHECK(historial.mensajes[0].autor == "Ana");
    const auto canales = base->canales();
    REQUIRE(canales.size() == 2);
    CHECK(canales[1].nombre == "Charla");
    const auto usuarios = base->usuarios(ahora_ms());
    REQUIRE(usuarios);
    REQUIRE(usuarios->size() == 1);
    CHECK(usuarios->at(0).nombre == "Ana");
    CHECK(usuarios->at(0).clave == clave_de(1));
    CHECK(usuarios->at(0).dueno);
    CHECK(base->texto_guardado("nombre") == "Casa de Ana");
    CHECK(base->retencion() == Retencion::dias_30);
  }
  CHECK(numero(archivo, "PRAGMA user_version") == 11);
  CHECK(numero(archivo, kTablasDeRed) == 5);
  {
    auto base = Base::abrir(archivo, "General");
    REQUIRE(base);
    CHECK(base->historial({kCanalGeneral, 0}, 65536).mensajes.size() == 1);
  }
  CHECK(numero(archivo, "PRAGMA user_version") == 11);
  borrar_base_de_prueba(archivo);
}

TEST_CASE("Una base nueva nace en la 11 con las tablas de red y una de la 12 no se abre") {
  const std::wstring archivo = archivo_de_prueba(L"nueva");
  borrar_base_de_prueba(archivo);
  {
    auto base = Base::abrir(archivo, "General");
    REQUIRE(base);
  }
  CHECK(numero(archivo, "PRAGMA user_version") == 11);
  CHECK(numero(archivo, kTablasDeRed) == 5);
  CHECK(numero(archivo, "SELECT COUNT(*) FROM pragma_table_info('invitaciones')") == 14);
  CHECK(numero(archivo, "SELECT COUNT(*) FROM pragma_table_info('usos_de_invitaciones')") == 3);
  CHECK(numero(archivo, "SELECT COUNT(*) FROM pragma_table_info('reenvios_upnp')") == 5);
  CHECK(numero(archivo, "SELECT COUNT(*) FROM pragma_table_info('relays')") == 2);
  CHECK(numero(archivo, "SELECT COUNT(*) FROM pragma_table_info('directorios')") == 2);
  CHECK(numero(archivo, "SELECT COUNT(*) FROM pragma_index_list('invitaciones') WHERE \"unique\" = 1") == 2);
  CHECK(numero(archivo, "SELECT COUNT(*) FROM pragma_index_list('reenvios_upnp') WHERE origin = 'pk'") == 1);
  correr_sql(archivo, "PRAGMA user_version=12;");
  CHECK_FALSE(Base::abrir(archivo, "General"));
  CHECK(numero(archivo, "PRAGMA user_version") == 12);
  borrar_base_de_prueba(archivo);
}

TEST_CASE("Al borrar una identidad se van sus usos de invitaciones, pero no las invitaciones") {
  const std::wstring archivo = archivo_de_prueba(L"huerfanos");
  borrar_base_de_prueba(archivo);
  {
    auto base = Base::abrir(archivo, "General");
    REQUIRE(base);
    REQUIRE(base->guardar_usuario(usuario_de(1, "Ana")));
    REQUIRE(base->guardar_usuario(usuario_de(2, "Beto")));
  }
  correr_sql(archivo,
             "INSERT INTO invitaciones(id, secreto, creador, creada, vence, usos_maximos, usos, sin_contrasena, temporal,"
             " un_solo_uso) VALUES (7, zeroblob(32), zeroblob(65), 1, 0, 0, 2, 0, 0, 0);"
             "INSERT INTO usos_de_invitaciones(invitacion, usuario, cuando) SELECT 7, clave, 10 FROM usuarios;");
  CHECK(numero(archivo, "SELECT COUNT(*) FROM usos_de_invitaciones") == 2);
  {
    auto base = Base::abrir(archivo, "General");
    REQUIRE(base);
    CHECK(base->borrar_usuarios({clave_de(1)}));
  }
  CHECK(numero(archivo, "SELECT COUNT(*) FROM usos_de_invitaciones") == 1);
  CHECK(numero(archivo, "SELECT COUNT(*) FROM usos_de_invitaciones WHERE usuario = (SELECT clave FROM usuarios)") == 1);
  CHECK(numero(archivo, "SELECT COUNT(*) FROM invitaciones") == 1);
  borrar_base_de_prueba(archivo);
}


namespace {
std::unique_ptr<Base> en_memoria() {
  auto base = Base::abrir(L"", "General");
  REQUIRE(base);
  return base;
}

std::vector<std::uint8_t> bytes_de(const ConfigDeRed& config) {
  return caminos_de_prueba::escrito(ventrik::protocolo::escribir_config_de_red, config);
}

std::vector<std::uint8_t> bytes_de(const std::optional<ConfigDeRed>& config) {
  REQUIRE(config);
  return bytes_de(*config);
}

ConfigDeRed config_completa() {
  ConfigDeRed config;
  config.puerto = 7800;
  config.placa = "Ethernet ñ";
  config.upnp = true;
  config.usar_relay = true;
  config.ocultar_ip = true;
  config.aparecer_en_red_local = false;
  config.abrir_en_redes_publicas = true;
  config.solo_con_invitacion = true;
  auto otro = caminos_de_prueba::relay_de_prueba();
  otro.nombre = "Otro relay";
  otro.camino = caminos_de_prueba::camino_ip("198.51.100.7:7703");
  otro.huella = caminos_de_prueba::huella_de(50);
  config.relays = {caminos_de_prueba::relay_de_prueba(), otro};
  return config;
}
}

TEST_CASE("La configuración de red sale de fábrica, va y vuelve entera, y una inválida no se guarda") {
  auto base = en_memoria();
  CHECK(bytes_de(base->leer_config_de_red()) == bytes_de(ConfigDeRed{}));
  const ConfigDeRed completa = config_completa();
  REQUIRE(base->guardar_config_de_red(completa));
  CHECK(bytes_de(base->leer_config_de_red()) == bytes_de(completa));
  ConfigDeRed menos = completa;
  menos.relays.pop_back();
  menos.puerto = 7801;
  menos.placa.clear();
  menos.aparecer_en_red_local = true;
  REQUIRE(base->guardar_config_de_red(menos));
  CHECK(bytes_de(base->leer_config_de_red()) == bytes_de(menos));
  ConfigDeRed mala = completa;
  mala.puerto = 80;
  CHECK_FALSE(base->guardar_config_de_red(mala));
  mala = completa;
  mala.relays.resize(ventrik::protocolo::kMaximoRelays + 1, caminos_de_prueba::relay_de_prueba());
  CHECK_FALSE(base->guardar_config_de_red(mala));
  CHECK(bytes_de(base->leer_config_de_red()) == bytes_de(menos));
  ConfigDeRed sin_relays;
  REQUIRE(base->guardar_config_de_red(sin_relays));
  CHECK(bytes_de(base->leer_config_de_red()) == bytes_de(sin_relays));
}

TEST_CASE("Un valor fuera de rango en la configuración de red de la base no se lee, y un puerto válido guardado a mano se lee") {
  const std::wstring archivo = archivo_de_prueba(L"red_rara");
  borrar_base_de_prueba(archivo);
  const ConfigDeRed completa = config_completa();
  const auto guardar = [&] {
    auto base = Base::abrir(archivo, "General");
    REQUIRE(base);
    REQUIRE(base->guardar_config_de_red(completa));
  };
  const auto leer = [&] {
    auto base = Base::abrir(archivo, "General");
    REQUIRE(base);
    return std::optional<ConfigDeRed>(base->leer_config_de_red());
  };
  guardar();
  CHECK(numero(archivo, "SELECT COUNT(*) FROM relays") == 2);
  CHECK(numero(archivo, "SELECT COUNT(*) FROM config WHERE clave IN ('red_puerto', 'red_upnp', 'red_usar_relay',"
                        " 'red_ocultar_ip', 'red_aparecer', 'red_publicas', 'solo_con_invitacion')") == 7);
  CHECK(bytes_de(leer()) == bytes_de(completa));
  for (const char* sql : {"UPDATE config SET valor = 80 WHERE clave = 'red_puerto';",
                          "UPDATE config SET valor = 70000 WHERE clave = 'red_puerto';",
                          "UPDATE config SET valor = 7 WHERE clave = 'red_upnp';",
                          "UPDATE config SET valor = 7 WHERE clave = 'red_ocultar_ip';",
                          "UPDATE config SET valor = -1 WHERE clave = 'red_aparecer';",
                          "UPDATE config SET valor = 2 WHERE clave = 'solo_con_invitacion';"}) {
    CAPTURE(sql);
    guardar();
    correr_sql(archivo, sql);
    CHECK_FALSE(leer());
  }
  guardar();
  correr_sql(archivo, "UPDATE config SET valor = 7801 WHERE clave = 'red_puerto';");
  const std::optional<ConfigDeRed> leida = leer();
  REQUIRE(leida);
  CHECK(leida->puerto == 7801);
  borrar_base_de_prueba(archivo);
}

TEST_CASE("Con más relays guardados que el tope, la configuración de red no se lee") {
  const std::wstring archivo = archivo_de_prueba(L"red_de_mas");
  borrar_base_de_prueba(archivo);
  ConfigDeRed llena = config_completa();
  llena.relays.clear();
  for (std::uint8_t i = 0; i < ventrik::protocolo::kMaximoRelays; ++i) {
    auto relay = caminos_de_prueba::relay_de_prueba();
    relay.nombre = "Relay " + std::to_string(i);
    relay.huella = caminos_de_prueba::huella_de(static_cast<std::uint8_t>(10 * i));
    llena.relays.push_back(relay);
  }
  const auto leer = [&] {
    auto base = Base::abrir(archivo, "General");
    REQUIRE(base);
    return std::optional<ConfigDeRed>(base->leer_config_de_red());
  };
  {
    auto base = Base::abrir(archivo, "General");
    REQUIRE(base);
    REQUIRE(base->guardar_config_de_red(llena));
  }
  CHECK(bytes_de(leer()) == bytes_de(llena));
  correr_sql(archivo, "INSERT INTO relays(orden, relay) SELECT 100, relay FROM relays WHERE orden = 0;");
  CHECK(numero(archivo, "SELECT COUNT(*) FROM relays") == 9);
  CHECK_FALSE(leer());
  borrar_base_de_prueba(archivo);
}

TEST_CASE("Una configuración de red que no se puede leer entera no se lee: no vuelve la de fábrica") {
  const std::wstring archivo = archivo_de_prueba(L"red_rota");
  borrar_base_de_prueba(archivo);
  ConfigDeRed oculta;
  oculta.usar_relay = true;
  oculta.ocultar_ip = true;
  oculta.aparecer_en_red_local = false;
  oculta.solo_con_invitacion = true;
  oculta.relays = {caminos_de_prueba::relay_de_prueba()};
  const auto guardar = [&] {
    auto base = Base::abrir(archivo, "General");
    REQUIRE(base);
    REQUIRE(base->guardar_config_de_red(oculta));
  };
  const auto leer = [&] {
    auto base = Base::abrir(archivo, "General");
    REQUIRE(base);
    return std::optional<ConfigDeRed>(base->leer_config_de_red());
  };
  guardar();
  CHECK(bytes_de(leer()) == bytes_de(oculta));
  correr_sql(archivo, "UPDATE relays SET relay = X'0102030405';");
  CHECK_FALSE(leer());
  guardar();
  correr_sql(archivo, "INSERT INTO relays(orden, relay) VALUES (5, X'0102030405');");
  CHECK_FALSE(leer());
  guardar();
  CHECK(bytes_de(leer()) == bytes_de(oculta));
  correr_sql(archivo, "DROP TABLE relays; CREATE TABLE relays(orden INTEGER PRIMARY KEY, otra BLOB);");
  CHECK_FALSE(leer());
  borrar_base_de_prueba(archivo);
}

TEST_CASE("La configuración de red de la base no se lee ni se guarda desde otro hilo") {
  auto base = en_memoria();
  REQUIRE(base->guardar_config_de_red(config_completa()));
  bool guardo = true;
  std::optional<ConfigDeRed> leida = ConfigDeRed{};
  std::thread otro([&] {
    guardo = base->guardar_config_de_red(ConfigDeRed{});
    leida = base->leer_config_de_red();
  });
  otro.join();
  CHECK_FALSE(guardo);
  CHECK_FALSE(leida);
  CHECK(bytes_de(base->leer_config_de_red()) == bytes_de(config_completa()));
}

TEST_CASE("Los reenvíos de UPnP se anotan, se reemplazan por puerto y protocolo, se quitan y tienen tope") {
  auto base = en_memoria();
  const std::uint64_t vence = ahora_ms() + 3600000;
  CHECK(base->reenvios_upnp().empty());
  ReenvioUpnp tcp{7700, false, "192.168.1.20", 7700, vence};
  const ReenvioUpnp udp{7700, true, "192.168.1.20", 7701, vence};
  CHECK(base->anotar_reenvio_upnp(tcp));
  CHECK(base->anotar_reenvio_upnp(udp));
  auto lista = base->reenvios_upnp();
  REQUIRE(lista.size() == 2);
  CHECK_FALSE(lista[0].udp);
  CHECK(lista[1].udp);
  CHECK(lista[1].puerto_interno == 7701);
  CHECK(lista[1].vence_ms == vence);
  CHECK(lista[1].ip_interna == "192.168.1.20");
  tcp.ip_interna = "192.168.1.21";
  CHECK(base->anotar_reenvio_upnp(tcp));
  lista = base->reenvios_upnp();
  REQUIRE(lista.size() == 2);
  CHECK(lista[0].ip_interna == "192.168.1.21");
  CHECK_FALSE(base->anotar_reenvio_upnp({0, false, "192.168.1.20", 7700, vence}));
  CHECK_FALSE(base->anotar_reenvio_upnp({7702, false, "192.168.1.20", 0, vence}));
  CHECK_FALSE(base->anotar_reenvio_upnp({7702, false, "", 7700, vence}));
  CHECK_FALSE(base->anotar_reenvio_upnp({7702, false, std::string(65, '1'), 7700, vence}));
  CHECK_FALSE(base->anotar_reenvio_upnp({7702, false, "192.168.1.20", 7700, kMaximoMs + 1}));
  CHECK(base->quitar_reenvio_upnp(7700, false));
  CHECK(base->quitar_reenvio_upnp(7700, false));
  lista = base->reenvios_upnp();
  REQUIRE(lista.size() == 1);
  CHECK(lista[0].udp);
  for (std::uint16_t puerto = 8000; puerto < 8063; ++puerto) {
    REQUIRE(base->anotar_reenvio_upnp({puerto, false, "192.168.1.20", puerto, vence}));
  }
  CHECK(base->reenvios_upnp().size() == 64);
  CHECK_FALSE(base->anotar_reenvio_upnp({9000, false, "192.168.1.20", 9000, vence}));
  CHECK(base->anotar_reenvio_upnp({8000, false, "192.168.1.30", 8000, vence}));
  CHECK(base->reenvios_upnp().size() == 64);
}

TEST_CASE("Un reenvío de UPnP roto en la base se saltea, y desde otro hilo no anda nada") {
  const std::wstring archivo = archivo_de_prueba(L"upnp");
  borrar_base_de_prueba(archivo);
  {
    auto base = Base::abrir(archivo, "General");
    REQUIRE(base);
    REQUIRE(base->anotar_reenvio_upnp({7700, false, "192.168.1.20", 7700, 5}));
  }
  correr_sql(archivo,
             "INSERT INTO reenvios_upnp VALUES (0, 0, '192.168.1.20', 7700, 5), (7701, 2, '192.168.1.20', 7700, 5),"
             " (7702, 0, '', 7700, 5), (7703, 0, '192.168.1.20', 70000, 5), (7704, 0, '192.168.1.20', 7704, -1);");
  auto base = Base::abrir(archivo, "General");
  REQUIRE(base);
  const auto lista = base->reenvios_upnp();
  REQUIRE(lista.size() == 1);
  CHECK(lista[0].puerto_externo == 7700);
  CHECK(lista[0].vence_ms == 5);
  std::vector<bool> anduvo;
  std::thread otro([&] {
    anduvo.push_back(!base->reenvios_upnp().empty());
    anduvo.push_back(base->anotar_reenvio_upnp({7705, false, "192.168.1.20", 7705, 5}));
    anduvo.push_back(base->quitar_reenvio_upnp(7700, false));
  });
  otro.join();
  CHECK(anduvo == std::vector<bool>(3, false));
  CHECK(base->reenvios_upnp().size() == 1);
  base.reset();
  borrar_base_de_prueba(archivo);
}

namespace {
constexpr std::uint64_t kA = 1800000000000ull;

Hmac hmac_texto(int numero) {
  const std::string texto = std::string(32 - std::to_string(numero).size(), '0') + std::to_string(numero);
  Hmac hmac{};
  std::copy(texto.begin(), texto.end(), hmac.begin());
  return hmac;
}

std::string fila(int id, const char* codigo, const char* creador, std::uint64_t creada, std::uint64_t vence,
                 std::int64_t usos_maximos, std::int64_t usos, int sin_contrasena, std::uint64_t anulada) {
  return "INSERT INTO invitaciones VALUES (" + std::to_string(id) + ", CAST(printf('%032d', " + std::to_string(id) +
         ") AS BLOB), " + codigo + ", " + creador + ", " + std::to_string(creada) + ", " + std::to_string(vence) +
         ", " + std::to_string(usos_maximos) + ", " + std::to_string(usos) + ", " + std::to_string(sin_contrasena) +
         ", 0, 0, " + std::to_string(anulada) + ", NULL, NULL);";
}

std::string uso(int invitacion, const char* nombre, std::uint64_t cuando) {
  return "INSERT INTO usos_de_invitaciones SELECT " + std::to_string(invitacion) +
         ", clave, " + std::to_string(cuando) + " FROM usuarios WHERE nombre = '" + nombre + "';";
}

std::vector<std::uint32_t> ids_de(const std::vector<InvitacionGuardada>& lista) {
  std::vector<std::uint32_t> ids;
  for (const auto& invitacion : lista) {
    ids.push_back(invitacion.id);
  }
  return ids;
}
}

TEST_CASE("Las invitaciones guardadas se leen: la lista de 24 horas, buscar solo las activas y las filas rotas no salen") {
  const std::wstring archivo = archivo_de_prueba(L"lectura");
  borrar_base_de_prueba(archivo);
  {
    auto base = Base::abrir(archivo, "General");
    REQUIRE(base);
    REQUIRE(base->guardar_usuario(usuario_de(1, "Ana")));
    REQUIRE(base->guardar_usuario(usuario_de(2, "Beto")));
  }
  const char* ana = "(SELECT clave FROM usuarios WHERE nombre = 'Ana')";
  const std::uint64_t dia = kMsPorDia;
  const std::string sql =
      fila(1, "CAST(printf('%032d', 101) AS BLOB)", ana, kA - 10, 0, 0, 0, 1, 0) +
      fila(2, "NULL", ana, kA - 9, kA - 1, 0, 0, 0, 0) + fila(3, "CAST(printf('%032d', 103) AS BLOB)", ana, kA - 8, 0, 2, 2, 0, 0) +
      uso(3, "Beto", kA - 100) + fila(4, "NULL", ana, kA - 7, 0, 0, 0, 0, kA - 50) +
      fila(5, "NULL", ana, kA - 6, 0, 0, 0, 0, kA - 2 * dia) + fila(6, "NULL", ana, kA - 5, 0, 1, 1, 0, 0) +
      uso(6, "Ana", kA - 2 * dia) + fila(7, "NULL", "zeroblob(10)", kA - 4, 0, 0, 0, 0, 0) +
      fila(8, "NULL", ana, kA - 3, 0, 70000, 0, 0, 0) + fila(9, "NULL", ana, kA - 2, 0, 0, 70000, 0, 0) +
      fila(10, "NULL", ana, kA - 1, 0, 5, 1, 0, 0) + uso(10, "Ana", kA - 30) + uso(10, "Beto", kA - 20);
  correr_sql(archivo, sql.c_str());
  auto base = Base::abrir(archivo, "General");
  REQUIRE(base);
  const auto lista = base->invitaciones(kA);
  CHECK(ids_de(lista) == std::vector<std::uint32_t>{10, 9, 4, 3, 1});
  REQUIRE(lista.size() == 5);
  CHECK(lista[0].usada_por == clave_de(2));
  CHECK(lista[0].usos == 1);
  CHECK(lista[0].usos_maximos == 5);
  CHECK(lista[1].usos == 65535);
  CHECK_FALSE(lista[1].usada_por);
  CHECK(lista[2].anulada);
  CHECK(lista[3].usos == 2);
  CHECK(lista[3].usada_por == clave_de(2));
  CHECK_FALSE(lista[3].anulada);
  CHECK(lista[4].sin_contrasena);
  CHECK(lista[4].creador == clave_de(1));
  CHECK(lista[4].creada_ms == kA - 10);
  CHECK(lista[4].vence_ms == 0);
  CHECK(ids_de(base->invitaciones(kA + 2 * dia)) == std::vector<std::uint32_t>{10, 9, 1});
  CHECK(base->invitaciones_activas(kA) == 5);
  CHECK(base->invitaciones_activas(kA + 2 * dia) == 5);
  const auto primera = base->buscar_invitacion(hmac_texto(1), false, kA);
  REQUIRE(primera);
  CHECK(primera->id == 1);
  CHECK(primera->sin_contrasena);
  CHECK_FALSE(primera->usada_por);
  CHECK(base->buscar_invitacion(hmac_texto(101), true, kA)->id == 1);
  CHECK_FALSE(base->buscar_invitacion(hmac_texto(1), true, kA));
  CHECK_FALSE(base->buscar_invitacion(hmac_texto(101), false, kA));
  for (const int ninguna : {2, 3, 4, 5, 6, 7, 8, 50}) {
    CAPTURE(ninguna);
    CHECK_FALSE(base->buscar_invitacion(hmac_texto(ninguna), false, kA));
  }
  CHECK(base->buscar_invitacion(hmac_texto(2), false, kA - 2)->id == 2);
  CHECK(base->buscar_invitacion(hmac_texto(9), false, kA)->usos == 65535);
  const auto decima = base->buscar_invitacion(hmac_texto(10), false, kA);
  REQUIRE(decima);
  CHECK(decima->usada_por == clave_de(2));
  std::vector<bool> anduvo;
  std::thread otro([&] {
    anduvo.push_back(!base->invitaciones(kA).empty());
    anduvo.push_back(base->invitaciones_activas(kA).has_value());
    anduvo.push_back(base->buscar_invitacion(hmac_texto(1), false, kA).has_value());
  });
  otro.join();
  CHECK(anduvo == std::vector<bool>(3, false));
  base.reset();
  borrar_base_de_prueba(archivo);
}

namespace {
using ventrik::protocolo::kMaximoInvitaciones;

Hmac hmac_de(std::uint8_t semilla) {
  Hmac hmac{};
  hmac.fill(semilla);
  return hmac;
}

InvitacionNueva invitacion_de(std::uint8_t semilla, std::uint64_t creada, std::uint64_t vence = 0,
                              std::uint16_t usos_maximos = 0) {
  InvitacionNueva nueva;
  nueva.secreto = hmac_de(semilla);
  nueva.codigo = hmac_de(static_cast<std::uint8_t>(semilla + 128));
  nueva.creador = clave_de(9);
  nueva.creada_ms = creada;
  nueva.vence_ms = vence;
  nueva.usos_maximos = usos_maximos;
  return nueva;
}
}

TEST_CASE("Crear invitaciones: tope de activas, vencida o repetida no entra, y la de un solo uso guarda un uso") {
  auto base = en_memoria();
  const std::uint64_t ahora = ahora_ms();
  const auto primera = base->crear_invitacion(invitacion_de(1, ahora, ahora + kMsPorDia, 5), ahora);
  REQUIRE(primera);
  CHECK(*primera >= 1);
  CHECK(base->invitaciones_activas(ahora) == 1);
  CHECK_FALSE(base->crear_invitacion(invitacion_de(1, ahora), ahora));
  auto mismo_codigo = invitacion_de(2, ahora);
  mismo_codigo.codigo = hmac_de(129);
  CHECK_FALSE(base->crear_invitacion(mismo_codigo, ahora));
  CHECK_FALSE(base->crear_invitacion(invitacion_de(3, ahora, ahora), ahora));
  CHECK_FALSE(base->crear_invitacion(invitacion_de(3, ahora, ahora - 1), ahora));
  CHECK_FALSE(base->crear_invitacion(invitacion_de(3, kMaximoMs + 1), ahora));
  auto sin_codigo = invitacion_de(4, ahora);
  sin_codigo.codigo.reset();
  auto otra_sin_codigo = invitacion_de(5, ahora);
  otra_sin_codigo.codigo.reset();
  CHECK(base->crear_invitacion(sin_codigo, ahora));
  CHECK(base->crear_invitacion(otra_sin_codigo, ahora));
  CHECK_FALSE(base->buscar_invitacion(hmac_de(132), true, ahora));
  auto unica = invitacion_de(6, ahora, 0, 50);
  unica.un_solo_uso = true;
  unica.sin_contrasena = true;
  const auto id_unica = base->crear_invitacion(unica, ahora);
  REQUIRE(id_unica);
  const auto buscada = base->buscar_invitacion(hmac_de(6), false, ahora);
  REQUIRE(buscada);
  CHECK(buscada->id == *id_unica);
  CHECK(buscada->usos_maximos == 1);
  CHECK(buscada->usos == 0);
  CHECK(buscada->un_solo_uso);
  CHECK(buscada->sin_contrasena);
  CHECK_FALSE(buscada->temporal);
  CHECK_FALSE(buscada->anulada);
  CHECK(buscada->creador == clave_de(9));
  CHECK(buscada->creada_ms == ahora);
  CHECK(buscada->vence_ms == 0);
  CHECK_FALSE(buscada->usada_por);
  CHECK(base->buscar_invitacion(hmac_de(134), true, ahora)->id == *id_unica);
  CHECK(base->invitaciones_activas(ahora) == 4);
  for (std::uint8_t i = 10; base->invitaciones_activas(ahora) < kMaximoInvitaciones; ++i) {
    REQUIRE(base->crear_invitacion(invitacion_de(i, ahora), ahora));
  }
  CHECK_FALSE(base->crear_invitacion(invitacion_de(120, ahora), ahora));
  CHECK_FALSE(base->anular_invitacion(9999, ahora));
  CHECK(base->anular_invitacion(*primera, ahora));
  CHECK_FALSE(base->anular_invitacion(*primera, ahora));
  CHECK(base->crear_invitacion(invitacion_de(120, ahora), ahora));
  CHECK_FALSE(base->crear_invitacion(invitacion_de(121, ahora), ahora));
  CHECK(base->invitaciones_activas(ahora) == kMaximoInvitaciones);
  CHECK(base->invitaciones_activas(ahora + 2 * kMsPorDia) == kMaximoInvitaciones);
}

TEST_CASE("Usar una invitación: no existe, anulada, vencida, gastada, por código, y la de un solo uso queda anulada") {
  auto base = en_memoria();
  const std::uint64_t ahora = ahora_ms();
  const auto id = base->crear_invitacion(invitacion_de(1, ahora, ahora + 60000, 2), ahora);
  REQUIRE(id);
  const auto nada = base->usar_invitacion(hmac_de(50), false, clave_de(1), ahora);
  CHECK(nada.uso == UsoDeInvitacion::no_existe);
  CHECK(nada.id == 0);
  CHECK(base->usar_invitacion(hmac_de(1), true, clave_de(1), ahora).uso == UsoDeInvitacion::no_existe);
  CHECK(base->buscar_invitacion(hmac_de(1), false, ahora));
  CHECK(base->buscar_invitacion(hmac_de(1), false, ahora)->usos == 0);
  auto uso = base->usar_invitacion(hmac_de(1), false, clave_de(1), ahora);
  CHECK(uso.uso == UsoDeInvitacion::usada);
  CHECK(uso.id == *id);
  CHECK_FALSE(uso.sin_contrasena);
  CHECK_FALSE(uso.temporal);
  CHECK(base->buscar_invitacion(hmac_de(1), false, ahora)->usada_por == clave_de(1));
  uso = base->usar_invitacion(hmac_de(129), true, clave_de(2), ahora + 1);
  CHECK(uso.uso == UsoDeInvitacion::usada);
  CHECK(uso.id == *id);
  uso = base->usar_invitacion(hmac_de(1), false, clave_de(3), ahora + 2);
  CHECK(uso.uso == UsoDeInvitacion::gastada);
  CHECK(uso.id == *id);
  CHECK_FALSE(base->buscar_invitacion(hmac_de(1), false, ahora + 2));
  CHECK(base->invitaciones_activas(ahora + 2) == 0);
  auto lista = base->invitaciones(ahora + 2);
  REQUIRE(lista.size() == 1);
  CHECK(lista[0].id == *id);
  CHECK(lista[0].usos == 2);
  CHECK(lista[0].usos_maximos == 2);
  CHECK(lista[0].usada_por == clave_de(2));
  CHECK_FALSE(lista[0].anulada);

  REQUIRE(base->crear_invitacion(invitacion_de(2, ahora, ahora + 1000), ahora));
  CHECK(base->usar_invitacion(hmac_de(2), false, clave_de(1), ahora + 1000).uso == UsoDeInvitacion::vencida);
  CHECK(base->usar_invitacion(hmac_de(2), false, clave_de(1), ahora + 999).uso == UsoDeInvitacion::usada);
  CHECK_FALSE(base->buscar_invitacion(hmac_de(2), false, ahora + 1000));

  auto especial = invitacion_de(3, ahora);
  especial.sin_contrasena = true;
  especial.temporal = true;
  REQUIRE(base->crear_invitacion(especial, ahora));
  uso = base->usar_invitacion(hmac_de(3), false, clave_de(1), ahora);
  CHECK(uso.uso == UsoDeInvitacion::usada);
  CHECK(uso.sin_contrasena);
  CHECK(uso.temporal);

  const auto cuarta = base->crear_invitacion(invitacion_de(4, ahora), ahora);
  REQUIRE(cuarta);
  CHECK(base->anular_invitacion(*cuarta, ahora));
  uso = base->usar_invitacion(hmac_de(4), false, clave_de(1), ahora);
  CHECK(uso.uso == UsoDeInvitacion::gastada);
  CHECK(uso.id == 0);
  CHECK_FALSE(base->buscar_invitacion(hmac_de(4), false, ahora));

  auto unica = invitacion_de(5, ahora);
  unica.un_solo_uso = true;
  const auto id_unica = base->crear_invitacion(unica, ahora);
  REQUIRE(id_unica);
  CHECK(base->usar_invitacion(hmac_de(133), true, clave_de(7), ahora).uso == UsoDeInvitacion::usada);
  CHECK(base->usar_invitacion(hmac_de(5), false, clave_de(8), ahora).uso == UsoDeInvitacion::gastada);
  CHECK_FALSE(base->anular_invitacion(*id_unica, ahora));
  lista = base->invitaciones(ahora);
  const auto unica_en_lista =
      std::find_if(lista.begin(), lista.end(), [&](const InvitacionGuardada& cual) { return cual.id == *id_unica; });
  REQUIRE(unica_en_lista != lista.end());
  CHECK(unica_en_lista->anulada);
  CHECK(unica_en_lista->usos == 1);
  CHECK(unica_en_lista->usada_por == clave_de(7));
}

TEST_CASE("De los usos de una invitación sin tope quedan anotados los últimos 100") {
  const std::wstring archivo = archivo_de_prueba(L"usos");
  borrar_base_de_prueba(archivo);
  const std::uint64_t ahora = ahora_ms();
  {
    auto base = Base::abrir(archivo, "General");
    REQUIRE(base);
    REQUIRE(base->crear_invitacion(invitacion_de(1, ahora), ahora));
    for (std::uint8_t i = 1; i <= 105; ++i) {
      REQUIRE(base->usar_invitacion(hmac_de(1), false, clave_de(i), ahora + i).uso == UsoDeInvitacion::usada);
    }
    const auto lista = base->invitaciones(ahora + 200);
    REQUIRE(lista.size() == 1);
    CHECK(lista[0].usos == 105);
    CHECK(lista[0].usos_maximos == 0);
    CHECK(lista[0].usada_por == clave_de(105));
  }
  CHECK(numero(archivo, "SELECT COUNT(*) FROM usos_de_invitaciones") == 100);
  CHECK(numero(archivo, "SELECT MIN(cuando) FROM usos_de_invitaciones") == static_cast<std::int64_t>(ahora + 6));
  borrar_base_de_prueba(archivo);
}

TEST_CASE("Dos hilos que usan a la vez la misma invitación no pasan de su máximo") {
  const std::wstring archivo = archivo_de_prueba(L"carrera");
  borrar_base_de_prueba(archivo);
  const std::uint64_t ahora = ahora_ms();
  {
    auto base = Base::abrir(archivo, "General");
    REQUIRE(base);
    REQUIRE(base->crear_invitacion(invitacion_de(1, ahora, 0, 5), ahora));
  }
  std::mutex abriendo;
  std::atomic<int> abiertas{0};
  std::atomic<int> usadas{0};
  std::atomic<int> otras{0};
  const auto trabajar = [&](std::uint8_t quien) {
    std::unique_ptr<Base> propia;
    {
      const std::lock_guard<std::mutex> candado(abriendo);
      propia = Base::abrir(archivo, "General");
    }
    ++abiertas;
    while (abiertas.load() < 2) {
      std::this_thread::yield();
    }
    if (!propia) {
      return;
    }
    for (int i = 0; i < 20; ++i) {
      const auto uso = propia->usar_invitacion(hmac_de(1), false, clave_de(quien), ahora_ms()).uso;
      ++(uso == UsoDeInvitacion::usada ? usadas : otras);
    }
  };
  std::thread uno(trabajar, std::uint8_t{1});
  std::thread dos(trabajar, std::uint8_t{2});
  uno.join();
  dos.join();
  CHECK(usadas.load() >= 1);
  CHECK(usadas.load() <= 5);
  CHECK(usadas.load() + otras.load() == 40);
  CHECK(numero(archivo, "SELECT usos FROM invitaciones") == usadas.load());
  CHECK(numero(archivo, "SELECT COUNT(*) FROM usos_de_invitaciones") == usadas.load());
  {
    auto base = Base::abrir(archivo, "General");
    REQUIRE(base);
    for (int i = usadas.load(); i < 5; ++i) {
      CHECK(base->usar_invitacion(hmac_de(1), false, clave_de(3), ahora_ms()).uso == UsoDeInvitacion::usada);
    }
    CHECK(base->usar_invitacion(hmac_de(1), false, clave_de(3), ahora_ms()).uso == UsoDeInvitacion::gastada);
  }
  CHECK(numero(archivo, "SELECT usos FROM invitaciones") == 5);
  CHECK(numero(archivo, "SELECT COUNT(*) FROM usos_de_invitaciones") == 5);
  borrar_base_de_prueba(archivo);
}

TEST_CASE("La lista muestra las activas y las anuladas o gastadas de las últimas 24 horas, y borrar saca las viejas") {
  const std::wstring archivo = archivo_de_prueba(L"lista");
  borrar_base_de_prueba(archivo);
  const std::uint64_t ahora = ahora_ms();
  {
    auto base = Base::abrir(archivo, "General");
    REQUIRE(base);
    const auto vieja = base->crear_invitacion(invitacion_de(1, ahora - 10), ahora);
    const auto anulada = base->crear_invitacion(invitacion_de(2, ahora - 5), ahora);
    const auto gastada = base->crear_invitacion(invitacion_de(3, ahora - 4, 0, 1), ahora);
    const auto vencida = base->crear_invitacion(invitacion_de(4, ahora - 3, ahora + 1000), ahora);
    const auto nueva = base->crear_invitacion(invitacion_de(5, ahora - 1), ahora);
    REQUIRE((vieja && anulada && gastada && vencida && nueva));
    REQUIRE(base->anular_invitacion(*anulada, ahora));
    REQUIRE(base->usar_invitacion(hmac_de(3), false, clave_de(1), ahora).uso == UsoDeInvitacion::usada);
    const auto ids = [&](std::uint64_t cuando) {
      std::vector<std::uint32_t> lista;
      for (const auto& invitacion : base->invitaciones(cuando)) {
        lista.push_back(invitacion.id);
      }
      return lista;
    };
    CHECK(ids(ahora) == std::vector<std::uint32_t>{*nueva, *vencida, *gastada, *anulada, *vieja});
    CHECK(ids(ahora + 2000) == std::vector<std::uint32_t>{*nueva, *gastada, *anulada, *vieja});
    const auto lista = base->invitaciones(ahora + 2000);
    REQUIRE(lista.size() == 4);
    CHECK(lista[1].usos == 1);
    CHECK(lista[1].usada_por == clave_de(1));
    CHECK_FALSE(lista[1].anulada);
    CHECK(lista[2].anulada);
    CHECK(lista[2].usos == 0);
    CHECK(base->invitaciones_activas(ahora + 2000) == 2);
    CHECK(base->borrar_invitaciones_vencidas(ahora + 2000) == 0);
    const std::uint64_t despues = ahora + kMsPorDia + 60000;
    CHECK(ids(despues) == std::vector<std::uint32_t>{*nueva, *vieja});
    CHECK(base->borrar_invitaciones_vencidas(despues) == 3);
    CHECK(base->borrar_invitaciones_vencidas(despues) == 0);
    CHECK(ids(despues) == std::vector<std::uint32_t>{*nueva, *vieja});
    CHECK(base->invitaciones_activas(despues) == 2);
  }
  CHECK(numero(archivo, "SELECT COUNT(*) FROM invitaciones") == 2);
  CHECK(numero(archivo, "SELECT COUNT(*) FROM usos_de_invitaciones") == 0);
  borrar_base_de_prueba(archivo);
}

TEST_CASE("Las invitaciones, la red y los reenvíos de la base no andan desde otro hilo") {
  auto base = en_memoria();
  const std::uint64_t ahora = ahora_ms();
  const auto id = base->crear_invitacion(invitacion_de(1, ahora), ahora);
  REQUIRE(id);
  REQUIRE(base->guardar_config_de_red(config_completa()));
  REQUIRE(base->anotar_reenvio_upnp({7700, false, "192.168.1.20", 7700, ahora}));
  std::vector<bool> anduvo;
  std::optional<ConfigDeRed> config_leida = ConfigDeRed{};
  std::thread otro([&] {
    anduvo.push_back(base->crear_invitacion(invitacion_de(2, ahora), ahora).has_value());
    anduvo.push_back(!base->invitaciones(ahora).empty());
    anduvo.push_back(base->invitaciones_activas(ahora).has_value());
    anduvo.push_back(base->anular_invitacion(*id, ahora));
    anduvo.push_back(base->buscar_invitacion(hmac_de(1), false, ahora).has_value());
    anduvo.push_back(base->usar_invitacion(hmac_de(1), false, clave_de(1), ahora).uso != UsoDeInvitacion::error);
    anduvo.push_back(base->borrar_invitaciones_vencidas(ahora + 3 * kMsPorDia) != 0);
    anduvo.push_back(base->guardar_config_de_red(ConfigDeRed{}));
    anduvo.push_back(!base->reenvios_upnp().empty());
    anduvo.push_back(base->anotar_reenvio_upnp({7701, false, "192.168.1.20", 7701, ahora}));
    anduvo.push_back(base->quitar_reenvio_upnp(7700, false));
    config_leida = base->leer_config_de_red();
  });
  otro.join();
  CHECK(anduvo == std::vector<bool>(11, false));
  CHECK_FALSE(config_leida);
  CHECK(base->invitaciones_activas(ahora) == 1);
  CHECK(bytes_de(base->leer_config_de_red()) == bytes_de(config_completa()));
  CHECK(base->reenvios_upnp().size() == 1);
}

TEST_CASE("Anular una invitación guarda la hora que recibe, no la del reloj") {
  auto base = en_memoria();
  const auto id = base->crear_invitacion(invitacion_de(1, kA), kA);
  REQUIRE(id);
  CHECK(base->anular_invitacion(*id, kA + 1000));
  CHECK_FALSE(base->anular_invitacion(*id, kA + 2000));
  const auto lista = base->invitaciones(kA + kMsPorDia);
  REQUIRE(lista.size() == 1);
  CHECK(lista[0].anulada);
  CHECK(base->borrar_invitaciones_vencidas(kA + kMsPorDia) == 0);
  CHECK(base->invitaciones(kA + kMsPorDia + 1000).empty());
  CHECK(base->borrar_invitaciones_vencidas(kA + kMsPorDia + 1000) == 1);
}

TEST_CASE("Una invitación con una fila que la lista descarta no se usa, y crear con un id fuera de rango no guarda nada") {
  const std::wstring archivo = archivo_de_prueba(L"filas_raras");
  borrar_base_de_prueba(archivo);
  {
    auto base = Base::abrir(archivo, "General");
    REQUIRE(base);
  }
  const std::string sql = fila(5, "NULL", "zeroblob(65)", kA - 4, 0, 0, 0, 0, 0) +
                          fila(8, "NULL", "zeroblob(65)", kA - 3, 0, 70000, 0, 0, 0) +
                          fila(9, "NULL", "zeroblob(65)", kA - 2, 0, 2, -1, 0, 0) +
                          "INSERT INTO invitaciones VALUES (4294967301, CAST(printf('%032d', 55) AS BLOB), NULL,"
                          " zeroblob(65), " + std::to_string(kA - 1) + ", 0, 0, 0, 0, 0, 0, 0, NULL, NULL);";
  correr_sql(archivo, sql.c_str());
  {
    auto base = Base::abrir(archivo, "General");
    REQUIRE(base);
    for (const int rara : {8, 9, 55}) {
      CAPTURE(rara);
      CHECK(base->usar_invitacion(hmac_texto(rara), false, clave_de(1), kA).uso == UsoDeInvitacion::no_existe);
    }
    CHECK(base->usar_invitacion(hmac_texto(5), false, clave_de(1), kA).uso == UsoDeInvitacion::usada);
    CHECK_FALSE(base->crear_invitacion(invitacion_de(1, kA), kA));
  }
  CHECK(numero(archivo, "SELECT COUNT(*) FROM invitaciones") == 4);
  CHECK(numero(archivo, "SELECT usos FROM invitaciones WHERE id = 5") == 1);
  CHECK(numero(archivo, "SELECT SUM(usos) FROM invitaciones") == 0);
  CHECK(numero(archivo, "SELECT COUNT(*) FROM usos_de_invitaciones") == 1);
  borrar_base_de_prueba(archivo);
}

namespace {
std::wstring base_con_invitaciones_rotas(const wchar_t* nombre) {
  const std::wstring archivo = archivo_de_prueba(nombre);
  borrar_base_de_prueba(archivo);
  {
    auto base = Base::abrir(archivo, "General");
    REQUIRE(base);
  }
  correr_sql(archivo,
             "DROP TABLE invitaciones; CREATE TABLE invitaciones(id INTEGER PRIMARY KEY, secreto BLOB NOT NULL UNIQUE,"
             " codigo BLOB UNIQUE, creador BLOB NOT NULL, creada INTEGER NOT NULL, vence INTEGER NOT NULL,"
             " usos_maximos INTEGER NOT NULL, sin_contrasena INTEGER NOT NULL, temporal INTEGER NOT NULL,"
             " un_solo_uso INTEGER NOT NULL);");
  return archivo;
}
}

TEST_CASE("Un error de la base al buscar la invitación que se usa da error, no 'no existe'") {
  const std::wstring archivo = base_con_invitaciones_rotas(L"uso_con_error");
  {
    auto base = Base::abrir(archivo, "General");
    REQUIRE(base);
    CHECK(base->usar_invitacion(hmac_de(1), false, clave_de(1), kA).uso == UsoDeInvitacion::error);
    CHECK(base->usar_invitacion(hmac_de(1), true, clave_de(1), kA).uso == UsoDeInvitacion::error);
  }
  CHECK(numero(archivo, "SELECT COUNT(*) FROM usos_de_invitaciones") == 0);
  borrar_base_de_prueba(archivo);
}

TEST_CASE("Si no se pueden contar las invitaciones activas, no se crea ninguna") {
  const std::wstring archivo = base_con_invitaciones_rotas(L"cuenta_con_error");
  {
    auto base = Base::abrir(archivo, "General");
    REQUIRE(base);
    const std::optional<std::size_t> activas = base->invitaciones_activas(kA);
    CHECK_FALSE(activas);
    CHECK_FALSE(base->crear_invitacion(invitacion_de(1, kA), kA));
  }
  CHECK(numero(archivo, "SELECT COUNT(*) FROM invitaciones") == 0);
  borrar_base_de_prueba(archivo);
}

namespace {
std::array<std::uint8_t, ventrik::protocolo::kBytesHuellaLenta> lenta_de(std::uint8_t semilla) {
  std::array<std::uint8_t, ventrik::protocolo::kBytesHuellaLenta> lenta{};
  lenta.fill(semilla);
  return lenta;
}

InvitacionNueva lenta_nueva(std::uint8_t semilla, std::uint64_t creada, std::uint8_t relay, std::uint64_t vence = 0,
                            std::uint16_t usos_maximos = 0) {
  auto nueva = invitacion_de(semilla, creada, vence, usos_maximos);
  nueva.huella_lenta = lenta_de(semilla);
  nueva.prueba_lenta.fill(relay);
  return nueva;
}
}

TEST_CASE("Base huellas lentas: crear_invitacion guarda las dos columnas, y sin huella lenta quedan en NULL") {
  const std::wstring archivo = archivo_de_prueba(L"lentas_guardadas");
  borrar_base_de_prueba(archivo);
  const std::uint64_t ahora = ahora_ms();
  {
    auto base = Base::abrir(archivo, "General");
    REQUIRE(base);
    CHECK(base->crear_invitacion(lenta_nueva(1, ahora, 7), ahora));
    CHECK(base->crear_invitacion(invitacion_de(2, ahora), ahora));
  }
  CHECK(numero(archivo, "SELECT COUNT(*) FROM invitaciones") == 2);
  CHECK(numero(archivo, "SELECT COUNT(*) FROM invitaciones WHERE hex(huella_lenta) = replace(hex(zeroblob(32)), '00', '01')"
                        " AND hex(prueba_lenta) = replace(hex(zeroblob(32)), '00', '07')") == 1);
  CHECK(numero(archivo, "SELECT COUNT(*) FROM invitaciones WHERE huella_lenta IS NULL AND prueba_lenta IS NULL") == 1);
  borrar_base_de_prueba(archivo);
}

namespace {
std::vector<std::uint8_t> semillas_de(const std::vector<HuellaLentaGuardada>& lista) {
  std::vector<std::uint8_t> semillas;
  for (const auto& guardada : lista) {
    semillas.push_back(guardada.huella_lenta[0]);
  }
  return semillas;
}
}

TEST_CASE("Filtro6670 huellas lentas: todas las activas con su prueba, de la más nueva a la más vieja, y desde otro hilo nada") {
  auto base = en_memoria();
  const std::uint64_t ahora = ahora_ms();
  REQUIRE(base->crear_invitacion(lenta_nueva(1, ahora - 10, 7, ahora + kMsPorDia), ahora));
  REQUIRE(base->crear_invitacion(lenta_nueva(2, ahora - 9, 7), ahora));
  REQUIRE(base->crear_invitacion(lenta_nueva(3, ahora - 8, 8), ahora));
  REQUIRE(base->crear_invitacion(invitacion_de(4, ahora - 7), ahora));
  REQUIRE(base->crear_invitacion(lenta_nueva(5, ahora - 6, 7, ahora + 10), ahora));
  const auto anulada = base->crear_invitacion(lenta_nueva(6, ahora - 5, 7), ahora);
  REQUIRE(anulada);
  REQUIRE(base->anular_invitacion(*anulada, ahora));
  REQUIRE(base->crear_invitacion(lenta_nueva(9, ahora - 4, 7, 0, 1), ahora));
  REQUIRE(base->usar_invitacion(hmac_de(9), false, clave_de(1), ahora).uso == UsoDeInvitacion::usada);
  const auto lista = base->huellas_lentas(ahora);
  CHECK(semillas_de(lista) == std::vector<std::uint8_t>{5, 3, 2, 1});
  REQUIRE(lista.size() == 4);
  CHECK(lista[0].huella_lenta == lenta_de(5));
  CHECK(lista[0].prueba == lenta_de(7));
  CHECK(lista[1].prueba == lenta_de(8));
  CHECK(lista[0].vence_ms == ahora + 10);
  CHECK(lista[1].vence_ms == 0);
  CHECK(lista[3].vence_ms == ahora + kMsPorDia);
  CHECK(semillas_de(base->huellas_lentas(ahora + 10)) == std::vector<std::uint8_t>{3, 2, 1});
  std::vector<HuellaLentaGuardada> desde_otro_hilo(1);
  std::thread otro([&] { desde_otro_hilo = base->huellas_lentas(ahora); });
  otro.join();
  CHECK(desde_otro_hilo.empty());
  CHECK(base->huellas_lentas(ahora).size() == 4);
}

TEST_CASE("Base huellas lentas: salen 100 como mucho, y una huella de otro largo no sale ni ocupa lugar") {
  const std::wstring archivo = archivo_de_prueba(L"lentas_tope");
  borrar_base_de_prueba(archivo);
  REQUIRE(Base::abrir(archivo, "General"));
  correr_sql(archivo,
             "WITH RECURSIVE n(x) AS (SELECT 1 UNION ALL SELECT x + 1 FROM n WHERE x < 105)"
             " INSERT INTO invitaciones(secreto, creador, creada, vence, usos_maximos, sin_contrasena, temporal,"
             " un_solo_uso, huella_lenta, prueba_lenta) SELECT randomblob(32), zeroblob(32), x, 1000000 + x, 0, 0, 0, 0,"
             " randomblob(32), zeroblob(32) FROM n;"
             "INSERT INTO invitaciones(secreto, creador, creada, vence, usos_maximos, sin_contrasena, temporal,"
             " un_solo_uso, huella_lenta, prueba_lenta) VALUES (randomblob(32), zeroblob(32), 200, 0, 0, 0, 0, 0,"
             " randomblob(31), zeroblob(32));"
             "INSERT INTO invitaciones(secreto, creador, creada, vence, usos_maximos, sin_contrasena, temporal,"
             " un_solo_uso, huella_lenta, prueba_lenta) VALUES (randomblob(32), zeroblob(32), 201, 0, 0, 0, 0, 0,"
             " randomblob(32), randomblob(31));");
  {
    auto base = Base::abrir(archivo, "General");
    REQUIRE(base);
    const auto lista = base->huellas_lentas(1000);
    REQUIRE(lista.size() == kMaximoInvitaciones);
    CHECK(lista.front().vence_ms == 1000105);
    CHECK(lista.back().vence_ms == 1000006);
  }
  borrar_base_de_prueba(archivo);
}

TEST_CASE("Filtro6667 la invitación nueva y la huella lenta guardada traen la prueba en cero") {
  const InvitacionNueva nueva;
  CHECK(nueva.prueba_lenta == std::array<std::uint8_t, ventrik::protocolo::kBytesPruebaLenta>{});
  const HuellaLentaGuardada lenta;
  CHECK(lenta.prueba == std::array<std::uint8_t, ventrik::protocolo::kBytesPruebaLenta>{});
  CHECK(lenta.prueba.size() == 32);
}
