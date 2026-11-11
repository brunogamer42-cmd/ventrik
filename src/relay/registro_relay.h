#pragma once

#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <map>
#include <mutex>
#include <string>
#include <string_view>
#include <utility>

#include "common/red/red.h"
#include "common/textos.h"
#include "relay/opciones.h"
#include "server/registro.h"

namespace ventrik::relay {

enum class EventoRelay {
  arranco,
  anotado,
  se_fue,
  cedido,
  lleno,
  firma_invalida,
  prueba_de_trabajo_mala,
  demasiado_rapido,
  bloqueada,
  puente_sin_servidor,
  puente_vencido,
  pase_invalido,
  sobre_el_tope,
  cortada_por_el_servidor,
  cuota_agotada,
  no_es_tls,
  prueba_de_puerto,
  voz_confirmada,
  cerrando,
  cantidad
};

constexpr std::chrono::seconds kSilencioPorIp{30};
constexpr std::size_t kMaximoSilencios = 4096;

Clave clave_de(EventoRelay evento);

class ArchivoDeRegistro {
 public:
  explicit ArchivoDeRegistro(std::wstring ruta, std::uint64_t maximo = std::uint64_t{1} << 20,
                             std::chrono::milliseconds edad = std::chrono::hours{24 * 7});
  ~ArchivoDeRegistro();
  ArchivoDeRegistro(const ArchivoDeRegistro&) = delete;
  ArchivoDeRegistro& operator=(const ArchivoDeRegistro&) = delete;

  bool abierto() const;
  void escribir(std::string_view linea);

 private:
  void abrir(bool rotar);

  std::wstring ruta_;
  std::uint64_t maximo_;
  std::chrono::milliseconds edad_;
  void* archivo_ = nullptr;
  std::uint64_t tamano_ = 0;
  std::uint64_t abierto_ms_ = 0;
  std::mutex candado_;
};

class RegistroDelRelay {
 public:
  RegistroDelRelay(Idioma idioma, servidor::Registro::Escribir escribir);
  RegistroDelRelay(const RegistroDelRelay&) = delete;
  RegistroDelRelay& operator=(const RegistroDelRelay&) = delete;

  void avisar(EventoRelay evento, const red::Direccion& ip, Instante ahora);
  void avisar(EventoRelay evento, std::string_view detalle = {});
  std::size_t veces(EventoRelay evento) const;

 private:
  Idioma idioma_;
  std::mutex candado_;
  std::map<std::pair<int, red::ClaveDeIp>, Instante> silencio_;
  std::array<std::atomic<std::size_t>, static_cast<std::size_t>(EventoRelay::cantidad)> veces_{};
  servidor::Registro registro_;
};

}
