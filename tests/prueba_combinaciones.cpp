#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <set>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include <windows.h>

#include "client/motor_voz.h"
#include "client/ui/ventana.h"
#include "cliente_de_prueba.h"
#include "common/utf.h"
#include "conexion_de_archivos.h"
#include "servidor_con_relay.h"
#include "servidor_externo.h"
#include "sonido_de_prueba.h"
#include <doctest/doctest.h>

using namespace prueba;
using namespace ventrik::protocolo;
using ventrik::cliente::EstadoVoz;
using ventrik::cliente::MotorVoz;
using ventrik::cliente::PuenteVoz;
using ventrik::servidor::kCanalGeneral;

namespace {

struct Voz {
  std::shared_ptr<PuenteVoz> puente = std::make_shared<PuenteVoz>();
  MotorVoz motor{*puente, {}};
  std::vector<std::int16_t> escuchado;
  std::set<std::uint32_t> hablaron;
  std::set<std::uint32_t> susurraron;
  std::ptrdiff_t a_la_vez = 0;
};

void hablar_un_rato(const std::vector<Voz*>& voces, std::chrono::milliseconds cuanto) {
  std::vector<std::int16_t> sonido(480);
  std::vector<std::int16_t> salida(480);
  std::size_t muestra = 0;
  const auto hasta = std::chrono::steady_clock::now() + cuanto;
  while (std::chrono::steady_clock::now() < hasta) {
    tono(sonido, muestra, 48000);
    for (Voz* voz : voces) {
      voz->motor.procesar(sonido, salida);
      voz->escuchado.insert(voz->escuchado.end(), salida.begin(), salida.end());
      const auto ids = voz->puente->quienes();
      voz->hablaron.insert(ids.begin(), ids.end());
      voz->hablaron.erase(0);
      const auto susurran = voz->puente->susurrantes();
      voz->susurraron.insert(susurran.begin(), susurran.end());
      voz->susurraron.erase(0);
      voz->a_la_vez = std::max(voz->a_la_vez, std::count_if(ids.begin(), ids.end(), [](std::uint32_t id) {
                                 return id != 0;
                               }));
    }
    std::this_thread::sleep_for(10ms);
  }
}

void ver_en(Cliente& cliente, std::uint32_t id, std::uint32_t canal) {
  REQUIRE(cliente.esperar<UsuarioCambioCanal>(
      [&](const UsuarioCambioCanal& cambio) { return cambio.id == id && cambio.canal == canal; }));
}

void mirar(Cliente& cliente, std::uint32_t canal) {
  cliente.ordenar(MirarCanal{canal});
  cliente.ordenar(PedirHistorial{canal, 0});
  REQUIRE(cliente.esperar<Historial>());
}

void probar_subir_y_bajar(const ServidorExterno& servidor, Cliente& dueno) {
  dueno.ordenar(CrearCanal{"archivos", TipoCanal::texto, false});
  const auto creado = dueno.esperar<CanalCreado>([](const CanalCreado& c) { return c.canal.nombre == "archivos"; });
  REQUIRE(creado);
  const std::uint32_t canal = creado->canal.id;
  dueno.ordenar(MirarCanal{canal});
  ConexionDeArchivosDePrueba conexion(servidor, prueba::pedir_pase(dueno));
  REQUIRE(conexion.abierta());
  const auto datos = prueba::contenido_de_prueba(3 * kBytesPedazo + 77, 21);
  const auto subida = prueba::subir(conexion, 1, canal, "archivo.bin", datos);
  REQUIRE(subida.terminada);
  REQUIRE(dueno.esperar<MensajeChat>([](const MensajeChat& m) { return m.adjunto.has_value(); }));
  const auto bajados = prueba::bajar(conexion, 2, subida.terminada->archivo);
  REQUIRE(bajados);
  CHECK(*bajados == datos);
}

void probar_otro_camino(Cliente& ana, std::uint32_t canal, const ventrik::red::Direccion& direccion,
                        const ventrik::cifrado::Huella& huella, const std::string& nombre,
                        ventrik::cliente::OpcionesSesion opciones = {}) {
  mirar(ana, canal);
  const auto antes = std::chrono::steady_clock::now();
  Cliente otro(direccion, huella, nombre, {}, std::move(opciones));
  const auto otro_id = otro.entrar().tu_id;
  MESSAGE(nombre << " entro en " << std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - antes).count() << " ms");
  mirar(otro, canal);
  otro.ordenar(EnviarChat{canal, "hola por " + nombre});
  CHECK(ana.esperar<MensajeChat>(
      [&](const MensajeChat& m) { return m.autor_id == otro_id && m.texto == "hola por " + nombre; }));
  ana.ordenar(EnviarChat{canal, "chau " + nombre});
  CHECK(otro.esperar<MensajeChat>([&](const MensajeChat& m) { return m.texto == "chau " + nombre; }));
  otro.ordenar(EntrarACanal{kCanalGeneral});
  ver_en(ana, otro_id, kCanalGeneral);
  ana.voz(nullptr);
  const auto de_ana = std::make_shared<PuenteVoz>();
  const auto del_otro = std::make_shared<PuenteVoz>();
  ana.voz(de_ana);
  otro.voz(del_otro);
  REQUIRE(esperar_que([&] { return de_ana->estado == EstadoVoz::lista && del_otro->estado == EstadoVoz::lista; }, 10s));
  CHECK(llega_alguno(*de_ana, *del_otro));
  CHECK(llega_alguno(*del_otro, *de_ana));
  otro.voz(nullptr);
  ana.voz(nullptr);
}

}

