#pragma once

#include "common/protocol/ping_publico.h"
#include "common/red/red.h"
#include "directory/libro_piezas.h"
#include "directory/opciones_directorio.h"
#include "relay/listos.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <vector>

namespace ventrik::directorio {
struct Comprobada {
  Huella huella{};
  bool bien = false;
  std::uint64_t vuelta = 0;
};

class Comprobaciones {
 public:
  Comprobaciones(const Huella& huella_del_directorio, const OpcionesDirectorio& opciones);
  std::optional<Instante> espera_para(const red::Direccion& destino, const PorComprobar& pedido, Instante ahora) const;
  bool empezar(const red::Direccion& destino, const PorComprobar& pedido, Instante ahora);
  void poner_en(relay::Listos& listos) const;
  std::vector<Comprobada> avanzar(const relay::Listos& listos, Instante ahora);
  std::optional<Instante> proximo_plazo() const;
  std::size_t cuantas() const;

 private:
  struct EnCurso {
    PorComprobar pedido;
    red::Direccion destino;
    red::Socket socket;
    std::array<std::uint8_t, 32> desafio{};
    std::vector<std::uint8_t> salida;
    std::size_t enviado = 0;
    std::array<std::uint8_t, protocolo::kMaximoBytesRespuestaDeComprobacion> entrada{};
    std::size_t recibido = 0;
    bool conectado = false;
    Instante vence{};
  };
  struct Destino {
    std::array<std::size_t, 2> abiertas{};
    std::array<std::vector<Instante>, 2> cortes;
    Instante proxima_conexion{};
  };
  static red::ClaveDeIp clave_de_destino(const red::Direccion& destino);
  static std::size_t clase(const PorComprobar& pedido) { return pedido.ya_paso ? std::size_t{1} : std::size_t{0}; }
  void terminar(EnCurso& cual, bool bien, Instante ahora, std::vector<Comprobada>& salida);

  Huella huella_;
  const OpcionesDirectorio& opciones_;
  std::vector<EnCurso> en_curso_;
  std::map<red::ClaveDeIp, Destino> destinos_;
};
}
