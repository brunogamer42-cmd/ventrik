#include "client/ui/explorar.h"
#include "common/textos.h"

#include <algorithm>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace ventrik::ui {

void recibir_publicos(PublicosEnPantalla& publicos, cliente::EstadoPublicos nuevo,
                      const std::vector<cliente::ServidorGuardado>& guardados) {
  if (nuevo.lista_nueva) {
    std::optional<std::size_t> elegida;
    if (publicos.elegida.has_value() && *publicos.elegida < publicos.estado.fichas.size()) {
      const auto& huella = publicos.estado.fichas[*publicos.elegida].huella;
      const auto encontrada = std::find_if(nuevo.fichas.begin(), nuevo.fichas.end(),
                                           [&huella](const protocolo::FichaPublica& ficha) {
                                             return ficha.huella == huella;
                                           });
      if (encontrada != nuevo.fichas.end()) {
        elegida = static_cast<std::size_t>(encontrada - nuevo.fichas.begin());
      }
    }
    publicos.buscables = cliente::preparar(nuevo.fichas, publicos.paises);
    cliente::marcar_publicas(publicos.buscables, nuevo.fichas, guardados);
    publicos.estado = std::move(nuevo);
    publicos.elegida = elegida;
    publicos.rehacer = true;
  } else {
    nuevo.fichas = std::move(publicos.estado.fichas);
    if (publicos.filtro.orden == cliente::OrdenPublico::ping &&
        nuevo.numero_de_pings != publicos.estado.numero_de_pings) {
      publicos.rehacer = true;
    }
    publicos.estado = std::move(nuevo);
  }
}

void vaciar_publicos(PublicosEnPantalla& publicos) {
  publicos.estado = cliente::EstadoPublicos{};
  publicos.estado.bajando = true;
  publicos.buscables.clear();
  publicos.filas.clear();
  publicos.elegida.reset();
  publicos.rehacer = true;
}

std::string hace_cuanto(Idioma idioma, std::string_view directorio, std::uint64_t fecha_ms, std::uint64_t ahora_ms) {
  if (fecha_ms == 0) {
    return {};
  }
  if (fecha_ms > ahora_ms) {
    return con_datos(texto(idioma, Clave::explorar_actualizada_recien), {directorio, "0"});
  }
  constexpr std::uint64_t kMinuto = 60000;
  constexpr std::uint64_t kHora = 60 * kMinuto;
  constexpr std::uint64_t kDia = 24 * kHora;
  const std::uint64_t diferencia = ahora_ms - fecha_ms;
  if (diferencia < kMinuto) {
    return con_datos(texto(idioma, Clave::explorar_actualizada_recien), {directorio, "0"});
  }
  if (diferencia < 60 * kMinuto) {
    const std::string cuenta = std::to_string(diferencia / kMinuto);
    return con_datos(texto(idioma, Clave::explorar_actualizada), {directorio, cuenta});
  }
  if (diferencia < 48 * kHora) {
    const std::string cuenta = std::to_string(diferencia / kHora);
    return con_datos(texto(idioma, Clave::explorar_actualizada_horas), {directorio, cuenta});
  }
  std::uint64_t dias = diferencia / kDia;
  constexpr std::uint64_t kMaximoDias = 999;
  if (dias > kMaximoDias) {
    dias = kMaximoDias;
  }
  const std::string cuenta = std::to_string(dias);
  return con_datos(texto(idioma, Clave::explorar_actualizada_dias), {directorio, cuenta});
}

}
