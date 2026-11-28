#include "common/protocol/directorio_lista.h"

#include <utility>

namespace ventrik::protocolo {

void escribir(Escritor& escritor, const DirectorioPedirLista& mensaje) {
  escritor.escribir_u64(mensaje.version);
  escritor.escribir_u64(mensaje.prueba_de_trabajo);
}

void leer(Lector& lector, DirectorioPedirLista& mensaje) {
  mensaje.version = lector.leer_u64();
  mensaje.prueba_de_trabajo = lector.leer_u64();
}

void escribir(Escritor& escritor, const DirectorioSinCambios& mensaje) {
  escritor.escribir_u64(mensaje.version);
}

void leer(Lector& lector, DirectorioSinCambios& mensaje) {
  mensaje.version = lector.leer_u64();
}

void escribir(Escritor& escritor, const DirectorioParteDeLista& mensaje) {
  if (mensaje.version == 0 || mensaje.total == 0 || static_cast<std::size_t>(mensaje.total) > kMaximoPartes ||
      mensaje.parte >= mensaje.total || mensaje.fichas.size() > kMaximoFichas) {
    escritor.marcar_error();
    return;
  }
  const std::size_t inicio = escritor.datos().size();
  escritor.escribir_u64(mensaje.version);
  escritor.escribir_u16(mensaje.parte);
  escritor.escribir_u16(mensaje.total);
  escritor.escribir_u16(static_cast<std::uint16_t>(mensaje.fichas.size()));
  for (const FichaPublica& ficha : mensaje.fichas) {
    escribir_ficha_publica(escritor, ficha);
    if (!escritor.ok()) {
      return;
    }
  }
  if (escritor.datos().size() - inicio > kMaximoBytesParte) {
    escritor.marcar_error();
  }
}

void leer(Lector& lector, DirectorioParteDeLista& mensaje) {
  mensaje.version = lector.leer_u64();
  mensaje.parte = lector.leer_u16();
  mensaje.total = lector.leer_u16();
  const std::uint16_t cantidad = lector.leer_u16();
  if (!lector.ok()) {
    return;
  }
  if (mensaje.version == 0 || mensaje.total == 0 || static_cast<std::size_t>(mensaje.total) > kMaximoPartes ||
      mensaje.parte >= mensaje.total || static_cast<std::size_t>(cantidad) > kMaximoFichas) {
    lector.marcar_error();
    return;
  }
  mensaje.fichas.clear();
  for (std::uint16_t i = 0; i < cantidad; ++i) {
    FichaPublica ficha;
    leer_ficha_publica(lector, ficha);
    if (!lector.ok()) {
      return;
    }
    mensaje.fichas.push_back(std::move(ficha));
  }
}

}
