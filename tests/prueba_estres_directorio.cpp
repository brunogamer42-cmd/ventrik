#include <winsock2.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <random>
#include <string>
#include <thread>
#include <vector>

#include "estres_directorio_de_prueba.h"
#include "relay/registro_relay.h"
#include "servidor_externo.h"
#include <doctest/doctest.h>

using namespace estres_directorio;
using namespace std::chrono_literals;
using protocolo::EstadoDeAnotacion;
using protocolo::MotivoDirectorio;
using relay_falso::RelayFalsoDeComprobacion;
using vuelta_de_prueba::ficha_grande_por_relay;
using vuelta_de_prueba::ficha_por_relay;
using vuelta_de_prueba::nombre_numero;

namespace {

Servidor conocido(RelayFalsoDeComprobacion& relay) {
  auto servidor = vuelta_de_prueba::servidor_nuevo();
  relay.conocer(servidor.huella.bytes(), servidor.clave);
  return servidor;
}

dir::OpcionesDirectorio sin_proteccion(dir::OpcionesDirectorio opciones) {
  opciones.proteccion = vuelta_de_prueba::opciones_de_prueba().proteccion;
  return opciones;
}

bool anotar_y_listar(MontajeDeEstres& montaje, RelayFalsoDeComprobacion& relay, const red::Direccion& origen,
                     const Servidor& servidor, const std::string& nombre) {
  const std::size_t antes = relay.comprobaciones();
  const auto respuesta = anotar_desde(origen, montaje.puerto(), montaje.huella(), servidor, ficha_por_relay(relay, nombre));
  return estado_de(respuesta) == EstadoDeAnotacion::pendiente &&
         prueba::esperar_que([&] { return relay.comprobaciones() > antes; }, 20s);
}

bool sigue_listado(MontajeDeEstres& montaje, RelayFalsoDeComprobacion& relay, const red::Direccion& origen,
                   const Servidor& servidor, const std::string& nombre) {
  const auto respuesta = anotar_desde(origen, montaje.puerto(), montaje.huella(), servidor, ficha_por_relay(relay, nombre));
  return estado_de(respuesta) == EstadoDeAnotacion::listado;
}

std::size_t segundos_desde(Reloj::time_point inicio) {
  return static_cast<std::size_t>(std::chrono::duration_cast<std::chrono::seconds>(Reloj::now() - inicio).count());
}

std::string mensaje_de(const Cuenta& cuenta) {
  return "anotadas " + std::to_string(cuenta.anotadas) + ", cortadas " + std::to_string(cuenta.cortadas) +
         ", demasiado_rapido " + std::to_string(cuenta.por(MotivoDirectorio::demasiado_rapido)) +
         ", demasiados_desde_tu_red " + std::to_string(cuenta.por(MotivoDirectorio::demasiados_desde_tu_red)) +
         ", imita_a_otro " + std::to_string(cuenta.por(MotivoDirectorio::imita_a_otro)) + ", otras " +
         std::to_string(cuenta.otras);
}

red::Socket tcp_desde(const red::Direccion& origen, std::uint16_t puerto) {
  return red::conectar(red::Direccion{prueba::kLocal, puerto}, 2000ms, nullptr, &origen);
}

bool sigue_abierta(const red::Socket& socket) {
  std::array<std::uint8_t, 16> destino{};
  return socket.valido() && ventrik::relay::recibir_tcp(socket, destino).estado == ventrik::relay::Lectura::esperar;
}

void mandar_basura(const red::Socket& socket) {
  const char basura[] = {0x47, 0x45, 0x54, 0x20, 0x2F, 0x20, 0x48, 0x54, 0x54, 0x50};
  ::send(static_cast<SOCKET>(socket.get()), basura, sizeof(basura), 0);
}

protocolo::DirectorioMandarReporte reporte_numero(std::size_t n, std::size_t largo_de_texto) {
  protocolo::DirectorioMandarReporte reporte;
  for (std::size_t i = 0; i < reporte.secreto.size(); ++i) {
    reporte.secreto[i] = static_cast<std::uint8_t>((n >> ((i % 4) * 8)) + i * 7);
  }
  reporte.tipo = protocolo::TipoDeReporte::algo_anda_mal;
  reporte.texto = std::string(largo_de_texto, 'r');
  return reporte;
}

Respuesta reportar(const red::Direccion& origen, MontajeDeEstres& montaje, protocolo::DirectorioMandarReporte reporte,
                   bool trabajo_bueno) {
  ConsultaDesde consulta(origen, montaje.puerto(), montaje.huella());
  const auto desafio = saludar_desde(consulta);
  if (!desafio) {
    return {};
  }
  reporte.prueba_de_trabajo = trabajo_bueno ? trabajo(desafio->desafio, montaje.huella(), desafio->dificultad)
                                            : trabajo_malo(desafio->desafio, montaje.huella(), desafio->dificultad);
  if (!consulta.mandar(reporte)) {
    return {};
  }
  return responder(consulta, protocolo::TipoMensaje::directorio_reporte_recibido);
}

Respuesta primera_parte(MontajeDeEstres& montaje, const red::Direccion& origen, std::uint64_t version) {
  ConsultaDesde consulta(origen, montaje.puerto(), montaje.huella());
  protocolo::DirectorioPedirLista pedido;
  pedido.version = version;
  if (!saludar_desde(consulta) || !consulta.mandar(pedido)) {
    return {};
  }
  return responder(consulta, protocolo::TipoMensaje::directorio_parte_de_lista);
}

}

