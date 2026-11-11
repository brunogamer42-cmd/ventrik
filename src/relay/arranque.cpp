#include "relay/arranque.h"

#include <atomic>
#include <cstdint>
#include <string>

#include <gsl/gsl>

#include "common/protocol/caminos.h"
#include "common/red/red.h"
#include "common/textos.h"
#include "common/utf.h"
#include "common/version.h"

namespace ventrik::relay {

namespace {

std::atomic<bool> seguir_corriendo{true};

BOOL WINAPI al_cortar(DWORD) {
  seguir_corriendo = false;
  return TRUE;
}

VOID CALLBACK al_detener(PVOID, BOOLEAN) {
  seguir_corriendo = false;
}

ventrik::protocolo::Camino camino_del_enlace(const std::string& publica, std::uint16_t puerto) {
  ventrik::protocolo::Camino camino;
  camino.direccion = ventrik::red::Direccion{0x7F000001u, puerto};
  if (publica.empty()) {
    bool encontrada = false;
    for (const auto& placa : ventrik::red::placas()) {
      for (const auto& ip : placa.ips) {
        if (ip.para_invitar && ip.red.direccion.familia == ventrik::red::Familia::ipv4) {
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
    if (const auto ip = ventrik::red::leer_direccion(publica)) {
      camino.direccion = *ip;
    } else {
      camino.tipo = ventrik::protocolo::TipoDeCamino::nombre;
      camino.nombre = publica;
    }
  }
  camino.direccion.puerto = puerto;
  if (camino.tipo != ventrik::protocolo::TipoDeCamino::nombre) {
    camino.tipo = camino.direccion.familia == ventrik::red::Familia::ipv6
                      ? ventrik::protocolo::TipoDeCamino::ipv6
                      : ventrik::protocolo::TipoDeCamino::ipv4;
  }
  return camino;
}

}

int arrancar(Relay& el_relay, const OpcionesRelay& opciones, const std::wstring& carpeta, HANDLE evento,
             Idioma idioma, const servidor::Registro::Escribir& escribir) {
  const auto texto = [idioma](ventrik::Clave clave) { return std::string(ventrik::texto(idioma, clave)); };
  if (!el_relay.escuchar()) {
    escribir(texto(ventrik::Clave::relay_error_puerto) + " " + std::to_string(opciones.escuchar.puerto));
    return 1;
  }
  escribir(texto(ventrik::Clave::relay_titulo) + " " + ventrik::a_texto(ventrik::kVersionPrograma));
  escribir(texto(ventrik::Clave::relay_carpeta) + " " + ventrik::a_utf8(carpeta));
  escribir(texto(ventrik::Clave::relay_enlace));
  escribir("    " + ventrik::protocolo::armar_enlace(ventrik::protocolo::EnlaceDeRelay{
                        camino_del_enlace(opciones.direccion_publica, el_relay.puerto()), el_relay.huella().bytes()}));
  if (opciones.direccion_publica.empty()) {
    escribir(texto(ventrik::Clave::relay_enlace_solo_local));
  }
  escribir(texto(ventrik::Clave::relay_huella));
  escribir("    " + el_relay.huella().a_texto());
  escribir(texto(ventrik::Clave::relay_topes) + " " + std::to_string(opciones.servidores) + ", " +
           std::to_string(opciones.personas) + ", " +
           std::to_string(static_cast<std::uint64_t>(opciones.bytes_por_segundo_servidor) * 8 / 1000000) + ", " +
           std::to_string(opciones.bytes_por_segundo_total * 8 / 1000000) + ", " +
           std::to_string(opciones.cuota_diaria_servidor >> 30));
  HANDLE espera = nullptr;
  const auto soltar_espera = gsl::finally([&espera] {
    if (espera != nullptr) {
      UnregisterWaitEx(espera, INVALID_HANDLE_VALUE);
    }
  });
  if (RegisterWaitForSingleObject(&espera, evento, al_detener, nullptr, INFINITE, WT_EXECUTEONLYONCE) == 0) {
    escribir(texto(ventrik::Clave::relay_error_evento));
    return 1;
  }
  escribir(texto(ventrik::Clave::relay_salir));
  SetConsoleCtrlHandler(al_cortar, TRUE);
  el_relay.correr(seguir_corriendo);
  return 0;
}

}
