#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include <gsl/gsl>

#include "common/cifrado/huella.h"
#include "common/niveles.h"
#include "common/protocol/caminos.h"
#include "common/protocol/directorio_config.h"
#include "common/protocol/directorio_ficha.h"
#include "common/protocol/directorio_fichas.h"
#include "common/protocol/lista_del_servidor.h"
#include "common/red/red.h"
#include "server/proteccion.h"

namespace ventrik::servidor {

constexpr std::chrono::seconds kEntreCambiosDeFicha{60};
constexpr std::chrono::seconds kPrimeraEsperaSinRespuesta{60};
constexpr std::chrono::seconds kMaximaEsperaSinRespuesta{1800};
constexpr std::chrono::seconds kMinimaEsperaParaRenovar{60};
constexpr std::chrono::seconds kMaximaEsperaParaRenovar{300};
constexpr std::chrono::seconds kMaximaEsperaTrasNegado{86400};
constexpr std::chrono::seconds kEntrePruebasDeTrabajo{3600};
constexpr std::chrono::seconds kEsperaDeFichaInvalida{600};
constexpr std::chrono::seconds kEsperaDeVersionVieja{1800};

struct DatosParaLista {
  std::string nombre;
  std::uint16_t puerto = 0;
  std::uint16_t personas = 0;
  std::uint16_t tope = 0;
  bool con_contrasena = false;
  bool solo_con_invitacion = false;
  Nivel nivel = Nivel::basico;
  std::vector<protocolo::CanalDeFicha> canales;
};

struct FichaArmada {
  std::optional<protocolo::FichaAnotada> ficha;
  protocolo::EstadoDeLista si_no_hay = protocolo::EstadoDeLista::esperando;
};

struct DirectorioActivo {
  cifrado::Huella::Bytes huella{};
  std::optional<red::Direccion> ip;
};

std::vector<protocolo::RelayConocido> directorios_para_anotar(const protocolo::ConfigDeLista& config,
                                                             const std::optional<protocolo::RelayConocido>& oficial,
                                                             const std::optional<red::Direccion>& placa);
FichaArmada armar_ficha_anotada(const DatosParaLista& datos, const protocolo::ConfigDeLista& lista,
                                const protocolo::ConfigDeRed& red,
                                const std::optional<cifrado::Huella::Bytes>& anotado_en, std::uint16_t ms_al_relay);
bool misma_ficha_sin_ms(const protocolo::FichaAnotada& a, const protocolo::FichaAnotada& b);

std::chrono::seconds espera_sin_respuesta(std::uint32_t veces);
std::chrono::seconds espera_para_renovar(std::uint16_t segundos);
std::chrono::seconds espera_tras_negado(std::uint32_t segundos);

class TopePorIp {
 public:
  TopePorIp(double rafaga_por_ip, double por_segundo_por_ip, double rafaga_total, double por_segundo_total,
            std::size_t maximo_ips, std::uint16_t puerto_minimo);
  bool tomar(const red::Direccion& origen, Instante ahora);
  std::size_t ips() const { return por_ip_.size(); }

 private:
  double rafaga_por_ip_ = 0;
  double por_segundo_por_ip_ = 0;
  Cubeta total_;
  std::size_t maximo_ips_ = 0;
  std::uint16_t puerto_minimo_ = 0;
  std::map<IpDeTope, Cubeta> por_ip_;
  std::optional<Instante> ultima_limpieza_;
};

TopePorIp tope_de_ping_publico();
TopePorIp tope_de_comprobaciones();

using Firmar = std::function<std::optional<std::vector<std::uint8_t>>(gsl::span<const std::uint8_t>)>;

class RespuestaAlDirectorio {
 public:
  std::optional<std::vector<std::uint8_t>> atender(gsl::span<const std::uint8_t> pedido, const red::Direccion& origen,
                                                   Instante ahora, const std::vector<DirectorioActivo>& activos,
                                                   const Firmar& firmar);

 private:
  TopePorIp tope_ = tope_de_comprobaciones();
  TopePorIp reservado_ = tope_de_comprobaciones();
};
}
