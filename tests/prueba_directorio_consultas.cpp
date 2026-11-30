#include <array>
#include <chrono>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "common/cifrado/clave.h"
#include "common/protocol/pedidos.h"
#include "common/protocol/relay.h"
#include "common/textos.h"
#include "common/version.h"
#include "directorio_fichas_de_prueba.h"
#include "directorio_mensajes_de_prueba.h"
#include "directory/base_directorio.h"
#include "directory/consultas_directorio.h"
#include <doctest/doctest.h>

using namespace ventrik;
using namespace ventrik::directorio;
using directorio_de_prueba::anotada_directa;
using directorio_de_prueba::cuerpo_de;
using directorio_de_prueba::huella_de;
using directorio_de_prueba::ip;
using std::chrono::seconds;

namespace {
constexpr std::uint64_t kMs = 1700000000000ULL;

struct Montaje {
  OpcionesDirectorio opciones;
  Instante arranque = Reloj::now();
  Instante ahora = arranque + seconds(400);
  Huella huella = huella_de(1);
  DondeEstoy donde;
  Libro libro{opciones, arranque};
  TopesDeLista listas{opciones, arranque};
  TopesDeConsultas consultas{opciones};
  relay::PruebasDePuerto pruebas{opciones.pruebas, arranque};
  std::unique_ptr<BaseDirectorio> base = BaseDirectorio::abrir(L"");
  RegistroDelDirectorio registro{elegir_idioma("es"), [](const std::string&) {}};
  servidor::Proteccion proteccion{opciones.proteccion};
  ContextoDirectorio contexto{opciones, huella, libro, listas, consultas, pruebas, base.get(), registro, proteccion, donde, kMs, false};
};

std::vector<protocolo::Marco> marcos_de(const ConsultaDirectorio& consulta) {
  protocolo::Ensamblador ensamblador;
  gsl::span<const std::uint8_t> datos = consulta.conexion.por_enviar();
  std::vector<protocolo::Marco> marcos;
  while (!datos.empty()) {
    auto marco = ensamblador.siguiente(datos);
    if (!marco) {
      break;
    }
    marcos.push_back(*marco);
  }
  return marcos;
}

std::uint16_t numero(protocolo::TipoMensaje tipo) {
  return static_cast<std::uint16_t>(tipo);
}

std::optional<protocolo::DirectorioNegado> negado_de(const ConsultaDirectorio& consulta) {
  const auto marcos = marcos_de(consulta);
  if (marcos.size() != 1 || marcos[0].tipo != numero(protocolo::TipoMensaje::directorio_negado)) {
    return std::nullopt;
  }
  return protocolo::leer_mensaje<protocolo::DirectorioNegado>(marcos[0].cuerpo);
}

protocolo::Marco marco_de(protocolo::TipoMensaje tipo, const std::vector<std::uint8_t>& cuerpo) {
  protocolo::Marco marco;
  marco.tipo = numero(tipo);
  marco.cuerpo = cuerpo;
  return marco;
}

protocolo::Marco hola_de(std::uint16_t minimo, std::uint16_t maximo) {
  return marco_de(protocolo::TipoMensaje::hola, cuerpo_de(protocolo::Hola{minimo, maximo, kVersionPrograma, 0}));
}

void saludada_desde(ConsultaDirectorio& consulta) {
  consulta.saludada = true;
  consulta.version = 12;
  for (std::size_t i = 0; i < consulta.desafio.size(); ++i) {
    consulta.desafio[i] = static_cast<std::uint8_t>(0x40 + i);
  }
}

protocolo::Marco baja_de(const cifrado::Clave& clave, const Montaje& montaje, const ConsultaDirectorio& consulta,
                         bool firma_buena = true) {
  protocolo::DirectorioBaja baja;
  baja.clave = clave.publica();
  const auto firma =
      clave.firmar(protocolo::lo_que_se_firma(protocolo::kEtiquetaBajaDirectorio, montaje.huella, consulta.desafio));
  REQUIRE(firma.has_value());
  baja.firma = *firma;
  if (!firma_buena) {
    baja.firma.front() = static_cast<std::uint8_t>(baja.firma.front() ^ 0xFF);
  }
  return marco_de(protocolo::TipoMensaje::directorio_baja, cuerpo_de(baja));
}

void anotar_en_el_libro(Montaje& montaje, const cifrado::Clave& clave) {
  protocolo::DirectorioAnotar pedido;
  pedido.clave = clave.publica();
  pedido.ficha = anotada_directa();
  const auto origen = ip("203.0.113.9:50000");
  const auto eleccion = elegir_camino(pedido.ficha, origen, montaje.donde);
  REQUIRE_FALSE(eleccion.negativa.has_value());
  const auto huella = cifrado::huella_de_publica(clave.publica());
  REQUIRE(huella.has_value());
  montaje.libro.anotar(pedido, huella->bytes(), origen, 12, eleccion, montaje.ahora);
  REQUIRE(montaje.libro.cuantas() == 1);
}
}

