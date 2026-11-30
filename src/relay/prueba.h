#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <vector>

#include <gsl/gsl>

#include "common/protocol/relay.h"
#include "common/red/red.h"
#include "relay/listos.h"
#include "relay/opciones.h"
#include "server/proteccion.h"

namespace ventrik::relay {

constexpr std::size_t kMaximoIpsDePrueba = 4096;

enum class InicioDePrueba { numero, misma_red, demasiadas, ocupado };

struct PruebaTerminada {
  std::uint32_t consulta = 0;
  protocolo::RelayResultadoDePrueba resultado;
};

class PruebasDePuerto {
 public:
  PruebasDePuerto(OpcionesDePrueba opciones, Instante ahora);
  PruebasDePuerto(const OpcionesRelay& opciones, Instante ahora)
      : PruebasDePuerto(OpcionesDePrueba{opciones.pruebas_a_la_vez, opciones.pruebas_por_hora_por_ip,
                                         opciones.pruebas_por_hora_total, opciones.probar_esta_pc},
                        ahora) {}
  PruebasDePuerto(const PruebasDePuerto&) = delete;
  PruebasDePuerto& operator=(const PruebasDePuerto&) = delete;

  InicioDePrueba pedir(std::uint32_t consulta, const red::Direccion& origen, const protocolo::RelayPedirPrueba& pedido,
                       gsl::span<const red::Subred> redes, protocolo::NumeroDePrueba& numero, Instante ahora);
  bool probar(std::uint32_t consulta, Instante ahora);
  void olvidar(std::uint32_t consulta);
  void eco_udp(const red::Direccion& origen, gsl::span<const std::uint8_t> datagrama);
  std::vector<PruebaTerminada> avanzar(const red::Socket& udp4, const red::Socket& udp6, Instante ahora);
  void poner_en(Listos& listos) const;
  Instante proximo_plazo() const;
  std::size_t cuantas() const { return pruebas_.size(); }

 private:
  struct Prueba {
    ~Prueba();
    std::uint32_t consulta = 0;
    red::Direccion destino;
    bool tcp = false;
    bool udp = false;
    protocolo::NumeroDePrueba numero{};
    Instante vence{};
    bool probando = false;
    red::Socket conexion;
    bool enviado = false;
    std::array<std::uint8_t, protocolo::kBytesSaludoBinario> eco{};
    std::size_t juntado = 0;
    int envios_udp = 0;
    Instante proximo_udp{};
    Instante fin_tcp{};
    Instante fin_udp{};
    protocolo::RelayResultadoDePrueba resultado;
  };

  void avanzar_tcp(Prueba& prueba, Instante ahora);
  void avanzar_udp(Prueba& prueba, const red::Socket& udp4, const red::Socket& udp6, Instante ahora);

  OpcionesDePrueba opciones_;
  std::map<red::ClaveDeIp, servidor::Cubeta> por_ip_;
  servidor::Cubeta total_;
  std::vector<std::unique_ptr<Prueba>> pruebas_;
};

}
