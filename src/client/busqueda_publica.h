#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "client/guardados.h"
#include "client/ping_de_explorar.h"
#include "client/red_local.h"
#include "common/protocol/directorio_fichas.h"
#include "common/red/red.h"

namespace ventrik::cliente {

constexpr char kSinPais[] = "--";

enum class OrdenPublico : std::uint8_t { ping, personas, nombre };

struct Filtro {
  std::string texto;
  std::uint8_t categoria = 0;
  std::string pais;
  bool con_lugar = false;
  bool sin_contrasena = false;
  OrdenPublico orden = OrdenPublico::ping;
};

struct Pais {
  std::string codigo;
  std::string nombre;
};

struct FichaBuscable {
  std::wstring nombre;
  std::wstring otros;
  std::wstring forma;
  bool parece_falso = false;
  bool guardado = false;
};

struct FilaPublica {
  std::size_t cual = 0;
  bool por_nombre = true;
};

std::vector<Pais> leer_paises(std::string_view lista);
std::vector<FichaBuscable> preparar(const std::vector<protocolo::FichaPublica>& fichas, const std::vector<Pais>& paises);
void marcar_publicas(std::vector<FichaBuscable>& buscables, const std::vector<protocolo::FichaPublica>& fichas,
                     const std::vector<ServidorGuardado>& guardados);
std::vector<FilaPublica> filtrar(const std::vector<protocolo::FichaPublica>& fichas,
                                 const std::vector<FichaBuscable>& buscables, const Filtro& filtro,
                                 const PingsDeExplorar& pings);
std::optional<std::size_t> guardado_igual(const protocolo::FichaPublica& ficha,
                                          const std::vector<ServidorGuardado>& guardados);
red::Direccion destino_de(const protocolo::FichaPublica& ficha);
ServidorGuardado guardado_de_ficha(const protocolo::FichaPublica& ficha, std::string_view apodo, std::uint64_t ahora_ms);
std::optional<std::size_t> en_red_local(const protocolo::FichaPublica& ficha, const std::vector<Encontrado>& encontrados);

}
