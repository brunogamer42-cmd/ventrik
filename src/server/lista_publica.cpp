#include "server/lista_publica.h"

#include "common/plegado.h"
#include "common/protocol/directorio_ficha.h"
#include "common/protocol/directorio_fichas.h"
#include <algorithm>

namespace ventrik::servidor {

namespace {
bool mismo_camino(const protocolo::Camino& a, const protocolo::Camino& b) {
  return a.tipo == b.tipo && a.nombre == b.nombre && a.direccion.puerto == b.direccion.puerto &&
         red::misma_ip(a.direccion, b.direccion);
}
}

std::vector<protocolo::RelayConocido> directorios_para_anotar(const protocolo::ConfigDeLista& config,
                                                             const std::optional<protocolo::RelayConocido>& oficial,
                                                             const std::optional<red::Direccion>& placa) {
  std::vector<protocolo::RelayConocido> elegidos;
  if (!config.aparecer) {
    return elegidos;
  }
  if (config.oficial && oficial) {
    protocolo::RelayConocido puesto = *oficial;
    if (config.oficial_local) {
      red::Direccion direccion{};
      direccion.familia = red::Familia::ipv4;
      direccion.ipv4 = 0x7F000001u;
      if (placa && placa->familia == red::Familia::ipv4) {
        direccion = red::normalizada(*placa);
      }
      direccion.puerto = red::kPuertoDirectorio;
      protocolo::Camino camino;
      camino.tipo = protocolo::TipoDeCamino::ipv4;
      camino.direccion = direccion;
      puesto.camino = camino;
    }
    elegidos.push_back(puesto);
  }
  for (const protocolo::RelayConocido& directorio : config.directorios) {
    const bool repetido =
        std::any_of(elegidos.begin(), elegidos.end(), [&directorio](const protocolo::RelayConocido& puesto) {
          return puesto.huella == directorio.huella;
        });
    if (!repetido) {
      elegidos.push_back(directorio);
    }
  }
  return elegidos;
}

FichaArmada armar_ficha_anotada(const DatosParaLista& datos, const protocolo::ConfigDeLista& lista,
                                const protocolo::ConfigDeRed& red,
                                const std::optional<cifrado::Huella::Bytes>& anotado_en, std::uint16_t ms_al_relay) {
  if (!lista.aparecer) {
    return {std::nullopt, protocolo::EstadoDeLista::esperando};
  }
  if (es_nombre_de_fabrica(datos.nombre)) {
    return {std::nullopt, protocolo::EstadoDeLista::nombre_de_fabrica};
  }
  protocolo::FichaAnotada ficha;
  ficha.ficha.nombre = datos.nombre;
  ficha.ficha.descripcion = lista.descripcion;
  ficha.ficha.categoria = lista.categoria;
  ficha.ficha.etiquetas = lista.etiquetas;
  ficha.ficha.pais = lista.pais;
  ficha.ficha.ciudad = lista.ciudad;
  ficha.ficha.reglas = lista.reglas;
  ficha.ficha.personas = datos.personas;
  ficha.ficha.tope = datos.tope;
  ficha.ficha.con_contrasena = datos.con_contrasena;
  ficha.ficha.solo_con_invitacion = datos.solo_con_invitacion;
  ficha.ficha.nivel = datos.nivel;
  ficha.ficha.canales = datos.canales;
  if (protocolo::relay_en_uso(red)) {
    if (!anotado_en) {
      return {std::nullopt, protocolo::EstadoDeLista::esperando_relay};
    }
    const auto elegido =
        std::find_if(red.relays.begin(), red.relays.end(), [&anotado_en](const protocolo::RelayConocido& relay) {
          return relay.huella == *anotado_en;
        });
    if (elegido == red.relays.end()) {
      return {std::nullopt, protocolo::EstadoDeLista::esperando_relay};
    }
    ficha.relay = protocolo::RelayDeFicha{elegido->camino, elegido->huella};
    ficha.puerto = 0;
    ficha.ms_al_relay = ms_al_relay;
  } else {
    ficha.puerto = datos.puerto;
    ficha.ms_al_relay = protocolo::kSinMedir;
  }
  if (!protocolo::es_ficha_anotada_aceptable(ficha, protocolo::ReglasDeEnlace{})) {
    return {std::nullopt, protocolo::EstadoDeLista::ficha_invalida};
  }
  return {ficha, protocolo::EstadoDeLista::esperando};
}

bool misma_ficha_sin_ms(const protocolo::FichaAnotada& a, const protocolo::FichaAnotada& b) {
  const protocolo::Ficha& fa = a.ficha;
  const protocolo::Ficha& fb = b.ficha;
  if (fa.nombre != fb.nombre || fa.descripcion != fb.descripcion || fa.categoria != fb.categoria ||
      fa.etiquetas != fb.etiquetas || fa.pais != fb.pais || fa.ciudad != fb.ciudad || fa.personas != fb.personas ||
      fa.tope != fb.tope || fa.con_contrasena != fb.con_contrasena ||
      fa.solo_con_invitacion != fb.solo_con_invitacion || fa.nivel != fb.nivel || fa.reglas != fb.reglas ||
      a.puerto != b.puerto) {
    return false;
  }
  if (fa.canales.size() != fb.canales.size()) {
    return false;
  }
  for (std::size_t i = 0; i < fa.canales.size(); ++i) {
    if (fa.canales[i].nombre != fb.canales[i].nombre || fa.canales[i].personas != fb.canales[i].personas) {
      return false;
    }
  }
  if (a.relay.has_value() != b.relay.has_value()) {
    return false;
  }
  if (a.relay && b.relay) {
    return mismo_camino(a.relay->camino, b.relay->camino) && a.relay->huella == b.relay->huella;
  }
  return true;
}
}
