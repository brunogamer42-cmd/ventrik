#include "directory/directorio.h"
#include "relay/consola.h"

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <chrono>

namespace ventrik::directorio {

void Directorio::una_vuelta(std::chrono::milliseconds espera_maxima) {
  Instante ahora = Reloj::now();
  armar(*listos_, ahora);
  relay::esperar(*listos_, std::min(espera_maxima, proximo_despertar(ahora)));
  ahora = Reloj::now();
  if (relay::para_leer(*listos_, despertador_.socket())) {
    despertador_.vaciar();
  }
  aceptar(*listos_, ahora);
  avanzar_consultas(*listos_, ahora);
  atender_udp(*listos_, ahora);
  avanzar_comprobaciones(*listos_, ahora);
  avanzar_pruebas(ahora);
  vencer(ahora);
  empezar_comprobaciones(ahora);
  guardar_nombres(ahora);
  if (consola_) {
    atender_consola(*consola_, buzon_, base_, relay::escribir_linea);
  }
}

void Directorio::correr(const std::atomic<bool>& seguir) {
  SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
  while (seguir) {
    una_vuelta(std::chrono::hours(24));
  }
  registro_.avisar(EventoDirectorio::cerrando);
}

}