TEST_CASE("estres: directorio miles de claves desde una IP no tapan la lista" * doctest::skip()) {
  RelayFalsoDeComprobacion relay;
  MontajeDeEstres montaje(con_relays(opciones_de_estres(), {&relay}));
  std::optional<Vueltas> vueltas;
  vueltas.emplace(montaje.directorio);
  const auto canario = conocido(relay);
  REQUIRE(anotar_y_listar(montaje, relay, ip_de(39, 0), canario, "Sala Canario"));
  const std::size_t intentos = largo() ? 5000 : 500;
  const auto limite = largo() ? 600s : 40s;
  Cuenta cuenta;
  const auto inicio = Reloj::now();
  for (std::size_t i = 0; i < intentos && Reloj::now() - inicio < limite; ++i) {
    cuenta.sumar(anotar_desde(ip_de(40, 0), montaje.puerto(), montaje.huella(), conocido(relay),
                              ficha_por_relay(relay, nombre_numero(i))));
  }
  const std::size_t segundos = segundos_desde(inicio);
  const auto lista = lista_en(montaje.puerto(), montaje.huella(), ip_de(38, 0));
  const bool canario_sigue = sigue_listado(montaje, relay, ip_de(39, 0), canario, "Sala Canario");
  vueltas.reset();
  MESSAGE("una IP, " << intentos << " claves en " << segundos << " s: " << mensaje_de(cuenta) << "; fichas en el libro "
                     << montaje.directorio.libro().cuantas() << "; lista del canario "
                     << (lista ? lista->count() : -1) << " ms");
  CHECK(cuenta.anotadas <= 4 + (4 * segundos + 59) / 60);
  CHECK(cuenta.sin_espera == 0);
  CHECK(montaje.directorio.libro().cuantas() <= 1 + 4);
  CHECK(montaje.directorio.libro().llenado().pendientes <= 1);
  CHECK(lista.has_value());
  CHECK(canario_sigue);
}

TEST_CASE("estres: directorio anotaciones desde muchas IPs no frenan a un servidor nuevo" * doctest::skip()) {
  RelayFalsoDeComprobacion atacado;
  RelayFalsoDeComprobacion otro(78);
  MontajeDeEstres montaje(con_relays(opciones_de_estres(), {&atacado, &otro}));
  std::optional<Vueltas> vueltas;
  vueltas.emplace(montaje.directorio);
  const auto canario = conocido(otro);
  REQUIRE(anotar_y_listar(montaje, otro, ip_de(39, 0), canario, "Sala Canario"));
  const unsigned claves = largo() ? 20 : 2;
  std::atomic<bool> seguir{true};
  Cuenta cuenta;
  const auto inicio = Reloj::now();
  std::thread ataque([&] {
    for (unsigned vuelta = 0; vuelta < claves && seguir; ++vuelta) {
      for (unsigned b = 0; b < 256 && seguir; ++b) {
        cuenta.sumar(anotar_desde(ip_de(41, b), montaje.puerto(), montaje.huella(), conocido(atacado),
                                  ficha_por_relay(atacado, nombre_numero(vuelta * 256 + b))));
      }
    }
  });
  std::this_thread::sleep_for(10s);
  const auto nuevo = conocido(otro);
  const auto empieza = Reloj::now();
  bool anotado = false;
  while (!anotado && Reloj::now() - empieza < 30s) {
    anotado = estado_de(anotar_desde(ip_de(39, 1), montaje.puerto(), montaje.huella(), nuevo,
                                     ficha_por_relay(otro, "Sala Nueva"))) == EstadoDeAnotacion::pendiente;
    if (!anotado) {
      std::this_thread::sleep_for(1s);
    }
  }
  const bool listado_nuevo =
      anotado && prueba::esperar_que([&] { return otro.comprobaciones() >= 2; },
                                       std::chrono::duration_cast<std::chrono::milliseconds>(30s - (Reloj::now() - empieza)));
  const auto tardo = std::chrono::duration_cast<std::chrono::milliseconds>(Reloj::now() - empieza);
  seguir = false;
  ataque.join();
  const bool canario_sigue = sigue_listado(montaje, otro, ip_de(39, 0), canario, "Sala Canario");
  vueltas.reset();
  MESSAGE("256 IPs x " << claves << " claves en " << segundos_desde(inicio) << " s: " << mensaje_de(cuenta)
                       << "; el nuevo quedo listado en " << tardo.count() << " ms; fichas "
                       << montaje.directorio.libro().cuantas() << ", pendientes "
                       << montaje.directorio.libro().llenado().pendientes);
  CHECK(listado_nuevo);
  CHECK(tardo <= 30s);
  CHECK(cuenta.sin_espera == 0);
  CHECK(montaje.directorio.libro().cuantas() <= 32 + 2);
  CHECK(montaje.directorio.libro().llenado().pendientes <= 4);
  CHECK(canario_sigue);
}

