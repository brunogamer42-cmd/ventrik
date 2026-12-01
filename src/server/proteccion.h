#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <map>
#include <utility>

#include "common/red/red.h"

namespace ventrik::servidor {
using Instante = std::chrono::steady_clock::time_point;

class Cubeta {
 public:
  Cubeta() = default;
  Cubeta(double rafaga, double por_segundo, Instante ahora = {})
      : rafaga_(rafaga), por_segundo_(por_segundo), fichas_(rafaga), ultima_(ahora) {}
  bool tomar(Instante ahora);
  void devolver() { fichas_ += 1; }
  bool llena(Instante ahora) const {
    return ahora >= ultima_ && fichas_ + std::chrono::duration<double>(ahora - ultima_).count() * por_segundo_ >= rafaga_;
  }

 private:
  double rafaga_ = 0;
  double por_segundo_ = 0;
  double fichas_ = 0;
  Instante ultima_;
};

struct OpcionesProteccion {
  double rafaga_por_ip = 16;
  double conexiones_por_segundo_por_ip = 1;
  double rafaga_total = 40;
  double saludos_por_segundo_total = 20;
  int fallas_para_bloquear = 5;
  std::chrono::seconds ventana_de_fallas{60};
  std::chrono::seconds tiempo_de_bloqueo{300};
  std::chrono::hours conocida_por{24};
  double rafaga_reserva = 20;
  double reserva_por_segundo = 10;
  double rafaga_chat_por_ip = 20;
  double chat_por_segundo_por_ip = 2;
  std::chrono::seconds silencio_entre_avisos{30};
  std::size_t ips_recordadas = 4096;
  std::size_t conocidas_recordadas = 4096;
  std::size_t bloques_recordados = 8192;
  double rafaga_por_bloque_24 = 0;
  double conexiones_por_segundo_por_bloque_24 = 0;
  double rafaga_por_bloque_56 = 64;
  double conexiones_por_segundo_por_bloque_56 = 8;
  double rafaga_por_bloque_48 = 128;
  double conexiones_por_segundo_por_bloque_48 = 16;
  int fallas_para_bloquear_56 = 10;
  int fallas_para_bloquear_48 = 20;
  std::size_t ips_por_bloque_48 = 64;
  std::size_t bloques_56_por_bloque_48 = 64;
};

OpcionesProteccion proteccion_para(unsigned nucleos);

red::ClaveDeIp clave_de_tope(const red::Direccion& direccion);

using IpDeTope = red::ClaveDeIp;
inline IpDeTope ip_de_tope(const red::Direccion& direccion) { return clave_de_tope(direccion); }

enum class Decision { aceptar, demasiado_rapido, bloqueada, ocupado };

struct Veredicto {
  Decision decision = Decision::aceptar;
  bool avisar = false;
};

class Proteccion {
 public:
  explicit Proteccion(OpcionesProteccion opciones = {});

  Veredicto nueva_conexion(const red::Direccion& ip, Instante ahora);
  Veredicto empezar_saludo(const red::Direccion& ip, Instante ahora);
  bool fallo(const red::Direccion& ip, Instante ahora);
  void saludo_completo(const red::Direccion& ip, Instante ahora);
  bool conocida(const red::Direccion& ip, Instante ahora) const;
  bool puede_chatear(const red::Direccion& ip, Instante ahora);

  std::size_t ips_recordadas() const { return nuevas_.size() + conocidas_.size(); }

 private:
  struct Ip {
    Cubeta conexiones;
    Cubeta chat;
    int fallas = 0;
    Instante primera_falla;
    Instante bloqueada_hasta;
    Instante avisada_hasta;
    Instante conocida_hasta;
    Instante ultimo_uso;
  };

  struct Bloque {
    Cubeta conexiones;
    Instante ultimo_uso;
    int fallas = 0;
    Instante primera_falla;
    Instante bloqueada_hasta;
  };

  Ip nueva_ip(Instante ahora) const;
  Ip* registro_de(const red::ClaveDeIp& clave, Instante ahora);
  const Ip* buscar(const red::ClaveDeIp& clave) const;
  bool bloques_dejan(const red::ClaveDeIp& clave, Instante ahora);
  bool bloque_bloqueado(const red::ClaveDeIp& clave, Instante ahora) const;
  void limpiar(Instante ahora);
  bool avisar_una_vez(Instante& avisada_hasta, Instante ahora) const;

  OpcionesProteccion opciones_;
  std::map<red::ClaveDeIp, Ip> nuevas_;
  std::map<red::ClaveDeIp, Ip> conocidas_;
  std::map<std::pair<std::uint8_t, red::ClaveDeIp>, Bloque> bloques_;
  Ip sin_lugar_;
  Cubeta total_;
  Cubeta reserva_;
  Cubeta bloques_sin_lugar_;
  Instante total_avisado_hasta_;
  Instante bloques_avisados_hasta_;
  Instante ultima_limpieza_;
};

}
