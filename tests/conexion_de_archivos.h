#pragma once

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <windows.h>

#include "cliente_de_prueba.h"
#include "common/cifrado/tls.h"
#include "common/protocol/marcos.h"
#include "common/protocol/transferencias.h"
#include "server/archivos.h"
#include <doctest/doctest.h>

namespace prueba {

inline std::wstring carpeta_temporal_nueva() {
  wchar_t base[MAX_PATH] = {};
  REQUIRE(GetTempPathW(MAX_PATH, base) > 0);
  std::array<std::uint8_t, 8> azar{};
  REQUIRE(ventrik::cifrado::aleatorio(nullptr, azar.data(), azar.size()) == 0);
  std::wstring carpeta = std::wstring(base) + L"ventrik_archivos_";
  for (const std::uint8_t byte : azar) {
    carpeta += L"0123456789abcdef"[byte >> 4];
    carpeta += L"0123456789abcdef"[byte & 0x0F];
  }
  return carpeta;
}

inline void borrar_carpeta(const std::wstring& carpeta) {
  for (const std::wstring& sub : {carpeta + ventrik::servidor::kSubcarpetaArchivos + ventrik::servidor::kSubcarpetaAnalisis,
                                  carpeta + ventrik::servidor::kSubcarpetaArchivos, carpeta}) {
    for (const std::wstring& nombre : ventrik::servidor::disco::nombres_en(sub)) {
      DeleteFileW((sub + L"\\" + nombre).c_str());
    }
    RemoveDirectoryW(sub.c_str());
  }
}

inline ventrik::protocolo::HuellaArchivo huella_de(const std::vector<std::uint8_t>& datos) {
  ventrik::servidor::Huella huella;
  huella.sumar(datos);
  return huella.terminar();
}

inline std::vector<std::uint8_t> contenido_de_prueba(std::size_t largo, std::uint8_t semilla) {
  std::vector<std::uint8_t> datos(largo);
  for (std::size_t i = 0; i < largo; ++i) {
    datos[i] = static_cast<std::uint8_t>((semilla + i * 7) % 251);
  }
  return datos;
}

class ConexionDeArchivosDePrueba {
 public:
  template <typename Servidor>
  ConexionDeArchivosDePrueba(const Servidor& servidor, const ventrik::protocolo::Pase32& pase,
                             const ventrik::red::Direccion* origen = nullptr)
      : config_(ventrik::cifrado::ConfigTls::para_programa()),
        canal_(ventrik::red::conectar(servidor.direccion(), std::chrono::milliseconds(2000), nullptr, origen)) {
    REQUIRE(config_);
    REQUIRE(canal_.valido());
    tls_ = std::make_unique<ventrik::cifrado::SesionTls>(*config_, canal_.get());
    tls_->exigir_huella(servidor.huella());
    const auto hasta = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    for (auto paso = tls_->apreton(); paso != ventrik::cifrado::Paso::listo; paso = tls_->apreton()) {
      REQUIRE((paso == ventrik::cifrado::Paso::esperar_lectura || paso == ventrik::cifrado::Paso::esperar_escritura));
      REQUIRE(std::chrono::steady_clock::now() < hasta);
      ventrik::red::esperar(canal_, paso == ventrik::cifrado::Paso::esperar_lectura,
                            paso == ventrik::cifrado::Paso::esperar_escritura, std::chrono::milliseconds(100));
    }
    ventrik::protocolo::Escritor hola;
    ventrik::protocolo::escribir(
        hola, ventrik::protocolo::Hola{ventrik::kProtocoloMinimo, ventrik::kProtocoloMaximo, ventrik::kVersionPrograma, 0});
    std::vector<std::uint8_t> marco;
    REQUIRE(ventrik::protocolo::armar_marco(static_cast<std::uint16_t>(ventrik::protocolo::TipoMensaje::hola),
                                            hola.datos(), marco));
    enviar(marco);
    const auto bienvenida = siguiente();
    REQUIRE(bienvenida);
    REQUIRE(bienvenida->tipo == static_cast<std::uint16_t>(ventrik::protocolo::TipoMensaje::bienvenida));
    const auto cadena = siguiente();
    REQUIRE(cadena);
    ventrik::protocolo::AbrirConPase abrir;
    abrir.pase = pase;
    mandar(abrir);
  }

  bool abierta() {
    const auto marco = siguiente();
    return marco && marco->tipo == static_cast<std::uint16_t>(ventrik::protocolo::TipoMensaje::conexion_de_archivos);
  }