TEST_CASE("estres: directorio varios relays y uno mudo no frenan las comprobaciones" * doctest::skip()) {
  RelayFalsoDeComprobacion sano(77);
  RelayFalsoDeComprobacion sano_dos(78);
  RelayFalsoDeComprobacion sano_tres(79);
  RelayFalsoDeComprobacion mudo(80, true);
  MontajeDeEstres montaje(con_relays(opciones_de_estres(), {&sano, &sano_dos, &sano_tres, &mudo}));
  std::optional<Vueltas> vueltas;
  vueltas.emplace(montaje.directorio);
  const auto canario = conocido(sano);
  REQUIRE(anotar_y_listar(montaje, sano, ip_de(39, 0), canario, "Sala Canario"));
  Cuenta cuenta;
  const auto inicio = Reloj::now();
  const auto canario_dos = conocido(sano_dos);
  const auto canario_tres = conocido(sano_tres);
  bool anotados_dos = false;
  for (unsigned j = 0; Reloj::now() - inicio < 30s; ++j) {
    cuenta.sumar(anotar_desde(ip_de(47, j % 64), montaje.puerto(), montaje.huella(), vuelta_de_prueba::servidor_nuevo(),
                              ficha_por_relay(mudo, nombre_numero(j))));
    if (!anotados_dos && Reloj::now() - inicio > 3s) {
      anotados_dos = true;
      CHECK(estado_de(anotar_desde(ip_de(39, 1), montaje.puerto(), montaje.huella(), canario_dos,
                                   ficha_por_relay(sano_dos, "Sala Dos"))) == EstadoDeAnotacion::pendiente);
      CHECK(estado_de(anotar_desde(ip_de(39, 2), montaje.puerto(), montaje.huella(), canario_tres,
                                   ficha_por_relay(sano_tres, "Sala Tres"))) == EstadoDeAnotacion::pendiente);
    }
    std::this_thread::sleep_for(250ms);
  }
  const bool comprobados = sano_dos.comprobaciones() >= 1 && sano_tres.comprobaciones() >= 1;
  const bool canario_sigue = sigue_listado(montaje, sano, ip_de(39, 0), canario, "Sala Canario");
  vueltas.reset();
  MESSAGE("relay mudo 30 s: " << mensaje_de(cuenta) << "; comprobaciones de los sanos " << sano.comprobaciones() << "/"
                              << sano_dos.comprobaciones() << "/" << sano_tres.comprobaciones() << "; pendientes "
                              << montaje.directorio.libro().llenado().pendientes << "; no_responde "
                              << montaje.registro.veces(dir::EventoDirectorio::no_responde));
  CHECK(cuenta.anotadas <= 4 * (1 + 30 / 10));
  CHECK(cuenta.por(MotivoDirectorio::demasiado_rapido) > 0);
  CHECK(cuenta.sin_espera == 0);
  CHECK(montaje.directorio.libro().llenado().pendientes <= 4 + 2);
  CHECK(comprobados);
  CHECK(canario_sigue);
}

TEST_CASE("estres: directorio nombres imitados no tapan al original" * doctest::skip()) {
  RelayFalsoDeComprobacion relay;
  RelayFalsoDeComprobacion otro(78);
  auto base = dir::BaseDirectorio::abrir(L"");
  REQUIRE(base);
  MontajeDeEstres montaje(sin_proteccion(con_relays(opciones_de_estres(), {&relay, &otro})), base.get());
  std::optional<Vueltas> vueltas;
  vueltas.emplace(montaje.directorio);
  const auto oficial = conocido(relay);
  const auto clan = conocido(relay);
  REQUIRE(anotar_y_listar(montaje, relay, ip_de(39, 0), oficial, "Sala Oficial"));
  REQUIRE(anotar_y_listar(montaje, relay, ip_de(39, 1), clan, "Clan 2000"));
  std::this_thread::sleep_for(2500ms);
  const std::vector<std::string> imitaciones = {
      "Sal\xC3\xA1 Oficial",     "SALA OFICIAL",        "sala oficial",       "S\xD0\xB0la Oficial",
      "Sala \xD0\x9E" "ficial",  "Sala \xCE\x9F" "ficial", "S\xCE\xB1la Oficial", "Sala Oflcial",
      "Sala 0ficial",            "Sala \xF0\x9D\x9F\x8E" "ficial"};
  std::map<std::string, std::size_t> pasaron;
  Cuenta cuenta;
  for (unsigned ip = 0; ip < 8; ++ip) {
    for (const auto& nombre : imitaciones) {
      const auto respuesta = anotar_desde(ip_de(42, ip), montaje.puerto(), montaje.huella(),
                                          vuelta_de_prueba::servidor_nuevo(), ficha_por_relay(relay, nombre));
      cuenta.sumar(respuesta);
      if (!negado_por(respuesta, MotivoDirectorio::imita_a_otro)) {
        ++pasaron[nombre];
      }
    }
  }
  const auto clan_imitado = anotar_desde(ip_de(42, 9), montaje.puerto(), montaje.huella(), vuelta_de_prueba::servidor_nuevo(),
                                         ficha_por_relay(relay, "Clan 2OOO"));
  const auto testigo = anotar_desde(ip_de(43, 0), montaje.puerto(), montaje.huella(), conocido(otro),
                                    ficha_por_relay(otro, "Sala Oficia1"));
  const bool oficial_sigue = sigue_listado(montaje, relay, ip_de(39, 0), oficial, "Sala Oficial");
  const bool clan_sigue = sigue_listado(montaje, relay, ip_de(39, 1), clan, "Clan 2000");
  const auto lista = lista_en(montaje.puerto(), montaje.huella(), ip_de(38, 0));
  vueltas.reset();
  MESSAGE("imitaciones de Sala Oficial desde 8 IPs: " << mensaje_de(cuenta));
  for (const auto& par : pasaron) {
    MESSAGE("paso sin imita_a_otro: " << par.first << " (" << par.second << " veces)");
  }
  CHECK(pasaron.empty());
  CHECK(cuenta.por(MotivoDirectorio::imita_a_otro) == 8 * imitaciones.size());
  CHECK(negado_por(clan_imitado, MotivoDirectorio::imita_a_otro));
  CHECK(estado_de(testigo) == EstadoDeAnotacion::pendiente);
  CHECK(oficial_sigue);
  CHECK(clan_sigue);
  CHECK(lista.has_value());
  CHECK(base->revisar_nombre("Sala Oficial", caminos_de_prueba::huella_de(5), ms_de_pared()) ==
        dir::VeredictoDeNombre::imita_a_otro);
}

