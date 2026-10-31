#include "common/velocidad.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>

namespace ventrik::velocidad {

void recargar(Cubo& cubo, Microsegundos ahora) {
  if (cubo.por_segundo == 0) {
    cubo.ultimo = ahora;
    return;
  }
  if (cubo.ultimo == 0 || ahora <= cubo.ultimo) {
    cubo.ultimo = ahora;
    return;
  }
  const double adicional =
      static_cast<double>(ahora - cubo.ultimo) * static_cast<double>(cubo.por_segundo) / 1000000.0;
  cubo.disponibles = std::min(static_cast<double>(cubo.rafaga), cubo.disponibles + adicional);
  cubo.ultimo = ahora;
}

std::uint64_t cuanto_puedo(const Cubo& cubo) {
  if (cubo.por_segundo == 0) {
    return std::numeric_limits<std::uint64_t>::max();
  }
  if (cubo.disponibles <= 0.0) {
    return 0;
  }
  return static_cast<std::uint64_t>(std::floor(cubo.disponibles));
}

void gastar(Cubo& cubo, std::uint64_t bytes) {
  if (cubo.por_segundo == 0) {
    return;
  }
  cubo.disponibles = std::max(cubo.disponibles - static_cast<double>(bytes), -static_cast<double>(cubo.rafaga));
}

Microsegundos espera_para(const Cubo& cubo, std::uint64_t bytes) {
  if (cubo.por_segundo == 0 || cubo.disponibles >= static_cast<double>(bytes)) {
    return 0;
  }
  const double falta = static_cast<double>(bytes) - cubo.disponibles;
  const double tiempo_us = falta * 1000000.0 / static_cast<double>(cubo.por_segundo);
  return std::max<Microsegundos>(1, static_cast<Microsegundos>(std::ceil(tiempo_us)));
}

void medir(Freno& freno, const OpcionesFreno& opciones, std::uint32_t demora_ms, bool pasan_archivos,
           Microsegundos ahora) {
  if (freno.base_desde == 0 || (ahora - freno.base_desde) >= opciones.olvidar_base || demora_ms <= freno.base_ms) {
    freno.base_ms = demora_ms;
    freno.base_desde = std::max<Microsegundos>(ahora, 1);
  }
  if (!pasan_archivos) {
    freno.frenado = false;
    freno.por_segundo = opciones.maximo_por_segundo;
    freno.ultima = ahora;
    return;
  }
  if ((ahora - freno.ultima) < opciones.cada) {
    return;
  }
  freno.ultima = ahora;
  const std::uint64_t umbral = static_cast<std::uint64_t>(freno.base_ms) + opciones.margen_ms;
  if (static_cast<std::uint64_t>(demora_ms) > umbral) {
    std::uint64_t desde = opciones.minimo_por_segundo;
    if (freno.por_segundo != 0) {
      desde = freno.por_segundo;
    } else if (opciones.maximo_por_segundo != 0) {
      desde = opciones.maximo_por_segundo;
    }
    freno.por_segundo =
        std::max(opciones.minimo_por_segundo, static_cast<std::uint64_t>(static_cast<double>(desde) * opciones.bajar));
    freno.frenado = true;
  } else if (freno.frenado) {
    freno.por_segundo += opciones.subir_por_segundo;
    if (opciones.maximo_por_segundo != 0 && freno.por_segundo >= opciones.maximo_por_segundo) {
      freno.por_segundo = opciones.maximo_por_segundo;
      freno.frenado = false;
    }
  }
}

}
