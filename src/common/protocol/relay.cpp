#include "common/protocol/relay.h"

#include <algorithm>
#include <mbedtls/sha256.h>

#include "common/texto.h"

namespace ventrik::protocolo {
namespace {
bool todo_en_cero(gsl::span<const std::uint8_t> bytes) {
  return std::all_of(bytes.begin(), bytes.end(), [](std::uint8_t byte) { return byte == 0; });
}
}

ClaseDeSaludo clase_de_saludo(std::uint8_t primer_byte) {
  switch (primer_byte) {
    case kPrimerByteTls:
      return ClaseDeSaludo::tls;
    case kSaludoPuente:
      return ClaseDeSaludo::puente;
    case kSaludoDatos:
      return ClaseDeSaludo::datos;
    case kSaludoPrueba:
      return ClaseDeSaludo::prueba;
    case kSaludoComprobacion:
      return ClaseDeSaludo::comprobacion;
    default:
      return ClaseDeSaludo::invalido;
  }
}

std::array<std::uint8_t, kBytesSaludoBinario> armar_saludo(const SaludoBinario& saludo) {
  std::array<std::uint8_t, kBytesSaludoBinario> resultado{};

  std::uint8_t primer_byte = 0;
  switch (saludo.clase) {
    case ClaseDeSaludo::puente:
      primer_byte = kSaludoPuente;
      break;
    case ClaseDeSaludo::datos:
      primer_byte = kSaludoDatos;
      break;
    case ClaseDeSaludo::prueba:
      primer_byte = kSaludoPrueba;
      break;
    case ClaseDeSaludo::tls:
    case ClaseDeSaludo::invalido:
      return resultado;
    default:
      return resultado;
  }

  resultado[0] = primer_byte;
  resultado[1] = kVersionSaludo;
  std::copy(saludo.valor.begin(), saludo.valor.end(), resultado.begin() + 2);
  return resultado;
}

std::optional<SaludoBinario> leer_saludo(gsl::span<const std::uint8_t> datos) {
  if (datos.size() != kBytesSaludoBinario) {
    return std::nullopt;
  }

  Lector lector(datos);
  const auto primer_byte = lector.leer_u8();
  const auto version = lector.leer_u8();
  const auto valor = lector.leer_bytes(kBytesValorDeSaludo);
  if (!lector.ok() || !lector.terminado()) {
    return std::nullopt;
  }

  const auto clase = clase_de_saludo(primer_byte);
  if ((clase == ClaseDeSaludo::tls || clase == ClaseDeSaludo::invalido || clase == ClaseDeSaludo::comprobacion) ||
      version != kVersionSaludo) {
    return std::nullopt;
  }

  SaludoBinario saludo;
  saludo.clase = clase;
  std::copy(valor.begin(), valor.end(), saludo.valor.begin());
  return saludo;
}

std::optional<DatagramaConNumero> separar_numero(gsl::span<const std::uint8_t> datos) {
  if (datos.size() < 9 || datos.size() > kMaximoDatagrama + 8) {
    return std::nullopt;
  }

  Lector lector(datos);
  const auto numero = lector.leer_u64();
  if (!lector.ok() || numero == kSinNumero) {
    return std::nullopt;
  }

  return DatagramaConNumero{numero, datos.subspan(8)};
}

bool poner_numero(std::uint64_t numero, gsl::span<const std::uint8_t> resto, std::vector<std::uint8_t>& salida) {
  if (numero == 0 || resto.empty() || resto.size() > kMaximoDatagrama) {
    return false;
  }

  std::array<std::uint8_t, 8> numero_bytes{};
  for (std::size_t i = 0; i < numero_bytes.size(); ++i) {
    numero_bytes[i] = static_cast<std::uint8_t>(numero >> (8U * static_cast<unsigned int>(i)));
  }

  std::vector<std::uint8_t> armado;
  armado.reserve(numero_bytes.size() + resto.size());
  armado.insert(armado.end(), numero_bytes.begin(), numero_bytes.end());
  armado.insert(armado.end(), resto.begin(), resto.end());
  salida.swap(armado);
  return true;
}

std::vector<std::uint8_t> armar_control_udp(const ControlUdp& control) {
  const auto tipo = static_cast<std::uint8_t>(control.tipo);
  if (tipo < 1 || tipo > 5) {
    return {};
  }

  std::vector<std::uint8_t> resultado;
  resultado.reserve(41);
  resultado.insert(resultado.end(), static_cast<std::size_t>(8), 0);
  resultado.push_back(tipo);
  if (tipo != static_cast<std::uint8_t>(TipoDeControlUdp::aviso)) {
    resultado.insert(resultado.end(), control.valor.begin(), control.valor.end());
  }
  return resultado;
}

std::optional<ControlUdp> leer_control_udp(gsl::span<const std::uint8_t> datos) {
  if (datos.size() < 9) {
    return std::nullopt;
  }

  Lector lector(datos);
  const auto ceros = lector.leer_bytes(8);
  if (!lector.ok() || !todo_en_cero(ceros)) {
    return std::nullopt;
  }

  const auto tipo = lector.leer_u8();
  if (!lector.ok() || tipo < 1 || tipo > 5) {
    return std::nullopt;
  }

  const std::size_t largo_esperado = tipo == static_cast<std::uint8_t>(TipoDeControlUdp::aviso) ? 9 : 41;
  if (datos.size() != largo_esperado) {
    return std::nullopt;
  }

  ControlUdp control;
  control.tipo = static_cast<TipoDeControlUdp>(tipo);
  if (tipo == static_cast<std::uint8_t>(TipoDeControlUdp::aviso)) {
    if (!lector.terminado()) {
      return std::nullopt;
    }
    return control;
  }

  const auto valor = lector.leer_bytes(kBytesValorDeSaludo);
  if (!lector.ok()) {
    return std::nullopt;
  }
  std::copy(valor.begin(), valor.end(), control.valor.begin());
  if (!lector.terminado()) {
    return std::nullopt;
  }
  return control;
}

std::vector<std::uint8_t> armar_control_de_voz(std::uint64_t numero, const ControlUdp& control) {
  if (numero == 0 || (control.tipo != TipoDeControlUdp::ida_y_vuelta && control.tipo != TipoDeControlUdp::eco)) {
    return {};
  }

  Escritor escritor;
  escritor.escribir_u64(numero);
  escritor.escribir_u8(0);
  escritor.escribir_u8(static_cast<std::uint8_t>(control.tipo));
  escritor.escribir_bytes(control.valor);
  if (!escritor.ok()) {
    return {};
  }
  return std::move(escritor).soltar();
}

std::optional<ControlUdp> leer_control_de_voz(gsl::span<const std::uint8_t> resto) {
  if (resto.size() != kBytesControlDeVoz - kBytesNumeroDeVoz) {
    return std::nullopt;
  }

  Lector lector(resto);
  const auto separador = lector.leer_u8();
  if (!lector.ok() || separador != 0) {
    return std::nullopt;
  }

  const auto tipo = lector.leer_u8();
  if (!lector.ok() || (tipo != static_cast<std::uint8_t>(TipoDeControlUdp::ida_y_vuelta) &&
                       tipo != static_cast<std::uint8_t>(TipoDeControlUdp::eco))) {
    return std::nullopt;
  }

  const auto valor = lector.leer_bytes(kBytesValorDeSaludo);
  if (!lector.ok() || !lector.terminado()) {
    return std::nullopt;
  }

  ControlUdp control;
  control.tipo = static_cast<TipoDeControlUdp>(tipo);
  std::copy(valor.begin(), valor.end(), control.valor.begin());
  return control;
}

std::array<std::uint8_t, kBytesPreguntaRedLocal> armar_pregunta(const PreguntaRedLocal& pregunta) {
  std::array<std::uint8_t, kBytesPreguntaRedLocal> resultado{};
  std::copy(kMarcaRedLocal.begin(), kMarcaRedLocal.end(), resultado.begin());
  resultado[4] = kVersionRedLocal;
  resultado[5] = 1;
  std::copy(pregunta.numero.begin(), pregunta.numero.end(), resultado.begin() + 6);
  return resultado;
}

std::optional<PreguntaRedLocal> leer_pregunta(gsl::span<const std::uint8_t> datos) {
  if (datos.size() != kBytesPreguntaRedLocal) {
    return std::nullopt;
  }

  Lector lector(datos);
  const auto marca = lector.leer_bytes(kMarcaRedLocal.size());
  const auto version = lector.leer_u8();
  const auto tipo = lector.leer_u8();
  const auto numero = lector.leer_bytes(kBytesNumeroRedLocal);
  const auto relleno = lector.leer_bytes(kBytesPreguntaRedLocal - 14);
  if (!lector.ok() || !lector.terminado()) {
    return std::nullopt;
  }

  if (!std::equal(kMarcaRedLocal.begin(), kMarcaRedLocal.end(), marca.begin()) || version != kVersionRedLocal || tipo != 1 ||
      !todo_en_cero(relleno)) {
    return std::nullopt;
  }

  PreguntaRedLocal pregunta;
  std::copy(numero.begin(), numero.end(), pregunta.numero.begin());
  return pregunta;
}

std::vector<std::uint8_t> armar_respuesta(const RespuestaRedLocal& respuesta) {
  if (respuesta.puerto < 1024 || !es_nombre_valido(respuesta.nombre)) {
    return {};
  }

  Escritor escritor;
  escritor.escribir_bytes(kMarcaRedLocal);
  escritor.escribir_u8(kVersionRedLocal);
  escritor.escribir_u8(2);
  escritor.escribir_bytes(respuesta.numero);
  escritor.escribir_bytes(respuesta.huella);
  escritor.escribir_u16(respuesta.puerto);
  escritor.escribir_u16(respuesta.personas);
  escritor.escribir_u16(respuesta.tope);

  std::uint8_t banderas = 0;
  if (respuesta.con_contrasena) {
    banderas = static_cast<std::uint8_t>(banderas | 1);
  }
  if (respuesta.solo_con_invitacion) {
    banderas = static_cast<std::uint8_t>(banderas | 2);
  }
  escritor.escribir_u8(banderas);
  escritor.escribir_texto(respuesta.nombre, kMaximoBytesNombre);

  if (!escritor.ok() || escritor.datos().size() > kBytesPreguntaRedLocal) {
    return {};
  }
  return escritor.datos();
}

std::optional<RespuestaRedLocal> leer_respuesta(gsl::span<const std::uint8_t> datos) {
  if (datos.size() > kBytesPreguntaRedLocal) {
    return std::nullopt;
  }

  Lector lector(datos);
  const auto marca = lector.leer_bytes(kMarcaRedLocal.size());
  const auto version = lector.leer_u8();
  const auto tipo = lector.leer_u8();
  const auto numero = lector.leer_bytes(kBytesNumeroRedLocal);
  const auto huella = lector.leer_bytes(cifrado::Huella::Bytes{}.size());
  const auto puerto = lector.leer_u16();
  const auto personas = lector.leer_u16();
  const auto tope = lector.leer_u16();
  const auto banderas = lector.leer_u8();
  const auto nombre = lector.leer_texto(kMaximoBytesNombre);

  if (!lector.ok()) {
    return std::nullopt;
  }

  if (!std::equal(kMarcaRedLocal.begin(), kMarcaRedLocal.end(), marca.begin()) || version != kVersionRedLocal || tipo != 2 ||
      puerto < 1024 || (banderas & static_cast<std::uint8_t>(0xFC)) != 0 || !es_nombre_valido(nombre) ||
      !lector.terminado()) {
    return std::nullopt;
  }

  RespuestaRedLocal respuesta;
  std::copy(numero.begin(), numero.end(), respuesta.numero.begin());
  std::copy(huella.begin(), huella.end(), respuesta.huella.begin());
  respuesta.puerto = puerto;
  respuesta.personas = personas;
  respuesta.tope = tope;
  respuesta.con_contrasena = (banderas & 1U) != 0;
  respuesta.solo_con_invitacion = (banderas & 2U) != 0;
  respuesta.nombre = nombre;
  return respuesta;
}

std::vector<std::uint8_t> lo_que_firma_el_servidor(const cifrado::Huella::Bytes& huella_relay,
                                                   gsl::span<const std::uint8_t> desafio) {
  if (desafio.size() != kBytesDesafioRelay) {
    return {};
  }

  Lector lector(desafio);
  const auto desafio_leido = lector.leer_bytes(kBytesDesafioRelay);
  if (!lector.ok() || !lector.terminado()) {
    return {};
  }

  std::vector<std::uint8_t> resultado;
  resultado.reserve(sizeof(kEtiquetaAnotarse) - 1 + huella_relay.size() + kBytesDesafioRelay);
  resultado.insert(resultado.end(), kEtiquetaAnotarse, kEtiquetaAnotarse + sizeof(kEtiquetaAnotarse) - 1);
  resultado.insert(resultado.end(), huella_relay.begin(), huella_relay.end());
  resultado.insert(resultado.end(), desafio_leido.begin(), desafio_leido.end());
  return resultado;
}

bool prueba_de_trabajo_valida(gsl::span<const std::uint8_t> desafio, const cifrado::Huella::Bytes& huella_servidor,
                              std::uint64_t prueba, std::uint8_t dificultad) {
  if (desafio.size() != kBytesDesafioRelay || dificultad > kDificultadMaxima) {
    return false;
  }
  if (dificultad == 0) {
    return true;
  }

  Lector lector(desafio);
  const auto desafio_leido = lector.leer_bytes(kBytesDesafioRelay);
  if (!lector.ok() || !lector.terminado()) {
    return false;
  }

  std::array<std::uint8_t, 72> datos{};
  std::copy(desafio_leido.begin(), desafio_leido.end(), datos.begin());
  std::copy(huella_servidor.begin(), huella_servidor.end(), datos.begin() + 32);
  for (std::size_t i = 0; i < 8; ++i) {
    datos[64 + i] = static_cast<std::uint8_t>(prueba >> (8U * static_cast<unsigned int>(i)));
  }

  std::array<unsigned char, 32> resumen{};
  if (mbedtls_sha256(datos.data(), datos.size(), resumen.data(), 0) != 0) {
    return false;
  }

  const std::size_t bytes_completos = static_cast<std::size_t>(dificultad) / 8;
  for (std::size_t i = 0; i < bytes_completos; ++i) {
    if (resumen[i] != 0) {
      return false;
    }
  }

  const std::size_t bits_restantes = static_cast<std::size_t>(dificultad % 8);
  if (bits_restantes != 0) {
    const unsigned int desplazamiento = 8U - static_cast<unsigned int>(bits_restantes);
    if ((resumen[bytes_completos] >> desplazamiento) != 0) {
      return false;
    }
  }
  return true;
}

bool permitido_en_consultas(TipoMensaje tipo, LadoDeConsulta quien_manda, bool servidor_anotado) {
  switch (quien_manda) {
    case LadoDeConsulta::relay:
      switch (tipo) {
        case TipoMensaje::rechazo:
        case TipoMensaje::ping:
        case TipoMensaje::pong:
        case TipoMensaje::relay_ip:
        case TipoMensaje::relay_negado:
          return true;
        case TipoMensaje::relay_persona_nueva:
        case TipoMensaje::relay_testigo:
          return servidor_anotado;
        case TipoMensaje::bienvenida:
        case TipoMensaje::relay_desafio:
        case TipoMensaje::relay_anotado:
        case TipoMensaje::relay_numero_de_prueba:
        case TipoMensaje::relay_resultado_de_prueba:
        case TipoMensaje::relay_codigo:
          return !servidor_anotado;
        default:
          return false;
      }
    case LadoDeConsulta::servidor:
      if (!servidor_anotado) {
        return tipo == TipoMensaje::relay_anotar;
      }
      switch (tipo) {
        case TipoMensaje::ping:
        case TipoMensaje::pong:
        case TipoMensaje::relay_admitida:
        case TipoMensaje::relay_cortar:
        case TipoMensaje::relay_alta_de_voz:
        case TipoMensaje::relay_baja_de_voz:
        case TipoMensaje::relay_anotar_codigo:
        case TipoMensaje::relay_quitar_codigo:
        case TipoMensaje::relay_pedir_ip:
          return true;
        default:
          return false;
      }
    case LadoDeConsulta::programa:
      if (servidor_anotado) {
        return false;
      }
      switch (tipo) {
        case TipoMensaje::hola:
        case TipoMensaje::ping:
        case TipoMensaje::pong:
        case TipoMensaje::relay_pedir_ip:
        case TipoMensaje::relay_pedir_prueba:
        case TipoMensaje::relay_probar:
        case TipoMensaje::relay_buscar_codigo:
        case TipoMensaje::relay_anotar:
          return true;
        default:
          return false;
      }
    default:
      return false;
  }
}
}
