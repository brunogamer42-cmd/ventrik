#include "server/puente_relay.h"

#include <algorithm>
#include <utility>

#include "common/cifrado/secreto.h"

namespace {
constexpr std::size_t kNumerosPorRelay = 1024;
}

namespace ventrik::servidor {

void PuenteRelay::atender_control(const protocolo::ControlUdp& control, const red::Direccion& origen, Instante) {
  if (!anotada_ || !consulta_ || !enviar_) {
    return;
  }
  if (control.tipo != protocolo::TipoDeControlUdp::ida_y_vuelta) {
    return;
  }
  const red::Direccion origen_normal = red::normalizada(origen);
  const bool conocido = std::any_of(destinos_.begin(), destinos_.end(), [&](const red::Direccion& destino) {
    return red::normalizada(destino) == origen_normal;
  });
  if (!conocido) {
    return;
  }
  protocolo::ControlUdp eco;
  eco.tipo = protocolo::TipoDeControlUdp::eco;
  eco.valor = control.valor;
  const std::vector<std::uint8_t> eco_datos = protocolo::armar_control_udp(eco);
  enviar_(origen, gsl::span<const std::uint8_t>(eco_datos.data(), static_cast<std::ptrdiff_t>(eco_datos.size())));
}

void PuenteRelay::admitida(const protocolo::Pase32& pase) {
  if (!anotada_ || !consulta_) {
    return;
  }
  const auto it = entregadas_.find(pase);
  if (it == entregadas_.end()) {
    return;
  }
  it->second.admitida = true;
  consulta_->mandar(protocolo::RelayAdmitida{pase});
}

void PuenteRelay::cortar(const red::Direccion& ip, std::uint32_t segundos) {
  if (!anotada_ || !consulta_) {
    return;
  }
  const red::Direccion ip_normal = red::normalizada(ip);
  const bool existe = std::any_of(entregadas_.begin(), entregadas_.end(), [&](const auto& par) {
    return red::normalizada(par.second.ip) == ip_normal;
  });
  if (!existe) {
    return;
  }
  consulta_->mandar(protocolo::RelayCortar{ip, segundos});
}

void PuenteRelay::salio(const protocolo::Pase32& pase) {
  entregadas_.erase(pase);
}

void PuenteRelay::alta_de_voz(const protocolo::Pase32& pase, std::uint64_t numero) {
  if (!anotada_ || !consulta_) {
    return;
  }
  if (numero == 0 || entregadas_.find(pase) == entregadas_.end()) {
    return;
  }
  if (numeros_por_relay_.empty()) {
    ultimo_udp_ = {};
  }
  if (numeros_por_relay_.size() >= kNumerosPorRelay && numeros_por_relay_.count(numero) == 0) {
    return;
  }
  numeros_por_relay_.insert(numero);
  consulta_->mandar(protocolo::RelayAltaDeVoz{pase, numero});
}

void PuenteRelay::baja_de_voz(std::uint64_t numero) {
  if (!anotada_ || !consulta_) {
    return;
  }
  if (numeros_por_relay_.erase(numero) == 0) {
    return;
  }
  consulta_->mandar(protocolo::RelayBajaDeVoz{numero});
}

void PuenteRelay::codigos(const std::vector<HuellaLentaGuardada>& activos) {
  if (!anotada_ || !consulta_) {
    return;
  }

  const auto nuevo_final = std::remove_if(enviados_.begin(), enviados_.end(), [&](const auto& huella) {
    const bool sigue = std::any_of(activos.begin(), activos.end(), [&](const HuellaLentaGuardada& activo) {
      return activo.huella_lenta == huella;
    });
    if (!sigue) {
      protocolo::RelayQuitarCodigo mensaje{huella};
      consulta_->mandar(mensaje);
      cifrado::borrar(gsl::span<std::uint8_t>(mensaje.huella_lenta.data(), static_cast<std::ptrdiff_t>(mensaje.huella_lenta.size())));
      return true;
    }
    return false;
  });

  for (auto it = nuevo_final; it != enviados_.end(); ++it) {
    cifrado::borrar(gsl::span<std::uint8_t>(it->data(), static_cast<std::ptrdiff_t>(it->size())));
  }
  enviados_.erase(nuevo_final, enviados_.end());

  for (const auto& activo : activos) {
    if (enviados_.size() >= kCodigosPorRelay) {
      break;
    }
    if (std::find(enviados_.begin(), enviados_.end(), activo.huella_lenta) == enviados_.end()) {
      protocolo::RelayAnotarCodigo mensaje{activo.huella_lenta, activo.vence_ms, activo.prueba};
      consulta_->mandar(mensaje);
      cifrado::borrar(gsl::span<std::uint8_t>(mensaje.huella_lenta.data(), static_cast<std::ptrdiff_t>(mensaje.huella_lenta.size())));
      enviados_.push_back(activo.huella_lenta);
    }
  }
}

bool PuenteRelay::pide_codigos() {
  return std::exchange(pedir_codigos_, false);
}

std::optional<cifrado::Huella::Bytes> PuenteRelay::anotado_en() const {
  if (!anotada_ || !consulta_) {
    return std::nullopt;
  }
  return consulta_->relay().huella;
}

std::uint16_t PuenteRelay::ms_al_relay() const {
  return anotada_ && consulta_ ? consulta_->ms_al_relay() : protocolo::kSinMedir;
}

}
