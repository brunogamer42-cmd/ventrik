#include "server/proteccion.h"

#include <algorithm>
#include <chrono>
#include <map>
#include <utility>
#include <vector>

namespace ventrik::servidor {

namespace {

bool es_ipv4(const red::ClaveDeIp& clave) {
  return clave[10] == 0xFF && clave[11] == 0xFF;
}

red::ClaveDeIp bloque_de(red::ClaveDeIp clave, std::size_t bytes) {
  std::fill(clave.begin() + static_cast<std::ptrdiff_t>(bytes), clave.end(), std::uint8_t{0});
  return clave;
}

bool mismo_48(const red::ClaveDeIp& una, const red::ClaveDeIp& otra) {
  return std::equal(una.begin(), una.begin() + 6, otra.begin());
}

}

bool Cubeta::tomar(Instante ahora) {
  const std::chrono::duration<double> pasado = ahora - ultima_;
  fichas_ = std::min(rafaga_, fichas_ + std::max(0.0, pasado.count()) * por_segundo_);
  ultima_ = ahora;
  if (fichas_ < 1) {
    return false;
  }
  fichas_ -= 1;
  return true;
}

Proteccion::Proteccion(OpcionesProteccion opciones)
    : opciones_(std::move(opciones)),
      total_(opciones_.rafaga_total, opciones_.saludos_por_segundo_total),
      reserva_(opciones_.rafaga_reserva, opciones_.reserva_por_segundo),
      bloques_sin_lugar_(opciones_.rafaga_por_bloque_48, opciones_.conexiones_por_segundo_por_bloque_48) {
  sin_lugar_.conexiones = Cubeta(opciones_.rafaga_por_ip, opciones_.conexiones_por_segundo_por_ip);
  sin_lugar_.chat = Cubeta(opciones_.rafaga_chat_por_ip, opciones_.chat_por_segundo_por_ip);
}

red::ClaveDeIp clave_de_tope(const red::Direccion& direccion) {
  red::ClaveDeIp clave = red::clave_de_ip(direccion);
  if (red::normalizada(direccion).familia != red::Familia::ipv4) {
    std::fill(clave.begin() + 8, clave.end(), std::uint8_t{0});
  }
  return clave;
}

Proteccion::Ip Proteccion::nueva_ip(Instante ahora) const {
  Ip nueva;
  nueva.conexiones = Cubeta(opciones_.rafaga_por_ip, opciones_.conexiones_por_segundo_por_ip, ahora);
  nueva.chat = Cubeta(opciones_.rafaga_chat_por_ip, opciones_.chat_por_segundo_por_ip, ahora);
  nueva.ultimo_uso = ahora;
  return nueva;
}

const Proteccion::Ip* Proteccion::buscar(const red::ClaveDeIp& clave) const {
  for (const auto* mapa : {&conocidas_, &nuevas_}) {
    const auto encontrada = mapa->find(clave);
    if (encontrada != mapa->end()) {
      return &encontrada->second;
    }
  }
  return nullptr;
}

Proteccion::Ip* Proteccion::registro_de(const red::ClaveDeIp& clave, Instante ahora) {
  for (auto* mapa : {&conocidas_, &nuevas_}) {
    const auto encontrada = mapa->find(clave);
    if (encontrada != mapa->end()) {
      return &encontrada->second;
    }
  }
  if (nuevas_.size() >= opciones_.ips_recordadas) {
    limpiar(ahora);
    if (nuevas_.size() >= opciones_.ips_recordadas) {
      return nullptr;
    }
  }
  if (!es_ipv4(clave)) {
    std::size_t cuenta = 0;
    auto otra = nuevas_.lower_bound(bloque_de(clave, 6));
    while (otra != nuevas_.end() && mismo_48(otra->first, clave) && cuenta < opciones_.ips_por_bloque_48) {
      ++cuenta;
      ++otra;
    }
    if (cuenta >= opciones_.ips_por_bloque_48) {
      return nullptr;
    }
  }
  return &nuevas_.emplace(clave, nueva_ip(ahora)).first->second;
}

void Proteccion::limpiar(Instante ahora) {
  if (ahora - ultima_limpieza_ < std::chrono::seconds(1)) {
    return;
  }
  ultima_limpieza_ = ahora;
  const auto borrar_quietos = [this, ahora](std::map<red::ClaveDeIp, Ip>& mapa) {
    for (auto registro = mapa.begin(); registro != mapa.end();) {
      const Ip& datos = registro->second;
      if (ahora - datos.ultimo_uso > opciones_.ventana_de_fallas && ahora >= datos.bloqueada_hasta &&
          ahora >= datos.conocida_hasta) {
        registro = mapa.erase(registro);
      } else {
        ++registro;
      }
    }
  };
  borrar_quietos(nuevas_);
  borrar_quietos(conocidas_);
  for (auto bloque = bloques_.begin(); bloque != bloques_.end();) {
    if (ahora - bloque->second.ultimo_uso > opciones_.ventana_de_fallas &&
        ahora >= bloque->second.bloqueada_hasta) {
      bloque = bloques_.erase(bloque);
    } else {
      ++bloque;
    }
  }
}

bool Proteccion::bloques_dejan(const red::ClaveDeIp& clave, Instante ahora) {
  struct Tope {
    std::uint8_t bits;
    red::ClaveDeIp bloque;
    double rafaga;
    double por_segundo;
  };
  std::vector<Tope> topes;
  if (es_ipv4(clave)) {
    topes.push_back({24, bloque_de(clave, 15), opciones_.rafaga_por_bloque_24, opciones_.conexiones_por_segundo_por_bloque_24});
  } else {
    topes.push_back({56, bloque_de(clave, 7), opciones_.rafaga_por_bloque_56, opciones_.conexiones_por_segundo_por_bloque_56});
    topes.push_back({48, bloque_de(clave, 6), opciones_.rafaga_por_bloque_48, opciones_.conexiones_por_segundo_por_bloque_48});
  }
  std::vector<Bloque*> usados;
  std::vector<std::pair<std::pair<std::uint8_t, red::ClaveDeIp>, Bloque>> nuevos;
  for (const Tope& tope : topes) {
    if (tope.rafaga <= 0) {
      continue;
    }
    const std::pair<std::uint8_t, red::ClaveDeIp> llave{tope.bits, tope.bloque};
    auto encontrado = bloques_.find(llave);
    if (encontrado != bloques_.end()) {
      if (!encontrado->second.conexiones.tomar(ahora)) {
        return false;
      }
      usados.push_back(&encontrado->second);
      continue;
    }
    if (tope.bits == 56) {
      std::size_t cuenta = 0;
      auto entrada = bloques_.lower_bound(std::make_pair(std::uint8_t{56}, bloque_de(clave, 6)));
      while (entrada != bloques_.end() && entrada->first.first == 56 && mismo_48(entrada->first.second, clave) &&
             cuenta < opciones_.bloques_56_por_bloque_48) {
        ++cuenta;
        ++entrada;
      }
      if (cuenta >= opciones_.bloques_56_por_bloque_48) {
        continue;
      }
    }
    Bloque nuevo{Cubeta(tope.rafaga, tope.por_segundo, ahora), ahora};
    if (!nuevo.conexiones.tomar(ahora)) {
      return false;
    }
    nuevos.push_back(std::make_pair(llave, std::move(nuevo)));
  }
  for (Bloque* usado : usados) {
    usado->ultimo_uso = ahora;
  }
  bool sin_lugar = false;
  for (auto& nuevo : nuevos) {
    if (bloques_.size() >= opciones_.bloques_recordados) {
      limpiar(ahora);
    }
    if (bloques_.size() >= opciones_.bloques_recordados) {
      sin_lugar = true;
    } else {
      bloques_.insert(std::move(nuevo));
    }
  }
  return !sin_lugar || bloques_sin_lugar_.tomar(ahora);
}

bool Proteccion::bloque_bloqueado(const red::ClaveDeIp& clave, Instante ahora) const {
  if (es_ipv4(clave)) {
    return false;
  }
  const auto llave56 = std::make_pair(std::uint8_t{56}, bloque_de(clave, 7));
  const auto encontrado56 = bloques_.find(llave56);
  if (encontrado56 != bloques_.end() && ahora < encontrado56->second.bloqueada_hasta) {
    return true;
  }
  const auto llave48 = std::make_pair(std::uint8_t{48}, bloque_de(clave, 6));
  const auto encontrado48 = bloques_.find(llave48);
  if (encontrado48 != bloques_.end() && ahora < encontrado48->second.bloqueada_hasta) {
    return true;
  }
  return false;
}

bool Proteccion::avisar_una_vez(Instante& avisada_hasta, Instante ahora) const {
  if (ahora < avisada_hasta) {
    return false;
  }
  avisada_hasta = ahora + opciones_.silencio_entre_avisos;
  return true;
}

Veredicto Proteccion::nueva_conexion(const red::Direccion& ip, Instante ahora) {
  const red::ClaveDeIp clave = clave_de_tope(ip);
  Veredicto veredicto;
  const Ip* previo = buscar(clave);
  const bool nueva = previo == nullptr;
  if ((nueva || ahora >= previo->conocida_hasta) && bloque_bloqueado(clave, ahora)) {
    veredicto.decision = Decision::bloqueada;
    veredicto.avisar = avisar_una_vez(bloques_avisados_hasta_, ahora);
    return veredicto;
  }
  if (nueva && !bloques_dejan(clave, ahora)) {
    veredicto.decision = Decision::demasiado_rapido;
    veredicto.avisar = avisar_una_vez(bloques_avisados_hasta_, ahora);
    return veredicto;
  }
  Ip* registro = registro_de(clave, ahora);
  if (registro == nullptr) {
    registro = &sin_lugar_;
  }
  if (ahora < registro->bloqueada_hasta) {
    veredicto.decision = Decision::bloqueada;
    veredicto.avisar = avisar_una_vez(registro->avisada_hasta, ahora);
    return veredicto;
  }
  if (!registro->conexiones.tomar(ahora)) {
    veredicto.decision = Decision::demasiado_rapido;
    veredicto.avisar = avisar_una_vez(registro->avisada_hasta, ahora);
    return veredicto;
  }
  if (!nueva && ahora >= registro->conocida_hasta && !bloques_dejan(clave, ahora)) {
    veredicto.decision = Decision::demasiado_rapido;
    veredicto.avisar = avisar_una_vez(bloques_avisados_hasta_, ahora);
    return veredicto;
  }
  registro->ultimo_uso = ahora;
  return veredicto;
}

Veredicto Proteccion::empezar_saludo(const red::Direccion& ip, Instante ahora) {
  Veredicto veredicto;
  if (total_.tomar(ahora)) {
    return veredicto;
  }
  if (conocida(ip, ahora) && reserva_.tomar(ahora)) {
    return veredicto;
  }
  veredicto.decision = Decision::ocupado;
  veredicto.avisar = avisar_una_vez(total_avisado_hasta_, ahora);
  return veredicto;
}

bool Proteccion::fallo(const red::Direccion& ip, Instante ahora) {
  const red::ClaveDeIp clave = clave_de_tope(ip);
  bool bloqueo = false;
  if (!es_ipv4(clave)) {
    const auto llave56 = std::make_pair(std::uint8_t{56}, bloque_de(clave, 7));
    auto entrada56 = bloques_.find(llave56);
    if (entrada56 != bloques_.end()) {
      if (entrada56->second.fallas == 0 || ahora - entrada56->second.primera_falla > opciones_.ventana_de_fallas) {
        entrada56->second.fallas = 0;
        entrada56->second.primera_falla = ahora;
      }
      if (++entrada56->second.fallas >= opciones_.fallas_para_bloquear_56) {
        entrada56->second.fallas = 0;
        entrada56->second.bloqueada_hasta = ahora + opciones_.tiempo_de_bloqueo;
        bloqueo = true;
      }
    }
    const auto llave48 = std::make_pair(std::uint8_t{48}, bloque_de(clave, 6));
    auto entrada48 = bloques_.find(llave48);
    if (entrada48 != bloques_.end()) {
      if (entrada48->second.fallas == 0 || ahora - entrada48->second.primera_falla > opciones_.ventana_de_fallas) {
        entrada48->second.fallas = 0;
        entrada48->second.primera_falla = ahora;
      }
      if (++entrada48->second.fallas >= opciones_.fallas_para_bloquear_48) {
        entrada48->second.fallas = 0;
        entrada48->second.bloqueada_hasta = ahora + opciones_.tiempo_de_bloqueo;
        bloqueo = true;
      }
    }
  }
  Ip* registro = registro_de(clave, ahora);
  if (registro == nullptr) {
    return bloqueo;
  }
  registro->conocida_hasta = Instante{};
  if (registro->fallas == 0 || ahora - registro->primera_falla > opciones_.ventana_de_fallas) {
    registro->fallas = 0;
    registro->primera_falla = ahora;
  }
  if (++registro->fallas < opciones_.fallas_para_bloquear) {
    return bloqueo;
  }
  registro->fallas = 0;
  registro->bloqueada_hasta = ahora + opciones_.tiempo_de_bloqueo;
  return true;
}

void Proteccion::saludo_completo(const red::Direccion& ip, Instante ahora) {
  const red::ClaveDeIp clave = clave_de_tope(ip);
  const auto ya_conocida = conocidas_.find(clave);
  if (ya_conocida != conocidas_.end()) {
    ya_conocida->second.conocida_hasta = ahora + opciones_.conocida_por;
    ya_conocida->second.ultimo_uso = ahora;
    return;
  }
  if (conocidas_.size() >= opciones_.conocidas_recordadas) {
    limpiar(ahora);
  }
  if (conocidas_.size() < opciones_.conocidas_recordadas) {
    Ip registro;
    const auto encontrada = nuevas_.find(clave);
    if (encontrada != nuevas_.end()) {
      registro = encontrada->second;
      nuevas_.erase(encontrada);
    } else {
      registro = nueva_ip(ahora);
    }
    registro.conocida_hasta = ahora + opciones_.conocida_por;
    registro.ultimo_uso = ahora;
    conocidas_.emplace(clave, registro);
    return;
  }
  Ip* registro = registro_de(clave, ahora);
  if (registro != nullptr) {
    registro->conocida_hasta = ahora + opciones_.conocida_por;
  }
}

bool Proteccion::conocida(const red::Direccion& ip, Instante ahora) const {
  const Ip* registro = buscar(clave_de_tope(ip));
  return registro != nullptr && ahora < registro->conocida_hasta;
}

bool Proteccion::puede_chatear(const red::Direccion& ip, Instante ahora) {
  Ip* registro = registro_de(clave_de_tope(ip), ahora);
  if (registro == nullptr) {
    registro = &sin_lugar_;
  }
  return registro->chat.tomar(ahora);
}

OpcionesProteccion proteccion_para(unsigned nucleos) {
  OpcionesProteccion opciones;
  if (nucleos <= 1) {
    opciones.saludos_por_segundo_total /= 2;
    opciones.rafaga_total /= 2;
    opciones.reserva_por_segundo /= 2;
    opciones.rafaga_reserva /= 2;
  }
  return opciones;
}

}
