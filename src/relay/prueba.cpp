#include "relay/prueba.h"
#include "common/cifrado/inicio.h"
#include "common/cifrado/secreto.h"
#include <algorithm>
#include <chrono>
#include <iterator>
#include <utility>

namespace ventrik::relay {

namespace {

bool es_esta_pc(const red::Direccion& ip) {
  if (ip.familia == red::Familia::ipv4) {
    return (ip.ipv4 >> 24) == 127u;
  }
  for (std::size_t i = 0; i < 15; ++i) {
    if (ip.ipv6[i] != 0) {
      return false;
    }
  }
  return ip.ipv6[15] == 1;
}

}

PruebasDePuerto::PruebasDePuerto(const OpcionesRelay& opciones, Instante ahora)
    : opciones_(opciones),
      total_(opciones.pruebas_por_hora_total, opciones.pruebas_por_hora_total / 3600.0, ahora) {}

PruebasDePuerto::Prueba::~Prueba() {
  cifrado::borrar(numero);
  cifrado::borrar(eco);
}

InicioDePrueba PruebasDePuerto::pedir(std::uint32_t consulta, const red::Direccion& origen,
                                     const protocolo::RelayPedirPrueba& pedido,
                                     gsl::span<const red::Subred> redes,
                                     protocolo::NumeroDePrueba& numero, Instante ahora) {
  red::Direccion destino = red::normalizada(origen);
  destino.puerto = pedido.puerto;

  if (!opciones_.probar_esta_pc) {
    if (es_esta_pc(destino)) {
      return InicioDePrueba::misma_red;
    }
    for (const red::Subred& subred : redes) {
      if (red::en_la_subred(destino, subred)) {
        return InicioDePrueba::misma_red;
      }
    }
  }

  olvidar(consulta);
  if (pruebas_.size() >= opciones_.pruebas_a_la_vez) {
    return InicioDePrueba::ocupado;
  }

  const red::ClaveDeIp clave = servidor::clave_de_tope(destino);
  auto lugar = por_ip_.find(clave);
  servidor::Cubeta de_ip = lugar != por_ip_.end()
                               ? lugar->second
                               : servidor::Cubeta(opciones_.pruebas_por_hora_por_ip,
                                                  opciones_.pruebas_por_hora_por_ip / 3600.0, ahora);
  servidor::Cubeta total = total_;
  if (!de_ip.tomar(ahora) || !total.tomar(ahora)) {
    return InicioDePrueba::demasiadas;
  }
  if (lugar == por_ip_.end()) {
    if (por_ip_.size() >= kMaximoIpsDePrueba) {
      for (auto it = por_ip_.begin(); it != por_ip_.end();) {
        it = it->second.llena(ahora) ? por_ip_.erase(it) : std::next(it);
      }
    }
    if (por_ip_.size() >= kMaximoIpsDePrueba) {
      return InicioDePrueba::demasiadas;
    }
    lugar = por_ip_.emplace(clave, de_ip).first;
  } else {
    lugar->second = de_ip;
  }
  total_ = total;

  auto nueva = std::make_unique<Prueba>();
  nueva->consulta = consulta;
  nueva->destino = destino;
  nueva->tcp = pedido.tcp;
  nueva->udp = pedido.udp;
  nueva->vence = ahora + std::chrono::seconds(60);
  if (cifrado::aleatorio(nullptr, nueva->numero.data(), nueva->numero.size()) != 0) {
    return InicioDePrueba::ocupado;
  }

  numero = nueva->numero;
  pruebas_.push_back(std::move(nueva));
  return InicioDePrueba::numero;
}

bool PruebasDePuerto::probar(std::uint32_t consulta, Instante ahora) {
  for (const auto& prueba : pruebas_) {
    if (prueba->consulta == consulta && !prueba->probando && ahora < prueba->vence) {
      prueba->probando = true;
      if (prueba->tcp) {
        prueba->conexion = red::empezar_a_conectar(prueba->destino);
        prueba->fin_tcp = ahora + std::chrono::seconds(5);
        if (!prueba->conexion.valido()) {
          prueba->resultado.tcp = protocolo::ResultadoDePrueba::no_responde;
        }
      }
      if (prueba->udp) {
        prueba->proximo_udp = ahora;
        prueba->fin_udp = ahora + std::chrono::seconds(3);
      }
      return true;
    }
  }
  return false;
}

void PruebasDePuerto::olvidar(std::uint32_t consulta) {
  pruebas_.erase(std::remove_if(pruebas_.begin(), pruebas_.end(),
                                [consulta](const std::unique_ptr<Prueba>& prueba) {
                                  return prueba->consulta == consulta;
                                }),
                 pruebas_.end());
}

}
