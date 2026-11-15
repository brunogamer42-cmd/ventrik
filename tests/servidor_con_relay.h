#pragma once

#include <array>
#include <string>

#include <windows.h>

#include "common/cifrado/codigo_dueno.h"
#include "common/protocol/caminos.h"
#include "relay_de_prueba.h"
#include "server/base.h"
#include "servidor_de_prueba.h"
#include <doctest/doctest.h>

namespace prueba {

inline ventrik::protocolo::Camino camino_del_relay(const RelayDePrueba& relay) {
  return ventrik::protocolo::Camino{ventrik::protocolo::TipoDeCamino::ipv4, {kLocal, relay.puerto()}, ""};
}

inline ventrik::protocolo::RelayConocido relay_conocido(const RelayDePrueba& relay) {
  return ventrik::protocolo::RelayConocido{"Relay de prueba", camino_del_relay(relay), relay.huella().bytes()};
}

inline std::wstring base_con_relay(const RelayDePrueba& relay, bool ocultar_ip, const wchar_t* nombre = L"ventrik_servidor_relay_") {
  std::array<wchar_t, MAX_PATH> carpeta{};
  REQUIRE(GetTempPathW(static_cast<DWORD>(carpeta.size()), carpeta.data()) > 0);
  const std::wstring archivo = std::wstring(carpeta.data()) + nombre + std::to_wstring(GetCurrentProcessId()) + L".db";
  for (const auto* final : {L"", L"-wal", L"-shm"}) {
    DeleteFileW((archivo + final).c_str());
  }
  ventrik::protocolo::ConfigDeRed config;
  config.usar_relay = true;
  config.ocultar_ip = ocultar_ip;
  config.aparecer_en_red_local = false;
  config.relays = {relay_conocido(relay)};
  auto base = ventrik::servidor::Base::abrir(archivo, "General");
  REQUIRE(base);
  REQUIRE(base->guardar_config_de_red(config));
  return archivo;
}

inline ventrik::servidor::Opciones opciones_con_base(const std::wstring& archivo) {
  ventrik::servidor::Opciones opciones;
  opciones.proteccion.fallas_para_bloquear = 1000;
  opciones.codigo_dueno = ventrik::cifrado::CodigoDueno::generar();
  opciones.archivo_base = archivo;
  return opciones;
}

inline ventrik::relay::OpcionesRelay opciones_del_relay() {
  auto opciones = opciones_de_relay_de_prueba();
  opciones.busquedas_por_minuto_por_ip = 6000;
  return opciones;
}

}
