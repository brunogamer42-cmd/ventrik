#pragma once

#include "common/cifrado/huella.h"
#include "common/protocol/directorio.h"
#include "common/protocol/directorio_lista.h"
#include "common/protocol/directorio_mensajes.h"
#include "common/protocol/marcos.h"
#include "common/protocol/relay.h"
#include "common/red/red.h"
#include "directory/base_directorio.h"
#include "directory/libro.h"
#include "directory/opciones_directorio.h"
#include "directory/registro_directorio.h"
#include "directory/topes_directorio.h"
#include "relay/consulta.h"
#include "relay/prueba.h"
#include "server/proteccion.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <utility>

#include <gsl/gsl>

namespace ventrik::directorio {
class Buzon;

enum class Tarea : std::uint8_t { ninguna, anotar, baja, lista, prueba, reporte, estado };

struct ConsultaDirectorio {
  ConsultaDirectorio(std::uint32_t numero, red::Socket socket, const red::Direccion& origen,
                     const cifrado::ConfigTls& config, Instante limite, const LugarDeConsulta& donde)
      : id(numero), conexion(std::move(socket), origen, config, limite, kMaximoCuerpoDirectorio), lugar(donde) {}
  ConsultaDirectorio(std::uint32_t numero, const red::Direccion& origen)
      : id(numero), conexion(origen, kMaximoCuerpoDirectorio) {}
  std::uint32_t id = 0;
  relay::ConexionDeConsulta conexion;
  LugarDeConsulta lugar;
  bool saludada = false;
  std::uint16_t version = 0;
  Tarea tarea = Tarea::ninguna;
  std::array<std::uint8_t, protocolo::kBytesDesafioRelay> desafio{};
  std::uint8_t dificultad = 0;
  std::shared_ptr<const Foto> foto;
  std::size_t siguiente_parte = 0;
  std::size_t por_enviar_antes = 0;
  Instante ultimo_avance{};
};

struct ContextoDirectorio {
  const OpcionesDirectorio& opciones;
  const Huella& huella;
  Libro& libro;
  TopesDeLista& listas;
  TopesDeConsultas& consultas;
  relay::PruebasDePuerto& pruebas;
  BaseDirectorio* base;
  RegistroDelDirectorio& registro;
  servidor::Proteccion& proteccion;
  DondeEstoy donde;
  std::uint64_t ms_de_pared = 0;
  bool pedir_redes = false;
  Buzon* buzon = nullptr;
};

void atender(ConsultaDirectorio& consulta, const protocolo::Marco& marco, ContextoDirectorio& contexto, Instante ahora);
void anotar(ConsultaDirectorio& consulta, const protocolo::Marco& marco, ContextoDirectorio& contexto, Instante ahora);
void dar_de_baja(ConsultaDirectorio& consulta, const protocolo::Marco& marco, ContextoDirectorio& contexto, Instante ahora);
void pedir_lista(ConsultaDirectorio& consulta, const protocolo::Marco& marco, ContextoDirectorio& contexto, Instante ahora);
void seguir_lista(ConsultaDirectorio& consulta);
void pedir_prueba(ConsultaDirectorio& consulta, const protocolo::Marco& marco, ContextoDirectorio& contexto, Instante ahora);
void probar(ConsultaDirectorio& consulta, const protocolo::Marco& marco, ContextoDirectorio& contexto, Instante ahora);

inline void contar_falla(ContextoDirectorio& contexto, const red::Direccion& origen, Instante ahora) {
  if (!es_direccion_propia(origen, contexto.donde.redes) && contexto.proteccion.fallo(origen, ahora)) {
    contexto.registro.avisar(EventoDirectorio::bloqueada, origen, ahora);
  }
}

inline void negar(ConsultaDirectorio& consulta, protocolo::TipoMensaje pedido, const Negativa& negativa) {
  protocolo::DirectorioNegado negado;
  negado.pedido = pedido;
  negado.motivo = negativa.motivo;
  negado.segundos_de_espera = negativa.segundos;
  consulta.conexion.mandar(negado);
  consulta.conexion.despedir();
}

template <typename Mensaje>
std::optional<Mensaje> leer_o_cortar(ConsultaDirectorio& consulta, const protocolo::Marco& marco) {
  auto mensaje = protocolo::leer_mensaje<Mensaje>(marco.cuerpo);
  if (!mensaje) {
    consulta.conexion.cortar();
  }
  return mensaje;
}
}
