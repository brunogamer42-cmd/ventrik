#include "relay/consulta.h"

#include "common/cifrado/secreto.h"

#include <algorithm>
#include <array>
#include <iterator>

namespace ventrik::relay {

ConexionDeConsulta::ConexionDeConsulta(red::Socket socket, const red::Direccion& origen,
                                       const cifrado::ConfigTls& config, Instante limite)
    : socket_(std::move(socket)), origen_(origen), limite_(limite), ultimo_dato_(limite) {
  tls_ = std::make_unique<cifrado::SesionTls>(config, socket_.get());
  if (!tls_->ok()) {
    cortar_ = true;
  }
}

ConexionDeConsulta::ConexionDeConsulta(const red::Direccion& origen) : origen_(origen) {}

ConexionDeConsulta::~ConexionDeConsulta() { cifrado::borrar(salida_); }

gsl::span<const std::uint8_t> ConexionDeConsulta::por_enviar() const {
  return gsl::span<const std::uint8_t>(salida_).subspan(enviado_);
}

ConexionDeConsulta::Avance ConexionDeConsulta::avanzar(Instante ahora, std::vector<protocolo::Marco>& marcos) {
  quiere_escribir_ = false;
  guardados_ = false;
  if (cortar_ || !tls_) {
    cortar_ = true;
    return Avance::cortar;
  }
  bool recien = false;
  if (!cifrada_) {
    cifrado::Paso paso = tls_->apreton();
    if (paso == cifrado::Paso::listo) {
      cifrada_ = true;
      recien = true;
      ultimo_dato_ = ahora;
    } else if (paso == cifrado::Paso::esperar_lectura || paso == cifrado::Paso::esperar_escritura) {
      if (paso == cifrado::Paso::esperar_escritura) {
        quiere_escribir_ = true;
      }
      if (tls_->bytes_recibidos() > kMaximoAntesDeCifrar) {
        cortar_ = true;
        return Avance::cortar;
      }
      return Avance::sigue;
    } else {
      cortar_ = true;
      return Avance::cortar;
    }
  }
  if (!enviar_pendiente(ahora)) {
    if (cortar_) {
      return Avance::cortar;
    }
    if (recien) {
      return Avance::cifrada_recien;
    }
    return Avance::sigue;
  }
  if (despedir_) {
    cortar_ = true;
    return Avance::cortar;
  }
  std::array<std::uint8_t, 4096> recibido{};
  bool corto_por_tope = true;
  for (int intento = 0; intento < kLecturasDeConsulta; ++intento) {
    std::size_t leidos = 0;
    cifrado::Paso paso = tls_->leer(recibido, leidos);
    if (paso == cifrado::Paso::listo) {
      ultimo_dato_ = ahora;
      auto datos = gsl::span<const std::uint8_t>(recibido).first(leidos);
      while (auto marco = ensamblador_.siguiente(datos)) {
        marcos.push_back(std::move(*marco));
      }
      cifrado::borrar(gsl::span<std::uint8_t>(recibido).first(leidos));
      if (ensamblador_.error()) {
        cortar_ = true;
        corto_por_tope = false;
        break;
      }
      continue;
    }
    corto_por_tope = false;
    if (paso == cifrado::Paso::esperar_escritura) {
      quiere_escribir_ = true;
    } else if (paso != cifrado::Paso::esperar_lectura) {
      cortar_ = true;
    }
    break;
  }
  guardados_ = corto_por_tope && !cortar_ && tls_->hay_datos_guardados();
  enviar_pendiente(ahora);
  if (cortar_) {
    return Avance::cortar;
  }
  if (recien) {
    return Avance::cifrada_recien;
  }
  return Avance::sigue;
}

bool ConexionDeConsulta::enviar_pendiente(Instante ahora) {
  if (!tls_ || cortar_) {
    return false;
  }
  while (enviado_ < salida_.size()) {
    std::size_t escritos = 0;
    cifrado::Paso paso =
        tls_->escribir(gsl::span<const std::uint8_t>(salida_).subspan(enviado_), escritos);
    if (paso == cifrado::Paso::listo) {
      enviado_ += escritos;
      ultimo_dato_ = ahora;
      continue;
    }
    if (paso == cifrado::Paso::esperar_escritura) {
      quiere_escribir_ = true;
      break;
    }
    if (paso == cifrado::Paso::esperar_lectura) {
      break;
    }
    cortar_ = true;
    break;
  }
  if (enviado_ >= static_cast<std::size_t>(64 * 1024) || enviado_ * 2 >= salida_.size()) {
    std::size_t resto = salida_.size() - enviado_;
    std::copy(salida_.begin() + static_cast<std::ptrdiff_t>(enviado_), salida_.end(), salida_.begin());
    cifrado::borrar(gsl::span<std::uint8_t>(salida_).subspan(resto));
    salida_.resize(resto);
    enviado_ = 0;
  }
  return !cortar_ && enviado_ >= salida_.size();
}

}