TEST_CASE("combinaciones: servidor y programa de verdad, de la misma versión o de la otra" * doctest::skip()) {
  const std::wstring servidor_exe = variable(L"VENTRIK_SERVIDOR");
  const std::wstring programa_exe = variable(L"VENTRIK_PROGRAMA");
  const std::wstring carpeta = variable(L"VENTRIK_CARPETA");
  REQUIRE(!servidor_exe.empty());
  REQUIRE(!programa_exe.empty());
  REQUIRE(!carpeta.empty());
  REQUIRE_MESSAGE(ventrik::ui::ser_el_unico() != nullptr, "Hay otro Ventrik abierto en esta PC: cerralo y volvé a probar.");
  REQUIRE(ventrik::crear_carpetas(carpeta + L"\\servidor"));
  REQUIRE(ventrik::crear_carpetas(carpeta + L"\\programa"));
  ServidorExterno servidor(servidor_exe, carpeta + L"\\servidor");

  Cliente ana(servidor.direccion(), servidor.huella(), "Ana", servidor.codigo());
  Cliente beto(servidor.direccion(), servidor.huella(), "Beto");
  Cliente carla(servidor.direccion(), servidor.huella(), "Carla");
  const auto ana_id = ana.entrar().tu_id;
  const auto beto_id = beto.entrar().tu_id;
  const auto carla_id = carla.entrar().tu_id;

  ana.ordenar(CrearCanal{"charla", TipoCanal::texto, false});
  const auto charla = beto.esperar<CanalCreado>();
  REQUIRE(charla);
  const std::uint32_t canal = charla->canal.id;
  mirar(ana, canal);
  mirar(beto, canal);
  const std::string saludo = "hola \xF0\x9F\x98\x80";
  ana.ordenar(EnviarChat{canal, saludo});
  const auto en_beto = beto.esperar<MensajeChat>([&](const MensajeChat& m) { return m.autor_id == ana_id; });
  REQUIRE(en_beto);
  CHECK(en_beto->texto == saludo);
  CHECK(en_beto->canal == canal);
  beto.ordenar(EnviarChat{canal, "chau"});
  CHECK(ana.esperar<MensajeChat>([&](const MensajeChat& m) { return m.autor_id == beto_id && m.texto == "chau"; }));
  ana.ordenar(PedirHistorial{canal, 0});
  const auto historial = ana.esperar<Historial>();
  REQUIRE(historial);
  CHECK(historial->mensajes.size() == 2);

  for (Cliente* cliente : {&ana, &beto, &carla}) {
    cliente->ordenar(EntrarACanal{kCanalGeneral});
  }
  for (Cliente* cliente : {&ana, &beto, &carla}) {
    ver_en(*cliente, ana_id, kCanalGeneral);
    ver_en(*cliente, beto_id, kCanalGeneral);
    ver_en(*cliente, carla_id, kCanalGeneral);
  }
  {
    Voz de_ana;
    Voz de_beto;
    Voz de_carla;
    REQUIRE(de_ana.motor.ok());
    REQUIRE(de_beto.motor.ok());
    REQUIRE(de_carla.motor.ok());
    ana.voz(de_ana.puente);
    beto.voz(de_beto.puente);
    carla.voz(de_carla.puente);
    REQUIRE(esperar_que(
        [&] {
          return de_ana.puente->estado == EstadoVoz::lista && de_beto.puente->estado == EstadoVoz::lista &&
                 de_carla.puente->estado == EstadoVoz::lista;
        },
        10s));
    de_ana.motor.transmitir(true);
    de_beto.motor.transmitir(true);
    de_carla.motor.transmitir(true);
    hablar_un_rato({&de_ana, &de_beto, &de_carla}, 2s);
    CHECK(energia(de_ana.escuchado, de_ana.escuchado.size() / 2) > 1e6);
    CHECK(energia(de_beto.escuchado, de_beto.escuchado.size() / 2) > 1e6);
    CHECK(de_ana.hablaron == std::set<std::uint32_t>{beto_id, carla_id});
    CHECK(de_beto.hablaron == std::set<std::uint32_t>{ana_id, carla_id});
    CHECK(de_ana.a_la_vez == 2);

    de_beto.motor.transmitir(false);
    ana.ordenar(SilenciarPersonas{{carla_id}});
    hablar_un_rato({&de_ana, &de_beto, &de_carla}, 300ms);
    const std::uint32_t de_carla_a_ana = de_ana.puente->recibidos;
    const std::uint32_t de_carla_a_beto = de_beto.puente->recibidos;
    hablar_un_rato({&de_ana, &de_beto, &de_carla}, 1s);
    CHECK(de_ana.puente->recibidos == de_carla_a_ana);
    CHECK(de_beto.puente->recibidos > de_carla_a_beto);
    ana.ordenar(SilenciarPersonas{});
    hablar_un_rato({&de_ana, &de_beto, &de_carla}, 1s);
    CHECK(de_ana.puente->recibidos > de_carla_a_ana);
    de_ana.motor.transmitir(false);
    de_beto.motor.transmitir(false);
    de_carla.motor.transmitir(false);
    ana.ordenar(DestinosDeSusurro{1, 0, {carla_id}});
    de_ana.motor.susurrar(1);
    hablar_un_rato({&de_ana, &de_beto, &de_carla}, 300ms);
    const std::uint32_t susurro_a_beto = de_beto.puente->recibidos;
    const std::uint32_t susurro_a_carla = de_carla.puente->recibidos;
    hablar_un_rato({&de_ana, &de_beto, &de_carla}, 1s);
    CHECK(de_beto.puente->recibidos == susurro_a_beto);
    CHECK(de_carla.puente->recibidos > susurro_a_carla);
    CHECK(de_carla.susurraron == std::set<std::uint32_t>{ana_id});
    CHECK(de_beto.susurraron.empty());
    de_ana.motor.susurrar(0);
    de_ana.motor.transmitir(true);
    de_beto.motor.transmitir(true);
    de_carla.motor.transmitir(false);
    carla.ordenar(EntrarACanal{0});
    carla.voz(nullptr);
    ver_en(ana, carla_id, 0);

    beto.ordenar(Silenciar{1});
    REQUIRE(ana.esperar<UsuarioSilencio>([&](const UsuarioSilencio& s) { return s.id == beto_id && s.silencio == 1; }));
    hablar_un_rato({&de_ana, &de_beto}, 300ms);
    const std::uint32_t llegados_a_ana = de_ana.puente->recibidos;
    const std::uint32_t llegados_a_beto = de_beto.puente->recibidos;
    hablar_un_rato({&de_ana, &de_beto}, 1s);
    CHECK(de_ana.puente->recibidos == llegados_a_ana);
    CHECK(de_beto.puente->recibidos > llegados_a_beto);
    beto.ordenar(Silenciar{0});
    REQUIRE(ana.esperar<UsuarioSilencio>([&](const UsuarioSilencio& s) { return s.id == beto_id && s.silencio == 0; }));

    for (Cliente* cliente : {&ana, &beto}) {
      cliente->ordenar(EntrarACanal{0});
      cliente->voz(nullptr);
    }
    ver_en(ana, beto_id, 0);
    ver_en(beto, ana_id, 0);
  }
  for (Cliente* cliente : {&ana, &beto}) {
    cliente->ordenar(EntrarACanal{kCanalGeneral});
  }
  ver_en(ana, beto_id, kCanalGeneral);
  ver_en(beto, ana_id, kCanalGeneral);
  const auto otra_de_ana = std::make_shared<PuenteVoz>();
  const auto otra_de_beto = std::make_shared<PuenteVoz>();
  ana.voz(otra_de_ana);
  beto.voz(otra_de_beto);
  REQUIRE(esperar_que(
      [&] { return otra_de_ana->estado == EstadoVoz::lista && otra_de_beto->estado == EstadoVoz::lista; }, 10s));
  CHECK(llega_alguno(*otra_de_ana, *otra_de_beto));

  const std::wstring programa = carpeta + L"\\programa";
  const std::wstring registro = programa + L"\\registro.csv";
  Proceso ventana(programa_exe, {L"--carpeta", programa, L"--entrar",
                                 ventrik::a_utf16(ventrik::red::a_texto(servidor.direccion())),
                                 ventrik::a_utf16(servidor.huella().a_texto()), L"Ventana", L"--registro", registro});
  const auto entro = ana.esperar<UsuarioEntro>([](const UsuarioEntro& u) { return u.usuario.nombre == "Ventana"; }, 30s);
  REQUIRE(entro);
  const HWND hwnd = ventana.ventana(10s);
  REQUIRE(hwnd);
  REQUIRE(esperar_que(
      [&] {
        const std::string anotado = leer_todo(registro);
        return std::count(anotado.begin(), anotado.end(), '\n') >= 3;
      },
      10s));
  escribir(hwnd, L"hola desde la ventana");
  enter(hwnd);
  CHECK(ana.esperar<MensajeChat>(
      [&](const MensajeChat& m) { return m.autor_id == entro->usuario.id && m.texto == "hola desde la ventana"; },
      10s));

  const auto notificaciones = [&] {
    std::istringstream anotado(leer_todo(registro));
    std::string linea;
    std::string titulos;
    std::string ultima;
    while (std::getline(anotado, linea)) {
      titulos = linea.rfind("ms,", 0) == 0 ? linea : titulos;
      ultima = linea.empty() ? ultima : linea;
    }
    const auto antes = titulos.substr(0, titulos.find(",notificaciones,"));
    std::istringstream valores(ultima);
    std::string valor;
    for (auto coma = std::count(antes.begin(), antes.end(), ',') + 1; coma >= 0 && std::getline(valores, valor, ',');
         --coma) {
    }
    return std::strtoul(valor.c_str(), nullptr, 10);
  };
  PostMessageW(hwnd, WM_SYSCOMMAND, SC_MINIMIZE, 0);
  REQUIRE(esperar_que([&] { return IsIconic(hwnd) != FALSE; }));
  ana.ordenar(EnviarChat{canal, "sin mencionar no avisa"});
  REQUIRE(ana.esperar<MensajeChat>([](const MensajeChat& m) { return m.texto == "sin mencionar no avisa"; }));
  CHECK(ventana.ventana(4s, L"VentrikAviso") == nullptr);
  ana.ordenar(EnviarChat{canal, "@ventana esto s\xC3\xAD avisa"});
  const HWND aviso = ventana.ventana(10s, L"VentrikAviso");
  REQUIRE(aviso != nullptr);
  CHECK(esperar_que([&] { return notificaciones() >= 1; }));
  PostMessageW(aviso, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(20, 20));
  PostMessageW(aviso, WM_LBUTTONUP, 0, MAKELPARAM(20, 20));
  CHECK(esperar_que([&] { return IsIconic(hwnd) == FALSE; }));
  PostMessageW(hwnd, WM_CLOSE, 0, 0);
  CHECK(esperar_que([&] { return IsWindowVisible(hwnd) == FALSE; }));
  PostMessageW(hwnd, WM_COMMAND, 1002, 0);
  CHECK(ventana.esperar_salida(15s) == DWORD{0});
  CHECK(ana.esperar<UsuarioSalio>([&](const UsuarioSalio& u) { return u.id == entro->usuario.id; }));
  probar_subir_y_bajar(servidor, ana);
  probar_otro_camino(ana, canal, local_ipv6(servidor.direccion().puerto), servidor.huella(), "Seis");
  {
    RelayDePrueba relay{opciones_del_relay()};
    ventrik::protocolo::ConfigDeRed config;
    config.usar_relay = true;
    config.aparecer_en_red_local = false;
    config.relays = {relay_conocido(relay)};
    ana.ordenar(CambiarConfigDeRed{config});
    REQUIRE(ana.esperar<ConfigDeRedDelServidor>([](const ConfigDeRedDelServidor& c) { return c.config.usar_relay; }));
    REQUIRE(esperar_que([&] { return relay.el_relay().servidores_anotados() == 1; }, 15s));
    ventrik::cliente::OpcionesSesion por_el_relay;
    por_el_relay.conexion.relay = camino_del_relay(relay);
    por_el_relay.conexion.sin_directos = true;
    probar_otro_camino(ana, canal, servidor.direccion(), servidor.huella(), "Relay", por_el_relay);
  }
  REQUIRE(ventrik::crear_carpetas(carpeta + L"\\cifrado"));
  ServidorExterno cifrado(servidor_exe, carpeta + L"\\cifrado", {L"--cifrar-historial", L"si"});
  Cliente duenio(cifrado.direccion(), cifrado.huella(), "Duenio", cifrado.codigo());
  duenio.entrar();
  REQUIRE(duenio.esperar<PoliticaDeArchivos>());
  probar_subir_y_bajar(cifrado, duenio);
  CHECK(cifrado.cerrar() == DWORD{0});
  CHECK(servidor.cerrar() == DWORD{0});
}
