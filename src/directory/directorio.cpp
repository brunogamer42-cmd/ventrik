#include "directory/directorio.h"

#include <algorithm>
#include <chrono>
#include <string>
#include <utility>
namespace ventrik::directorio {
namespace {

std::uint64_t ahora_pared_ms() {
  return static_cast<std::uint64_t>(
      std::chrono::duration_cast<std::chrono::milliseconds>(
          std::chrono::system_clock::now().time_since_epoch()).count());
}

}
Directorio::Directorio(cifrado::IdentidadServidor& identidad, OpcionesDirectorio opciones, BaseDirectorio* base,
                       RegistroDelDirectorio& registro, Resolver resolver, Redes redes)
    : identidad_(identidad),
      opciones_(std::move(opciones)),
      base_(base),
      registro_(registro),
      config_(cifrado::ConfigTls::para_servidor(identidad)),
      proteccion_(opciones_.proteccion),
      libro_(opciones_, Reloj::now()),
      listas_(opciones_, Reloj::now()),
      topes_de_consultas_(opciones_),
      buzon_(opciones_),
      pruebas_(opciones_.pruebas, Reloj::now()),
      comprobaciones_(identidad_.huella().bytes(), opciones_),
      buscar_redes_(std::move(redes)),
      resolutor_(std::move(resolver)) {
  redes_ = buscar_redes_();
  redes_desde_ = Reloj::now();
  listos_ = std::make_unique<relay::Listos>();
  limpiar_nombres_ = Reloj::now() + std::chrono::hours(24);
  if (!opciones_.direccion_publica.empty()) {
    resolutor_.fijar(opciones_.direccion_publica, red::kPuertoDirectorio);
  }
  if (base_ != nullptr) {
    base_->borrar_nombres_viejos(ahora_pared_ms());
  }
}

Directorio::~Directorio() = default;

bool Directorio::escuchar() {
  if (!config_ || !despertador_.ok()) {
    return false;
  }
  escucha_ = red::escuchar(opciones_.escuchar);
  udp_ = red::abrir_udp(red::Direccion{0, 0});
  if (!escucha_.valido()) {
    return false;
  }
  registro_.avisar(EventoDirectorio::arranco, std::to_string(puerto()));
  return true;
}

std::uint16_t Directorio::puerto() const {
  auto local = red::direccion_local(escucha_);
  return local ? local->puerto : std::uint16_t{0};
}

DondeEstoy Directorio::donde(Instante ahora) {
  DondeEstoy resultado{};
  resultado.relays_propios = gsl::span<const protocolo::EnlaceDeRelay>(opciones_.relays_propios);
  resultado.redes = gsl::span<const red::Subred>(redes_);
  if (!opciones_.direccion_publica.empty()) {
    auto encontradas = resolutor_.buscar(opciones_.direccion_publica, red::kPuertoDirectorio, red::ClaveDeIp{}, ahora);
    if (!encontradas || encontradas->empty()) {
      resultado.esperando_ip_publica = true;
    } else {
      resultado.ip_publica = encontradas->front();
    }
  }
  return resultado;
}

ContextoDirectorio Directorio::contexto(Instante ahora) {
  return ContextoDirectorio{
      opciones_,
      identidad_.huella().bytes(),
      libro_,
      listas_,
      topes_de_consultas_,
      pruebas_,
      base_,
      registro_,
      proteccion_,
      donde(ahora),
      ahora_pared_ms(),
      false,
      &buzon_
  };
}

std::chrono::milliseconds Directorio::proximo_despertar(Instante ahora) const {
  Instante plazo = limpiar_nombres_;
  auto considerar = [&plazo](std::optional<Instante> valor) {
    if (valor) {
      plazo = std::min(plazo, *valor);
    }
  };
  considerar(libro_.proximo_vencimiento());
  if (comprobaciones_.cuantas() < opciones_.comprobaciones_a_la_vez) {
    considerar(libro_.proxima_comprobacion());
  }
  considerar(comprobaciones_.proximo_plazo());
  for (const auto& c : consultas_) {
    if (c->conexion.cortada() || c->conexion.datos_guardados()) {
      return std::chrono::milliseconds(0);
    }
    plazo = std::min(plazo, c->conexion.limite());
    if (c->foto) {
      plazo = std::min(plazo, c->ultimo_avance + opciones_.sin_avance_en_lista);
    }
  }
  if (pruebas_.cuantas() > 0) {
    plazo = std::min(plazo, pruebas_.proximo_plazo());
  }
  if (aceptar_desde_ > ahora) {
    plazo = std::min(plazo, aceptar_desde_);
  }
  if (!nombres_por_guardar_.empty()) {
    plazo = std::min(plazo, guardar_desde_);
  }
  return std::max(std::chrono::milliseconds(0),
                  std::chrono::ceil<std::chrono::milliseconds>(plazo - ahora));
}

void Directorio::cerrar_consulta(std::size_t indice) {
  auto& c = consultas_[indice];
  topes_de_consultas_.salir(c->lugar);
  if (c->foto) {
    topes_de_consultas_.terminar_lista();
  }
  if (c->tarea == Tarea::prueba) {
    pruebas_.olvidar(c->id);
  }
  consultas_.erase(consultas_.begin() + indice);
}

void Directorio::rehacer_redes(Instante ahora, bool a_pedido) {
  if (a_pedido && (ahora - redes_desde_ < opciones_.entre_redes)) {
    return;
  }
  redes_ = buscar_redes_();
  redes_desde_ = ahora;
}

}
