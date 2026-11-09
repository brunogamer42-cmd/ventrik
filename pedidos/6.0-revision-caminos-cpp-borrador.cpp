#include "common/protocol/caminos.h"

#include <algorithm>
#include <cctype> // Para std::isxdigit

#include "common/texto.h"

namespace ventrik::protocolo {

static bool todos_ceros(const std::array<std::uint8_t, 16>& bytes, std::size_t desde, std::size_t hasta) {
  for (std::size_t i = desde; i < hasta; ++i) {
    if (bytes[i] != 0) {
      return false;
    }
  }
  return true;
}

static std::uint32_t ipv4_desde_bytes(const std::array<std::uint8_t, 16>& bytes, std::size_t inicio) {
  return (static_cast<std::uint32_t>(bytes[inicio]) << 24) |
         (static_cast<std::uint32_t>(bytes[inicio + 1]) << 16) |
         (static_cast<std::uint32_t>(bytes[inicio + 2]) << 8) |
         static_cast<std::uint32_t>(bytes[inicio + 3]);
}

static bool ipv4_aceptable_para_relay(std::uint32_t ipv4) {
  if (ipv4 == 0) { // 0.0.0.0
    return false;
  }
  if ((ipv4 >> 28) == 0xE) { // 224.0.0.0/4 multicast
    return false;
  }
  if (ipv4 == 0xFFFFFFFF) { // 255.255.255.255 broadcast
    return false;
  }
  return true; // Loopback y privadas sí valen aquí
}

static bool es_ipv4_aceptable(const red::Direccion& ip, const ReglasDeEnlace& reglas) {
  const bool propia = std::any_of(reglas.redes.begin(), reglas.redes.end(),
    [&ip](const red::Subred& subred) { return red::en_la_subred(ip, subred); });

  if ((ip.ipv4 >> 24) == 0) { // 0.0.0.0/8
    return false;
  }
  if ((ip.ipv4 >> 24) == 127) { // 127.0.0.0/8 loopback
    return reglas.permitir_esta_pc;
  }
  if ((ip.ipv4 >> 28) == 0xE) { // 224.0.0.0/4 multicast
    return false;
  }
  if (ip.ipv4 == 0xFFFFFFFF) { // 255.255.255.255 broadcast
    return false;
  }
  if ((ip.ipv4 >> 24) == 10 || (ip.ipv4 >> 20) == 0xAC1 || // 10/8, 172.16/12
      (ip.ipv4 >> 16) == 0xC0A8 || (ip.ipv4 >> 16) == 0xA9FE || // 192.168/16, 169.254/16
      (ip.ipv4 >> 22) == 0x191) { // 100.64/10
    return propia;
  }
  return true;
}

static void leer_resto_de_direccion(Lector& lector, std::uint8_t familia, red::Direccion& direccion) {
  direccion.familia = static_cast<red::Familia>(familia);
  if (familia == static_cast<std::uint8_t>(red::Familia::ipv4)) {
    direccion.ipv4 = lector.leer_u32();
  } else {
    gsl::span<const std::uint8_t> ipv6 = lector.leer_bytes(16);
    if (ipv6.size() != 16) {
      lector.marcar_error();
      return;
    }
    std::copy(ipv6.begin(), ipv6.end(), direccion.ipv6.begin());
    // Rechazar ::ffff:0:0/96
    if (todos_ceros(direccion.ipv6, 0, 10) && direccion.ipv6[10] == 0xFF && direccion.ipv6[11] == 0xFF) {
      lector.marcar_error();
      return;
    }
  }
  direccion.puerto = lector.leer_u16();
  direccion.zona = 0;
}

void escribir_direccion(Escritor& escritor, const red::Direccion& direccion) {
  if (direccion.familia != red::Familia::ipv4 && direccion.familia != red::Familia::ipv6) {
    escritor.marcar_error();
    return;
  }
  if (direccion.familia == red::Familia::ipv6 && direccion.zona != 0) {
    escritor.marcar_error();
    return;
  }
  const red::Direccion normal = red::normalizada(direccion);
  escritor.escribir_u8(static_cast<std::uint8_t>(normal.familia));
  if (normal.familia == red::Familia::ipv4) {
    escritor.escribir_u32(normal.ipv4);
  } else {
    escritor.escribir_bytes(normal.ipv6);
  }
  escritor.escribir_u16(normal.puerto);
}

void leer_direccion(Lector& lector, red::Direccion& direccion) {
  direccion = red::Direccion{};
  std::uint8_t familia = lector.leer_u8();
  if (familia != static_cast<std::uint8_t>(red::Familia::ipv4) &&
      familia != static_cast<std::uint8_t>(red::Familia::ipv6)) {
    lector.marcar_error();
    return;
  }
  leer_resto_de_direccion(lector, familia, direccion);
}

void escribir_camino(Escritor& escritor, const Camino& camino) {
  if (camino.tipo == TipoDeCamino::nombre) {
    if (!es_nombre_de_host_valido(camino.nombre)) {
      escritor.marcar_error();
      return;
    }
    escritor.escribir_u8(1);
    escritor.escribir_texto(camino.nombre, kMaximoBytesNombreDeHost);
    escritor.escribir_u16(camino.direccion.puerto);
  } else if (camino.tipo == TipoDeCamino::ipv4) {
    if (camino.direccion.familia != red::Familia::ipv4) {
      escritor.marcar_error();
      return;
    }
    escribir_direccion(escritor, camino.direccion);
  } else if (camino.tipo == TipoDeCamino::ipv6) {
    if (camino.direccion.familia != red::Familia::ipv6) {
      escritor.marcar_error();
      return;
    }
    escribir_direccion(escritor, camino.direccion);
  } else {
    escritor.marcar_error();
  }
}

void leer_camino(Lector& lector, Camino& camino) {
  camino = Camino{};
  std::uint8_t tipo = lector.leer_u8();
  if (tipo == static_cast<std::uint8_t>(TipoDeCamino::ipv4) ||
      tipo == static_cast<std::uint8_t>(TipoDeCamino::ipv6)) {
    camino.tipo = static_cast<TipoDeCamino>(tipo);
    leer_resto_de_direccion(lector, tipo, camino.direccion);
  } else if (tipo == static_cast<std::uint8_t>(TipoDeCamino::nombre)) {
    camino.tipo = TipoDeCamino::nombre;
    camino.nombre = lector.leer_texto(kMaximoBytesNombreDeHost);
    if (!es_nombre_de_host_valido(camino.nombre)) {
      lector.marcar_error();
      return;
    }
    camino.direccion.puerto = lector.leer_u16();
  } else {
    lector.marcar_error();
  }
}

void escribir_relay(Escritor& escritor, const RelayConocido& relay) {
  if (!relay.nombre.empty() && !es_nombre_valido(relay.nombre)) {
    escritor.marcar_error();
    return;
  }
  escritor.escribir_texto(relay.nombre, kMaximoBytesNombreRelay);
  escribir_camino(escritor, relay.camino);
  escritor.escribir_bytes(relay.huella);
}

void leer_relay(Lector& lector, RelayConocido& relay) {
  relay = RelayConocido{};
  relay.nombre = lector.leer_texto(kMaximoBytesNombreRelay);
  if (!relay.nombre.empty() && !es_nombre_valido(relay.nombre)) {
    lector.marcar_error();
    return;
  }
  leer_camino(lector, relay.camino);
  if (!lector.ok()) {
    return;
  }
  gsl::span<const std::uint8_t> huella = lector.leer_bytes(32);
  if (huella.size() != 32) {
    lector.marcar_error();
    return;
  }
  std::copy(huella.begin(), huella.end(), relay.huella.begin());
}

void escribir_caminos(Escritor& escritor, const Caminos& caminos) {
  if (caminos.directos.size() > kMaximoCaminosDirectos) {
    escritor.marcar_error();
    return;
  }
  escritor.escribir_u8(static_cast<std::uint8_t>(caminos.directos.size()));
  for (const auto& camino : caminos.directos) {
    escribir_camino(escritor, camino);
    if (!escritor.ok()) {
      return;
    }
  }
  escritor.escribir_booleano(caminos.relay.has_value());
  if (caminos.relay.has_value()) {
    escribir_relay(escritor, caminos.relay.value());
  }
}

void leer_caminos(Lector& lector, Caminos& caminos) {
  caminos = Caminos{};
  std::uint8_t cantidad = lector.leer_u8();
  if (static_cast<std::size_t>(cantidad) > kMaximoCaminosDirectos) {
    lector.marcar_error();
    return;
  }
  for (std::uint8_t i = 0; i < cantidad; ++i) {
    Camino camino;
    leer_camino(lector, camino);
    if (!lector.ok()) {
      return;
    }
    caminos.directos.push_back(camino);
  }
  bool hay_relay = lector.leer_booleano();
  if (hay_relay) {
    RelayConocido relay;
    leer_relay(lector, relay);
    if (!lector.ok()) {
      return;
    }
    caminos.relay = relay;
  }
}

void escribir_config_de_red(Escritor& escritor, const ConfigDeRed& config) {
  if (!es_config_de_red_valida(config)) {
    escritor.marcar_error();
    return;
  }
  escritor.escribir_u16(config.puerto);
  escritor.escribir_texto(config.placa, kMaximoBytesPlaca);
  escritor.escribir_booleano(config.upnp);
  escritor.escribir_booleano(config.usar_relay);
  escritor.escribir_booleano(config.ocultar_ip);
  escritor.escribir_u8(static_cast<std::uint8_t>(config.relays.size()));
  for (const auto& relay : config.relays) {
    escribir_relay(escritor, relay);
    if (!escritor.ok()) {
      return;
    }
  }
  escritor.escribir_booleano(config.aparecer_en_red_local);
  escritor.escribir_booleano(config.abrir_en_redes_publicas);
  escritor.escribir_booleano(config.solo_con_invitacion);
}

void leer_config_de_red(Lector& lector, ConfigDeRed& config) {
  config = ConfigDeRed{};
  config.puerto = lector.leer_u16();
  config.placa = lector.leer_texto(kMaximoBytesPlaca);
  config.upnp = lector.leer_booleano();
  config.usar_relay = lector.leer_booleano();
  config.ocultar_ip = lector.leer_booleano();
  std::uint8_t cantidad = lector.leer_u8();
  if (static_cast<std::size_t>(cantidad) > kMaximoRelays) {
    lector.marcar_error();
    return;
  }
  for (std::uint8_t i = 0; i < cantidad; ++i) {
    RelayConocido relay;
    leer_relay(lector, relay);
    if (!lector.ok()) {
      return;
    }
    config.relays.push_back(relay);
  }
  config.aparecer_en_red_local = lector.leer_booleano();
  config.abrir_en_redes_publicas = lector.leer_booleano();
  config.solo_con_invitacion = lector.leer_booleano();

  if (lector.ok() && !es_config_de_red_valida(config)) {
    lector.marcar_error();
  }
}

bool es_nombre_de_host_valido(std::string_view nombre) {
  if (nombre.empty() || nombre.size() > kMaximoBytesNombreDeHost) {
    return false;
  }

  bool tiene_punto = false;
  bool solo_digitos_o_puntos = true;
  std::size_t inicio_parte = 0;

  for (std::size_t i = 0; i <= nombre.size(); ++i) {
    if (i == nombre.size() || nombre[i] == '.') {
      std::size_t largo = i - inicio_parte;
      if (largo == 0 || largo > 63) {
        return false;
      }
      if (nombre[inicio_parte] == '-' || nombre[i - 1] == '-') {
        return false;
      }
      if (i < nombre.size()) {
        tiene_punto = true;
      }
      inicio_parte = i + 1;
    } else {
      char c = nombre[i];
      if (c >= 'a' && c <= 'z') {
        solo_digitos_o_puntos = false;
      } else if (c >= '0' && c <= '9') {
      } else if (c == '-') {
        solo_digitos_o_puntos = false;
      } else {
        return false;
      }
    }
  }

  if (!tiene_punto) {
    return false;
  }
  if (solo_digitos_o_puntos) {
    return false;
  }
  if (nombre == "localhost") {
    return false;
  }
  if (nombre.size() >= 10 && nombre.substr(nombre.size() - 10) == ".localhost") {
    return false;
  }

  // Validar la última parte del nombre
  std::size_t posicion_punto = nombre.rfind('.');
  std::string_view ultima = nombre;
  if (posicion_punto != std::string_view::npos) {
    ultima = nombre.substr(posicion_punto + 1);
  }

  // Si la última parte es solo cifras 0-9
  bool solo_digitos = true;
  for (char c : ultima) {
    if (c < '0' || c > '9') {
      solo_digitos = false;
      break;
    }
  }
  if (solo_digitos) {
    return false;
  }

  // Si la última parte es "0x" seguido de cero o más cifras hexadecimales
  if (ultima.size() >= 2 && ultima[0] == '0' && ultima[1] == 'x') {
    bool hay_digitos_hex = false;
    bool todo_hex = true;
    for (std::size_t i = 2; i < ultima.size(); ++i) {
      char c = ultima[i];
      if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) {
        todo_hex = false;
        break;
      }
      hay_digitos_hex = true;
    }
    // Rechazar solo si es "0x" seguido de AL MENOS UN dígito hexadecimal y todo es hex.
    // Ejemplos como "a.0x" (sin dígitos hex) deben ser válidos.
    if (todo_hex && hay_digitos_hex) {
      return false;
    }
  }

