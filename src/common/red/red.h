#pragma once

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <gsl/gsl>

namespace ventrik::red {
constexpr std::uint16_t kPuertoPredeterminado = 7700;
constexpr std::uint16_t kPuertoRedLocal = 7701;
constexpr std::uint16_t kPuertoRelay = 7703;
constexpr std::uint16_t kPuertoDirectorio = 7702;

enum class Familia : std::uint8_t { ipv4 = 4, ipv6 = 6 };

struct Direccion {
  std::uint32_t ipv4 = 0;
  std::uint16_t puerto = kPuertoPredeterminado;
  Familia familia = Familia::ipv4;
  std::array<std::uint8_t, 16> ipv6{};
  std::uint32_t zona = 0;
};

using ClaveDeIp = std::array<std::uint8_t, 16>;

struct Subred {
  Direccion direccion;
  std::uint8_t prefijo = 0;
};

enum class TipoDePlaca : std::uint8_t { comun, zerotier, tailscale };

struct IpDePlaca {
  Subred red;
  bool para_invitar = false;
};

struct Placa {
  std::string id;
  std::string nombre;
  TipoDePlaca tipo = TipoDePlaca::comun;
  std::vector<IpDePlaca> ips;
  bool de_salida = false;
};

bool operator==(const Direccion& a, const Direccion& b);
bool operator!=(const Direccion& a, const Direccion& b);
bool misma_ip(const Direccion& a, const Direccion& b);
ClaveDeIp clave_de_ip(const Direccion& direccion);
Direccion normalizada(const Direccion& direccion);
bool en_la_subred(const Direccion& direccion, const Subred& subred);
bool es_de_red_local(const Direccion& direccion);
std::optional<Direccion> difusion(const Subred& subred, std::uint16_t puerto);
std::optional<std::array<std::uint8_t, 16>> leer_ipv6(std::string_view texto);
std::string ipv6_a_texto(const std::array<std::uint8_t, 16>& bytes);

std::optional<Direccion> leer_direccion(std::string_view texto);
std::string a_texto(const Direccion& direccion);

std::vector<Direccion> resolver(std::string_view nombre, std::uint16_t puerto);
std::vector<Placa> placas();

class Inicio {
 public:
  Inicio();
  ~Inicio();
  Inicio(const Inicio&) = delete;
  Inicio& operator=(const Inicio&) = delete;

  bool ok() const { return ok_; }

 private:
  bool ok_ = false;
};

class Socket {
 public:
  Socket() = default;
  explicit Socket(std::uintptr_t valor) : socket_(valor) {}
  ~Socket();
  Socket(Socket&& otro) noexcept : socket_(std::exchange(otro.socket_, kInvalido)) {}
  Socket& operator=(Socket&& otro) noexcept;
  Socket(const Socket&) = delete;
  Socket& operator=(const Socket&) = delete;

  std::uintptr_t get() const { return socket_; }
  bool valido() const { return socket_ != kInvalido; }

  static constexpr std::uintptr_t kInvalido = ~std::uintptr_t{0};

 private:
  std::uintptr_t socket_ = kInvalido;
};

Socket escuchar(const Direccion& donde);
std::optional<Direccion> direccion_local(const Socket& cual);
std::optional<std::pair<Socket, Direccion>> aceptar(const Socket& escucha, bool& fallo);
Socket conectar(const Direccion& destino, std::chrono::milliseconds tiempo, const Socket* cancelar = nullptr,
                const Direccion* origen = nullptr);

struct Conectado {
  Socket socket;
  Direccion destino;
};

std::optional<Conectado> conectar_a_alguna(gsl::span<const Direccion> destinos, std::chrono::milliseconds tiempo,
                                           const Socket* cancelar = nullptr, const Direccion* origen = nullptr);
enum class Conectando { esperar, listo, fallo };
Socket empezar_a_conectar(const Direccion& destino);
Conectando revisar_conexion(const Socket& cual);

struct Recibido {
  std::size_t largo = 0;
  Direccion origen;
};

Socket abrir_udp(const Direccion& donde);
Socket abrir_udp_compartido(const Direccion& donde);
Socket conectar_udp(const Direccion& destino, const Direccion* origen = nullptr);
bool enviar_a(const Socket& cual, const Direccion& destino, gsl::span<const std::uint8_t> datos);
std::optional<Recibido> recibir_de(const Socket& cual, gsl::span<std::uint8_t> destino);

inline std::uint16_t escuchar_con_udp(Direccion donde, Socket& tcp, Socket& udp) {
  for (int vuelta = 0; vuelta < 8; ++vuelta) {
    tcp = escuchar(donde);
    const auto local = direccion_local(tcp);
    const std::uint16_t probado = local ? local->puerto : donde.puerto;
    if (local) {
      Direccion para_udp = donde;
      para_udp.puerto = probado;
      udp = abrir_udp(para_udp);
      if (udp.valido()) {
        return probado;
      }
    }
    if (vuelta == 0 && (donde.puerto != 0 || !local)) {
      break;
    }
    donde.puerto = static_cast<std::uint16_t>(49152 + ((probado < 49152 ? 0 : probado - 49152) + 257) % 16384);
  }
  tcp = Socket();
  return 0;
}

class PrioridadDeVoz {
 public:
  PrioridadDeVoz() = default;
  ~PrioridadDeVoz() { soltar(); }
  PrioridadDeVoz(const PrioridadDeVoz&) = delete;
  PrioridadDeVoz& operator=(const PrioridadDeVoz&) = delete;

  bool marcar(const Socket& cual, const Direccion& destino);
  void soltar();

 private:
  void* manija_ = nullptr;
};

enum class Espera { lista, tiempo_vencido, error };
Espera esperar(const Socket& cual, bool para_leer, bool para_escribir,
               std::chrono::milliseconds tiempo, const Socket* cancelar = nullptr);

class Despertador {
 public:
  Despertador();
  bool ok() const { return socket_.valido(); }
  const Socket& socket() const { return socket_; }
  void despertar() const;
  void vaciar() const;

 private:
  Socket socket_;
};

}
