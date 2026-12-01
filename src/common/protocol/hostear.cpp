#include "common/protocol/hostear.h"

#include <algorithm>
#include <vector>

#include <windows.h>

#include <mbedtls/sha256.h>

#include "common/archivos.h"
#include "common/cifrado/sobre.h"
#include "common/texto.h"
#include "common/utf.h"

namespace ventrik::protocolo {
namespace {
constexpr std::uint8_t kVersionServidorNuevo = 4;
constexpr std::uint8_t kVersionEntrada = 1;
constexpr std::uint8_t kVersionPublicos = 1;
constexpr std::uint8_t kVersionUpnp = 1;
constexpr std::uint8_t kVersionRespuestaUpnp = 1;
constexpr std::uint8_t kVersionProbarPuerto = 1;

void escribir_reenvios(Escritor& escritor, const std::vector<ReenvioDeUpnp>& reenvios) {
  if (reenvios.size() > kMaximoReenviosUpnp) { escritor.marcar_error(); return; }
  escritor.escribir_u8(static_cast<std::uint8_t>(reenvios.size()));
  for (const ReenvioDeUpnp& reenvio : reenvios) {
    if (reenvio.puerto == 0) { escritor.marcar_error(); return; }
    escritor.escribir_u16(reenvio.puerto); escritor.escribir_booleano(reenvio.udp); escritor.escribir_texto(reenvio.ip_interna, kMaximoBytesIpUpnp);
  }
}

std::vector<ReenvioDeUpnp> leer_reenvios(Lector& lector) {
  const std::uint8_t cantidad = lector.leer_u8();
  if (static_cast<std::size_t>(cantidad) > kMaximoReenviosUpnp) { lector.marcar_error(); return {}; }
  std::vector<ReenvioDeUpnp> reenvios;
  reenvios.reserve(static_cast<std::size_t>(cantidad));
  for (std::size_t i = 0; i < static_cast<std::size_t>(cantidad); ++i) {
    ReenvioDeUpnp reenvio;
    reenvio.puerto = lector.leer_u16(); reenvio.udp = lector.leer_booleano(); reenvio.ip_interna = lector.leer_texto(kMaximoBytesIpUpnp);
    if (!lector.ok()) break;
    if (reenvio.puerto == 0) { lector.marcar_error(); break; }
    reenvios.push_back(reenvio);
  }
  return reenvios;
}

void escribir_secreto(Escritor& escritor, const cifrado::Secreto& secreto, std::size_t maximo) {
  if (!es_contrasena_valida(cifrado::texto_de(secreto), maximo)) {
    escritor.marcar_error();
    return;
  }
  escritor.escribir_u16(static_cast<std::uint16_t>(secreto.size()));
  escritor.escribir_bytes(secreto.bytes());
}

cifrado::Secreto leer_secreto(Lector& lector, std::size_t maximo) {
  const std::size_t largo = lector.leer_u16();
  if (largo > maximo) {
    lector.marcar_error();
    return {};
  }
  cifrado::Secreto secreto = cifrado::copiar(lector.leer_bytes(largo));
  if (lector.ok() && !es_contrasena_valida(cifrado::texto_de(secreto), maximo)) {
    lector.marcar_error();
  }
  return secreto;
}

bool es_arranque_valido(const cifrado::Secreto& arranque) {
  return arranque.size() == 0 || cantidad_de_letras(cifrado::texto_de(arranque)) >= cifrado::kMinimoContrasena;
}

std::wstring por_carpeta(const std::wstring& carpeta, std::wstring nombre) {
  std::wstring ruta = ruta_completa(carpeta);
  while (ruta.size() > 3 && (ruta.back() == L'\\' || ruta.back() == L'/')) {
    ruta.pop_back();
  }
  std::wstring mayusculas(ruta.size(), L'\0');
  const int hechas = ruta.empty() ? 0
                                  : LCMapStringW(LOCALE_INVARIANT, LCMAP_UPPERCASE, ruta.c_str(),
                                                 static_cast<int>(ruta.size()), &mayusculas[0],
                                                 static_cast<int>(mayusculas.size()));
  if (hechas == static_cast<int>(ruta.size())) {
    ruta = mayusculas;
  }
  std::array<unsigned char, 32> resumen{};
  mbedtls_sha256(reinterpret_cast<const unsigned char*>(ruta.data()), ruta.size() * sizeof(wchar_t), resumen.data(),
                 0);
  constexpr wchar_t kCifras[] = L"0123456789abcdef";
  for (std::size_t i = 0; i < 16; ++i) {
    nombre.push_back(kCifras[resumen[i] >> 4]);
    nombre.push_back(kCifras[resumen[i] & 0xF]);
  }
  return nombre;
}

template <typename Escribir>
cifrado::Secreto armar_secreto(Escribir&& escribir) {
  std::vector<std::uint8_t> lugar;
  lugar.reserve(kMaximoEntradaPorCano);
  Escritor escritor(std::move(lugar));
  escribir(escritor);
  const bool bien = escritor.ok();
  std::vector<std::uint8_t> datos = std::move(escritor).soltar();
  cifrado::Secreto armado =
      bien && datos.size() <= kMaximoEntradaPorCano ? cifrado::copiar(datos) : cifrado::Secreto();
  datos.resize(datos.capacity());
  mbedtls_platform_zeroize(datos.data(), datos.size());
  return armado;
}

}

bool es_contrasena_valida(std::string_view texto, std::size_t maximo) {
  return texto.size() <= maximo && es_utf8_valido(texto) &&
         std::none_of(texto.begin(), texto.end(),
                      [](char letra) { return static_cast<unsigned char>(letra) < 0x20 || letra == 0x7F; });
}

bool es_carpeta_de_archivos_valida(std::string_view carpeta) {
  if (carpeta.empty()) {
    return true;
  }
  const std::wstring ruta = a_utf16(carpeta);
  if (ruta.empty() || ruta.size() < 2 || ruta.size() > kMaximoLetrasCarpetaDeArchivos) {
    return false;
  }
  const wchar_t primera = ruta[0];
  if (!((primera >= L'A' && primera <= L'Z') || (primera >= L'a' && primera <= L'z')) || ruta[1] != L':' ||
      (ruta.size() != 2 && ruta[2] != L'\\')) {
    return false;
  }
  if (!std::none_of(ruta.begin() + 2, ruta.end(), [](wchar_t c) {
        if (c < 0x20) {
          return true;
        }
        switch (c) {
          case L'/':
          case L':':
          case L'*':
          case L'?':
          case L'"':
          case L'<':
          case L'>':
          case L'|':
            return true;
          default:
            return false;
        }
      })) {
    return false;
  }
  const wchar_t ultima = ruta.back();
  if (ultima == L'\\' || ultima == L'.' || ultima == L' ') {
    return false;
  }
  return ruta.find(L"\\\\") == std::wstring::npos && ruta.find(L".\\") == std::wstring::npos &&
         ruta.find(L" \\") == std::wstring::npos;
}

cifrado::Secreto armar_servidor_nuevo(const ServidorNuevo& nuevo) {
  return armar_secreto([&nuevo](Escritor& escritor) {
    if (!es_nombre_valido(nuevo.nombre) || !es_nombre_valido(nuevo.nombre_dueno) || !es_valida(nuevo.seguridad) ||
        !es_arranque_valido(nuevo.arranque) || !es_valida(nuevo.archivos) ||
        !es_carpeta_de_archivos_valida(nuevo.carpeta_archivos) || !es_config_de_lista_valida(nuevo.lista)) {
      escritor.marcar_error();
      return;
    }
    escritor.escribir_u8(kVersionServidorNuevo);
    escritor.escribir_texto(nuevo.nombre, kMaximoBytesNombre);
    escritor.escribir_u8(static_cast<std::uint8_t>(nuevo.seguridad.nivel));
    escritor.escribir_bytes(nuevo.seguridad.opciones.valores);
    escritor.escribir_bytes(nuevo.dueno);
    escritor.escribir_texto(nuevo.nombre_dueno, kMaximoBytesNombre);
    escribir_secreto(escritor, nuevo.contrasena, kMaximoBytesContrasena);
    escribir_secreto(escritor, nuevo.arranque, kMaximoContrasenaDeArranque);
    escribir_config_de_archivos(escritor, nuevo.archivos);
    escritor.escribir_texto(nuevo.carpeta_archivos, kMaximoBytesCarpeta);
    escribir_config_de_lista(escritor, nuevo.lista);
    escribir_config_de_red(escritor, nuevo.red);
    escritor.escribir_booleano(nuevo.invitacion.has_value());
    if (nuevo.invitacion.has_value()) {
      escritor.escribir_bytes(nuevo.invitacion->secreto);
      escribir_letras_de_codigo(escritor, nuevo.invitacion->codigo);
      escribir_opciones_de_invitacion(escritor, nuevo.invitacion->opciones);
    }
  });
}

std::optional<ServidorNuevo> leer_servidor_nuevo(gsl::span<const std::uint8_t> datos) {
  Lector lector(datos);
  ServidorNuevo nuevo;
  const std::uint8_t version = lector.leer_u8();
  nuevo.nombre = lector.leer_texto(kMaximoBytesNombre);
  nuevo.seguridad.nivel = static_cast<ventrik::Nivel>(lector.leer_u8());
  const auto valores = lector.leer_bytes(kOpciones);
  const auto dueno = lector.leer_bytes(nuevo.dueno.size());
  nuevo.nombre_dueno = lector.leer_texto(kMaximoBytesNombre);
  nuevo.contrasena = leer_secreto(lector, kMaximoBytesContrasena);
  nuevo.arranque = leer_secreto(lector, kMaximoContrasenaDeArranque);
  leer_config_de_archivos(lector, nuevo.archivos);
  nuevo.carpeta_archivos = lector.leer_texto(kMaximoBytesCarpeta);
  leer_config_de_lista(lector, nuevo.lista);
  leer_config_de_red(lector, nuevo.red);
  const bool hay_invitacion = lector.leer_booleano();
  if (hay_invitacion && lector.ok()) {
    nuevo.invitacion.emplace();
    const auto secreto = lector.leer_bytes(nuevo.invitacion->secreto.size());
    std::copy(secreto.begin(), secreto.end(), nuevo.invitacion->secreto.begin());
    leer_letras_de_codigo(lector, nuevo.invitacion->codigo);
    leer_opciones_de_invitacion(lector, nuevo.invitacion->opciones);
  }
  if (!lector.terminado() || version != kVersionServidorNuevo) {
    return std::nullopt;
  }
  std::copy(valores.begin(), valores.end(), nuevo.seguridad.opciones.valores.begin());
  std::copy(dueno.begin(), dueno.end(), nuevo.dueno.begin());
  if (!es_nombre_valido(nuevo.nombre) || !es_nombre_valido(nuevo.nombre_dueno) || !es_valida(nuevo.seguridad) ||
      nuevo.dueno[0] != 0x04 || !es_arranque_valido(nuevo.arranque) ||
      !es_carpeta_de_archivos_valida(nuevo.carpeta_archivos) || !es_config_de_lista_valida(nuevo.lista)) {
    return std::nullopt;
  }
  return nuevo;
}

cifrado::Secreto armar_entrada(std::string_view arranque, std::string_view contrasena) {
  return armar_secreto([&](Escritor& escritor) {
    escritor.escribir_u8(kVersionEntrada);
    escribir_secreto(escritor, cifrado::secreto_de(arranque), kMaximoContrasenaDeArranque);
    escribir_secreto(escritor, cifrado::secreto_de(contrasena), kMaximoContrasenaDeArranque);
  });
}

std::optional<EntradaPorCano> leer_entrada(gsl::span<const std::uint8_t> datos) {
  Lector lector(datos);
  EntradaPorCano entrada;
  const std::uint8_t version = lector.leer_u8();
  entrada.arranque = leer_secreto(lector, kMaximoContrasenaDeArranque);
  entrada.contrasena = leer_secreto(lector, kMaximoContrasenaDeArranque);
  if (!lector.terminado() || version != kVersionEntrada) {
    return std::nullopt;
  }
  return entrada;
}

std::vector<std::uint8_t> armar_datos_publicos(const DatosPublicos& datos) {
  Escritor escritor;
  if (datos.puerto == 0 || !es_nombre_valido(datos.nombre)) {
    return {};
  }
  escritor.escribir_u8(kVersionPublicos);
  escritor.escribir_bytes(datos.huella);
  escritor.escribir_u16(datos.puerto);
  escritor.escribir_texto(datos.nombre, kMaximoBytesNombre);
  return escritor.ok() ? std::move(escritor).soltar() : std::vector<std::uint8_t>();
}

std::optional<DatosPublicos> leer_datos_publicos(gsl::span<const std::uint8_t> datos) {
  Lector lector(datos);
  DatosPublicos publicos;
  const std::uint8_t version = lector.leer_u8();
  const auto huella = lector.leer_bytes(publicos.huella.size());
  publicos.puerto = lector.leer_u16();
  publicos.nombre = lector.leer_texto(kMaximoBytesNombre);
  if (!lector.terminado() || version != kVersionPublicos || publicos.puerto == 0 ||
      !es_nombre_valido(publicos.nombre)) {
    return std::nullopt;
  }
  std::copy(huella.begin(), huella.end(), publicos.huella.begin());
  return publicos;
}

std::vector<std::uint8_t> armar_pedido_upnp(const PedidoUpnp& pedido) {
  if ((pedido.accion != AccionUpnp::poner && pedido.accion != AccionUpnp::quitar) || pedido.puerto == 0 || pedido.segundos > kMaximoSegundosUpnp) return {};
  Escritor escritor;
  escritor.escribir_u8(kVersionUpnp); escritor.escribir_u8(static_cast<std::uint8_t>(pedido.accion)); escritor.escribir_u16(pedido.puerto); escritor.escribir_u32(pedido.segundos);
  escritor.escribir_texto(pedido.ip_interna, kMaximoBytesIpUpnp);
  escribir_reenvios(escritor, pedido.viejos);
  escritor.escribir_texto(pedido.descripcion_url, kMaximoBytesUrlUpnp);
  return escritor.ok() ? std::move(escritor).soltar() : std::vector<std::uint8_t>();
}

std::optional<PedidoUpnp> leer_pedido_upnp(gsl::span<const std::uint8_t> datos) {
  Lector lector(datos);
  PedidoUpnp pedido;
  const std::uint8_t version = lector.leer_u8();
  pedido.accion = static_cast<AccionUpnp>(lector.leer_u8());
  pedido.puerto = lector.leer_u16();
  pedido.segundos = lector.leer_u32();
  pedido.ip_interna = lector.leer_texto(kMaximoBytesIpUpnp);
  pedido.viejos = leer_reenvios(lector);
  pedido.descripcion_url = lector.leer_texto(kMaximoBytesUrlUpnp);
  if (!lector.terminado() || version != kVersionUpnp || (pedido.accion != AccionUpnp::poner && pedido.accion != AccionUpnp::quitar) || pedido.puerto == 0 || pedido.segundos > kMaximoSegundosUpnp) return std::nullopt;
  return pedido;
}

std::vector<std::uint8_t> armar_respuesta_upnp(const RespuestaUpnp& respuesta) {
  if (static_cast<std::uint8_t>(respuesta.estado) > static_cast<std::uint8_t>(kUltimoEstadoUpnp) || respuesta.puestos.size() > kMaximoPuestosUpnp) return {};
  Escritor escritor;
  escritor.escribir_u8(kVersionRespuestaUpnp); escritor.escribir_u8(static_cast<std::uint8_t>(respuesta.estado));
  escritor.escribir_booleano(respuesta.ip_externa.has_value());
  if (respuesta.ip_externa.has_value()) escribir_direccion(escritor, *respuesta.ip_externa);
  escritor.escribir_texto(respuesta.ip_interna, kMaximoBytesIpUpnp);
  escritor.escribir_u8(static_cast<std::uint8_t>(respuesta.puestos.size()));
  for (const PuestoDeUpnp& puesto : respuesta.puestos) {
    if (puesto.puerto == 0 || puesto.segundos > kMaximoSegundosUpnp) { escritor.marcar_error(); return {}; }
    escritor.escribir_u16(puesto.puerto); escritor.escribir_booleano(puesto.udp); escritor.escribir_u32(puesto.segundos);
  }
  escribir_reenvios(escritor, respuesta.quitados);
  return escritor.ok() ? std::move(escritor).soltar() : std::vector<std::uint8_t>();
}

std::optional<RespuestaUpnp> leer_respuesta_upnp(gsl::span<const std::uint8_t> datos) {
  Lector lector(datos);
  RespuestaUpnp respuesta;
  const std::uint8_t version = lector.leer_u8();
  respuesta.estado = static_cast<EstadoUpnp>(lector.leer_u8());
  const bool hay_externa = lector.leer_booleano();
  if (hay_externa) { red::Direccion direccion; leer_direccion(lector, direccion); respuesta.ip_externa = direccion; }
  respuesta.ip_interna = lector.leer_texto(kMaximoBytesIpUpnp);
  const std::uint8_t cantidad = lector.leer_u8();
  if (static_cast<std::size_t>(cantidad) > kMaximoPuestosUpnp) { lector.marcar_error(); return std::nullopt; }
  for (std::size_t i = 0; i < static_cast<std::size_t>(cantidad); ++i) {
    PuestoDeUpnp puesto;
    puesto.puerto = lector.leer_u16(); puesto.udp = lector.leer_booleano(); puesto.segundos = lector.leer_u32();
    if (!lector.ok()) break;
    if (puesto.puerto == 0 || puesto.segundos > kMaximoSegundosUpnp) { lector.marcar_error(); break; }
    respuesta.puestos.push_back(puesto);
  }
  respuesta.quitados = leer_reenvios(lector);
  if (!lector.terminado() || version != kVersionRespuestaUpnp || static_cast<std::uint8_t>(respuesta.estado) > static_cast<std::uint8_t>(kUltimoEstadoUpnp)) return std::nullopt;
  return respuesta;
}

std::vector<std::uint8_t> armar_probar_puerto(const PedidoProbarPuerto& pedido) {
  if (pedido.puerto == 0 || pedido.relays.empty() || pedido.relays.size() > kMaximoRelaysAProbar) return {};
  Escritor escritor;
  escritor.escribir_u8(kVersionProbarPuerto); escritor.escribir_u16(pedido.puerto); escritor.escribir_booleano(pedido.upnp);
  escritor.escribir_bytes(pedido.numero);
  escritor.escribir_u8(static_cast<std::uint8_t>(pedido.relays.size()));
  for (const red::Direccion& relay : pedido.relays) escribir_direccion(escritor, relay);
  escritor.escribir_texto(pedido.descripcion_url, kMaximoBytesUrlUpnp);
  return escritor.ok() ? std::move(escritor).soltar() : std::vector<std::uint8_t>();
}

std::optional<PedidoProbarPuerto> leer_probar_puerto(gsl::span<const std::uint8_t> datos) {
  Lector lector(datos);
  PedidoProbarPuerto pedido;
  const std::uint8_t version = lector.leer_u8();
  pedido.puerto = lector.leer_u16();
  pedido.upnp = lector.leer_booleano();
  const auto numero = lector.leer_bytes(pedido.numero.size());
  const std::uint8_t cantidad = lector.leer_u8();
  if (cantidad == 0 || static_cast<std::size_t>(cantidad) > kMaximoRelaysAProbar) { lector.marcar_error(); return std::nullopt; }
  for (std::size_t i = 0; i < static_cast<std::size_t>(cantidad); ++i) {
    red::Direccion relay;
    leer_direccion(lector, relay);
    if (!lector.ok()) break;
    pedido.relays.push_back(relay);
  }
  pedido.descripcion_url = lector.leer_texto(kMaximoBytesUrlUpnp);
  if (!lector.terminado() || version != kVersionProbarPuerto || pedido.puerto == 0) return std::nullopt;
  std::copy(numero.begin(), numero.end(), pedido.numero.begin());
  return pedido;
}

std::wstring evento_de(const std::wstring& carpeta) { return por_carpeta(carpeta, L"Local\\VentrikServidor-"); }

}
