#pragma once

#include <winsock2.h>

#include <algorithm>
#include <chrono>

#include "common/red/red.h"

namespace ventrik::relay {

struct Listos {
  fd_set lectura;
  fd_set escritura;
};

inline void vaciar(Listos& listos) {
  listos.lectura.fd_count = 0;
  listos.escritura.fd_count = 0;
}

inline void poner(Listos& listos, const red::Socket& cual, bool leer, bool escribir) {
  if (!cual.valido()) {
    return;
  }
  const SOCKET valor = static_cast<SOCKET>(cual.get());
  if (leer && listos.lectura.fd_count < static_cast<u_int>(FD_SETSIZE)) {
    listos.lectura.fd_array[listos.lectura.fd_count] = valor;
    ++listos.lectura.fd_count;
  }
  if (escribir && listos.escritura.fd_count < static_cast<u_int>(FD_SETSIZE)) {
    listos.escritura.fd_array[listos.escritura.fd_count] = valor;
    ++listos.escritura.fd_count;
  }
}

inline bool para_leer(const Listos& listos, const red::Socket& cual) {
  if (!cual.valido()) {
    return false;
  }
  const SOCKET valor = static_cast<SOCKET>(cual.get());
  return std::binary_search(listos.lectura.fd_array, listos.lectura.fd_array + listos.lectura.fd_count, valor);
}

inline bool para_escribir(const Listos& listos, const red::Socket& cual) {
  if (!cual.valido()) {
    return false;
  }
  const SOCKET valor = static_cast<SOCKET>(cual.get());
  return std::binary_search(listos.escritura.fd_array, listos.escritura.fd_array + listos.escritura.fd_count, valor);
}

inline bool esperar(Listos& listos, std::chrono::milliseconds tiempo) {
  if (listos.lectura.fd_count == 0 && listos.escritura.fd_count == 0) {
    Sleep(static_cast<DWORD>(tiempo.count()));
    return false;
  }
  timeval tiempo_de_espera{};
  tiempo_de_espera.tv_sec = static_cast<long>(tiempo.count() / 1000);
  tiempo_de_espera.tv_usec = static_cast<long>((tiempo.count() % 1000) * 1000);
  fd_set* conjunto_lectura = listos.lectura.fd_count == 0 ? nullptr : &listos.lectura;
  fd_set* conjunto_escritura = listos.escritura.fd_count == 0 ? nullptr : &listos.escritura;
  const int resultado = select(0, conjunto_lectura, conjunto_escritura, nullptr, &tiempo_de_espera);
  if (resultado == 0) {
    vaciar(listos);
    return false;
  }
  if (resultado < 0) {
    vaciar(listos);
    Sleep(50);
    return false;
  }
  std::sort(listos.lectura.fd_array, listos.lectura.fd_array + listos.lectura.fd_count);
  std::sort(listos.escritura.fd_array, listos.escritura.fd_array + listos.escritura.fd_count);
  return true;
}

}
