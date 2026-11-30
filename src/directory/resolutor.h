#pragma once

#include "common/red/red.h"
#include "directory/opciones_directorio.h"

#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

namespace ventrik::directorio {
constexpr std::size_t kMaximoNombresEnCola = 64;
constexpr std::size_t kMaximoNombresGuardados = 256;
constexpr std::chrono::minutes kDuraUnNombre{10};
constexpr std::chrono::minutes kDuraUnNombreFallido{1};

using Resolver = std::function<std::vector<red::Direccion>(std::string_view, std::uint16_t)>;

class Resolutor {
 public:
  explicit Resolutor(Resolver resolver);
  ~Resolutor();
  Resolutor(const Resolutor&) = delete;
  Resolutor& operator=(const Resolutor&) = delete;
  void fijar(const std::string& nombre, std::uint16_t puerto);
  std::optional<std::vector<red::Direccion>> buscar(const std::string& nombre, std::uint16_t puerto,
                                                    const red::ClaveDeIp& quien, Instante ahora);

 private:
  using Pedido = std::pair<std::string, std::uint16_t>;
  struct EnCola {
    Pedido pedido;
    red::ClaveDeIp quien{};
    bool fijo = false;
  };
  struct Resuelto {
    std::vector<red::Direccion> direcciones;
    Instante vence{};
    bool listo = false;
    bool buscando = false;
    bool fijo = false;
  };
  void encolar(const Pedido& pedido, const red::ClaveDeIp& quien, bool fijo);
  void trabajar();

  Resolver resolver_;
  std::mutex candado_;
  std::condition_variable hay_trabajo_;
  std::deque<EnCola> cola_;
  std::map<Pedido, Resuelto> guardados_;
  std::map<red::ClaveDeIp, std::size_t> en_cola_por_ip_;
  bool terminar_ = false;
  std::thread hilo_;
};
}
