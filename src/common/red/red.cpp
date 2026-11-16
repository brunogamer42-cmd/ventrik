#include "common/red/red.h"

#include <algorithm>
#include <array>
#include <memory>

#include <winsock2.h>
#include <ws2tcpip.h>

#include <qos2.h>

#include "common/antivirus/caja.h"
#include "common/proceso.h"
#include "common/sistema.h"

namespace ventrik::red {
namespace {
constexpr int kColaDeEspera = 64;
constexpr int kBufferUdp = 256 * 1024;
constexpr DWORD kDscpDeVoz = 46;
constexpr DWORD kSinAvisoDePuertoCerrado = _WSAIOW(IOC_VENDOR, 12);
constexpr DWORD kSinAvisoDeRedCaida = _WSAIOW(IOC_VENDOR, 15);

std::optional<std::uint32_t> leer_numero(std::string_view& texto, std::size_t digitos,
                                         std::uint32_t maximo) {
  std::size_t usados = 0;
  std::uint32_t valor = 0;
  while (usados < texto.size() && texto[usados] >= '0' && texto[usados] <= '9') {
    if (usados == digitos || (usados == 1 && valor == 0)) {
      return std::nullopt;
    }
    valor = valor * 10 + static_cast<std::uint32_t>(texto[usados] - '0');
    ++usados;
  }
  if (usados == 0 || valor > maximo) {
    return std::nullopt;
  }
  texto.remove_prefix(usados);
  return valor;
}

bool es_hexadecimal(char c) {
  return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}

int valor_hexadecimal(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  return c - 'A' + 10;
}

bool es_mapeada_ipv4(const std::array<std::uint8_t, 16>& bytes) {
  for (std::size_t i = 0; i < 10; ++i) {
    if (bytes[i] != 0) return false;
  }
  return bytes[10] == 0xFF && bytes[11] == 0xFF;
}

std::string hex_minusculas(std::uint16_t valor) {
  if (valor == 0) return "0";
  const char* digitos = "0123456789abcdef";
  char temporal[4];
  int largo = 0;
  std::uint16_t v = valor;
  while (v > 0) {
    temporal[largo++] = digitos[v & 0xF];
    v >>= 4;
  }
  std::string resultado;
  for (int i = largo - 1; i >= 0; --i) {
    resultado.push_back(temporal[i]);
  }
  return resultado;
}

struct Armado {
  sockaddr_storage datos{};
  int largo = 0;
};

Armado a_sockaddr(const Direccion& original) {
  const Direccion direccion = normalizada(original);
  Armado resultado;
  if (direccion.familia == Familia::ipv6) {
    sockaddr_in6 destino = {};
    destino.sin6_family = AF_INET6;
    destino.sin6_port = htons(direccion.puerto);
    std::copy(direccion.ipv6.begin(), direccion.ipv6.end(), destino.sin6_addr.s6_addr);
    destino.sin6_scope_id = direccion.zona;
    std::copy(reinterpret_cast<const std::uint8_t*>(&destino),
              reinterpret_cast<const std::uint8_t*>(&destino) + sizeof(destino),
              reinterpret_cast<std::uint8_t*>(&resultado.datos));
    resultado.largo = sizeof(sockaddr_in6);
  } else {
    sockaddr_in destino = {};
    destino.sin_family = AF_INET;
    destino.sin_port = htons(direccion.puerto);
    destino.sin_addr.s_addr = htonl(direccion.ipv4);
    std::copy(reinterpret_cast<const std::uint8_t*>(&destino),
              reinterpret_cast<const std::uint8_t*>(&destino) + sizeof(destino),
              reinterpret_cast<std::uint8_t*>(&resultado.datos));
    resultado.largo = sizeof(sockaddr_in);
  }
  return resultado;
}

Direccion de_sockaddr(const sockaddr_storage& origen) {
  if (origen.ss_family == AF_INET6) {
    sockaddr_in6 fuente = {};
    std::copy(reinterpret_cast<const std::uint8_t*>(&origen),
              reinterpret_cast<const std::uint8_t*>(&origen) + sizeof(fuente),
              reinterpret_cast<std::uint8_t*>(&fuente));
    Direccion resultado;
    resultado.familia = Familia::ipv6;
    resultado.puerto = ntohs(fuente.sin6_port);
    std::copy(fuente.sin6_addr.s6_addr, fuente.sin6_addr.s6_addr + 16, resultado.ipv6.begin());
    resultado.zona = fuente.sin6_scope_id;
    return resultado;
  }
  if (origen.ss_family == AF_INET) {
    sockaddr_in fuente = {};
    std::copy(reinterpret_cast<const std::uint8_t*>(&origen),
              reinterpret_cast<const std::uint8_t*>(&origen) + sizeof(fuente),
              reinterpret_cast<std::uint8_t*>(&fuente));
    return Direccion{ntohl(fuente.sin_addr.s_addr), ntohs(fuente.sin_port)};
  }
  return Direccion{0, 0};
}

bool familia_conocida(const sockaddr_storage& origen) {
  return origen.ss_family == AF_INET || origen.ss_family == AF_INET6;
}

bool preparar(SOCKET s, bool udp = false) {
  u_long sin_trabarse = 1;
  BOOL sin_demora = TRUE;
  BOOL avisar = FALSE;
  DWORD devueltos = 0;
  if (ioctlsocket(s, FIONBIO, &sin_trabarse) != 0) {
    return false;
  }
  if (!udp) {
    return setsockopt(s, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char*>(&sin_demora),
                      sizeof(sin_demora)) == 0;
  }
  for (const DWORD aviso : {kSinAvisoDePuertoCerrado, kSinAvisoDeRedCaida}) {
    WSAIoctl(s, aviso, &avisar, sizeof(avisar), nullptr, 0, &devueltos, nullptr, nullptr);
  }
  setsockopt(s, SOL_SOCKET, SO_RCVBUF, reinterpret_cast<const char*>(&kBufferUdp),
             sizeof(kBufferUdp));
  return true;
}

Espera esperar_socket(SOCKET s, bool para_leer, bool para_escribir, bool ver_fallas,
                           std::chrono::milliseconds tiempo, const Socket* cancelar) {
  fd_set lectura;
  fd_set escritura;
  fd_set falla;
  FD_ZERO(&lectura);
  FD_ZERO(&escritura);
  FD_ZERO(&falla);
  if (para_leer) {
    FD_SET(s, &lectura);
  }
  if (para_escribir) {
    FD_SET(s, &escritura);
  }
  if (ver_fallas) {
    FD_SET(s, &falla);
  }
  if (cancelar != nullptr) {
    FD_SET(static_cast<SOCKET>(cancelar->get()), &lectura);
  }
  const auto milisegundos = tiempo.count() < 0 ? 0 : tiempo.count();
  timeval espera = {};
  espera.tv_sec = static_cast<long>(milisegundos / 1000);
  espera.tv_usec = static_cast<long>((milisegundos % 1000) * 1000);
  const int listos = select(0, &lectura, &escritura, &falla, &espera);
  if (listos < 0 || FD_ISSET(s, &falla) ||
      (cancelar != nullptr && FD_ISSET(static_cast<SOCKET>(cancelar->get()), &lectura))) {
    return Espera::error;
  }
  return listos == 0 ? Espera::tiempo_vencido : Espera::lista;
}

template <typename Crear>
Socket sin_herencia(Crear crear) {
  static const bool xp = es_windows_xp();
  const auto armar = [&crear]() -> Socket {
    Socket nuevo(crear());
    if (nuevo.valido() && SetHandleInformation(reinterpret_cast<HANDLE>(nuevo.get()), HANDLE_FLAG_INHERIT, 0) == 0) {
      return Socket();
    }
    return nuevo;
  };
  if (xp) {
    const antivirus::CandadoDeProcesos candado;
    return armar();
  }
  return armar();
}

Socket nuevo_socket(Familia familia, bool udp = false) {
  const int af = familia == Familia::ipv6 ? AF_INET6 : AF_INET;
  Socket nuevo = sin_herencia(
      [af, udp] { return socket(af, udp ? SOCK_DGRAM : SOCK_STREAM, udp ? IPPROTO_UDP : IPPROTO_TCP); });
  if (!nuevo.valido() || !preparar(nuevo.get(), udp)) {
    return Socket();
  }
  if (familia == Familia::ipv6) {
    const DWORD solo_v6 = 1;
    setsockopt(nuevo.get(), IPPROTO_IPV6, IPV6_V6ONLY, reinterpret_cast<const char*>(&solo_v6), sizeof(solo_v6));
  }
  return nuevo;
}

bool atar(const Socket& cual, const Direccion& donde) {
  if (!cual.valido()) {
    return false;
  }
  BOOL exclusivo = TRUE;
  setsockopt(cual.get(), SOL_SOCKET, SO_EXCLUSIVEADDRUSE, reinterpret_cast<const char*>(&exclusivo),
             sizeof(exclusivo));
  const Armado armado = a_sockaddr(donde);
  return bind(cual.get(), reinterpret_cast<const sockaddr*>(&armado.datos), armado.largo) == 0;
}

void cortar_sin_aviso(SOCKET socket) {
  linger corte{};
  corte.l_onoff = 1;
  corte.l_linger = 0;
  setsockopt(socket, SOL_SOCKET, SO_LINGER, reinterpret_cast<const char*>(&corte), sizeof(corte));
}

}

bool operator==(const Direccion& a, const Direccion& b) {
  if (a.familia != b.familia || a.puerto != b.puerto) {
    return false;
  }
  if (a.familia == Familia::ipv4) {
    return a.ipv4 == b.ipv4;
  }
  return a.ipv6 == b.ipv6 && a.zona == b.zona;
}

bool operator!=(const Direccion& a, const Direccion& b) {
  return !(a == b);
}

Direccion normalizada(const Direccion& direccion) {
  if (direccion.familia == Familia::ipv6 && es_mapeada_ipv4(direccion.ipv6)) {
    Direccion resultado;
    resultado.familia = Familia::ipv4;
    resultado.puerto = direccion.puerto;
    resultado.ipv4 = (static_cast<std::uint32_t>(direccion.ipv6[12]) << 24) |
                     (static_cast<std::uint32_t>(direccion.ipv6[13]) << 16) |
                     (static_cast<std::uint32_t>(direccion.ipv6[14]) << 8) |
                     static_cast<std::uint32_t>(direccion.ipv6[15]);
    return resultado;
  }
  return direccion;
}

bool misma_ip(const Direccion& a, const Direccion& b) {
  const Direccion a_norm = normalizada(a);
  const Direccion b_norm = normalizada(b);
  if (a_norm.familia != b_norm.familia) {
    return false;
  }
  if (a_norm.familia == Familia::ipv4) {
    return a_norm.ipv4 == b_norm.ipv4;
  }
  return a_norm.ipv6 == b_norm.ipv6 && a_norm.zona == b_norm.zona;
}

ClaveDeIp clave_de_ip(const Direccion& direccion) {
  ClaveDeIp clave{};
  if (direccion.familia == Familia::ipv6) {
    clave = direccion.ipv6;
  } else {
    clave[10] = 0xFF;
    clave[11] = 0xFF;
    clave[12] = static_cast<std::uint8_t>((direccion.ipv4 >> 24) & 0xFF);
    clave[13] = static_cast<std::uint8_t>((direccion.ipv4 >> 16) & 0xFF);
    clave[14] = static_cast<std::uint8_t>((direccion.ipv4 >> 8) & 0xFF);
    clave[15] = static_cast<std::uint8_t>(direccion.ipv4 & 0xFF);
  }
  return clave;
}

bool en_la_subred(const Direccion& direccion, const Subred& subred) {
  const Direccion dir_norm = normalizada(direccion);
  const Direccion sub_norm = normalizada(subred.direccion);
  if (dir_norm.familia != sub_norm.familia) {
    return false;
  }
  if (dir_norm.familia == Familia::ipv4) {
    if (subred.prefijo > 32) return false;
    if (subred.prefijo == 0) return true;
    const std::uint32_t mascara = 0xFFFFFFFFu << (32 - static_cast<unsigned>(subred.prefijo));
    return (dir_norm.ipv4 & mascara) == (sub_norm.ipv4 & mascara);
  }
  if (subred.prefijo > 128) return false;
  if (subred.prefijo == 0) return true;
  std::uint8_t restantes = subred.prefijo;
  for (std::size_t i = 0; i < 16; ++i) {
    std::uint8_t bits = restantes >= 8 ? 8 : restantes;
    std::uint8_t mascara = bits == 0 ? 0 : static_cast<std::uint8_t>(0xFFu << (8 - bits));
    if ((dir_norm.ipv6[i] & mascara) != (sub_norm.ipv6[i] & mascara)) {
      return false;
    }
    if (restantes <= 8) {
      break;
    }
    restantes = static_cast<std::uint8_t>(restantes - 8);
  }
  return true;
}

bool es_de_red_local(const Direccion& direccion) {
  const Direccion ip = normalizada(direccion);
  if (ip.familia == Familia::ipv4) {
    const std::uint32_t v = ip.ipv4;
    if ((v >> 24) == 10) return true;
    if ((v >> 24) == 127) return true;
    if ((v >> 20) == 0xAC1) return true;
    if ((v >> 16) == 0xC0A8) return true;
    if ((v >> 16) == 0xA9FE) return true;
    return false;
  }
  if (ip.ipv6[0] == 0 && ip.ipv6[1] == 0 && ip.ipv6[2] == 0 && ip.ipv6[3] == 0 &&
      ip.ipv6[4] == 0 && ip.ipv6[5] == 0 && ip.ipv6[6] == 0 && ip.ipv6[7] == 0 &&
      ip.ipv6[8] == 0 && ip.ipv6[9] == 0 && ip.ipv6[10] == 0 && ip.ipv6[11] == 0 &&
      ip.ipv6[12] == 0 && ip.ipv6[13] == 0 && ip.ipv6[14] == 0 && ip.ipv6[15] == 1) {
    return true;
  }
  if (ip.ipv6[0] == 0xFE && (ip.ipv6[1] & 0xC0) == 0x80) {
    return true;
  }
  if ((ip.ipv6[0] & 0xFE) == 0xFC) {
    return true;
  }
  return false;
}

std::optional<Direccion> difusion(const Subred& subred, std::uint16_t puerto) {
  const Direccion ip = normalizada(subred.direccion);
  if (ip.familia != Familia::ipv4) {
    return std::nullopt;
  }
  if (subred.prefijo < 8 || subred.prefijo > 30) {
    return std::nullopt;
  }
  const std::uint32_t mascara = 0xFFFFFFFFu << (32 - static_cast<unsigned>(subred.prefijo));
  return Direccion{ip.ipv4 | ~mascara, puerto};
}

std::optional<std::array<std::uint8_t, 16>> leer_ipv6(std::string_view texto) {
  if (texto.find('.') != std::string_view::npos) {
    if (texto.size() < 8 || texto[0] != ':' || texto[1] != ':') {
      return std::nullopt;
    }
    for (std::size_t k = 2; k < 6; ++k) {
      if (texto[k] != 'f' && texto[k] != 'F') {
        return std::nullopt;
      }
    }
    if (texto[6] != ':') {
      return std::nullopt;
    }
    std::string_view resto = texto.substr(7);
    std::uint8_t octetos[4] = {0, 0, 0, 0};
    std::string_view v = resto;
    for (int parte = 0; parte < 4; ++parte) {
      if (parte > 0) {
        if (v.empty() || v.front() != '.') {
          return std::nullopt;
        }
        v.remove_prefix(1);
      }
      const auto valor = leer_numero(v, 3, 255);
      if (!valor) {
        return std::nullopt;
      }
      octetos[parte] = static_cast<std::uint8_t>(*valor);
    }
    if (!v.empty()) {
      return std::nullopt;
    }
    std::array<std::uint8_t, 16> bytes{};
    bytes[10] = 0xFF;
    bytes[11] = 0xFF;
    bytes[12] = octetos[0];
    bytes[13] = octetos[1];
    bytes[14] = octetos[2];
    bytes[15] = octetos[3];
    return bytes;
  }

  std::array<std::uint8_t, 16> bytes{};
  std::array<std::uint16_t, 8> grupos{};
  int especificados = 0;
  bool doble = false;
  int posicion_doble = 0;
  std::size_t i = 0;
  const std::size_t n = texto.size();
  while (i < n) {
    if (i + 1 < n && texto[i] == ':' && texto[i + 1] == ':') {
      if (doble) {
        return std::nullopt;
      }
      doble = true;
      posicion_doble = especificados;
      i += 2;
      continue;
    }
    if (!es_hexadecimal(texto[i])) {
      return std::nullopt;
    }
    std::uint32_t valor = 0;
    int digitos = 0;
    while (i < n && es_hexadecimal(texto[i])) {
      valor = valor * 16 + static_cast<std::uint32_t>(valor_hexadecimal(texto[i]));
      ++digitos;
      ++i;
      if (digitos > 4) {
        return std::nullopt;
      }
    }
    if (especificados >= 8) {
      return std::nullopt;
    }
    grupos[especificados++] = static_cast<std::uint16_t>(valor);
    if (i == n) {
      break;
    }
    if (texto[i] != ':') {
      return std::nullopt;
    }
    if (i + 1 < n && texto[i + 1] == ':') {
      continue;
    }
    ++i;
    if (i == n) {
      return std::nullopt;
    }
  }

  std::array<std::uint16_t, 8> completos{};
  if (doble) {
    if (especificados > 7) {
      return std::nullopt;
    }
    const int hueco = 8 - especificados;
    if (hueco < 1) {
      return std::nullopt;
    }
    int origen = 0;
    for (int j = 0; j < posicion_doble; ++j) {
      completos[j] = grupos[origen++];
    }
    for (int j = posicion_doble + hueco; j < 8; ++j) {
      completos[j] = grupos[origen++];
    }
  } else {
    if (especificados != 8) {
      return std::nullopt;
    }
    completos = grupos;
  }

  for (std::size_t j = 0; j < 8; ++j) {
    bytes[j * 2] = static_cast<std::uint8_t>(completos[j] >> 8);
    bytes[j * 2 + 1] = static_cast<std::uint8_t>(completos[j] & 0xFF);
  }
  return bytes;
}

std::string ipv6_a_texto(const std::array<std::uint8_t, 16>& bytes) {
  if (es_mapeada_ipv4(bytes)) {
    std::string texto = "::ffff:";
    texto += std::to_string(bytes[12]);
    texto.push_back('.');
    texto += std::to_string(bytes[13]);
    texto.push_back('.');
    texto += std::to_string(bytes[14]);
    texto.push_back('.');
    texto += std::to_string(bytes[15]);
    return texto;
  }

  std::array<std::uint16_t, 8> grupos{};
  for (std::size_t i = 0; i < 8; ++i) {
    grupos[i] = (static_cast<std::uint16_t>(bytes[i * 2]) << 8) | bytes[i * 2 + 1];
  }

  int mejor_inicio = -1;
  int mejor_largo = 0;
  int inicio_actual = -1;
  int largo_actual = 0;
  for (int i = 0; i <= 8; ++i) {
    if (i < 8 && grupos[i] == 0) {
      if (inicio_actual == -1) {
        inicio_actual = i;
      }
      ++largo_actual;
    } else {
      if (largo_actual > mejor_largo) {
        mejor_largo = largo_actual;
        mejor_inicio = inicio_actual;
      }
      inicio_actual = -1;
      largo_actual = 0;
    }
  }
  if (mejor_largo < 2) {
    std::string texto;
    for (int i = 0; i < 8; ++i) {
      if (i > 0) texto.push_back(':');
      texto += hex_minusculas(grupos[i]);
    }
    return texto;
  }

  std::string primera;
  for (int i = 0; i < mejor_inicio; ++i) {
    if (i > 0) primera.push_back(':');
    primera += hex_minusculas(grupos[i]);
  }
  std::string ultima;
  for (int i = mejor_inicio + mejor_largo; i < 8; ++i) {
    if (!ultima.empty()) ultima.push_back(':');
    ultima += hex_minusculas(grupos[i]);
  }
  std::string texto = primera;
  texto += "::";
  texto += ultima;
  return texto;
}

std::optional<Direccion> leer_direccion(std::string_view texto) {
  if (!texto.empty() && texto.front() == '[') {
    const std::size_t cierre = texto.find(']');
    if (cierre == std::string_view::npos || cierre < 2) {
      return std::nullopt;
    }
    std::string_view dentro = texto.substr(1, cierre - 1);
    std::string_view resto = texto.substr(cierre + 1);

    std::uint32_t zona = 0;
    const std::size_t pos_porcentaje = dentro.find('%');
    if (pos_porcentaje != std::string_view::npos) {
      if (pos_porcentaje == dentro.size() - 1) {
        return std::nullopt;
      }
      std::string_view zona_str = dentro.substr(pos_porcentaje + 1);
      if (zona_str.find('%') != std::string_view::npos) {
        return std::nullopt;
      }
      const auto zona_val = leer_numero(zona_str, 9, 999999999);
      if (!zona_val || *zona_val == 0 || !zona_str.empty()) {
        return std::nullopt;
      }
      zona = *zona_val;
      dentro = dentro.substr(0, pos_porcentaje);
    }

    const auto bytes = leer_ipv6(dentro);
    if (!bytes) {
      return std::nullopt;
    }

    std::uint16_t puerto = kPuertoPredeterminado;
    if (!resto.empty()) {
      if (resto.front() != ':') {
        return std::nullopt;
      }
      resto.remove_prefix(1);
      const auto puerto_val = leer_numero(resto, 5, 65535);
      if (!puerto_val || *puerto_val == 0 || !resto.empty()) {
        return std::nullopt;
      }
      puerto = static_cast<std::uint16_t>(*puerto_val);
    }

    Direccion dir;
    dir.familia = Familia::ipv6;
    dir.puerto = puerto;
    dir.ipv6 = *bytes;
    dir.zona = zona;
    dir.ipv4 = 0;
    return dir;
  }

  Direccion direccion;
  direccion.ipv4 = 0;
  for (int parte = 0; parte < 4; ++parte) {
    if (parte > 0) {
      if (texto.empty() || texto.front() != '.') {
        return std::nullopt;
      }
      texto.remove_prefix(1);
    }
    const auto valor = leer_numero(texto, 3, 255);
    if (!valor) {
      return std::nullopt;
    }
    direccion.ipv4 = (direccion.ipv4 << 8) | *valor;
  }
  if (!texto.empty()) {
    if (texto.front() != ':') {
      return std::nullopt;
    }
    texto.remove_prefix(1);
    const auto puerto = leer_numero(texto, 5, 65535);
    if (!puerto || *puerto == 0) {
      return std::nullopt;
    }
    direccion.puerto = static_cast<std::uint16_t>(*puerto);
  }
  if (!texto.empty()) {
    return std::nullopt;
  }
  return direccion;
}

std::string a_texto(const Direccion& direccion) {
  if (direccion.familia == Familia::ipv6) {
    std::string texto;
    texto.push_back('[');
    texto += ipv6_a_texto(direccion.ipv6);
    if (direccion.zona != 0) {
      texto.push_back('%');
      texto += std::to_string(direccion.zona);
    }
    texto += "]:";
    texto += std::to_string(direccion.puerto);
    return texto;
  }

  std::string texto;
  for (int parte = 3; parte >= 0; --parte) {
    texto += std::to_string((direccion.ipv4 >> (8 * parte)) & 0xFF);
    if (parte > 0) {
      texto.push_back('.');
    }
  }
  texto.push_back(':');
  texto += std::to_string(direccion.puerto);
  return texto;
}

Inicio::Inicio() {
  WSADATA datos = {};
  ok_ = WSAStartup(MAKEWORD(2, 2), &datos) == 0;
}

Inicio::~Inicio() {
  if (ok_) {
    WSACleanup();
  }
}

Socket::~Socket() {
  if (valido()) {
    closesocket(static_cast<SOCKET>(socket_));
  }
}

Socket& Socket::operator=(Socket&& otro) noexcept {
  if (this != &otro) {
    if (valido()) {
      closesocket(static_cast<SOCKET>(socket_));
    }
    socket_ = std::exchange(otro.socket_, kInvalido);
  }
  return *this;
}

Socket escuchar(const Direccion& donde) {
  Socket escucha = nuevo_socket(normalizada(donde).familia);
  if (!atar(escucha, donde) || listen(escucha.get(), kColaDeEspera) != 0) {
    return Socket();
  }
  return escucha;
}

Socket abrir_udp(const Direccion& donde) {
  Socket nuevo = nuevo_socket(normalizada(donde).familia, true);
  return atar(nuevo, donde) ? std::move(nuevo) : Socket();
}

Socket abrir_udp_compartido(const Direccion& donde) {
  Socket nuevo = nuevo_socket(normalizada(donde).familia, true);
  if (!nuevo.valido()) {
    return Socket();
  }
  const BOOL si = TRUE;
  if (setsockopt(nuevo.get(), SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&si), sizeof(si)) != 0) {
    return Socket();
  }
  if (setsockopt(nuevo.get(), SOL_SOCKET, SO_BROADCAST, reinterpret_cast<const char*>(&si), sizeof(si)) != 0) {
    return Socket();
  }
  const Armado armado = a_sockaddr(donde);
  if (bind(nuevo.get(), reinterpret_cast<const sockaddr*>(&armado.datos), armado.largo) != 0) {
    return Socket();
  }
  return nuevo;
}

