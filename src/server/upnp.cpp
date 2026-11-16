#include "server/upnp.h"

#include <array>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <winsock2.h>
#include <windows.h>
#include <iphlpapi.h>

#include <miniupnpc.h>
#include <upnpcommands.h>
#include <upnperrors.h>

#include "common/antivirus/caja.h"
#include "common/archivos.h"
#include "common/cifrado/secreto.h"
#include "common/protocol/caminos.h"
#include "common/red/red.h"

namespace ventrik::servidor {

std::optional<std::string> host_del_modem(std::string_view url) {
  if (url.size() > protocolo::kMaximoBytesUrlUpnp) {
    return std::nullopt;
  }
  constexpr std::string_view kPrefijo = "http://";
  if (url.size() < kPrefijo.size() || url.substr(0, kPrefijo.size()) != kPrefijo) {
    return std::nullopt;
  }
  const std::string_view resto = url.substr(kPrefijo.size());
  const std::size_t fin_host = resto.find_first_of(":/");
  if (fin_host == std::string_view::npos) {
    return std::nullopt;
  }
  const std::string_view host = resto.substr(0, fin_host);
  if (host.empty() || host.find_first_not_of("0123456789.") != std::string_view::npos) {
    return std::nullopt;
  }
  const std::optional<red::Direccion> direccion = red::leer_direccion(host);
  if (!direccion.has_value() || direccion->familia != red::Familia::ipv4) {
    return std::nullopt;
  }
  const std::string_view despues = resto.substr(fin_host);
  if (despues.front() == ':') {
    const std::size_t fin_puerto = despues.find('/');
    if (fin_puerto == std::string_view::npos) {
      return std::nullopt;
    }
    const std::string_view puerto_texto = despues.substr(1, fin_puerto - 1);
    if (puerto_texto.empty() || puerto_texto.size() > 5u) {
      return std::nullopt;
    }
    std::uint32_t puerto = 0;
    for (const char cifra : puerto_texto) {
      if (cifra < '0' || cifra > '9') {
        return std::nullopt;
      }
      puerto = puerto * 10u + static_cast<std::uint32_t>(cifra - '0');
    }
    if (puerto < 1u || puerto > 65535u) {
      return std::nullopt;
    }
  }
  const std::uint32_t ip = direccion->ipv4;
  const bool privada =
      (ip >> 24) == 10u || (ip >> 20) == 0xAC1u || (ip >> 16) == 0xC0A8u || (ip >> 24) == 127u;
  if (!privada) {
    return std::nullopt;
  }
  return std::string(host);
}

std::optional<std::string> host_del_modem_hallado(std::string_view url, std::uint32_t puerta) {
  const std::optional<std::string> host = host_del_modem(url);
  if (!host.has_value()) {
    return std::nullopt;
  }
  const std::optional<red::Direccion> direccion = red::leer_direccion(*host);
  if (!direccion.has_value() || direccion->familia != red::Familia::ipv4) {
    return std::nullopt;
  }
  const std::uint32_t ip = direccion->ipv4;
  if ((ip >> 24) == 127u) {
    return std::nullopt;
  }
  if (puerta != 0 && ip != puerta) {
    return std::nullopt;
  }
  return host;
}

namespace {

struct Modem {
  UPNPUrls urls{};
  IGDdatas datos{};
  std::array<char, 64> lan{};
  Modem() = default;
  Modem(const Modem&) = delete;
  Modem& operator=(const Modem&) = delete;
  ~Modem() { FreeUPNPUrls(&urls); }
};

struct BorrarLista {
  void operator()(UPNPDev* lista) const { freeUPNPDevlist(lista); }
};

struct Entrada {
  int codigo = 0;
  std::string cliente;
  std::string interno;
  std::string descripcion;
};

std::uint32_t puerta_de_enlace() {
  MIB_IPFORWARDROW fila{};
  const DWORD resultado = GetBestRoute(htonl(0x08080808u), 0, &fila);
  if (resultado != NO_ERROR) {
    return 0;
  }
  return ntohl(fila.dwForwardNextHop);
}

std::unique_ptr<Modem> modem_en(const char* url, std::optional<std::uint32_t> puerta) {
  if (url == nullptr) { return nullptr; }
  const std::string_view vista_url(url);
  const std::optional<std::string> host = puerta.has_value() ? host_del_modem_hallado(vista_url, *puerta) : host_del_modem(vista_url);
  if (!host.has_value()) { return nullptr; }
  std::unique_ptr<Modem> m = std::make_unique<Modem>();
  if (UPNP_GetIGDFromUrl(url, &m->urls, &m->datos, m->lan.data(), static_cast<int>(m->lan.size())) != 1) { return nullptr; }
  if (m->urls.controlURL == nullptr || m->datos.first.servicetype[0] == '\0') { return nullptr; }
  const std::string_view vista_control(m->urls.controlURL);
  const std::optional<std::string> host_control = puerta.has_value() ? host_del_modem_hallado(vista_control, *puerta) : host_del_modem(vista_control);
  if (!host_control.has_value() || *host_control != *host) { return nullptr; }
  return m;
}

std::unique_ptr<Modem> buscar_modem(const std::string& descripcion_url) {
  if (!descripcion_url.empty()) { return modem_en(descripcion_url.c_str(), std::nullopt); }
  const std::uint32_t puerta = puerta_de_enlace();
  int error = 0;
  std::unique_ptr<UPNPDev, BorrarLista> lista(upnpDiscover(2000, nullptr, nullptr, UPNP_LOCAL_PORT_ANY, 0, 2, &error));
  std::size_t probados = 0;
  for (UPNPDev* equipo = lista.get(); equipo != nullptr && probados < kMaximoModemsUpnp; equipo = equipo->pNext) {
    ++probados;
    std::unique_ptr<Modem> m = modem_en(equipo->descURL, puerta);
    if (m) { return m; }
  }
  return nullptr;
}

Entrada entrada_de(const Modem& m, std::uint16_t puerto, bool udp) {
  const std::string externo = std::to_string(puerto);
  std::array<char, 16> cliente{}, duracion{};
  std::array<char, 6> interno{};
  std::array<char, 80> descripcion{};
  std::array<char, 4> activo{};
  Entrada e;
  e.codigo = UPNP_GetSpecificPortMappingEntry(m.urls.controlURL, m.datos.first.servicetype, externo.c_str(), udp ? "UDP" : "TCP", nullptr, cliente.data(), interno.data(), descripcion.data(), activo.data(), duracion.data());
  e.cliente = cliente.data();
  e.interno = interno.data();
  e.descripcion = descripcion.data();
  return e;
}

bool nuestra(const Entrada& e, const std::string& ip) {
  return e.codigo == 0 && e.cliente == ip && e.descripcion == kDescripcionUpnp;
}

}

protocolo::RespuestaUpnp trabajar_upnp(const protocolo::PedidoUpnp& pedido) {
  protocolo::RespuestaUpnp respuesta;
  if (pedido.puerto == 0 || pedido.puerto == red::kPuertoRedLocal) { return respuesta; }
  std::unique_ptr<Modem> m = buscar_modem(pedido.descripcion_url);
  if (!m) { respuesta.estado = protocolo::EstadoUpnp::sin_modem; return respuesta; }
  const std::string ip = m->lan.data();
  if (!pedido.ip_interna.empty() && pedido.ip_interna != ip) {
    respuesta.estado = protocolo::EstadoUpnp::fallo;
    return respuesta;
  }
  respuesta.ip_interna = ip;
  const std::string externo = std::to_string(pedido.puerto);
  auto quitar = [&](std::uint16_t p, bool udp, const std::string& quien) {
    const Entrada e = entrada_de(*m, p, udp);
    if (e.codigo == 714 || e.codigo == 713) { return true; }
    if (e.codigo != 0) { return false; }
    if (!nuestra(e, quien)) { return true; }
    const std::string texto = std::to_string(p);
    const int borrado = UPNP_DeletePortMapping(m->urls.controlURL, m->datos.first.servicetype, texto.c_str(), udp ? "UDP" : "TCP", nullptr);
    return borrado == 0 || borrado == 714;
  };
  for (const protocolo::ReenvioDeUpnp& viejo : pedido.viejos) {
    if (pedido.accion == protocolo::AccionUpnp::poner && viejo.puerto == pedido.puerto && viejo.ip_interna == ip) { continue; }
    if (quitar(viejo.puerto, viejo.udp, viejo.ip_interna)) { respuesta.quitados.push_back(viejo); }
  }
  if (pedido.accion == protocolo::AccionUpnp::quitar) {
    quitar(pedido.puerto, false, ip);
    quitar(pedido.puerto, true, ip);
    respuesta.estado = protocolo::EstadoUpnp::apagado;
    return respuesta;
  }
  auto revisar = [&](bool udp) {
    const Entrada e = entrada_de(*m, pedido.puerto, udp);
    if (e.codigo == 714 || e.codigo == 713) { return 1; }
    if (e.codigo != 0) { return -1; }
    if (nuestra(e, ip)) { return 1; }
    return (e.cliente == ip && e.interno == externo) ? 0 : -2;
  };
  const int tcp_modo = revisar(false);
  if (tcp_modo < 0) { respuesta.estado = (tcp_modo == -1) ? protocolo::EstadoUpnp::fallo : protocolo::EstadoUpnp::ocupado_por_otro; return respuesta; }
  const int udp_modo = revisar(true);
  if (udp_modo < 0) { respuesta.estado = (udp_modo == -1) ? protocolo::EstadoUpnp::fallo : protocolo::EstadoUpnp::ocupado_por_otro; return respuesta; }
  for (int i = 0; i < 2; ++i) {
    const bool es_udp = (i == 1);
    if ((es_udp ? udp_modo : tcp_modo) != 1) { continue; }
    std::uint32_t segundos = pedido.segundos;
    const char* proto = es_udp ? "UDP" : "TCP";
    int resultado = UPNP_AddPortMapping(m->urls.controlURL, m->datos.first.servicetype, externo.c_str(), externo.c_str(), ip.c_str(), kDescripcionUpnp, proto, nullptr, std::to_string(segundos).c_str());
    if (resultado == 725 && pedido.segundos != protocolo::kSegundosProbarPuerto) {
      segundos = 0;
      resultado = UPNP_AddPortMapping(m->urls.controlURL, m->datos.first.servicetype, externo.c_str(), externo.c_str(), ip.c_str(), kDescripcionUpnp, proto, nullptr, "0");
    }
    if (resultado == 718) {
      for (const protocolo::PuestoDeUpnp& puesto : respuesta.puestos) {
        UPNP_DeletePortMapping(m->urls.controlURL, m->datos.first.servicetype, externo.c_str(), puesto.udp ? "UDP" : "TCP", nullptr);
      }
      respuesta.puestos.clear();
      respuesta.estado = protocolo::EstadoUpnp::ocupado_por_otro;
      return respuesta;
    }
    if (resultado != 0) {
      for (const protocolo::PuestoDeUpnp& puesto : respuesta.puestos) {
        UPNP_DeletePortMapping(m->urls.controlURL, m->datos.first.servicetype, externo.c_str(), puesto.udp ? "UDP" : "TCP", nullptr);
      }
      respuesta.puestos.clear();
      respuesta.estado = protocolo::EstadoUpnp::fallo;
      return respuesta;
    }
    respuesta.puestos.push_back({pedido.puerto, es_udp, segundos});
  }
  respuesta.estado = protocolo::EstadoUpnp::abierto;
  std::array<char, 16> externa{};
  if (UPNP_GetExternalIPAddress(m->urls.controlURL, m->datos.first.servicetype, externa.data()) == 0) {
    std::optional<red::Direccion> direccion = red::leer_direccion(externa.data());
    if (direccion.has_value() && direccion->familia == red::Familia::ipv4) {
      direccion->puerto = pedido.puerto;
      if (protocolo::es_direccion_aceptable(*direccion, protocolo::ReglasDeEnlace{})) {
        respuesta.ip_externa = direccion;
      }
    }
  }
  return respuesta;
}

int atender_pedido_upnp(gsl::span<const std::uint8_t> entrada) {
  const red::Inicio red;
  const auto pedido = protocolo::leer_pedido_upnp(entrada);
  if (!pedido.has_value()) {
    return static_cast<int>(protocolo::SalidaServidor::uso);
  }
  const auto bytes = protocolo::armar_respuesta_upnp(trabajar_upnp(*pedido));
  if (bytes.empty()) {
    return static_cast<int>(protocolo::SalidaServidor::error);
  }
  const HANDLE salida = GetStdHandle(STD_OUTPUT_HANDLE);
  std::size_t enviado = 0;
  while (enviado < bytes.size()) {
    DWORD escrito = 0;
    const DWORD pedazo = static_cast<DWORD>(bytes.size() - enviado);
    if (!WriteFile(salida, bytes.data() + enviado, pedazo, &escrito, nullptr) || escrito == 0) {
      return static_cast<int>(protocolo::SalidaServidor::error);
    }
    enviado += escrito;
  }
  return static_cast<int>(protocolo::SalidaServidor::bien);
}

std::optional<protocolo::RespuestaUpnp> upnp_en_la_caja(const protocolo::PedidoUpnp& pedido,
                                                        const std::wstring& programa,
                                                        const std::wstring& carpeta,
                                                        std::chrono::milliseconds tiempo,
                                                        const std::atomic<bool>* cancelar) {
  const std::wstring lugar = carpeta + L"\\upnp";
  if (!crear_carpetas(lugar)) {
    return std::nullopt;
  }
  const auto bytes = protocolo::armar_pedido_upnp(pedido);
  if (bytes.empty()) {
    return std::nullopt;
  }
  antivirus::PedidoDeCaja caja;
  caja.programa = programa;
  caja.argumentos = {L"--upnp"};
  caja.carpeta_de_trabajo = lugar;
  caja.carpeta_escribible = lugar;
  caja.techo_de_memoria = kMemoriaUpnp;
  caja.tiempo_maximo = tiempo;
  caja.con_internet = false;
  caja.entrada = cifrado::copiar(bytes);
  caja.maximo_salida = 4096;
  caja.maximo_errores = 4096;
  const auto resultado = antivirus::correr_en_caja(caja, cancelar);
  if (resultado.fin != antivirus::FinDeCaja::termino || resultado.codigo != 0) {
    return std::nullopt;
  }
  const std::string& salida = resultado.salida;
  return protocolo::leer_respuesta_upnp(gsl::span<const std::uint8_t>(
      reinterpret_cast<const std::uint8_t*>(salida.data()), salida.size()));
}

TrabajoUpnp::TrabajoUpnp(std::wstring programa, std::wstring carpeta)
    : programa_(std::move(programa)), carpeta_(std::move(carpeta)) {}

TrabajoUpnp::~TrabajoUpnp() {
  cancelar_ = true;
  esperar_hilo();
}

void TrabajoUpnp::esperar_hilo() {
  if (hilo_.joinable()) {
    hilo_.join();
  }
}

bool TrabajoUpnp::empezar(const protocolo::PedidoUpnp& pedido) {
  if (hilo_.joinable()) {
    return false;
  }
  listo_ = false;
  hilo_ = std::thread([this, pedido] {
    resultado_ = upnp_en_la_caja(pedido, programa_, carpeta_, kTiempoUpnp, &cancelar_)
                     .value_or(protocolo::RespuestaUpnp{});
    listo_ = true;
  });
  return true;
}

bool TrabajoUpnp::trabajando() const {
  return hilo_.joinable() && !listo_;
}

std::optional<protocolo::RespuestaUpnp> TrabajoUpnp::tomar() {
  if (!hilo_.joinable() || !listo_) {
    return std::nullopt;
  }
  esperar_hilo();
  return std::move(resultado_);
}

std::optional<protocolo::RespuestaUpnp> TrabajoUpnp::hacer_ya(const protocolo::PedidoUpnp& pedido) {
  cancelar_ = true;
  esperar_hilo();
  cancelar_ = false;
  listo_ = false;
  return upnp_en_la_caja(pedido, programa_, carpeta_, kTiempoQuitarUpnp, &cancelar_);
}

}
