#include <cstdint>
#include <string>
#include <type_traits>

#include "common/protocol/directorio.h"
#include <doctest/doctest.h>

using namespace ventrik::protocolo;

static_assert(std::is_same<std::underlying_type<Categoria>::type, std::uint8_t>::value, "u8");
static_assert(std::is_same<std::underlying_type<MotivoDirectorio>::type, std::uint8_t>::value, "u8");
static_assert(kMaximoBytesFicha <= 4096 && kMaximoBytesParte < 65536, "topes");

TEST_CASE("DirectorioCabConstantesDelContrato") {
  CHECK(std::string(kEtiquetaDirectorio) == "ventrik directorio v1");
  CHECK(std::string(kEtiquetaBajaDirectorio) == "ventrik directorio baja v1");
  CHECK(std::string(kEtiquetaComprobacion) == "ventrik comprobar v1");
  CHECK(kProtocoloMinimoDelDirectorio == 12);
  CHECK(kMaximoFichas == 2000);
  CHECK(kMaximoBytesFicha == 4096);
  CHECK(kMaximoBytesDeLista == 1048576);
  CHECK(kMaximoBytesParte == 61440);
  CHECK(kMaximoPartes == 20);
  CHECK(kMaximoLetrasDescripcion == 140);
  CHECK(kMaximoBytesDescripcion == 420);
  CHECK(kMaximoEtiquetas == 3);
  CHECK(kMaximoLetrasEtiqueta == 16);
  CHECK(kMaximoBytesEtiqueta == 48);
  CHECK(kMaximoCanalesEnFicha == 24);
  CHECK(kMaximoLetrasReglas == 300);
  CHECK(kMaximoBytesReglas == 900);
  CHECK(kMaximoDirectoriosAgregados == 8);
  CHECK(kSinMedir == 0xFFFF);
  CHECK(kMaximoMsAlRelay == 5000);
  CHECK(kMaximaDificultadAceptada == 20);
  CHECK(kMinimoSegundosRenovar == 60);
  CHECK(kMaximoSegundosRenovar == 300);
  CHECK(kMaximoSegundosDeEspera == 86400);
  CHECK(kBytesSecretoDeReporte == 32);
  CHECK(kMaximoBytesTextoDeReporte == 4000);
  CHECK(kMaximoBytesRegistro == 32768);
  CHECK(kMaximoLineasRegistro == 200);
  CHECK(kMaximoBytesContacto == 128);
  CHECK(kMaximoBytesDatoTecnico == 64);
  CHECK(kMaximoMemoriaMb == 16777216);
  CHECK(kMaximoReportesPorConsulta == 20);
  CHECK(kMaximoBytesReporte == 40960);
}

TEST_CASE("DirectorioCabEnumsDelContrato") {
  CHECK(static_cast<int>(Categoria::shooters) == 1);
  CHECK(static_cast<int>(Categoria::charla) == 5);
  CHECK(static_cast<int>(Categoria::musica) == 6);
  CHECK(static_cast<int>(EstadoDeAnotacion::listado) == 1);
  CHECK(static_cast<int>(EstadoDeAnotacion::pendiente) == 2);
  CHECK(static_cast<int>(EstadoDeAnotacion::dado_de_baja) == 3);
  CHECK(static_cast<int>(MotivoDirectorio::lleno) == 1);
  CHECK(static_cast<int>(MotivoDirectorio::prueba_de_trabajo) == 4);
  CHECK(static_cast<int>(MotivoDirectorio::imita_a_otro) == 7);
  CHECK(static_cast<int>(MotivoDirectorio::no_permitido) == 11);
  CHECK(static_cast<int>(MotivoDirectorio::demasiados_desde_tu_red) == 14);
  CHECK(kUltimoMotivoDirectorio == 14);
  CHECK(static_cast<int>(LadoDeDirectorio::directorio) == 0);
  CHECK(static_cast<int>(LadoDeDirectorio::cliente) == 1);
  CHECK(static_cast<int>(TipoDeReporte::algo_anda_mal) == 1);
  CHECK(static_cast<int>(TipoDeReporte::tengo_una_idea) == 2);
  CHECK(static_cast<int>(EstadoDeReporte::desconocido) == 0);
  CHECK(static_cast<int>(EstadoDeReporte::resuelto) == 3);
  CHECK(static_cast<int>(Compilacion::moderna) == 1);
  CHECK(static_cast<int>(Compilacion::clasica) == 2);
}
