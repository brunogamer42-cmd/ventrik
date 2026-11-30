#pragma once

#include "common/cifrado/huella.h"
#include "common/protocol/caminos.h"
#include "common/protocol/directorio.h"
#include "common/protocol/directorio_fichas.h"
#include "common/protocol/directorio_mensajes.h"
#include "common/red/red.h"
#include "directory/opciones_directorio.h"
#include "directory/topes_directorio.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include <gsl/gsl>

namespace ventrik::directorio {
using Huella = cifrado::Huella::Bytes;
using ClaveAnotada = decltype(protocolo::DirectorioAnotar::clave);
using Respuesta = std::variant<protocolo::DirectorioAnotado, protocolo::DirectorioNegado>;

struct DondeEstoy {
  std::optional<red::Direccion> ip_publica;
  bool esperando_ip_publica = false;
  gsl::span<const protocolo::EnlaceDeRelay> relays_propios;
  gsl::span<const red::Subred> redes;
};

struct Eleccion {
  std::optional<Negativa> negativa;
  std::optional<red::Direccion> directo;
  std::optional<protocolo::RelayDeFicha> relay;
  protocolo::Camino para_comprobar;
  bool por_relay = false;
  bool relay_propio = false;
  bool propia = false;
  bool rehacer_redes = false;
};

bool es_direccion_propia(const red::Direccion& origen, gsl::span<const red::Subred> redes);
Eleccion elegir_camino(const protocolo::FichaAnotada& ficha, const red::Direccion& origen, const DondeEstoy& donde);

struct Anotada {
  protocolo::FichaPublica publica;
  ClaveAnotada clave{};
  red::Direccion origen;
  LugarDeFicha lugar;
  std::optional<protocolo::RelayDeFicha> relay_anotado;
  protocolo::Camino para_comprobar;
  bool por_relay = false;
  bool relay_propio = false;
  bool propia = false;
  std::size_t bytes = 0;
  bool listada = false;
  bool ya_paso = false;
  bool comprobando = false;
  std::size_t fallas = 0;
  Instante vence{};
  Instante proxima_comprobacion{};
  Instante ultima_comprobacion{};
  Instante buscando_nombre_desde{};
  Instante nombre_guardado{};
  std::string ultimo_nombre;
  std::uint64_t vuelta = 0;
};

struct PorComprobar {
  Huella huella{};
  ClaveAnotada clave{};
  protocolo::Camino camino;
  red::ClaveDeIp quien{};
  bool por_relay = false;
  bool relay_propio = false;
  bool ya_paso = false;
  std::uint64_t vuelta = 0;
};

struct TrasComprobar {
  enum class Estado { nada, listada, fallo, sacada };
  Estado estado = Estado::nada;
  red::Direccion origen;
  bool por_relay = false;
  bool propia = false;
  bool ya_paso = false;
};

struct Foto {
  std::uint64_t version = 0;
  std::vector<std::vector<std::uint8_t>> marcos;
  std::size_t bytes = 0;
};
}
