#pragma once

#include <cstdint>

namespace ventrik::velocidad {
using Microsegundos = std::int64_t;

struct Cubo {
  std::uint64_t por_segundo = 0;
  std::uint64_t rafaga = 0;
  double disponibles = 0;
  Microsegundos ultimo = 0;
};

void recargar(Cubo& cubo, Microsegundos ahora);
std::uint64_t cuanto_puedo(const Cubo& cubo);
void gastar(Cubo& cubo, std::uint64_t bytes);
Microsegundos espera_para(const Cubo& cubo, std::uint64_t bytes);

struct OpcionesFreno {
  std::uint32_t margen_ms = 40;
  std::uint64_t minimo_por_segundo = 32 * 1024;
  std::uint64_t maximo_por_segundo = 0;
  double bajar = 0.5;
  std::uint64_t subir_por_segundo = 64 * 1024;
  Microsegundos cada = 1000000;
  Microsegundos olvidar_base = 60 * 1000000;
};

struct Freno {
  std::uint64_t por_segundo = 0;
  std::uint32_t base_ms = 0;
  Microsegundos base_desde = 0;
  Microsegundos ultima = 0;
  bool frenado = false;
};

void medir(Freno& freno, const OpcionesFreno& opciones, std::uint32_t demora_ms, bool pasan_archivos,
           Microsegundos ahora);

}
