#pragma once

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

#include "common/cifrado/huella.h"
#include "common/cifrado/identidad.h"
#include "common/cifrado/tls.h"
#include "common/protocol/caminos.h"
#include "common/protocol/directorio.h"
#include "common/protocol/directorio_fichas.h"
#include "common/protocol/directorio_mensajes.h"
#include "common/protocol/lista_del_servidor.h"
#include "common/protocol/marcos.h"
#include "common/protocol/relay.h"
#include "common/red/red.h"
#include "relay/consulta.h"
#include "server/lista_publica.h"
#include "server/puente_partes.h"

namespace ventrik::servidor {

constexpr std::chrono::seconds kPlazoParaConectarAlDirectorio{10};
constexpr std::chrono::seconds kPlazoDeConsultaAlDirectorio{70};
constexpr std::uint32_t kIntentosPorTandaEnSegundoPlano = 4096;
constexpr std::chrono::minutes kVentanaDeComprobacion{10};
constexpr std::uint8_t kMaximoPingsDelDirectorio = 2;

class PruebaEnSegundoPlano {
 public:
  PruebaEnSegundoPlano() = default;
  ~PruebaEnSegundoPlano();
  PruebaEnSegundoPlano(const PruebaEnSegundoPlano&) = delete;
  PruebaEnSegundoPlano& operator=(const PruebaEnSegundoPlano&) = delete;
  bool empezar(const protocolo::RelayDesafio& desafio, const cifrado::Huella::Bytes& huella_directorio);
  std::optional<std::uint64_t> tomar();
  bool trabajando() const { return estado_ != nullptr; }
  void cancelar();

 private:
  struct Estado {
    std::atomic<bool> cortar{false};
    std::atomic<bool> lista{false};
    std::uint64_t prueba = 0;
  };
  std::shared_ptr<Estado> estado_;
};

enum class TareaDeDirectorio : std::uint8_t { anotar, baja };
enum class FaseDeDirectorio : std::uint8_t {
  conectando,
  cifrando,
  esperando_bienvenida,
  esperando_desafio,
  trabajando,
  esperando_respuesta,
  terminada
};

struct ResultadoDeDirectorio {
  protocolo::EstadoDeLista estado = protocolo::EstadoDeLista::sin_respuesta;
  std::optional<protocolo::MotivoDirectorio> motivo;
  std::uint32_t segundos = 0;
};

struct LeidoDelDirectorio {
  enum class Que : std::uint8_t { nada, bienvenida, desafio, contestar_ping, terminado, cortar };
  Que que = Que::cortar;
  protocolo::RelayDesafio desafio;
  std::uint64_t marca = 0;
  ResultadoDeDirectorio resultado;
};

LeidoDelDirectorio leer_del_directorio(FaseDeDirectorio fase, TareaDeDirectorio tarea, const protocolo::Marco& marco,
                                       std::uint8_t pings);

struct PedidoAlDirectorio {
  TareaDeDirectorio tarea = TareaDeDirectorio::anotar;
  protocolo::FichaAnotada ficha;
  bool sin_prueba = false;
  bool puede_calcular = false;
};

class ConsultaAlDirectorio {
 public:
  ConsultaAlDirectorio(const protocolo::RelayConocido& directorio, std::vector<red::Direccion> destinos,
                       const cifrado::ConfigTls& config, const cifrado::IdentidadServidor& identidad,
                       PedidoAlDirectorio pedido, Instante ahora);
  ConsultaAlDirectorio(const ConsultaAlDirectorio&) = delete;
  ConsultaAlDirectorio& operator=(const ConsultaAlDirectorio&) = delete;
  void atender(Instante ahora);
  FaseDeDirectorio fase() const { return fase_; }
  const red::Socket* socket() const;
  bool quiere_escribir() const;
  const ResultadoDeDirectorio& resultado() const { return resultado_; }
  bool calculo() const { return calculo_; }
  const std::vector<red::Direccion>& destinos() const { return destinos_; }
  red::Direccion donde() const;
  bool mando() const { return mando_; }

 private:
  void conectar_siguiente(Instante ahora);
  void avanzar(Instante ahora);
  void leer(const protocolo::Marco& marco, Instante ahora);
  void responder(std::uint64_t prueba);
  void terminar(ResultadoDeDirectorio resultado);
  protocolo::RelayConocido directorio_;
  std::vector<red::Direccion> destinos_;
  const cifrado::ConfigTls& config_;
  const cifrado::IdentidadServidor& identidad_;
  PedidoAlDirectorio pedido_;
  std::size_t destino_ = 0;
  red::Socket conectando_;
  Instante intento_{};
  Instante limite_{};
  std::unique_ptr<relay::ConexionDeConsulta> consulta_;
  FaseDeDirectorio fase_ = FaseDeDirectorio::conectando;
  protocolo::RelayDesafio desafio_;
  PruebaEnSegundoPlano prueba_;
  bool calculo_ = false;
  bool mando_ = false;
  std::uint8_t pings_ = 0;
  ResultadoDeDirectorio resultado_;
};

}