Socket conectar_udp(const Direccion& destino, const Direccion* origen) {
  if (origen != nullptr && normalizada(*origen).familia != normalizada(destino).familia) {
    return Socket();
  }
  Socket nuevo = nuevo_socket(normalizada(destino).familia, true);
  if (!nuevo.valido() || (origen != nullptr && !atar(nuevo, *origen))) {
    return Socket();
  }
  const Armado armado = a_sockaddr(destino);
  return connect(nuevo.get(), reinterpret_cast<const sockaddr*>(&armado.datos), armado.largo) == 0
             ? std::move(nuevo)
             : Socket();
}

bool enviar_a(const Socket& cual, const Direccion& destino, gsl::span<const std::uint8_t> datos) {
  const Armado armado = a_sockaddr(destino);
  return sendto(cual.get(), reinterpret_cast<const char*>(datos.data()),
                static_cast<int>(datos.size()), 0, reinterpret_cast<const sockaddr*>(&armado.datos),
                armado.largo) == static_cast<int>(datos.size());
}

std::optional<Recibido> recibir_de(const Socket& cual, gsl::span<std::uint8_t> destino) {
  sockaddr_storage origen = {};
  int largo = sizeof(origen);
  const int leidos = recvfrom(cual.get(), reinterpret_cast<char*>(destino.data()),
                              static_cast<int>(destino.size()), 0,
                              reinterpret_cast<sockaddr*>(&origen), &largo);
  if (leidos >= 0) {
    return Recibido{static_cast<std::size_t>(leidos), de_sockaddr(origen)};
  }
  const int error = WSAGetLastError();
  if (error == WSAECONNRESET || error == WSAENETRESET || error == WSAEMSGSIZE) {
    return Recibido{0, de_sockaddr(origen)};
  }
  return std::nullopt;
}

