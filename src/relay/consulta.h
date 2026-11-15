#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

#include <gsl/gsl>

#include "common/cifrado/tls.h"
#include "common/protocol/marcos.h"
#include "common/protocol/relay.h"
#include "common/red/red.h"
#include "relay/opciones.h"

namespace ventrik::relay {

constexpr std::size_t kMaximoCuerpoConsulta = 512;
constexpr std::size_t kMaximoSalidaConsulta = 256 * 1024;
constexpr std::size_t kMaximoAntesDeCifrar = 16 * 1024;
constexpr int kLecturasDeConsulta = 8;

class ConexionDeConsulta {
 public:
  enum class Avance { sigue, cifrada_recien, cortar };

  ConexionDeConsulta(red::Socket socket, const red::Direccion& origen, const cifrado::ConfigTls& config,
                     Instante limite);
  explicit ConexionDeConsulta(const red::Direccion& origen);
  ~ConexionDeConsulta();
  ConexionDeConsulta(const ConexionDeConsulta&) = delete;
  ConexionDeConsulta& operator=(const ConexionDeConsulta&) = delete;

  Avance avanzar(Instante ahora, std::vector<protocolo::Marco>& marcos);

  template <typename Mensaje>
  void mandar(const Mensaje& mensaje) {
    if (cortar_) {
      return;
    }
    if (!protocolo::armar_mensaje(mensaje, salida_) || salida_.size() - enviado_ > kMaximoSalidaConsulta) {
      cortar_ = true;
    }
  }

  bool quiere_escribir() const { return quiere_escribir_; }
  bool datos_guardados() const { return guardados_; }
  bool cifrada() const { return cifrada_; }
  bool exigir_huella(const cifrado::Huella& huella) {
    if (tls_) {
      tls_->exigir_huella(huella);
    }
    return tls_ != nullptr;
  }
  bool huella_confirmada() const { return tls_ && tls_->huella_confirmada(); }
  Instante limite() const { return limite_; }
  void poner_limite(Instante limite) { limite_ = limite; }
  Instante ultimo_dato() const { return ultimo_dato_; }
  const red::Socket& socket() const { return socket_; }
  const red::Direccion& origen() const { return origen_; }
  void cortar() { cortar_ = true; }
  void despedir() { despedir_ = true; }
  bool despedida() const { return despedir_; }
  bool cortada() const { return cortar_; }
  gsl::span<const std::uint8_t> por_enviar() const;

 private:
  bool enviar_pendiente(Instante ahora);

  red::Socket socket_;
  red::Direccion origen_;
  std::unique_ptr<cifrado::SesionTls> tls_;
  protocolo::Ensamblador ensamblador_{kMaximoCuerpoConsulta};
  std::vector<std::uint8_t> salida_;
  std::size_t enviado_ = 0;
  Instante limite_{};
  Instante ultimo_dato_{};
  bool cifrada_ = false;
  bool quiere_escribir_ = false;
  bool guardados_ = false;
  bool cortar_ = false;
  bool despedir_ = false;
};

}
