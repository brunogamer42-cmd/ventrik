#include "directory/buzon.h"
#include "client/horas.h"
#include "common/protocol/directorio_reportes.h"
#include "common/texto.h"
#include "common/utf.h"

#include <string>

namespace ventrik::directorio {

namespace {

std::size_t largo_del_caracter(unsigned char primero) {
  if ((primero & 0x80) == 0) return 1;
  if ((primero & 0xE0) == 0xC0) return 2;
  if ((primero & 0xF0) == 0xE0) return 3;
  return 4;
}

std::string solo_visibles(std::string_view linea, Idioma idioma) {
  if (!es_utf8_valido(linea)) {
    return std::string(texto(idioma, Clave::directorio_consola_danado));
  }
  std::string salida;
  std::size_t i = 0;
  while (i < linea.size()) {
    const auto largo = largo_del_caracter(static_cast<unsigned char>(linea[i]));
    const auto caracter = linea.substr(i, largo);
    if (solo_caracteres_visibles(caracter)) {
      salida += caracter;
    }
    i += largo;
  }
  return salida;
}

Clave clave_de_estado(std::uint8_t estado) {
  switch (estado) {
    case 1: return Clave::reportar_estado_nuevo;
    case 2: return Clave::reportar_estado_visto;
    case 3: return Clave::reportar_estado_resuelto;
    default: return Clave::reportar_estado_desconocido;
  }
}

Clave clave_de_tipo(std::uint8_t tipo) {
  return tipo == 2 ? Clave::reportar_tengo_una_idea : Clave::reportar_algo_anda_mal;
}

Clave clave_de_compilacion(std::uint8_t compilacion) {
  switch (compilacion) {
    case 1: return Clave::reportar_previa_moderna;
    case 2: return Clave::reportar_previa_clasica;
    default: return Clave::reportar_previa_sin_datos;
  }
}

std::string primera_linea(std::string_view s) {
  const auto pos = s.find('\n');
  return std::string(pos == std::string_view::npos ? s : s.substr(0, pos));
}

void cortar_a_60(std::string& s) {
  if (s.size() <= 60) return;
  std::size_t corte = 60;
  while (corte > 0 && (static_cast<unsigned char>(s[corte]) & 0xC0) == 0x80) --corte;
  s.resize(corte);
}

void mostrar_lineas(std::string_view cuerpo, Idioma idioma, const Mostrar& mostrar) {
  if (cuerpo.empty()) {
    return;
  }
  std::size_t inicio = 0;
  for (;;) {
    const auto fin = cuerpo.find('\n', inicio);
    const auto largo = (fin == std::string_view::npos) ? (cuerpo.size() - inicio) : (fin - inicio);
    std::string parte = "  ";
    parte += solo_visibles(cuerpo.substr(inicio, largo), idioma);
    mostrar(parte);
    if (fin == std::string_view::npos) {
      break;
    }
    inicio = fin + 1;
  }
}

}

std::string linea_de_lista(const FilaDeReporte& fila, Idioma idioma) {
  if (fila.danada) {
    return protocolo::nombre_de_reporte(fila.numero) + "  " +
           std::string(texto(idioma, Clave::directorio_consola_danado));
  }
  const std::string primera = primera_linea(fila.reporte.texto);
  const bool valida = es_utf8_valido(primera);
  std::string parte = solo_visibles(primera, idioma);
  if (valida) {
    cortar_a_60(parte);
  }
  std::string linea = protocolo::nombre_de_reporte(fila.numero);
  linea += "  ";
  linea += texto(idioma, clave_de_estado(fila.estado));
  linea += "  ";
  linea += texto(idioma, clave_de_tipo(fila.reporte.tipo));
  linea += "  ";
  linea += fila.reporte.version;
  linea += "  ";
  linea += texto(idioma, clave_de_compilacion(fila.reporte.compilacion));
  linea += "  ";
  linea += cliente::fecha_y_hora_local(fila.reporte.recibido);
  linea += "  ";
  linea += parte;
  if (fila.reporte.cierre) {
    linea += "  (";
    linea += texto(idioma, Clave::directorio_reporte_cierre);
    linea += ")";
  }
  return linea;
}

void mostrar_reporte(const FilaDeReporte& fila, Idioma idioma, const Mostrar& mostrar) {
  mostrar(linea_de_lista(fila, idioma));
  if (fila.danada) {
    return;
  }
  mostrar(texto(idioma, Clave::directorio_reporte_texto));
  mostrar_lineas(fila.reporte.texto, idioma, mostrar);
  if (!fila.reporte.tecnicos.empty()) {
    mostrar(texto(idioma, Clave::directorio_reporte_tecnicos));
    mostrar_lineas(fila.reporte.tecnicos, idioma, mostrar);
  }
  if (!fila.reporte.contacto.empty()) {
    mostrar(std::string(texto(idioma, Clave::directorio_reporte_contacto)) + " " +
            solo_visibles(fila.reporte.contacto, idioma));
  } else {
    mostrar(texto(idioma, Clave::directorio_reporte_sin_contacto));
  }
}

}
