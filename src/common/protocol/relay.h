#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include <gsl/gsl>

#include "common/cifrado/huella.h"
#include "common/protocol/caminos.h"
#include "common/protocol/pedidos.h"

namespace ventrik::protocolo {
constexpr std::uint8_t kPrimerByteTls = 0x16;
constexpr std::uint8_t kSaludoPuente = 0xB1;
constexpr std::uint8_t kSaludoDatos = 0xB2;
constexpr std::uint8_t kSaludoPrueba = 0xB3;
constexpr std::uint8_t kSaludoComprobacion = 0xB4;
constexpr std::uint8_t kVersionSaludo = 1;
constexpr std::size_t kBytesSaludoBinario = 34;
constexpr std::size_t kBytesValorDeSaludo = 32;

enum class ClaseDeSaludo : std::uint8_t { tls, puente, datos, prueba, invalido, comprobacion };

struct SaludoBinario {
  ClaseDeSaludo clase = ClaseDeSaludo::invalido;
  std::array<std::uint8_t, kBytesValorDeSaludo> valor{};
};

ClaseDeSaludo clase_de_saludo(std::uint8_t primer_byte);
std::array<std::uint8_t, kBytesSaludoBinario> armar_saludo(const SaludoBinario& saludo);
std::optional<SaludoBinario> leer_saludo(gsl::span<const std::uint8_t> datos);

constexpr std::size_t kBytesNumeroDeVoz = 8;
constexpr std::uint64_t kSinNumero = 0;

struct DatagramaConNumero {
  std::uint64_t numero = 0;
  gsl::span<const std::uint8_t> resto;
};

std::optional<DatagramaConNumero> separar_numero(gsl::span<const std::uint8_t> datos);
bool poner_numero(std::uint64_t numero, gsl::span<const std::uint8_t> resto, std::vector<std::uint8_t>& salida);

enum class TipoDeControlUdp : std::uint8_t { testigo = 1, ida_y_vuelta = 2, eco = 3, aviso = 4, prueba = 5 };

struct ControlUdp {
  TipoDeControlUdp tipo = TipoDeControlUdp::aviso;
  std::array<std::uint8_t, kBytesValorDeSaludo> valor{};
};

std::vector<std::uint8_t> armar_control_udp(const ControlUdp& control);
std::optional<ControlUdp> leer_control_udp(gsl::span<const std::uint8_t> datos);
constexpr std::size_t kBytesControlDeVoz = kBytesNumeroDeVoz + 2 + kBytesValorDeSaludo;
std::vector<std::uint8_t> armar_control_de_voz(std::uint64_t numero, const ControlUdp& control);
std::optional<ControlUdp> leer_control_de_voz(gsl::span<const std::uint8_t> resto);

constexpr std::array<std::uint8_t, 4> kMarcaRedLocal = {'V', 'K', 'R', 'L'};
constexpr std::uint8_t kVersionRedLocal = 1;
constexpr std::size_t kBytesPreguntaRedLocal = 160;
constexpr std::size_t kBytesNumeroRedLocal = 8;

struct PreguntaRedLocal {
  std::array<std::uint8_t, kBytesNumeroRedLocal> numero{};
};

struct RespuestaRedLocal {
  std::array<std::uint8_t, kBytesNumeroRedLocal> numero{};
  cifrado::Huella::Bytes huella{};
  std::uint16_t puerto = 0;
  std::uint16_t personas = 0;
  std::uint16_t tope = 0;
  bool con_contrasena = false;
  bool solo_con_invitacion = false;
  std::string nombre;
};

std::array<std::uint8_t, kBytesPreguntaRedLocal> armar_pregunta(const PreguntaRedLocal& pregunta);
std::optional<PreguntaRedLocal> leer_pregunta(gsl::span<const std::uint8_t> datos);
std::vector<std::uint8_t> armar_respuesta(const RespuestaRedLocal& respuesta);
std::optional<RespuestaRedLocal> leer_respuesta(gsl::span<const std::uint8_t> datos);

constexpr std::size_t kBytesDesafioRelay = 32;
constexpr std::size_t kBytesTestigo = 32;
constexpr std::size_t kBytesHuellaLenta = 32;
constexpr std::size_t kBytesPruebaLenta = 32;
constexpr std::uint8_t kDificultadMaxima = 24;
constexpr char kEtiquetaAnotarse[] = "ventrik relay v1";

enum class ResultadoDePrueba : std::uint8_t {
  anda = 1,
  no_responde = 2,
  numero_malo = 3,
  misma_red = 4,
  demasiadas = 5,
  no_probado = 6
};
enum class MotivoRelay : std::uint8_t {
  lleno = 1,
  demasiado_rapido = 2,
  no_esta = 3,
  firma_invalida = 4,
  prueba_de_trabajo = 5,
  cuota = 6,
  bloqueada = 7,
  no_permitido = 8
};
enum class LadoDeConsulta : std::uint8_t { relay, servidor, programa };

struct RelayDesafio {
  static constexpr TipoMensaje kTipo = TipoMensaje::relay_desafio;
  std::array<std::uint8_t, kBytesDesafioRelay> desafio{};
  std::uint8_t dificultad = 0;
};

struct RelayAnotar {
  static constexpr TipoMensaje kTipo = TipoMensaje::relay_anotar;
  std::array<std::uint8_t, kBytesClavePublica> clave{};
  std::vector<std::uint8_t> firma;
  std::uint64_t prueba_de_trabajo = 0;
};

struct RelayAnotado {
  static constexpr TipoMensaje kTipo = TipoMensaje::relay_anotado;
  std::uint16_t tope_personas = 0;
  std::uint32_t tope_bytes_por_segundo = 0;
  std::uint64_t cuota_diaria = 0;
  red::Direccion ip_publica;
};

struct RelayPersonaNueva {
  static constexpr TipoMensaje kTipo = TipoMensaje::relay_persona_nueva;
  ~RelayPersonaNueva() { cifrado::borrar(pase); }
  Pase32 pase{};
  red::Direccion ip;
};

struct RelayAdmitida {
  static constexpr TipoMensaje kTipo = TipoMensaje::relay_admitida;
  ~RelayAdmitida() { cifrado::borrar(pase); }
  Pase32 pase{};
};

struct RelayCortar {
  static constexpr TipoMensaje kTipo = TipoMensaje::relay_cortar;
  red::Direccion ip;
  std::uint32_t segundos = 0;
};

struct RelayTestigo {
  static constexpr TipoMensaje kTipo = TipoMensaje::relay_testigo;
  ~RelayTestigo() { cifrado::borrar(testigo); }
  std::array<std::uint8_t, kBytesTestigo> testigo{};
};

struct RelayAltaDeVoz {
  static constexpr TipoMensaje kTipo = TipoMensaje::relay_alta_de_voz;
  ~RelayAltaDeVoz() { cifrado::borrar(pase); }
  Pase32 pase{};
  std::uint64_t numero = 0;
};

struct RelayBajaDeVoz {
  static constexpr TipoMensaje kTipo = TipoMensaje::relay_baja_de_voz;
  std::uint64_t numero = 0;
};

struct RelayPedirIp {
  static constexpr TipoMensaje kTipo = TipoMensaje::relay_pedir_ip;
};

struct RelayIp {
  static constexpr TipoMensaje kTipo = TipoMensaje::relay_ip;
  red::Direccion ip;
};

struct RelayPedirPrueba {
  static constexpr TipoMensaje kTipo = TipoMensaje::relay_pedir_prueba;
  std::uint16_t puerto = 0;
  bool tcp = true;
  bool udp = true;
};

struct RelayNumeroDePrueba {
  static constexpr TipoMensaje kTipo = TipoMensaje::relay_numero_de_prueba;
  ~RelayNumeroDePrueba() { cifrado::borrar(numero); }
  NumeroDePrueba numero{};
};

struct RelayProbar {
  static constexpr TipoMensaje kTipo = TipoMensaje::relay_probar;
};

struct RelayResultadoDePrueba {
  static constexpr TipoMensaje kTipo = TipoMensaje::relay_resultado_de_prueba;
  ResultadoDePrueba tcp = ResultadoDePrueba::no_probado;
  ResultadoDePrueba udp = ResultadoDePrueba::no_probado;
};

struct RelayAnotarCodigo {
  static constexpr TipoMensaje kTipo = TipoMensaje::relay_anotar_codigo;
  std::array<std::uint8_t, kBytesHuellaLenta> huella_lenta{};
  std::uint64_t vence_ms = 0;
  std::array<std::uint8_t, kBytesPruebaLenta> prueba{};
};

struct RelayQuitarCodigo {
  static constexpr TipoMensaje kTipo = TipoMensaje::relay_quitar_codigo;
  std::array<std::uint8_t, kBytesHuellaLenta> huella_lenta{};
};

struct RelayBuscarCodigo {
  static constexpr TipoMensaje kTipo = TipoMensaje::relay_buscar_codigo;
  std::array<std::uint8_t, kBytesHuellaLenta> huella_lenta{};
};

struct RelayCodigo {
  static constexpr TipoMensaje kTipo = TipoMensaje::relay_codigo;
  cifrado::Huella::Bytes huella_servidor{};
  std::array<std::uint8_t, kBytesPruebaLenta> prueba{};
};

struct RelayNegado {
  static constexpr TipoMensaje kTipo = TipoMensaje::relay_negado;
  TipoMensaje pedido = TipoMensaje::hola;
  MotivoRelay motivo = MotivoRelay::no_permitido;
};

std::vector<std::uint8_t> lo_que_firma_el_servidor(const cifrado::Huella::Bytes& huella_relay,
                                                   gsl::span<const std::uint8_t> desafio);
bool prueba_de_trabajo_valida(gsl::span<const std::uint8_t> desafio, const cifrado::Huella::Bytes& huella_servidor,
                              std::uint64_t prueba, std::uint8_t dificultad);
bool permitido_en_consultas(TipoMensaje tipo, LadoDeConsulta quien_manda, bool servidor_anotado);

#define VENTRIK_MENSAJE(Tipo)                             \
  void escribir(Escritor& escritor, const Tipo& mensaje); \
  void leer(Lector& lector, Tipo& mensaje);

VENTRIK_MENSAJE(RelayDesafio)
VENTRIK_MENSAJE(RelayAnotar)
VENTRIK_MENSAJE(RelayAnotado)
VENTRIK_MENSAJE(RelayPersonaNueva)
VENTRIK_MENSAJE(RelayAdmitida)
VENTRIK_MENSAJE(RelayCortar)
VENTRIK_MENSAJE(RelayTestigo)
VENTRIK_MENSAJE(RelayAltaDeVoz)
VENTRIK_MENSAJE(RelayBajaDeVoz)
VENTRIK_MENSAJE(RelayPedirIp)
VENTRIK_MENSAJE(RelayIp)
VENTRIK_MENSAJE(RelayPedirPrueba)
VENTRIK_MENSAJE(RelayNumeroDePrueba)
VENTRIK_MENSAJE(RelayProbar)
VENTRIK_MENSAJE(RelayResultadoDePrueba)
VENTRIK_MENSAJE(RelayAnotarCodigo)
VENTRIK_MENSAJE(RelayQuitarCodigo)
VENTRIK_MENSAJE(RelayBuscarCodigo)
VENTRIK_MENSAJE(RelayCodigo)
VENTRIK_MENSAJE(RelayNegado)

#undef VENTRIK_MENSAJE

}
