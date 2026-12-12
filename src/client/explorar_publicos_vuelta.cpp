#include "client/explorar_publicos.h"
#include <algorithm>
#include <utility>

namespace ventrik::cliente {

void empezar_apertura(std::optional<ListaGuardada> cache, std::uint64_t respuesta_ms, std::uint64_t ahora_ms,
                      MarcaDeBajada& marca, EstadoPublicos& estado) {
  marca = MarcaDeBajada{};
  if (cache) {
    marca.version = cache->version;
    marca.fecha_ms = cache->fecha_ms;
  }
  marca.fecha_ms = std::max(marca.fecha_ms, respuesta_ms);
  const bool bajar = hay_que_bajar(marca.fecha_ms, ahora_ms);
  const auto cinco_minutos =
      static_cast<std::uint64_t>(std::chrono::milliseconds(kCadaCuantoLaLista).count());
  marca.proxima_bajada = bajar ? ahora_ms : marca.fecha_ms + cinco_minutos;
  estado.version = marca.version;
  estado.fecha_ms = marca.fecha_ms;
  estado.bajando = bajar;
  if (cache) {
    estado.fichas = std::move(cache->fichas);
    estado.lista_nueva = true;
  }
}

void anotar_bajada(ListaBajada& bajada, std::uint64_t ahora_ms, MarcaDeBajada& marca, EstadoPublicos& estado) {
  const auto cinco_minutos =
      static_cast<std::uint64_t>(std::chrono::milliseconds(kCadaCuantoLaLista).count());
  switch (bajada.resultado) {
    case ResultadoDeLista::nueva:
      marca.version = bajada.version;
      marca.fecha_ms = ahora_ms;
      marca.proxima_bajada = ahora_ms + cinco_minutos;
      estado.fichas = std::move(bajada.fichas);
      estado.lista_nueva = true;
      estado.version = bajada.version;
      break;
    case ResultadoDeLista::sin_cambios:
      marca.fecha_ms = ahora_ms;
      marca.proxima_bajada = ahora_ms + cinco_minutos;
      break;
    case ResultadoDeLista::negado: {
      const auto minimo =
          static_cast<std::uint32_t>(std::chrono::seconds(kMinimoTrasNegado).count());
      const auto espera =
          static_cast<std::uint64_t>(std::max(bajada.segundos_de_espera, minimo)) * 1000u;
      marca.sin_pedir_hasta = ahora_ms + espera;
      marca.proxima_bajada = marca.sin_pedir_hasta;
      break;
    }
    case ResultadoDeLista::dificil:
    case ResultadoDeLista::otra_version:
    case ResultadoDeLista::sin_directorio:
    case ResultadoDeLista::cortada:
      marca.proxima_bajada = ahora_ms + cinco_minutos;
      break;
  }
  estado.ultimo = bajada.resultado;
  estado.segundos_de_espera = bajada.segundos_de_espera;
  estado.fecha_ms = marca.fecha_ms;
  estado.bajando = false;
}

void anotar_ping_relay(const ClaveDeRelay& clave, std::optional<std::uint16_t> ms, EstadoPublicos& estado) {
  if (ms) {
    estado.pings.relays[clave] = *ms;
  } else {
    estado.pings.relays.erase(clave);
  }
  ++estado.numero_de_pings;
  if (estado.pings.relays.size() > kMaximoPingsGuardados) {
    estado.pings.relays.clear();
  }
}

void anotar_ping_directo(const cifrado::Huella::Bytes& huella, std::optional<std::uint16_t> ms,
                         EstadoPublicos& estado) {
  estado.midiendo = false;
  if (ms) {
    estado.pings.directos[huella] = *ms;
    estado.respondio = huella;
    ++estado.numero_de_pings;
    if (estado.pings.directos.size() > kMaximoPingsGuardados) {
      estado.pings.directos.clear();
    }
  }
}

}
