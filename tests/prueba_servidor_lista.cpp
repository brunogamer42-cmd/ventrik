#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include <winsock2.h>
#include <windows.h>

#include "antivirus_falso.h"
#include "caminos_de_prueba.h"
#include "client/mis_servidores.h"
#include "cliente_manual.h"
#include "common/cifrado/codigo_dueno.h"
#include "common/protocol/lista_del_servidor.h"
#include "common/protocol/pedidos.h"
#include "directorio_vuelta_de_prueba.h"
#include "modem_de_prueba.h"
#include "server/base.h"
#include "servidor_de_prueba.h"
#include <doctest/doctest.h>

using namespace prueba;
using namespace ventrik::protocolo;
using ventrik::servidor::Evento;
using vuelta_de_prueba::Montaje;

namespace {
using Manual = ClienteManual;

ventrik::servidor::Opciones opciones_del_servidor(const char* nombre = "Casa de Ana") {
  ventrik::servidor::Opciones opciones;
  opciones.proteccion.fallas_para_bloquear = 1000;
  opciones.codigo_dueno = ventrik::cifrado::CodigoDueno::generar();
  opciones.nombre_de_fabrica = nombre;
  return opciones;
}

ventrik::directorio::OpcionesDirectorio opciones_del_directorio() {
  auto opciones = vuelta_de_prueba::opciones_de_prueba();
  opciones.pruebas.probar_esta_pc = true;
  opciones.direccion_publica = "casa.ventrik.example";
  return opciones;
}

RelayConocido directorio_en(std::uint16_t puerto, const ventrik::cifrado::Huella::Bytes& huella) {
  RelayConocido directorio;
  directorio.nombre = "Directorio de prueba";
  const std::string texto = "127.0.0.1:" + std::to_string(puerto);
  directorio.camino = caminos_de_prueba::camino_ip(texto.c_str());
  directorio.huella = huella;
  return directorio;
}

ConfigDeLista lista_hacia(const RelayConocido& directorio, bool aparecer = true) {
  ConfigDeLista lista;
  lista.aparecer = aparecer;
  lista.oficial = false;
  lista.directorios = {directorio};
  lista.descripcion = "Sala de prueba";
  lista.pais = "AR";
  lista.ciudad = "Rosario";
  return lista;
}

ConfigDeLista lista_hacia(const Montaje& montaje, bool aparecer = true) {
  return lista_hacia(directorio_en(montaje.directorio.puerto(), montaje.identidad.huella().bytes()), aparecer);
}

ConfigDeRed red_con_relay(bool upnp = false) {
  ConfigDeRed red;
  red.usar_relay = true;
  red.upnp = upnp;
  RelayConocido relay = caminos_de_prueba::relay_de_prueba();
  relay.camino = caminos_de_prueba::camino_ip("203.0.113.9:7703");
  red.relays = {relay};
  return red;
}

std::wstring base_de_prueba() {
  std::array<wchar_t, MAX_PATH> carpeta{};
  REQUIRE(GetTempPathW(static_cast<DWORD>(carpeta.size()), carpeta.data()) > 0);
  const std::wstring archivo =
      std::wstring(carpeta.data()) + L"ventrik_servidor_lista_" + std::to_wstring(GetCurrentProcessId()) + L".db";
  for (const auto* final : {L"", L"-wal", L"-shm"}) {
    DeleteFileW((archivo + final).c_str());
  }
  return archivo;
}

void borrar_base(const std::wstring& archivo) {
  for (const auto* final : {L"", L"-wal", L"-shm"}) {
    DeleteFileW((archivo + final).c_str());
  }
}

void guardar(const std::wstring& archivo, const ConfigDeRed& red, const ConfigDeLista& lista) {
  auto base = ventrik::servidor::Base::abrir(archivo, "General");
  REQUIRE(base);
  REQUIRE(base->guardar_config_de_red(red));
  REQUIRE(base->guardar_config_de_lista(lista));
}

std::vector<std::uint8_t> bytes_de(const ConfigDeLista& config) {
  return caminos_de_prueba::escrito(escribir_config_de_lista, config);
}

std::optional<EstadoDeLista> estado_del_primero(Manual& duena) {
  duena.mandar(PedirConfigDeLista{});
  const auto config = duena.esperar<ConfigDeListaDelServidor>();
  if (!config || config->estados.empty()) {
    return std::nullopt;
  }
  return config->estados.front().estado;
}

bool llega_a(Manual& duena, EstadoDeLista esperado, std::chrono::milliseconds limite) {
  return esperar_que([&] { return estado_del_primero(duena) == esperado; }, limite);
}

bool bombear(Montaje& montaje, const std::function<bool()>& listo, std::chrono::milliseconds limite) {
  return vuelta_de_prueba::bombear_hasta<true>(montaje.directorio, listo, limite);
}
}

