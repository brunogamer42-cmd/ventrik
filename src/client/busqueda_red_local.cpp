#include "client/busqueda_red_local.h"
#include <algorithm>
#include <array>
#include <system_error>
#include <utility>
#include "common/cifrado/inicio.h"
#include "common/protocol/relay.h"

namespace ventrik::cliente {
namespace {
using Reloj = std::chrono::steady_clock;
}

BusquedaRedLocal::BusquedaRedLocal(std::function<void()> al_terminar, std::chrono::milliseconds espera)
    : al_terminar_(std::move(al_terminar)), espera_(espera) {}

BusquedaRedLocal::~BusquedaRedLocal() {
  cortar_ = true;
  if (hilo_.joinable()) hilo_.join();
}

bool BusquedaRedLocal::buscar(Destinos destinos) { return empezar(std::move(destinos), false); }

bool BusquedaRedLocal::buscar_por_puerto(Destinos destinos) { return empezar(std::move(destinos), true); }

std::optional<std::vector<Encontrado>> BusquedaRedLocal::novedades() {
  std::lock_guard<std::mutex> cerrado(candado_);
  if (!hay_novedades_) return std::nullopt;
  hay_novedades_ = false;
  return encontrados_;
}

bool BusquedaRedLocal::empezar(Destinos destinos, bool por_puerto) {
  if (buscando_ && !cortar_) return false;
  if (hilo_.joinable()) hilo_.join();
  cortar_ = false;
  if (!por_puerto) {
    std::lock_guard<std::mutex> cerrado(candado_);
    encontrados_.clear();
  }
  buscando_ = true;
  try {
    hilo_ = std::thread([this, destinos = std::move(destinos), por_puerto]() mutable {
      trabajar(std::move(destinos), por_puerto);
    });
  } catch (const std::system_error&) {
    buscando_ = false;
    return false;
  }
  return true;
}

void BusquedaRedLocal::trabajar(Destinos destinos, bool por_puerto) {
  const std::vector<red::Direccion> lista = destinos ? destinos() : std::vector<red::Direccion>{};
  std::vector<Encontrado> nuevos = por_puerto ? probar_puertos(lista) : preguntar(lista);
  {
    std::lock_guard<std::mutex> cerrado(candado_);
    for (auto& uno : nuevos) sumar(encontrados_, std::move(uno));
    hay_novedades_ = true;
  }
  buscando_ = false;
  if (al_terminar_) al_terminar_();
}

std::vector<Encontrado> BusquedaRedLocal::preguntar(const std::vector<red::Direccion>& destinos) {
  std::vector<Encontrado> nuevos;
  const red::Socket socket = red::abrir_udp_compartido(red::Direccion{0, 0});
  if (!socket.valido()) return nuevos;
  protocolo::PreguntaRedLocal pregunta;
  if (cifrado::aleatorio(nullptr, pregunta.numero.data(), pregunta.numero.size()) != 0) return nuevos;
  const auto datos = protocolo::armar_pregunta(pregunta);
  const auto inicio = Reloj::now();
  for (const auto& destino : destinos) red::enviar_a(socket, destino, datos);
  std::array<std::uint8_t, protocolo::kBytesPreguntaRedLocal + 1> lectura{};
  while (!cortar_) {
    const auto pasado = Reloj::now() - inicio;
    if (pasado >= espera_) break;
    const auto falta = std::min<std::chrono::milliseconds>(
        std::chrono::duration_cast<std::chrono::milliseconds>(espera_ - pasado), std::chrono::milliseconds{100});
    const red::Espera listo = red::esperar(socket, true, false, falta);
    if (listo == red::Espera::error) break;
    if (listo == red::Espera::tiempo_vencido) continue;
    const auto recibido = red::recibir_de(socket, lectura);
    if (recibido) {
      const auto ping = static_cast<std::uint32_t>(
          std::chrono::duration_cast<std::chrono::milliseconds>(Reloj::now() - inicio).count());
      if (auto uno = interpretar(gsl::span<const std::uint8_t>(lectura.data(), recibido->largo), recibido->origen,
                                 pregunta.numero, ping)) {
        sumar(nuevos, std::move(*uno));
      }
    }
  }
  return nuevos;
}

std::vector<Encontrado> BusquedaRedLocal::probar_puertos(const std::vector<red::Direccion>& destinos) {
  std::vector<Encontrado> nuevos;
  std::size_t siguiente = 0;
  while (siguiente < destinos.size() && !cortar_) {
    std::vector<std::pair<red::Socket, red::Direccion>> abiertas;
    const std::size_t fin = std::min(destinos.size(), siguiente + kConexionesPorPuertoALaVez);
    for (; siguiente < fin; ++siguiente) {
      red::Socket nuevo = red::empezar_a_conectar(destinos[siguiente]);
      if (nuevo.valido()) abiertas.emplace_back(std::move(nuevo), destinos[siguiente]);
    }
    const auto inicio = Reloj::now();
    while (!abiertas.empty() && !cortar_ && Reloj::now() - inicio < kEsperaPorPuerto) {
      for (auto it = abiertas.begin(); it != abiertas.end();) {
        const red::Conectando estado = red::revisar_conexion(it->first);
        if (estado == red::Conectando::esperar) {
          ++it;
          continue;
        }
        if (estado == red::Conectando::listo) {
          Encontrado uno;
          uno.direccion = it->second;
          uno.ping_ms = static_cast<std::uint32_t>(
              std::chrono::duration_cast<std::chrono::milliseconds>(Reloj::now() - inicio).count());
          sumar(nuevos, std::move(uno));
        }
        it = abiertas.erase(it);
      }
      std::this_thread::sleep_for(std::chrono::milliseconds{10});
    }
  }
  return nuevos;
}

}
