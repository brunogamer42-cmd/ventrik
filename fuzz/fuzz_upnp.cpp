#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>
#include <string_view>
#include <vector>

#include <gsl/gsl>
#include <miniupnpc.h>
#include <portlistingparse.h>
#include <upnpreplyparse.h>

#include "common/protocol/hostear.h"
#include "common/red/red.h"
#include "server/upnp.h"

namespace {

using namespace ventrik;

void exigir(bool condicion) {
  if (!condicion) {
    std::abort();
  }
}

template <typename T, typename Armar, typename Leer>
void ida_y_vuelta(const T& leido, Armar armar, Leer leer) {
  const auto bytes = armar(leido);
  const auto otra = leer(bytes);
  exigir(otra.has_value());
  exigir(armar(*otra) == bytes);
}

bool reenvios_validos(const std::vector<protocolo::ReenvioDeUpnp>& reenvios) {
  return reenvios.size() <= protocolo::kMaximoReenviosUpnp &&
         std::all_of(reenvios.begin(), reenvios.end(),
                     [](const auto& r) { return r.ip_interna.size() <= protocolo::kMaximoBytesIpUpnp; });
}

void probar_pedido(gsl::span<const std::uint8_t> datos) {
  const auto pedido = protocolo::leer_pedido_upnp(datos);
  if (!pedido) {
    return;
  }
  exigir(pedido->accion == protocolo::AccionUpnp::poner || pedido->accion == protocolo::AccionUpnp::quitar);
  exigir(pedido->segundos <= protocolo::kMaximoSegundosUpnp);
  exigir(pedido->ip_interna.size() <= protocolo::kMaximoBytesIpUpnp && reenvios_validos(pedido->viejos));
  exigir(pedido->descripcion_url.size() <= protocolo::kMaximoBytesUrlUpnp);
  ida_y_vuelta(*pedido, protocolo::armar_pedido_upnp, protocolo::leer_pedido_upnp);
}

void probar_respuesta(gsl::span<const std::uint8_t> datos) {
  const auto respuesta = protocolo::leer_respuesta_upnp(datos);
  if (!respuesta) {
    return;
  }
  exigir(respuesta->estado <= protocolo::kUltimoEstadoUpnp);
  exigir(respuesta->ip_interna.size() <= protocolo::kMaximoBytesIpUpnp && reenvios_validos(respuesta->quitados));
  exigir(respuesta->puestos.size() <= protocolo::kMaximoPuestosUpnp);
  ida_y_vuelta(*respuesta, protocolo::armar_respuesta_upnp, protocolo::leer_respuesta_upnp);
}

void probar_pedido_de_puerto(gsl::span<const std::uint8_t> datos) {
  const auto pedido = protocolo::leer_probar_puerto(datos);
  if (!pedido) {
    return;
  }
  exigir(pedido->relays.size() <= protocolo::kMaximoRelaysAProbar);
  exigir(pedido->descripcion_url.size() <= protocolo::kMaximoBytesUrlUpnp);
  ida_y_vuelta(*pedido, protocolo::armar_probar_puerto, protocolo::leer_probar_puerto);
}

void probar_host(std::string_view url) {
  const auto host = servidor::host_del_modem(url);
  if (!host) {
    return;
  }
  exigir(!host->empty() && host->size() <= 15);
  exigir(std::all_of(host->begin(), host->end(), [](char c) { return (c >= '0' && c <= '9') || c == '.'; }));
  exigir(red::leer_direccion(*host).has_value());
  exigir(url.substr(0, 7) == "http://" && url.substr(7, host->size()) == *host);
}

void probar_descripcion(std::string_view texto) {
  if (texto.empty() || texto.back() == '<') {
    return;
  }
  const std::vector<char> copia(texto.begin(), texto.end());
  IGDdatas datos{};
  parserootdesc(copia.data(), gsl::narrow<int>(copia.size()), &datos);
  for (const char* campo : {datos.urlbase, datos.presentationurl, datos.first.controlurl, datos.first.servicetype,
                            datos.second.controlurl, datos.CIF.controlurl, datos.IPv6FC.controlurl}) {
    exigir(std::memchr(campo, 0, MINIUPNPC_URL_MAXSIZE) != nullptr);
  }
}

void probar_respuesta_soap(std::string_view texto) {
  if (texto.empty() || texto.back() == '<') {
    return;
  }
  const std::vector<char> copia(texto.begin(), texto.end());
  NameValueParserData datos{};
  ParseNameValue(copia.data(), gsl::narrow<int>(copia.size()), &datos);
  GetValueFromNameValueList(&datos, "NewExternalIPAddress");
  ClearNameValueList(&datos);
}

void probar_lista(std::string_view texto) {
  if (texto.empty() || texto.back() == '<') {
    return;
  }
  const std::vector<char> copia(texto.begin(), texto.end());
  PortMappingParserData datos{};
  ParsePortListing(copia.data(), gsl::narrow<int>(copia.size()), &datos);
  FreePortListing(&datos);
}

}

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* datos, std::size_t largo) {
  if (largo == 0) {
    return 0;
  }
  const gsl::span<const std::uint8_t> resto(datos + 1, largo - 1);
  const std::string_view texto(reinterpret_cast<const char*>(resto.data()), resto.size());
  switch (datos[0] % 7) {
    case 0:
      probar_pedido(resto);
      break;
    case 1:
      probar_respuesta(resto);
      break;
    case 2:
      probar_pedido_de_puerto(resto);
      break;
    case 3:
      probar_host(texto);
      break;
    case 4:
      probar_descripcion(texto);
      break;
    case 5:
      probar_respuesta_soap(texto);
      break;
    default:
      probar_lista(texto);
      break;
  }
  return 0;
}
