#pragma once

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "common/cifrado/huella.h"
#include "common/protocol/relay.h"
#include "common/red/red.h"
#include "relay/cuentas.h"
#include "relay/opciones.h"
#include "server/proteccion.h"

namespace ventrik::relay {

constexpr std::size_t kMaximoBloqueadas = 256;
constexpr std::chrono::seconds kBloqueoMaximo{3600};
constexpr std::size_t kMaximoCuotasPorIp = 256;
constexpr std::size_t kMaximoCubetasDeAnotar = 1024;

struct Desafio {
  ~Desafio();
  std::array<std::uint8_t, protocolo::kBytesDesafioRelay> bytes{};
  std::uint8_t dificultad = 0;
  Instante vence{};
};

struct ServidorAnotado {
  ~ServidorAnotado();
  std::uint32_t id = 0;
  cifrado::Huella::Bytes huella{};
  red::Direccion ip;
  std::uint32_t consulta = 0;
  std::array<std::uint8_t, protocolo::kBytesTestigo> testigo{};
  CubetaDeBytes velocidad;
  CubetaDeBytes velocidad_otras;
  CuotaDiaria cuota;
  std::uint16_t admitidas = 0;
  Instante anotado{};
  Instante ultima_gente{};
  std::map<red::ClaveDeIp, Instante> bloqueadas;
};

enum class Anotacion { anotado, reemplazo, lleno, demasiado_rapido, cuota, bloqueada };

struct ResultadoAnotar {
  Anotacion anotacion = Anotacion::lleno;
  ServidorAnotado* servidor = nullptr;
  std::optional<std::uint32_t> consulta_cedida;
  std::optional<std::uint32_t> consulta_vieja;
};

std::optional<Desafio> nuevo_desafio(std::size_t ocupados, const OpcionesRelay& opciones, Instante ahora);
std::optional<protocolo::MotivoRelay> revisar_anotar(const protocolo::RelayAnotar& pedido, const Desafio& desafio,
                                                     const cifrado::Huella::Bytes& huella_relay, Instante ahora,
                                                     cifrado::Huella::Bytes& huella);

class TablaDeServidores {
 public:
  TablaDeServidores(const OpcionesRelay& opciones, Instante ahora);
  TablaDeServidores(const TablaDeServidores&) = delete;
  TablaDeServidores& operator=(const TablaDeServidores&) = delete;

  ResultadoAnotar anotar(const cifrado::Huella::Bytes& huella, const red::Direccion& ip, std::uint32_t consulta,
                         Instante ahora);
  void quitar(std::uint32_t id);
  ServidorAnotado* por_huella(const cifrado::Huella::Bytes& huella);
  ServidorAnotado* por_id(std::uint32_t id);
  ServidorAnotado* por_consulta(std::uint32_t consulta);
  void contar_admitidas(std::uint32_t id, std::uint16_t admitidas, Instante ahora);
  void bloquear(std::uint32_t id, const red::Direccion& ip, std::chrono::seconds tiempo, Instante ahora);
  bool bloqueada(std::uint32_t id, const red::Direccion& ip, Instante ahora) const;
  bool sumar_cuota(ServidorAnotado& servidor, std::uint64_t bytes, Instante ahora);
  std::size_t cantidad() const { return servidores_.size(); }
  std::vector<std::unique_ptr<ServidorAnotado>>& todos() { return servidores_; }
  std::optional<std::size_t> lugar_para_ceder(Instante ahora) const;

 private:
  bool topes_dejan(const red::Direccion& ip) const;
  bool hay_cuota_para(const red::Direccion& ip, Instante ahora);
  bool cubetas_dejan(const red::Direccion& ip, Instante ahora);

  const OpcionesRelay& opciones_;
  std::vector<std::unique_ptr<ServidorAnotado>> servidores_;
  std::map<red::ClaveDeIp, CuotaDiaria> cuota_por_ip_;
  servidor::Cubeta nuevas_;
  std::map<std::pair<std::uint8_t, red::ClaveDeIp>, servidor::Cubeta> anotaciones_por_bloque_;
  std::uint32_t proximo_id_ = 1;
};

}
