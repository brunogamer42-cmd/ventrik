#pragma once

#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include <gsl/gsl>
#include <sqlite3.h>

#include "common/protocol/directorio_lista.h"
#include "common/protocol/directorio_reportes.h"
#include "common/protocol/pedidos.h"
#include "common/utf.h"
#include "directorio_vuelta_de_prueba.h"
#include "directory/base_directorio.h"
#include "proceso_de_prueba.h"
#include "server/consulta.h"
#include <doctest/doctest.h>

namespace estres_directorio {

namespace dir = ventrik::directorio;
namespace protocolo = ventrik::protocolo;
namespace red = ventrik::red;
namespace cifrado = ventrik::cifrado;
using cifrado::Huella;
using Reloj = std::chrono::steady_clock;
using vuelta_de_prueba::Servidor;

inline bool largo() { return !prueba::variable(L"VENTRIK_ESTRES_DIRECTORIO_LARGO").empty(); }

inline red::Direccion ip_de(unsigned b, unsigned c, unsigned d = 1) {
  return red::Direccion{0x7F000000u | (b << 16) | (c << 8) | d, 0};
}

inline dir::OpcionesDirectorio opciones_de_estres() {
  dir::OpcionesDirectorio opciones;
  opciones.escuchar = red::Direccion{prueba::kLocal, 0};
  opciones.sin_lista_al_arrancar = std::chrono::seconds(0);
  return opciones;
}

inline dir::OpcionesDirectorio con_relays(dir::OpcionesDirectorio opciones,
                                          const std::vector<const relay_falso::RelayFalsoDeComprobacion*>& relays) {
  for (const auto* relay : relays) {
    protocolo::EnlaceDeRelay enlace;
    const std::string texto = "203.0.113.7:" + std::to_string(relay->puerto());
    enlace.camino = caminos_de_prueba::camino_ip(texto.c_str());
    enlace.huella = relay->huella();
    opciones.relays_propios.push_back(enlace);
  }
  return opciones;
}

struct MontajeDeEstres {
  explicit MontajeDeEstres(dir::OpcionesDirectorio opciones, dir::BaseDirectorio* base = nullptr)
      : identidad(prueba::identidad_nueva()),
        directorio(identidad, std::move(opciones), base, registro, vuelta_de_prueba::sin_nombres,
                   vuelta_de_prueba::sin_redes) {
    REQUIRE(directorio.escuchar());
  }
  MontajeDeEstres(const MontajeDeEstres&) = delete;
  MontajeDeEstres& operator=(const MontajeDeEstres&) = delete;
  std::uint16_t puerto() const { return directorio.puerto(); }
  const Huella& huella() const { return directorio.huella(); }
  cifrado::IdentidadServidor identidad;
  std::atomic<std::size_t> lineas{0};
  dir::RegistroDelDirectorio registro{ventrik::elegir_idioma("es"), [this](const std::string&) { ++lineas; }};
  dir::Directorio directorio;
};

class Vueltas {
 public:
  explicit Vueltas(dir::Directorio& directorio) : directorio_(directorio) {}
  ~Vueltas() {
    seguir_ = false;
    directorio_.despertador().despertar();
    hilo_.join();
  }
  Vueltas(const Vueltas&) = delete;
  Vueltas& operator=(const Vueltas&) = delete;

 private:
  dir::Directorio& directorio_;
  std::atomic<bool> seguir_{true};
  std::thread hilo_{[this] {
    while (seguir_) {
      directorio_.una_vuelta(std::chrono::milliseconds(50));
    }
  }};
};

class ConsultaDesde {
 public:
  ConsultaDesde(const red::Direccion& origen, std::uint16_t puerto, const Huella& huella,
                std::chrono::milliseconds plazo = std::chrono::seconds(5))
      : config_(cifrado::ConfigTls::para_programa()),
        canal_(red::conectar({prueba::kLocal, puerto}, std::chrono::milliseconds(2000), nullptr, &origen)) {
    if (!config_ || !canal_.valido()) {
      return;
    }
    tls_ = std::make_unique<cifrado::SesionTls>(*config_, canal_.get());
    tls_->exigir_huella(huella);
    const auto hasta = Reloj::now() + plazo;
    for (auto paso = tls_->apreton(); paso != cifrado::Paso::listo; paso = tls_->apreton()) {
      if ((paso != cifrado::Paso::esperar_lectura && paso != cifrado::Paso::esperar_escritura) || Reloj::now() >= hasta) {
        return;
      }
      red::esperar(canal_, paso == cifrado::Paso::esperar_lectura, paso == cifrado::Paso::esperar_escritura,
                   std::chrono::milliseconds(50));
    }
    lista_ = true;
  }

