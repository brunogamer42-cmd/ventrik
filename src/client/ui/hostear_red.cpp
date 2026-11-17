#include "client/ui/hostear.h"
#include <string>
#include <vector>
#include "client/ui/theme.h"
#include "common/utf.h"
#include "common/protocol/caminos.h"

namespace ventrik::ui {
namespace {
std::string solo_ip(const red::Direccion& direccion) {
  const std::string completa = ventrik::red::a_texto(direccion);
  return completa.substr(0, completa.rfind(':'));
}
}

void poner_red(RedDelPaso& red, const protocolo::ConfigDeRed& config) {
  red.config = config;
  poner(red.puerto, std::to_string(config.puerto));
}

std::string ip_local(const RedDelPaso& red) {
  const auto buscar = [&red](bool de_salida) -> std::string {
    for (const auto& placa : red.placas) {
      if (!red.config.placa.empty() && red.config.placa != placa.id) continue;
      if (placa.de_salida != de_salida) continue;
      for (const auto& ip : placa.ips) {
        if (ip.para_invitar && ip.red.direccion.familia == ventrik::red::Familia::ipv4) {
          return solo_ip(ip.red.direccion);
        }
      }
    }
    return "";
  };
  if (auto elegida = buscar(true); !elegida.empty()) return elegida;
  return buscar(false);
}

std::string resumen_de_red(Idioma idioma, const RedDelPaso& red, bool largo) {
  Clave estado = Clave::hostear_red_resumen_sin_probar;
  if (red.config.ocultar_ip) {
    estado = Clave::hostear_red_resumen_relay;
  } else if (red.prueba && red.prueba->alcance == cliente::Alcance::responde) {
    estado = Clave::hostear_red_resumen_abierto;
  } else if (red.prueba && red.prueba->alcance == cliente::Alcance::no_responde) {
    estado = red.config.usar_relay ? Clave::hostear_red_resumen_relay : Clave::hostear_red_resumen_cerrado;
  }
  return con_datos(texto(idioma, largo ? Clave::hostear_conexion_resumen : Clave::hostear_conexion_abajo),
                   {std::to_string(red.config.puerto), texto(idioma, estado)});
}

std::string ip_publica_para_mostrar(Idioma idioma, const RedDelPaso& red) {
  if (red.prueba && red.prueba->ip_publica) {
    red::Direccion copia = *red.prueba->ip_publica;
    copia.puerto = 65535;
    if (protocolo::es_direccion_aceptable(copia, protocolo::ReglasDeEnlace{})) {
      return solo_ip(*red.prueba->ip_publica);
    }
    return std::string(texto(idioma, Clave::hostear_red_no_se_sabe));
  }
  if (red.probando) {
    return std::string(texto(idioma, Clave::hostear_red_preguntando));
  }
  return std::string(texto(idioma, Clave::hostear_red_no_se_sabe));
}

float dibujar_puerto_y_placa(Idioma idioma, RedDelPaso& red, bool configurando, CambioDeRed& cambio, float x, float y,
                             float ancho) {
  escribir(ImVec2(x, y), texto(idioma, Clave::hostear_red_puerto), color::apagado, Letra::normal,
           medida::letra_chica);
  ImGui::SetCursorScreenPos(ImVec2(x, y + px(20)));
  const bool listo = campo("##puerto_servidor", {}, red.puerto, ImVec2(ancho, px(38)), Icono::ninguno,
                           ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_CharsDecimal, color::pozo);

  std::uint16_t numero = 0;
  const bool valido = servidor::leer_puerto(a_utf16(red.puerto.data()), numero) && numero >= 1024;
  if ((listo || ImGui::IsItemDeactivatedAfterEdit()) && valido && numero != red.config.puerto) {
    red.config.puerto = numero;
    red.puerto_ocupado = false;
    cambio.cambio = true;
  }

  float y_actual = y + px(20) + px(38) + px(8);
  const auto dibujar_nota = [&](std::string_view texto_nota, ImU32 color_nota) {
    escribir_envuelto(ImVec2(x, y_actual), texto_nota, color_nota, ancho, medida::letra_chica);
    y_actual += alto_envuelto(texto_nota, ancho, medida::letra_chica);
  };

  if (!valido) {
    dibujar_nota(texto(idioma, Clave::hostear_red_puerto_malo), color::rojo);
  } else if (red.puerto_ocupado) {
    dibujar_nota(texto(idioma, Clave::hostear_red_puerto_ocupado), color::rojo);
  } else {
    dibujar_nota(texto(idioma, Clave::hostear_red_puerto_nota), color::apagado);
  }
  if (configurando) {
    dibujar_nota(texto(idioma, Clave::hostear_red_al_reiniciar), color::amarillo);
  }

  y_actual += px(14);
  escribir(ImVec2(x, y_actual), texto(idioma, Clave::hostear_placa), color::apagado, Letra::normal,
           medida::letra_chica);
  y_actual += px(18);

  std::vector<std::string> opciones;
  opciones.push_back(std::string(texto(idioma, Clave::hostear_placa_valor)));
  int elegida = 0;
  if (!red.config.placa.empty()) {
    for (std::size_t i = 0; i < red.placas.size(); ++i) {
      if (red.placas[i].id == red.config.placa) {
        elegida = static_cast<int>(i + 1);
        break;
      }
    }
  }
  for (const auto& placa : red.placas) {
    std::string opcion = placa.nombre;
    for (const auto& ip : placa.ips) {
      if (ip.para_invitar && ip.red.direccion.familia == ventrik::red::Familia::ipv4) {
        opcion += ", " + solo_ip(ip.red.direccion);
        break;
      }
    }
    opciones.push_back(opcion);
  }

  if (const auto nueva = desplegable("##placa_servidor", ImVec2(x, y_actual), ancho, opciones, elegida)) {
    if (*nueva != elegida) {
      if (*nueva == 0) {
        red.config.placa.clear();
      } else {
        red.config.placa = red.placas[*nueva - 1].id;
      }
      cambio.cambio = true;
    }
  }

  y_actual += px(38) + px(8);
  escribir_envuelto(ImVec2(x, y_actual), texto(idioma, Clave::hostear_red_placa_nota), color::apagado, ancho,
                    medida::letra_chica);
  y_actual += alto_envuelto(texto(idioma, Clave::hostear_red_placa_nota), ancho, medida::letra_chica);

  y_actual += px(18);
  const float x_derecha = x + (ancho + px(16)) / 2;
  const auto dibujar_celda = [&](float columna, float fila, Clave clave_etiqueta, std::string_view valor) {
    escribir(ImVec2(columna, fila), texto(idioma, clave_etiqueta), color::apagado, Letra::normal,
             medida::letra_chica);
    escribir(ImVec2(columna, fila + px(18)), valor, color::texto, Letra::negrita, medida::letra);
  };

  std::string ip_local_valor = ip_local(red);
  if (ip_local_valor.empty()) {
    ip_local_valor = red.placas.empty() ? std::string(texto(idioma, Clave::hostear_red_preguntando))
                                        : std::string(texto(idioma, Clave::hostear_red_no_se_sabe));
  }

  const std::string ip_publica_valor = ip_publica_para_mostrar(idioma, red);

  const std::string valor_puerto =
      con_datos(texto(idioma, Clave::hostear_red_puerto_valor), {std::to_string(red.config.puerto)});
  const std::string_view valor_descubrimiento = texto(idioma, Clave::hostear_red_descubrimiento_valor);

  dibujar_celda(x, y_actual, Clave::hostear_red_ip_local, ip_local_valor);
  dibujar_celda(x_derecha, y_actual, Clave::hostear_red_ip_publica, ip_publica_valor);
  dibujar_celda(x, y_actual + px(46), Clave::hostear_puerto, valor_puerto);
  dibujar_celda(x_derecha, y_actual + px(46), Clave::hostear_red_descubrimiento, valor_descubrimiento);

  return y_actual + px(46) + px(18) + px(medida::letra);
}

}