TEST_CASE("ServidorSeAnotaYQuedaPendiente") {
  Montaje montaje(opciones_del_directorio(), vuelta_de_prueba::casa_publica);
  const std::wstring archivo = base_de_prueba();
  guardar(archivo, ConfigDeRed{}, lista_hacia(montaje));
  {
    auto opciones = opciones_del_servidor();
    opciones.archivo_base = archivo;
    ServidorDePrueba servidor(opciones);
    REQUIRE(bombear(
        montaje, [&] { return servidor.cuantos(Evento::lista_anotada) >= 1 && montaje.directorio.libro().cuantas() >= 1; },
        20s));
    Manual duena(servidor);
    REQUIRE(duena.presentarse("Ana", opciones.codigo_dueno));
    duena.mandar(PedirConfigDeLista{});
    const auto config = duena.esperar<ConfigDeListaDelServidor>();
    REQUIRE(config);
    REQUIRE(config->estados.size() == 1);
    CHECK(config->estados[0].huella == montaje.identidad.huella().bytes());
    const auto estado = config->estados[0].estado;
    CHECK((estado == EstadoDeLista::pendiente || estado == EstadoDeLista::listado));
    CHECK(servidor.cuantos(Evento::lista_negada) == 0);
  }
  borrar_base(archivo);
}

TEST_CASE("ConRelayPrendidoNoAbreUpnpPorAnotarse") {
  Montaje montaje(opciones_del_directorio(), vuelta_de_prueba::casa_publica);
  ModemDePrueba modem;
  REQUIRE(modem.ok());
  ventrik::antivirus::falso::CarpetaTemporal carpeta(L"servidor_lista_upnp");
  const std::wstring archivo = base_de_prueba();
  guardar(archivo, red_con_relay(true), lista_hacia(montaje));
  {
    auto opciones = opciones_del_servidor();
    opciones.archivo_base = archivo;
    opciones.programa_upnp = ventrik::cliente::exe_del_servidor();
    REQUIRE_FALSE(opciones.programa_upnp.empty());
    opciones.carpeta_upnp = carpeta.ruta;
    opciones.upnp_descripcion_url = modem.url_de_descripcion();
    ServidorDePrueba servidor(opciones);
    CHECK_FALSE(bombear(montaje, [&] { return modem.cantidad_de_reenvios() > 0; }, 6s));
    CHECK(modem.cantidad_de_reenvios() == 0);
    CHECK(montaje.directorio.libro().cuantas() == 0);
    Manual duena(servidor);
    REQUIRE(duena.presentarse("Ana", opciones.codigo_dueno));
    CHECK(llega_a(duena, EstadoDeLista::esperando_relay, 10s));
  }
  borrar_base(archivo);
}

TEST_CASE("ConRelayPrendidoSinAnotarNoMandaLaIp") {
  Montaje montaje(opciones_del_directorio(), vuelta_de_prueba::casa_publica);
  const std::wstring archivo = base_de_prueba();
  guardar(archivo, red_con_relay(), lista_hacia(montaje));
  {
    auto opciones = opciones_del_servidor();
    opciones.archivo_base = archivo;
    ServidorDePrueba servidor(opciones);
    CHECK_FALSE(bombear(montaje, [&] { return montaje.directorio.libro().cuantas() > 0; }, 5s));
    CHECK(montaje.directorio.libro().cuantas() == 0);
    CHECK(servidor.cuantos(Evento::lista_anotada) == 0);
    Manual duena(servidor);
    REQUIRE(duena.presentarse("Ana", opciones.codigo_dueno));
    CHECK(llega_a(duena, EstadoDeLista::esperando_relay, 10s));
  }
  borrar_base(archivo);
}

