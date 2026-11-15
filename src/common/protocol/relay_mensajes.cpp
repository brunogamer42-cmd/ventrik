#include "common/protocol/relay.h"
#include <algorithm>

namespace ventrik::protocolo {

namespace {

template <typename T>
void leer_fijos(Lector& lector, T& destino) {
  const std::size_t cantidad = destino.size();
  const auto bytes = lector.leer_bytes(cantidad);
  if (!lector.ok() || static_cast<std::size_t>(bytes.size()) != cantidad) {
    lector.marcar_error();
    return;
  }
  std::copy(bytes.begin(), bytes.end(), destino.begin());
}

}

void escribir(Escritor& escritor, const RelayDesafio& mensaje) {
  if (mensaje.dificultad > kDificultadMaxima) {
    escritor.marcar_error();
    return;
  }
  escritor.escribir_bytes(gsl::span<const std::uint8_t>(mensaje.desafio));
  escritor.escribir_u8(mensaje.dificultad);
}

void leer(Lector& lector, RelayDesafio& mensaje) {
  leer_fijos(lector, mensaje.desafio);
  mensaje.dificultad = lector.leer_u8();
  if (mensaje.dificultad > kDificultadMaxima) {
    lector.marcar_error();
  }
}

void escribir(Escritor& escritor, const RelayAnotar& mensaje) {
  if (mensaje.clave[0] != 0x04) {
    escritor.marcar_error();
    return;
  }
  if (mensaje.firma.empty() || mensaje.firma.size() > static_cast<std::size_t>(kMaximoFirma)) {
    escritor.marcar_error();
    return;
  }
  escritor.escribir_bytes(gsl::span<const std::uint8_t>(mensaje.clave));
  escritor.escribir_u16(static_cast<std::uint16_t>(mensaje.firma.size()));
  escritor.escribir_bytes(gsl::span<const std::uint8_t>(mensaje.firma));
  escritor.escribir_u64(mensaje.prueba_de_trabajo);
}

void leer(Lector& lector, RelayAnotar& mensaje) {
  leer_fijos(lector, mensaje.clave);
  if (mensaje.clave[0] != 0x04) {
    lector.marcar_error();
    return;
  }
  const std::size_t largo = static_cast<std::size_t>(lector.leer_u16());
  if (largo == 0 || largo > static_cast<std::size_t>(kMaximoFirma)) {
    lector.marcar_error();
    return;
  }
  const auto firma = lector.leer_bytes(largo);
  if (!lector.ok() || static_cast<std::size_t>(firma.size()) != largo) {
    lector.marcar_error();
    return;
  }
  mensaje.firma.assign(firma.begin(), firma.end());
  mensaje.prueba_de_trabajo = lector.leer_u64();
}

void escribir(Escritor& escritor, const RelayAnotado& mensaje) {
  escritor.escribir_u16(mensaje.tope_personas);
  escritor.escribir_u32(mensaje.tope_bytes_por_segundo);
  escritor.escribir_u64(mensaje.cuota_diaria);
  escribir_direccion(escritor, mensaje.ip_publica);
}

void leer(Lector& lector, RelayAnotado& mensaje) {
  mensaje.tope_personas = lector.leer_u16();
  mensaje.tope_bytes_por_segundo = lector.leer_u32();
  mensaje.cuota_diaria = lector.leer_u64();
  leer_direccion(lector, mensaje.ip_publica);
}

void escribir(Escritor& escritor, const RelayPersonaNueva& mensaje) {
  escritor.escribir_bytes(gsl::span<const std::uint8_t>(mensaje.pase));
  escribir_direccion(escritor, mensaje.ip);
}

void leer(Lector& lector, RelayPersonaNueva& mensaje) {
  leer_fijos(lector, mensaje.pase);
  leer_direccion(lector, mensaje.ip);
}

void escribir(Escritor& escritor, const RelayAdmitida& mensaje) {
  escritor.escribir_bytes(gsl::span<const std::uint8_t>(mensaje.pase));
}

void leer(Lector& lector, RelayAdmitida& mensaje) {
  leer_fijos(lector, mensaje.pase);
}

void escribir(Escritor& escritor, const RelayCortar& mensaje) {
  escribir_direccion(escritor, mensaje.ip);
  escritor.escribir_u32(mensaje.segundos);
}

void leer(Lector& lector, RelayCortar& mensaje) {
  leer_direccion(lector, mensaje.ip);
  mensaje.segundos = lector.leer_u32();
}

void escribir(Escritor& escritor, const RelayTestigo& mensaje) {
  escritor.escribir_bytes(gsl::span<const std::uint8_t>(mensaje.testigo));
}

void leer(Lector& lector, RelayTestigo& mensaje) {
  leer_fijos(lector, mensaje.testigo);
}

void escribir(Escritor& escritor, const RelayAltaDeVoz& mensaje) {
  if (mensaje.numero == 0) {
    escritor.marcar_error();
    return;
  }
  escritor.escribir_bytes(gsl::span<const std::uint8_t>(mensaje.pase));
  escritor.escribir_u64(mensaje.numero);
}

void leer(Lector& lector, RelayAltaDeVoz& mensaje) {
  leer_fijos(lector, mensaje.pase);
  mensaje.numero = lector.leer_u64();
  if (mensaje.numero == 0) {
    lector.marcar_error();
  }
}

void escribir(Escritor& escritor, const RelayBajaDeVoz& mensaje) {
  if (mensaje.numero == 0) {
    escritor.marcar_error();
    return;
  }
  escritor.escribir_u64(mensaje.numero);
}

void leer(Lector& lector, RelayBajaDeVoz& mensaje) {
  mensaje.numero = lector.leer_u64();
  if (mensaje.numero == 0) {
    lector.marcar_error();
  }
}

void escribir(Escritor&, const RelayPedirIp&) {}

void leer(Lector&, RelayPedirIp&) {}

void escribir(Escritor& escritor, const RelayIp& mensaje) {
  escribir_direccion(escritor, mensaje.ip);
}

void leer(Lector& lector, RelayIp& mensaje) {
  leer_direccion(lector, mensaje.ip);
}

void escribir(Escritor& escritor, const RelayPedirPrueba& mensaje) {
  if (mensaje.puerto < 1024 || !(mensaje.tcp || mensaje.udp)) {
    escritor.marcar_error();
    return;
  }
  escritor.escribir_u16(mensaje.puerto);
  escritor.escribir_booleano(mensaje.tcp);
  escritor.escribir_booleano(mensaje.udp);
}

void leer(Lector& lector, RelayPedirPrueba& mensaje) {
  mensaje.puerto = lector.leer_u16();
  mensaje.tcp = lector.leer_booleano();
  mensaje.udp = lector.leer_booleano();
  if (mensaje.puerto < 1024 || !(mensaje.tcp || mensaje.udp)) {
    lector.marcar_error();
  }
}

void escribir(Escritor& escritor, const RelayNumeroDePrueba& mensaje) {
  escritor.escribir_bytes(gsl::span<const std::uint8_t>(mensaje.numero));
}

void leer(Lector& lector, RelayNumeroDePrueba& mensaje) {
  leer_fijos(lector, mensaje.numero);
}

void escribir(Escritor&, const RelayProbar&) {}

void leer(Lector&, RelayProbar&) {}

void escribir(Escritor& escritor, const RelayResultadoDePrueba& mensaje) {
  const std::uint8_t tcp = static_cast<std::uint8_t>(mensaje.tcp);
  const std::uint8_t udp = static_cast<std::uint8_t>(mensaje.udp);
  if (tcp < 1 || tcp > 6 || udp < 1 || udp > 6) {
    escritor.marcar_error();
    return;
  }
  escritor.escribir_u8(tcp);
  escritor.escribir_u8(udp);
}

void leer(Lector& lector, RelayResultadoDePrueba& mensaje) {
  const std::uint8_t tcp = lector.leer_u8();
  const std::uint8_t udp = lector.leer_u8();
  if (tcp < 1 || tcp > 6 || udp < 1 || udp > 6) {
    lector.marcar_error();
    return;
  }
  mensaje.tcp = static_cast<ResultadoDePrueba>(tcp);
  mensaje.udp = static_cast<ResultadoDePrueba>(udp);
}

void escribir(Escritor& escritor, const RelayAnotarCodigo& mensaje) {
  escritor.escribir_bytes(gsl::span<const std::uint8_t>(mensaje.huella_lenta));
  escritor.escribir_u64(mensaje.vence_ms);
  escritor.escribir_bytes(gsl::span<const std::uint8_t>(mensaje.prueba));
}

void leer(Lector& lector, RelayAnotarCodigo& mensaje) {
  leer_fijos(lector, mensaje.huella_lenta);
  mensaje.vence_ms = lector.leer_u64();
  leer_fijos(lector, mensaje.prueba);
}

void escribir(Escritor& escritor, const RelayQuitarCodigo& mensaje) {
  escritor.escribir_bytes(gsl::span<const std::uint8_t>(mensaje.huella_lenta));
}

void leer(Lector& lector, RelayQuitarCodigo& mensaje) {
  leer_fijos(lector, mensaje.huella_lenta);
}

void escribir(Escritor& escritor, const RelayBuscarCodigo& mensaje) {
  escritor.escribir_bytes(gsl::span<const std::uint8_t>(mensaje.huella_lenta));
}

void leer(Lector& lector, RelayBuscarCodigo& mensaje) {
  leer_fijos(lector, mensaje.huella_lenta);
}

void escribir(Escritor& escritor, const RelayCodigo& mensaje) {
  escritor.escribir_bytes(gsl::span<const std::uint8_t>(mensaje.huella_servidor));
  escritor.escribir_bytes(gsl::span<const std::uint8_t>(mensaje.prueba));
}

void leer(Lector& lector, RelayCodigo& mensaje) {
  leer_fijos(lector, mensaje.huella_servidor);
  leer_fijos(lector, mensaje.prueba);
}

void escribir(Escritor& escritor, const RelayNegado& mensaje) {
  if (!permitido_en_consultas(mensaje.pedido, LadoDeConsulta::servidor, true) &&
      !permitido_en_consultas(mensaje.pedido, LadoDeConsulta::programa, false)) {
    escritor.marcar_error();
    return;
  }
  const std::uint8_t motivo = static_cast<std::uint8_t>(mensaje.motivo);
  if (motivo < 1 || motivo > 8) {
    escritor.marcar_error();
    return;
  }
  escritor.escribir_u16(static_cast<std::uint16_t>(mensaje.pedido));
  escritor.escribir_u8(motivo);
}

void leer(Lector& lector, RelayNegado& mensaje) {
  mensaje.pedido = static_cast<TipoMensaje>(lector.leer_u16());
  const std::uint8_t motivo = lector.leer_u8();
  if (!permitido_en_consultas(mensaje.pedido, LadoDeConsulta::servidor, true) &&
      !permitido_en_consultas(mensaje.pedido, LadoDeConsulta::programa, false)) {
    lector.marcar_error();
    return;
  }
  if (motivo < 1 || motivo > 8) {
    lector.marcar_error();
    return;
  }
  mensaje.motivo = static_cast<MotivoRelay>(motivo);
}

}
