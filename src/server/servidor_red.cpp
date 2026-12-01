#include "server/servidor.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <functional>

#include <winsock2.h>

#include "common/protocol/relay.h"
#include "common/protocol/ping_publico.h"
#include "server/consulta.h"

namespace ventrik::servidor {
namespace {
using protocolo::MotivoNegado;
using protocolo::TipoMensaje;

bool con_upnp(const protocolo::ConfigDeRed& config) { return config.upnp && !(config.usar_relay && !config.relays.empty()); }

bool mismos_relays(const std::vector<protocolo::RelayConocido>& a, const std::vector<protocolo::RelayConocido>& b) {
  if (a.size() != b.size()) return false;
  for (std::size_t i = 0; i < a.size(); ++i) {
    if (a[i].nombre != b[i].nombre ||
        a[i].camino.tipo != b[i].camino.tipo ||
        a[i].camino.nombre != b[i].camino.nombre ||
        !(a[i].camino.direccion == b[i].camino.direccion) ||
        a[i].huella != b[i].huella) {
      return false;
    }
  }
  return true;
}
}

Servidor::PrimerByte Servidor::mirar_primer_byte(const red::Socket& socket, const red::Direccion& origen,
                                                 std::vector<std::uint8_t>& juntado) {
  auto s = static_cast<SOCKET>(socket.get());
  std::array<char, protocolo::kBytesPedidoDeComprobacion> buffer{};
  if (juntado.empty()) {
    auto leido = recv(s, buffer.data(), 1, MSG_PEEK);
    if (leido < 0) {
      auto error = WSAGetLastError();
      if (error == WSAEWOULDBLOCK) {
        return PrimerByte::esperar;
      }
      if (error == WSAECONNRESET) {
        return PrimerByte::cerrar;
      }
    }
    if (leido != 1) {
      avisar(Evento::rechazo_cifrado, origen);
      falla(origen);
      return PrimerByte::cerrar;
    }
    auto clase = protocolo::clase_de_saludo(static_cast<std::uint8_t>(static_cast<unsigned char>(buffer[0])));
    if (clase == protocolo::ClaseDeSaludo::tls) {
      return PrimerByte::tls;
    }
    if (clase != protocolo::ClaseDeSaludo::prueba && clase != protocolo::ClaseDeSaludo::comprobacion) {
      avisar(Evento::rechazo_cifrado, origen);
      falla(origen);
      return PrimerByte::cerrar;
    }
  }
  const std::uint8_t primero =
      juntado.empty() ? static_cast<std::uint8_t>(static_cast<unsigned char>(buffer[0])) : juntado.front();
  const std::size_t total =
      primero == protocolo::kSaludoComprobacion ? protocolo::kBytesPedidoDeComprobacion : protocolo::kBytesSaludoBinario;
  auto faltan = static_cast<int>(total - juntado.size());
  auto leido = recv(s, buffer.data(), faltan, 0);
  if (leido < 0 && WSAGetLastError() == WSAEWOULDBLOCK) {
    return PrimerByte::esperar;
  }
  if (leido <= 0) {
    avisar(Evento::rechazo_saludo, origen);
    falla(origen);
    cifrado::borrar(juntado);
    juntado.clear();
    return PrimerByte::cerrar;
  }
  for (int i = 0; i < leido; ++i) {
    juntado.push_back(static_cast<std::uint8_t>(static_cast<unsigned char>(buffer[i])));
  }
  std::fill(buffer.begin(), buffer.end(), 0);
  if (juntado.size() < total) {
    return PrimerByte::esperar;
  }
  if (primero == protocolo::kSaludoComprobacion) {
    const auto ahora = std::chrono::steady_clock::now();
    auto respuesta = respuesta_directorio_.atender(
        juntado, origen, ahora, anotaciones_.activos(ahora),
        [this](gsl::span<const std::uint8_t> datos) { return identidad_.firmante().firmar(datos); });
    if (respuesta) {
      send(s, reinterpret_cast<const char*>(respuesta->data()), static_cast<int>(respuesta->size()), 0);
      avisar(Evento::comprobacion_respondida, origen);
    } else {
      avisar(Evento::rechazo_saludo, origen);
      falla(origen);
    }
    cifrado::borrar(juntado);
    juntado.clear();
    return PrimerByte::cerrar;
  }
  auto saludo = protocolo::leer_saludo(juntado);
  if (saludo && saludo->clase == protocolo::ClaseDeSaludo::prueba) {
    auto respuesta = prueba_.atender_tcp(*saludo, origen, std::chrono::steady_clock::now());
    if (respuesta) {
      send(s, reinterpret_cast<const char*>(respuesta->data()), static_cast<int>(respuesta->size()), 0);
    } else {
      falla(origen);
    }
  } else {
    avisar(Evento::rechazo_saludo, origen);
    falla(origen);
  }
  cifrado::borrar(juntado);
  juntado.clear();
  return PrimerByte::cerrar;
}

const red::Socket& Servidor::udp_para(const red::Direccion& destino) const {
  if (udp_otra_.valido() && red::normalizada(destino).familia != familia_principal_) {
    return udp_otra_;
  }
  return udp_;
}

bool Servidor::abrir_sockets() {
  red::Direccion pedida = red::normalizada(opciones_.escuchar);
  if (opciones_.puerto_de_la_config && config_red_.puerto >= 1024 && config_red_.puerto != red::kPuertoRedLocal) {
    pedida.puerto = config_red_.puerto;
  }
  puerto_ = pedida.puerto;
  const bool en_todas = (pedida.familia == red::Familia::ipv4 && pedida.ipv4 == 0u) ||
                        (pedida.familia == red::Familia::ipv6 &&
                         std::all_of(pedida.ipv6.begin(), pedida.ipv6.end(), [](std::uint8_t b) { return b == 0; }));
  const bool local = (pedida.familia == red::Familia::ipv4 && pedida.ipv4 == 0x7F000001u) ||
                     (pedida.familia == red::Familia::ipv6 && pedida.ipv6.back() == 1 &&
                      std::all_of(pedida.ipv6.begin(), pedida.ipv6.end() - 1, [](std::uint8_t b) { return b == 0; }));
  std::vector<red::Direccion> donde;
  ip_de_placa_.reset();
  if (en_todas && !config_red_.placa.empty()) {
    for (const auto& placa : red::placas()) {
      if (placa.id != config_red_.placa) {
        continue;
      }
      tipo_de_placa_ = placa.tipo;
      bool hay4 = false;
      bool hay6 = false;
      for (const auto& ip : placa.ips) {
        if (ip.red.direccion.familia == red::Familia::ipv4 && !hay4) {
          red::Direccion dir = red::normalizada(ip.red.direccion);
          dir.puerto = pedida.puerto;
          donde.push_back(dir);
          hay4 = true;
          ip_de_placa_ = dir;
        } else if (ip.red.direccion.familia == red::Familia::ipv6 && ip.para_invitar && !hay6) {
          red::Direccion dir = red::normalizada(ip.red.direccion);
          dir.puerto = pedida.puerto;
          donde.push_back(dir);
          hay6 = true;
        }
      }
      break;
    }
    falta_la_placa_ = donde.empty();
  } else if (en_todas) {
    donde.push_back(pedida);
    red::Direccion otra{};
    otra.familia = pedida.familia == red::Familia::ipv4 ? red::Familia::ipv6 : red::Familia::ipv4;
    otra.puerto = pedida.puerto;
    donde.push_back(otra);
  } else if (local) {
    donde.push_back(pedida);
    red::Direccion otra{};
    if (pedida.familia == red::Familia::ipv4) {
      otra.familia = red::Familia::ipv6;
      otra.ipv6.back() = 1;
    } else {
      otra.familia = red::Familia::ipv4;
      otra.ipv4 = 0x7F000001u;
    }
    otra.puerto = pedida.puerto;
    donde.push_back(otra);
  } else {
    donde.push_back(pedida);
  }
  if (donde.empty()) {
    return false;
  }
  puerto_ = red::escuchar_con_udp(donde[0], escucha_, udp_);
  if (puerto_ == 0) {
    return false;
  }
  familia_principal_ = donde[0].familia;
  if (donde.size() > 1u) {
    red::Direccion otra = donde[1];
    otra.puerto = puerto_;
    escucha_otra_ = red::escuchar(otra);
    if (escucha_otra_.valido()) {
      udp_otra_ = red::abrir_udp(otra);
      if (!udp_otra_.valido()) {
        escucha_otra_ = red::Socket();
      }
    }
  }
  return true;
}

bool Servidor::atender_control_udp(gsl::span<const std::uint8_t> datagrama, const red::Direccion& origen) {
  if (datagrama.size() < protocolo::kBytesNumeroDeVoz) {
    return false;
  }
  for (std::size_t i = 0; i < protocolo::kBytesNumeroDeVoz; ++i) {
    if (datagrama[i] != 0) {
      return false;
    }
  }
  if (const auto numero = protocolo::leer_ping_publico(datagrama)) {
    if (tope_ping_.tomar(origen, std::chrono::steady_clock::now())) {
      red::enviar_a(udp_para(origen), origen, protocolo::armar_pong_publico(*numero));
    }
    return true;
  }
  auto control = protocolo::leer_control_udp(datagrama);
  if (!control) {
    return true;
  }
  auto ahora = std::chrono::steady_clock::now();
  if (control->tipo == protocolo::TipoDeControlUdp::prueba) {
    auto respuesta = prueba_.atender_udp(*control, origen, ahora);
    if (respuesta) {
      red::enviar_a(udp_para(origen), origen, *respuesta);
    }
  } else {
    puente_.atender_control(*control, origen, ahora);
  }
  return true;
}

void Servidor::atender_red(Instante ahora) {
  if (red_local_.socket() != nullptr) {
    red_local_.atender([this] { return datos_para_red_local(); }, ahora);
  }
  atender_puente(ahora);
  prueba_.revisar(ahora);
  atender_upnp(ahora);
  atender_lista(ahora);
}

protocolo::PedidoUpnp Servidor::pedido_upnp(protocolo::AccionUpnp accion) const {
  protocolo::PedidoUpnp pedido;
  pedido.accion = accion;
  pedido.puerto = puerto_;
  pedido.descripcion_url = opciones_.upnp_descripcion_url;
  auto limite = std::min(reenvios_upnp_.size(), protocolo::kMaximoReenviosUpnp);
  for (std::size_t i = 0; i < limite; ++i) {
    pedido.viejos.push_back(protocolo::ReenvioDeUpnp{reenvios_upnp_[i].puerto_externo, reenvios_upnp_[i].udp,
                                                     reenvios_upnp_[i].ip_interna});
  }
  return pedido;
}

void Servidor::pedir_upnp() {
  renovar_upnp_ = Instante::max();
  if (!upnp_) {
    return;
  }
  auto accion = con_upnp(config_red_) ? protocolo::AccionUpnp::poner : protocolo::AccionUpnp::quitar;
  if (!upnp_->empezar(pedido_upnp(accion))) {
    renovar_upnp_ = Instante::min();
  } else if (con_upnp(config_red_) && estado_upnp_ != protocolo::EstadoUpnp::abierto) {
    estado_upnp_ = protocolo::EstadoUpnp::abriendo;
  }
}

void Servidor::atender_upnp(Instante ahora) {
  if (!upnp_) {
    return;
  }
  auto respuesta = upnp_->tomar();
  if (respuesta) {
    const bool estaba_pendiente = renovar_upnp_ == Instante::min();
    guardar_upnp(*respuesta);
    estado_upnp_ = con_upnp(config_red_) ? respuesta->estado : protocolo::EstadoUpnp::apagado;
    ip_del_modem_ = respuesta->ip_externa;
    renovar_upnp_ = estaba_pendiente          ? Instante::min()
                    : con_upnp(config_red_)   ? ahora + kRenovarUpnp
                    : reenvios_upnp_.empty()  ? Instante::max()
                                              : ahora + std::chrono::minutes(5);
    avisar_config_de_red();
  }
  if (ahora >= renovar_upnp_) {
    pedir_upnp();
  }
}

void Servidor::guardar_upnp(const protocolo::RespuestaUpnp& respuesta) {
  for (const auto& quitado : respuesta.quitados) {
    auto fin = std::remove_if(reenvios_upnp_.begin(), reenvios_upnp_.end(),
                              [&quitado](const ReenvioUpnp& reenvio) {
                                return reenvio.puerto_externo == quitado.puerto && reenvio.udp == quitado.udp;
                              });
    reenvios_upnp_.erase(fin, reenvios_upnp_.end());
  }
  std::vector<ReenvioUpnp> puestos;
  for (const auto& puesto : respuesta.puestos) {
    std::uint64_t vence = puesto.segundos == 0 ? 0 : ahora_ms() + puesto.segundos * 1000ull;
    ReenvioUpnp nuevo{puesto.puerto, puesto.udp, respuesta.ip_interna, puesto.puerto, vence};
    auto fin = std::remove_if(reenvios_upnp_.begin(), reenvios_upnp_.end(),
                              [&puesto](const ReenvioUpnp& reenvio) {
                                return reenvio.puerto_externo == puesto.puerto && reenvio.udp == puesto.udp;
                              });
    reenvios_upnp_.erase(fin, reenvios_upnp_.end());
    reenvios_upnp_.push_back(nuevo);
    puestos.push_back(nuevo);
  }
  if (!respuesta.quitados.empty() || !puestos.empty()) {
    base_.pedir([quitados = respuesta.quitados, puestos = std::move(puestos)](Base& base) {
      for (const auto& quitado : quitados) {
        base.quitar_reenvio_upnp(quitado.puerto, quitado.udp);
      }
      for (const auto& puesto : puestos) {
        base.anotar_reenvio_upnp(puesto);
      }
      return std::function<void()>();
    });
  }
}

std::vector<red::Direccion> Servidor::direcciones_de_relays() const {
  std::vector<red::Direccion> direcciones;
  for (const auto& relay : config_red_.relays) {
    if (relay.camino.tipo != protocolo::TipoDeCamino::nombre) {
      direcciones.push_back(relay.camino.direccion);
    }
  }
  return direcciones;
}

void Servidor::cambiar_config_de_red(Conexion& conexion, const protocolo::Marco& marco) {
  const auto pedido = protocolo::leer_mensaje<protocolo::CambiarConfigDeRed>(marco.cuerpo);
  if (!pedido) {
    error_de_protocolo(conexion);
    return;
  }
  const auto quien = permiso_para_configurar(conexion, TipoMensaje::cambiar_config_de_red);
  if (!quien) {
    return;
  }
  const std::uint32_t id = *quien;
  const protocolo::ConfigDeRed config = pedido->config;
  const bool pedido_aceptado = base_.pedir([this, id, config](Base& base) -> std::function<void()> {
    const bool hecho = base.guardar_config_de_red(config);
    return [this, id, config, hecho] {
      if (!hecho) {
        avisar(Evento::error_base, red::Direccion{});
        if (Conexion* conectada = buscar_conectada(id)) {
          negar(*conectada, TipoMensaje::cambiar_config_de_red, MotivoNegado::lleno);
        }
        return;
      }
      const protocolo::ConfigDeRed vieja = config_red_;
      config_red_ = config;
      if (vieja.aparecer_en_red_local != config.aparecer_en_red_local) {
        red_local_.abrir(config_red_);
      }
      if (vieja.usar_relay != config.usar_relay || !mismos_relays(vieja.relays, config.relays)) {
        puente_.iniciar(config_red_, identidad_,
                        [this](const red::Direccion& destino, gsl::span<const std::uint8_t> datos) {
                          return red::enviar_a(udp_para(destino), destino, datos);
                        },
                        std::chrono::steady_clock::now());
      }
      if (con_upnp(vieja) != con_upnp(config_red_)) {
        pedir_upnp();
      }
      revisar_lista_ = {};
      avisar_config_de_red();
    };
  });
  if (!pedido_aceptado) {
    negar(conexion, TipoMensaje::cambiar_config_de_red, MotivoNegado::lleno);
  }
}
}
