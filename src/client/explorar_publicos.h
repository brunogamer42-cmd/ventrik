#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include "client/guardados.h"
#include "client/lista_del_directorio.h"
#include "client/lista_guardada.h"
#include "client/ping_de_explorar.h"
#include "common/cifrado/huella.h"
#include "common/protocol/caminos.h"
#include "common/protocol/directorio_fichas.h"
#include "common/red/red.h"

namespace ventrik::cliente {

constexpr std::chrono::hours kDormidoSinPantalla{24};

struct EstadoPublicos {
  std::vector<protocolo::FichaPublica> fichas;
  bool lista_nueva = false;
  std::uint64_t version = 0;
  std::uint64_t fecha_ms = 0;
  bool bajando = false;
  bool midiendo = false;
  ResultadoDeLista ultimo = ResultadoDeLista::sin_directorio;
  std::uint32_t segundos_de_espera = 0;
  PingsDeExplorar pings;
  std::uint64_t numero_de_pings = 0;
  std::optional<cifrado::Huella::Bytes> respondio;
};

struct Medidores {
  std::function<ListaBajada(const protocolo::RelayConocido&, std::uint64_t, const red::Socket*,
                            const std::atomic<bool>&)>
      lista = bajar_lista;
  std::function<std::optional<std::uint16_t>(const red::Direccion&, const red::Socket*)> directo = medir_directo;
  std::function<std::optional<std::uint16_t>(const protocolo::RelayDeFicha&, const red::Socket*)> relay = medir_relay;
};

std::vector<protocolo::RelayConocido> directorios_para_mirar(const Guardados& guardados,
                                                              const std::optional<protocolo::RelayConocido>& oficial);
std::string nombre_para_mostrar(const protocolo::RelayConocido& directorio);
bool hay_que_bajar(std::uint64_t fecha_ms, std::uint64_t ahora_ms);

struct MarcaDeBajada {
  std::uint64_t version = 0;
  std::uint64_t fecha_ms = 0;
  std::uint64_t proxima_bajada = 0;
  std::uint64_t sin_pedir_hasta = 0;
};

void empezar_apertura(std::optional<ListaGuardada> cache, std::uint64_t respuesta_ms, std::uint64_t ahora_ms,
                      MarcaDeBajada& marca, EstadoPublicos& estado);
void anotar_bajada(ListaBajada& bajada, std::uint64_t ahora_ms, MarcaDeBajada& marca, EstadoPublicos& estado);
void anotar_ping_relay(const ClaveDeRelay& clave, std::optional<std::uint16_t> ms, EstadoPublicos& estado);
void anotar_ping_directo(const cifrado::Huella::Bytes& huella, std::optional<std::uint16_t> ms,
                         EstadoPublicos& estado);

class ExplorarPublicos {
 public:
  explicit ExplorarPublicos(std::function<void()> al_cambiar = {}, Medidores medidores = {});
  ~ExplorarPublicos();
  ExplorarPublicos(const ExplorarPublicos&) = delete;
  ExplorarPublicos& operator=(const ExplorarPublicos&) = delete;

  void abrir(std::wstring carpeta, protocolo::RelayConocido directorio);
  void cerrar();
  void medir(const protocolo::FichaPublica& ficha);
  void visibles(std::vector<protocolo::RelayDeFicha> relays);
  void bajar_de_nuevo();
  std::optional<EstadoPublicos> novedades();

 private:
  struct Pedido {
    std::uint64_t apertura = 0;
    std::wstring carpeta;
    protocolo::RelayConocido directorio;
  };

  void trabajar();
  bool publicar(std::uint64_t apertura, const std::function<void(EstadoPublicos&)>& cambio);

  std::function<void()> al_cambiar_;
  Medidores medidores_;
  std::mutex candado_;
  std::optional<Pedido> pedido_;
  std::uint64_t apertura_ = 0;
  bool salir_ = false;
  EstadoPublicos estado_;
  bool hay_novedades_ = false;
  std::optional<protocolo::FichaPublica> por_medir_;
  std::vector<protocolo::RelayDeFicha> visibles_;
  bool bajar_ya_ = false;
  std::atomic<bool> cortar_{false};
  red::Despertador aviso_;
  red::Despertador corte_;
  std::thread hilo_;
};

}
