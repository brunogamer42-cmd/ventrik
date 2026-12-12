#include "client/busqueda_publica.h"

namespace ventrik::cliente {

std::optional<std::size_t> guardado_igual(const protocolo::FichaPublica& ficha,
                                          const std::vector<ServidorGuardado>& guardados) {
  for (std::size_t i = 0; i < guardados.size(); ++i) {
    if (conoce_huella(guardados[i], ficha.huella)) {
      return i;
    }
  }
  return std::nullopt;
}

red::Direccion destino_de(const protocolo::FichaPublica& ficha) {
  if (ficha.directo) {
    return *ficha.directo;
  }
  red::Direccion destino;
  destino.ipv4 = 0;
  destino.puerto = 0;
  return destino;
}

ServidorGuardado guardado_de_ficha(const protocolo::FichaPublica& ficha, std::string_view apodo,
                                   std::uint64_t ahora_ms) {
  ServidorGuardado guardado;
  guardado.nombre = std::string(apodo);
  guardado.nombre_servidor = ficha.ficha.nombre;
  guardado.huella = ficha.huella;
  guardado.ultima_vez_ms = ahora_ms;
  guardado.respondio_ms = ahora_ms;
  if (ficha.directo) {
    const red::Direccion& directo = *ficha.directo;
    guardado.direccion = red::normalizada(directo);
    const protocolo::TipoDeCamino tipo = directo.familia == red::Familia::ipv6
                                             ? protocolo::TipoDeCamino::ipv6
                                             : protocolo::TipoDeCamino::ipv4;
    guardado.caminos.directos.push_back(protocolo::Camino{tipo, directo, ""});
  }
  if (ficha.relay) {
    const protocolo::RelayDeFicha& relay = *ficha.relay;
    guardado.caminos.relay = protocolo::RelayConocido{"", relay.camino, relay.huella};
    if (!ficha.directo) {
      guardado.direccion = red::normalizada(relay.camino.direccion);
    }
  }
  return guardado;
}

std::optional<std::size_t> en_red_local(const protocolo::FichaPublica& ficha,
                                        const std::vector<Encontrado>& encontrados) {
  for (std::size_t i = 0; i < encontrados.size(); ++i) {
    const Encontrado& encontrado = encontrados[i];
    if (encontrado.huella && *encontrado.huella == ficha.huella) {
      return i;
    }
  }
  return std::nullopt;
}

}
