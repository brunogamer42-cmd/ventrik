#pragma once

#include <array>
#include <chrono>
#include <cstdint>
#include <vector>

#include <winsock2.h>

#include "common/protocol/relay.h"
#include "common/red/red.h"

namespace prueba {

inline ventrik::protocolo::NumeroDePrueba numero_de_prueba(std::uint8_t semilla) {
  ventrik::protocolo::NumeroDePrueba numero{};
  for (std::size_t i = 0; i < numero.size(); ++i) {
    numero[i] = static_cast<std::uint8_t>(semilla + i * 3);
  }
  return numero;
}

inline ventrik::protocolo::SaludoBinario saludo_con(const ventrik::protocolo::NumeroDePrueba& numero) {
  ventrik::protocolo::SaludoBinario saludo;
  saludo.clase = ventrik::protocolo::ClaseDeSaludo::prueba;
  for (std::size_t i = 0; i < numero.size(); ++i) {
    saludo.valor[i] = numero[i];
  }
  return saludo;
}

inline ventrik::protocolo::ControlUdp control_con(const ventrik::protocolo::NumeroDePrueba& numero) {
  ventrik::protocolo::ControlUdp control;
  control.tipo = ventrik::protocolo::TipoDeControlUdp::prueba;
  for (std::size_t i = 0; i < numero.size(); ++i) {
    control.valor[i] = numero[i];
  }
  return control;
}

inline std::vector<std::uint8_t> pedir_tcp(const ventrik::red::Direccion& destino, const ventrik::red::Direccion& origen,
                                    const std::vector<std::uint8_t>& enviar) {
  const auto conexion = ventrik::red::conectar(destino, std::chrono::milliseconds(3000), nullptr, &origen);
  std::vector<std::uint8_t> llego;
  if (!conexion.valido() ||
      send(static_cast<SOCKET>(conexion.get()), reinterpret_cast<const char*>(enviar.data()),
           static_cast<int>(enviar.size()), 0) != static_cast<int>(enviar.size())) {
    return llego;
  }
  std::array<char, 64> buffer{};
  while (ventrik::red::esperar(conexion, true, false, std::chrono::milliseconds(3000)) ==
         ventrik::red::Espera::lista) {
    const int leido = recv(static_cast<SOCKET>(conexion.get()), buffer.data(), static_cast<int>(buffer.size()), 0);
    if (leido <= 0) {
      break;
    }
    for (int i = 0; i < leido; ++i) {
      llego.push_back(static_cast<std::uint8_t>(static_cast<unsigned char>(buffer[i])));
    }
  }
  return llego;
}

inline std::vector<std::uint8_t> pedir_udp(const ventrik::red::Direccion& destino, const ventrik::red::Direccion& origen,
                                    const std::vector<std::uint8_t>& enviar, std::chrono::milliseconds espera) {
  const auto conexion = ventrik::red::conectar_udp(destino, &origen);
  std::vector<std::uint8_t> llego;
  if (!conexion.valido() ||
      send(static_cast<SOCKET>(conexion.get()), reinterpret_cast<const char*>(enviar.data()),
           static_cast<int>(enviar.size()), 0) != static_cast<int>(enviar.size()) ||
      ventrik::red::esperar(conexion, true, false, espera) != ventrik::red::Espera::lista) {
    return llego;
  }
  std::array<char, 64> buffer{};
  const int leido = recv(static_cast<SOCKET>(conexion.get()), buffer.data(), static_cast<int>(buffer.size()), 0);
  for (int i = 0; i < leido; ++i) {
    llego.push_back(static_cast<std::uint8_t>(static_cast<unsigned char>(buffer[i])));
  }
  return llego;
}

inline std::vector<std::uint8_t> bytes_de_saludo(const ventrik::protocolo::SaludoBinario& saludo) {
  const auto armado = ventrik::protocolo::armar_saludo(saludo);
  return std::vector<std::uint8_t>(armado.begin(), armado.end());
}

}
