#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <gsl/gsl>

#include "common/cifrado/huella.h"
#include "common/cifrado/secreto.h"
#include "common/niveles.h"
#include "common/protocol/directorio_config.h"
#include "common/protocol/pedidos.h"

namespace ventrik::protocolo {
constexpr std::size_t kMaximoContrasenaDeArranque = 1024;
constexpr std::size_t kMaximoEntradaPorCano = 16384;
constexpr std::size_t kMaximoDatosPublicos = 256;
constexpr std::size_t kMaximoLetrasCarpetaDeArchivos = 180;
constexpr wchar_t kArchivoPublico[] = L"\\publico.dat";
constexpr wchar_t kArchivoExportada[] = L"\\exportada.dat";
constexpr wchar_t kArchivoRegistro[] = L"\\registro.txt";
constexpr wchar_t kArchivoCandado[] = L"\\servidor.lock";

enum class SalidaServidor : int {
  bien = 0,
  error = 1,
  uso = 2,
  arranque = 3,
  andando = 4,
  datos_rotos = 5,
  carpeta_ocupada = 6,
  contrasena = 7
};

struct PrimeraInvitacion {
  ~PrimeraInvitacion() {
    cifrado::borrar(secreto);
    cifrado::borrar(codigo);
  }
  SecretoInvitacion secreto{};
  CodigoCorto codigo{};
  OpcionesDeInvitacion opciones;
};

struct ServidorNuevo {
  std::string nombre;
  ventrik::Seguridad seguridad;
  std::array<std::uint8_t, kBytesClavePublica> dueno{};
  std::string nombre_dueno;
  cifrado::Secreto contrasena;
  cifrado::Secreto arranque;
  ConfigDeArchivos archivos;
  std::string carpeta_archivos;
  ConfigDeRed red;
  ConfigDeLista lista;
  std::optional<PrimeraInvitacion> invitacion;
};

struct EntradaPorCano {
  cifrado::Secreto arranque;
  cifrado::Secreto contrasena;
};

struct DatosPublicos {
  cifrado::Huella::Bytes huella{};
  std::uint16_t puerto = 0;
  std::string nombre;
};

enum class AccionUpnp : std::uint8_t { poner = 1, quitar = 2 };
constexpr std::size_t kMaximoReenviosUpnp = 64;
constexpr std::size_t kMaximoPuestosUpnp = 2;
constexpr std::size_t kMaximoBytesIpUpnp = 64;
constexpr std::size_t kMaximoBytesUrlUpnp = 512;
constexpr std::size_t kMaximoRelaysAProbar = 8;
constexpr std::uint32_t kSegundosUpnp = 3600;
constexpr std::uint32_t kMaximoSegundosUpnp = 604800;
constexpr std::uint32_t kSegundosProbarPuerto = 120;

struct ReenvioDeUpnp {
  std::uint16_t puerto = 0;
  bool udp = false;
  std::string ip_interna;
};

struct PedidoUpnp {
  AccionUpnp accion = AccionUpnp::poner;
  std::uint16_t puerto = 0;
  std::uint32_t segundos = kSegundosUpnp;
  std::string ip_interna;
  std::vector<ReenvioDeUpnp> viejos;
  std::string descripcion_url;
};

struct PuestoDeUpnp {
  std::uint16_t puerto = 0;
  bool udp = false;
  std::uint32_t segundos = 0;
};

struct RespuestaUpnp {
  EstadoUpnp estado = EstadoUpnp::fallo;
  std::optional<red::Direccion> ip_externa;
  std::string ip_interna;
  std::vector<PuestoDeUpnp> puestos;
  std::vector<ReenvioDeUpnp> quitados;
};

struct PedidoProbarPuerto {
  ~PedidoProbarPuerto() { cifrado::borrar(numero); }
  std::uint16_t puerto = 0;
  bool upnp = false;
  NumeroDePrueba numero{};
  std::vector<red::Direccion> relays;
  std::string descripcion_url;
};

bool es_contrasena_valida(std::string_view texto, std::size_t maximo = kMaximoBytesContrasena);
bool es_carpeta_de_archivos_valida(std::string_view carpeta);

cifrado::Secreto armar_servidor_nuevo(const ServidorNuevo& nuevo);
std::optional<ServidorNuevo> leer_servidor_nuevo(gsl::span<const std::uint8_t> datos);
cifrado::Secreto armar_entrada(std::string_view arranque, std::string_view contrasena);
std::optional<EntradaPorCano> leer_entrada(gsl::span<const std::uint8_t> datos);
std::vector<std::uint8_t> armar_datos_publicos(const DatosPublicos& datos);
std::optional<DatosPublicos> leer_datos_publicos(gsl::span<const std::uint8_t> datos);
std::vector<std::uint8_t> armar_pedido_upnp(const PedidoUpnp& pedido);
std::optional<PedidoUpnp> leer_pedido_upnp(gsl::span<const std::uint8_t> datos);
std::vector<std::uint8_t> armar_respuesta_upnp(const RespuestaUpnp& respuesta);
std::optional<RespuestaUpnp> leer_respuesta_upnp(gsl::span<const std::uint8_t> datos);
std::vector<std::uint8_t> armar_probar_puerto(const PedidoProbarPuerto& pedido);
std::optional<PedidoProbarPuerto> leer_probar_puerto(gsl::span<const std::uint8_t> datos);
std::wstring evento_de(const std::wstring& carpeta);

}
