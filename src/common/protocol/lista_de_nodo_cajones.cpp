#include "common/protocol/lista_de_nodo.h"
#include "common/cifrado/clave.h"
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>
#include <gsl/span>

namespace ventrik::protocolo {
namespace {

cifrado::Huella::Bytes huella_inicial(std::size_t cajon) {
  cifrado::Huella::Bytes huella{};
  huella[0] = static_cast<std::uint8_t>((cajon & 0x3F) << 2);
  return huella;
}

bool es_comprobada(const FichaDeNodo& ficha) {
  return ficha.comprobacion == EstadoDeFicha::comprobada;
}

}

std::size_t cajon_de(const cifrado::Huella::Bytes& huella) {
  return static_cast<std::size_t>(huella[0] >> 2);
}

ResumenesDeNodo resumenes(ListaDeNodo& lista, std::uint64_t fecha) {
  vencer_fichas(lista, fecha);
  for (std::size_t c = 0; c < kCajonesDeNodo; ++c) {
    if (!lista.cambio[c]) {
      continue;
    }
    std::vector<std::uint8_t> bytes;
    const auto inicio = huella_inicial(c);
    auto it = lista.fichas.lower_bound(inicio);
    while (it != lista.fichas.end() && cajon_de(it->first) == c) {
      if (es_comprobada(it->second)) {
        bytes.insert(bytes.end(), it->first.begin(), it->first.end());
        for (std::size_t i = 0; i < 8; ++i) {
          bytes.push_back(static_cast<std::uint8_t>(it->second.ficha.fecha >> (8 * i)));
        }
      }
      ++it;
    }
    std::uint64_t valor = 0;
    if (!bytes.empty()) {
      const auto calculado = cifrado::resumir(gsl::span<const std::uint8_t>(bytes.data(), bytes.size()));
      if (calculado.has_value()) {
        for (std::size_t i = 0; i < 8; ++i) {
          valor |= static_cast<std::uint64_t>((*calculado)[i]) << (8 * i);
        }
      }
    }
    lista.resumen[c] = valor;
    lista.cambio[c] = false;
  }
  return lista.resumen;
}

std::uint64_t cajones_distintos(const ResumenesDeNodo& mios, const ResumenesDeNodo& suyos) {
  std::uint64_t mascara = 0;
  for (std::size_t c = 0; c < kCajonesDeNodo; ++c) {
    if (mios[c] != suyos[c]) {
      mascara |= std::uint64_t{1} << c;
    }
  }
  return mascara;
}

std::vector<HuellaYFecha> indice_de_cajon(const ListaDeNodo& lista, std::size_t cajon) {
  std::vector<HuellaYFecha> indice;
  if (cajon >= kCajonesDeNodo) {
    return indice;
  }
  const auto inicio = huella_inicial(cajon);
  auto it = lista.fichas.lower_bound(inicio);
  while (it != lista.fichas.end() && cajon_de(it->first) == cajon) {
    if (es_comprobada(it->second)) {
      indice.push_back(HuellaYFecha{it->first, it->second.ficha.fecha});
    }
    ++it;
  }
  return indice;
}

std::vector<cifrado::Huella::Bytes> que_me_falta(const ListaDeNodo& lista, const std::vector<HuellaYFecha>& indice) {
  std::vector<cifrado::Huella::Bytes> faltantes;
  for (const auto& entrada : indice) {
    const auto encontrada = lista.fichas.find(entrada.huella);
    if (encontrada == lista.fichas.end() || encontrada->second.ficha.fecha < entrada.fecha) {
      faltantes.push_back(entrada.huella);
    }
  }
  return faltantes;
}

std::vector<FichaFirmada> fichas_pedidas(const ListaDeNodo& lista,
                                         const std::vector<cifrado::Huella::Bytes>& huellas) {
  std::vector<FichaFirmada> pedidas;
  for (const auto& huella : huellas) {
    const auto encontrada = lista.fichas.find(huella);
    if (encontrada != lista.fichas.end() && es_comprobada(encontrada->second)) {
      pedidas.push_back(encontrada->second.ficha);
    }
  }
  return pedidas;
}

}
