#include <winsock2.h>

#include "server/puente_consulta.h"

#include <utility>

#include "common/cifrado/secreto.h"

namespace ventrik::servidor {

bool DatosDelRelay::abrir(const std::vector<red::Direccion>& relay, const protocolo::Pase32& pase,
                          const red::Direccion& ip, Instante ahora) {
  if (relay.empty() || abriendo_.size() >= kPuentesAMedioAbrir || listas_.size() >= kPersonasEnEspera) {
    return false;
  }
  auto socket = red::empezar_a_conectar(relay.front());
  if (!socket.valido()) {
    return false;
  }
  abriendo_.push_back(Abriendo{std::move(socket), ip, pase, ahora + kPlazoDelPuente});
  return true;
}

void DatosDelRelay::atender(Instante ahora) {
  std::vector<Abriendo> quedan;
  for (auto& abriendo : abriendo_) {
    if (ahora >= abriendo.limite) {
      fallidas_.push_back(abriendo.pase);
      cifrado::borrar(abriendo.pase);
      continue;
    }
    bool sale = false;
    switch (red::revisar_conexion(abriendo.socket)) {
      case red::Conectando::esperar:
        break;
      case red::Conectando::fallo:
        fallidas_.push_back(abriendo.pase);
        sale = true;
        break;
      case red::Conectando::listo: {
        auto saludo = protocolo::armar_saludo({protocolo::ClaseDeSaludo::datos, abriendo.pase});
        const int mandado = send(static_cast<SOCKET>(abriendo.socket.get()),
                                 reinterpret_cast<const char*>(saludo.data()),
                                 static_cast<int>(saludo.size()), 0);
        cifrado::borrar(saludo);
        if (mandado == static_cast<int>(saludo.size())) {
          listas_.push_back(NuevaPorRelay{std::move(abriendo.socket), abriendo.ip, abriendo.pase});
        } else {
          fallidas_.push_back(abriendo.pase);
        }
        sale = true;
        break;
      }
    }
    if (sale) {
      cifrado::borrar(abriendo.pase);
      continue;
    }
    quedan.push_back(std::move(abriendo));
  }
  abriendo_.swap(quedan);
}

std::vector<const red::Socket*> DatosDelRelay::sockets() const {
  std::vector<const red::Socket*> salida;
  salida.reserve(abriendo_.size());
  for (const auto& abriendo : abriendo_) {
    salida.push_back(&abriendo.socket);
  }
  return salida;
}

std::vector<NuevaPorRelay> DatosDelRelay::tomar() {
  return std::exchange(listas_, {});
}

std::vector<protocolo::Pase32> DatosDelRelay::tomar_fallidas() {
  return std::exchange(fallidas_, {});
}

void DatosDelRelay::cerrar() {
  for (auto& abriendo : abriendo_) {
    cifrado::borrar(abriendo.pase);
  }
  for (auto& lista : listas_) {
    cifrado::borrar(lista.pase);
  }
  for (auto& pase : fallidas_) {
    cifrado::borrar(pase);
  }
  abriendo_.clear();
  listas_.clear();
  fallidas_.clear();
}

}