TEST_CASE("HolaConProtocolo11Rechazo") {
  Montaje montaje;
  ConsultaDirectorio consulta(1, ip("203.0.113.9:50000"));
  atender(consulta, hola_de(11, 11), montaje.contexto, montaje.ahora);
  const auto marcos = marcos_de(consulta);
  REQUIRE(marcos.size() == 1);
  CHECK(marcos[0].tipo == numero(protocolo::TipoMensaje::rechazo));
  CHECK(consulta.conexion.despedida());
  CHECK_FALSE(consulta.saludada);
  CHECK(consulta.version == 0);
}

TEST_CASE("BienvenidaYDesafio") {
  Montaje montaje;
  ConsultaDirectorio consulta(1, ip("203.0.113.9:50000"));
  atender(consulta, hola_de(12, 12), montaje.contexto, montaje.ahora);
  const auto marcos = marcos_de(consulta);
  REQUIRE(marcos.size() == 2);
  CHECK(marcos[0].tipo == numero(protocolo::TipoMensaje::bienvenida));
  CHECK(marcos[1].tipo == numero(protocolo::TipoMensaje::relay_desafio));
  const auto desafio = protocolo::leer_mensaje<protocolo::RelayDesafio>(marcos[1].cuerpo);
  REQUIRE(desafio.has_value());
  CHECK(desafio->dificultad == montaje.libro.dificultad(montaje.ahora));
  CHECK(desafio->desafio == consulta.desafio);
  CHECK(consulta.dificultad == desafio->dificultad);
  CHECK(consulta.saludada);
  CHECK(consulta.version == 12);
  CHECK_FALSE(consulta.conexion.despedida());
  CHECK(consulta.conexion.limite() == montaje.ahora + montaje.opciones.plazo_de_tarea);
  std::array<std::uint8_t, protocolo::kBytesDesafioRelay> ceros{};
  CHECK(consulta.desafio != ceros);
}

TEST_CASE("SinSaludoSoloHola") {
  Montaje montaje;
  ConsultaDirectorio consulta(1, ip("203.0.113.9:50000"));
  protocolo::Ping ping;
  ping.marca = 5;
  atender(consulta, marco_de(protocolo::TipoMensaje::ping, cuerpo_de(ping)), montaje.contexto, montaje.ahora);
  CHECK(consulta.conexion.cortada());
  CHECK_FALSE(consulta.saludada);
}

TEST_CASE("PingDevuelvePong") {
  Montaje montaje;
  ConsultaDirectorio consulta(1, ip("203.0.113.9:50000"));
  saludada_desde(consulta);
  protocolo::Ping ping;
  ping.marca = 77;
  atender(consulta, marco_de(protocolo::TipoMensaje::ping, cuerpo_de(ping)), montaje.contexto, montaje.ahora);
  const auto marcos = marcos_de(consulta);
  REQUIRE(marcos.size() == 1);
  CHECK(marcos[0].tipo == numero(protocolo::TipoMensaje::pong));
  const auto pong = protocolo::leer_mensaje<protocolo::Pong>(marcos[0].cuerpo);
  REQUIRE(pong.has_value());
  CHECK(pong->marca == 77);
  CHECK_FALSE(consulta.conexion.cortada());
  CHECK_FALSE(consulta.conexion.despedida());
  CHECK(consulta.tarea == Tarea::ninguna);
}

TEST_CASE("DosTareasCorta") {
  const auto clave = cifrado::Clave::crear_nueva();
  REQUIRE(clave.has_value());
  Montaje montaje;
  ConsultaDirectorio consulta(1, ip("203.0.113.9:50000"));
  saludada_desde(consulta);
  protocolo::DirectorioPedirLista pedido;
  atender(consulta, marco_de(protocolo::TipoMensaje::directorio_pedir_lista, cuerpo_de(pedido)), montaje.contexto,
          montaje.arranque + seconds(10));
  CHECK(consulta.tarea == Tarea::lista);
  CHECK_FALSE(consulta.conexion.cortada());
  atender(consulta, baja_de(*clave, montaje, consulta), montaje.contexto, montaje.arranque + seconds(11));
  CHECK(consulta.conexion.cortada());
}

TEST_CASE("MensajeDelDirectorioCorta") {
  Montaje montaje;
  ConsultaDirectorio del_directorio(1, ip("203.0.113.9:50000"));
  saludada_desde(del_directorio);
  atender(del_directorio, marco_de(protocolo::TipoMensaje::directorio_anotado, {1, 2, 3}), montaje.contexto, montaje.ahora);
  CHECK(del_directorio.conexion.cortada());
  ConsultaDirectorio probar_sin_pedir(1, ip("203.0.113.10:50000"));
  saludada_desde(probar_sin_pedir);
  atender(probar_sin_pedir, marco_de(protocolo::TipoMensaje::relay_probar, {1, 2, 3}), montaje.contexto, montaje.ahora);
  CHECK(probar_sin_pedir.conexion.cortada());
}

