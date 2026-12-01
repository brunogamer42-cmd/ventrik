#include "server/anotaciones.h"

#include <algorithm>
#include <chrono>
#include <optional>
#include <utility>

namespace ventrik::servidor {

Toca que_toca(const EstadoDeDirectorio& estado, const FichaArmada& ficha) {
  Instante pronta = estado.proxima;
  if ((estado.ultimo_final == protocolo::EstadoDeLista::listado ||
       estado.ultimo_final == protocolo::EstadoDeLista::pendiente) &&
      estado.cambiada) {
    pronta = std::min(estado.proxima, estado.intento_en + kEntreCambiosDeFicha);
  }
  if ((estado.quitado || !ficha.ficha) && estado.mandada) {
    return Toca{pronta, TareaDeDirectorio::baja};
  }
  if (estado.quitado || !ficha.ficha) {
    return Toca{};
  }
  return Toca{pronta, TareaDeDirectorio::anotar};
}

bool puede_calcular(const EstadoDeDirectorio& estado, Instante ahora) {
  return !estado.ultima_prueba || ahora - *estado.ultima_prueba >= kEntrePruebasDeTrabajo;
}

bool es_renovacion(const EstadoDeDirectorio& estado, const protocolo::FichaAnotada& ficha) {
  if (!estado.renovacion || !estado.mandada) {
    return false;
  }
  const auto& anterior = *estado.mandada;
  if (anterior.relay && ficha.relay) {
    if (anterior.relay->huella != ficha.relay->huella) {
      return false;
    }
    const auto& ca = anterior.relay->camino;
    const auto& cn = ficha.relay->camino;
    return ca.tipo == cn.tipo && ca.direccion == cn.direccion && ca.nombre == cn.nombre;
  }
  if (!anterior.relay && !ficha.relay) {
    return anterior.puerto == ficha.puerto;
  }
  return false;
}

bool aplicar(EstadoDeDirectorio& estado, TareaDeDirectorio tarea, const ResultadoDeDirectorio& resultado,
             const std::optional<protocolo::FichaAnotada>& mandada, bool calculo, Instante ahora) {
  estado.intento_en = ahora;
  estado.cambiada = false;
  if (calculo) {
    estado.ultima_prueba = ahora;
  }
  Instante proxima = estado.proxima;
  switch (resultado.estado) {
    case protocolo::EstadoDeLista::listado:
    case protocolo::EstadoDeLista::pendiente:
      proxima = ahora + espera_para_renovar(static_cast<std::uint16_t>(resultado.segundos));
      estado.renovacion = true;
      estado.mandada = mandada;
      estado.sin_respuesta = 0;
      break;
    case protocolo::EstadoDeLista::esperando:
      if (tarea == TareaDeDirectorio::baja) {
        estado.mandada.reset();
        estado.renovacion = false;
        proxima = ahora;
      } else {
        proxima = estado.ultima_prueba ? *estado.ultima_prueba + kEntrePruebasDeTrabajo
                                       : ahora + std::chrono::seconds(60);
      }
      break;
    case protocolo::EstadoDeLista::negado:
      if (resultado.motivo == protocolo::MotivoDirectorio::ficha_invalida ||
          resultado.motivo == protocolo::MotivoDirectorio::firma_invalida) {
        proxima = ahora + kEsperaDeFichaInvalida;
      } else if (resultado.motivo == protocolo::MotivoDirectorio::prueba_de_trabajo) {
        if (estado.renovacion) {
          proxima = ahora + std::min(kMaximaEsperaTrasNegado,
                                     std::max(std::chrono::seconds(1),
                                              std::chrono::seconds{static_cast<std::chrono::seconds::rep>(resultado.segundos)}));
          estado.renovacion = false;
        } else {
          proxima = ahora + espera_tras_negado(resultado.segundos);
        }
      } else {
        proxima = ahora + espera_tras_negado(resultado.segundos);
      }
      break;
    case protocolo::EstadoDeLista::sin_respuesta:
      ++estado.sin_respuesta;
      proxima = ahora + espera_sin_respuesta(estado.sin_respuesta);
      break;
    case protocolo::EstadoDeLista::dificultad_alta:
      proxima = ahora + kEntrePruebasDeTrabajo;
      break;
    case protocolo::EstadoDeLista::huella_distinta:
    case protocolo::EstadoDeLista::version_vieja:
      proxima = ahora + kEsperaDeVersionVieja;
      break;
    case protocolo::EstadoDeLista::ficha_invalida:
    case protocolo::EstadoDeLista::nombre_de_fabrica:
    case protocolo::EstadoDeLista::esperando_relay:
    case protocolo::EstadoDeLista::anotando:
      proxima = ahora + espera_sin_respuesta(1);
      break;
  }
  estado.proxima = proxima;
  std::uint32_t segundos = 0;
  if (resultado.estado != protocolo::EstadoDeLista::listado &&
      resultado.estado != protocolo::EstadoDeLista::pendiente) {
    const auto dif = std::chrono::duration_cast<std::chrono::seconds>(proxima - ahora).count();
    segundos = static_cast<std::uint32_t>(std::max<std::int64_t>(0, dif));
  }
  const auto motivo_anterior = estado.visible.motivo;
  estado.visible = {estado.directorio.huella, resultado.estado, resultado.motivo, segundos};
  const bool cambio = resultado.estado != estado.ultimo_final || resultado.motivo != motivo_anterior;
  estado.ultimo_final = resultado.estado;
  return cambio;
}

void acotar_quitados(std::vector<EstadoDeDirectorio>& estados) {
  std::size_t quitados = 0;
  estados.erase(std::remove_if(estados.begin(), estados.end(),
                               [&quitados](const EstadoDeDirectorio& estado) {
                                 return estado.quitado && ++quitados > protocolo::kMaximoEstadosDeLista;
                               }),
                estados.end());
}

}
