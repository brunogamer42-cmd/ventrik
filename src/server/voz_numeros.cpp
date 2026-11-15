#include "server/voz.h"

#include <algorithm>
#include <array>

#include "common/cifrado/inicio.h"

namespace ventrik::servidor {

std::uint64_t Voz::numero_de(std::uint32_t id) const {
  const auto encontrada = std::find_if(personas_.begin(), personas_.end(),
                                       [id](const Persona& persona) { return persona.id == id; });
  return encontrada == personas_.end() ? std::uint64_t{0} : encontrada->numero;
}

Voz::Persona* Voz::por_numero(std::uint64_t numero) {
  const auto encontrada = numeros_.find(numero);
  if (encontrada == numeros_.end() || numero == 0U) {
    return nullptr;
  }
  const std::size_t indice = encontrada->second;
  if (indice >= personas_.size() || personas_[indice].numero != numero) {
    return nullptr;
  }
  return &personas_[indice];
}

bool Voz::nuevo_numero(Persona& persona) {
  for (int intento = 0; intento < 4; ++intento) {
    std::array<unsigned char, 8> azar{};
    if (cifrado::aleatorio(nullptr, azar.data(), azar.size()) != 0) {
      return false;
    }
    std::uint64_t numero = 0;
    for (std::size_t i = 0; i < azar.size(); ++i) {
      numero |= static_cast<std::uint64_t>(azar[i]) << (static_cast<unsigned>(i) * 8U);
    }
    if (numero != 0U && numeros_.find(numero) == numeros_.end()) {
      persona.numero = numero;
      return true;
    }
  }
  return false;
}

void Voz::reindexar() {
  numeros_.clear();
  for (std::size_t i = 0; i < personas_.size(); ++i) {
    if (personas_[i].numero != 0U) {
      numeros_[personas_[i].numero] = i;
    }
  }
}

std::optional<protocolo::ClaveVoz> Voz::alta(std::uint32_t id, std::uint32_t canal, Instante ahora,
                                             const Derivar& derivar) {
  if (buscar(id) != nullptr) {
    return std::nullopt;
  }
  personas_.emplace_back();
  Persona& persona = personas_.back();
  persona.id = id;
  persona.canal = canal;
  persona.saludos = Cubeta(opciones_.rafaga_saludos_por_ip, opciones_.saludos_por_segundo_por_ip, ahora);
  std::optional<protocolo::ClaveVoz> clave;
  if (nuevo_numero(persona)) {
    clave = nueva_clave(persona, ahora, derivar);
  }
  if (clave) {
    clave->numero = persona.numero;
  } else {
    personas_.pop_back();
  }
  reindexar();
  return clave;
}

}
