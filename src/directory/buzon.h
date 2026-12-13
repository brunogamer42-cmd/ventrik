#pragma once

#include "common/protocol/marcos.h"
#include "common/red/red.h"
#include "common/textos.h"
#include "directory/base_directorio.h"
#include "directory/consultas_directorio.h"
#include "directory/opciones_directorio.h"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace ventrik::directorio {

constexpr std::size_t kMaximoLineasEnCola = 16;
constexpr std::size_t kMaximoLargoDeOrden = 256;
constexpr std::size_t kMaximoLineasDeLista = 50;
constexpr std::uint32_t kMaximoRangoDeOrden = 200;
constexpr std::uint32_t kSegundosBuzonLleno = 3600;
constexpr std::size_t kReportesPorBloque48 = 10;

using Mostrar = std::function<void(std::string_view)>;

class Buzon {
 public:
  explicit Buzon(const OpcionesDirectorio& opciones);
  std::optional<std::uint32_t> reportar(const red::Direccion& origen, Instante ahora);
  std::optional<std::uint32_t> consultar(const red::Direccion& origen, Instante ahora);
  void contar_recibido() { ++recibidos_; }
  std::size_t soltar_recibidos();

 private:
  struct Ventana {
    std::size_t por_ip = 0;
    std::size_t en_total = 0;
    std::size_t por_48 = 0;
    std::map<red::ClaveDeIp, std::vector<Instante>> de_cada_ip;
    std::map<red::ClaveDeIp, std::vector<Instante>> de_cada_48;
    std::deque<Instante> todas;
    Instante ultima_purga{};
  };
  std::optional<std::uint32_t> pasar(Ventana& ventana, const red::Direccion& origen, Instante ahora);

  std::chrono::minutes duracion_;
  Ventana reportes_;
  Ventana consultas_;
  std::size_t recibidos_ = 0;
};

void mandar_reporte(ConsultaDirectorio& consulta, const protocolo::Marco& marco, ContextoDirectorio& contexto,
                    Instante ahora);
void consultar_reportes(ConsultaDirectorio& consulta, const protocolo::Marco& marco, ContextoDirectorio& contexto,
                        Instante ahora);

struct OrdenDeConsola {
  enum class Que : std::uint8_t { lista, ver, resuelto, ayuda, desconocida };
  Que que = Que::desconocida;
  std::uint32_t desde = 0;
  std::uint32_t hasta = 0;
};

OrdenDeConsola leer_orden(std::string_view linea, Idioma idioma);
void ejecutar_orden(const OrdenDeConsola& orden, BaseDirectorio& base, Idioma idioma, std::uint64_t ahora_ms,
                    const Mostrar& mostrar);
std::string linea_de_lista(const FilaDeReporte& fila, Idioma idioma);
void mostrar_reporte(const FilaDeReporte& fila, Idioma idioma, const Mostrar& mostrar);

class ColaDeConsola {
 public:
  ColaDeConsola(const red::Despertador& despertador, Idioma idioma);
  bool poner(std::string linea);
  std::vector<std::string> tomar();
  Idioma idioma() const { return idioma_; }
  void cerrar();

 private:
  std::mutex candado_;
  const red::Despertador* despertador_;
  std::vector<std::string> lineas_;
  Idioma idioma_;
};

void atender_consola(ColaDeConsola& cola, Buzon& buzon, BaseDirectorio* base, const Mostrar& mostrar);
std::shared_ptr<ColaDeConsola> empezar_consola(const red::Despertador& despertador, Idioma idioma);

}
