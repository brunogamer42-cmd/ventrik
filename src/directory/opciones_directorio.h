#pragma once

#include "common/protocol/caminos.h"
#include "common/protocol/directorio.h"
#include "common/red/red.h"
#include "relay/opciones.h"
#include "server/proteccion.h"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace ventrik::directorio {
using relay::Instante;
using relay::Reloj;

constexpr std::size_t kMaximoRelaysPropios = 4;
constexpr std::size_t kMaximoCuerpoDirectorio = 8192;
constexpr wchar_t kArchivoBaseDirectorio[] = L"\\directorio.db";
constexpr wchar_t kArchivoRegistroDirectorio[] = L"\\registro.txt";

struct OpcionesDirectorio {
  red::Direccion escuchar{0, red::kPuertoDirectorio};
  std::wstring carpeta;
  std::string direccion_publica;
  std::vector<protocolo::EnlaceDeRelay> relays_propios;
  bool sin_consola = false;
  std::size_t fichas = protocolo::kMaximoFichas;
  std::size_t bytes_de_fichas = protocolo::kMaximoBytesDeLista;
  std::size_t fichas_por_ip = 4;
  std::size_t fichas_por_red = 8;
  std::size_t fichas_por_relay = 32;
  std::size_t pendientes_por_relay = 4;
  std::size_t pendientes_por_relay_por_ip = 1;
  std::size_t pendientes_en_total = 200;
  std::size_t bytes_de_pendientes = 131072;
  std::chrono::seconds castigo_por_pendiente{600};
  std::size_t casi_lleno_por_mil = 900;
  std::size_t muy_lleno_por_mil = 975;
  std::uint8_t dificultad = 18;
  std::uint8_t dificultad_alta = 20;
  double nuevas_por_ip_por_minuto = 4;
  double nuevas_por_segundo = 10;
  std::chrono::seconds sin_lista_al_arrancar{360};
  std::size_t listas_por_ip = 2;
  std::chrono::minutes ventana_de_listas{10};
  double bytes_de_lista_por_minuto = 6291456;
  std::size_t listas_a_la_vez = 32;
  std::chrono::seconds sin_avance_en_lista{15};
  std::chrono::seconds entre_fotos{60};
  std::uint16_t renovar_listado = protocolo::kMaximoSegundosRenovar;
  std::uint16_t renovar_pendiente = protocolo::kMinimoSegundosRenovar;
  std::chrono::seconds margen_de_vencimiento{60};
  std::chrono::minutes comprobar_cada{10};
  std::chrono::seconds entre_comprobaciones{60};
  std::size_t fallas_para_sacar = 3;
  std::chrono::seconds plazo_de_comprobacion{10};
  std::chrono::seconds plazo_de_un_nombre{30};
  std::size_t comprobaciones_a_la_vez = 32;
  std::size_t comprobaciones_por_destino = 4;
  std::chrono::seconds entre_conexiones_por_destino{1};
  std::size_t cortes_por_clase_por_minuto = 1;
  std::size_t nombres_nuevos_por_ip_por_dia = 8;
  std::size_t nombres_por_guardar = 2000;
  std::chrono::seconds entre_redes{60};
  std::chrono::milliseconds tiempo_para_saludar{10000};
  std::chrono::milliseconds cede_sin_saludo{2000};
  std::chrono::seconds plazo_de_tarea{60};
  std::size_t consultas_por_ip = 4;
  std::size_t consultas_por_bloque = 16;
  std::size_t consultas_en_total = 256;
  std::size_t consultas_reservadas = 64;
  std::size_t reportes_por_ip = 5;
  std::size_t reportes_en_total = 60;
  std::size_t consultas_de_reportes_por_ip = 30;
  std::size_t consultas_de_reportes_en_total = 600;
  std::chrono::minutes ventana_de_reportes{60};
  relay::OpcionesDePrueba pruebas;
  servidor::OpcionesProteccion proteccion = relay::proteccion_del_relay();
};

enum class Pedido { correr, uso };

struct LineaDeComandos {
  Pedido pedido = Pedido::correr;
  OpcionesDirectorio opciones;
};

LineaDeComandos leer_linea_de_comandos(int cantidad, wchar_t** argumentos);
}
