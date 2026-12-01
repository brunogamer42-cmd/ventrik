#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <vector>

#include "common/cifrado/huella.h"
#include "common/cifrado/identidad.h"
#include "common/cifrado/tls.h"
#include "common/protocol/caminos.h"
#include "common/protocol/pedidos.h"
#include "common/protocol/relay.h"
#include "common/red/red.h"
#include "server/base.h"
#include "server/proteccion.h"
#include "server/puente_consulta.h"
#include "server/puente_partes.h"

namespace ventrik::servidor {

class PuenteRelay {
 public:
  bool iniciar(const protocolo::ConfigDeRed& config, const cifrado::IdentidadServidor& identidad, EnviarUdp enviar,
               Instante ahora);
  std::vector<const red::Socket*> para_leer() const;
  std::vector<const red::Socket*> para_escribir() const;
  Instante espera(Instante ahora) const;
  void atender(Instante ahora, const PuedeEntrar& puede_entrar);
  std::vector<NuevaPorRelay> tomar_nuevas();
  void atender_control(const protocolo::ControlUdp& control, const red::Direccion& origen, Instante ahora);
  void admitida(const protocolo::Pase32& pase);
  void cortar(const red::Direccion& ip, std::uint32_t segundos);
  void salio(const protocolo::Pase32& pase);
  void alta_de_voz(const protocolo::Pase32& pase, std::uint64_t numero);
  void baja_de_voz(std::uint64_t numero);
  void codigos(const std::vector<HuellaLentaGuardada>& activos);
  bool pide_codigos();
  std::optional<cifrado::Huella::Bytes> anotado_en() const;
  std::uint16_t ms_al_relay() const;
  protocolo::EstadoRelay estado() const { return estado_; }
  void tope_de_conexiones(std::size_t tope) { tope_conexiones_ = tope; }
  void cerrar() {
    prendido_ = false;
    consulta_.reset();
    datos_.cerrar();
    eleccion_.cerrar();
    destinos_.clear();
    entregadas_.clear();
    por_abrir_.clear();
    numeros_por_relay_.clear();
    enviados_.clear();
    pedir_codigos_ = false;
    anotada_ = false;
    estado_ = protocolo::EstadoRelay::apagado;
  }

 private:
  struct Entregada {
    red::Direccion ip;
    bool admitida = false;
  };
  void olvidar();
  void atender_consulta(Instante ahora, const PuedeEntrar& puede_entrar);
  void recibir_personas(Instante ahora, const PuedeEntrar& puede_entrar);
  void caida(Instante ahora);
  void mandar_aviso(Instante ahora);

  bool prendido_ = false;
  EnviarUdp enviar_;
  const cifrado::IdentidadServidor* identidad_ = nullptr;
  std::unique_ptr<cifrado::ConfigTls> config_;
  EleccionDeRelay eleccion_;
  std::unique_ptr<ConsultaAlRelay> consulta_;
  std::vector<red::Direccion> destinos_;
  DatosDelRelay datos_;
  std::map<protocolo::Pase32, Entregada> entregadas_;
  std::vector<protocolo::RelayPersonaNueva> por_abrir_;
  std::size_t tope_conexiones_ = 0;
  std::set<std::uint64_t> numeros_por_relay_;
  std::vector<std::array<std::uint8_t, protocolo::kBytesHuellaLenta>> enviados_;
  bool pedir_codigos_ = false;
  bool anotada_ = false;
  Instante ultimo_udp_{};
  protocolo::EstadoRelay estado_ = protocolo::EstadoRelay::apagado;
};

}
