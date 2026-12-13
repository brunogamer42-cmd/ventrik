#include "directory/buzon.h"
#include "relay/filtros.h"

#include <algorithm>
#include <chrono>
#include <cmath>

namespace ventrik::directorio {

namespace {

std::uint32_t espera_redondeada(double segundos) {
  if (segundos < 1.0) segundos = 1.0;
  return static_cast<std::uint32_t>(std::ceil(segundos));
}

void purgar_vencidos(std::vector<Instante>& instantes, Instante ahora, std::chrono::minutes duracion) {
  instantes.erase(std::remove_if(instantes.begin(), instantes.end(),
                     [ahora, duracion](Instante instante) { return ahora - instante >= duracion; }),
      instantes.end());
}

}

Buzon::Buzon(const OpcionesDirectorio& opciones)
    : duracion_(opciones.ventana_de_reportes) {
  reportes_.por_ip = opciones.reportes_por_ip;
  reportes_.en_total = opciones.reportes_en_total;
  reportes_.por_48 = kReportesPorBloque48;
  consultas_.por_ip = opciones.consultas_de_reportes_por_ip;
  consultas_.en_total = opciones.consultas_de_reportes_en_total;
  consultas_.por_48 = 0;
}

std::optional<std::uint32_t> Buzon::reportar(const red::Direccion& origen, Instante ahora) {
  return pasar(reportes_, origen, ahora);
}

std::optional<std::uint32_t> Buzon::consultar(const red::Direccion& origen, Instante ahora) {
  return pasar(consultas_, origen, ahora);
}

std::size_t Buzon::soltar_recibidos() {
  const std::size_t recibidos = recibidos_;
  recibidos_ = 0;
  return recibidos;
}

std::optional<std::uint32_t> Buzon::pasar(Ventana& ventana, const red::Direccion& origen, Instante ahora) {
  while (!ventana.todas.empty() && ahora - ventana.todas.front() >= duracion_) {
    ventana.todas.pop_front();
  }

  if (ahora - ventana.ultima_purga >= std::chrono::minutes(1)) {
    for (auto& entrada : ventana.de_cada_ip) purgar_vencidos(entrada.second, ahora, duracion_);
    for (auto& entrada : ventana.de_cada_48) purgar_vencidos(entrada.second, ahora, duracion_);
    for (auto iter = ventana.de_cada_ip.begin(); iter != ventana.de_cada_ip.end();) {
      if (iter->second.empty()) iter = ventana.de_cada_ip.erase(iter);
      else ++iter;
    }
    for (auto iter = ventana.de_cada_48.begin(); iter != ventana.de_cada_48.end();) {
      if (iter->second.empty()) iter = ventana.de_cada_48.erase(iter);
      else ++iter;
    }
    ventana.ultima_purga = ahora;
  }

  const red::ClaveDeIp clave = servidor::clave_de_tope(origen);
  const bool hay_clave48 = origen.familia == red::Familia::ipv6 && ventana.por_48 > 0;
  const red::ClaveDeIp clave48 = hay_clave48 ? relay::bloque_de(origen, 48) : red::ClaveDeIp{};

  const bool necesita_ip = ventana.de_cada_ip.find(clave) == ventana.de_cada_ip.end();
  const bool necesita_48 = hay_clave48 && ventana.de_cada_48.find(clave48) == ventana.de_cada_48.end();

  if ((necesita_ip && ventana.de_cada_ip.size() >= kMaximoIpsDeTopes) ||
      (necesita_48 && ventana.de_cada_48.size() >= kMaximoIpsDeTopes)) {
    for (auto& entrada : ventana.de_cada_ip) purgar_vencidos(entrada.second, ahora, duracion_);
    for (auto& entrada : ventana.de_cada_48) purgar_vencidos(entrada.second, ahora, duracion_);
    for (auto iter = ventana.de_cada_ip.begin(); iter != ventana.de_cada_ip.end();) {
      if (iter->second.empty()) iter = ventana.de_cada_ip.erase(iter);
      else ++iter;
    }
    for (auto iter = ventana.de_cada_48.begin(); iter != ventana.de_cada_48.end();) {
      if (iter->second.empty()) iter = ventana.de_cada_48.erase(iter);
      else ++iter;
    }
    const bool sigue_ip = necesita_ip && ventana.de_cada_ip.size() >= kMaximoIpsDeTopes;
    const bool sigue_48 = necesita_48 && ventana.de_cada_48.size() >= kMaximoIpsDeTopes;
    if (sigue_ip || sigue_48) {
      if (ventana.todas.empty()) {
        return static_cast<std::uint32_t>(std::chrono::seconds(duracion_).count());
      }
      return espera_redondeada(std::chrono::duration<double>(ventana.todas.front() + duracion_ - ahora).count());
    }
  }

  auto& lista_ip = ventana.de_cada_ip[clave];
  purgar_vencidos(lista_ip, ahora, duracion_);
  if (!lista_ip.empty() && lista_ip.size() >= ventana.por_ip) {
    const auto mas_viejo = std::min_element(lista_ip.begin(), lista_ip.end());
    return espera_redondeada(std::chrono::duration<double>(*mas_viejo + duracion_ - ahora).count());
  }

  if (hay_clave48) {
    auto& lista48 = ventana.de_cada_48[clave48];
    purgar_vencidos(lista48, ahora, duracion_);
    if (!lista48.empty() && lista48.size() >= ventana.por_48) {
      const auto mas_viejo = std::min_element(lista48.begin(), lista48.end());
      return espera_redondeada(std::chrono::duration<double>(*mas_viejo + duracion_ - ahora).count());
    }
  }

  if (ventana.todas.size() >= ventana.en_total) {
    return espera_redondeada(std::chrono::duration<double>(ventana.todas.front() + duracion_ - ahora).count());
  }

  lista_ip.push_back(ahora);
  if (hay_clave48) ventana.de_cada_48[clave48].push_back(ahora);
  ventana.todas.push_back(ahora);
  return std::nullopt;
}

}