  bool lista() const { return lista_; }

  template <typename Mensaje>
  bool mandar(const Mensaje& mensaje) {
    std::vector<std::uint8_t> marco;
    if (!lista_ || !protocolo::armar_mensaje(mensaje, marco)) {
      return false;
    }
    gsl::span<const std::uint8_t> datos(marco);
    const auto hasta = Reloj::now() + std::chrono::seconds(5);
    while (!datos.empty()) {
      std::size_t escritos = 0;
      const auto paso = tls_->escribir(datos, escritos);
      if (paso == cifrado::Paso::cerrado || paso == cifrado::Paso::error || Reloj::now() >= hasta) {
        return false;
      }
      datos = datos.subspan(escritos);
      if (!datos.empty()) {
        red::esperar(canal_, paso == cifrado::Paso::esperar_lectura, paso != cifrado::Paso::esperar_lectura,
                     std::chrono::milliseconds(50));
      }
    }
    return true;
  }

  std::optional<std::size_t> leer_algo() {
    if (!lista_) {
      return std::nullopt;
    }
    std::array<std::uint8_t, 16384> recibido{};
    std::size_t leidos = 0;
    const auto paso = tls_->leer(recibido, leidos);
    if (paso == cifrado::Paso::listo) {
      guardado_.insert(guardado_.end(), recibido.begin(), recibido.begin() + static_cast<std::ptrdiff_t>(leidos));
      return leidos;
    }
    if (paso == cifrado::Paso::cerrado || paso == cifrado::Paso::error) {
      lista_ = false;
      return std::nullopt;
    }
    return std::size_t{0};
  }

  std::optional<protocolo::Marco> marco(std::chrono::milliseconds plazo = std::chrono::seconds(5)) {
    const auto hasta = Reloj::now() + plazo;
    while (true) {
      gsl::span<const std::uint8_t> pendientes(guardado_);
      if (const auto listo = ensamblador_.siguiente(pendientes)) {
        guardado_.erase(guardado_.begin(), guardado_.end() - static_cast<std::ptrdiff_t>(pendientes.size()));
        return listo;
      }
      guardado_.clear();
      if (Reloj::now() >= hasta) {
        return std::nullopt;
      }
      const auto leido = leer_algo();
      if (!leido) {
        return std::nullopt;
      }
      if (*leido == 0) {
        red::esperar(canal_, true, false, std::chrono::milliseconds(20));
      }
    }
  }

  template <typename Mensaje>
  std::optional<Mensaje> esperar(std::chrono::milliseconds plazo = std::chrono::seconds(5)) {
    const auto hasta = Reloj::now() + plazo;
    while (Reloj::now() < hasta) {
      const auto llegado = marco(std::chrono::duration_cast<std::chrono::milliseconds>(hasta - Reloj::now()));
      if (!llegado) {
        return std::nullopt;
      }
      if (llegado->tipo == static_cast<std::uint16_t>(Mensaje::kTipo)) {
        return protocolo::leer_mensaje<Mensaje>(llegado->cuerpo);
      }
    }
    return std::nullopt;
  }

