#pragma once

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

#include "common/protocol/relay.h"
#include "common/red/red.h"
#include "relay/cuentas.h"
#include "relay/enchufes.h"
#include "relay/filtros.h"
#include "relay/opciones.h"
#include "relay/servidores.h"

namespace ventrik::relay {

constexpr std::size_t kLecturaDePuente = 16384;
constexpr std::size_t kSalidaMaximaDePuente = 65536;

enum class EtapaPuente { saludando, esperando_datos, unido, admitido };

struct Punta {
  red::Socket socket;
  std::vector<std::uint8_t> salida;
  std::size_t enviado = 0;
  VigiaTls vigia;
  bool cerrada = false;
};

struct Puente {
  ~Puente();
  std::uint32_t id = 0;
  std::uint32_t servidor = 0;
  red::Direccion ip;
  EtapaPuente etapa = EtapaPuente::saludando;
  Punta programa;
  Punta punta_servidor;
  protocolo::Pase32 pase{};
  Instante limite{};
  Instante ultimo_dato{};
  JuntaDeSaludo saludo;
  bool cortar = false;
};

enum class Llamado { esperar, avisar_al_servidor, cortar, lleno };
enum class Admision { admitida, lleno, no_esta };

class Puentes {
 public:
  explicit Puentes(const OpcionesRelay& opciones) : opciones_(opciones) {}
  Puentes(const Puentes&) = delete;
  Puentes& operator=(const Puentes&) = delete;

  Puente* nuevo(red::Socket socket, const red::Direccion& ip, Instante ahora);
  Llamado revisar_saludo(Puente& puente, const protocolo::SaludoBinario& saludo, TablaDeServidores& tabla,
                         Instante ahora);
  bool unir(red::Socket& socket, const red::Direccion& origen, const protocolo::SaludoBinario& saludo,
            TablaDeServidores& tabla, Instante ahora);
  Admision admitir(std::uint32_t servidor, const protocolo::Pase32& pase, std::uint16_t tope);
  Puente* por_pase(std::uint32_t servidor, const protocolo::Pase32& pase);
  void cortar_ip(std::uint32_t servidor, const red::Direccion& ip);
  void cortar_servidor(std::uint32_t servidor);
  std::uint16_t admitidas(std::uint32_t servidor) const;
  void vencer(Instante ahora);
  std::vector<std::uint32_t> quitar_cortados();
  std::vector<std::unique_ptr<Puente>>& todos() { return puentes_; }
  Instante proximo_plazo() const;

 private:
  std::size_t contar(std::uint32_t servidor, EtapaPuente etapa) const;
  bool cabe_ip(const red::Direccion& ip, bool unidos, std::size_t por_ip) const;

  const OpcionesRelay& opciones_;
  std::vector<std::unique_ptr<Puente>> puentes_;
  std::uint32_t proximo_id_ = 1;
};

struct Permisos {
  bool leer_programa = false;
  bool leer_servidor = false;
  bool escribir_programa = false;
  bool escribir_servidor = false;
};

std::size_t bombear(Puente& puente, ServidorAnotado& servidor, TablaDeServidores& tabla, CubetaDeBytes& total,
                    const Permisos& listos, Instante ahora);
bool quiere_leer(const Punta& de, const Punta& hacia, ServidorAnotado& servidor, CubetaDeBytes& total, bool admitido,
                 Instante ahora);

}
