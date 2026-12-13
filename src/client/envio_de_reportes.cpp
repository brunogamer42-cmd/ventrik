#include "client/envio_de_reportes.h"
#include "client/direcciones_aceptables.h"
#include "client/lista_del_directorio.h"
#include "common/cifrado/tls.h"
#include "relay/consulta.h"
#include <chrono>
#include <utility>
#include <vector>
#include <windows.h>

namespace ventrik::cliente {

namespace {

FinDelBuzon sin(ResultadoDelBuzon resultado) {
  return FinDelBuzon{resultado, 0, {}, 0};
}

}

FinDelBuzon hablar_con_el_buzon(const protocolo::RelayConocido& buzon, PedidoAlBuzon pedido,
                                const red::Socket* cancelar, const std::atomic<bool>& cortar) {
  if (pedido.reporte.has_value() == pedido.consulta.has_value()) {
    return sin(ResultadoDelBuzon::cortado);
  }
  std::vector<red::Direccion> destinos;
  if (buzon.camino.tipo == protocolo::TipoDeCamino::nombre) {
    destinos = solo_aceptables(red::resolver(buzon.camino.nombre, buzon.camino.direccion.puerto));
  } else {
    destinos.push_back(buzon.camino.direccion);
  }
  if (destinos.empty()) {
    return sin(ResultadoDelBuzon::sin_buzon);
  }
  const auto limite = std::chrono::steady_clock::now() + kPlazoDelBuzon;
  auto conectado = red::conectar_a_alguna(destinos, kPlazoDelBuzon, cancelar);
  if (!conectado) {
    return sin(cortar ? ResultadoDelBuzon::cortado : ResultadoDelBuzon::sin_buzon);
  }
  auto config = cifrado::ConfigTls::para_programa();
  if (!config) {
    return sin(cortar ? ResultadoDelBuzon::cortado : ResultadoDelBuzon::sin_buzon);
  }
  relay::ConexionDeConsulta consulta(std::move(conectado->socket), conectado->destino, *config, limite,
                                     kMaximoRespuestaDelBuzon);
  if (!consulta.exigir_huella(cifrado::Huella(buzon.huella))) {
    return sin(cortar ? ResultadoDelBuzon::cortado : ResultadoDelBuzon::sin_buzon);
  }
  VueltaDelBuzon vuelta;
  vuelta.consulta = pedido.consulta.has_value();
  bool mandado = false;
  while (true) {
    if (cortar) {
      return sin(ResultadoDelBuzon::cortado);
    }
    const auto antes = consulta.ultimo_dato();
    std::vector<protocolo::Marco> marcos;
    const auto avance = consulta.avanzar(std::chrono::steady_clock::now(), marcos);
    bool recien_cifrada = false;
    if (avance == relay::ConexionDeConsulta::Avance::cifrada_recien) {
      if (!consulta.huella_confirmada()) {
        return sin(ResultadoDelBuzon::sin_buzon);
      }
      consulta.mandar(hola_del_programa());
      recien_cifrada = true;
    }
    bool mando_pedido = false;
    for (const auto& marco : marcos) {
      const auto paso = atender_marco_del_buzon(vuelta, marco);
      if (paso == PasoDelBuzon::terminar) {
        if (vuelta.fin) {
          return *vuelta.fin;
        }
        return sin(ResultadoDelBuzon::cortado);
      }
      if (paso == PasoDelBuzon::pedir) {
        if (mandado) {
          return sin(ResultadoDelBuzon::cortado);
        }
        mandado = true;
        if (pedido.consulta) {
          consulta.mandar(*pedido.consulta);
        } else {
          if (vuelta.desafio->dificultad > 0) {
            SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_IDLE);
            const auto prueba = calcular_prueba(*vuelta.desafio, buzon.huella, cortar);
            SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_NORMAL);
            if (!prueba) {
              return sin(ResultadoDelBuzon::cortado);
            }
            pedido.reporte->prueba_de_trabajo = *prueba;
          } else {
            pedido.reporte->prueba_de_trabajo = 0;
          }
          consulta.mandar(*pedido.reporte);
        }
        mando_pedido = true;
      }
    }
    if (avance == relay::ConexionDeConsulta::Avance::cortar) {
      return sin(ResultadoDelBuzon::cortado);
    }
    const auto ahora = std::chrono::steady_clock::now();
    if (ahora >= limite) {
      return sin(ResultadoDelBuzon::cortado);
    }
    if (recien_cifrada || mando_pedido ||
        (consulta.datos_guardados() && consulta.ultimo_dato() != antes)) {
      continue;
    }
    auto falta = std::chrono::duration_cast<std::chrono::milliseconds>(limite - ahora);
    if (falta.count() < 0) {
      falta = std::chrono::milliseconds(0);
    }
    const auto espera = red::esperar(consulta.socket(), true, consulta.quiere_escribir(), falta, cancelar);
    if (espera == red::Espera::error) {
      return sin(ResultadoDelBuzon::cortado);
    }
  }
}

}