 private:
  std::unique_ptr<cifrado::ConfigTls> config_;
  red::Socket canal_;
  std::unique_ptr<cifrado::SesionTls> tls_;
  bool lista_ = false;
  protocolo::Ensamblador ensamblador_{protocolo::kMaximoCuerpo};
  std::vector<std::uint8_t> guardado_;
};

inline std::uint64_t trabajo(const std::array<std::uint8_t, 32>& desafio, const Huella& huella_del_directorio,
                             std::uint8_t dificultad) {
  std::uint64_t prueba = 0;
  while (dificultad > 0 && !protocolo::prueba_de_trabajo_valida(desafio, huella_del_directorio.bytes(), prueba, dificultad)) {
    ++prueba;
  }
  return prueba;
}

inline std::uint64_t trabajo_malo(const std::array<std::uint8_t, 32>& desafio, const Huella& huella_del_directorio,
                                  std::uint8_t dificultad) {
  std::uint64_t prueba = 0;
  while (protocolo::prueba_de_trabajo_valida(desafio, huella_del_directorio.bytes(), prueba, dificultad)) {
    ++prueba;
  }
  return prueba;
}

enum class Como { cortada, anotado, negado, otro };

struct Respuesta {
  Como como = Como::cortada;
  protocolo::Marco marco;
  protocolo::DirectorioNegado negado;
};

inline Respuesta responder(ConsultaDesde& consulta, protocolo::TipoMensaje esperado) {
  Respuesta respuesta;
  const auto llegado = consulta.marco();
  if (!llegado) {
    return respuesta;
  }
  respuesta.marco = *llegado;
  if (llegado->tipo == static_cast<std::uint16_t>(protocolo::TipoMensaje::directorio_negado)) {
    const auto negado = protocolo::leer_mensaje<protocolo::DirectorioNegado>(llegado->cuerpo);
    respuesta.como = negado ? Como::negado : Como::otro;
    if (negado) {
      respuesta.negado = *negado;
    }
    return respuesta;
  }
  respuesta.como = llegado->tipo == static_cast<std::uint16_t>(esperado) ? Como::anotado : Como::otro;
  return respuesta;
}

inline std::optional<protocolo::RelayDesafio> saludar_desde(ConsultaDesde& consulta) {
  if (!consulta.lista() || !consulta.mandar(vuelta_de_prueba::hola_del_programa())) {
    return std::nullopt;
  }
  return consulta.esperar<protocolo::RelayDesafio>();
}

inline Respuesta anotar_desde(const red::Direccion& origen, std::uint16_t puerto, const Huella& huella_del_directorio,
                              const Servidor& servidor, const protocolo::FichaAnotada& ficha) {
  ConsultaDesde consulta(origen, puerto, huella_del_directorio);
  const auto desafio = saludar_desde(consulta);
  if (!desafio) {
    return {};
  }
  auto pedido = vuelta_de_prueba::anotacion(servidor, huella_del_directorio, desafio->desafio, ficha);
  pedido.prueba_de_trabajo = trabajo(desafio->desafio, huella_del_directorio, desafio->dificultad);
  if (!consulta.mandar(pedido)) {
    return {};
  }
  return responder(consulta, protocolo::TipoMensaje::directorio_anotado);
}

inline std::optional<protocolo::EstadoDeAnotacion> estado_de(const Respuesta& respuesta) {
  if (respuesta.como != Como::anotado) {
    return std::nullopt;
  }
  const auto anotado = protocolo::leer_mensaje<protocolo::DirectorioAnotado>(respuesta.marco.cuerpo);
  if (!anotado) {
    return std::nullopt;
  }
  return anotado->estado;
}

inline bool negado_por(const Respuesta& respuesta, protocolo::MotivoDirectorio motivo) {
  return respuesta.como == Como::negado && respuesta.negado.motivo == motivo;
}

struct Cuenta {
  std::size_t cortadas = 0;
  std::size_t anotadas = 0;
  std::size_t otras = 0;
  std::array<std::size_t, 16> negadas{};
  std::uint32_t sin_espera = 0;
  void sumar(const Respuesta& respuesta) {
    if (respuesta.como == Como::cortada) {
      ++cortadas;
    } else if (respuesta.como == Como::anotado) {
      ++anotadas;
    } else if (respuesta.como == Como::negado) {
      ++negadas[static_cast<std::size_t>(respuesta.negado.motivo) % negadas.size()];
      if (respuesta.negado.segundos_de_espera == 0 &&
          (respuesta.negado.motivo == protocolo::MotivoDirectorio::demasiado_rapido ||
           respuesta.negado.motivo == protocolo::MotivoDirectorio::demasiados_desde_tu_red)) {
        ++sin_espera;
      }
    } else {
      ++otras;
    }
  }
  std::size_t por(protocolo::MotivoDirectorio motivo) const {
    return negadas[static_cast<std::size_t>(motivo) % negadas.size()];
  }
};

inline std::optional<std::chrono::milliseconds> lista_en(std::uint16_t puerto, const Huella& huella,
                                                         const red::Direccion& origen,
                                                         std::chrono::milliseconds plazo = std::chrono::seconds(5)) {
  const auto inicio = Reloj::now();
  ConsultaDesde consulta(origen, puerto, huella, plazo);
  const auto desafio = saludar_desde(consulta);
  protocolo::DirectorioPedirLista pedido;
  if (desafio) {
    pedido.prueba_de_trabajo = trabajo(desafio->desafio, huella, desafio->dificultad);
  }
  if (!desafio || !consulta.mandar(pedido)) {
    return std::nullopt;
  }
  std::size_t partes = 0;
  std::size_t total = 1;
  while (partes < total && Reloj::now() - inicio < plazo) {
    const auto llegado = consulta.marco(std::chrono::duration_cast<std::chrono::milliseconds>(plazo));
    if (!llegado) {
      return std::nullopt;
    }
    if (llegado->tipo == static_cast<std::uint16_t>(protocolo::TipoMensaje::directorio_sin_cambios)) {
      break;
    }
    if (llegado->tipo != static_cast<std::uint16_t>(protocolo::TipoMensaje::directorio_parte_de_lista)) {
      return std::nullopt;
    }
    const auto parte = protocolo::leer_mensaje<protocolo::DirectorioParteDeLista>(llegado->cuerpo);
    if (!parte) {
      return std::nullopt;
    }
    total = parte->total;
    ++partes;
  }
  const auto tardo = std::chrono::duration_cast<std::chrono::milliseconds>(Reloj::now() - inicio);
  if (tardo > plazo) {
    return std::nullopt;
  }
  return tardo;
}

inline bool listado(const dir::RegistroDelDirectorio& registro, std::size_t cuantos, std::chrono::milliseconds plazo) {
  return prueba::esperar_que([&] { return registro.veces(dir::EventoDirectorio::listado) >= cuantos; }, plazo);
}

inline std::wstring base_temporal(const wchar_t* nombre) {
  std::array<wchar_t, MAX_PATH> carpeta{};
  REQUIRE(GetTempPathW(static_cast<DWORD>(carpeta.size()), carpeta.data()) > 0);
  return std::wstring(carpeta.data()) + L"ventrik_estres_directorio_" + std::to_wstring(GetCurrentProcessId()) + L"_" +
         nombre + L".db";
}

inline void borrar_base(const std::wstring& archivo) {
  for (const auto* final : {L"", L"-wal", L"-shm", L"-journal"}) {
    DeleteFileW((archivo + final).c_str());
  }
}

inline std::int64_t contar_filas(const std::wstring& archivo, const std::string& tabla) {
  sqlite3* base = nullptr;
  REQUIRE(sqlite3_open_v2(ventrik::a_utf8(archivo).c_str(), &base, SQLITE_OPEN_READONLY, nullptr) == SQLITE_OK);
  const auto cerrar = gsl::finally([base] { sqlite3_close(base); });
  ventrik::servidor::Consulta consulta(base, ("SELECT COUNT(*) FROM " + tabla).c_str());
  REQUIRE(consulta.paso() == SQLITE_ROW);
  return consulta.columna_entero(0);
}

inline std::uint64_t ms_de_pared() {
  return static_cast<std::uint64_t>(
      std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count());
}

}
