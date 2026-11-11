#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include <gsl/gsl>

#include "client/guardados.h"
#include "common/cifrado/huella.h"
#include "common/protocol/relay.h"
#include "common/red/red.h"

namespace ventrik::cliente {

constexpr std::size_t kMaximoDestinosDeBusqueda = 16;
constexpr std::size_t kMaximoEncontrados = 64;
constexpr std::size_t kMaximoIpsPorPuerto = 254;
constexpr std::uint16_t kPrimerPuertoDeBusqueda = 7700;
constexpr std::uint16_t kUltimoPuertoDeBusqueda = 7710;

using NumeroDeBusqueda = std::array<std::uint8_t, protocolo::kBytesNumeroRedLocal>;

struct Encontrado {
  red::Direccion direccion;
  std::optional<cifrado::Huella::Bytes> huella;
  std::string nombre;
  std::uint16_t personas = 0;
  std::uint16_t tope = 0;
  bool con_contrasena = false;
  bool solo_con_invitacion = false;
  std::uint32_t ping_ms = 0;
  bool parece_falso = false;
  bool nombre_repetido = false;
  bool huella_nueva = false;
};

std::vector<red::Direccion> destinos_de_busqueda(const std::vector<red::Placa>& placas, std::uint16_t puerto);
std::optional<Encontrado> interpretar(gsl::span<const std::uint8_t> datos, const red::Direccion& origen,
                                      const NumeroDeBusqueda& numero, std::uint32_t ping_ms);
void sumar(std::vector<Encontrado>& lista, Encontrado nuevo);
void marcar(std::vector<Encontrado>& lista, const std::vector<ServidorGuardado>& guardados);
std::vector<red::Direccion> direcciones_por_puerto(const std::vector<red::Placa>& placas);

}
