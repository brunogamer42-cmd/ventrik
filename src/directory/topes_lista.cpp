#include "directory/topes_directorio.h"

#include "relay/filtros.h"
#include <algorithm>
#include <chrono>
#include <cmath>

namespace ventrik::directorio {

namespace {

double segundos_desde(Instante desde, Instante hasta) {
  return hasta < desde ? 0.0 : std::chrono::duration<double>(hasta - desde).count();
}

std::uint32_t espera_redondeada(double segundos) {
  if (segundos < 1.0) segundos = 1.0;
  return static_cast<std::uint32_t>(std::ceil(segundos));
}

std::uint32_t segundos_de_ventana(const OpcionesDirectorio& opciones) {
  auto segundos = std::chrono::duration_cast<std::chrono::seconds>(opciones.ventana_de_listas).count();
  if (segundos < 1) segundos = 1;
  return static_cast<std::uint32_t>(segundos);
}

void purgar_vencidos(std::vector<Instante>& instantes, Instante ahora, const OpcionesDirectorio& opciones) {
  instantes.erase(std::remove_if(instantes.begin(), instantes.end(),
                     [ahora, &opciones](Instante instante) { return ahora - instante >= opciones.ventana_de_listas; }),
      instantes.end());
}

}

TopesDeLista::TopesDeLista(const OpcionesDirectorio& opciones, Instante ahora)
    : opciones_(opciones), bytes_libres_(opciones.bytes_de_lista_por_minuto), ultima_(ahora) {}

std::optional<std::uint32_t> TopesDeLista::pedir(const red::Direccion& origen, std::size_t bytes, Instante ahora) {
  const double capacidad = opciones_.bytes_de_lista_por_minuto;
  if (ahora >= ultima_) bytes_libres_ = std::min(capacidad, bytes_libres_ + segundos_desde(ultima_, ahora) * capacidad / 60.0);
  ultima_ = ahora;
  const red::ClaveDeIp clave = servidor::clave_de_tope(origen);
  auto it = por_ip_.find(clave);
  if (it == por_ip_.end() && por_ip_.size() >= kMaximoIpsDeTopes) {
    for (auto& entrada : por_ip_) purgar_vencidos(entrada.second, ahora, opciones_);
    for (auto iter = por_ip_.begin(); iter != por_ip_.end();) {
      if (iter->second.empty()) iter = por_ip_.erase(iter);
      else ++iter;
    }
    if (por_ip_.size() >= kMaximoIpsDeTopes) return segundos_de_ventana(opciones_);
  }
  auto& lista_ip = por_ip_[clave];
  purgar_vencidos(lista_ip, ahora, opciones_);
  std::optional<std::uint32_t> espera_ip;
  if (!lista_ip.empty() && lista_ip.size() >= opciones_.listas_por_ip) {
    const auto mas_viejo = std::min_element(lista_ip.begin(), lista_ip.end());
    espera_ip = espera_redondeada(std::chrono::duration<double>(*mas_viejo + opciones_.ventana_de_listas - ahora).count());
  }
  std::optional<std::uint32_t> espera_bytes;
  const double necesario = std::min(static_cast<double>(bytes), capacidad);
  if (bytes_libres_ < necesario) {
    espera_bytes = capacidad <= 0.0 ? espera_redondeada(0.0)
                                    : espera_redondeada((necesario - bytes_libres_) * 60.0 / capacidad);
  }
  if (espera_ip || espera_bytes) {
    if (espera_ip && espera_bytes) return std::max(*espera_ip, *espera_bytes);
    return espera_ip ? *espera_ip : *espera_bytes;
  }
  bytes_libres_ -= static_cast<double>(bytes);
  lista_ip.push_back(ahora);
  return std::nullopt;
}

TopesDeConsultas::TopesDeConsultas(const OpcionesDirectorio& opciones) : opciones_(opciones) {}

std::optional<LugarDeConsulta> TopesDeConsultas::entrar(const red::Direccion& origen, bool tiene_ficha) {
  const red::ClaveDeIp ip = servidor::clave_de_tope(origen);
  const std::uint8_t bits = static_cast<std::uint8_t>(origen.familia == red::Familia::ipv4 ? 24 : 48);
  const red::ClaveDeIp bloque = relay::bloque_de(origen, bits);
  auto it_ip = por_ip_.find(ip);
  if (it_ip != por_ip_.end() && it_ip->second >= opciones_.consultas_por_ip) return std::nullopt;
  auto it_bloque = por_bloque_.find(bloque);
  if (it_bloque != por_bloque_.end() && it_bloque->second >= opciones_.consultas_por_bloque) return std::nullopt;
  const std::size_t reservadas_efectivas = std::min(opciones_.consultas_reservadas, opciones_.consultas_en_total);
  bool reservada = false;
  if (comunes_ < opciones_.consultas_en_total - reservadas_efectivas) {
    ++comunes_;
  } else if (tiene_ficha && reservadas_ < reservadas_efectivas) {
    ++reservadas_;
    reservada = true;
  } else {
    return std::nullopt;
  }
  ++por_ip_[ip];
  ++por_bloque_[bloque];
  return LugarDeConsulta{ip, bloque, reservada};
}

FaltaDeLugar TopesDeConsultas::falta(const red::Direccion& origen, bool tiene_ficha) const {
  const auto it_ip = por_ip_.find(servidor::clave_de_tope(origen));
  if (it_ip != por_ip_.end() && it_ip->second >= opciones_.consultas_por_ip) return FaltaDeLugar::ip;
  const std::uint8_t bits = static_cast<std::uint8_t>(origen.familia == red::Familia::ipv4 ? 24 : 48);
  const auto it_bloque = por_bloque_.find(relay::bloque_de(origen, bits));
  if (it_bloque != por_bloque_.end() && it_bloque->second >= opciones_.consultas_por_bloque) return FaltaDeLugar::bloque;
  const std::size_t reservadas_efectivas = std::min(opciones_.consultas_reservadas, opciones_.consultas_en_total);
  if (comunes_ < opciones_.consultas_en_total - reservadas_efectivas) return FaltaDeLugar::nada;
  if (!tiene_ficha) return FaltaDeLugar::comunes;
  return reservadas_ < reservadas_efectivas ? FaltaDeLugar::nada : FaltaDeLugar::todas;
}

void TopesDeConsultas::salir(const LugarDeConsulta& lugar) {
  auto it_ip = por_ip_.find(lugar.ip);
  if (it_ip != por_ip_.end()) {
    if (it_ip->second > 1) --it_ip->second;
    else por_ip_.erase(it_ip);
  }
  auto it_bloque = por_bloque_.find(lugar.bloque);
  if (it_bloque != por_bloque_.end()) {
    if (it_bloque->second > 1) --it_bloque->second;
    else por_bloque_.erase(it_bloque);
  }
  if (lugar.reservada) { if (reservadas_ > 0) --reservadas_; }
  else if (comunes_ > 0) --comunes_;
}

bool TopesDeConsultas::empezar_lista() {
  if (listas_ >= opciones_.listas_a_la_vez) return false;
  ++listas_;
  return true;
}

void TopesDeConsultas::terminar_lista() { if (listas_ > 0) --listas_; }

std::size_t TopesDeConsultas::cuantas() const { return comunes_ + reservadas_; }

}
