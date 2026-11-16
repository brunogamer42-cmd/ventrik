#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "common/cifrado/huella.h"
#include "common/protocol/caminos.h"
#include "common/protocol/hostear.h"
#include "common/protocol/pedidos.h"
#include "common/red/red.h"

namespace ventrik::cliente {

enum class LecturaDeInvitacion { vacia, enlace, codigo, ilegible };

struct InvitacionLeida {
  LecturaDeInvitacion lectura = LecturaDeInvitacion::vacia;
  std::vector<red::Direccion> direcciones;
  std::optional<cifrado::Huella::Bytes> huella;
  std::shared_ptr<const protocolo::UsarInvitacion> uso;
  std::optional<protocolo::RelayConocido> relay;
};

protocolo::ReglasDeEnlace reglas_de_esta_pc();
InvitacionLeida leer_invitacion(std::string_view texto, const protocolo::ReglasDeEnlace& reglas);
std::optional<protocolo::PrimeraInvitacion> primera_invitacion(const protocolo::OpcionesDeInvitacion& opciones);
std::string enlace_para_compartir(const protocolo::SecretoInvitacion& secreto, const cifrado::Huella::Bytes& huella,
                                  const protocolo::Caminos& caminos, const std::vector<red::Direccion>& extra);
std::vector<red::Direccion> direcciones_para_invitar(const std::vector<red::Placa>& placas, std::uint16_t puerto);
protocolo::Caminos caminos_de_primera(const protocolo::ConfigDeRed& config, const std::vector<red::Direccion>& directas);

}