  template <typename Mensaje>
  void mandar(const Mensaje& mensaje) {
    std::vector<std::uint8_t> marco;
    REQUIRE(ventrik::protocolo::armar_mensaje(mensaje, marco));
    enviar(marco);
  }

  template <typename Mensaje>
  std::optional<Mensaje> esperar(std::chrono::milliseconds limite = std::chrono::seconds(5)) {
    const auto marco = siguiente(limite);
    if (!marco || marco->tipo != static_cast<std::uint16_t>(Mensaje::kTipo)) {
      ultimo_tipo_ = marco ? marco->tipo : 0;
      return std::nullopt;
    }
    return ventrik::protocolo::leer_mensaje<Mensaje>(marco->cuerpo);
  }

  std::optional<ventrik::protocolo::Marco> siguiente(std::chrono::milliseconds limite = std::chrono::seconds(5)) {
    const auto hasta = std::chrono::steady_clock::now() + limite;
    while (std::chrono::steady_clock::now() < hasta) {
      gsl::span<const std::uint8_t> pendientes(guardado_);
      if (auto marco = ensamblador_.siguiente(pendientes)) {
        guardado_.erase(guardado_.begin(), guardado_.end() - static_cast<std::ptrdiff_t>(pendientes.size()));
        return marco;
      }
      guardado_.clear();
      std::array<std::uint8_t, 16384> recibido{};
      std::size_t leidos = 0;
      const auto paso = tls_->leer(recibido, leidos);
      if (paso == ventrik::cifrado::Paso::listo) {
        guardado_.insert(guardado_.end(), recibido.begin(), recibido.begin() + static_cast<std::ptrdiff_t>(leidos));
        continue;
      }
      if (paso == ventrik::cifrado::Paso::cerrado || paso == ventrik::cifrado::Paso::error) {
        return std::nullopt;
      }
      ventrik::red::esperar(canal_, true, paso == ventrik::cifrado::Paso::esperar_escritura,
                            std::chrono::milliseconds(50));
    }
    return std::nullopt;
  }

  bool cerrada(std::chrono::milliseconds limite = std::chrono::seconds(5)) {
    const auto hasta = std::chrono::steady_clock::now() + limite;
    while (std::chrono::steady_clock::now() < hasta) {
      std::array<std::uint8_t, 16384> recibido{};
      std::size_t leidos = 0;
      const auto paso = tls_->leer(recibido, leidos);
      if (paso == ventrik::cifrado::Paso::cerrado || paso == ventrik::cifrado::Paso::error) {
        return true;
      }
      if (paso != ventrik::cifrado::Paso::listo) {
        ventrik::red::esperar(canal_, true, false, std::chrono::milliseconds(50));
      }
    }
    return false;
  }

  std::uint16_t ultimo_tipo() const { return ultimo_tipo_; }

 private:
  void enviar(gsl::span<const std::uint8_t> datos) {
    const auto hasta = std::chrono::steady_clock::now() + std::chrono::seconds(10);
    while (!datos.empty()) {
      std::size_t escritos = 0;
      const auto paso = tls_->escribir(datos, escritos);
      if (paso == ventrik::cifrado::Paso::cerrado || paso == ventrik::cifrado::Paso::error ||
          std::chrono::steady_clock::now() >= hasta) {
        return;
      }
      datos = datos.subspan(escritos);
      if (!datos.empty()) {
        ventrik::red::esperar(canal_, paso == ventrik::cifrado::Paso::esperar_lectura,
                              paso != ventrik::cifrado::Paso::esperar_lectura, std::chrono::milliseconds(50));
      }
    }
  }

