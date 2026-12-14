#include "server/nodo_del_servidor.h"
#include <chrono>
#include <memory>
#include <utility>
#include <vector>
namespace ventrik::servidor {
void NodoDelServidor::seguir_salida(std::uint64_t fecha, Instante ahora) {
  const auto total = opciones_.intercambio.total + std::chrono::seconds(10);
  if (ahora - salida_desde_ >= total) {
    terminar_salida(fecha);
    return;
  }
  if (!consulta_) {
    switch (red::revisar_conexion(conectando_)) {
    case red::Conectando::esperar:
      if (ahora - salida_desde_ >= std::chrono::seconds(10)) {
        terminar_salida(fecha);
      }
      return;
    case red::Conectando::fallo:
      terminar_salida(fecha);
      return;
    case red::Conectando::listo:
      break;
    }
    if (!tls_) {
      tls_ = cifrado::ConfigTls::para_programa();
    }
    if (!tls_) {
      terminar_salida(fecha);
      return;
    }
    const auto limite = salida_desde_ + total;
    consulta_ = std::make_unique<relay::ConexionDeConsulta>(std::move(conectando_), destino_->direccion, *tls_, limite, protocolo::kMaximoCuerpoNodo);
    if (!consulta_->exigir_huella(cifrado::Huella(destino_->huella))) {
      terminar_salida(fecha);
      return;
    }
  }
  for (std::size_t intento = 0; intento < 4; ++intento) {
    std::vector<protocolo::Marco> marcos;
    const auto avance = consulta_->avanzar(ahora, marcos);
    if (avance == relay::ConexionDeConsulta::Avance::cifrada_recien) {
      if (!consulta_->huella_confirmada()) {
        terminar_salida(fecha);
        return;
      }
      saliente_ = std::make_unique<protocolo::IntercambioDeNodo>(lista_, destino_->direccion, opciones_.intercambio);
      if (!mandar_salida(saliente_->empezar_llamando(fecha, ahora), ahora)) {
        terminar_salida(fecha);
        return;
      }
    }
    for (const auto& marco : marcos) {
      if (!saliente_) {
        terminar_salida(fecha);
        return;
      }
      const auto respuesta = saliente_->recibir(static_cast<protocolo::TipoMensaje>(marco.tipo), marco.cuerpo, fecha, ahora);
      if (saliente_->cortado() || !mandar_salida(respuesta, ahora)) {
        terminar_salida(fecha);
        return;
      }
      contesto_ = true;
    }
    if (avance == relay::ConexionDeConsulta::Avance::cortar) {
      terminar_salida(fecha);
      return;
    }
    if (saliente_) {
      if (saliente_->terminado() && consulta_->por_enviar().empty()) {
        terminar_salida(fecha);
        return;
      }
      if (!saliente_->terminado() && saliente_->revisar_plazos(ahora)) {
        terminar_salida(fecha);
        return;
      }
    }
    if (consulta_->por_enviar().empty() && !consulta_->datos_guardados()) {
      break;
    }
  }
}
}
