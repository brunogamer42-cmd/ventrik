#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include <gsl/gsl>

#include "client/red_local.h"
#include "common/protocol/bytes.h"
#include "common/protocol/relay.h"
#include "common/red/red.h"
#include "server/red_local.h"

using ventrik::protocolo::Lector;
namespace cifrado = ventrik::cifrado;
namespace cliente = ventrik::cliente;
namespace protocolo = ventrik::protocolo;
namespace red = ventrik::red;
namespace servidor = ventrik::servidor;

namespace {

void exigir(bool condicion) {
  if (!condicion) {
    std::abort();
  }
}

template <typename Destino>
void tomar(Lector& lector, Destino& destino) {
  const auto bytes = lector.leer_bytes(destino.size());
  std::copy(bytes.begin(), bytes.end(), destino.begin());
}

red::Direccion direccion_de(Lector& lector) {
  red::Direccion direccion;
  const std::uint8_t forma = lector.leer_u8();
  direccion.puerto = lector.leer_u16();
  if ((forma & 1) != 0) {
    direccion.familia = red::Familia::ipv6;
    tomar(lector, direccion.ipv6);
    direccion.zona = forma >> 4;
  } else {
    direccion.ipv4 = lector.leer_u32();
    if ((forma & 2) != 0) {
      direccion.ipv4 = 0xC0A80000u | (direccion.ipv4 & 0xFFFFu);
    }
  }
  return direccion;
}

void probar_servidor(gsl::span<const std::uint8_t> datos) {
  Lector lector(datos);
  const red::Direccion origen = direccion_de(lector);
  const auto mensaje = lector.leer_bytes(lector.restante());
  const auto pregunta = servidor::pregunta_de_red_local(mensaje, origen);
  if (!pregunta) {
    return;
  }
  exigir(origen.puerto != 0 && red::es_de_red_local(origen));
  servidor::DatosParaRedLocal propios;
  propios.huella.fill(7);
  propios.puerto = 7700;
  propios.personas = 3;
  propios.tope = 32;
  propios.con_contrasena = true;
  propios.nombre = "Casa de Juan";
  const auto respuesta = servidor::respuesta_de_red_local(*pregunta, propios);
  exigir(!respuesta.empty() && respuesta.size() <= protocolo::kBytesPreguntaRedLocal);
  const auto leida = protocolo::leer_respuesta(respuesta);
  exigir(leida && leida->numero == pregunta->numero && leida->nombre == propios.nombre &&
         leida->huella == propios.huella && leida->puerto == propios.puerto);
  propios.nombre = std::string(300, 'a');
  exigir(servidor::respuesta_de_red_local(*pregunta, propios).size() <= protocolo::kBytesPreguntaRedLocal);
}

void probar_programa(gsl::span<const std::uint8_t> datos) {
  Lector lector(datos);
  const red::Direccion origen = direccion_de(lector);
  cliente::NumeroDeBusqueda numero{};
  tomar(lector, numero);
  const std::uint32_t ping = lector.leer_u8();
  const auto mensaje = lector.leer_bytes(lector.restante());
  const auto encontrado = cliente::interpretar(mensaje, origen, numero, ping);
  if (!encontrado) {
    return;
  }
  const auto respuesta = protocolo::leer_respuesta(mensaje);
  exigir(respuesta && respuesta->numero == numero);
  exigir(red::es_de_red_local(encontrado->direccion) && encontrado->huella.has_value());
  exigir(encontrado->direccion.puerto == respuesta->puerto && encontrado->ping_ms == ping);
}

void probar_lista(gsl::span<const std::uint8_t> datos) {
  const std::array<const char*, 5> nombres{"", "Casa", "casa", "Otro", "Nuevo"};
  std::vector<cliente::ServidorGuardado> guardados(2);
  guardados[0].direccion = red::Direccion{0xC0A80100u, 7700};
  guardados[0].huella.fill(1);
  guardados[0].nombre = "Casa";
  guardados[1].direccion = red::Direccion{0xC0A80102u, 7701};
  guardados[1].huella.fill(2);
  guardados[1].nombre = "Otro";
  Lector lector(datos);
  std::vector<cliente::Encontrado> lista;
  while (lector.restante() > 0 && lector.ok()) {
    const std::uint8_t op = lector.leer_u8();
    const std::uint8_t extra = lector.leer_u8();
    cliente::Encontrado nuevo;
    nuevo.direccion = red::Direccion{0xC0A80100u | (op & 7u), static_cast<std::uint16_t>(7700 + (op >> 3) % 4)};
    if (const std::uint8_t huella = (op >> 5) % 4) {
      nuevo.huella = cifrado::Huella::Bytes{};
      nuevo.huella->fill(huella);
    }
    nuevo.nombre = nombres[extra % nombres.size()];
    nuevo.personas = extra;
    cliente::sumar(lista, std::move(nuevo));
    exigir(lista.size() <= cliente::kMaximoEncontrados);
    if (extra >= 0xC0) {
      cliente::marcar(lista, guardados);
    }
  }
  cliente::marcar(lista, guardados);
  for (std::size_t i = 0; i < lista.size(); ++i) {
    const auto& uno = lista[i];
    exigir(!uno.parece_falso || uno.huella.has_value());
    exigir(!uno.nombre_repetido || (uno.huella.has_value() && !uno.nombre.empty()));
    for (std::size_t j = i + 1; j < lista.size(); ++j) {
      const auto& otro = lista[j];
      exigir(!(uno.direccion == otro.direccion) || (uno.huella && otro.huella && *uno.huella != *otro.huella));
    }
  }
}

void probar_direcciones(gsl::span<const std::uint8_t> datos) {
  Lector lector(datos);
  std::vector<red::Placa> placas;
  while (lector.restante() > 0 && lector.ok() && placas.size() < 4) {
    red::Placa placa;
    const std::uint8_t cuantas = lector.leer_u8() % 4;
    for (std::uint8_t i = 0; i < cuantas; ++i) {
      red::IpDePlaca ip;
      ip.red.direccion = direccion_de(lector);
      ip.red.prefijo = static_cast<std::uint8_t>(lector.leer_u8() % 40);
      placa.ips.push_back(ip);
    }
    placas.push_back(std::move(placa));
  }
  const auto destinos = cliente::destinos_de_busqueda(placas, red::kPuertoRedLocal);
  exigir(!destinos.empty() && destinos.size() <= cliente::kMaximoDestinosDeBusqueda);
  exigir(destinos[0] == (red::Direccion{0xFFFFFFFFu, red::kPuertoRedLocal}));
  for (std::size_t i = 0; i < destinos.size(); ++i) {
    exigir(destinos[i].familia == red::Familia::ipv4 && destinos[i].puerto == red::kPuertoRedLocal);
    exigir(std::count(destinos.begin(), destinos.end(), destinos[i]) == 1);
  }
  const auto ips = cliente::direcciones_por_puerto(placas);
  exigir(ips.size() <= cliente::kMaximoIpsPorPuerto);
  std::set<std::uint32_t> vistas;
  for (const auto& ip : ips) {
    exigir(ip.familia == red::Familia::ipv4 && red::es_de_red_local(ip) && ip.puerto == 0);
    exigir(vistas.insert(ip.ipv4).second);
  }
}

}

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* datos, std::size_t largo) {
  if (largo == 0) {
    return 0;
  }
  const gsl::span<const std::uint8_t> resto(datos + 1, largo - 1);
  switch (datos[0] % 4) {
    case 0:
      probar_servidor(resto);
      break;
    case 1:
      probar_programa(resto);
      break;
    case 2:
      probar_lista(resto);
      break;
    default:
      probar_direcciones(resto);
      break;
  }
  return 0;
}