std::optional<Direccion> direccion_local(const Socket& cual) {
  sockaddr_storage local = {};
  int largo = sizeof(local);
  if (getsockname(cual.get(), reinterpret_cast<sockaddr*>(&local), &largo) != 0 ||
      !familia_conocida(local)) {
    return std::nullopt;
  }
  return de_sockaddr(local);
}

std::optional<std::pair<Socket, Direccion>> aceptar(const Socket& escucha, bool& fallo) {
  fallo = false;
  for (int intento = 0; intento < kColaDeEspera; ++intento) {
    sockaddr_storage origen = {};
    int largo = sizeof(origen);
    int error = 0;
    Socket nuevo = sin_herencia([&] {
      const SOCKET s = accept(escucha.get(), reinterpret_cast<sockaddr*>(&origen), &largo);
      error = s == INVALID_SOCKET ? WSAGetLastError() : 0;
      return s;
    });
    if (!nuevo.valido()) {
      if (error == WSAECONNRESET || error == WSAECONNABORTED) {
        continue;
      }
      fallo = error != WSAEWOULDBLOCK;
      return std::nullopt;
    }
    if (!familia_conocida(origen) || !preparar(nuevo.get())) {
      return std::nullopt;
    }
    return std::make_pair(std::move(nuevo), de_sockaddr(origen));
  }
  return std::nullopt;
}

