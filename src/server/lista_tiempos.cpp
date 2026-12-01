#include "server/lista_publica.h"
#include "common/protocol/ping_publico.h"
#include <algorithm>

namespace ventrik::servidor {

std::chrono::seconds espera_sin_respuesta(std::uint32_t veces) {
  if (veces >= 6) {
    return kMaximaEsperaSinRespuesta;
  }
  std::uint32_t segundos = 60;
  for (std::uint32_t i = 1; i < veces; ++i) {
    segundos *= 2;
  }
  return std::chrono::seconds(segundos);
}

std::chrono::seconds espera_para_renovar(std::uint16_t segundos) {
  const std::chrono::seconds espera(segundos);
  if (espera < kMinimaEsperaParaRenovar) {
    return kMinimaEsperaParaRenovar;
  }
  if (espera > kMaximaEsperaParaRenovar) {
    return kMaximaEsperaParaRenovar;
  }
  return espera;
}

std::chrono::seconds espera_tras_negado(std::uint32_t segundos) {
  const std::chrono::seconds espera(segundos);
  if (espera < std::chrono::seconds(60)) {
    return std::chrono::seconds(60);
  }
  if (espera > kMaximaEsperaTrasNegado) {
    return kMaximaEsperaTrasNegado;
  }
  return espera;
}

TopePorIp::TopePorIp(double rafaga_por_ip, double por_segundo_por_ip, double rafaga_total, double por_segundo_total,
                     std::size_t maximo_ips, std::uint16_t puerto_minimo)
    : rafaga_por_ip_(rafaga_por_ip),
      por_segundo_por_ip_(por_segundo_por_ip),
      total_(rafaga_total, por_segundo_total),
      maximo_ips_(maximo_ips),
      puerto_minimo_(puerto_minimo) {}

bool TopePorIp::tomar(const red::Direccion& origen, Instante ahora) {
  if (origen.puerto < puerto_minimo_) {
    return false;
  }
  const IpDeTope ip = ip_de_tope(origen);
  auto it = por_ip_.find(ip);
  if (it == por_ip_.end() && por_ip_.size() >= maximo_ips_) {
    if (ultima_limpieza_ && ahora - *ultima_limpieza_ < std::chrono::seconds(1)) {
      return false;
    }
    ultima_limpieza_ = ahora;
    for (auto i = por_ip_.begin(); i != por_ip_.end();) {
      if (i->second.llena(ahora)) {
        i = por_ip_.erase(i);
      } else {
        ++i;
      }
    }
    if (por_ip_.size() >= maximo_ips_) {
      return false;
    }
  }
  if (it == por_ip_.end()) {
    it = por_ip_.emplace(ip, Cubeta(rafaga_por_ip_, por_segundo_por_ip_, ahora)).first;
  }
  if (!it->second.tomar(ahora)) {
    return false;
  }
  if (!total_.tomar(ahora)) {
    it->second.devolver();
    return false;
  }
  return true;
}

TopePorIp tope_de_ping_publico() {
  return TopePorIp(4, 1, static_cast<double>(protocolo::kMaximoPongsPorSegundo),
                   static_cast<double>(protocolo::kMaximoPongsPorSegundo),
                   static_cast<std::size_t>(protocolo::kMaximoIpsDePing),
                   static_cast<std::uint16_t>(protocolo::kPuertoMinimoDeOrigen));
}

TopePorIp tope_de_comprobaciones() {
  return TopePorIp(static_cast<double>(protocolo::kComprobacionesPorMinutoPorIp),
                   static_cast<double>(protocolo::kComprobacionesPorMinutoPorIp) / 60.0,
                   static_cast<double>(protocolo::kFirmasDeComprobacionPorMinuto),
                   static_cast<double>(protocolo::kFirmasDeComprobacionPorMinuto) / 60.0,
                   static_cast<std::size_t>(protocolo::kMaximoIpsDePing), 0);
}

}
