#include "client/envio_de_reportes.h"
#include <system_error>
#include <utility>

namespace ventrik::cliente {

BuzonEnCurso::BuzonEnCurso(std::function<void()> al_terminar)
    : al_terminar_(std::move(al_terminar)) {}

BuzonEnCurso::~BuzonEnCurso() {
  parar();
}

bool BuzonEnCurso::empezar(protocolo::RelayConocido buzon, PedidoAlBuzon pedido) {
  if (hablando_ && !cortar_) return false;
  if (hilo_.joinable()) hilo_.join();
  cortar_ = false;
  cancelar_.vaciar();
  {
    std::lock_guard<std::mutex> guardia(candado_);
    resultado_.reset();
  }
  hablando_ = true;
  try {
    hilo_ = std::thread([this, buzon = std::move(buzon), pedido = std::move(pedido)]() mutable {
      trabajar(buzon, std::move(pedido));
    });
  } catch (const std::system_error&) {
    hablando_ = false;
    return false;
  }
  return true;
}

void BuzonEnCurso::parar() {
  cortar_ = true;
  cancelar_.despertar();
  if (hilo_.joinable()) hilo_.join();
}

std::optional<FinDelBuzon> BuzonEnCurso::resultado() {
  std::lock_guard<std::mutex> guardia(candado_);
  return std::exchange(resultado_, std::nullopt);
}

void BuzonEnCurso::trabajar(const protocolo::RelayConocido& buzon, PedidoAlBuzon pedido) {
  auto fin = hablar_con_el_buzon(buzon, std::move(pedido), &cancelar_.socket(), cortar_);
  {
    std::lock_guard<std::mutex> guardia(candado_);
    resultado_ = std::move(fin);
    hablando_ = false;
  }
  if (al_terminar_) al_terminar_();
}

}
