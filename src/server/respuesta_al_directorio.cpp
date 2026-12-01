#include "server/lista_publica.h"
#include "common/protocol/directorio_mensajes.h"
#include "common/protocol/ping_publico.h"
#include <algorithm>

namespace ventrik::servidor {

std::optional<std::vector<std::uint8_t>> RespuestaAlDirectorio::atender(
    gsl::span<const std::uint8_t> pedido, const red::Direccion& origen,
    Instante ahora, const std::vector<DirectorioActivo>& activos, const Firmar& firmar) {
  const auto leido = protocolo::leer_pedido_de_comprobacion(pedido);
  if (!leido) {
    return std::nullopt;
  }
  const auto con_huella = std::find_if(activos.begin(), activos.end(), [&](const DirectorioActivo& activo) {
    return activo.huella == leido->huella;
  });
  if (con_huella == activos.end()) {
    return std::nullopt;
  }
  bool del_directorio = false;
  for (const auto& activo : activos) {
    if (activo.huella != leido->huella) {
      continue;
    }
    if (activo.ip && red::misma_ip(*activo.ip, origen)) {
      del_directorio = true;
    }
  }
  if (red::misma_ip(origen, red::Direccion{0x7F000001u, 0})) {
    del_directorio = true;
  }
  if (!(del_directorio ? reservado_ : tope_).tomar(origen, ahora)) {
    return std::nullopt;
  }
  const auto firma = firmar(protocolo::lo_que_se_firma(protocolo::kEtiquetaComprobacion, leido->huella, leido->desafio));
  if (!firma) {
    return std::nullopt;
  }
  return protocolo::armar_respuesta_de_comprobacion(*firma);
}

}
