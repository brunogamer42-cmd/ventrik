#pragma once

#include <windows.h>

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include "client/explorar_publicos.h"
#include "client/lista_guardada.h"
#include "directorio_fichas_de_prueba.h"

namespace explorar_de_prueba {

using ventrik::cliente::EstadoPublicos;
using ventrik::cliente::ExplorarPublicos;
using ventrik::cliente::ListaBajada;
using ventrik::cliente::Medidores;
using ventrik::cliente::ResultadoDeLista;

inline bool esperar(const std::function<bool()>& condicion, std::chrono::milliseconds limite = std::chrono::seconds(10)) {
  const auto hasta = std::chrono::steady_clock::now() + limite;
  while (!condicion()) {
    if (std::chrono::steady_clock::now() >= hasta) {
      return false;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  }
  return true;
}

inline void quieto(std::chrono::milliseconds cuanto = std::chrono::milliseconds(400)) { std::this_thread::sleep_for(cuanto); }

inline std::vector<ventrik::protocolo::FichaPublica> fichas_directas(std::size_t cuantas) {
  std::vector<ventrik::protocolo::FichaPublica> fichas;
  for (std::size_t i = 0; i < cuantas; ++i) {
    auto ficha = directorio_de_prueba::publica_directa();
    ficha.huella.fill(0);
    ficha.huella[0] = static_cast<std::uint8_t>(i & 0xFF);
    ficha.huella[1] = static_cast<std::uint8_t>((i >> 8) & 0xFF);
    ficha.huella[2] = 1;
    ficha.ficha.nombre = "Servidor " + std::to_string(i);
    ficha.directo = ventrik::red::Direccion{0x08080000u + static_cast<std::uint32_t>(i), 7700};
    fichas.push_back(std::move(ficha));
  }
  return fichas;
}

inline ventrik::protocolo::FichaPublica ficha_por_relay_ip(std::uint8_t semilla = 77) {
  auto ficha = directorio_de_prueba::publica_directa();
  ficha.directo.reset();
  ficha.huella = directorio_de_prueba::huella_de(semilla);
  ficha.ficha.nombre = "Por relay " + std::to_string(semilla);
  ventrik::protocolo::RelayDeFicha relay;
  relay.camino = directorio_de_prueba::camino_ip("198.51.100.20:7703");
  relay.huella = directorio_de_prueba::huella_de(100);
  ficha.relay = relay;
  ficha.ms_al_relay = 30;
  return ficha;
}

inline ListaBajada lista_nueva(std::uint64_t version, std::vector<ventrik::protocolo::FichaPublica> fichas) {
  ListaBajada bajada;
  bajada.resultado = ResultadoDeLista::nueva;
  bajada.version = version;
  bajada.fichas = std::move(fichas);
  return bajada;
}

inline ListaBajada lista_con(ResultadoDeLista resultado, std::uint32_t segundos = 0) {
  ListaBajada bajada;
  bajada.resultado = resultado;
  bajada.segundos_de_espera = segundos;
  return bajada;
}

inline ventrik::protocolo::RelayConocido directorio_numero(std::uint8_t n) {
  ventrik::protocolo::RelayConocido directorio;
  directorio.nombre = "Directorio " + std::to_string(n);
  directorio.camino = directorio_de_prueba::camino_ip("198.51.100.30:7702");
  directorio.huella = directorio_de_prueba::huella_de(static_cast<std::uint8_t>(200 + n));
  return directorio;
}

class CarpetaDeLista {
 public:
  CarpetaDeLista() {
    wchar_t base[MAX_PATH] = {};
    GetTempPathW(MAX_PATH, base);
    static LONG contador = 0;
    ruta = std::wstring(base) + L"ventrik_explorar_" + std::to_wstring(GetCurrentProcessId()) + L"_" +
           std::to_wstring(InterlockedIncrement(&contador));
    CreateDirectoryW(ruta.c_str(), nullptr);
  }
  ~CarpetaDeLista() {
    WIN32_FIND_DATAW dato{};
    const HANDLE busqueda = FindFirstFileW((ruta + L"\\*").c_str(), &dato);
    if (busqueda != INVALID_HANDLE_VALUE) {
      do {
        if (!(dato.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
          DeleteFileW((ruta + L"\\" + dato.cFileName).c_str());
        }
      } while (FindNextFileW(busqueda, &dato));
      FindClose(busqueda);
    }
    RemoveDirectoryW(ruta.c_str());
  }
  CarpetaDeLista(const CarpetaDeLista&) = delete;
  CarpetaDeLista& operator=(const CarpetaDeLista&) = delete;

  std::wstring ruta;
};

class MedidoresFalsos {
 public:
  std::atomic<int> listas{0};
  std::atomic<int> directos{0};
  std::atomic<int> relays{0};
  std::atomic<bool> retener_lista{false};
  std::atomic<bool> retener_directo{false};
  std::function<ListaBajada(std::uint64_t)> lista = [](std::uint64_t) { return lista_con(ResultadoDeLista::sin_directorio); };
  std::function<std::optional<std::uint16_t>(const ventrik::red::Direccion&)> directo =
      [](const ventrik::red::Direccion&) { return std::optional<std::uint16_t>(); };
  std::function<std::optional<std::uint16_t>(const ventrik::protocolo::RelayDeFicha&)> relay =
      [](const ventrik::protocolo::RelayDeFicha&) { return std::optional<std::uint16_t>(); };

  ~MedidoresFalsos() {
    retener_lista = false;
    retener_directo = false;
  }

  std::vector<std::uint64_t> versiones() const {
    std::lock_guard<std::mutex> guarda(candado_);
    return versiones_;
  }
  std::vector<ventrik::red::Direccion> destinos_directos() const {
    std::lock_guard<std::mutex> guarda(candado_);
    return destinos_;
  }

  Medidores medidores() {
    return Medidores{
        [this](const ventrik::protocolo::RelayConocido&, std::uint64_t version, const ventrik::red::Socket*,
               const std::atomic<bool>& cortar) {
          {
            std::lock_guard<std::mutex> guarda(candado_);
            versiones_.push_back(version);
          }
          ++listas;
          while (retener_lista && !cortar) {
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
          }
          return lista(version);
        },
        [this](const ventrik::red::Direccion& destino, const ventrik::red::Socket*) {
          {
            std::lock_guard<std::mutex> guarda(candado_);
            destinos_.push_back(destino);
          }
          ++directos;
          while (retener_directo) {
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
          }
          return directo(destino);
        },
        [this](const ventrik::protocolo::RelayDeFicha& relay_pedido, const ventrik::red::Socket*) {
          ++relays;
          return relay(relay_pedido);
        }};
  }

 private:
  mutable std::mutex candado_;
  std::vector<std::uint64_t> versiones_;
  std::vector<ventrik::red::Direccion> destinos_;
};

struct SoltarAlSalir {
  explicit SoltarAlSalir(MedidoresFalsos& falsos) : falsos_(falsos) {}
  ~SoltarAlSalir() {
    falsos_.retener_lista = false;
    falsos_.retener_directo = false;
  }
  SoltarAlSalir(const SoltarAlSalir&) = delete;
  SoltarAlSalir& operator=(const SoltarAlSalir&) = delete;

 private:
  MedidoresFalsos& falsos_;
};

class Observador {
 public:
  explicit Observador(ExplorarPublicos& explorar) : explorar_(explorar) {}

  void tomar() {
    auto novedad = explorar_.novedades();
    if (!novedad) {
      return;
    }
    ++novedades;
    if (novedad->lista_nueva) {
      ++listas_recibidas;
      fichas_de_la_ultima = novedad->fichas.size();
      fichas = novedad->fichas;
    } else {
      sin_fichas_en_novedad = sin_fichas_en_novedad && novedad->fichas.empty();
    }
    if (novedad->respondio) {
      respondio = novedad->respondio;
    }
    ultimo = std::move(*novedad);
    ultimo.fichas.clear();
  }

  bool hasta(const std::function<bool(const Observador&)>& condicion,
             std::chrono::milliseconds limite = std::chrono::seconds(10)) {
    return esperar(
        [&] {
          tomar();
          return condicion(*this);
        },
        limite);
  }

  EstadoPublicos ultimo;
  std::optional<ventrik::cifrado::Huella::Bytes> respondio;
  std::vector<ventrik::protocolo::FichaPublica> fichas;
  std::size_t fichas_de_la_ultima = 0;
  std::size_t listas_recibidas = 0;
  std::size_t novedades = 0;
  bool sin_fichas_en_novedad = true;

 private:
  ExplorarPublicos& explorar_;
};

}
