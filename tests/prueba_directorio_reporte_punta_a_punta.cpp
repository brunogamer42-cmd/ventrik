#include <ostream>
#include <array>
#include <chrono>
#include <cstdint>
#include <memory>
#include <string>

#include "common/protocol/directorio_reportes.h"
#include "common/textos.h"
#include "directorio_vuelta_de_prueba.h"
#include "directory/base_directorio.h"
#include "directory/directorio.h"
#include <doctest/doctest.h>

using namespace ventrik;
using namespace ventrik::directorio;

namespace {
constexpr std::uint64_t kAhoraMs = 1700000000000ULL;

struct DirectorioConBase {
  DirectorioConBase()
      : identidad(prueba::identidad_nueva()),
        base(BaseDirectorio::abrir(L"")),
        directorio(identidad, vuelta_de_prueba::opciones_de_prueba(), base.get(), registro,
                   vuelta_de_prueba::sin_nombres, vuelta_de_prueba::sin_redes) {
    REQUIRE(base != nullptr);
    REQUIRE(directorio.escuchar());
  }
  DirectorioConBase(const DirectorioConBase&) = delete;
  DirectorioConBase& operator=(const DirectorioConBase&) = delete;
  cifrado::IdentidadServidor identidad;
  std::unique_ptr<BaseDirectorio> base;
  RegistroDelDirectorio registro{elegir_idioma("es"), [](const std::string&) {}};
  Directorio directorio;
};

SecretoDeReporte secreto_de(std::uint8_t semilla) {
  SecretoDeReporte secreto{};
  for (std::size_t i = 0; i < secreto.size(); ++i) {
    secreto[i] = static_cast<std::uint8_t>(semilla + i);
  }
  return secreto;
}
}

TEST_CASE("ReporteDePuntaAPunta") {
  DirectorioConBase montaje;
  const auto puerto = montaje.directorio.puerto();
  const auto huella = montaje.directorio.huella();
  const auto secreto = secreto_de(9);

  auto bombeo = std::make_unique<vuelta_de_prueba::Bombeo<false>>(montaje.directorio);
  {
    prueba::ConsultaDePrueba consulta(puerto, huella);
    const auto desafio = vuelta_de_prueba::saludar(consulta);
    CHECK(desafio.dificultad == 0);
    protocolo::DirectorioMandarReporte reporte;
    reporte.secreto = secreto;
    reporte.tipo = protocolo::TipoDeReporte::algo_anda_mal;
    reporte.texto = "No arranca la sala";
    reporte.contacto = "ana@correo.com";
    consulta.mandar(reporte);
    const auto recibido = consulta.esperar<protocolo::DirectorioReporteRecibido>();
    REQUIRE(recibido.has_value());
    CHECK(recibido->numero == 1);
  }
  {
    prueba::ConsultaDePrueba consulta(puerto, huella);
    vuelta_de_prueba::saludar(consulta);
    protocolo::DirectorioConsultarReportes pedido;
    pedido.secretos.push_back(secreto);
    consulta.mandar(pedido);
    const auto estados = consulta.esperar<protocolo::DirectorioEstadoDeReportes>();
    REQUIRE(estados.has_value());
    REQUIRE(estados->reportes.size() == 1);
    CHECK(estados->reportes[0].numero == 1);
    CHECK(estados->reportes[0].estado == protocolo::EstadoDeReporte::nuevo);
  }

  bombeo.reset();
  const auto fila = montaje.base->reporte(1);
  REQUIRE(fila.has_value());
  CHECK(fila->reporte.texto == "No arranca la sala");
  CHECK(fila->reporte.contacto == "ana@correo.com");
  CHECK(montaje.base->marcar_reportes(1, 1, protocolo::EstadoDeReporte::resuelto, kAhoraMs) == 1);

  bombeo = std::make_unique<vuelta_de_prueba::Bombeo<false>>(montaje.directorio);
  {
    prueba::ConsultaDePrueba consulta(puerto, huella);
    vuelta_de_prueba::saludar(consulta);
    protocolo::DirectorioConsultarReportes pedido;
    pedido.secretos.push_back(secreto);
    consulta.mandar(pedido);
    const auto estados = consulta.esperar<protocolo::DirectorioEstadoDeReportes>();
    REQUIRE(estados.has_value());
    REQUIRE(estados->reportes.size() == 1);
    CHECK(estados->reportes[0].estado == protocolo::EstadoDeReporte::resuelto);
  }
  bombeo.reset();
}
