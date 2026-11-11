#pragma once

#include <atomic>
#include <chrono>
#include <functional>
#include <mutex>
#include <optional>
#include <thread>
#include <vector>

#include "client/red_local.h"
#include "common/red/red.h"

namespace ventrik::cliente {

#if defined(VENTRIK_CLASICA)
constexpr std::size_t kConexionesPorPuertoALaVez = 8;
#else
constexpr std::size_t kConexionesPorPuertoALaVez = 32;
#endif
constexpr std::chrono::milliseconds kEsperaPorPuerto{300};
constexpr std::chrono::milliseconds kEsperaDeRespuestas{2000};

class BusquedaRedLocal {
 public:
  using Destinos = std::function<std::vector<red::Direccion>()>;

  explicit BusquedaRedLocal(std::function<void()> al_terminar = {},
                            std::chrono::milliseconds espera = kEsperaDeRespuestas);
  ~BusquedaRedLocal();
  BusquedaRedLocal(const BusquedaRedLocal&) = delete;
  BusquedaRedLocal& operator=(const BusquedaRedLocal&) = delete;

  bool buscar(Destinos destinos);
  bool buscar_por_puerto(Destinos destinos);
  bool buscando() const { return buscando_; }
  void cancelar() { cortar_ = true; }
  std::optional<std::vector<Encontrado>> novedades();

 private:
  bool empezar(Destinos destinos, bool por_puerto);
  void trabajar(Destinos destinos, bool por_puerto);
  std::vector<Encontrado> preguntar(const std::vector<red::Direccion>& destinos);
  std::vector<Encontrado> probar_puertos(const std::vector<red::Direccion>& destinos);

  std::function<void()> al_terminar_;
  std::chrono::milliseconds espera_;
  std::atomic<bool> cortar_{false};
  std::atomic<bool> buscando_{false};
  std::mutex candado_;
  std::vector<Encontrado> encontrados_;
  bool hay_novedades_ = false;
  std::thread hilo_;
};

}
