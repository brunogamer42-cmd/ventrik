#include "relay/relay.h"
#include "relay/filtros.h"
#include <algorithm>
#include <utility>
#include <vector>
namespace ventrik::relay {
namespace {
EventoRelay evento_de_veredicto(servidor::Decision decision) {
  switch (decision) {
    case servidor::Decision::bloqueada:
      return EventoRelay::bloqueada;
    case servidor::Decision::demasiado_rapido:
      return EventoRelay::demasiado_rapido;
    default:
      return EventoRelay::sobre_el_tope;
  }
}
}
void Relay::aceptar_nuevas(const red::Socket& escucha, Instante ahora) {
  if (ahora < aceptar_desde_) { return; }
  for (int vuelta = 0; vuelta < kAceptadasPorVuelta; ++vuelta) {
    bool fallo = false;
    auto aceptada = red::aceptar(escucha, fallo);
    if (!aceptada.has_value()) {
      if (fallo) { aceptar_desde_ = ahora + kPausaSiFallaAceptar; }
      return;
    }
    const red::Direccion origen = aceptada->second;
    const servidor::Veredicto veredicto = proteccion_.nueva_conexion(origen, ahora);
    if (veredicto.decision != servidor::Decision::aceptar) {
      if (veredicto.avisar) { registro_.avisar(evento_de_veredicto(veredicto.decision), origen, ahora); }
      continue;
    }
    std::vector<red::Direccion> usadas;
    usadas.reserve(entrantes_.size());
    for (const auto& otro : entrantes_) { usadas.push_back(otro->origen); }
    if (entrantes_.size() >= kMaximoEntrantes || !cabe_por_bloques(usadas, origen, kEntrantesPorIp)) {
      registro_.avisar(EventoRelay::sobre_el_tope, origen, ahora);
      continue;
    }
    auto entrante = std::make_unique<Entrante>();
    entrante->socket = std::move(aceptada->first);
    entrante->origen = origen;
    entrante->limite = ahora + opciones_.plazo_puente;
    clasificar(*entrante, ahora);
    if (entrante->socket.valido()) {
      entrantes_.push_back(std::move(entrante));
    }
  }
}
void Relay::clasificar(Entrante& entrante, Instante ahora) {
  auto soltar = [&entrante]() { entrante.socket = red::Socket(); };
  if (!entrante.clase.has_value()) {
    bool cerrado = false;
    const auto primero = mirar_primer_byte(entrante.socket, cerrado);
    if (cerrado) { soltar(); return; }
    if (!primero.has_value()) { return; }
    entrante.clase = protocolo::clase_de_saludo(*primero);
  }
  switch (*entrante.clase) {
    case protocolo::ClaseDeSaludo::tls: {
      const servidor::Veredicto veredicto = proteccion_.empezar_saludo(entrante.origen, ahora);
      if (veredicto.decision != servidor::Decision::aceptar) {
        if (veredicto.avisar) { registro_.avisar(evento_de_veredicto(veredicto.decision), entrante.origen, ahora); }
        soltar();
        return;
      }
      std::vector<red::Direccion> usadas;
      usadas.reserve(consultas_.size());
      for (const auto& otra : consultas_) { usadas.push_back(otra->conexion.origen()); }
      if (consultas_.size() >= static_cast<std::size_t>(opciones_.consultas_en_total) ||
          !cabe_por_bloques(usadas, entrante.origen, static_cast<std::size_t>(opciones_.consultas_por_ip))) {
        registro_.avisar(EventoRelay::sobre_el_tope, entrante.origen, ahora);
        soltar();
        return;
      }
      consultas_.push_back(std::make_unique<Consulta>(proximo_id_++, std::move(entrante.socket), entrante.origen,
                                                      *config_, ahora + opciones_.tiempo_para_saludar));
      return;
    }
    case protocolo::ClaseDeSaludo::puente:
      if (puentes_.nuevo(std::move(entrante.socket), entrante.origen, ahora) == nullptr) {
        registro_.avisar(EventoRelay::sobre_el_tope, entrante.origen, ahora);
      }
      return;
    case protocolo::ClaseDeSaludo::datos: {
      const auto estado = entrante.saludo.juntar(entrante.socket);
      if (estado == JuntaDeSaludo::Estado::falta) { return; }
      const auto saludo = entrante.saludo.saludo();
      if (estado == JuntaDeSaludo::Estado::malo || !saludo ||
          !puentes_.unir(entrante.socket, entrante.origen, *saludo, servidores_, ahora)) {
        registro_.avisar(EventoRelay::pase_invalido, entrante.origen, ahora);
        proteccion_.fallo(entrante.origen, ahora);
      }
      soltar();
      return;
    }
    default:
      proteccion_.fallo(entrante.origen, ahora);
      registro_.avisar(EventoRelay::no_es_tls, entrante.origen, ahora);
      soltar();
      return;
  }
}
}