  std::unique_ptr<ventrik::cifrado::ConfigTls> config_;
  ventrik::red::Socket canal_;
  std::unique_ptr<ventrik::cifrado::SesionTls> tls_;
  ventrik::protocolo::Ensamblador ensamblador_{ventrik::protocolo::kMaximoCuerpo};
  std::vector<std::uint8_t> guardado_;
  std::uint16_t ultimo_tipo_ = 0;
};

inline ventrik::protocolo::Pase32 pedir_pase(Cliente& cliente) {
  cliente.ordenar(ventrik::protocolo::PedirPase{});
  const auto pase = cliente.esperar<ventrik::protocolo::Pase>();
  REQUIRE(pase);
  return pase->pase;
}

struct Subida {
  std::optional<ventrik::protocolo::SubidaAceptada> aceptada;
  std::optional<ventrik::protocolo::Terminada> terminada;
  std::optional<ventrik::protocolo::Rechazada> rechazada;
};

inline Subida subir(ConexionDeArchivosDePrueba& conexion, std::uint32_t numero, std::uint32_t canal,
                    const std::string& nombre, const std::vector<std::uint8_t>& datos,
                    std::optional<ventrik::protocolo::HuellaArchivo> huella = {},
                    std::optional<ventrik::protocolo::NumeroDeSubida> retomar = {}, std::uint64_t parar_en = ~0ull) {
  using namespace ventrik::protocolo;
  Subir pedido;
  pedido.transferencia = numero;
  pedido.canal = canal;
  pedido.nombre = nombre;
  pedido.tamano = datos.size();
  pedido.huella = huella ? *huella : huella_de(datos);
  pedido.retomar = retomar;
  conexion.mandar(pedido);
  Subida resultado;
  const auto respuesta = conexion.siguiente();
  REQUIRE(respuesta);
  if (respuesta->tipo == static_cast<std::uint16_t>(TipoMensaje::rechazada)) {
    resultado.rechazada = leer_mensaje<Rechazada>(respuesta->cuerpo);
    return resultado;
  }
  REQUIRE(respuesta->tipo == static_cast<std::uint16_t>(TipoMensaje::subida_aceptada));
  resultado.aceptada = leer_mensaje<SubidaAceptada>(respuesta->cuerpo);
  REQUIRE(resultado.aceptada);
  for (std::uint64_t desde = resultado.aceptada->desde; desde < datos.size() && desde < parar_en; desde += kBytesPedazo) {
    Pedazo pedazo;
    pedazo.transferencia = numero;
    pedazo.desde = desde;
    const std::size_t largo = static_cast<std::size_t>(std::min<std::uint64_t>(kBytesPedazo, datos.size() - desde));
    pedazo.datos.assign(datos.begin() + static_cast<std::ptrdiff_t>(desde),
                        datos.begin() + static_cast<std::ptrdiff_t>(desde + largo));
    conexion.mandar(pedazo);
    const auto confirmado = conexion.esperar<RecibidoHasta>();
    REQUIRE(confirmado);
    CHECK(confirmado->hasta == desde + largo);
  }
  if (parar_en < datos.size()) {
    return resultado;
  }
  const auto final = conexion.siguiente();
  REQUIRE(final);
  if (final->tipo == static_cast<std::uint16_t>(TipoMensaje::rechazada)) {
    resultado.rechazada = leer_mensaje<Rechazada>(final->cuerpo);
  } else {
    REQUIRE(final->tipo == static_cast<std::uint16_t>(TipoMensaje::terminada));
    resultado.terminada = leer_mensaje<Terminada>(final->cuerpo);
  }
  return resultado;
}

inline std::optional<std::vector<std::uint8_t>> bajar(ConexionDeArchivosDePrueba& conexion, std::uint32_t numero,
                                                       const ventrik::protocolo::IdArchivo& id,
                                                       std::optional<ventrik::protocolo::Rechazada>* rechazo = nullptr) {
  using namespace ventrik::protocolo;
  conexion.mandar(Bajar{numero, id, 0});
  const auto respuesta = conexion.siguiente();
  REQUIRE(respuesta);
  if (respuesta->tipo == static_cast<std::uint16_t>(TipoMensaje::rechazada)) {
    if (rechazo != nullptr) {
      *rechazo = leer_mensaje<Rechazada>(respuesta->cuerpo);
    }
    return std::nullopt;
  }
  REQUIRE(respuesta->tipo == static_cast<std::uint16_t>(TipoMensaje::bajada_aceptada));
  const auto aceptada = leer_mensaje<BajadaAceptada>(respuesta->cuerpo);
  REQUIRE(aceptada);
  std::vector<std::uint8_t> datos;
  while (datos.size() < aceptada->tamano) {
    const auto marco = conexion.siguiente();
    REQUIRE(marco);
    if (marco->tipo == static_cast<std::uint16_t>(TipoMensaje::rechazada)) {
      if (rechazo != nullptr) {
        *rechazo = leer_mensaje<Rechazada>(marco->cuerpo);
      }
      return std::nullopt;
    }
    REQUIRE(marco->tipo == static_cast<std::uint16_t>(TipoMensaje::pedazo));
    const auto pedazo = leer_mensaje<Pedazo>(marco->cuerpo);
    REQUIRE(pedazo);
    REQUIRE(pedazo->desde == datos.size());
    datos.insert(datos.end(), pedazo->datos.begin(), pedazo->datos.end());
    conexion.mandar(RecibidoHasta{numero, datos.size()});
  }
  CHECK(huella_de(datos) == aceptada->huella);
  return datos;
}

}