TEST_CASE("RelayMarcadoSinRelaysSeAnotaConSuIp") {
  Montaje montaje(opciones_del_directorio(), vuelta_de_prueba::casa_publica);
  ConfigDeRed red;
  red.usar_relay = true;
  const std::wstring archivo = base_de_prueba();
  guardar(archivo, red, lista_hacia(montaje));
  {
    auto opciones = opciones_del_servidor();
    opciones.archivo_base = archivo;
    ServidorDePrueba servidor(opciones);
    CHECK(bombear(montaje, [&] { return montaje.directorio.libro().cuantas() >= 1; }, 20s));
  }
  borrar_base(archivo);
}

TEST_CASE("DirectorioApagadoElServidorAndaIgual") {
  const std::wstring archivo = base_de_prueba();
  guardar(archivo, ConfigDeRed{}, lista_hacia(directorio_en(7791, caminos_de_prueba::huella_de(5))));
  {
    auto opciones = opciones_del_servidor();
    opciones.archivo_base = archivo;
    ServidorDePrueba servidor(opciones);
    Manual duena(servidor);
    REQUIRE(duena.presentarse("Ana", opciones.codigo_dueno));
    CHECK(llega_a(duena, EstadoDeLista::sin_respuesta, 20s));
    CHECK(servidor.cuantos(Evento::lista_sin_respuesta) >= 1);
    Manual beto(servidor);
    REQUIRE(beto.presentarse("Beto"));
    duena.mandar(CrearCanal{"Reunion", TipoCanal::voz, false});
    CHECK_FALSE(duena.cortada(300ms));
    CHECK_FALSE(beto.cortada(300ms));
  }
  borrar_base(archivo);
}

TEST_CASE("NombreDeFabricaNoSeAnota") {
  Montaje montaje(opciones_del_directorio(), vuelta_de_prueba::casa_publica);
  const std::wstring archivo = base_de_prueba();
  guardar(archivo, ConfigDeRed{}, lista_hacia(montaje));
  {
    auto opciones = opciones_del_servidor("Mi servidor");
    opciones.archivo_base = archivo;
    ServidorDePrueba servidor(opciones);
    CHECK_FALSE(bombear(montaje, [&] { return montaje.directorio.libro().cuantas() > 0; }, 5s));
    CHECK(montaje.directorio.libro().cuantas() == 0);
    Manual duena(servidor);
    REQUIRE(duena.presentarse("Ana", opciones.codigo_dueno));
    CHECK(llega_a(duena, EstadoDeLista::nombre_de_fabrica, 10s));
  }
  borrar_base(archivo);
}

TEST_CASE("FichaLlevaSoloCanalesDeVozSinAdmins") {
  Montaje montaje(opciones_del_directorio(), vuelta_de_prueba::casa_publica);
  const std::wstring archivo = base_de_prueba();
  const auto lista = lista_hacia(montaje);
  guardar(archivo, ConfigDeRed{}, lista_hacia(montaje, false));
  {
    auto opciones = opciones_del_servidor();
    opciones.archivo_base = archivo;
    ServidorDePrueba servidor(opciones);
    Manual duena(servidor);
    REQUIRE(duena.presentarse("Ana", opciones.codigo_dueno));
    duena.mandar(CrearCanal{"Reunion", TipoCanal::texto, true});
    duena.mandar(CrearCanal{"Charla", TipoCanal::texto, false});
    duena.mandar(CrearCanal{"Musica", TipoCanal::voz, false});
    CHECK_FALSE(duena.cortada(300ms));
    duena.mandar(CambiarConfigDeLista{lista});
    REQUIRE(duena.esperar<ConfigDeListaDelServidor>());
    REQUIRE(bombear(montaje, [&] { return montaje.directorio.libro().buscar(servidor.huella().bytes()) != nullptr; }, 20s));
    const auto* anotada = montaje.directorio.libro().buscar(servidor.huella().bytes());
    REQUIRE(anotada != nullptr);
    std::vector<std::string> nombres;
    for (const auto& canal : anotada->publica.ficha.canales) {
      nombres.push_back(canal.nombre);
    }
    CHECK(std::find(nombres.begin(), nombres.end(), "Musica") != nombres.end());
    CHECK(std::find(nombres.begin(), nombres.end(), "Reunion") == nombres.end());
    CHECK(std::find(nombres.begin(), nombres.end(), "Charla") == nombres.end());
  }
  borrar_base(archivo);
}

