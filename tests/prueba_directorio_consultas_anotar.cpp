#include <chrono>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>

#include "common/cifrado/clave.h"
#include "common/textos.h"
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
  Libro libro{opciones, arranque};
  TopesDeLista listas{opciones, arranque};
  TopesDeConsultas consultas{opciones};
  relay::PruebasDePuerto pruebas{opciones.pruebas, arranque};
  std::unique_ptr<BaseDirectorio> base = BaseDirectorio::abrir(L"");
  RegistroDelDirectorio registro{elegir_idioma("es"), [](const std::string&) {}};
  servidor::Proteccion proteccion{opciones.proteccion};
  DondeEstoy donde;
  ContextoDirectorio contexto{opciones, huella, libro, listas, consultas, pruebas, base.get(), registro, proteccion, donde, kMs, false};
};

std::optional<protocolo::Marco> primer_marco(const ConsultaDirectorio& consulta) {
  protocolo::Ensamblador ensamblador(kMaximoCuerpoDirectorio);
  gsl::span<const std::uint8_t> datos = consulta.conexion.por_enviar();
  return ensamblador.siguiente(datos);
}

std::optional<protocolo::DirectorioNegado> negado_de(const ConsultaDirectorio& consulta) {
  const auto marco = primer_marco(consulta);
  if (!marco || marco->tipo != static_cast<std::uint16_t>(protocolo::TipoMensaje::directorio_negado)) {
    return std::nullopt;
  }
  return protocolo::leer_mensaje<protocolo::DirectorioNegado>(marco->cuerpo);
}

std::optional<protocolo::DirectorioAnotado> anotado_de(const ConsultaDirectorio& consulta) {
  const auto marco = primer_marco(consulta);
  if (!marco || marco->tipo != static_cast<std::uint16_t>(protocolo::TipoMensaje::directorio_anotado)) {
    return std::nullopt;
  }
  return protocolo::leer_mensaje<protocolo::DirectorioAnotado>(marco->cuerpo);
}

void consulta_desde(ConsultaDirectorio& consulta, std::uint8_t dificultad = 0) {
  consulta.saludada = true;
  consulta.version = 12;
  consulta.tarea = Tarea::anotar;
  consulta.dificultad = dificultad;
  for (std::size_t i = 0; i < consulta.desafio.size(); ++i) {
    consulta.desafio[i] = static_cast<std::uint8_t>(0x40 + i);
  }
}

protocolo::Marco pedido_de_anotar(const cifrado::Clave& clave, const Montaje& montaje, const ConsultaDirectorio& consulta,
                                  const protocolo::FichaAnotada& ficha, bool firma_buena = true) {
  protocolo::DirectorioAnotar mensaje;
  mensaje.clave = clave.publica();
  const auto firma = clave.firmar(protocolo::lo_que_se_firma(protocolo::kEtiquetaDirectorio, montaje.huella, consulta.desafio));
  REQUIRE(firma.has_value());
  mensaje.firma = *firma;
  if (!firma_buena) {
    mensaje.firma.front() = static_cast<std::uint8_t>(mensaje.firma.front() ^ 0xFF);
  }
  mensaje.ficha = ficha;
  protocolo::Marco marco;
  marco.tipo = static_cast<std::uint16_t>(protocolo::TipoMensaje::directorio_anotar);
  marco.cuerpo = cuerpo_de(mensaje);
  return marco;
}
}

TEST_CASE("AnotarConFirmaMalaCuentaFalla") {
  const auto clave = cifrado::Clave::crear_nueva();
  REQUIRE(clave.has_value());
  Montaje montaje;
  for (int vez = 1; vez <= 5; ++vez) {
    ConsultaDirectorio consulta(1, ip("203.0.113.9:50000"));
    consulta_desde(consulta);
    const auto marco = pedido_de_anotar(*clave, montaje, consulta, anotada_directa(), false);
    anotar(consulta, marco, montaje.contexto, montaje.ahora + std::chrono::milliseconds(vez));
    const auto negado = negado_de(consulta);
    REQUIRE(negado.has_value());
    CHECK(negado->pedido == protocolo::TipoMensaje::directorio_anotar);
    CHECK(negado->motivo == protocolo::MotivoDirectorio::firma_invalida);
    CHECK(consulta.conexion.despedida());
    CHECK(montaje.registro.veces(EventoDirectorio::firma_invalida) == static_cast<std::size_t>(vez));
    CHECK(montaje.registro.veces(EventoDirectorio::bloqueada) == (vez < 5 ? 0u : 1u));
  }
  CHECK(montaje.libro.cuantas() == 0);
}

TEST_CASE("AnotarSinPruebaConDificultadNiega") {
  const auto clave = cifrado::Clave::crear_nueva();
  REQUIRE(clave.has_value());
  Montaje montaje;
  ConsultaDirectorio consulta(1, ip("203.0.113.9:50000"));
  consulta_desde(consulta, 20);
  const auto marco = pedido_de_anotar(*clave, montaje, consulta, anotada_directa());
  anotar(consulta, marco, montaje.contexto, montaje.ahora);
  const auto negado = negado_de(consulta);
  REQUIRE(negado.has_value());
  CHECK(negado->motivo == protocolo::MotivoDirectorio::prueba_de_trabajo);
  CHECK(montaje.registro.veces(EventoDirectorio::prueba_de_trabajo_mala) == 1);
  CHECK(montaje.libro.cuantas() == 0);
}

