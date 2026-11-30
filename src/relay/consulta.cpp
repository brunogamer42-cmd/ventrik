#include "relay/consulta.h"

#include "common/cifrado/secreto.h"
#include "common/protocol/mensajes.h"

#include <algorithm>
#include <array>
#include <iterator>
#include <variant>

namespace ventrik::relay {

ConexionDeConsulta::ConexionDeConsulta(red::Socket socket, const red::Direccion& origen,
                                       const cifrado::ConfigTls& config, Instante limite, std::size_t maximo_cuerpo)
    : socket_(std::move(socket)),
      origen_(origen),
      ensamblador_(maximo_cuerpo),
      limite_(limite),
      ultimo_dato_(limite) {
  tls_ = std::make_unique<cifrado::SesionTls>(config, socket_.get());
  if (!tls_->ok()) {
    cortar_ = true;
  }
}

ConexionDeConsulta::ConexionDeConsulta(const red::Direccion& origen, std::size_t maximo_cuerpo)
    : origen_(origen), ensamblador_(maximo_cuerpo) {}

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

namespace {

template <typename Respuesta, protocolo::TipoMensaje kCual>
struct Envuelta {
  static constexpr protocolo::TipoMensaje kTipo = kCual;
  const Respuesta& respuesta;
};

template <typename Respuesta, protocolo::TipoMensaje kCual>
void escribir(protocolo::Escritor& escritor, const Envuelta<Respuesta, kCual>& envuelta) {
  protocolo::escribir(escritor, envuelta.respuesta);
}

}

std::optional<std::uint16_t> saludar(ConexionDeConsulta& conexion, gsl::span<const std::uint8_t> cuerpo,
                                     const protocolo::ConfigServidor& config) {
  const auto hola = protocolo::leer_hola(cuerpo);
  if (!hola) {
    const protocolo::Rechazo rechazo{};
    conexion.mandar(Envuelta<protocolo::Rechazo, protocolo::TipoMensaje::rechazo>{rechazo});
    return std::nullopt;
  }
  const auto respuesta = protocolo::negociar(*hola, config);
  if (std::holds_alternative<protocolo::Bienvenida>(respuesta)) {
    const auto& bienvenida = std::get<protocolo::Bienvenida>(respuesta);
    conexion.mandar(Envuelta<protocolo::Bienvenida, protocolo::TipoMensaje::bienvenida>{bienvenida});
    return bienvenida.protocolo;
  }
  conexion.mandar(
      Envuelta<protocolo::Rechazo, protocolo::TipoMensaje::rechazo>{std::get<protocolo::Rechazo>(respuesta)});
  return std::nullopt;
}

}
