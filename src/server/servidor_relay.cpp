#include "server/servidor.h"
#include <cstdint>
#include <functional>
#include <optional>
#include <utility>
#include <vector>
#include "common/cifrado/secreto.h"
#include "server/consulta.h"

namespace ventrik::servidor {

void Servidor::atender_puente(Instante ahora) {
  puente_.atender(ahora, [this](const red::Direccion& ip) { return puede_conectarse(ip); });
  auto nuevas = puente_.tomar_nuevas();
  for (auto& nueva : nuevas) {
    const auto pase = nueva.pase;
    if (!sumar_conexion(std::move(nueva.socket), nueva.ip, pase)) {
      puente_.salio(pase);
    }
  }
  if (puente_.pide_codigos()) {
    pedir_codigos();
  }
}

void Servidor::sin_voz(std::uint32_t id) {
  if (const auto numero = voz_->numero_de(id)) {
    puente_.baja_de_voz(numero);
  }
  voz_->baja(id);
}

void Servidor::pedir_codigos() {
  const auto relay = puente_.anotado_en();
  if (!relay) {
    return;
  }
  base_.pedir([this, huella = *relay, cuando = ahora_ms()](Base& base) -> std::function<void()> {
    auto activos = base.huellas_lentas(cuando);
    return [this, huella, activos = std::move(activos)]() mutable {
      if (puente_.anotado_en() == huella) {
        puente_.codigos(activos);
      }
      for (auto& activo : activos) {
        cifrado::borrar(gsl::span<std::uint8_t>(activo.huella_lenta));
      }
    };
  });
}

}
