#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "common/protocol/pedidos.h"
#include "common/textos.h"

namespace ventrik::ui {

struct InvitacionALaVista {
  std::uint32_t id = 0;
  std::string enlace;
  std::string corto;
  std::string codigo;
  std::string relay;
  protocolo::OpcionesDeInvitacion opciones;
};

struct PantallaInvitar {
  Idioma idioma{};
  bool conectado = false;
  bool solo_un_uso = false;
  bool cargando = false;
  std::string huella;
  std::string error;
  std::optional<InvitacionALaVista> vista;
  protocolo::OpcionesDeInvitacion opciones;
  std::vector<protocolo::InvitacionInfo> activas;
  bool copiado = false;
  bool copiado_completo = false;
};

struct PedidoInvitar {
  bool cerrar = false;
  bool recordar = false;
  std::optional<protocolo::OpcionesDeInvitacion> crear;
  std::optional<std::uint32_t> anular;
};

inline bool se_puede_anular(const protocolo::InvitacionInfo& info, std::uint64_t ahora_ms) {
  if (info.anulada) {
    return false;
  }
  if (info.vence_ms != 0 && info.vence_ms <= ahora_ms) {
    return false;
  }
  if (info.usos_maximos != 0 && info.usos >= info.usos_maximos) {
    return false;
  }
  return true;
}

void olvidar_invitacion(PantallaInvitar& pantalla);
std::vector<std::uint8_t> vencimientos_que_se_ofrecen(bool solo_un_uso);
std::vector<std::uint8_t> usos_que_se_ofrecen(bool solo_un_uso);
protocolo::OpcionesDeInvitacion opciones_para_crear(const PantallaInvitar& pantalla, bool de_un_solo_uso);
protocolo::OpcionesDeInvitacion opciones_para_recordar(const PantallaInvitar& pantalla,
                                                       const protocolo::OpcionesDeInvitacion& guardadas);
void negar_invitacion(PantallaInvitar& pantalla, const protocolo::Negado& negado);
float dibujar_invitaciones(PantallaInvitar& pantalla, PedidoInvitar& pedido, float x, float y, float ancho);
PedidoInvitar dibujar_invitar(PantallaInvitar& pantalla);

}
