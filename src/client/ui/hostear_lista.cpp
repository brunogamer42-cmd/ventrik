#include "client/ui/hostear.h"
#include "client/ui/piezas.h"
#include "common/protocol/directorio_config.h"
#include "common/textos.h"
#include <algorithm>
#include <array>
#include <string>
#include <string_view>

namespace ventrik::ui {

void poner_lista(ListaDelPaso& lista, const protocolo::ConfigDeLista& config) {
  lista.config = config;
  lista.descripcion.fill('\0');
  std::copy_n(config.descripcion.begin(), std::min(config.descripcion.size(), lista.descripcion.size() - 1),
              lista.descripcion.begin());
  lista.reglas.fill('\0');
  std::copy_n(config.reglas.begin(), std::min(config.reglas.size(), lista.reglas.size() - 1),
              lista.reglas.begin());
  poner(lista.ciudad, config.ciudad);
  for (std::size_t i = 0; i < lista.etiquetas.size(); ++i)
    poner(lista.etiquetas[i], i < config.etiquetas.size() ? std::string_view(config.etiquetas[i]) : std::string_view());
  poner(lista.enlace, "");
  lista.problema.clear();
  lista.por_agregar.reset();
}

std::optional<protocolo::ConfigDeLista> candidato_de_lista(const ListaDelPaso& lista) {
  protocolo::ConfigDeLista candidato = lista.config;
  candidato.descripcion = std::string(lista.descripcion.data());
  candidato.reglas = std::string(lista.reglas.data());
  auto recortar = [](std::string texto) {
    const auto primero = texto.find_first_not_of(" \t\r\n");
    if (primero == std::string::npos)
      return std::string();
    const auto ultimo = texto.find_last_not_of(" \t\r\n");
    return texto.substr(primero, ultimo - primero + 1);
  };
  candidato.ciudad = recortar(std::string(lista.ciudad.data()));
  candidato.etiquetas.clear();
  for (const auto& etiqueta : lista.etiquetas) {
    const std::string recortada = recortar(std::string(etiqueta.data()));
    if (!recortada.empty())
      candidato.etiquetas.push_back(recortada);
  }
  if (!protocolo::es_config_de_lista_valida(candidato))
    return std::nullopt;
  return candidato;
}

std::string texto_de_estado(Idioma idioma, const protocolo::EstadoEnDirectorio& estado) {
  const std::string minutos =
      std::to_string((static_cast<std::uint64_t>(estado.segundos) + 59) / 60);
  if (estado.estado == protocolo::EstadoDeLista::negado) {
    if (estado.motivo == protocolo::MotivoDirectorio::no_responde_directo)
      return con_datos(texto(idioma, Clave::hostear_publica_estado_no_comprobado), {minutos});
    if (estado.motivo == protocolo::MotivoDirectorio::no_responde_por_relay)
      return con_datos(texto(idioma, Clave::hostear_publica_estado_no_comprobado_relay), {minutos});
    constexpr std::array<Clave, 14> claves_de_motivo = {
        Clave::hostear_publica_motivo_lleno, Clave::hostear_publica_motivo_demasiado_rapido,
        Clave::hostear_publica_motivo_firma_invalida, Clave::hostear_publica_motivo_prueba_de_trabajo,
        Clave::hostear_publica_motivo_no_responde_directo, Clave::hostear_publica_motivo_no_responde_por_relay,
        Clave::hostear_publica_motivo_imita_a_otro, Clave::hostear_publica_motivo_nombre_de_fabrica,
        Clave::hostear_publica_motivo_ficha_invalida, Clave::hostear_publica_motivo_bloqueada,
        Clave::hostear_publica_motivo_no_permitido, Clave::hostear_publica_motivo_no_esta,
        Clave::hostear_publica_motivo_buzon_lleno, Clave::hostear_publica_motivo_demasiados_desde_tu_red};
    const std::size_t indice =
        estado.motivo
            ? static_cast<std::size_t>(*estado.motivo) - static_cast<std::size_t>(protocolo::MotivoDirectorio::lleno)
            : static_cast<std::size_t>(protocolo::MotivoDirectorio::no_permitido) -
                  static_cast<std::size_t>(protocolo::MotivoDirectorio::lleno);
    const Clave clave_motivo =
        indice < claves_de_motivo.size() ? claves_de_motivo[indice] : Clave::hostear_publica_motivo_no_permitido;
    return con_datos(texto(idioma, Clave::hostear_publica_estado_negado),
                     {texto(idioma, clave_motivo), minutos});
  }
  constexpr std::array<Clave, 13> claves_de_estado = {
      Clave::hostear_publica_estado_esperando, Clave::hostear_publica_estado_esperando,
      Clave::hostear_publica_estado_anotando, Clave::hostear_publica_estado_pendiente,
      Clave::hostear_publica_estado_listado, Clave::hostear_publica_estado_negado,
      Clave::hostear_publica_estado_sin_respuesta, Clave::hostear_publica_estado_esperando_relay,
      Clave::hostear_publica_estado_dificultad_alta, Clave::hostear_publica_estado_nombre_de_fabrica,
      Clave::hostear_publica_estado_huella_distinta, Clave::hostear_publica_estado_version_vieja,
      Clave::hostear_publica_estado_ficha_invalida};
  const auto numero_estado = static_cast<std::uint8_t>(estado.estado);
  const Clave clave_estado = numero_estado > 0 && numero_estado <= protocolo::kUltimoEstadoDeLista
                                 ? claves_de_estado[numero_estado]
                                 : Clave::hostear_publica_estado_esperando;
  return con_datos(texto(idioma, clave_estado), {minutos});
}

}