TEST_CASE("BajaFirmadaSaca") {
  const auto clave = cifrado::Clave::crear_nueva();
  REQUIRE(clave.has_value());
  Montaje montaje;
  anotar_en_el_libro(montaje, *clave);
  ConsultaDirectorio consulta(1, ip("203.0.113.9:50000"));
  saludada_desde(consulta);
  atender(consulta, baja_de(*clave, montaje, consulta), montaje.contexto, montaje.ahora);
  const auto marcos = marcos_de(consulta);
  REQUIRE(marcos.size() == 1);
  CHECK(marcos[0].tipo == numero(protocolo::TipoMensaje::directorio_anotado));
  const auto anotado = protocolo::leer_mensaje<protocolo::DirectorioAnotado>(marcos[0].cuerpo);
  REQUIRE(anotado.has_value());
  CHECK(anotado->estado == protocolo::EstadoDeAnotacion::dado_de_baja);
  CHECK(consulta.tarea == Tarea::baja);
  CHECK(consulta.conexion.despedida());
  CHECK(montaje.libro.cuantas() == 0);
}

TEST_CASE("BajaDeOtraNoEsta") {
  const auto clave = cifrado::Clave::crear_nueva();
  const auto otra = cifrado::Clave::crear_nueva();
  REQUIRE(clave.has_value());
  REQUIRE(otra.has_value());
  Montaje montaje;
  anotar_en_el_libro(montaje, *clave);
  ConsultaDirectorio consulta(1, ip("203.0.113.9:50000"));
  saludada_desde(consulta);
  atender(consulta, baja_de(*otra, montaje, consulta), montaje.contexto, montaje.ahora);
  const auto negado = negado_de(consulta);
  REQUIRE(negado.has_value());
  CHECK(negado->pedido == protocolo::TipoMensaje::directorio_baja);
  CHECK(negado->motivo == protocolo::MotivoDirectorio::no_esta);
  CHECK(consulta.conexion.despedida());
  CHECK(montaje.libro.cuantas() == 1);
}

TEST_CASE("BajaConFirmaMalaCuentaFalla") {
  const auto clave = cifrado::Clave::crear_nueva();
  REQUIRE(clave.has_value());
  Montaje montaje;
  anotar_en_el_libro(montaje, *clave);
  ConsultaDirectorio consulta(1, ip("203.0.113.9:50000"));
  saludada_desde(consulta);
  atender(consulta, baja_de(*clave, montaje, consulta, false), montaje.contexto, montaje.ahora);
  const auto negado = negado_de(consulta);
  REQUIRE(negado.has_value());
  CHECK(negado->motivo == protocolo::MotivoDirectorio::firma_invalida);
  CHECK(montaje.registro.veces(EventoDirectorio::firma_invalida) == 1);
  CHECK(montaje.libro.cuantas() == 1);
}

TEST_CASE("PedidoDeReporteNoPermitido") {
  Montaje montaje;
  const protocolo::TipoMensaje tipos[] = {protocolo::TipoMensaje::directorio_mandar_reporte,
                                          protocolo::TipoMensaje::directorio_consultar_reportes};
  for (const auto tipo : tipos) {
    ConsultaDirectorio consulta(1, ip("203.0.113.9:50000"));
    saludada_desde(consulta);
    atender(consulta, marco_de(tipo, {1, 2, 3}), montaje.contexto, montaje.ahora);
    const auto negado = negado_de(consulta);
    REQUIRE(negado.has_value());
    CHECK(negado->pedido == tipo);
    CHECK(negado->motivo == protocolo::MotivoDirectorio::no_permitido);
    CHECK(consulta.conexion.despedida());
    CHECK_FALSE(consulta.conexion.cortada());
  }
}

TEST_CASE("FallasDesdeLaPropiaRedNoBloquean") {
  const auto clave = cifrado::Clave::crear_nueva();
  REQUIRE(clave.has_value());
  Montaje montaje;
  for (int vez = 0; vez < 20; ++vez) {
    ConsultaDirectorio consulta(1, ip("127.0.0.1:50000"));
    saludada_desde(consulta);
    atender(consulta, baja_de(*clave, montaje, consulta, false), montaje.contexto,
            montaje.ahora + std::chrono::milliseconds(vez));
    REQUIRE(negado_de(consulta).has_value());
  }
  CHECK(montaje.registro.veces(EventoDirectorio::firma_invalida) == 20);
  CHECK(montaje.registro.veces(EventoDirectorio::bloqueada) == 0);
  for (int vez = 0; vez < 5; ++vez) {
    ConsultaDirectorio consulta(1, ip("203.0.113.9:50000"));
    saludada_desde(consulta);
    atender(consulta, baja_de(*clave, montaje, consulta, false), montaje.contexto,
            montaje.ahora + std::chrono::milliseconds(100 + vez));
  }
  CHECK(montaje.registro.veces(EventoDirectorio::bloqueada) >= 1);
}