TEST_CASE("PedirConfigDeListaSoloElDueno") {
  const std::wstring archivo = base_de_prueba();
  const auto lista = lista_hacia(directorio_en(7791, caminos_de_prueba::huella_de(5)));
  guardar(archivo, ConfigDeRed{}, lista);
  {
    auto opciones = opciones_del_servidor();
    opciones.archivo_base = archivo;
    ServidorDePrueba servidor(opciones);
    Manual duena(servidor);
    REQUIRE(duena.presentarse("Ana", opciones.codigo_dueno));
    duena.mandar(PedirConfigDeLista{});
    const auto config = duena.esperar<ConfigDeListaDelServidor>();
    REQUIRE(config);
    CHECK(bytes_de(config->config) == bytes_de(lista));
    Manual mirona(servidor);
    REQUIRE(mirona.presentarse("Mirta"));
    mirona.mandar(PedirConfigDeLista{});
    const auto negado = mirona.negado_de(TipoMensaje::pedir_config_de_lista);
    REQUIRE(negado);
    CHECK(negado->motivo == MotivoNegado::sin_permiso);
    CHECK_FALSE(mirona.cortada(300ms));
  }
  borrar_base(archivo);
}

TEST_CASE("CambiarConfigDeListaSeGuardaYAvisa") {
  const std::wstring archivo = base_de_prueba();
  auto nueva = lista_hacia(directorio_en(7791, caminos_de_prueba::huella_de(5)), false);
  nueva.descripcion = "Otra sala";
  {
    auto opciones = opciones_del_servidor();
    opciones.archivo_base = archivo;
    ServidorDePrueba servidor(opciones);
    Manual duena(servidor);
    REQUIRE(duena.presentarse("Ana", opciones.codigo_dueno));
    Manual mirona(servidor);
    REQUIRE(mirona.presentarse("Mirta"));
    duena.mandar(CambiarConfigDeLista{nueva});
    const auto respuesta = duena.esperar<ConfigDeListaDelServidor>();
    REQUIRE(respuesta);
    CHECK(bytes_de(respuesta->config) == bytes_de(nueva));
    CHECK_FALSE(mirona.esperar<ConfigDeListaDelServidor>(300ms));
    mirona.mandar(CambiarConfigDeLista{ConfigDeLista{}});
    const auto a_mirta = mirona.negado_de(TipoMensaje::cambiar_config_de_lista);
    REQUIRE(a_mirta);
    CHECK(a_mirta->motivo == MotivoNegado::sin_permiso);
    auto mala = bytes_de(nueva);
    const std::string ar = "AR";
    const auto donde = std::search(mala.begin(), mala.end(), ar.begin(), ar.end());
    REQUIRE(donde != mala.end());
    donde[0] = 'a';
    donde[1] = 'r';
    duena.mandar_crudo(TipoMensaje::cambiar_config_de_lista, mala);
    CHECK(duena.cortada());
  }
  {
    auto base = ventrik::servidor::Base::abrir(archivo, "General");
    REQUIRE(base);
    const auto guardada = base->leer_config_de_lista();
    REQUIRE(guardada);
    CHECK(bytes_de(*guardada) == bytes_de(nueva));
  }
  borrar_base(archivo);
}

TEST_CASE("CambioDeRedRearmaLaFicha") {
  Montaje montaje(opciones_del_directorio(), vuelta_de_prueba::casa_publica);
  const std::wstring archivo = base_de_prueba();
  guardar(archivo, red_con_relay(), lista_hacia(montaje));
  {
    auto opciones = opciones_del_servidor();
    opciones.archivo_base = archivo;
    ServidorDePrueba servidor(opciones);
    Manual duena(servidor);
    REQUIRE(duena.presentarse("Ana", opciones.codigo_dueno));
    CHECK_FALSE(bombear(montaje, [&] { return montaje.directorio.libro().cuantas() > 0; }, 3s));
    CHECK(llega_a(duena, EstadoDeLista::esperando_relay, 10s));
    duena.mandar(CambiarConfigDeRed{ConfigDeRed{}});
    REQUIRE(duena.esperar<ConfigDeRedDelServidor>());
    CHECK(bombear(montaje, [&] { return montaje.directorio.libro().cuantas() >= 1; }, 20s));
  }
  borrar_base(archivo);
}