TEST_CASE("estres: directorio nombres nuevos en masa no llenan la base" * doctest::skip()) {
  const auto nombre_de = [](std::size_t n) { return "Nombre " + std::to_string(n); };
  const auto huella_numero = [](std::size_t n) {
    Huella::Bytes huella{};
    for (std::size_t i = 0; i < 8; ++i) {
      huella[i] = static_cast<std::uint8_t>(n >> (i * 8));
    }
    huella[31] = 0xA5;
    return huella;
  };
  const auto inicio = Reloj::now();
  const auto oficial_huella = caminos_de_prueba::huella_de(3);
  const std::wstring archivo = base_temporal(L"nombres");
  borrar_base(archivo);
  {
    auto base = dir::BaseDirectorio::abrir(archivo);
    REQUIRE(base);
    const std::uint64_t desde = ms_de_pared() - 3600000;
    const std::size_t total = largo() ? 60000 : 12000;
    const std::size_t tanda = 2000;
    for (std::size_t hecho = 0; hecho < total; hecho += tanda) {
      std::vector<dir::NombreConocido> nombres;
      for (std::size_t i = hecho; i < hecho + tanda; ++i) {
        nombres.push_back(dir::NombreConocido{nombre_de(i), huella_numero(i + 1)});
      }
      base->anotar_nombres(nombres, desde + hecho);
      const std::vector<dir::NombreConocido> oficial = {dir::NombreConocido{"Sala Oficial", oficial_huella}};
      CHECK(base->anotar_nombres(oficial, desde + hecho + 1));
    }
    CHECK(base->revisar_nombre("Sala Oficial", caminos_de_prueba::huella_de(4), ms_de_pared()) ==
          dir::VeredictoDeNombre::imita_a_otro);
  }
  const auto filas = contar_filas(archivo, "nombres");
  borrar_base(archivo);
  MESSAGE("barrido de nombres: " << filas << " filas al final, " << segundos_desde(inicio) << " s");
  CHECK(filas <= static_cast<std::int64_t>(dir::kMaximoNombresConocidos));

  RelayFalsoDeComprobacion relay;
  const std::wstring archivo_vivo = base_temporal(L"nombres_vivo");
  borrar_base(archivo_vivo);
  {
    auto base = dir::BaseDirectorio::abrir(archivo_vivo);
    REQUIRE(base);
    MontajeDeEstres montaje(sin_proteccion(con_relays(opciones_de_estres(), {&relay})), base.get());
    std::optional<Vueltas> vueltas;
    vueltas.emplace(montaje.directorio);
    const auto oficial = conocido(relay);
    REQUIRE(anotar_y_listar(montaje, relay, ip_de(39, 0), oficial, "Sala Oficial"));
    Cuenta cuenta;
    const auto lluvia = Reloj::now();
    const auto duracion = largo() ? 40s : 20s;
    for (std::size_t n = 0; Reloj::now() - lluvia < duracion; ++n) {
      cuenta.sumar(anotar_desde(ip_de(50, static_cast<unsigned>(n % 64)), montaje.puerto(), montaje.huella(),
                                conocido(relay), ficha_por_relay(relay, nombre_de(n))));
      std::this_thread::sleep_for(20ms);
    }
    std::this_thread::sleep_for(1500ms);
    const bool oficial_sigue = sigue_listado(montaje, relay, ip_de(39, 0), oficial, "Sala Oficial");
    vueltas.reset();
    const auto filas_vivas = contar_filas(archivo_vivo, "nombres");
    MESSAGE("lluvia de nombres desde 64 IPs: " << mensaje_de(cuenta) << "; filas " << filas_vivas);
    CHECK(filas_vivas <= static_cast<std::int64_t>(1 + 64 * 8));
    CHECK(oficial_sigue);
    CHECK(base->revisar_nombre("Sala Oficial", caminos_de_prueba::huella_de(4), ms_de_pared()) ==
          dir::VeredictoDeNombre::imita_a_otro);
  }
  borrar_base(archivo_vivo);
  MESSAGE("fila 5 entera: " << segundos_desde(inicio) << " s");
}

