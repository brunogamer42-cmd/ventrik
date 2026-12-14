#include "server/servidor.h"

#include "common/protocol/lista_del_servidor.h"

#include <string>

namespace ventrik::servidor {

using protocolo::MotivoNegado;
using protocolo::TipoMensaje;

void Servidor::atender_lista(Instante ahora) {
  const auto anotado = puente_.anotado_en();
  if (ahora >= revisar_lista_ || anotado != anotado_en_lista_) {
    anotado_en_lista_ = anotado;
    ficha_ = armar_ficha_anotada(datos_para_lista(), config_lista_, config_red_, anotado, puente_.ms_al_relay());
    anotaciones_.poner(directorios_para_anotar(config_lista_), identidad_, ahora);
    anotaciones_.poner_ficha(ficha_);
    revisar_lista_ = ahora + std::chrono::seconds(60);
  }
  anotaciones_.atender(ahora);
  if (anotaciones_.tomar_cambio()) {
    avisar_config_de_lista();
  }
  for (const auto& aviso : anotaciones_.tomar_avisos()) {
    if (!avisar_) {
      continue;
    }
    const auto& estado = aviso.estado;
    Evento evento = Evento::lista_anotada;
    std::string detalle;
    switch (estado.estado) {
      case protocolo::EstadoDeLista::listado:
      case protocolo::EstadoDeLista::pendiente:
        evento = Evento::lista_anotada;
        break;
      case protocolo::EstadoDeLista::negado: {
        const int motivo = estado.motivo ? static_cast<int>(*estado.motivo) : 0;
        evento = Evento::lista_negada;
        detalle = std::to_string(motivo);
        break;
      }
      case protocolo::EstadoDeLista::dificultad_alta:
      case protocolo::EstadoDeLista::huella_distinta:
      case protocolo::EstadoDeLista::version_vieja:
      case protocolo::EstadoDeLista::ficha_invalida:
        evento = Evento::lista_negada;
        detalle = std::to_string(100 + static_cast<int>(estado.estado));
        break;
      case protocolo::EstadoDeLista::sin_respuesta:
        evento = Evento::lista_sin_respuesta;
        break;
      default:
        continue;
    }
    avisar_(evento, aviso.donde, detalle);
  }
  nodo_.atender(protocolo::puede_ser_nodo(opciones_.clasica, config_red_, config_lista_), fecha_de_nodo(), ahora);
}

void Servidor::cambiar_config_de_lista(Conexion& conexion, const protocolo::Marco& marco) {
  const auto pedido = protocolo::leer_mensaje<protocolo::CambiarConfigDeLista>(marco.cuerpo);
  if (!pedido) {
    error_de_protocolo(conexion);
    return;
  }
  const auto quien = permiso_para_configurar(conexion, TipoMensaje::cambiar_config_de_lista);
  if (!quien) {
    return;
  }
  const std::uint32_t id = *quien;
  const protocolo::ConfigDeLista config = pedido->config;
  const bool pedido_aceptado = base_.pedir([this, id, config](Base& base) -> std::function<void()> {
    const bool hecho = base.guardar_config_de_lista(config);
    return [this, id, config, hecho] {
      if (!hecho) {
        avisar(Evento::error_base, red::Direccion{});
        if (Conexion* conectada = buscar_conectada(id)) {
          negar(*conectada, TipoMensaje::cambiar_config_de_lista, MotivoNegado::lleno);
        }
        return;
      }
      config_lista_ = config;
      revisar_lista_ = {};
      avisar_config_de_lista();
    };
  });
  if (!pedido_aceptado) {
    negar(conexion, TipoMensaje::cambiar_config_de_lista, MotivoNegado::lleno);
  }
}

}
