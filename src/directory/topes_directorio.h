#pragma once

#include "common/cifrado/huella.h"
#include "common/protocol/directorio.h"
#include "common/protocol/directorio_fichas.h"
#include "common/red/red.h"
#include "directory/opciones_directorio.h"
#include "server/proteccion.h"

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

namespace ventrik::directorio {
constexpr std::size_t kMaximoIpsDeTopes = 4096;

struct ClaveDeRelay {
  cifrado::Huella::Bytes huella{};
  red::ClaveDeIp ip{};
  std::string nombre;
};

inline bool operator<(const ClaveDeRelay& a, const ClaveDeRelay& b) {
  return std::tie(a.huella, a.ip, a.nombre) < std::tie(b.huella, b.ip, b.nombre);
}

inline bool operator==(const ClaveDeRelay& a, const ClaveDeRelay& b) {
  return std::tie(a.huella, a.ip, a.nombre) == std::tie(b.huella, b.ip, b.nombre);
}

struct LugarDeFicha {
  red::ClaveDeIp ip{};
  red::ClaveDeIp bloque{};
  std::optional<ClaveDeRelay> relay;
};

struct Llenado {
  std::size_t fichas = 0;
  std::size_t bytes = 0;
  std::size_t pendientes = 0;
  std::size_t bytes_pendientes = 0;
};

struct Negativa {
  protocolo::MotivoDirectorio motivo = protocolo::MotivoDirectorio::no_permitido;
  std::uint32_t segundos = 0;
};

ClaveDeRelay clave_de_relay(const protocolo::RelayDeFicha& relay);
LugarDeFicha lugar_de(const red::Direccion& origen, const std::optional<protocolo::RelayDeFicha>& relay);

class TopesDeFichas {
 public:
  TopesDeFichas(const OpcionesDirectorio& opciones, Instante ahora);
  std::optional<Negativa> admitir(const LugarDeFicha& lugar, const Llenado& llenado, std::size_t bytes, Instante ahora);
  std::optional<Negativa> mover(const LugarDeFicha& de, const LugarDeFicha& a, bool pendiente);
  void sumar(const LugarDeFicha& lugar, bool pendiente);
  void confirmar(const LugarDeFicha& lugar);
  void restar(const LugarDeFicha& lugar, bool pendiente);
  void castigar(const red::ClaveDeIp& ip, Instante ahora);
  bool tiene(const red::ClaveDeIp& ip) const;

 private:
  using RelayEIp = std::pair<ClaveDeRelay, red::ClaveDeIp>;
  const OpcionesDirectorio& opciones_;
  std::map<red::ClaveDeIp, std::size_t> por_ip_;
  std::map<red::ClaveDeIp, std::size_t> por_bloque_;
  std::map<ClaveDeRelay, std::size_t> por_relay_;
  std::map<ClaveDeRelay, std::size_t> pendientes_por_relay_;
  std::map<RelayEIp, std::size_t> pendientes_por_relay_e_ip_;
  std::map<red::ClaveDeIp, Instante> castigadas_;
  std::map<red::ClaveDeIp, servidor::Cubeta> nuevas_por_ip_;
  servidor::Cubeta nuevas_;
};

class TopesDeLista {
 public:
  TopesDeLista(const OpcionesDirectorio& opciones, Instante ahora);
  std::optional<std::uint32_t> pedir(const red::Direccion& origen, std::size_t bytes, Instante ahora);

 private:
  const OpcionesDirectorio& opciones_;
  std::map<red::ClaveDeIp, std::vector<Instante>> por_ip_;
  double bytes_libres_ = 0;
  Instante ultima_{};
};

struct LugarDeConsulta {
  red::ClaveDeIp ip{};
  red::ClaveDeIp bloque{};
  bool reservada = false;
};

enum class FaltaDeLugar : std::uint8_t { nada, ip, bloque, comunes, todas };

class TopesDeConsultas {
 public:
  explicit TopesDeConsultas(const OpcionesDirectorio& opciones);
  std::optional<LugarDeConsulta> entrar(const red::Direccion& origen, bool tiene_ficha);
  FaltaDeLugar falta(const red::Direccion& origen, bool tiene_ficha) const;
  void salir(const LugarDeConsulta& lugar);
  bool empezar_lista();
  void terminar_lista();
  std::size_t cuantas() const;

 private:
  const OpcionesDirectorio& opciones_;
  std::map<red::ClaveDeIp, std::size_t> por_ip_;
  std::map<red::ClaveDeIp, std::size_t> por_bloque_;
  std::size_t comunes_ = 0;
  std::size_t reservadas_ = 0;
  std::size_t listas_ = 0;
};
}
