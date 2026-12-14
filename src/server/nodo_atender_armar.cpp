#include "server/nodo_del_servidor.h"
#include "common/protocol/directorio_mensajes.h"
#include "common/protocol/pedidos.h"
#include <algorithm>
#include <utility>

namespace ventrik::servidor {

NodoDelServidor::NodoDelServidor(const cifrado::Huella::Bytes& propia, OpcionesDeNodo opciones)
  : opciones_{std::move(opciones)},
    tope_{opciones_.intercambios_por_ip,
          opciones_.intercambios_por_ip / static_cast<double>(opciones_.ventana_por_ip.count()),
          opciones_.intercambios_por_minuto,
          opciones_.intercambios_por_minuto / 60.0,
          4096,
          0} {
  libreta_.propia = propia;
}

bool NodoDelServidor::subir(std::size_t bytes, Instante ahora) {
  if (ahora - ventana_ >= std::chrono::minutes(1)) {
    ventana_ = ahora;
    subido_ = 0;
  }
  if (bytes > opciones_.subida_por_minuto - subido_) return false;
  subido_ += bytes;
  return true;
}

bool NodoDelServidor::armar(const std::vector<protocolo::MarcoDeNodo>& marcos, Instante ahora, std::vector<std::uint8_t>& salida) {
  for (const auto& marco : marcos) {
    std::vector<std::uint8_t> bytes;
    if (!protocolo::armar_marco(static_cast<std::uint16_t>(marco.tipo), marco.cuerpo, bytes)) return false;
    if (!subir(bytes.size(), ahora)) return false;
    std::copy(bytes.begin(), bytes.end(), std::back_inserter(salida));
  }
  return true;
}

}
