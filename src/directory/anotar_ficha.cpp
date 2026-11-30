#include "directory/consultas_directorio.h"
#include "common/cifrado/clave.h"
#include "common/plegado.h"
#include "common/protocol/relay.h"

#include <type_traits>
#include <variant>

namespace ventrik::directorio {

void anotar(ConsultaDirectorio& consulta, const protocolo::Marco& marco, ContextoDirectorio& contexto, Instante ahora) {
  const auto origen = consulta.conexion.origen();

  auto rechazar = [&](protocolo::MotivoDirectorio motivo, std::uint32_t segundos, std::optional<EventoDirectorio> evento) {
    negar(consulta, protocolo::TipoMensaje::directorio_anotar, Negativa{motivo, segundos});
    if (evento) {
      contexto.registro.avisar(*evento, origen, ahora);
    }
  };

  auto pedido = leer_o_cortar<protocolo::DirectorioAnotar>(consulta, marco);
  if (!pedido) {
    return;
  }

  auto huella_opt = cifrado::huella_de_publica(pedido->clave);
  if (!huella_opt) {
    rechazar(protocolo::MotivoDirectorio::firma_invalida, 0, EventoDirectorio::firma_invalida);
    contar_falla(contexto, origen, ahora);
    return;
  }
  const auto huella = huella_opt->bytes();

  const bool renovacion = contexto.libro.es_renovacion(huella, origen, pedido->ficha);

  if (!renovacion && consulta.dificultad > 0 &&
      !protocolo::prueba_de_trabajo_valida(consulta.desafio, contexto.huella, pedido->prueba_de_trabajo, consulta.dificultad)) {
    rechazar(protocolo::MotivoDirectorio::prueba_de_trabajo, 0, EventoDirectorio::prueba_de_trabajo_mala);
    return;
  }

  if (!cifrado::verificar_firma(pedido->clave, protocolo::lo_que_se_firma(protocolo::kEtiquetaDirectorio, contexto.huella, consulta.desafio), pedido->firma)) {
    rechazar(protocolo::MotivoDirectorio::firma_invalida, 0, EventoDirectorio::firma_invalida);
    contar_falla(contexto, origen, ahora);
    return;
  }

  if (es_nombre_de_fabrica(pedido->ficha.ficha.nombre)) {
    rechazar(protocolo::MotivoDirectorio::nombre_de_fabrica, 0, EventoDirectorio::nombre_de_fabrica);
    return;
  }

  if (contexto.base != nullptr) {
    const auto veredicto = contexto.base->revisar_nombre(pedido->ficha.ficha.nombre, huella, contexto.ms_de_pared);
    if (veredicto == VeredictoDeNombre::imita_a_otro) {
      rechazar(protocolo::MotivoDirectorio::imita_a_otro, 0, EventoDirectorio::imita_a_otro);
      if (renovacion) {
        contexto.libro.dar_de_baja(huella);
      }
      return;
    }
    if (veredicto == VeredictoDeNombre::error) {
      contexto.registro.avisar(EventoDirectorio::error_base, origen, ahora);
    }
  }

  auto eleccion = elegir_camino(pedido->ficha, origen, contexto.donde);
  if (eleccion.rehacer_redes) {
    contexto.pedir_redes = true;
  }
  if (eleccion.negativa) {
    std::optional<EventoDirectorio> evento;
    if (eleccion.negativa->motivo == protocolo::MotivoDirectorio::ficha_invalida) {
      evento = EventoDirectorio::ficha_invalida;
    } else if (eleccion.negativa->motivo == protocolo::MotivoDirectorio::no_permitido) {
      evento = EventoDirectorio::no_permitido;
    }
    rechazar(eleccion.negativa->motivo, eleccion.negativa->segundos, evento);
    if (eleccion.negativa->motivo == protocolo::MotivoDirectorio::ficha_invalida) {
      contar_falla(contexto, origen, ahora);
    }
    return;
  }

  const auto respuesta = contexto.libro.anotar(*pedido, huella, origen, consulta.version, eleccion, ahora);
  std::visit([&](const auto& valor) {
    using T = std::decay_t<decltype(valor)>;
    if constexpr (std::is_same_v<T, protocolo::DirectorioAnotado>) {
      consulta.conexion.mandar(valor);
      consulta.conexion.despedir();
      if (valor.estado == protocolo::EstadoDeAnotacion::pendiente) {
        contexto.registro.avisar(EventoDirectorio::anotado, origen, ahora);
      }
    } else if constexpr (std::is_same_v<T, protocolo::DirectorioNegado>) {
      consulta.conexion.mandar(valor);
      consulta.conexion.despedir();
      std::optional<EventoDirectorio> evento;
      switch (valor.motivo) {
        case protocolo::MotivoDirectorio::lleno:
          evento = EventoDirectorio::lleno;
          break;
        case protocolo::MotivoDirectorio::demasiados_desde_tu_red:
          evento = EventoDirectorio::demasiados_desde_tu_red;
          break;
        case protocolo::MotivoDirectorio::demasiado_rapido:
          evento = EventoDirectorio::demasiado_rapido;
          break;
        case protocolo::MotivoDirectorio::ficha_invalida:
          evento = EventoDirectorio::ficha_invalida;
          contar_falla(contexto, origen, ahora);
          break;
        case protocolo::MotivoDirectorio::no_permitido:
          evento = EventoDirectorio::no_permitido;
          break;
        default:
          break;
      }
      if (evento) {
        contexto.registro.avisar(*evento, origen, ahora);
      }
    }
  }, respuesta);
}

}
