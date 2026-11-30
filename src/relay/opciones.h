#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <string>

#include "common/red/red.h"
#include "server/proteccion.h"

namespace ventrik::relay {

using Instante = servidor::Instante;
using Reloj = std::chrono::steady_clock;

servidor::OpcionesProteccion proteccion_del_relay();

struct OpcionesDePrueba {
  std::size_t pruebas_a_la_vez = 16;
  double pruebas_por_hora_por_ip = 6;
  double pruebas_por_hora_total = 120;
  bool probar_esta_pc = false;
};

struct OpcionesRelay {
  red::Direccion escuchar{0, red::kPuertoRelay};
  std::wstring carpeta;
  std::string direccion_publica;
  bool sin_consola = false;
  std::size_t servidores = 32;
  std::size_t servidores_por_ip = 2;
  std::size_t servidores_por_bloque = 4;
  std::size_t servidores_por_bloque_48 = 8;
  double anotaciones_por_minuto = 10;
  std::chrono::seconds cesion_tras{600};
  std::size_t casi_lleno = 24;
  std::size_t muy_lleno = 29;
  std::uint8_t dificultad = 18;
  std::uint8_t dificultad_alta = 20;
  std::chrono::seconds plazo_para_anotarse{30};
  std::uint16_t personas = 16;
  std::size_t otras_por_servidor = 16;
  std::size_t otras_por_ip = 4;
  std::size_t medias_por_servidor = 4;
  std::size_t medias_por_ip = 4;
  std::chrono::milliseconds plazo_puente{5000};
  std::chrono::milliseconds vence_pase{10000};
  std::chrono::milliseconds tiempo_para_saludar{10000};
  std::uint32_t bytes_por_segundo_servidor = 500000;
  std::uint32_t bytes_por_segundo_otras = 125000;
  std::uint64_t bytes_por_segundo_total = 2500000;
  std::uint64_t cuota_diaria_servidor = 10ull << 30;
  std::uint64_t cuota_diaria_ip = 20ull << 30;
  std::chrono::seconds inactividad_puente{120};
  std::chrono::seconds inactividad_servidor{150};
  std::chrono::seconds inactividad_programa{30};
  std::size_t consultas_por_ip = 4;
  std::size_t consultas_en_total = 256;
  std::size_t puentes_en_total = 800;
  std::size_t pruebas_a_la_vez = 16;
  double pruebas_por_hora_por_ip = 6;
  double pruebas_por_hora_total = 120;
  double busquedas_por_minuto_por_ip = 12;
  bool probar_esta_pc = false;
  servidor::OpcionesProteccion proteccion = proteccion_del_relay();
};

enum class Pedido { correr, uso };

struct LineaDeComandos {
  Pedido pedido = Pedido::uso;
  OpcionesRelay opciones;
};

LineaDeComandos leer_linea_de_comandos(int cantidad, wchar_t** argumentos);

}