Socket conectar(const Direccion& destino, std::chrono::milliseconds tiempo, const Socket* cancelar,
                const Direccion* origen) {
  if (origen != nullptr && normalizada(*origen).familia != normalizada(destino).familia) {
    return Socket();
  }
  Socket nuevo = nuevo_socket(normalizada(destino).familia);
  if (!nuevo.valido() || (origen != nullptr && !atar(nuevo, *origen))) {
    return Socket();
  }
  const Armado armado = a_sockaddr(destino);
  if (connect(nuevo.get(), reinterpret_cast<const sockaddr*>(&armado.datos), armado.largo) != 0 &&
      WSAGetLastError() != WSAEWOULDBLOCK) {
    return Socket();
  }
  if (esperar_socket(static_cast<SOCKET>(nuevo.get()), false, true, true, tiempo, cancelar) != Espera::lista) {
    return Socket();
  }
  int error = 0;
  int largo = sizeof(error);
  if (getsockopt(nuevo.get(), SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&error), &largo) != 0 ||
      error != 0) {
    return Socket();
  }
  return nuevo;
}

std::optional<Conectado> conectar_a_alguna(gsl::span<const Direccion> destinos, std::chrono::milliseconds tiempo,
                                           const Socket* cancelar, const Direccion* origen) {
  constexpr std::chrono::milliseconds kEscalon{300};
  std::vector<Direccion> pendientes;
  std::size_t vistos = 0;
  for (const Direccion& candidato : destinos) {
    if (vistos++ == 8) break;
    if (origen == nullptr || normalizada(candidato).familia == normalizada(*origen).familia) pendientes.push_back(candidato);
  }
  const auto fin = std::chrono::steady_clock::now() + tiempo;
  auto proximo = std::chrono::steady_clock::now();
  std::vector<std::pair<Socket, Direccion>> en_curso;
  const auto rendirse = [&en_curso]() -> std::optional<Conectado> {
    for (const auto& par : en_curso) {
      cortar_sin_aviso(static_cast<SOCKET>(par.first.get()));
    }
    return std::nullopt;
  };
  std::size_t siguiente = 0;
  while (true) {
    const auto ahora = std::chrono::steady_clock::now();
    if (ahora >= fin) return rendirse();
    if (en_curso.empty() || ahora >= proximo) {
      while (siguiente < pendientes.size()) {
        const Direccion destino = pendientes[siguiente++];
        Socket nuevo = nuevo_socket(normalizada(destino).familia);
        if (!nuevo.valido() || (origen != nullptr && !atar(nuevo, *origen))) continue;
        const Armado armado = a_sockaddr(destino);
        if (connect(nuevo.get(), reinterpret_cast<const sockaddr*>(&armado.datos), armado.largo) == 0) {
          for (const auto& par : en_curso) {
            cortar_sin_aviso(static_cast<SOCKET>(par.first.get()));
          }
          return Conectado{std::move(nuevo), destino};
        }
        if (WSAGetLastError() == WSAEWOULDBLOCK) {
          en_curso.emplace_back(std::move(nuevo), destino);
          proximo = ahora + kEscalon;
          break;
        }
      }
    }
    if (en_curso.empty()) return std::nullopt;
    fd_set lectura;
    fd_set escritura;
    fd_set fallas;
    FD_ZERO(&lectura);
    FD_ZERO(&escritura);
    FD_ZERO(&fallas);
    if (cancelar != nullptr) FD_SET(static_cast<SOCKET>(cancelar->get()), &lectura);
    for (const auto& par : en_curso) {
      FD_SET(static_cast<SOCKET>(par.first.get()), &escritura);
      FD_SET(static_cast<SOCKET>(par.first.get()), &fallas);
    }
    auto hasta = fin;
    if (siguiente < pendientes.size() && proximo < hasta) hasta = proximo;
    const auto restante = std::chrono::duration_cast<std::chrono::milliseconds>(hasta - ahora).count();
    const auto milisegundos = restante < 0 ? 0 : restante;
    timeval espera = {};
    espera.tv_sec = static_cast<long>(milisegundos / 1000);
    espera.tv_usec = static_cast<long>((milisegundos % 1000) * 1000);
    const int listos = select(0, &lectura, &escritura, &fallas, &espera);
    if (listos < 0 || (cancelar != nullptr && FD_ISSET(static_cast<SOCKET>(cancelar->get()), &lectura))) {
      return rendirse();
    }
    for (std::size_t i = 0; i < en_curso.size();) {
      const SOCKET s = static_cast<SOCKET>(en_curso[i].first.get());
      bool fallo = FD_ISSET(s, &fallas) != 0;
      if (!fallo && FD_ISSET(s, &escritura)) {
        int error = 0;
        int largo = sizeof(error);
        fallo = getsockopt(s, SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&error), &largo) != 0 || error != 0;
        if (!fallo) {
          for (std::size_t j = 0; j < en_curso.size(); ++j) {
            if (j != i) {
              cortar_sin_aviso(static_cast<SOCKET>(en_curso[j].first.get()));
            }
          }
          return Conectado{std::move(en_curso[i].first), en_curso[i].second};
        }
      }
      if (fallo) {
        en_curso.erase(en_curso.begin() + static_cast<std::ptrdiff_t>(i));
        proximo = ahora;
      } else {
        ++i;
      }
    }
  }
}

