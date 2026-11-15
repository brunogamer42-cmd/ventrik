#include "server/puente_partes.h"
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <optional>

namespace ventrik::servidor {

std::chrono::seconds espera_del_puente(std::uint32_t fallos, std::uint32_t azar) {
  const std::int64_t base = std::min<std::int64_t>(
      kEsperaMinimaDelPuente.count() << std::min<std::uint32_t>(fallos, 8),
      kEsperaMaximaDelPuente.count());
  const std::int64_t resta = base * (azar % 1001) / 4000;
  return std::chrono::seconds(base - resta);
}

std::optional<std::uint64_t> probar_tanda(const protocolo::RelayDesafio& desafio,
                                          const cifrado::Huella::Bytes& huella_servidor,
                                          std::uint64_t& siguiente, std::uint32_t intentos) {
  if (desafio.dificultad > protocolo::kDificultadMaxima) {
    return std::nullopt;
  }
  for (std::uint32_t intento = 0; intento < intentos; ++intento) {
    if (protocolo::prueba_de_trabajo_valida(desafio.desafio, huella_servidor, siguiente,
                                            desafio.dificultad)) {
      return siguiente;
    }
    ++siguiente;
  }
  return std::nullopt;
}

std::optional<protocolo::RelayAnotar> armar_anotar(const cifrado::IdentidadServidor& identidad,
                                                   const cifrado::Huella::Bytes& huella_relay,
                                                   const protocolo::RelayDesafio& desafio,
                                                   std::uint64_t prueba) {
  protocolo::RelayAnotar anotar;
  anotar.clave = identidad.firmante().publica();
  auto firma = identidad.firmante().firmar(protocolo::lo_que_firma_el_servidor(huella_relay, desafio.desafio));
  if (!firma) {
    return std::nullopt;
  }
  anotar.firma = std::move(*firma);
  anotar.prueba_de_trabajo = prueba;
  return anotar;
}

}