TEST_CASE("estres: directorio reportes en masa y gigantes respetan los topes" * doctest::skip()) {
  RelayFalsoDeComprobacion relay;
  auto base = dir::BaseDirectorio::abrir(L"");
  REQUIRE(base);
  auto opciones = sin_proteccion(con_relays(opciones_de_estres(), {&relay}));
  opciones.fichas = 1;
  opciones.dificultad = 1;
  opciones.dificultad_alta = 1;
  MontajeDeEstres montaje(opciones, base.get());
  std::optional<Vueltas> vueltas;
  vueltas.emplace(montaje.directorio);
  const auto canario = conocido(relay);
  REQUIRE(anotar_y_listar(montaje, relay, ip_de(39, 0), canario, "Sala Canario"));
  std::size_t numero = 0;
  const std::size_t malas = largo() ? 1000 : 200;
  std::size_t malas_negadas = 0;
  for (std::size_t i = 0; i < malas; ++i) {
    malas_negadas += negado_por(reportar(ip_de(51, static_cast<unsigned>(i % 10)), montaje, reporte_numero(++numero, 20), false),
                                MotivoDirectorio::prueba_de_trabajo)
                         ? 1
                         : 0;
  }
  std::size_t de_una_ip = 0;
  for (std::size_t i = 0; i < 5; ++i) {
    de_una_ip += reportar(ip_de(51, 0), montaje, reporte_numero(++numero, 20), true).como == Como::anotado ? 1 : 0;
  }
  std::map<unsigned, std::size_t> recibidos_por_ip;
  std::size_t gigantes = 0;
  for (unsigned ip = 0; ip < 4; ++ip) {
    for (std::size_t i = 0; i < 6; ++i) {
      if (reportar(ip_de(52, ip), montaje, reporte_numero(++numero, protocolo::kMaximoBytesTextoDeReporte), true).como ==
          Como::anotado) {
        ++gigantes;
        ++recibidos_por_ip[100 + ip];
      }
    }
  }
  Cuenta masa;
  for (unsigned ip = 0; ip < 60; ++ip) {
    for (std::size_t i = 0; i < 5; ++i) {
      const auto respuesta = reportar(ip_de(53, ip), montaje, reporte_numero(++numero, 200), true);
      masa.sumar(respuesta);
      if (respuesta.como == Como::anotado) {
        ++recibidos_por_ip[ip];
      }
    }
  }
  std::size_t consultas_contestadas = 0;
  for (std::size_t i = 0; i < 35; ++i) {
    ConsultaDesde consulta(ip_de(54, 0), montaje.puerto(), montaje.huella());
    if (!saludar_desde(consulta)) {
      continue;
    }
    protocolo::DirectorioConsultarReportes pedido;
    pedido.secretos.push_back(reporte_numero(1, 0).secreto);
    if (!consulta.mandar(pedido)) {
      continue;
    }
    const auto respuesta = responder(consulta, protocolo::TipoMensaje::directorio_estado_de_reportes);
    if (respuesta.como == Como::anotado || negado_por(respuesta, MotivoDirectorio::no_esta)) {
      ++consultas_contestadas;
    }
  }
  const auto lista = lista_en(montaje.puerto(), montaje.huella(), ip_de(38, 0));
  const bool canario_sigue = sigue_listado(montaje, relay, ip_de(39, 0), canario, "Sala Canario");
  vueltas.reset();
  std::size_t peor = 0;
  for (const auto& par : recibidos_por_ip) {
    peor = std::max(peor, par.second);
  }
  const std::size_t recibidos = de_una_ip + gigantes + masa.anotadas;
  MESSAGE("reportes: malas " << malas_negadas << "/" << malas << " negadas; tras ellas " << de_una_ip
                             << "/5 de la misma IP; gigantes " << gigantes << "; masa " << masa.anotadas << "/300 ("
                             << masa.por(MotivoDirectorio::demasiado_rapido) << " demasiado_rapido); peor por IP " << peor
                             << "; consultas " << consultas_contestadas << "/35; abiertos " << base->reportes_abiertos()
                             << "; lineas del registro " << montaje.lineas.load());
  CHECK(malas_negadas == malas);
  CHECK(de_una_ip == 5);
  CHECK(peor <= 5);
  CHECK(recibidos <= 60);
  CHECK(base->reportes_abiertos() <= 60);
  CHECK(consultas_contestadas <= 30);
  CHECK(masa.sin_espera == 0);
  CHECK(montaje.lineas.load() <= ventrik::relay::kMaximoSilencios);
  CHECK(lista.has_value());
  CHECK(canario_sigue);
}