std::vector<Direccion> resolver(std::string_view nombre, std::uint16_t puerto) {
  if (nombre.empty() || nombre.size() > 253) return {};
  for (const char c : nombre) {
    if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.' || c == '-')) {
      return {};
    }
  }
  addrinfo pista{};
  pista.ai_family = AF_UNSPEC;
  pista.ai_socktype = SOCK_STREAM;
  const std::string nombre_texto(nombre);
  const std::string puerto_texto = std::to_string(puerto);
  addrinfo* crudo = nullptr;
  if (getaddrinfo(nombre_texto.c_str(), puerto_texto.c_str(), &pista, &crudo) != 0) return {};
  const std::unique_ptr<addrinfo, decltype(&freeaddrinfo)> resultado(crudo, &freeaddrinfo);
  std::vector<Direccion> salida;
  for (const addrinfo* actual = resultado.get(); actual != nullptr && salida.size() < 8; actual = actual->ai_next) {
    if (actual->ai_addr == nullptr || actual->ai_addrlen == 0 || actual->ai_addrlen > sizeof(sockaddr_storage)) {
      continue;
    }
    sockaddr_storage copia = {};
    std::copy_n(reinterpret_cast<const std::uint8_t*>(actual->ai_addr), actual->ai_addrlen,
                reinterpret_cast<std::uint8_t*>(&copia));
    if (!familia_conocida(copia)) continue;
    Direccion direccion = normalizada(de_sockaddr(copia));
    direccion.puerto = puerto;
    if (std::find(salida.begin(), salida.end(), direccion) == salida.end()) salida.push_back(direccion);
  }
  return salida;
}

