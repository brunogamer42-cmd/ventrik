#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <gsl/gsl>

#include "client/cierre.h"
#include "client/envio_de_reportes.h"
#include "client/registro_del_programa.h"
#include "client/reportes.h"
#include "client/reportes_guardados.h"
#include "common/protocol/bytes.h"
#include "common/protocol/directorio_mensajes.h"
#include "common/protocol/directorio_reportes.h"
#include "common/protocol/marcos.h"
#include "common/protocol/relay.h"
#include "common/texto.h"
#include "common/textos.h"
#include "common/utf.h"

using namespace ventrik;
using namespace ventrik::cliente;

namespace {

using Bytes = std::vector<std::uint8_t>;
using Reloj = std::chrono::steady_clock;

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
  std::uint32_t u32() {
    const auto bajo = u16();
    return static_cast<std::uint32_t>(bajo) | (static_cast<std::uint32_t>(u16()) << 16);
  }
  Bytes tomar(std::size_t cuantos) {
    cuantos = std::min(cuantos, datos_.size() - pos_);
    Bytes salida(datos_.begin() + static_cast<std::ptrdiff_t>(pos_),
                 datos_.begin() + static_cast<std::ptrdiff_t>(pos_ + cuantos));
    pos_ += cuantos;
    return salida;
  }
  Bytes resto() { return tomar(datos_.size() - pos_); }
  std::string texto(std::size_t cuantos) {
    const auto bytes = tomar(cuantos);
    return std::string(bytes.begin(), bytes.end());
  }

 private:
  gsl::span<const std::uint8_t> datos_;
  std::size_t pos_ = 0;
};

Bytes cuerpo_del_buzon(Cursor& cursor, std::uint16_t& tipo) {
  static constexpr protocolo::TipoMensaje kTipos[] = {
      protocolo::TipoMensaje::relay_desafio,
      protocolo::TipoMensaje::directorio_reporte_recibido,
      protocolo::TipoMensaje::directorio_estado_de_reportes,
      protocolo::TipoMensaje::directorio_negado,
      protocolo::TipoMensaje::ping,
      protocolo::TipoMensaje::pong,
      protocolo::TipoMensaje::bienvenida,
  };
  const auto elegido = cursor.u8();
  const auto forma = cursor.u8();
  if (elegido >= 224) {
    tipo = cursor.u16();
    return cursor.tomar(cursor.u16() % 600);
  }
  tipo = static_cast<std::uint16_t>(kTipos[elegido % 7]);
  if (forma & 1) {
    return cursor.tomar(cursor.u8() % 80);
  }
  protocolo::Escritor escritor;
  switch (elegido % 7) {
    case 0: {
      protocolo::RelayDesafio desafio;
      for (auto& byte : desafio.desafio) {
        byte = cursor.u8();
      }
      desafio.dificultad = (forma & 2) ? static_cast<std::uint8_t>(cursor.u8() % 24) : cursor.u8();
      escribir(escritor, desafio);
      break;
    }
    case 1: {
      protocolo::DirectorioReporteRecibido recibido;
      recibido.numero = cursor.u32();
      escribir(escritor, recibido);
      break;
    }
    case 2: {
      protocolo::DirectorioEstadoDeReportes estados;
      const std::size_t cuantos = cursor.u8() % 25u;
      for (std::size_t i = 0; i < cuantos; ++i) {
        protocolo::EstadoDeUnReporte uno;
        uno.numero = cursor.u32();
        uno.tipo = cursor.u8();
        uno.estado = static_cast<protocolo::EstadoDeReporte>(cursor.u8() % 5);
        estados.reportes.push_back(uno);
      }
      escribir(escritor, estados);
      break;
    }
    case 3: {
      protocolo::DirectorioNegado negado;
      negado.pedido = (forma & 4) ? protocolo::TipoMensaje::directorio_mandar_reporte
                                  : protocolo::TipoMensaje::directorio_consultar_reportes;
      negado.motivo = static_cast<protocolo::MotivoDirectorio>(cursor.u8() % 16);
      negado.segundos_de_espera = cursor.u32();
      escribir(escritor, negado);
      break;
    }
    default:
      return {};
  }
  return escritor.ok() ? escritor.datos() : Bytes{};
}