TEST_CASE("estres: directorio pruebas de puerto en masa no pegan a un tercero" * doctest::skip()) {
  auto opciones = sin_proteccion(opciones_de_estres());
  opciones.pruebas.probar_esta_pc = true;
  const dir::OpcionesDirectorio reales;
  MontajeDeEstres montaje(opciones);
  Vueltas vueltas(montaje.directorio);
  const auto inicio = Reloj::now();
  const std::uint16_t puerto = prueba::puerto_libre();
  const auto victima = ip_de(60, 0);
  const auto sonda = ip_de(61, 0);
  auto escucha_sonda = red::escuchar({sonda.ipv4, puerto});
  auto escucha_victima = red::escuchar({victima.ipv4, puerto});
  auto udp_sonda = red::abrir_udp({sonda.ipv4, puerto});
  auto udp_victima = red::abrir_udp({victima.ipv4, puerto});
  REQUIRE((escucha_sonda.valido() && escucha_victima.valido() && udp_sonda.valido() && udp_victima.valido()));
  std::atomic<bool> seguir{true};
  std::atomic<int> tcp_sonda{0};
  std::atomic<int> udp_a_sonda{0};
  std::atomic<int> a_victima{0};
  std::thread contador([&] {
    std::array<std::uint8_t, 2048> buffer{};
    std::vector<red::Socket> aceptadas;
    while (seguir) {
      bool fallo = false;
      if (red::esperar(escucha_sonda, true, false, 0ms) == red::Espera::lista) {
        if (auto llegada = red::aceptar(escucha_sonda, fallo)) {
          ++tcp_sonda;
          aceptadas.push_back(std::move(llegada->first));
        }
      }
      if (red::esperar(escucha_victima, true, false, 0ms) == red::Espera::lista && red::aceptar(escucha_victima, fallo)) {
        ++a_victima;
      }
      while (red::recibir_de(udp_sonda, buffer)) ++udp_a_sonda;
      while (red::recibir_de(udp_victima, buffer)) ++a_victima;
      std::this_thread::sleep_for(5ms);
    }
  });
  protocolo::RelayPedirPrueba pedido;
  pedido.puerto = puerto;
  bool numero_sonda = false;
  {
    ConsultaDesde consulta(sonda, montaje.puerto(), montaje.huella());
    if (saludar_desde(consulta) && consulta.mandar(pedido)) {
      numero_sonda = consulta.esperar<protocolo::RelayNumeroDePrueba>().has_value();
      if (numero_sonda && consulta.mandar(protocolo::RelayProbar{})) {
        consulta.esperar<protocolo::RelayResultadoDePrueba>(8s);
      }
    }
  }
  int total = 0;
  int peor_por_ip = 0;
  for (unsigned i = 0; i < 23; ++i) {
    int numeros = 0;
    for (int j = 0; j < 8; ++j) {
      ConsultaDesde consulta(ip_de(62, i), montaje.puerto(), montaje.huella());
      if (saludar_desde(consulta) && consulta.mandar(pedido)) {
        const auto llegado = consulta.marco(2s);
        numeros += llegado && llegado->tipo == static_cast<std::uint16_t>(protocolo::RelayNumeroDePrueba::kTipo) ? 1 : 0;
      }
    }
    total += numeros;
    peor_por_ip = std::max(peor_por_ip, numeros);
  }
  std::this_thread::sleep_for(500ms);
  seguir = false;
  contador.join();
  const auto lista = lista_en(montaje.puerto(), montaje.huella(), ip_de(38, 0));
  MESSAGE("pruebas de puerto: sonda con numero " << (numero_sonda ? "si" : "no") << ", tcp " << tcp_sonda.load() << ", udp "
                                                 << udp_a_sonda.load() << "; numeros dados " << total << ", peor por IP "
                                                 << peor_por_ip << ", a la victima " << a_victima.load());
  CHECK(numero_sonda);
  CHECK(tcp_sonda.load() <= 1);
  CHECK(udp_a_sonda.load() <= 3);
  CHECK(peor_por_ip <= static_cast<int>(reales.pruebas.pruebas_por_hora_por_ip));
  CHECK(total + 1 <= static_cast<int>(reales.pruebas.pruebas_por_hora_total + 1 +
                                      static_cast<double>(segundos_desde(inicio)) *
                                          reales.pruebas.pruebas_por_hora_total / 3600.0));
  CHECK(a_victima.load() == 0);
  CHECK(lista.has_value());
}

