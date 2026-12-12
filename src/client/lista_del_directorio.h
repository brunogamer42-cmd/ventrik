#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>
#include <optional>
#include <vector>

#include "common/cifrado/huella.h"
#include "common/protocol/caminos.h"
#include "common/protocol/directorio.h"
#include "common/protocol/directorio_fichas.h"
#include "common/protocol/directorio_lista.h"
#include "common/protocol/directorio_mensajes.h"
#include "common/protocol/hola_envuelto.h"
#include "common/protocol/marcos.h"
#include "common/protocol/relay.h"
#include "common/red/red.h"

namespace ventrik::cliente {

constexpr std::chrono::milliseconds kPlazoDeLista{60000};
constexpr std::chrono::minutes kCadaCuantoLaLista{5};
constexpr std::chrono::seconds kMinimoTrasNegado{60};

protocolo::HolaEnvuelto hola_del_programa();

enum class ResultadoDeLista : std::uint8_t { nueva, sin_cambios, negado, dificil, otra_version, sin_directorio, cortada };

struct ListaBajada {
  ResultadoDeLista resultado = ResultadoDeLista::sin_directorio;
  std::uint64_t version = 0;
  std::vector<protocolo::FichaPublica> fichas;
  protocolo::MotivoDirectorio motivo = protocolo::MotivoDirectorio::demasiado_rapido;
  std::uint32_t segundos_de_espera = 0;
};

struct VueltaDeLista {
  bool bienvenida = false;
  std::optional<protocolo::RelayDesafio> desafio;
  std::optional<protocolo::ArmadoDeLista> armado;
  std::optional<ListaBajada> fin;
};

enum class PasoDeLista : std::uint8_t { seguir, pedir, terminar };

PasoDeLista atender_marco(VueltaDeLista& vuelta, const protocolo::Marco& marco);
std::optional<std::uint64_t> calcular_prueba(const protocolo::RelayDesafio& desafio,
                                             const cifrado::Huella::Bytes& huella_directorio,
                                             const std::atomic<bool>& cortar);
ListaBajada bajar_lista(const protocolo::RelayConocido& directorio, std::uint64_t version_que_tengo,
                        const red::Socket* cancelar, const std::atomic<bool>& cortar);

}
