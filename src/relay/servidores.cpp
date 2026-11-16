#include "relay/servidores.h"
#include "relay/filtros.h"
#include "common/cifrado/inicio.h"
#include "common/cifrado/secreto.h"
#include <algorithm>
#include <iterator>
#include <utility>

namespace ventrik::relay {

ServidorAnotado::~ServidorAnotado() { cifrado::borrar(testigo); }

TablaDeServidores::TablaDeServidores(const OpcionesRelay& opciones, Instante ahora)
    : opciones_(opciones), nuevas_(opciones.anotaciones_por_minuto, opciones.anotaciones_por_minuto / 60.0, ahora) {}

bool TablaDeServidores::topes_dejan(const red::Direccion& ip) const {
  const std::uint8_t bits = static_cast<std::uint8_t>(ip.familia == red::Familia::ipv4 ? 24 : 56);
  const auto bloque = bloque_de(ip, bits);
  const auto bloque_48 = bloque_de(ip, 48);
  std::size_t por_ip = 0, por_bloque = 0, por_bloque_48 = 0;
  for (const auto& s : servidores_) {
    if (red::misma_ip(s->ip, ip)) ++por_ip;
    if (bloque_de(s->ip, bits) == bloque) ++por_bloque;
    if (bloque_de(s->ip, 48) == bloque_48) ++por_bloque_48;
  }
  return por_ip < opciones_.servidores_por_ip && por_bloque < opciones_.servidores_por_bloque && por_bloque_48 < opciones_.servidores_por_bloque_48;
}

bool TablaDeServidores::hay_cuota_para(const red::Direccion& ip, Instante ahora) {
  const red::ClaveDeIp clave = servidor::clave_de_tope(ip);
  auto it = cuota_por_ip_.find(clave);
  if (it != cuota_por_ip_.end()) return !it->second.agotada(ahora);
  if (cuota_por_ip_.size() >= kMaximoCuotasPorIp) {
    auto candidato = cuota_por_ip_.end();
    for (auto i = cuota_por_ip_.begin(); i != cuota_por_ip_.end(); ++i) {
      const red::ClaveDeIp clave_actual = i->first;
      const bool usada = std::any_of(servidores_.begin(), servidores_.end(), [clave_actual](const auto& s) { return servidor::clave_de_tope(s->ip) == clave_actual; });
      if (usada || i->second.agotada(ahora)) continue;
      if (candidato == cuota_por_ip_.end() || i->second.usados(ahora) < candidato->second.usados(ahora)) candidato = i;
    }
    if (candidato == cuota_por_ip_.end()) return false;
    cuota_por_ip_.erase(candidato);
  }
  cuota_por_ip_.emplace(clave, CuotaDiaria(opciones_.cuota_diaria_ip));
  return true;
}

bool TablaDeServidores::cubetas_dejan(const red::Direccion& ip, Instante ahora) {
  const bool v4 = ip.familia == red::Familia::ipv4;
  const std::size_t cuantos = v4 ? 2u : 3u;
  const std::array<std::pair<std::uint8_t, std::size_t>, 3> niveles{{{static_cast<std::uint8_t>(v4 ? 24 : 48), v4 ? opciones_.servidores_por_bloque : opciones_.servidores_por_bloque_48},
                                                                      {static_cast<std::uint8_t>(v4 ? 32 : 56), v4 ? opciones_.servidores_por_ip : opciones_.servidores_por_bloque},
                                                                      {std::uint8_t{64}, opciones_.servidores_por_ip}}};
  std::array<std::pair<std::uint8_t, red::ClaveDeIp>, 3> llaves{};
  std::array<servidor::Cubeta, 3> cubetas{};
  for (std::size_t n = 0; n < cuantos; ++n) {
    llaves[n] = std::make_pair(niveles[n].first, bloque_de(ip, niveles[n].first));
    const auto it = anotaciones_por_bloque_.find(llaves[n]);
    cubetas[n] = it != anotaciones_por_bloque_.end() ? it->second : servidor::Cubeta(2.0 * static_cast<double>(niveles[n].second), opciones_.anotaciones_por_minuto / 300.0, ahora);
    if (!cubetas[n].tomar(ahora)) return false;
  }
  const auto faltan = [&] {
    return static_cast<std::size_t>(std::count_if(llaves.begin(), llaves.begin() + static_cast<std::ptrdiff_t>(cuantos), [&](const auto& llave) { return anotaciones_por_bloque_.count(llave) == 0; }));
  };
  if (anotaciones_por_bloque_.size() + faltan() > kMaximoCubetasDeAnotar) {
    for (auto i = anotaciones_por_bloque_.begin(); i != anotaciones_por_bloque_.end();) {
      if (i->second.llena(ahora)) i = anotaciones_por_bloque_.erase(i); else ++i;
    }
  }
  if (anotaciones_por_bloque_.size() + faltan() > kMaximoCubetasDeAnotar) return false;
  if (servidores_.size() >= opciones_.casi_lleno && !nuevas_.tomar(ahora)) return false;
  for (std::size_t n = 0; n < cuantos; ++n) anotaciones_por_bloque_[llaves[n]] = cubetas[n];
  return true;
}

ResultadoAnotar TablaDeServidores::anotar(const cifrado::Huella::Bytes& huella, const red::Direccion& ip, std::uint32_t consulta, Instante ahora) {
  ResultadoAnotar resultado;
  std::array<std::uint8_t, protocolo::kBytesTestigo> testigo{};
  struct Limpiar { std::array<std::uint8_t, protocolo::kBytesTestigo>& b; explicit Limpiar(std::array<std::uint8_t, protocolo::kBytesTestigo>& x) : b(x) {} ~Limpiar() { cifrado::borrar(b); } } limpiar(testigo);
  if (cifrado::aleatorio(nullptr, testigo.data(), testigo.size()) != 0) return resultado;
  if (ServidorAnotado* viejo = por_huella(huella)) {
    if (!red::misma_ip(viejo->ip, ip) && !topes_dejan(ip)) return resultado;
    if (!hay_cuota_para(ip, ahora)) { resultado.anotacion = Anotacion::cuota; return resultado; }
    resultado.consulta_vieja = viejo->consulta;
    viejo->consulta = consulta; viejo->ip = ip; viejo->testigo = testigo;
    resultado.anotacion = Anotacion::reemplazo; resultado.servidor = viejo;
    return resultado;
  }
  if (!topes_dejan(ip)) { resultado.anotacion = Anotacion::lleno; return resultado; }
  std::optional<std::size_t> ceder;
  if (servidores_.size() >= opciones_.servidores) { ceder = lugar_para_ceder(ahora); if (!ceder) { resultado.anotacion = Anotacion::lleno; return resultado; } }
  if (!cubetas_dejan(ip, ahora)) { resultado.anotacion = Anotacion::demasiado_rapido; return resultado; }
  if (!hay_cuota_para(ip, ahora)) { resultado.anotacion = Anotacion::cuota; return resultado; }
  if (ceder) { resultado.consulta_cedida = servidores_[*ceder]->consulta; servidores_.erase(servidores_.begin() + static_cast<std::ptrdiff_t>(*ceder)); }
  auto nuevo = std::make_unique<ServidorAnotado>();
  nuevo->id = proximo_id_++;
  if (proximo_id_ == 0) proximo_id_ = 1;
  nuevo->huella = huella; nuevo->ip = ip; nuevo->consulta = consulta; nuevo->testigo = testigo;
  nuevo->velocidad = CubetaDeBytes(opciones_.bytes_por_segundo_servidor, ahora);
  nuevo->velocidad_otras = CubetaDeBytes(opciones_.bytes_por_segundo_otras, ahora);
  nuevo->cuota = CuotaDiaria(opciones_.cuota_diaria_servidor);
  nuevo->anotado = ahora;
  resultado.servidor = nuevo.get(); resultado.anotacion = Anotacion::anotado;
  servidores_.push_back(std::move(nuevo));
  return resultado;
}

}