TEST_CASE("estres: directorio pedidos de lista en masa no tapan la subida" * doctest::skip()) {
  std::vector<std::unique_ptr<RelayFalsoDeComprobacion>> relays;
  std::vector<const RelayFalsoDeComprobacion*> punteros;
  for (int i = 0; i < 4; ++i) {
    relays.push_back(std::make_unique<RelayFalsoDeComprobacion>(81 + i));
    punteros.push_back(relays.back().get());
  }
  auto opciones = con_relays(vuelta_de_prueba::opciones_de_prueba(), punteros);
  const dir::OpcionesDirectorio reales;
  opciones.listas_por_ip = reales.listas_por_ip;
  opciones.consultas_por_ip = reales.consultas_por_ip;
  opciones.consultas_por_bloque = reales.consultas_por_bloque;
  MontajeDeEstres montaje(opciones);
  std::optional<Vueltas> vueltas;
  vueltas.emplace(montaje.directorio);
  const std::size_t por_relay = largo() ? 128 : 32;
  const auto inicio = Reloj::now();
  std::vector<Servidor> servidores;
  for (std::size_t i = 0; i < por_relay * relays.size(); ++i) {
    auto& relay = *relays[i % relays.size()];
    servidores.push_back(conocido(relay));
    REQUIRE(estado_de(anotar_desde(ip_de(48, 0), montaje.puerto(), montaje.huella(), servidores.back(),
                                   ficha_grande_por_relay(relay, nombre_numero(i)))) == EstadoDeAnotacion::pendiente);
  }
  REQUIRE(listado(montaje.registro, servidores.size(), 40s));
  const auto armado = segundos_desde(inicio);
  const auto version = primera_parte(montaje, ip_de(49, 0, 2), 0);
  REQUIRE(version.como == Como::anotado);
  const auto version_actual =
      protocolo::leer_mensaje<protocolo::DirectorioParteDeLista>(version.marco.cuerpo).value_or(protocolo::DirectorioParteDeLista{}).version;
  std::vector<std::unique_ptr<ConsultaDesde>> lectores;
  std::size_t sin_lugar = 0;
  for (unsigned b = 0; b < 16; ++b) {
    for (unsigned c = 1; c <= 19 && lectores.size() + sin_lugar < 300; ++c) {
      auto lector = std::make_unique<ConsultaDesde>(ip_de(44, b, c), montaje.puerto(), montaje.huella(), 2000ms);
      if (lector->lista() && lector->mandar(vuelta_de_prueba::hola_del_programa()) &&
          lector->mandar(protocolo::DirectorioPedirLista{})) {
        lectores.push_back(std::move(lector));
      } else {
        ++sin_lugar;
      }
    }
  }
  const auto ataque = Reloj::now();
  std::size_t bytes = 0;
  std::optional<std::chrono::milliseconds> lista;
  Respuesta nuevo;
  Respuesta con_version;
  bool canario_probado = false;
  while (Reloj::now() - ataque < 20s) {
    for (auto& lector : lectores) {
      if (const auto leido = lector->leer_algo()) {
        bytes += *leido;
      }
    }
    if (!canario_probado && Reloj::now() - ataque > 3s) {
      canario_probado = true;
      const auto empieza = Reloj::now();
      while (!lista && Reloj::now() - empieza < 5s) {
        if (!lista_en(montaje.puerto(), montaje.huella(), ip_de(49, 0),
                      std::chrono::duration_cast<std::chrono::milliseconds>(5s - (Reloj::now() - empieza)))) {
          std::this_thread::sleep_for(1s);
          continue;
        }
        lista = std::chrono::duration_cast<std::chrono::milliseconds>(Reloj::now() - empieza);
      }
      nuevo = primera_parte(montaje, ip_de(49, 0, 3), 0);
      con_version = primera_parte(montaje, ip_de(49, 0, 4), version_actual);
    }
    std::this_thread::sleep_for(200ms);
  }
  const auto segundos = segundos_desde(ataque);
  const bool renueva = estado_de(anotar_desde(ip_de(48, 0), montaje.puerto(), montaje.huella(), servidores.front(),
                                              ficha_grande_por_relay(*relays.front(), nombre_numero(0)))) ==
                       EstadoDeAnotacion::listado;
  const std::size_t cuantos_lectores = lectores.size();
  lectores.clear();
  vueltas.reset();
  const double tope = reales.bytes_de_lista_por_minuto * (1.0 + static_cast<double>(segundos) / 60.0) +
                      static_cast<double>(protocolo::kMaximoBytesDeLista);
  MESSAGE("listas en masa: " << servidores.size() << " fichas armadas en " << armado << " s; " << cuantos_lectores
                             << " lectores, " << sin_lugar << " sin lugar; " << bytes << " B en " << segundos
                             << " s (tope " << static_cast<std::size_t>(tope) << "); canario "
                             << (lista ? lista->count() : -1) << " ms; un programa nuevo recibe "
                             << static_cast<int>(nuevo.como) << " motivo " << static_cast<int>(nuevo.negado.motivo)
                             << " espera " << nuevo.negado.segundos_de_espera << " s; con la version "
                             << con_version.marco.tipo);
  CHECK(static_cast<double>(bytes) <= tope);
  CHECK(con_version.marco.tipo == static_cast<std::uint16_t>(protocolo::TipoMensaje::directorio_sin_cambios));
  CHECK(lista.has_value());
  CHECK(renueva);
}