  return true;
}

bool es_config_de_red_valida(const ConfigDeRed& config) {
  if (config.puerto < 1024) {
    return false;
  }
  if (!es_texto_valido(config.placa, kMaximoBytesPlaca)) {
    return false;
  }
  if (config.relays.size() > kMaximoRelays) {
    return false;
  }
  for (std::size_t i = 0; i < config.relays.size(); ++i) {
    const auto& relay = config.relays[i];
    if (!relay.nombre.empty() && !es_nombre_valido(relay.nombre)) {
      return false;
    }
    // El puerto del camino del relay debe ser >= 1024
    if (relay.camino.direccion.puerto < 1024) {
      return false;
    }
    if (relay.camino.tipo == TipoDeCamino::nombre) {
      if (!es_nombre_de_host_valido(relay.camino.nombre)) {
        return false;
      }
    } else if (relay.camino.tipo == TipoDeCamino::ipv4) {
      if (relay.camino.direccion.familia != red::Familia::ipv4) {
        return false;
      }
      if (relay.camino.direccion.zona != 0) {
        return false;
      }
      const red::Direccion normal = red::normalizada(relay.camino.direccion);
      if (!ipv4_aceptable_para_relay(normal.ipv4)) {
        return false;
      }
    } else if (relay.camino.tipo == TipoDeCamino::ipv6) {
      if (relay.camino.direccion.familia != red::Familia::ipv6) {
        return false;
      }
      if (relay.camino.direccion.zona != 0) {
        return false;
      }
      const red::Direccion normal = red::normalizada(relay.camino.direccion);
      if (normal.familia == red::Familia::ipv4) { // Puede ser IPv4 después de normalizar
        if (!ipv4_aceptable_para_relay(normal.ipv4)) {
          return false;
        }
      } else { // Sigue siendo IPv6
        if (todos_ceros(normal.ipv6, 0, 16)) { // ::
          return false;
        }
        if (normal.ipv6[0] == 0xFF) { // ff00::/8 multicast
          return false;
        }
        // fec0::/10 nunca vale
        if (normal.ipv6[0] == 0xFE && (normal.ipv6[1] & 0xC0) == 0xC0) {
          return false;
        }
      }
    } else {
      return false;
    }
    for (std::size_t j = 0; j < i; ++j) {
      if (config.relays[j].huella == relay.huella) {
        return false;
      }
    }
  }
  if (config.ocultar_ip && (!config.usar_relay || config.relays.empty())) {
    return false;
  }
  return true;
}

