#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <imgui.h>

#include "client/busqueda_publica.h"
#include "client/explorar_publicos.h"
#include "client/guardados.h"
#include "client/red_local.h"
#include "common/textos.h"

namespace ventrik::ui {

enum class PestanaExplorar : std::uint8_t { publicos, red_local, guardados };

struct PublicosEnPantalla {
  cliente::EstadoPublicos estado;
  std::vector<std::string> directorios;
  std::size_t directorio = 0;
  bool con_oficial = false;
  cliente::Filtro filtro;
  std::array<char, 65> texto{};
  std::vector<cliente::Pais> paises;
  std::vector<cliente::FichaBuscable> buscables;
  std::vector<cliente::FilaPublica> filas;
  bool rehacer = true;
  std::optional<std::size_t> elegida;
  std::uint64_t ahora_ms = 0;
};

struct PantallaExplorar {
  Idioma idioma{};
  bool buscando = false;
  std::vector<cliente::Encontrado> encontrados;
  std::optional<cliente::Encontrado> por_confirmar;
  PestanaExplorar pestana = PestanaExplorar::red_local;
  PublicosEnPantalla publicos;
  const std::vector<cliente::ServidorGuardado>* guardados = nullptr;
  bool nombre_valido = true;
};

struct PedidoExplorar {
  bool volver = false;
  bool buscar = false;
  bool buscar_por_puerto = false;
  std::optional<std::size_t> conectar;
  std::optional<cliente::Encontrado> confiar;
  std::optional<PestanaExplorar> pestana;
  std::optional<std::size_t> directorio;
  std::optional<std::size_t> elegir;
  std::optional<std::size_t> conectar_ficha;
  std::optional<std::size_t> estrella;
  std::optional<std::size_t> conectar_guardado;
  bool bajar_de_nuevo = false;
  std::vector<protocolo::RelayDeFicha> relays_visibles;
};

PedidoExplorar dibujar_explorar(PantallaExplorar& pantalla);
void dibujar_publicos(PantallaExplorar& pantalla, PedidoExplorar& pedido, ImVec2 desde, ImVec2 tamano);
float dibujar_barra_publicos(PantallaExplorar& pantalla, PedidoExplorar& pedido, ImVec2 desde, float ancho);
void dibujar_filas(PantallaExplorar& pantalla, PedidoExplorar& pedido, ImVec2 desde, ImVec2 tamano);
void dibujar_detalle(PantallaExplorar& pantalla, PedidoExplorar& pedido, ImVec2 desde, ImVec2 tamano);
void dibujar_guardados(PantallaExplorar& pantalla, PedidoExplorar& pedido, ImVec2 desde, ImVec2 tamano);
void recibir_publicos(PublicosEnPantalla& publicos, cliente::EstadoPublicos nuevo,
                      const std::vector<cliente::ServidorGuardado>& guardados);
void vaciar_publicos(PublicosEnPantalla& publicos);
std::string hace_cuanto(Idioma idioma, std::string_view directorio, std::uint64_t fecha_ms, std::uint64_t ahora_ms);

}
