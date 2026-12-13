#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <thread>

#include "common/protocol/caminos.h"
#include "common/protocol/pedidos.h"
#include "common/red/red.h"

namespace ventrik::cliente {
constexpr std::chrono::milliseconds kPlazoDeLaPrueba{30000};

enum class Alcance : std::uint8_t { sin_probar, responde, no_responde, misma_red, demasiadas, sin_relay, no_se_abrio };

struct PruebaDesdeInternet {
  Alcance alcance = Alcance::sin_probar;
  std::optional<red::Direccion> ip_publica;
  protocolo::EstadoUpnp upnp = protocolo::EstadoUpnp::apagado;
};

using AbrirPuerto =
    std::function<std::optional<protocolo::EstadoUpnp>(const protocolo::NumeroDePrueba& numero,
                                                       const red::Direccion& relay)>;

PruebaDesdeInternet probar_desde_internet(const protocolo::RelayConocido& relay, std::uint16_t puerto,
                                          const AbrirPuerto& abrir, std::chrono::milliseconds plazo,
                                          const red::Socket* cancelar = nullptr, bool por_directorio = false);

struct PedidoDePrueba {
  protocolo::RelayConocido relay;
  std::uint16_t puerto = 0;
  bool upnp = false;
  bool publicas = false;
  bool pedir_firewall = false;
  std::wstring carpeta;
  AbrirPuerto abrir;
  bool por_directorio = false;
};

class PruebaEnCurso {
 public:
  explicit PruebaEnCurso(std::function<void()> al_terminar = {});
  ~PruebaEnCurso();
  PruebaEnCurso(const PruebaEnCurso&) = delete;
  PruebaEnCurso& operator=(const PruebaEnCurso&) = delete;

  bool empezar(PedidoDePrueba pedido);
  bool probando() const { return probando_; }
  void cancelar();
  void parar();
  std::optional<PruebaDesdeInternet> resultado();

 private:
  void trabajar(const PedidoDePrueba& pedido);

  std::function<void()> al_terminar_;
  std::atomic<bool> cortar_{false};
  std::atomic<bool> probando_{false};
  std::mutex candado_;
  std::optional<PruebaDesdeInternet> resultado_;
  red::Despertador cancelar_;
  std::thread hilo_;
};
}
