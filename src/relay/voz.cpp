#include "relay/voz.h"
#include "relay/filtros.h"
#include "common/cifrado/secreto.h"
#include <algorithm>
#include <iterator>

namespace ventrik::relay {

VozDelRelay::VozDelRelay(std::size_t numeros_por_servidor)
    : por_servidor_(numeros_por_servidor) {}

VozDelRelay::Camino::~Camino() {
  cifrado::borrar(testigo);
  cifrado::borrar(ida);
}

VozDelRelay::Camino* VozDelRelay::camino(std::uint32_t servidor) {
  for (auto& c : caminos_) {
    if (c->servidor == servidor) {
      return c.get();
    }
  }
  return nullptr;
}

VozDelRelay::Alta VozDelRelay::alta(std::uint32_t servidor, std::uint64_t numero, std::uint32_t puente,
                                   const red::Direccion& ip_persona, Instante ahora) {
  if (numero == protocolo::kSinNumero) {
    return Alta::ocupado;
  }
  auto it = numeros_.find(numero);
  if (it != numeros_.end()) {
    if (it->second.servidor != servidor) {
      return Alta::ocupado;
    }
  } else {
    const auto cuenta = std::count_if(
        numeros_.begin(),
        numeros_.end(),
        [servidor](const auto& entrada) {
          return entrada.second.servidor == servidor;
        });
    if (static_cast<std::size_t>(cuenta) >= por_servidor_) {
      return Alta::demasiados;
    }
  }
  numeros_[numero] = Numero{};
  numeros_[numero].servidor = servidor;
  numeros_[numero].puente = puente;
  numeros_[numero].ip_persona = ip_persona;
  numeros_[numero].ultimo = ahora;
  return Alta::hecha;
}

void VozDelRelay::baja(std::uint32_t servidor, std::uint64_t numero) {
  auto it = numeros_.find(numero);
  if (it != numeros_.end() && it->second.servidor == servidor) {
    numeros_.erase(it);
  }
}

void VozDelRelay::baja_del_puente(std::uint32_t puente) {
  for (auto it = numeros_.begin(); it != numeros_.end();) {
    if (it->second.puente == puente) {
      it = numeros_.erase(it);
    } else {
      ++it;
    }
  }
}

Reenvio VozDelRelay::de_servidor(Camino& camino, Numero& numero,
                                 gsl::span<const std::uint8_t> datagrama, Instante ahora) {
  camino.ultimo = ahora;
  if (!numero.direccion) {
    return Reenvio{};
  }
  if (!numero.comprobada &&
      numero.enviados + static_cast<std::uint64_t>(datagrama.size()) > numero.recibidos) {
    return Reenvio{};
  }
  numero.enviados += static_cast<std::uint64_t>(datagrama.size());
  numero.ultimo = ahora;
  return Reenvio{numero.direccion, datagrama, camino.servidor, true};
}

Reenvio VozDelRelay::de_persona(Numero& numero, const red::Direccion& origen,
                                gsl::span<const std::uint8_t> datagrama, Instante ahora) {
  const auto separado = protocolo::separar_numero(datagrama);
  if (!separado || !parece_dtls(separado->resto)) {
    return Reenvio{};
  }
  Camino* destino = camino(numero.servidor);
  if (destino == nullptr || !destino->confirmado) {
    return Reenvio{};
  }
  if (!numero.direccion || *numero.direccion != origen) {
    numero.direccion = origen;
    numero.comprobada = red::misma_ip(origen, numero.ip_persona);
    numero.recibidos = 0;
    numero.enviados = 0;
  }
  numero.recibidos += static_cast<std::uint64_t>(datagrama.size());
  numero.ultimo = ahora;
  return Reenvio{destino->confirmado, datagrama, numero.servidor, true};
}

}
