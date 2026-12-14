#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <optional>
#include <vector>

#include <gsl/gsl>

#include "common/protocol/intercambio_nodo.h"
#include "common/protocol/pedidos.h"

using namespace ventrik;
using namespace ventrik::protocolo;

namespace {

using Bytes = std::vector<std::uint8_t>;
constexpr std::uint64_t kFecha = 1765000000;

void exigir(bool condicion) {
  if (!condicion) {
    std::abort();
  }
}

template <typename Mensaje>
void ida_y_vuelta(gsl::span<const std::uint8_t> datos) {
  const auto mensaje = leer_mensaje<Mensaje>(datos);
  if (!mensaje) {
    return;
  }
  Escritor primero;
  escribir(primero, *mensaje);
  exigir(primero.ok());
  const Bytes uno = std::move(primero).soltar();
  const auto otra_vez = leer_mensaje<Mensaje>(uno);
  exigir(otra_vez.has_value());
  Escritor segundo;
  escribir(segundo, *otra_vez);
  exigir(segundo.ok());
  exigir(std::move(segundo).soltar() == uno);
}

ListaDeNodo lista_abierta() {
  ListaDeNodo lista;
  lista.topes.por_ip = 1000;
  lista.topes.por_red = 1000;
  lista.topes.pendientes_por_red = 1000;
  lista.topes.comprobaciones_por_red = 1000;
  lista.topes.comprobaciones_por_minuto = 1000;
  return lista;
}

void revisar_salida(const std::vector<MarcoDeNodo>& salida) {
  for (const auto& marco : salida) {
    const auto tipo = static_cast<std::uint16_t>(marco.tipo);
    exigir(tipo >= static_cast<std::uint16_t>(TipoMensaje::nodo_hola) &&
           tipo <= static_cast<std::uint16_t>(TipoMensaje::nodo_listo));
    exigir(marco.cuerpo.size() <= kMaximoCuerpoNodo);
  }
}

void intercambiar(gsl::span<const std::uint8_t> datos) {
  if (datos.empty()) {
    return;
  }
  const auto quien = red::leer_direccion("198.51.100.7:7700");
  exigir(quien.has_value());
  const auto inicio = std::chrono::steady_clock::now();
  ListaDeNodo lista = lista_abierta();
  TopesDeIntercambio topes;
  topes.recibidos = 65536;
  topes.mandados = 65536;
  IntercambioDeNodo intercambio(lista, *quien, topes);
  const bool llamando = (datos[0] & 1) != 0;
  datos = datos.subspan(1);
  if (llamando) {
    revisar_salida(intercambio.empezar_llamando(kFecha, inicio));
  } else {
    ListaDeNodo otra = lista_abierta();
    IntercambioDeNodo quien_llama(otra, *quien, topes);
    const auto saludo = quien_llama.empezar_llamando(kFecha, inicio);
    exigir(!saludo.empty() && saludo.front().tipo == TipoMensaje::nodo_hola);
    const auto hola = leer_mensaje<NodoHola>(saludo.front().cuerpo);
    exigir(hola.has_value());
    revisar_salida(intercambio.empezar_atendiendo(*hola, kFecha, inicio));
  }
  std::uint32_t segundos = 0;
  while (datos.size() >= 3) {
    const auto tipo = static_cast<TipoMensaje>(static_cast<std::uint16_t>(TipoMensaje::nodo_hola) + datos[0] % 7);
    const std::size_t largo = std::min<std::size_t>(datos.size() - 3, static_cast<std::size_t>(datos[1]) | (static_cast<std::size_t>(datos[2]) << 8));
    const auto cuerpo = datos.subspan(3, largo);
    segundos += datos[0] >> 5;
    datos = datos.subspan(3 + largo);
    const bool ya_cortado = intercambio.cortado();
    const auto ahora = inicio + std::chrono::seconds(segundos);
    const auto salida = intercambio.recibir(tipo, cuerpo, kFecha + segundos, ahora);
    revisar_salida(salida);
    if (ya_cortado) {
      exigir(intercambio.cortado() && salida.empty());
    }
    intercambio.revisar_plazos(ahora);
    exigir(intercambio.bytes_mandados() <= topes.mandados + kMaximoCuerpoNodo);
    exigir(!(intercambio.terminado() && intercambio.cortado()));
  }
}

}

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* datos, std::size_t largo) {
  const gsl::span<const std::uint8_t> entrada(datos, largo);
  ida_y_vuelta<NodoHola>(entrada);
  ida_y_vuelta<NodoCajones>(entrada);
  ida_y_vuelta<NodoIndice>(entrada);
  ida_y_vuelta<NodoPedirFichas>(entrada);
  ida_y_vuelta<NodoFichas>(entrada);
  ida_y_vuelta<NodoListo>(entrada);
  intercambiar(entrada);
  return 0;
}