Despertador::Despertador() {
  Socket nuevo = abrir_udp(Direccion{0x7F000001, 0});
  const auto propia = direccion_local(nuevo);
  const Armado armado = a_sockaddr(propia.value_or(Direccion{}));
  if (propia &&
      connect(nuevo.get(), reinterpret_cast<const sockaddr*>(&armado.datos), armado.largo) == 0) {
    socket_ = std::move(nuevo);
  }
}

void Despertador::despertar() const {
  const char uno = 1;
  if (socket_.valido()) {
    send(socket_.get(), &uno, 1, 0);
  }
}

void Despertador::vaciar() const {
  std::array<char, 64> basura{};
  for (int i = 0; i < 256 && socket_.valido() &&
                  recv(socket_.get(), basura.data(), static_cast<int>(basura.size()), 0) > 0;
       ++i) {
  }
}

bool PrioridadDeVoz::marcar(const Socket& cual, const Direccion& destino) {
  soltar();
  const HMODULE qwave = cargar_de_sistema(L"qwave.dll");
  if (qwave == nullptr) {
    return false;
  }
  const auto crear = reinterpret_cast<decltype(&QOSCreateHandle)>(GetProcAddress(qwave, "QOSCreateHandle"));
  const auto sumar = reinterpret_cast<decltype(&QOSAddSocketToFlow)>(GetProcAddress(qwave, "QOSAddSocketToFlow"));
  const auto ajustar = reinterpret_cast<decltype(&QOSSetFlow)>(GetProcAddress(qwave, "QOSSetFlow"));
  QOS_VERSION version = {1, 0};
  HANDLE manija = nullptr;
  if (crear == nullptr || sumar == nullptr || ajustar == nullptr || !crear(&version, &manija)) {
    return false;
  }
  manija_ = manija;
  Armado armado = a_sockaddr(destino);
  QOS_FLOWID flujo = 0;
  if (!sumar(manija, cual.get(), reinterpret_cast<sockaddr*>(&armado.datos), QOSTrafficTypeVoice,
             QOS_NON_ADAPTIVE_FLOW, &flujo)) {
    soltar();
    return false;
  }
  DWORD dscp = kDscpDeVoz;
  ajustar(manija, flujo, QOSSetOutgoingDSCPValue, sizeof(dscp), &dscp, 0, nullptr);
  return true;
}

