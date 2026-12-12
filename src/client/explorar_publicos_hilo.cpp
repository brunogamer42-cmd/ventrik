#include "client/explorar_publicos.h"

#include "client/horas.h"
#include "client/lista_guardada.h"
#include "common/protocol/directorio_fichas.h"

#include <algorithm>
#include <map>
#include <thread>
#include <utility>

namespace ventrik::cliente {

void ExplorarPublicos::abrir(std::wstring carpeta, protocolo::RelayConocido directorio) {
  {
    std::lock_guard<std::mutex> guarda(candado_);
    pedido_ = Pedido{++apertura_, std::move(carpeta), std::move(directorio)};
    estado_ = {};
    estado_.bajando = true;
    hay_novedades_ = false;
    por_medir_.reset();
    visibles_.clear();
    bajar_ya_ = false;
    cortar_ = true;
  }
  if (!hilo_.joinable() && aviso_.ok() && corte_.ok()) {
    hilo_ = std::thread([this] { trabajar(); });
  }
  corte_.despertar();
  aviso_.despertar();
}

void ExplorarPublicos::trabajar() {
  TopeDeRelays tope;
  std::map<cifrado::Huella::Bytes, std::uint64_t> respuestas;
  std::optional<Pedido> actual;
  MarcaDeBajada marca;
  std::optional<protocolo::FichaPublica> pendiente;
  std::optional<InstanteDeExplorar> hora_del_pendiente;
  for (;;) {
    corte_.vaciar();
    aviso_.vaciar();
    std::optional<Pedido> pedido;
    std::optional<protocolo::FichaPublica> por_medir;
    std::vector<protocolo::RelayDeFicha> visibles;
    bool bajar_ya = false;
    {
      std::lock_guard<std::mutex> guarda(candado_);
      if (salir_) return;
      cortar_ = false;
      pedido = pedido_;
      por_medir = std::move(por_medir_);
      por_medir_.reset();
      visibles = visibles_;
      bajar_ya = bajar_ya_;
    }
    if (!pedido) {
      red::esperar(aviso_.socket(), true, false, kDormidoSinPantalla, &corte_.socket());
      continue;
    }
    const std::uint64_t apertura = pedido->apertura;
    const auto& directorio = pedido->directorio;
    if (!actual || actual->apertura != apertura) {
      auto cache = cargar_lista_guardada(pedido->carpeta, directorio.huella, protocolo::ReglasDeEnlace{});
      const std::uint64_t respuesta = respuestas[directorio.huella];
      pendiente.reset();
      hora_del_pendiente.reset();
      if (!publicar(apertura, [&](EstadoPublicos& e) {
            empezar_apertura(std::move(cache), respuesta, ahora_ms(), marca, e);
          })) {
        continue;
      }
      actual = pedido;
    }
    if (por_medir) {
      pendiente.reset();
      hora_del_pendiente.reset();
    } else if (pendiente && (!hora_del_pendiente || *hora_del_pendiente <= std::chrono::steady_clock::now())) {
      por_medir = std::move(pendiente);
      pendiente.reset();
      hora_del_pendiente.reset();
    }
    if (por_medir && por_medir->directo) {
      if (!publicar(apertura, [](EstadoPublicos& e) { e.midiendo = true; })) continue;
      const auto ms = medidores_.directo(*por_medir->directo, &corte_.socket());
      if (!publicar(apertura, [&](EstadoPublicos& e) { anotar_ping_directo(por_medir->huella, ms, e); })) continue;
    } else if (por_medir && por_medir->relay) {
      const auto relay = tope.siguiente({*por_medir->relay}, std::chrono::steady_clock::now());
      if (relay) {
        const auto ms = medidores_.relay(*relay, &corte_.socket());
        const auto clave = clave_de_relay(*relay);
        if (!publicar(apertura, [&](EstadoPublicos& e) { anotar_ping_relay(clave, ms, e); })) continue;
      } else {
        pendiente = std::move(por_medir);
        hora_del_pendiente = tope.proximo({*pendiente->relay}, std::chrono::steady_clock::now());
      }
    }
    const std::uint64_t ahora = ahora_ms();
    if ((bajar_ya && ahora >= marca.sin_pedir_hasta) || ahora >= marca.proxima_bajada) {
      if (!publicar(apertura, [](EstadoPublicos& e) { e.bajando = true; })) continue;
      {
        std::lock_guard<std::mutex> guarda(candado_);
        bajar_ya_ = false;
      }
      auto bajada = medidores_.lista(directorio, marca.version, &corte_.socket(), cortar_);
      if (cortar_) continue;
      const std::uint64_t llegada = ahora_ms();
      std::optional<ListaGuardada> copia;
      if (bajada.resultado == ResultadoDeLista::nueva) {
        copia = ListaGuardada{directorio.huella, bajada.version, llegada, bajada.fichas};
      }
      if (!publicar(apertura, [&](EstadoPublicos& e) { anotar_bajada(bajada, llegada, marca, e); })) continue;
      if (bajada.resultado == ResultadoDeLista::nueva || bajada.resultado == ResultadoDeLista::sin_cambios) {
        respuestas[directorio.huella] = marca.fecha_ms;
      }
      if (copia) guardar_lista_guardada(pedido->carpeta, *copia);
    }
    if (!visibles.empty()) {
      const auto relay = tope.siguiente(visibles, std::chrono::steady_clock::now());
      if (relay) {
        const auto ms = medidores_.relay(*relay, &corte_.socket());
        const auto clave = clave_de_relay(*relay);
        if (!publicar(apertura, [&](EstadoPublicos& e) { anotar_ping_relay(clave, ms, e); })) continue;
      }
    }
    auto falta = std::chrono::duration_cast<std::chrono::milliseconds>(kDormidoSinPantalla);
    const std::uint64_t reloj = ahora_ms();
    const std::uint64_t falta_lista = marca.proxima_bajada > reloj ? marca.proxima_bajada - reloj : 0;
    falta = std::min(falta, std::chrono::milliseconds(static_cast<std::int64_t>(falta_lista)));
    std::optional<InstanteDeExplorar> pronto;
    if (!visibles.empty()) pronto = tope.proximo(visibles, std::chrono::steady_clock::now());
    if (hora_del_pendiente && (!pronto || *hora_del_pendiente < *pronto)) pronto = hora_del_pendiente;
    if (pronto) {
      const auto punto = std::chrono::steady_clock::now();
      const auto faltan = *pronto > punto
                              ? std::chrono::duration_cast<std::chrono::milliseconds>(*pronto - punto)
                              : std::chrono::milliseconds(0);
      falta = std::min(falta, faltan);
    }
    red::esperar(aviso_.socket(), true, false, falta, &corte_.socket());
  }
}

}
