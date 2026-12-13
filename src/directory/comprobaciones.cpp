#include "directory/comprobaciones.h"
#include "common/cifrado/inicio.h"
#include "common/protocol/directorio_mensajes.h"
#include "common/protocol/relay.h"
#include "relay/enchufes.h"
#include "server/proteccion.h"
#include <algorithm>
#include <chrono>

namespace ventrik::directorio {

namespace {
constexpr std::size_t kAbiertasPorDestino = 4;
constexpr std::chrono::seconds kVentanaDeCortes{60};
}

Comprobaciones::Comprobaciones(const Huella& huella_del_directorio, const OpcionesDirectorio& opciones)
    : huella_(huella_del_directorio), opciones_(opciones) {}

red::ClaveDeIp Comprobaciones::clave_de_destino(const red::Direccion& destino) {
  red::ClaveDeIp clave = servidor::clave_de_tope(destino);
  if (clave[10] == 0xFF && clave[11] == 0xFF && clave[12] == 127) {
    clave[0] = static_cast<std::uint8_t>(destino.puerto >> 8);
    clave[1] = static_cast<std::uint8_t>(destino.puerto & 0xFF);
  }
  return clave;
}

std::optional<Instante> Comprobaciones::espera_para(const red::Direccion& destino, const PorComprobar& pedido, Instante ahora) const {
  std::optional<Instante> resultado;
  auto proponer = [&resultado](Instante cuando) {
    if (!resultado.has_value() || cuando < *resultado) {
      resultado = cuando;
    }
  };

  const auto clave = clave_de_destino(destino);
  const auto it = destinos_.find(clave);
  if (it == destinos_.end()) {
    return std::nullopt;
  }

  std::size_t contador_abiertas = 0;
  std::optional<Instante> vence_minimo;
  for (const auto& e : en_curso_) {
    if (clave_de_destino(e.destino) == clave) {
      ++contador_abiertas;
      if (!vence_minimo.has_value() || e.vence < *vence_minimo) {
        vence_minimo = e.vence;
      }
    }
  }
  if (contador_abiertas >= kAbiertasPorDestino) {
    proponer(*vence_minimo);
  }

  if (ahora < it->second.proxima_conexion) {
    proponer(it->second.proxima_conexion);
  }

  if (pedido.por_relay) {
    const std::size_t c = clase(pedido);
    const auto& cortes = it->second.cortes[c];
    std::vector<Instante> recientes;
    for (const auto& corte : cortes) {
      if (corte + kVentanaDeCortes > ahora) {
        recientes.push_back(corte);
      }
    }
    const std::size_t abiertas = it->second.abiertas[c];
    if (recientes.size() + abiertas >= opciones_.cortes_por_clase_por_minuto) {
      if (!recientes.empty()) {
        const auto mas_viejo = *std::min_element(recientes.begin(), recientes.end());
        proponer(mas_viejo + kVentanaDeCortes);
      }
      std::optional<Instante> vence_minimo_relay;
      for (const auto& e : en_curso_) {
        if (clave_de_destino(e.destino) == clave && e.pedido.por_relay && clase(e.pedido) == c) {
          if (!vence_minimo_relay.has_value() || e.vence < *vence_minimo_relay) {
            vence_minimo_relay = e.vence;
          }
        }
      }
      if (vence_minimo_relay.has_value()) {
        proponer(*vence_minimo_relay);
      }
    }
  }

  return resultado;
}

bool Comprobaciones::empezar(const red::Direccion& destino, const PorComprobar& pedido, Instante ahora) {
  EnCurso nuevo;
  nuevo.pedido = pedido;
  nuevo.destino = destino;
  if (cifrado::aleatorio(nullptr, nuevo.desafio.data(), nuevo.desafio.size()) != 0) {
    return false;
  }
  nuevo.socket = red::empezar_a_conectar(destino);
  if (!nuevo.socket.valido()) {
    return false;
  }

  if (pedido.por_relay) {
    const auto saludo = protocolo::armar_saludo(protocolo::SaludoBinario{protocolo::ClaseDeSaludo::puente, pedido.huella});
    nuevo.salida.insert(nuevo.salida.end(), saludo.begin(), saludo.end());
  }
  const auto pedido_comprobacion = protocolo::armar_pedido_de_comprobacion(protocolo::PedidoDeComprobacion{nuevo.desafio, huella_});
  nuevo.salida.insert(nuevo.salida.end(), pedido_comprobacion.begin(), pedido_comprobacion.end());

  nuevo.vence = ahora + opciones_.plazo_de_comprobacion;

  auto& d = destinos_[clave_de_destino(destino)];
  if (pedido.por_relay) {
    ++d.abiertas[clase(pedido)];
  }
  d.proxima_conexion = ahora + opciones_.entre_conexiones_por_destino;

  en_curso_.push_back(std::move(nuevo));
  return true;
}

void Comprobaciones::poner_en(relay::Listos& listos) const {
  for (const auto& e : en_curso_) {
    relay::poner(listos, e.socket, true, !e.conectado || e.enviado < e.salida.size());
  }
}

std::optional<Instante> Comprobaciones::proximo_plazo() const {
  if (en_curso_.empty()) {
    return std::nullopt;
  }
  Instante minimo = en_curso_.front().vence;
  for (const auto& e : en_curso_) {
    if (e.vence < minimo) {
      minimo = e.vence;
    }
  }
  return minimo;
}

std::size_t Comprobaciones::cuantas() const {
  return en_curso_.size();
}

}
