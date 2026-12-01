#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <optional>
#include <vector>

#include <gsl/gsl>

#include "common/protocol/hostear.h"
#include "common/protocol/lista_del_servidor.h"
#include "common/protocol/marcos.h"
#include "common/protocol/pedidos.h"
#include "common/protocol/ping_publico.h"
#include "server/anotaciones.h"
#include "server/lista_publica.h"

using namespace ventrik;
using namespace ventrik::servidor;

namespace {

using Bytes = std::vector<std::uint8_t>;
using std::chrono::seconds;

void exigir(bool condicion) {
  if (!condicion) {
    std::abort();
  }
}

class Cursor {
 public:
  explicit Cursor(gsl::span<const std::uint8_t> datos) : datos_(datos) {}
  std::uint8_t u8() { return pos_ < datos_.size() ? datos_[pos_++] : std::uint8_t{0}; }
  std::uint16_t u16() {
    const auto bajo = u8();
    return static_cast<std::uint16_t>(bajo | (u8() << 8));
  }
  Bytes tomar(std::size_t cuantos) {
    cuantos = std::min(cuantos, datos_.size() - pos_);
    Bytes salida(datos_.begin() + static_cast<std::ptrdiff_t>(pos_), datos_.begin() + static_cast<std::ptrdiff_t>(pos_ + cuantos));
    pos_ += cuantos;
    return salida;
  }
  Bytes resto() { return tomar(datos_.size() - pos_); }

 private:
  gsl::span<const std::uint8_t> datos_;
  std::size_t pos_ = 0;
};

red::Direccion direccion_de(Cursor& cursor) {
  red::Direccion direccion;
  if (cursor.u8() & 1) {
    direccion.familia = red::Familia::ipv6;
    for (auto& byte : direccion.ipv6) {
      byte = cursor.u8();
    }
  } else {
    direccion.ipv4 = static_cast<std::uint32_t>(cursor.u16()) | (static_cast<std::uint32_t>(cursor.u16()) << 16);
  }
  direccion.puerto = cursor.u16();
  return direccion;
}

cifrado::Huella::Bytes huella_de(Cursor& cursor) {
  cifrado::Huella::Bytes huella{};
  for (auto& byte : huella) {
    byte = cursor.u8();
  }
  return huella;
}

Instante ahora_de(Cursor& cursor) { return Instante{} + std::chrono::hours(10) + seconds(cursor.u16()); }

void modo_mensajes(Cursor& cursor) {
  const auto cuerpo = cursor.resto();
  const gsl::span<const std::uint8_t> vista(cuerpo);
  if (const auto lista = protocolo::leer_mensaje<protocolo::ConfigDeListaDelServidor>(vista)) {
    exigir(lista->estados.size() <= protocolo::kMaximoEstadosDeLista);
  }
  if (const auto cambio = protocolo::leer_mensaje<protocolo::CambiarConfigDeLista>(vista)) {
    exigir(protocolo::es_config_de_lista_valida(cambio->config));
  }
  if (const auto nuevo = protocolo::leer_servidor_nuevo(vista)) {
    exigir(protocolo::es_config_de_lista_valida(nuevo->lista));
  }
}

void modo_leer_del_directorio(Cursor& cursor) {
  static constexpr protocolo::TipoMensaje kTipos[] = {
      protocolo::TipoMensaje::ping,
      protocolo::TipoMensaje::pong,
      protocolo::TipoMensaje::bienvenida,
      protocolo::TipoMensaje::rechazo,
      protocolo::TipoMensaje::relay_desafio,
      protocolo::TipoMensaje::directorio_anotado,
      protocolo::TipoMensaje::directorio_negado,
  };
  const auto fase = static_cast<FaseDeDirectorio>(cursor.u8() % 7);
  const auto tarea = static_cast<TareaDeDirectorio>(cursor.u8() % 2);
  const std::uint8_t pings = cursor.u8() % 3;
  const std::uint8_t elegido = cursor.u8();
  protocolo::Marco marco;
  marco.tipo = elegido < 128 ? static_cast<std::uint16_t>(kTipos[elegido % 7]) : cursor.u16();
  marco.cuerpo = cursor.resto();
  const auto leido = leer_del_directorio(fase, tarea, marco, pings);
  if (leido.que == LeidoDelDirectorio::Que::desafio) {
    exigir(leido.desafio.dificultad <= protocolo::kMaximaDificultadAceptada);
  }
  if (leido.que == LeidoDelDirectorio::Que::contestar_ping) {
    exigir(pings < kMaximoPingsDelDirectorio);
  }
}

void modo_ping_publico(Cursor& cursor) {
  TopePorIp tope = tope_de_ping_publico();
  const auto ahora = ahora_de(cursor);
  const auto datos = cursor.tomar(protocolo::kBytesPingPublico + cursor.u8() % 3);
  const auto numero = protocolo::leer_ping_publico(datos);
  exigir(!numero || datos.size() == protocolo::kBytesPingPublico);
  for (int i = 0; i < 8; ++i) {
    const auto origen = direccion_de(cursor);
    const bool paso = tope.tomar(origen, ahora + seconds(i));
    exigir(!paso || origen.puerto >= protocolo::kPuertoMinimoDeOrigen);
    exigir(tope.ips() <= protocolo::kMaximoIpsDePing);
  }
}

void modo_comprobacion(Cursor& cursor) {
  std::vector<DirectorioActivo> activos(cursor.u8() % 4);
  for (auto& activo : activos) {
    activo.huella = huella_de(cursor);
    if (cursor.u8() & 1) {
      activo.ip = direccion_de(cursor);
    }
  }
  RespuestaAlDirectorio respuesta;
  for (int i = 0; i < 6; ++i) {
    Bytes pedido;
    if (!activos.empty() && (cursor.u8() & 1)) {
      protocolo::PedidoDeComprobacion armado;
      armado.huella = activos[cursor.u8() % activos.size()].huella;
      for (auto& byte : armado.desafio) {
        byte = cursor.u8();
      }
      const auto bytes = protocolo::armar_pedido_de_comprobacion(armado);
      pedido.assign(bytes.begin(), bytes.end());
    } else {
      pedido = cursor.tomar(cursor.u8() % 100);
    }
    const auto origen = (cursor.u8() & 1) && !activos.empty() && activos[0].ip ? *activos[0].ip : direccion_de(cursor);
    const auto ahora = ahora_de(cursor);
    const bool firma_falla = cursor.u8() & 1;
    const auto largo = static_cast<std::size_t>(cursor.u8() % 80);
    int llamadas = 0;
    const Firmar firmar = [&](gsl::span<const std::uint8_t>) -> std::optional<Bytes> {
      ++llamadas;
      if (firma_falla) {
        return std::nullopt;
      }
      return Bytes(largo, 0x5A);
    };
    const auto contestada = respuesta.atender(pedido, origen, ahora, activos, firmar);
    exigir(!contestada || (!activos.empty() && llamadas == 1));
    exigir(llamadas <= 1);
  }
}

}

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* datos, std::size_t tamano) {
  if (tamano == 0) {
    return 0;
  }
  Cursor cursor(gsl::span<const std::uint8_t>(datos, tamano));
  switch (cursor.u8() % 4) {
    case 0:
      modo_mensajes(cursor);
      break;
    case 1:
      modo_leer_del_directorio(cursor);
      break;
    case 2:
      modo_ping_publico(cursor);
      break;
    default:
      modo_comprobacion(cursor);
      break;
  }
  return 0;
}