TEST_CASE("NombreDeFabricaNiega") {
  const auto clave = cifrado::Clave::crear_nueva();
  REQUIRE(clave.has_value());
  Montaje montaje;
  ConsultaDirectorio consulta(1, ip("203.0.113.9:50000"));
  consulta_desde(consulta);
  auto ficha = anotada_directa();
  ficha.ficha.nombre = "MI SERVIDOR";
  const auto marco = pedido_de_anotar(*clave, montaje, consulta, ficha);
  anotar(consulta, marco, montaje.contexto, montaje.ahora);
  const auto negado = negado_de(consulta);
  REQUIRE(negado.has_value());
  CHECK(negado->motivo == protocolo::MotivoDirectorio::nombre_de_fabrica);
  CHECK(montaje.registro.veces(EventoDirectorio::nombre_de_fabrica) == 1);
  CHECK(montaje.libro.cuantas() == 0);
}

TEST_CASE("ImitacionNiega") {
  const auto clave = cifrado::Clave::crear_nueva();
  REQUIRE(clave.has_value());
  Montaje montaje;
  REQUIRE(montaje.base.get() != nullptr);
  const std::vector<NombreConocido> conocidos = {NombreConocido{"Escuadron Alfa", huella_de(50)}};
  REQUIRE(montaje.base->anotar_nombres(conocidos, kMs));
  ConsultaDirectorio consulta(1, ip("203.0.113.9:50000"));
  consulta_desde(consulta);
  const auto marco = pedido_de_anotar(*clave, montaje, consulta, anotada_directa());
  anotar(consulta, marco, montaje.contexto, montaje.ahora);
  const auto negado = negado_de(consulta);
  REQUIRE(negado.has_value());
  CHECK(negado->motivo == protocolo::MotivoDirectorio::imita_a_otro);
  CHECK(montaje.registro.veces(EventoDirectorio::imita_a_otro) == 1);
  CHECK(montaje.libro.cuantas() == 0);
}

TEST_CASE("PrivadaDesconocidaPideRedes") {
  const auto clave = cifrado::Clave::crear_nueva();
  REQUIRE(clave.has_value());
  Montaje montaje;
  ConsultaDirectorio consulta(1, ip("192.168.77.5:50000"));
  consulta_desde(consulta);
  const auto marco = pedido_de_anotar(*clave, montaje, consulta, anotada_directa());
  CHECK_FALSE(montaje.contexto.pedir_redes);
  anotar(consulta, marco, montaje.contexto, montaje.ahora);
  const auto negado = negado_de(consulta);
  REQUIRE(negado.has_value());
  CHECK(negado->motivo == protocolo::MotivoDirectorio::no_permitido);
  CHECK(negado->segundos_de_espera == 60);
  CHECK(montaje.contexto.pedir_redes);
  CHECK(montaje.libro.cuantas() == 0);
}

TEST_CASE("AnotarNuevaQuedaPendiente") {
  const auto clave = cifrado::Clave::crear_nueva();
  REQUIRE(clave.has_value());
  Montaje montaje;
  ConsultaDirectorio consulta(1, ip("203.0.113.9:50000"));
  consulta_desde(consulta);
  const auto marco = pedido_de_anotar(*clave, montaje, consulta, anotada_directa());
  anotar(consulta, marco, montaje.contexto, montaje.ahora);
  const auto anotado = anotado_de(consulta);
  REQUIRE(anotado.has_value());
  CHECK(anotado->estado == protocolo::EstadoDeAnotacion::pendiente);
  CHECK(consulta.conexion.despedida());
  CHECK(montaje.libro.cuantas() == 1);
  CHECK(montaje.registro.veces(EventoDirectorio::anotado) == 1);
}

TEST_CASE("ImitacionDeUnaRenovacionLaDaDeBaja") {
  const auto clave = cifrado::Clave::crear_nueva();
  REQUIRE(clave.has_value());
  Montaje montaje;
  {
    ConsultaDirectorio primera(1, ip("203.0.113.9:50000"));
    consulta_desde(primera);
    anotar(primera, pedido_de_anotar(*clave, montaje, primera, anotada_directa()), montaje.contexto, montaje.ahora);
    REQUIRE(anotado_de(primera).has_value());
  }
  REQUIRE(montaje.libro.cuantas() == 1);
  const std::vector<NombreConocido> conocidos = {NombreConocido{"Escuadron Alfa", huella_de(50)}};
  REQUIRE(montaje.base->anotar_nombres(conocidos, kMs));
  ConsultaDirectorio segunda(1, ip("203.0.113.9:50001"));
  consulta_desde(segunda);
  anotar(segunda, pedido_de_anotar(*clave, montaje, segunda, anotada_directa()), montaje.contexto, montaje.ahora + seconds(1));
  const auto negado = negado_de(segunda);
  REQUIRE(negado.has_value());
  CHECK(negado->motivo == protocolo::MotivoDirectorio::imita_a_otro);
  CHECK(montaje.libro.cuantas() == 0);
}
