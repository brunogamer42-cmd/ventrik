#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

#include <gsl/gsl>

#include "common/cifrado/tls.h"
#include "common/protocol/marcos.h"
#include "common/protocol/negociacion.h"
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
                     Instante limite, std::size_t maximo_cuerpo = kMaximoCuerpoConsulta);
  explicit ConexionDeConsulta(const red::Direccion& origen, std::size_t maximo_cuerpo = kMaximoCuerpoConsulta);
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

  void mandar_armado(gsl::span<const std::uint8_t> marco) {
    if (cortar_) {
      return;
    }
    salida_.insert(salida_.end(), marco.begin(), marco.end());
    if (salida_.size() - enviado_ > kMaximoSalidaConsulta) {
      cortar();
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
  void cambiar_maximo(std::size_t maximo) { ensamblador_.cambiar_maximo(maximo); }
  Instante ultimo_dato() const { return ultimo_dato_; }
  const red::Socket& socket() const { return socket_; }
  const red::Direccion& origen() const { return origen_; }
  void cortar() { cortar_ = true; }
  void despedir() { despedir_ = true; }
  bool despedida() const { return despedir_; }
  bool cortada() const { return cortar_; }
  std::size_t bytes_recibidos() const { return tls_ ? tls_->bytes_recibidos() : 0; }
  gsl::span<const std::uint8_t> por_enviar() const;

 private:
  bool enviar_pendiente(Instante ahora);

  red::Socket socket_;
  red::Direccion origen_;
  std::unique_ptr<cifrado::SesionTls> tls_;
  protocolo::Ensamblador ensamblador_;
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

std::optional<std::uint16_t> saludar(ConexionDeConsulta& conexion, gsl::span<const std::uint8_t> cuerpo,
                                     const protocolo::ConfigServidor& config);

}
