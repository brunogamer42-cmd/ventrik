#include <ostream>
#include <array>
#include <chrono>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "common/protocol/pedidos.h"
#include "common/protocol/relay.h"
#include "common/textos.h"
#include "directorio_mensajes_de_prueba.h"
#include "directorio_vuelta_de_prueba.h"
#include "directory/base_directorio.h"
#include "directory/buzon.h"
#include "directory/consultas_directorio.h"
#include <doctest/doctest.h>

using namespace ventrik;
using namespace ventrik::directorio;
using directorio_de_prueba::cuerpo_de;
using directorio_de_prueba::huella_de;
using directorio_de_prueba::ip;
using std::chrono::seconds;

namespace {
constexpr std::uint64_t kMs = 1700000000000ULL;
constexpr const char* kOrigen = "203.0.113.9:50000";

struct MontajeConBuzon {
  explicit MontajeConBuzon(bool con_buzon) : buzon(con_buzon ? std::make_unique<Buzon>(opciones) : nullptr) {}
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
  std::unique_ptr<Buzon> buzon;
  ContextoDirectorio contexto{opciones, huella, libro, listas, consultas, pruebas, base.get(), registro, proteccion, donde, kMs, false, buzon.get()};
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

protocolo::Marco marco_de(protocolo::TipoMensaje tipo, const std::vector<std::uint8_t>& cuerpo) {
  protocolo::Marco marco;
  marco.tipo = numero(tipo);
  marco.cuerpo = cuerpo;
  return marco;
}

void saludada_desde(ConsultaDirectorio& consulta) {
  consulta.saludada = true;
  consulta.version = 12;
  consulta.dificultad = 0;
  for (std::size_t i = 0; i < consulta.desafio.size(); ++i) {
    consulta.desafio[i] = static_cast<std::uint8_t>(0x40 + i);
  }
}

std::optional<protocolo::DirectorioNegado> negado_de(const ConsultaDirectorio& consulta) {
  const auto marcos = marcos_de(consulta);
  if (marcos.size() != 1 || marcos[0].tipo != numero(protocolo::TipoMensaje::directorio_negado)) {
    return std::nullopt;
  }
  return protocolo::leer_mensaje<protocolo::DirectorioNegado>(marcos[0].cuerpo);
}

std::optional<std::uint32_t> recibido_de(const ConsultaDirectorio& consulta) {
  const auto marcos = marcos_de(consulta);
  if (marcos.size() != 1 || marcos[0].tipo != numero(protocolo::TipoMensaje::directorio_reporte_recibido)) {
    return std::nullopt;
  }
  const auto mensaje = protocolo::leer_mensaje<protocolo::DirectorioReporteRecibido>(marcos[0].cuerpo);
  if (!mensaje) {
    return std::nullopt;
  }
  return mensaje->numero;
}

protocolo::DirectorioMandarReporte reporte_de(std::uint8_t semilla) {
  protocolo::DirectorioMandarReporte reporte;
  for (std::size_t i = 0; i < reporte.secreto.size(); ++i) {
    reporte.secreto[i] = static_cast<std::uint8_t>(semilla + i);
  }
  reporte.tipo = protocolo::TipoDeReporte::algo_anda_mal;
  reporte.texto = "Se cierra al abrir la sala";
  return reporte;
}

protocolo::DirectorioConsultarReportes consulta_de(std::uint8_t semilla) {
  protocolo::DirectorioConsultarReportes pedido;
  SecretoDeReporte secreto{};
  for (std::size_t i = 0; i < secreto.size(); ++i) {
    secreto[i] = static_cast<std::uint8_t>(semilla + i);
  }
  pedido.secretos.push_back(secreto);
  return pedido;
}

struct ReporteGigante {
  static constexpr protocolo::TipoMensaje kTipo = protocolo::TipoMensaje::directorio_mandar_reporte;
  std::size_t bytes = 0;
};

void escribir(protocolo::Escritor& escritor, const ReporteGigante& mensaje) {
  const std::vector<std::uint8_t> relleno(mensaje.bytes, 0x41);
  escritor.escribir_bytes(relleno);
}
}

TEST_CASE("ReporteSinBuzonEsNoPermitido") {
  MontajeConBuzon montaje(false);
  const protocolo::TipoMensaje tipos[] = {protocolo::TipoMensaje::directorio_mandar_reporte,
                                          protocolo::TipoMensaje::directorio_consultar_reportes};
  for (const auto tipo : tipos) {
    ConsultaDirectorio consulta(1, ip(kOrigen));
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

TEST_CASE("ReporteConBuzonLlegaPorAtender") {
  MontajeConBuzon montaje(true);
  ConsultaDirectorio consulta(1, ip(kOrigen));
  saludada_desde(consulta);
  atender(consulta, marco_de(protocolo::TipoMensaje::directorio_mandar_reporte, cuerpo_de(reporte_de(1))),
          montaje.contexto, montaje.ahora);
  CHECK(recibido_de(consulta) == std::optional<std::uint32_t>(1));
  CHECK(consulta.conexion.despedida());
  CHECK_FALSE(consulta.conexion.cortada());
  CHECK(montaje.base->reportes_abiertos() == 1);

  ConsultaDirectorio otra(1, ip(kOrigen));
  saludada_desde(otra);
  atender(otra, marco_de(protocolo::TipoMensaje::directorio_consultar_reportes, cuerpo_de(consulta_de(1))),
          montaje.contexto, montaje.ahora);
  const auto marcos = marcos_de(otra);
  REQUIRE(marcos.size() == 1);
  CHECK(marcos[0].tipo == numero(protocolo::TipoMensaje::directorio_estado_de_reportes));
  CHECK_FALSE(otra.conexion.cortada());
}

TEST_CASE("DosTareasEnUnaConexionCorta") {
  MontajeConBuzon montaje(true);
  {
    ConsultaDirectorio consulta(1, ip(kOrigen));
    saludada_desde(consulta);
    atender(consulta, marco_de(protocolo::TipoMensaje::directorio_mandar_reporte, cuerpo_de(reporte_de(1))),
            montaje.contexto, montaje.ahora);
    REQUIRE(recibido_de(consulta).has_value());
    CHECK_FALSE(consulta.conexion.cortada());
    atender(consulta, marco_de(protocolo::TipoMensaje::directorio_mandar_reporte, cuerpo_de(reporte_de(2))),
            montaje.contexto, montaje.ahora);
    CHECK(consulta.conexion.cortada());
  }
  {
    ConsultaDirectorio consulta(1, ip(kOrigen));
    saludada_desde(consulta);
    atender(consulta, marco_de(protocolo::TipoMensaje::directorio_mandar_reporte, cuerpo_de(reporte_de(3))),
            montaje.contexto, montaje.ahora);
    REQUIRE(recibido_de(consulta).has_value());
    atender(consulta, marco_de(protocolo::TipoMensaje::directorio_consultar_reportes, cuerpo_de(consulta_de(3))),
            montaje.contexto, montaje.ahora);
    CHECK(consulta.conexion.cortada());
  }
  CHECK(montaje.base->reportes_abiertos() == 2);
}

TEST_CASE("ReporteMasGrandeQueElTopeCorta") {
  vuelta_de_prueba::Montaje montaje;
  const auto puerto = montaje.directorio.puerto();
  const auto huella = montaje.directorio.huella();
  vuelta_de_prueba::Bombeo<false> bombeo(montaje.directorio);
  {
    prueba::ConsultaDePrueba consulta(puerto, huella);
    vuelta_de_prueba::saludar(consulta);
    ReporteGigante grande;
    grande.bytes = protocolo::kMaximoBytesReporte + 100;
    static_cast<void>(consulta.intentar(grande));
    CHECK_FALSE(consulta.esperar<protocolo::DirectorioNegado>(seconds(5)).has_value());
  }
  {
    prueba::ConsultaDePrueba consulta(puerto, huella);
    vuelta_de_prueba::saludar(consulta);
    ReporteGigante mediano;
    mediano.bytes = 30000;
    consulta.mandar(mediano);
    const auto negado = consulta.esperar<protocolo::DirectorioNegado>(seconds(5));
    REQUIRE(negado.has_value());
    CHECK(negado->motivo == protocolo::MotivoDirectorio::no_permitido);
  }
}
