#pragma once

#include <cstddef>
#include <cstdint>

namespace ventrik::protocolo {
constexpr char kEtiquetaDirectorio[] = "ventrik directorio v1";
constexpr char kEtiquetaBajaDirectorio[] = "ventrik directorio baja v1";
constexpr char kEtiquetaComprobacion[] = "ventrik comprobar v1";
constexpr std::uint16_t kProtocoloMinimoDelDirectorio = 12;
constexpr std::size_t kMaximoFichas = 2000;
constexpr std::size_t kMaximoBytesFicha = 4096;
constexpr std::size_t kMaximoBytesDeLista = 1048576;
constexpr std::size_t kMaximoBytesParte = 61440;
constexpr std::size_t kMaximoPartes = 20;
constexpr std::size_t kMaximoLetrasDescripcion = 140;
constexpr std::size_t kMaximoBytesDescripcion = 420;
constexpr std::size_t kMaximoEtiquetas = 3;
constexpr std::size_t kMaximoLetrasEtiqueta = 16;
constexpr std::size_t kMaximoBytesEtiqueta = 48;
constexpr std::size_t kMaximoCanalesEnFicha = 24;
constexpr std::size_t kMaximoLetrasReglas = 300;
constexpr std::size_t kMaximoBytesReglas = 900;
constexpr std::size_t kMaximoDirectoriosAgregados = 8;
constexpr std::uint16_t kSinMedir = 0xFFFF;
constexpr std::uint16_t kMaximoMsAlRelay = 5000;
constexpr std::uint8_t kMaximaDificultadAceptada = 20;
constexpr std::uint16_t kMinimoSegundosRenovar = 60;
constexpr std::uint16_t kMaximoSegundosRenovar = 300;
constexpr std::uint32_t kMaximoSegundosDeEspera = 86400;
constexpr std::size_t kBytesSecretoDeReporte = 32;
constexpr std::size_t kMaximoBytesTextoDeReporte = 4000;
constexpr std::size_t kMaximoBytesRegistro = 32768;
constexpr std::size_t kMaximoLineasRegistro = 200;
constexpr std::size_t kMaximoBytesContacto = 128;
constexpr std::size_t kMaximoBytesDatoTecnico = 64;
constexpr std::uint32_t kMaximoMemoriaMb = 16777216;
constexpr std::size_t kMaximoReportesPorConsulta = 20;
constexpr std::size_t kMaximoBytesReporte = 40960;

enum class Categoria : std::uint8_t { shooters = 1, mmo = 2, estrategia = 3, survival = 4, charla = 5, musica = 6 };
enum class EstadoDeAnotacion : std::uint8_t { listado = 1, pendiente = 2, dado_de_baja = 3 };
enum class MotivoDirectorio : std::uint8_t {
  lleno = 1,
  demasiado_rapido = 2,
  firma_invalida = 3,
  prueba_de_trabajo = 4,
  no_responde_directo = 5,
  no_responde_por_relay = 6,
  imita_a_otro = 7,
  nombre_de_fabrica = 8,
  ficha_invalida = 9,
  bloqueada = 10,
  no_permitido = 11,
  no_esta = 12,
  buzon_lleno = 13,
  demasiados_desde_tu_red = 14
};
constexpr std::uint8_t kUltimoMotivoDirectorio = 14;
enum class LadoDeDirectorio : std::uint8_t { directorio, cliente };
enum class TipoDeReporte : std::uint8_t { algo_anda_mal = 1, tengo_una_idea = 2 };
enum class EstadoDeReporte : std::uint8_t { desconocido = 0, nuevo = 1, visto = 2, resuelto = 3 };
enum class Compilacion : std::uint8_t { moderna = 1, clasica = 2 };
}
