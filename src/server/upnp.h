#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <thread>

#include <gsl/gsl>

#include "common/protocol/hostear.h"

namespace ventrik::servidor {

constexpr const char* kDescripcionUpnp = "Ventrik";
constexpr std::size_t kMaximoModemsUpnp = 4;
constexpr std::chrono::milliseconds kTiempoUpnp{30000};
constexpr std::chrono::milliseconds kTiempoQuitarUpnp{10000};
constexpr std::chrono::minutes kRenovarUpnp{30};
constexpr std::uint64_t kMemoriaUpnp = 32ull * 1024 * 1024;

std::optional<std::string> host_del_modem(std::string_view url);
std::optional<std::string> host_del_modem_hallado(std::string_view url, std::uint32_t puerta);
protocolo::RespuestaUpnp trabajar_upnp(const protocolo::PedidoUpnp& pedido);
int atender_pedido_upnp(gsl::span<const std::uint8_t> entrada);
std::optional<protocolo::RespuestaUpnp> upnp_en_la_caja(const protocolo::PedidoUpnp& pedido,
                                                        const std::wstring& programa, const std::wstring& carpeta,
                                                        std::chrono::milliseconds tiempo,
                                                        const std::atomic<bool>* cancelar);

class TrabajoUpnp {
 public:
  TrabajoUpnp(std::wstring programa, std::wstring carpeta);
  ~TrabajoUpnp();
  TrabajoUpnp(const TrabajoUpnp&) = delete;
  TrabajoUpnp& operator=(const TrabajoUpnp&) = delete;

  bool empezar(const protocolo::PedidoUpnp& pedido);
  bool trabajando() const;
  std::optional<protocolo::RespuestaUpnp> tomar();
  std::optional<protocolo::RespuestaUpnp> hacer_ya(const protocolo::PedidoUpnp& pedido);

 private:
  void esperar_hilo();

  std::wstring programa_;
  std::wstring carpeta_;
  std::atomic<bool> cancelar_{false};
  std::atomic<bool> listo_{false};
  protocolo::RespuestaUpnp resultado_;
  std::thread hilo_;
};

}
