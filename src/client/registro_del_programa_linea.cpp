#include "client/registro_del_programa.h"

#include <windows.h>
#include <string>

namespace ventrik::cliente {

namespace {

void agregar_cifras(std::string& resultado, int valor, int ancho) {
  char temp[4];
  for (int i = ancho - 1; i >= 0; --i) {
    temp[i] = static_cast<char>('0' + (valor % 10));
    valor /= 10;
  }
  for (int i = 0; i < ancho; ++i) {
    resultado.push_back(temp[i]);
  }
}

std::string hora_fija(std::uint64_t ms) {
  if (ms > 253402300799999ull) {
    return "0000-00-00 00:00";
  }
  std::uint64_t intervalos = ms * 10000ull + 116444736000000000ull;
  FILETIME ft{static_cast<DWORD>(intervalos), static_cast<DWORD>(intervalos >> 32)};
  SYSTEMTIME utc;
  if (!FileTimeToSystemTime(&ft, &utc)) {
    return "0000-00-00 00:00";
  }
  SYSTEMTIME local;
  if (!SystemTimeToTzSpecificLocalTime(nullptr, &utc, &local)) {
    return "0000-00-00 00:00";
  }
  if (static_cast<int>(local.wYear) > 9999) {
    return "0000-00-00 00:00";
  }
  std::string resultado;
  resultado.reserve(16);
  agregar_cifras(resultado, local.wYear, 4);
  resultado.push_back('-');
  agregar_cifras(resultado, local.wMonth, 2);
  resultado.push_back('-');
  agregar_cifras(resultado, local.wDay, 2);
  resultado.push_back(' ');
  agregar_cifras(resultado, local.wHour, 2);
  resultado.push_back(':');
  agregar_cifras(resultado, local.wMinute, 2);
  return resultado;
}

std::string hex_8(std::uint32_t valor) {
  static constexpr char kTablaHex[] = "0123456789ABCDEF";
  std::string resultado;
  resultado.reserve(8);
  for (std::size_t i = 0; i < 8; ++i) {
    std::size_t desplazamiento = 28 - 4 * i;
    resultado.push_back(kTablaHex[(valor >> desplazamiento) & 0xFu]);
  }
  return resultado;
}

}

std::string linea_de_evento(const EventoAnotado& evento, Idioma idioma) {
  std::string linea = hora_fija(evento.ms);
  linea += "  ";

  switch (evento.evento) {
    case EventoDelPrograma::arranco:
      linea += con_datos(texto(idioma, Clave::registro_evento_arranco), {});
      break;
    case EventoDelPrograma::cierre_anterior: {
      Clave clave_razon;
      if (evento.a == 1) {
        clave_razon = Clave::registro_cierre_bien;
      } else if (evento.a == 3) {
        clave_razon = Clave::registro_cierre_por_error;
      } else {
        clave_razon = Clave::registro_cierre_sin_despedirse;
      }
      linea += con_datos(texto(idioma, Clave::registro_evento_cierre_anterior),
                         {texto(idioma, clave_razon), "0x" + hex_8(evento.b)});
      break;
    }
    case EventoDelPrograma::reporte_guardado:
      linea += con_datos(texto(idioma, Clave::registro_evento_reporte_guardado),
                         {std::to_string(evento.a)});
      break;
    case EventoDelPrograma::reporte_enviado:
      linea += con_datos(texto(idioma, Clave::registro_evento_reporte_enviado), {});
      break;
    case EventoDelPrograma::reporte_sin_buzon:
      linea += con_datos(texto(idioma, Clave::registro_evento_reporte_sin_buzon), {});
      break;
    case EventoDelPrograma::reporte_negado:
      linea += con_datos(texto(idioma, Clave::registro_evento_reporte_negado),
                         {std::to_string(evento.a), std::to_string(evento.b)});
      break;
    default:
      break;
  }

  return linea;
}

}
