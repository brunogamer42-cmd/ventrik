#pragma once

#include <array>
#include <cstdint>
#include <optional>

#include "common/cifrado/secreto.h"
#include "common/protocol/caminos.h"
#include "common/protocol/pedidos.h"
#include "server/base.h"

namespace ventrik::servidor {
using HmacDeInvitacion = std::array<std::uint8_t, 32>;

std::optional<HmacDeInvitacion> hmac_del_secreto(const cifrado::Secreto& clave, const protocolo::SecretoInvitacion& secreto);
std::optional<HmacDeInvitacion> hmac_del_codigo(const cifrado::Secreto& clave, const protocolo::CodigoCorto& codigo);
std::uint64_t vence_ms_de(const protocolo::OpcionesDeInvitacion& opciones, std::uint64_t ahora_ms);
std::uint16_t usos_maximos_de(const protocolo::OpcionesDeInvitacion& opciones);
std::optional<InvitacionNueva> invitacion_nueva(const cifrado::Secreto& clave, const protocolo::SecretoInvitacion& secreto,
                                                const protocolo::CodigoCorto& codigo,
                                                const protocolo::OpcionesDeInvitacion& opciones,
                                                const ClaveDeUsuario& creador, std::uint64_t ahora_ms);
void sumar_huella_lenta(InvitacionNueva& nueva, const protocolo::CodigoCorto& codigo, const protocolo::ConfigDeRed& red,
                        const cifrado::Huella::Bytes& huella_servidor);
}