TEST_CASE("estres: directorio conexiones a medias no dejan sin lugar" * doctest::skip()) {
  const auto tanda = [](unsigned bloques, unsigned por_bloque, bool con_basura) {
    RelayFalsoDeComprobacion relay;
    MontajeDeEstres montaje(con_relays(opciones_de_estres(), {&relay}));
    Vueltas vueltas(montaje.directorio);
    const auto servidor = conocido(relay);
    REQUIRE(anotar_y_listar(montaje, relay, ip_de(39, 0), servidor, "Sala Canario"));
    std::vector<red::Socket> crudas;
    std::vector<std::unique_ptr<ConsultaDesde>> sin_hola;
    for (unsigned b = 0; b < bloques; ++b) {
      for (unsigned n = 0; n < por_bloque; ++n) {
        const auto origen = ip_de(bloques > 16 ? 46 : 45, b, 1 + n / 4);
        const unsigned clase = (b * por_bloque + n) % 8;
        if (con_basura && clase == 1 && sin_hola.size() < 16) {
          sin_hola.push_back(std::make_unique<ConsultaDesde>(origen, montaje.puerto(), montaje.huella(), 1000ms));
          continue;
        }
        crudas.push_back(tcp_desde(origen, montaje.puerto()));
        if (con_basura && clase == 2) {
          mandar_basura(crudas.back());
        }
      }
    }
    const auto reservada = tcp_desde(ip_de(39, 0), montaje.puerto());
    const auto lleno = Reloj::now();
    const std::size_t no_es_tls_antes = montaje.registro.veces(dir::EventoDirectorio::no_es_tls);
    std::this_thread::sleep_for(2100ms);
    const auto entra = Reloj::now();
    ConsultaDesde canario(ip_de(0, 0, 9), montaje.puerto(), montaje.huella(), 3000ms);
    const bool saludado = saludar_desde(canario).has_value();
    const auto tardo = std::chrono::duration_cast<std::chrono::milliseconds>(Reloj::now() - entra);
    const bool renueva = sigue_listado(montaje, relay, ip_de(39, 0), servidor, "Sala Canario");
    std::size_t abiertas = 0;
    for (const auto& cruda : crudas) {
      abiertas += sigue_abierta(cruda) ? 1 : 0;
    }
    MESSAGE(bloques << " bloques x " << por_bloque << ": " << crudas.size() << " TCP y " << sin_hola.size()
                    << " TLS sin hola; siguen abiertas " << abiertas << "; el canario entro en " << tardo.count()
                    << " ms; no_es_tls " << montaje.registro.veces(dir::EventoDirectorio::no_es_tls) << ", bloqueada "
                    << montaje.registro.veces(dir::EventoDirectorio::bloqueada) << "; "
                    << std::chrono::duration_cast<std::chrono::milliseconds>(Reloj::now() - lleno).count()
                    << " ms desde que se lleno");
    CHECK(saludado);
    CHECK(tardo <= 3s);
    CHECK(renueva);
    CHECK(sigue_abierta(reservada));
    if (!con_basura) {
      CHECK(montaje.registro.veces(dir::EventoDirectorio::no_es_tls) == no_es_tls_antes);
      CHECK(montaje.registro.veces(dir::EventoDirectorio::bloqueada) == 0);
    }
  };
  tanda(16, 16, true);
  tanda(256, 1, false);
}

TEST_CASE("estres: directorio UDP en masa no amplifica" * doctest::skip()) {
  MontajeDeEstres montaje(opciones_de_estres());
  Vueltas vueltas(montaje.directorio);
  std::vector<red::Socket> sockets;
  for (unsigned c = 0; c < 64; ++c) {
    sockets.push_back(red::abrir_udp(ip_de(70, c)));
    REQUIRE(sockets.back().valido());
  }
  std::mt19937_64 azar(0x77);
  std::array<std::uint8_t, 2048> buffer{};
  long long enviados = 0;
  long long bytes_enviados = 0;
  long long recibidos = 0;
  long long bytes_recibidos = 0;
  std::size_t mayor = 0;
  const auto drenar = [&] {
    for (const auto& socket : sockets) {
      while (const auto llego = red::recibir_de(socket, buffer)) {
        ++recibidos;
        bytes_recibidos += static_cast<long long>(llego->largo);
        mayor = std::max(mayor, llego->largo);
      }
    }
  };
  const red::Direccion destino{prueba::kLocal, montaje.puerto()};
  unsigned tipo = 0;
  for (const auto hasta = Reloj::now() + 4s; Reloj::now() < hasta;) {
    for (const auto& socket : sockets) {
      std::vector<std::uint8_t> datos(48);
      for (auto& byte : datos) {
        byte = static_cast<std::uint8_t>(azar());
      }
      datos[0] = static_cast<std::uint8_t>(tipo++);
      if (red::enviar_a(socket, destino, datos)) {
        ++enviados;
        bytes_enviados += static_cast<long long>(datos.size());
      }
    }
    drenar();
    std::this_thread::sleep_for(1ms);
  }
  std::this_thread::sleep_for(300ms);
  drenar();
  ConsultaDesde canario(ip_de(38, 0), montaje.puerto(), montaje.huella(), 3000ms);
  const bool saludado = saludar_desde(canario).has_value();
  MESSAGE("UDP al directorio: " << enviados << " paquetes (" << bytes_enviados << " B), volvieron " << recibidos << " ("
                                << bytes_recibidos << " B, el mayor " << mayor << " B)");
  CHECK(bytes_recibidos <= bytes_enviados);
  CHECK(mayor <= 48);
  CHECK(saludado);
}

TEST_CASE("estres: directorio comprobaciones en masa no bloquean al directorio en el servidor" * doctest::skip()) {
  MESSAGE("VENTRIK_PENDIENTE fila 10 de 7.7: necesita el servidor canario real (arnes A + C)");
}

TEST_CASE("estres: servidor pings publicos de IP falsas no amplifican" * doctest::skip()) {
  MESSAGE("VENTRIK_PENDIENTE fila 12 de 7.7: necesita el servidor canario real (arnes C)");
}

TEST_CASE("estres: directorio en proceso aparte aguanta la mezcla" * doctest::skip()) {
  MESSAGE("VENTRIK_PENDIENTE fila 13 de 7.7: necesita el directorio como .exe aparte (arnes B)");
}
