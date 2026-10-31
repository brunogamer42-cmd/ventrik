#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "common/cifrado/secreto.h"
#include "common/protocol/bytes.h"
#include "common/protocol/mensajes.h"
#include "common/protocol/pedidos.h"

namespace ventrik::protocolo {
constexpr std::size_t kBytesPedazo = 60 * 1024;
constexpr std::size_t kMaximoPedazosEnVuelo = 8;

enum class BaseDeVirus : std::uint8_t { principal = 0, diaria = 1, bytecode = 2 };
constexpr BaseDeVirus kUltimaBaseDeVirus = BaseDeVirus::bytecode;

struct AbrirConPase {
  static constexpr TipoMensaje kTipo = TipoMensaje::abrir_con_pase;
  ~AbrirConPase() { cifrado::borrar(pase); }
  Pase32 pase{};
};

struct ConexionDeArchivos {
  static constexpr TipoMensaje kTipo = TipoMensaje::conexion_de_archivos;
  std::uint8_t pedazos_en_vuelo = static_cast<std::uint8_t>(kMaximoPedazosEnVuelo);
};

struct Subir {
  static constexpr TipoMensaje kTipo = TipoMensaje::subir;
  std::uint32_t transferencia = 0;
  std::uint32_t canal = 0;
  std::string nombre;
  std::uint64_t tamano = 0;
  HuellaArchivo huella{};
  bool con_contrasena = false;
  std::optional<NumeroDeSubida> retomar;
};

struct SubidaAceptada {
  static constexpr TipoMensaje kTipo = TipoMensaje::subida_aceptada;
  std::uint32_t transferencia = 0;
  NumeroDeSubida numero{};
  std::uint64_t desde = 0;
};

struct Pedazo {
  static constexpr TipoMensaje kTipo = TipoMensaje::pedazo;
  std::uint32_t transferencia = 0;
  std::uint64_t desde = 0;
  std::vector<std::uint8_t> datos;
};

struct RecibidoHasta {
  static constexpr TipoMensaje kTipo = TipoMensaje::recibido_hasta;
  std::uint32_t transferencia = 0;
  std::uint64_t hasta = 0;
};

struct Bajar {
  static constexpr TipoMensaje kTipo = TipoMensaje::bajar;
  std::uint32_t transferencia = 0;
  IdArchivo archivo{};
  std::uint64_t desde = 0;
};

struct BajadaAceptada {
  static constexpr TipoMensaje kTipo = TipoMensaje::bajada_aceptada;
  std::uint32_t transferencia = 0;
  std::uint64_t tamano = 0;
  HuellaArchivo huella{};
  std::uint64_t desde = 0;
};

struct Cancelar {
  static constexpr TipoMensaje kTipo = TipoMensaje::cancelar;
  std::uint32_t transferencia = 0;
};

struct Rechazada {
  static constexpr TipoMensaje kTipo = TipoMensaje::rechazada;
  std::uint32_t transferencia = 0;
  MotivoNegado motivo = MotivoNegado::sin_permiso;
};

struct Terminada {
  static constexpr TipoMensaje kTipo = TipoMensaje::terminada;
  std::uint32_t transferencia = 0;
  IdArchivo archivo{};
};

struct PedirBaseDeVirus {
  static constexpr TipoMensaje kTipo = TipoMensaje::pedir_base_de_virus;
  std::uint32_t transferencia = 0;
  BaseDeVirus cual = BaseDeVirus::principal;
  std::uint32_t version_que_tengo = 0;
};

bool es_de_archivos_del_programa(std::uint16_t tipo);
bool es_de_archivos_del_servidor(std::uint16_t tipo);

#define VENTRIK_MENSAJE(Tipo)                             \
  void escribir(Escritor& escritor, const Tipo& mensaje); \
  void leer(Lector& lector, Tipo& mensaje);

VENTRIK_MENSAJE(AbrirConPase)
VENTRIK_MENSAJE(ConexionDeArchivos)
VENTRIK_MENSAJE(Subir)
VENTRIK_MENSAJE(SubidaAceptada)
VENTRIK_MENSAJE(Pedazo)
VENTRIK_MENSAJE(RecibidoHasta)
VENTRIK_MENSAJE(Bajar)
VENTRIK_MENSAJE(BajadaAceptada)
VENTRIK_MENSAJE(Cancelar)
VENTRIK_MENSAJE(Rechazada)
VENTRIK_MENSAJE(Terminada)
VENTRIK_MENSAJE(PedirBaseDeVirus)

#undef VENTRIK_MENSAJE

}