void modo_marcos(Cursor& cursor) {
  VueltaDelBuzon vuelta;
  vuelta.consulta = cursor.u8() & 1;
  const std::size_t cuantos = 1u + cursor.u8() % 8u;
  for (std::size_t i = 0; i < cuantos; ++i) {
    protocolo::Marco marco;
    marco.cuerpo = cuerpo_del_buzon(cursor, marco.tipo);
    const auto paso = atender_marco_del_buzon(vuelta, marco);
    if (paso == PasoDelBuzon::terminar) {
      exigir(vuelta.fin.has_value());
      return;
    }
    if (paso == PasoDelBuzon::pedir) {
      exigir(vuelta.desafio.has_value());
      exigir(vuelta.desafio->dificultad <= protocolo::kMaximaDificultadAceptada);
    }
  }
}

void modo_marca(Cursor& cursor) {
  const auto datos = cursor.resto();
  const auto marca = leer_marca(datos);
  if (!marca) {
    return;
  }
  exigir(marca->eventos.size() <= kMaximoEventos);
  const auto armada = armar_marca(*marca);
  exigir(armada.size() <= kMaximoArchivoDeCierre);
  const auto otra = leer_marca(armada);
  exigir(otra.has_value());
  exigir(otra->eventos.size() == marca->eventos.size());
}

void modo_eventos(Cursor& cursor) {
  const auto cantidad = static_cast<std::size_t>(cursor.u16() % 260);
  const auto datos = cursor.resto();
  const auto eventos = leer_eventos(datos, cantidad);
  if (!eventos) {
    return;
  }
  exigir(eventos->size() == cantidad && cantidad <= kMaximoEventos);
  exigir(datos.size() == cantidad * kBytesPorEvento);
  const auto armados = armar_eventos(*eventos);
  exigir(armados.size() == cantidad * kBytesPorEvento);
  const auto idioma = elegir_idioma((datos.empty() || (datos[0] & 1)) ? "es" : "en");
  for (const auto& evento : *eventos) {
    exigir(es_utf8_valido(linea_de_evento(evento, idioma)));
  }
}

FinDelBuzon fin_de(Cursor& cursor) {
  FinDelBuzon fin;
  fin.resultado = static_cast<ResultadoDelBuzon>(cursor.u8() % 7);
  fin.numero = cursor.u32();
  fin.segundos = cursor.u32();
  const std::size_t cuantos = cursor.u8() % 6u;
  for (std::size_t i = 0; i < cuantos; ++i) {
    protocolo::EstadoDeUnReporte uno;
    uno.numero = cursor.u8() % 8;
    uno.tipo = cursor.u8();
    uno.estado = static_cast<protocolo::EstadoDeReporte>(cursor.u8() % 5);
    fin.estados.push_back(uno);
  }
  return fin;
}

void modo_guardados(Cursor& cursor) {
  const auto modo = cursor.u8();
  const auto datos = cursor.resto();
  const auto leidos = leer_reportes_guardados(datos);
  if (!leidos) {
    return;
  }
  auto reportes = *leidos;
  exigir(reportes.size() <= kMaximoReportesGuardados);
  const auto armados = armar_reportes_guardados(reportes);
  exigir(armados.size() <= kMaximoArchivoReportes);
  const auto otra = leer_reportes_guardados(armados);
  exigir(otra.has_value() && otra->size() == reportes.size());

  Cursor azar(gsl::span<const std::uint8_t>(datos.data(), datos.size()));
  azar.tomar(modo % 16);
  const auto base = Reloj::time_point{} + std::chrono::hours(1);
  PlanDeEnvios plan;
  plan.fallas = azar.u8() % 8;
  plan.proximo = base + std::chrono::seconds(azar.u16());
  const auto ahora = base + std::chrono::seconds(azar.u16());

  const auto elegido = que_mandar(reportes, plan, ahora);
  if (elegido) {
    exigir(*elegido < reportes.size());
    exigir(ahora >= plan.proximo);
    const auto& cual = reportes[*elegido];
    exigir(cual.estado == EstadoLocalDeReporte::pendiente && cual.intentos != kIntentosRechazado);
    for (const auto& otro : reportes) {
      if (otro.estado == EstadoLocalDeReporte::pendiente && otro.intentos != kIntentosRechazado) {
        exigir(otro.creado_ms >= cual.creado_ms);
      }
    }
  }

  const auto secretos = secretos_enviados(reportes);
  exigir(secretos.size() <= reportes.size());
  const auto cantidad = reportes.size();
  aplicar_estados(reportes, fin_de(azar).estados);
  exigir(reportes.size() == cantidad);

  if (!reportes.empty()) {
    auto plan_nuevo = plan;
    for (int i = 0; i < 4; ++i) {
      const auto fin = fin_de(azar);
      const auto indice = static_cast<std::size_t>(azar.u8()) % reportes.size();
      despues_de_mandar(reportes, indice, fin, plan_nuevo, ahora);
      exigir(plan_nuevo.fallas <= 6);
      exigir(plan_nuevo.proximo <= ahora + std::chrono::hours(12));
    }
  }
}

