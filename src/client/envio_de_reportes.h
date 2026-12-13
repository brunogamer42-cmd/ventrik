#pragma once

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <mutex>
#include <optional>
#include <thread>

#include "client/reportes.h"
#include "common/protocol/caminos.h"
#include "common/protocol/directorio_reportes.h"
#include "common/protocol/marcos.h"
#include "common/protocol/relay.h"
#include "common/red/red.h"

namespace ventrik::cliente {

constexpr std::chrono::milliseconds kPlazoDelBuzon{60000};
constexpr std::size_t kMaximoRespuestaDelBuzon = 4096;

struct VueltaDelBuzon {
  bool consulta = false;
  std::optional<protocolo::RelayDesafio> desafio;
  std::optional<FinDelBuzon> fin;
};

enum class PasoDelBuzon : std::uint8_t { seguir, pedir, terminar };

PasoDelBuzon atender_marco_del_buzon(VueltaDelBuzon& vuelta, const protocolo::Marco& marco);

struct PedidoAlBuzon {
  std::optional<protocolo::DirectorioMandarReporte> reporte;
  std::optional<protocolo::DirectorioConsultarReportes> consulta;
};

FinDelBuzon hablar_con_el_buzon(const protocolo::RelayConocido& buzon, PedidoAlBuzon pedido,
                                const red::Socket* cancelar, const std::atomic<bool>& cortar);

class BuzonEnCurso {
 public:
  explicit BuzonEnCurso(std::function<void()> al_terminar = {});
  ~BuzonEnCurso();
  BuzonEnCurso(const BuzonEnCurso&) = delete;
  BuzonEnCurso& operator=(const BuzonEnCurso&) = delete;

  bool empezar(protocolo::RelayConocido buzon, PedidoAlBuzon pedido);
  bool hablando() const { return hablando_; }
  void parar();
  std::optional<FinDelBuzon> resultado();

 private:
  void trabajar(const protocolo::RelayConocido& buzon, PedidoAlBuzon pedido);

  std::function<void()> al_terminar_;
  std::atomic<bool> cortar_{false};
  std::atomic<bool> hablando_{false};
  std::mutex candado_;
  std::optional<FinDelBuzon> resultado_;
  red::Despertador cancelar_;
  std::thread hilo_;
};

}
