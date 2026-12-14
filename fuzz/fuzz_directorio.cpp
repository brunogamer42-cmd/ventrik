#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <set>
#include <vector>

#include <gsl/gsl>

#include "common/protocol/caminos.h"
#include "common/protocol/directorio.h"
#include "common/protocol/directorio_config.h"
#include "common/protocol/directorio_ficha.h"
#include "common/protocol/directorio_fichas.h"
#include "common/protocol/directorio_lista.h"
#include "common/protocol/directorio_mensajes.h"
#include "common/protocol/directorio_reportes.h"
#include "common/protocol/ficha_firmada.h"
#include "common/protocol/libreta_nodos.h"

using namespace ventrik::protocolo;

namespace {

using Bytes = std::vector<std::uint8_t>;

void exigir(bool condicion) {
  if (!condicion) {
    std::abort();
  }
}

bool iguales(const Bytes& a, gsl::span<const std::uint8_t> b) {
  return std::equal(a.begin(), a.end(), b.begin(), b.end());
}

template <typename Tipo>
void probar_mensaje(gsl::span<const std::uint8_t> datos) {
  Lector lector(datos);
  Tipo mensaje;
  leer(lector, mensaje);
  if (!lector.ok() || !lector.terminado()) {
    return;
  }
  Escritor escritor;
  escribir(escritor, mensaje);
  exigir(escritor.ok());
  exigir(iguales(escritor.datos(), datos));
  Lector otra_vez(escritor.datos());
  Tipo repetido;
  leer(otra_vez, repetido);
  exigir(otra_vez.ok() && otra_vez.terminado());
  Escritor segundo;
  escribir(segundo, repetido);
  exigir(segundo.ok() && segundo.datos() == escritor.datos());
}

void probar_mensajes(gsl::span<const std::uint8_t> datos) {
  probar_mensaje<DirectorioAnotar>(datos);
  probar_mensaje<DirectorioAnotado>(datos);
  probar_mensaje<DirectorioBaja>(datos);
  probar_mensaje<DirectorioNegado>(datos);
  probar_mensaje<DirectorioPedirLista>(datos);
  probar_mensaje<DirectorioParteDeLista>(datos);
  probar_mensaje<DirectorioSinCambios>(datos);
  probar_mensaje<DirectorioMandarReporte>(datos);
  probar_mensaje<DirectorioReporteRecibido>(datos);
  probar_mensaje<DirectorioConsultarReportes>(datos);
  probar_mensaje<DirectorioEstadoDeReportes>(datos);
}

void probar_permisos() {
  for (std::uint16_t numero = 0; numero < 256; ++numero) {
    const TipoMensaje tipo = static_cast<TipoMensaje>(numero);
    const bool del_directorio = permitido_en_directorio(tipo, LadoDeDirectorio::directorio);
    const bool del_cliente = permitido_en_directorio(tipo, LadoDeDirectorio::cliente);
    if (numero >= 112 && numero <= 122) {
      exigir(del_directorio != del_cliente);
    }
    if (numero == 92 || numero == 104 || numero == 106) {
      exigir(del_directorio && !del_cliente);
    }
    if (numero == 103 || numero == 105) {
      exigir(del_cliente && !del_directorio);
    }
    if (numero > 122) {
      exigir(!del_directorio || tipo == TipoMensaje::bienvenida || tipo == TipoMensaje::rechazo ||
             tipo == TipoMensaje::ping || tipo == TipoMensaje::pong || numero == 92 || numero == 104 || numero == 106);
    }
  }
}

template <typename Tipo, typename Leer, typename Escribir>
void probar_ficha(gsl::span<const std::uint8_t> datos, Leer leer_ficha_suelta, Escribir escribir_ficha_suelta) {
  Lector lector(datos);
  Tipo ficha;
  leer_ficha_suelta(lector, ficha);
  if (!lector.ok() || !lector.terminado()) {
    return;
  }
  Escritor escritor;
  escribir_ficha_suelta(escritor, ficha);
  if (!escritor.ok()) {
    return;
  }
  Lector otra_vez(escritor.datos());
  Tipo repetida;
  leer_ficha_suelta(otra_vez, repetida);
  exigir(otra_vez.ok() && otra_vez.terminado());
  Escritor segundo;
  escribir_ficha_suelta(segundo, repetida);
  exigir(segundo.ok() && segundo.datos() == escritor.datos());
}

void probar_fichas_sueltas(gsl::span<const std::uint8_t> datos) {
  probar_ficha<Ficha>(
      datos, [](Lector& lector, Ficha& ficha) { leer_ficha(lector, ficha); },
      [](Escritor& escritor, const Ficha& ficha) { escribir_ficha(escritor, ficha); });
  probar_ficha<FichaAnotada>(
      datos, [](Lector& lector, FichaAnotada& ficha) { leer_ficha_anotada(lector, ficha); },
      [](Escritor& escritor, const FichaAnotada& ficha) { escribir_ficha_anotada(escritor, ficha); });
  probar_ficha<FichaPublica>(
      datos, [](Lector& lector, FichaPublica& ficha) { leer_ficha_publica(lector, ficha); },
      [](Escritor& escritor, const FichaPublica& ficha) { escribir_ficha_publica(escritor, ficha); });
  probar_ficha<FichaFirmada>(
      datos, [](Lector& lector, FichaFirmada& ficha) { leer_ficha_firmada(lector, ficha); },
      [](Escritor& escritor, const FichaFirmada& ficha) { escribir_ficha_firmada(escritor, ficha); });
  Lector lector(datos);
  FichaFirmada firmada;
  leer_ficha_firmada(lector, firmada);
  if (lector.ok()) {
    exigir(!es_ficha_firmada_valida(firmada, firmada.fecha) || es_ficha_publica_aceptable(firmada.publica, ReglasDeEnlace{}));
  }
}

void probar_aceptables(gsl::span<const std::uint8_t> datos) {
  ReglasDeEnlace con_esta_pc;
  con_esta_pc.permitir_esta_pc = true;
  {
    Lector lector(datos);
    FichaAnotada ficha;
    leer_ficha_anotada(lector, ficha);
    if (lector.ok() && lector.terminado()) {
      if (es_ficha_anotada_aceptable(ficha, ReglasDeEnlace{})) {
        exigir(es_ficha_anotada_aceptable(ficha, con_esta_pc));
      }
    }
  }
  {
    Lector lector(datos);
    FichaPublica ficha;
    leer_ficha_publica(lector, ficha);
    if (lector.ok() && lector.terminado()) {
      if (es_ficha_publica_aceptable(ficha, ReglasDeEnlace{})) {
        exigir(es_ficha_publica_aceptable(ficha, con_esta_pc));
      }
    }
  }
}

void probar_armado(gsl::span<const std::uint8_t> datos) {
  if (datos.size() < 2) {
    return;
  }
  const std::size_t trozo = static_cast<std::size_t>(datos[0]) + 1;
  const auto resto = datos.subspan(1);
  ArmadoDeLista armado{ReglasDeEnlace{}};
  bool sigue = true;
  for (std::size_t desde = 0; desde < resto.size() && sigue; desde += trozo) {
    const std::size_t largo = std::min(trozo, resto.size() - desde);
    sigue = armado.agregar(resto.subspan(desde, largo));
    if (armado.completa()) {
      break;
    }
  }
  if (armado.completa()) {
    const std::uint64_t version = armado.version();
    const auto fichas = armado.soltar();
    exigir(fichas.size() <= kMaximoFichas);
    std::set<ventrik::cifrado::Huella::Bytes> huellas;
    for (const FichaPublica& ficha : fichas) {
      exigir(huellas.insert(ficha.huella).second);
      exigir(es_ficha_publica_aceptable(ficha, ReglasDeEnlace{}));
    }
    (void)version;
  }
}

void probar_partir(gsl::span<const std::uint8_t> datos) {
  if (datos.size() < 10) {
    return;
  }
  std::uint64_t version = 0;
  for (std::size_t i = 0; i < 8; ++i) {
    version = (version << 8) | datos[i];
  }
  std::vector<FichaPublica> fichas;
  std::set<ventrik::cifrado::Huella::Bytes> huellas;
  const std::size_t trozo = static_cast<std::size_t>(datos[8]) + 8;
  auto resto = datos.subspan(9);
  while (!resto.empty() && fichas.size() < 64) {
    const std::size_t largo = std::min(trozo, resto.size());
    Lector lector(resto.first(largo));
    FichaPublica ficha;
    leer_ficha_publica(lector, ficha);
    if (lector.ok() && lector.terminado() && es_ficha_publica_aceptable(ficha, ReglasDeEnlace{}) &&
        huellas.insert(ficha.huella).second) {
      fichas.push_back(ficha);
    }
    resto = resto.subspan(largo);
  }
  if (fichas.empty()) {
    return;
  }
  const auto partes = partir_lista(version, fichas);
  exigir(!partes.empty() && partes.size() <= kMaximoPartes);
  ArmadoDeLista armado{ReglasDeEnlace{}};
  for (const DirectorioParteDeLista& parte : partes) {
    exigir(parte.version == version);
    exigir(parte.total == partes.size());
    Escritor escritor;
    escribir(escritor, parte);
    exigir(escritor.ok() && escritor.datos().size() <= kMaximoBytesParte + 64);
    exigir(armado.agregar(escritor.datos()));
  }
  exigir(armado.completa());
  exigir(armado.version() == version);
  exigir(armado.soltar().size() == fichas.size());
}

void probar_config(gsl::span<const std::uint8_t> datos) {
  Lector lector(datos);
  ConfigDeLista config;
  leer_config_de_lista(lector, config);
  if (!lector.ok() || !lector.terminado()) {
    return;
  }
  exigir(config.directorios.size() <= kMaximoDirectoriosAgregados);
  exigir(es_config_de_lista_valida(config));
  Escritor escritor;
  escribir_config_de_lista(escritor, config);
  exigir(escritor.ok());
  exigir(iguales(escritor.datos(), datos));
}

void probar_libreta(gsl::span<const std::uint8_t> datos) {
  LibretaDeNodos libreta;
  if (!datos.empty()) {
    libreta.propia[0] = datos[0];
  }
  Lector lector(datos);
  leer_libreta(lector, libreta);
  exigir(libreta.activos.size() <= kMaximoNodosEnLibreta);
  exigir(libreta.espera.size() <= kMaximoNodosEnEspera);
  if (!lector.ok()) {
    exigir(libreta.activos.empty() && libreta.espera.empty());
    return;
  }
  for (const auto* lista : {&libreta.activos, &libreta.espera}) {
    for (const Nodo& n : *lista) {
      exigir(n.id != libreta.propia);
      std::size_t misma_red = 0;
      for (const auto* otra : {&libreta.activos, &libreta.espera}) {
        misma_red += static_cast<std::size_t>(std::count_if(otra->begin(), otra->end(), [&](const Nodo& m) {
          return red_del_nodo(m.direccion) == red_del_nodo(n.direccion);
        }));
      }
      exigir(misma_red <= kNodosDeUnaRedEnLibreta);
    }
  }
  Escritor escritor;
  escribir_libreta(escritor, libreta);
  exigir(escritor.ok());
  LibretaDeNodos otra;
  otra.propia = libreta.propia;
  Lector de_nuevo(escritor.datos());
  leer_libreta(de_nuevo, otra);
  exigir(de_nuevo.ok());
  exigir(otra.activos.size() == libreta.activos.size() && otra.espera.size() == libreta.espera.size());
}

}

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* datos, std::size_t largo) {
  if (largo == 0) {
    return 0;
  }
  const gsl::span<const std::uint8_t> resto(datos + 1, largo - 1);
  switch (datos[0] % 8) {
    case 0:
      probar_mensajes(resto);
      break;
    case 1:
      probar_permisos();
      probar_fichas_sueltas(resto);
      break;
    case 2:
      probar_aceptables(resto);
      break;
    case 3:
      probar_armado(resto);
      break;
    case 4:
      probar_partir(resto);
      break;
    case 5:
      probar_config(resto);
      break;
    case 6:
      probar_libreta(resto);
      break;
    default:
      probar_mensajes(resto);
      probar_fichas_sueltas(resto);
      break;
  }
  return 0;
}
