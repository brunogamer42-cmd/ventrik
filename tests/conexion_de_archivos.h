#pragma once

#include <array>
#include <chrono>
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
  ConexionDeArchivosDePrueba(const ServidorDePrueba& servidor, const ventrik::protocolo::Pase32& pase,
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

}