void modo_limpiar(Cursor& cursor) {
  std::vector<std::string> privadas;
  const std::size_t cuantas = cursor.u8() % 9u;
  for (std::size_t i = 0; i < cuantas; ++i) {
    auto palabra = cursor.texto(kMinimoPalabraPrivada + cursor.u8() % 8);
    for (auto& c : palabra) {
      if (c >= 'A' && c <= 'Z') {
        c = static_cast<char>(c - 'A' + 'a');
      }
    }
    privadas.push_back(std::move(palabra));
  }
  const auto linea = cursor.texto(cursor.u16() % 600);
  const auto limpia = limpiar_linea(linea, privadas);
  exigir(limpia.size() <= std::max<std::size_t>(linea.size() * 2, 3));
}

void modo_invisibles(Cursor& cursor) {
  const bool con_saltos = cursor.u8() & 1;
  const auto maximo = static_cast<std::size_t>(cursor.u16() % 5000);
  const auto texto = cursor.texto(cursor.u16() % 6000);
  const auto limpio = sacar_invisibles(texto, con_saltos, maximo);
  exigir(limpio.size() <= maximo);
  exigir(es_utf8_valido(limpio));
  std::string_view resto(limpio);
  while (!resto.empty()) {
    const auto corte = resto.find('\n');
    const auto parte = resto.substr(0, corte);
    if (corte != std::string_view::npos) {
      exigir(con_saltos);
    }
    exigir(parte.empty() || solo_caracteres_visibles(parte));
    resto = corte == std::string_view::npos ? std::string_view{} : resto.substr(corte + 1);
  }
}

void modo_armar(Cursor& cursor) {
  FormularioDeReporte formulario;
  formulario.tipo = (cursor.u8() & 1) ? protocolo::TipoDeReporte::tengo_una_idea : protocolo::TipoDeReporte::algo_anda_mal;
  formulario.frecuencia = static_cast<Frecuencia>(cursor.u8() % 3);
  formulario.datos = cursor.u8() & 1;
  formulario.despues_de_un_cierre = cursor.u8() & 1;
  formulario.que_paso = cursor.texto(cursor.u16() % 3400);
  formulario.haciendo = cursor.texto(cursor.u16() % 400);
  formulario.contacto = cursor.texto(cursor.u8() % 200);
  protocolo::DatosTecnicos datos;
  datos.compilacion = (cursor.u8() & 1) ? protocolo::Compilacion::clasica : protocolo::Compilacion::moderna;
  datos.windows = cursor.texto(cursor.u8() % 120);
  datos.procesador = cursor.texto(cursor.u8() % 120);
  datos.memoria_mb = cursor.u32();
  datos.registro = cursor.texto(cursor.u16() % 700);
  Secreto secreto{};
  for (auto& byte : secreto) {
    byte = cursor.u8();
  }
  const auto idioma = elegir_idioma((cursor.u8() & 1) ? "es" : "en");
  const auto reporte = armar_reporte(formulario, datos, idioma, secreto);
  if (!reporte) {
    return;
  }
  protocolo::Escritor escritor;
  escribir(escritor, *reporte);
  exigir(escritor.ok());
  const auto leido = protocolo::leer_mensaje<protocolo::DirectorioMandarReporte>(escritor.datos());
  exigir(leido.has_value());
  exigir(es_utf8_valido(vista_previa(*reporte, idioma)));
  static_cast<void>(guardar_como_pendiente(*reporte, cursor.u32()));
}

}

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* datos, std::size_t tamano) {
  if (tamano == 0) {
    return 0;
  }
  Cursor cursor(gsl::span<const std::uint8_t>(datos, tamano));
  switch (cursor.u8() % 7) {
    case 0:
      modo_marcos(cursor);
      break;
    case 1:
      modo_marca(cursor);
      break;
    case 2:
      modo_eventos(cursor);
      break;
    case 3:
      modo_guardados(cursor);
      break;
    case 4:
      modo_limpiar(cursor);
      break;
    case 5:
      modo_invisibles(cursor);
      break;
    default:
      modo_armar(cursor);
      break;
  }
  return 0;
}
