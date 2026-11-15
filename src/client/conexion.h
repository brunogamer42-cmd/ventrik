#pragma once

#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "client/mi_identidad.h"
#include "common/cifrado/cadena.h"
#include "common/cifrado/clave.h"
#include "common/cifrado/codigo_dueno.h"
#include "common/cifrado/huella.h"
#include "common/cifrado/tls.h"
#include "common/protocol/caminos.h"
#include "common/protocol/marcos.h"
#include "common/protocol/mensajes.h"
#include "common/protocol/pedidos.h"
#include "common/red/red.h"
#include "common/version.h"

namespace ventrik::cliente {
struct LlaveTocada {
  std::vector<std::uint8_t> datos;
  std::vector<std::uint8_t> firma;
};

using TocarLlave =
    std::function<std::optional<LlaveTocada>(const std::vector<std::uint8_t>& id, gsl::span<const std::uint8_t> desafio)>;

struct Presentacion {
  std::string nombre;
  std::optional<cifrado::CodigoDueno> codigo_dueno;
  std::shared_ptr<const cifrado::Clave> identidad;
  std::shared_ptr<const cifrado::Secreto> equipo;
  std::shared_ptr<const cifrado::Secreto> contrasena;
  std::optional<std::uint32_t> segundo_paso;
  std::uint32_t generacion = 0;
  std::shared_ptr<const MisLlaves> llaves;
  TocarLlave tocar_llave;
  std::shared_ptr<const protocolo::UsarInvitacion> invitacion;
};

struct OpcionesConexion {
  std::chrono::milliseconds tiempo_para_conectar{5000};
  std::chrono::milliseconds tiempo_para_saludar{10000};
  protocolo::Hola hola{kProtocoloMinimo, kProtocoloMaximo, kVersionPrograma, 0};
  const red::Socket* cancelar = nullptr;
  std::optional<red::Direccion> origen;
  std::vector<red::Direccion> otras;
  std::vector<cifrado::Huella> atras;
  std::optional<cifrado::Huella> original;
  std::optional<protocolo::Camino> relay;
  bool sin_directos = false;
};

enum class EstadoConexion {
  conectado,
  sin_respuesta,
  cifrado_rechazado,
  huella_distinta,
  programa_viejo,
  servidor_viejo,
  rechazo_ilegible,
  cortada,
  nombre_invalido,
  nombre_en_uso,
  codigo_incorrecto,
  servidor_lleno,
  firma_rechazada,
  demasiadas,
  falta_contrasena,
  contrasena_incorrecta,
  esperar,
  ocupado,
  sin_identidad,
  falta_segundo_paso,
  segundo_paso_incorrecto,
  segundo_paso_bloqueado,
  segundo_paso_usado,
  llave_anulada,
  llave_clonada,
  sin_llave,
  sin_equipo,
  error_interno,
  invitacion_invalida,
  invitacion_vencida,
  invitacion_gastada,
  solo_con_invitacion,
  codigo_no_esta,
  sin_relay,
};

class ConexionAbierta {
 public:
  ConexionAbierta(std::unique_ptr<cifrado::ConfigTls> config, red::Socket canal);
  ~ConexionAbierta();
  ConexionAbierta(const ConexionAbierta&) = delete;
  ConexionAbierta& operator=(const ConexionAbierta&) = delete;

  const red::Socket& canal() const { return canal_; }
  cifrado::SesionTls& tls() { return *tls_; }
  protocolo::Ensamblador& ensamblador() { return ensamblador_; }
  std::vector<std::uint8_t>& sobrante() { return sobrante_; }
  void confirmar() { confirmada_ = true; }
  bool confirmada() const { return confirmada_; }

 private:
  std::unique_ptr<cifrado::ConfigTls> config_;
  red::Socket canal_;
  std::unique_ptr<cifrado::SesionTls> tls_;
  protocolo::Ensamblador ensamblador_{protocolo::kMaximoCuerpoSaludo};
  std::vector<std::uint8_t> sobrante_;
  bool confirmada_ = false;
};

struct ResultadoConexion {
  EstadoConexion estado = EstadoConexion::error_interno;
  VersionPrograma version_pedida;
  std::uint16_t protocolo = 0;
  std::string cifrado;
  int codigo = 0;
  std::uint16_t espera = 0;
  std::optional<protocolo::Presentado> presentado;
  std::optional<cifrado::CadenaSeguida> cambio;
  std::optional<cifrado::Huella> original;
  std::unique_ptr<ConexionAbierta> abierta;
  red::Direccion destino;
  bool por_relay = false;
};

ResultadoConexion conectar(const red::Direccion& destino, const cifrado::Huella& huella,
                           const Presentacion& quien, const OpcionesConexion& opciones = {});

std::unique_ptr<ConexionAbierta> abrir_conexion_de_archivos(const red::Direccion& destino, const cifrado::Huella& huella,
                                                            const protocolo::Pase32& pase,
                                                            const OpcionesConexion& opciones,
                                                            std::uint8_t& pedazos_en_vuelo);

std::optional<red::Conectado> abrir_por_relay(const protocolo::Camino& relay, const cifrado::Huella& huella,
                                              const OpcionesConexion& opciones);

void interpretar_presentacion(const protocolo::Marco& marco, ResultadoConexion& resultado);

}
