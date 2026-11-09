#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <vector>

#include <gsl/gsl>

#include "common/protocol/relay.h"
#include "common/texto.h"

using namespace ventrik::protocolo;

namespace {

void exigir(bool condicion) {
  if (!condicion) {
    std::abort();
  }
}

template <typename Bytes>
bool iguales(const Bytes& a, gsl::span<const std::uint8_t> b) {
  return std::equal(a.begin(), a.end(), b.begin(), b.end());
}

void probar_saludo(gsl::span<const std::uint8_t> datos) {
  if (!datos.empty()) {
    const ClaseDeSaludo clase = clase_de_saludo(datos[0]);
    exigir(clase <= ClaseDeSaludo::invalido);
  }
  const auto saludo = leer_saludo(datos);
  if (!saludo) {
    return;
  }
  exigir(saludo->clase == ClaseDeSaludo::puente || saludo->clase == ClaseDeSaludo::datos ||
         saludo->clase == ClaseDeSaludo::prueba);
  exigir(iguales(armar_saludo(*saludo), datos));
}

void probar_numero(gsl::span<const std::uint8_t> datos) {
  const auto separado = separar_numero(datos);
  const auto cabeza = datos.first(std::min(datos.size(), kBytesNumeroDeVoz));
  const bool sin_numero = cabeza.size() == kBytesNumeroDeVoz &&
                          std::all_of(cabeza.begin(), cabeza.end(), [](std::uint8_t byte) { return byte == 0; });
  if (!separado) {
    exigir(datos.size() < 9 || datos.size() > kMaximoDatagrama + kBytesNumeroDeVoz || sin_numero);
    if (const auto control = leer_control_udp(datos)) {
      exigir(sin_numero);
      exigir(iguales(armar_control_udp(*control), datos));
    }
    return;
  }
  exigir(separado->numero != kSinNumero && !sin_numero);
  exigir(separado->resto.size() + kBytesNumeroDeVoz == datos.size());
  exigir(!leer_control_udp(datos));
  std::vector<std::uint8_t> salida;
  exigir(poner_numero(separado->numero, separado->resto, salida) == (separado->resto.size() <= kMaximoDatagrama));
  if (!salida.empty()) {
    exigir(iguales(salida, datos));
  }
}

void probar_control(gsl::span<const std::uint8_t> datos) {
  const auto control = leer_control_udp(datos);
  if (!control) {
    return;
  }
  exigir(datos.size() == (control->tipo == TipoDeControlUdp::aviso ? 9u : 41u));
  exigir(iguales(armar_control_udp(*control), datos));
}

void probar_pregunta(gsl::span<const std::uint8_t> datos) {
  const auto pregunta = leer_pregunta(datos);
  if (!pregunta) {
    return;
  }
  exigir(iguales(armar_pregunta(*pregunta), datos));
}

void probar_respuesta(gsl::span<const std::uint8_t> datos) {
  const auto respuesta = leer_respuesta(datos);
  if (!respuesta) {
    return;
  }
  exigir(datos.size() <= kBytesPreguntaRedLocal);
  exigir(respuesta->puerto >= 1024 && ventrik::es_nombre_valido(respuesta->nombre));
  exigir(iguales(armar_respuesta(*respuesta), datos));
}

template <typename... Mensajes>
void probar_consultas(gsl::span<const std::uint8_t> cuerpo) {
  const auto revisar = [cuerpo](auto mensaje) {
    if (const auto leido = leer_mensaje<decltype(mensaje)>(cuerpo)) {
      Escritor escritor;
      escribir(escritor, *leido);
      exigir(escritor.ok());
      exigir(iguales(escritor.datos(), cuerpo));
    }
  };
  (revisar(Mensajes{}), ...);
}

void probar_cuentas(gsl::span<const std::uint8_t> datos) {
  if (datos.size() < kBytesDesafioRelay + 32 + 9) {
    return;
  }
  const auto desafio = datos.first(kBytesDesafioRelay);
  ventrik::cifrado::Huella::Bytes huella{};
  const auto bytes_de_huella = datos.subspan(kBytesDesafioRelay, huella.size());
  std::copy(bytes_de_huella.begin(), bytes_de_huella.end(), huella.begin());
  Lector lector(datos.subspan(kBytesDesafioRelay + 32));
  const std::uint64_t prueba = lector.leer_u64();
  const std::uint8_t dificultad = lector.leer_u8();
  const bool vale = prueba_de_trabajo_valida(desafio, huella, prueba, dificultad);
  exigir(!vale || dificultad <= kDificultadMaxima);
  exigir(dificultad != 0 || vale);
  exigir(!prueba_de_trabajo_valida(datos.first(kBytesDesafioRelay - 1), huella, prueba, 0));
  exigir(lo_que_firma_el_servidor(huella, desafio).size() == sizeof(kEtiquetaAnotarse) - 1 + 64);
  exigir(lo_que_firma_el_servidor(huella, datos.first(kBytesDesafioRelay + 1)).empty());
}

void probar_permitidos(gsl::span<const std::uint8_t> datos) {
  Lector lector(datos);
  const auto tipo = static_cast<TipoMensaje>(lector.leer_u16());
  const auto lado = static_cast<LadoDeConsulta>(lector.leer_u8() % 4);
  const bool anotado = (lector.leer_u8() & 1) != 0;
  const bool permitido = permitido_en_consultas(tipo, lado, anotado);
  exigir(!permitido || lado <= LadoDeConsulta::programa);
  exigir(!permitido || lado != LadoDeConsulta::programa || !anotado);
  exigir(!permitido || static_cast<std::uint16_t>(tipo) <= static_cast<std::uint16_t>(TipoMensaje::relay_negado));
}

}

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* datos, std::size_t largo) {
  if (largo == 0) {
    return 0;
  }
  const gsl::span<const std::uint8_t> resto(datos + 1, largo - 1);
  switch (datos[0] % 8) {
    case 0:
      probar_saludo(resto);
      break;
    case 1:
      probar_numero(resto);
      break;
    case 2:
      probar_control(resto);
      break;
    case 3:
      probar_pregunta(resto);
      break;
    case 4:
      probar_respuesta(resto);
      break;
    case 5:
      probar_consultas<RelayDesafio, RelayAnotar, RelayAnotado, RelayPersonaNueva, RelayAdmitida, RelayCortar,
                       RelayTestigo, RelayAltaDeVoz, RelayBajaDeVoz, RelayPedirIp, RelayIp, RelayPedirPrueba,
                       RelayNumeroDePrueba, RelayProbar, RelayResultadoDePrueba, RelayAnotarCodigo,
                       RelayQuitarCodigo, RelayBuscarCodigo, RelayCodigo, RelayNegado>(resto);
      break;
    case 6:
      probar_cuentas(resto);
      break;
    default:
      probar_permitidos(resto);
      break;
  }
  return 0;
}
