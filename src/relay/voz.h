#pragma once

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <unordered_map>
#include <vector>

#include <gsl/gsl>

#include "common/protocol/relay.h"
#include "common/red/red.h"
#include "relay/opciones.h"

namespace ventrik::relay {

constexpr std::chrono::seconds kVenceCamino{90};
constexpr std::chrono::seconds kVenceNumero{120};
constexpr std::chrono::seconds kEsperaDeEco{10};
constexpr std::chrono::seconds kEntreIdas{1};

struct Reenvio {
  std::optional<red::Direccion> destino;
  gsl::span<const std::uint8_t> datos;
  std::uint32_t servidor = 0;
  bool es_voz = false;
};

class VozDelRelay {
 public:
  enum class Alta { hecha, ocupado, demasiados };

  explicit VozDelRelay(std::size_t numeros_por_servidor = 32);
  VozDelRelay(const VozDelRelay&) = delete;
  VozDelRelay& operator=(const VozDelRelay&) = delete;

  void servidor_nuevo(std::uint32_t servidor, const std::array<std::uint8_t, protocolo::kBytesTestigo>& testigo);
  void servidor_nuevo(std::uint32_t servidor, const std::array<std::uint8_t, protocolo::kBytesTestigo>& testigo,
                      const red::Direccion& ip);
  void servidor_fuera(std::uint32_t servidor);
  Alta alta(std::uint32_t servidor, std::uint64_t numero, std::uint32_t puente, const red::Direccion& ip_persona,
            Instante ahora);
  void baja(std::uint32_t servidor, std::uint64_t numero);
  void baja_del_puente(std::uint32_t puente);
  Reenvio recibir(const red::Direccion& origen, gsl::span<const std::uint8_t> datagrama, Instante ahora);
  std::optional<red::Direccion> camino_de(std::uint32_t servidor) const;
  void vencer(Instante ahora);
  std::size_t numeros() const { return numeros_.size(); }

 private:
  struct Camino {
    ~Camino();
    std::uint32_t servidor = 0;
    std::array<std::uint8_t, protocolo::kBytesTestigo> testigo{};
    std::optional<red::Direccion> candidato;
    std::optional<red::Direccion> ip;
    std::array<std::uint8_t, protocolo::kBytesValorDeSaludo> ida{};
    Instante ida_en{};
    bool esperando_eco = false;
    std::optional<red::Direccion> confirmado;
    Instante ultimo{};
  };

  struct Numero {
    std::uint32_t servidor = 0;
    std::uint32_t puente = 0;
    red::Direccion ip_persona;
    std::optional<red::Direccion> direccion;
    bool comprobada = false;
    std::array<std::uint8_t, protocolo::kBytesValorDeSaludo> ida{};
    Instante ida_en{};
    bool esperando_eco = false;
    std::uint64_t recibidos = 0;
    std::uint64_t enviados = 0;
    Instante ultimo{};
  };

  Camino* camino(std::uint32_t servidor);
  Reenvio control(const red::Direccion& origen, const protocolo::ControlUdp& control, Instante ahora);
  Reenvio de_servidor(Camino& camino, Numero& numero, gsl::span<const std::uint8_t> datagrama, Instante ahora);
  Reenvio de_persona(Numero& numero, const red::Direccion& origen, gsl::span<const std::uint8_t> datagrama,
                     Instante ahora);
  Reenvio comprobar(Numero& numero, std::uint64_t cual, const red::Direccion& origen, std::size_t largo, Instante ahora);

  std::size_t por_servidor_;
  std::vector<std::unique_ptr<Camino>> caminos_;
  std::unordered_map<std::uint64_t, Numero> numeros_;
  std::array<std::uint8_t, 41> respuesta_{};
  std::vector<std::uint8_t> control_;
};

}