void PrioridadDeVoz::soltar() {
  if (manija_ != nullptr) {
    const auto cerrar = reinterpret_cast<decltype(&QOSCloseHandle)>(
        GetProcAddress(GetModuleHandleW(L"qwave.dll"), "QOSCloseHandle"));
    if (cerrar != nullptr) {
      cerrar(manija_);
    }
  }
  manija_ = nullptr;
}

Espera esperar(const Socket& cual, bool para_leer, bool para_escribir,
               std::chrono::milliseconds tiempo, const Socket* cancelar) {
  return esperar_socket(static_cast<SOCKET>(cual.get()), para_leer, para_escribir, false, tiempo, cancelar);
}

Socket empezar_a_conectar(const Direccion& destino) {
  if (destino.puerto == 0) {
    return Socket();
  }
  Socket nuevo = nuevo_socket(normalizada(destino).familia);
  if (!nuevo.valido()) {
    return Socket();
  }
  const Armado armado = a_sockaddr(destino);
  if (connect(nuevo.get(), reinterpret_cast<const sockaddr*>(&armado.datos), armado.largo) != 0 &&
      WSAGetLastError() != WSAEWOULDBLOCK) {
    return Socket();
  }
  return nuevo;
}

Conectando revisar_conexion(const Socket& cual) {
  if (!cual.valido()) {
    return Conectando::fallo;
  }
  const Espera resultado = esperar_socket(static_cast<SOCKET>(cual.get()), false, true, true,
                                          std::chrono::milliseconds{0}, nullptr);
  if (resultado == Espera::tiempo_vencido) {
    return Conectando::esperar;
  }
  if (resultado == Espera::error) {
    return Conectando::fallo;
  }
  int error = 0;
  int largo = sizeof(error);
  if (getsockopt(cual.get(), SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&error), &largo) != 0 ||
      error != 0) {
    return Conectando::fallo;
  }
  return Conectando::listo;
}

}
