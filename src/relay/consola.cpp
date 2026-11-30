#include "relay/consola.h"

#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>
#include <string_view>

#include "common/utf.h"

namespace ventrik::relay {

namespace {

std::atomic<bool> andando{true};
std::mutex candado;
const red::Despertador* despertador_guardado = nullptr;

void apagar() {
  andando = false;
  std::lock_guard<std::mutex> guardia(candado);
  if (despertador_guardado != nullptr) {
    despertador_guardado->despertar();
  }
}

BOOL WINAPI al_cortar(DWORD) {
  apagar();
  return TRUE;
}

VOID CALLBACK al_detener(PVOID, BOOLEAN) {
  apagar();
}

}

void escribir_linea(std::string_view texto) {
  const HANDLE salida = GetStdHandle(STD_OUTPUT_HANDLE);
  DWORD modo = 0;
  DWORD escritos = 0;
  if (GetConsoleMode(salida, &modo) != 0) {
    const std::wstring ancho = ventrik::a_utf16(texto) + L"\r\n";
    WriteConsoleW(salida, ancho.data(), static_cast<DWORD>(ancho.size()), &escritos, nullptr);
  } else {
    const std::string linea = std::string(texto) + "\r\n";
    WriteFile(salida, linea.data(), static_cast<DWORD>(linea.size()), &escritos, nullptr);
  }
}

protocolo::Camino camino_del_enlace(const std::string& publica, std::uint16_t puerto) {
  protocolo::Camino camino;
  camino.direccion = red::Direccion{0x7F000001u, puerto};
  if (publica.empty()) {
    bool encontrada = false;
    for (const auto& placa : red::placas()) {
      for (const auto& ip : placa.ips) {
        if (ip.para_invitar && ip.red.direccion.familia == red::Familia::ipv4) {
          camino.direccion = ip.red.direccion;
          encontrada = true;
          break;
        }
      }
      if (encontrada) {
        break;
      }
    }
  } else {
    if (const auto ip = red::leer_direccion(publica)) {
      camino.direccion = *ip;
    } else {
      camino.tipo = protocolo::TipoDeCamino::nombre;
      camino.nombre = publica;
    }
  }
  camino.direccion.puerto = puerto;
  if (camino.tipo != protocolo::TipoDeCamino::nombre) {
    camino.tipo = camino.direccion.familia == red::Familia::ipv6
                      ? protocolo::TipoDeCamino::ipv6
                      : protocolo::TipoDeCamino::ipv4;
  }
  return camino;
}

const std::atomic<bool>& sigue_andando() {
  return andando;
}

bool atender_cierre(HANDLE evento, HANDLE& espera, const red::Despertador* despertador) {
  andando = true;
  {
    std::lock_guard<std::mutex> guardia(candado);
    despertador_guardado = despertador;
  }
  if (RegisterWaitForSingleObject(&espera, evento, al_detener, nullptr, INFINITE, WT_EXECUTEONLYONCE) == 0) {
    return false;
  }
  SetConsoleCtrlHandler(al_cortar, TRUE);
  return true;
}

void soltar_cierre() {
  std::lock_guard<std::mutex> guardia(candado);
  despertador_guardado = nullptr;
}

}
