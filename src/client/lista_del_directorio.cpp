#include "client/lista_del_directorio.h"
#include "client/direcciones_aceptables.h"

#include <chrono>
#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

#include <windows.h>

#include "common/cifrado/tls.h"
#include "common/protocol/relay.h"
#include "relay/consulta.h"

namespace ventrik::cliente {

ListaBajada bajar_lista(const protocolo::RelayConocido& directorio, std::uint64_t version_que_tengo,
                        const red::Socket* cancelar, const std::atomic<bool>& cortar) {
  ListaBajada nada;
  nada.resultado = ResultadoDeLista::sin_directorio;
  const auto resultado_con = [](ResultadoDeLista resultado) {
    ListaBajada bajada;
    bajada.resultado = resultado;
    return bajada;
  };

  if (cortar.load()) {
    return resultado_con(ResultadoDeLista::cortada);
  }

  const auto limite = std::chrono::steady_clock::now() + kPlazoDeLista;

  std::vector<red::Direccion> destinos;
  if (directorio.camino.tipo == protocolo::TipoDeCamino::nombre) {
    destinos = solo_aceptables(red::resolver(directorio.camino.nombre, directorio.camino.direccion.puerto));
  } else {
    destinos.push_back(directorio.camino.direccion);
  }
  if (destinos.empty()) {
    return nada;
  }

  auto falta = std::chrono::duration_cast<std::chrono::milliseconds>(limite - std::chrono::steady_clock::now());
  if (falta.count() < 0) {
    falta = std::chrono::milliseconds(0);
  }

  auto conectado = red::conectar_a_alguna(destinos, falta, cancelar);
  if (!conectado) {
    return nada;
  }

  auto config = cifrado::ConfigTls::para_programa();
  if (!config) {
    return nada;
  }

  relay::ConexionDeConsulta consulta(std::move(conectado->socket), conectado->destino, *config, limite,
                                     protocolo::kMaximoBytesParte);
  if (!consulta.exigir_huella(cifrado::Huella(directorio.huella))) {
    return nada;
  }

  VueltaDeLista vuelta;
  bool hablo = false;

  while (true) {
    if (cortar.load()) {
      return resultado_con(ResultadoDeLista::cortada);
    }

    const auto antes = consulta.ultimo_dato();
    std::vector<protocolo::Marco> marcos;
    const auto avance = consulta.avanzar(std::chrono::steady_clock::now(), marcos);
    bool mando = false;

    if (avance == relay::ConexionDeConsulta::Avance::cifrada_recien) {
      if (!consulta.huella_confirmada()) {
        return nada;
      }
      consulta.mandar(hola_del_programa());
      hablo = true;
      mando = true;
    }

    for (const auto& marco : marcos) {
      const auto paso = atender_marco(vuelta, marco);
      if (paso == PasoDeLista::terminar) {
        return vuelta.fin.value_or(nada);
      }
      if (paso == PasoDeLista::pedir) {
        if (!vuelta.desafio) {
          return resultado_con(ResultadoDeLista::cortada);
        }
        if (vuelta.desafio->dificultad > protocolo::kMaximaDificultadAceptada) {
          return resultado_con(ResultadoDeLista::dificil);
        }
        std::uint64_t prueba = 0;
        if (vuelta.desafio->dificultad != 0) {
          SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_IDLE);
          const auto calculada = calcular_prueba(*vuelta.desafio, directorio.huella, cortar);
          SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_NORMAL);
          if (!calculada) {
            return resultado_con(ResultadoDeLista::cortada);
          }
          prueba = *calculada;
        }
        consulta.mandar(protocolo::DirectorioPedirLista{version_que_tengo, prueba});
        mando = true;
      }
    }

    if (avance == relay::ConexionDeConsulta::Avance::cortar) {
      return resultado_con(hablo ? ResultadoDeLista::cortada : ResultadoDeLista::sin_directorio);
    }

    const auto ahora = std::chrono::steady_clock::now();
    if (ahora >= limite) {
      return resultado_con(hablo ? ResultadoDeLista::cortada : ResultadoDeLista::sin_directorio);
    }

    if (mando || (consulta.datos_guardados() && consulta.ultimo_dato() != antes)) {
      continue;
    }

    auto falta_ahora = std::chrono::duration_cast<std::chrono::milliseconds>(limite - ahora);
    if (falta_ahora.count() < 0) {
      falta_ahora = std::chrono::milliseconds(0);
    }
    const auto espera = red::esperar(consulta.socket(), true, consulta.quiere_escribir(), falta_ahora, cancelar);
    if (espera == red::Espera::error) {
      return resultado_con(hablo ? ResultadoDeLista::cortada : ResultadoDeLista::sin_directorio);
    }
  }
}

}