bool es_direccion_aceptable(const red::Direccion& direccion, const ReglasDeEnlace& reglas) {
  if (direccion.puerto < 1024) {
    return false;
  }
  const red::Direccion ip = red::normalizada(direccion);

  if (ip.familia == red::Familia::ipv4) {
    return es_ipv4_aceptable(ip, reglas);
  }

  // Lógica para IPv6
  if (todos_ceros(ip.ipv6, 0, 16)) { // :: nunca
    return false;
  }
  bool es_loopback = true;
  for (std::size_t i = 0; i < 15; ++i) {
    if (ip.ipv6[i] != 0) {
      es_loopback = false;
      break;
    }
  }
  if (es_loopback && ip.ipv6[15] == 1) { // ::1 solo con permitir_esta_pc
    return reglas.permitir_esta_pc;
  }
  if (ip.ipv6[0] == 0xFF) { // ff00::/8 nunca
    return false;
  }
  // fec0::/10 nunca vale
  if (ip.ipv6[0] == 0xFE && (ip.ipv6[1] & 0xC0) == 0xC0) {
    return false;
  }

  // IPv6 con IPv4 adentro
  // Compatible con IPv4, ::/96 (bytes 0 a 11 en cero y no es :: ni ::1)
  // De hecho, requiere bytes 0-9 en cero y bytes 10-11 en 0xFF para ser ::ffff:0:0/96
  if (todos_ceros(ip.ipv6, 0, 10) && ip.ipv6[10] == 0xFF && ip.ipv6[11] == 0xFF) {
    red::Direccion ipv4_dir = red::Direccion{};
    ipv4_dir.familia = red::Familia::ipv4;
    ipv4_dir.ipv4 = ipv4_desde_bytes(ip.ipv6, 12);
    ipv4_dir.puerto = ip.puerto;
    return es_direccion_aceptable(ipv4_dir, reglas);
  }
  // NAT64, 64:ff9b::/96
  if (ip.ipv6[0] == 0x00 && ip.ipv6[1] == 0x64 && ip.ipv6[2] == 0xFF && ip.ipv6[3] == 0x9B &&
      todos_ceros(ip.ipv6, 4, 12)) {
    red::Direccion ipv4_dir = red::Direccion{};
    ipv4_dir.familia = red::Familia::ipv4;
    ipv4_dir.ipv4 = ipv4_desde_bytes(ip.ipv6, 12);
    ipv4_dir.puerto = ip.puerto;
    return es_direccion_aceptable(ipv4_dir, reglas);
  }
  // 6to4, 2002::/16
  if (ip.ipv6[0] == 0x20 && ip.ipv6[1] == 0x02) {
    red::Direccion ipv4_dir = red::Direccion{};
    ipv4_dir.familia = red::Familia::ipv4;
    ipv4_dir.ipv4 = ipv4_desde_bytes(ip.ipv6, 2);
    ipv4_dir.puerto = ip.puerto;
    return es_direccion_aceptable(ipv4_dir, reglas);
  }

  const bool propia = std::any_of(reglas.redes.begin(), reglas.redes.end(),
    [&ip](const red::Subred& subred) { return red::en_la_subred(ip, subred); });

  // fc00::/7 y fe80::/10 solo si caen en reglas.redes
  if ((ip.ipv6[0] & 0xFE) == 0xFC || // fc00::/7 (ULA)
      (ip.ipv6[0] == 0xFE && (ip.ipv6[1] & 0xC0) == 0x80)) { // fe80::/10 (Link-local)
    return propia;
  }
  return true; // El resto vale
}

}
