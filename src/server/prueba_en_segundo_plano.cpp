#include "server/anotaciones.h"
#include "common/protocol/directorio.h"
#include <memory>
#include <system_error>
#include <thread>
#include <utility>
#include <windows.h>

namespace ventrik::servidor {

PruebaEnSegundoPlano::~PruebaEnSegundoPlano() {
  cancelar();
}

bool PruebaEnSegundoPlano::empezar(const protocolo::RelayDesafio& desafio,
                                   const cifrado::Huella::Bytes& huella_directorio) {
  if (trabajando() || desafio.dificultad > protocolo::kMaximaDificultadAceptada) {
    return false;
  }
  estado_ = std::make_shared<Estado>();
  try {
    std::thread([estado = estado_, desafio, huella_directorio] {
      SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_IDLE);
      std::uint64_t siguiente = 0;
      while (!estado->cortar) {
        const std::optional<std::uint64_t> encontrada =
            probar_tanda(desafio, huella_directorio, siguiente, kIntentosPorTandaEnSegundoPlano);
        if (encontrada.has_value()) {
          estado->prueba = *encontrada;
          estado->lista = true;
          return;
        }
      }
    }).detach();
  } catch (const std::system_error&) {
    estado_.reset();
    return false;
  }
  return true;
}

std::optional<std::uint64_t> PruebaEnSegundoPlano::tomar() {
  if (estado_ && estado_->lista) {
    const std::uint64_t prueba = estado_->prueba;
    estado_.reset();
    return prueba;
  }
  return std::nullopt;
}

void PruebaEnSegundoPlano::cancelar() {
  if (estado_) {
    estado_->cortar = true;
    estado_.reset();
  }
}

}
